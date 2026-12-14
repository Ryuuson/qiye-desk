"""Qiye desktop companion. USB status exchange, no prompts or task text stored."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from queue import SimpleQueue
import re
import sqlite3
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from threading import Thread
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent
TOOLS = ROOT / ".debug-tools"
STATES = ("idle", "running", "waiting", "done", "failed")
EVENTS = {"UserPromptSubmit": "running", "PermissionRequest": "waiting",
          "PostToolUse": "running", "Stop": "done", "Interrupt": "failed"}


def database():
    folder = Path(os.getenv("LOCALAPPDATA", Path.home())) / "Qiye"
    folder.mkdir(exist_ok=True)
    db = sqlite3.connect(folder / "workbench.db", isolation_level=None)
    db.execute("""CREATE TABLE IF NOT EXISTS jobs(
        id TEXT PRIMARY KEY, source TEXT, state INTEGER, started REAL, changed REAL)""")
    db.execute("CREATE TABLE IF NOT EXISTS device (id INTEGER PRIMARY KEY, received REAL, summary TEXT)")
    db.execute("CREATE TABLE IF NOT EXISTS weather (id INTEGER PRIMARY KEY, received REAL, snapshot TEXT)")
    return db


def receive_summary(db, line):
    if not line.startswith((b"@QM1|", b"@QM2|")):
        return
    fields = ("day", "days", "streak", "energy", "sessions", "total", "today", "pending", "timer", "remaining")
    values = line.strip().split(b"|")[1:]
    weekly = line.startswith(b"@QM2|")
    if len(values) == len(fields) + (6 if weekly else 0) and all(value.isdigit() for value in values):
        data = dict(zip(fields, map(int, values)))
        if weekly:
            data["week"] = list(map(int, values[-6:])) + [data["today"]]
        db.execute("INSERT OR REPLACE INTO device VALUES (1,?,?)", (time.time(), json.dumps(data)))


def report(db, key, source, state, restart=False):
    now = time.time()
    db.execute("BEGIN IMMEDIATE")
    if state == "idle":
        db.execute("DELETE FROM jobs WHERE id=?", (key,))
    else:
        db.execute("""INSERT INTO jobs VALUES(?,?,?,?,?)
            ON CONFLICT(id) DO UPDATE SET state=excluded.state, changed=excluded.changed,
            started=CASE WHEN ? OR jobs.state>=3 THEN excluded.started ELSE jobs.started END""",
                   (key, source, STATES.index(state), now, now, restart))
    db.commit()


def task(db):
    now = time.time()
    db.execute("DELETE FROM jobs WHERE changed < ? OR (state>=3 AND changed < ?)",
               (now - 21600, now - 90))
    row = db.execute("""SELECT source,state,started,changed FROM jobs
        ORDER BY (state=2) DESC, (state=1) DESC, changed DESC LIMIT 1""").fetchone()
    if not row:
        return 0, 0, "AI"
    source, state, start, changed = row
    return state, max(0, int((now if state < 3 else changed) - start)), source


def hook(db, event):
    name = event["hook_event_name"]
    session = hashlib.sha256(event["session_id"].encode()).hexdigest()
    report(db, session, "Codex", EVENTS[name], name == "UserPromptSubmit")


def config():
    cmd = f'"{sys.executable}" "{Path(__file__).resolve()}" hook'
    handler = [{"hooks": [{"type": "command", "command": cmd, "timeout": 3}]}]
    print(json.dumps({"hooks": {name: handler for name in EVENTS}}, indent=2))


def weather_data():
    # Hangzhou city centre. Never send device identifiers or task data.
    url = ("https://api.open-meteo.com/v1/forecast?latitude=30.27&longitude=120.16"
           "&current=temperature_2m,relative_humidity_2m,weather_code"
           "&daily=temperature_2m_min,temperature_2m_max,precipitation_probability_max,weather_code"
           "&forecast_days=3&timezone=Asia%2FShanghai&timeformat=unixtime")
    with urlopen(url, timeout=5) as response:
        response_data = json.load(response)
    current = response_data["current"]
    if abs(time.time()-current["time"]) > 1800:
        raise ValueError("天气数据已过期")
    temp = round(current["temperature_2m"])
    humidity = round(current["relative_humidity_2m"])
    daily = response_data.get("daily", {})
    days = {}
    for i, midnight in enumerate(daily.get("time", [])):
        day = (midnight + response_data["utc_offset_seconds"]) // 86400
        low, high, probability, code = (daily[key][i] for key in (
            "temperature_2m_min", "temperature_2m_max", "precipitation_probability_max", "weather_code"))
        if None not in (low, high, code):
            days[day] = (round(low), round(high), -1 if probability is None else round(probability), code)
    return (temp, humidity, current["weather_code"]), days


def weather_frame(data):
    (temp, humidity, code), days = data
    frames = [f"@HZ|{temp}|{humidity}|{code}\n"]
    for day, (low, high, probability, sky) in days.items():
        frames.append(f"@HD|{day}|{low}|{high}|{probability}|{sky}\n")
    return "".join(frames)


def save_weather(db, data):
    db.execute("INSERT OR REPLACE INTO weather VALUES(1, ?, ?)", (time.time(), json.dumps(data)))


def recent_weather(db, since=0):
    row = db.execute("SELECT received,snapshot FROM weather WHERE id=1 AND received>?",
                     (max(since, time.time()-900),)).fetchone()
    if row:
        current, daily = json.loads(row[1])
        return row[0], (current, {int(day): values for day, values in daily.items()})


def policy_frame(row):
    """Send just the interruption policy, never the application or raw events."""
    if row["version"] != "1.0" or type(row["fullscreen"]) is not bool:
        raise ValueError("unsupported context")
    quiet = row["fullscreen"] or row["activity"] in ("idle", "meeting")
    return b"@QF|1\n" if quiet else b"@QF|0\n"


WATCH_EVENTS = {"job_started": "running", "job_ended": "done", "job_failed": "failed"}


def context_records(stream, live):
    for line in stream:
        try:
            row = json.loads(line)
            if live and (row["mode"] != "live" or abs(time.time() - row["ts"]) > 5):
                continue
            policy = policy_frame(row)
            events = row["events"]
            rest = "continuous_work" in events and policy == b"@QF|0\n"
            jobs = [WATCH_EVENTS[event] for event in events if event in WATCH_EVENTS]
            yield policy, rest, jobs
        except (KeyError, TypeError, ValueError):
            print("已忽略格式不符的环境记录", file=sys.stderr)


class ContextReader:
    """Keep one-shot events between USB refreshes. Discard application details immediately."""
    def __init__(self, stream):
        self.inbox = SimpleQueue()
        self.policy = b""
        self.watching = False
        self.last = 0
        Thread(target=self.read, args=(stream,), daemon=True).start()

    def read(self, stream):
        for record in context_records(stream, live=True):
            self.inbox.put((time.monotonic(), *record))

    def frame(self, db):
        rest = False
        while not self.inbox.empty():
            self.last, self.policy, event, jobs = self.inbox.get()
            rest = (rest or event) and self.policy == b"@QF|0\n"
            for state in jobs:
                self.watching = state == "running"
                report(db, "context:watch", "Watch", state, restart=self.watching)
        if not self.policy or time.monotonic() - self.last >= 5:
            if self.watching:
                report(db, "context:watch", "Watch", "idle")
                self.watching = False
            return b""
        return self.policy + (b"@QR|30\n" if rest else b"")


def monitor(db, port, weather=True, context_stdin=False):
    sys.path.extend(str(TOOLS / d) for d in ("pc-libs", "esptool-py"))
    import psutil
    import serial
    from serial.tools import list_ports
    if port == "auto":
        ports = [p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x303A, 0x1001)]
        if len(ports) != 1:
            raise SystemExit("请确认 USB 数据线，或运行 python pc_companion.py monitor --port COM数字")
        port = ports[0]
    link = serial.Serial(baudrate=115200, timeout=0.05, write_timeout=1)
    if port:
        link.port = port
        link.dtr = link.rts = False
        link.open()
        print(f"栖页已打开 {port}，按 Ctrl+C 停止。")
    context = ContextReader(sys.stdin) if context_stdin else None
    disk = os.getenv("SystemDrive", "C:") + "/"
    before = psutil.net_io_counters()
    last = time.monotonic()
    pool = ThreadPoolExecutor(max_workers=1)
    request = None
    next_update = 0
    weather_sent = 0
    next_clock = 0
    try:
        while True:
            if port and weather and request is None and time.monotonic() >= next_update:
                request = pool.submit(weather_data)
            cpu = round(psutil.cpu_percent(interval=2 if port else 0.5))
            memory = round(psutil.virtual_memory().percent)
            used = round(psutil.disk_usage(disk).percent)
            net = psutil.net_io_counters()
            now = time.monotonic()
            scale = (now - last) * 1024
            down = max(0, round((net.bytes_recv - before.bytes_recv) / scale))
            up = max(0, round((net.bytes_sent - before.bytes_sent) / scale))
            before, last = net, now
            policy = context.frame(db) if context else b""
            state, seconds, source = task(db)
            frame = f"@QY1|{cpu}|{memory}|{used}|{down}|{up}|{state}|{seconds}|{source}\n"
            if not port:
                print(frame, end="")
                return
            if now >= next_clock:
                link.write(f"@QT|{int(time.time())}\n".encode("ascii"))
                next_clock = now + 30
            link.write(policy + frame.encode("ascii") + b"@QM\n")
            while link.in_waiting:
                receive_summary(db, link.readline())
            if request and request.done():
                try:
                    conditions = request.result()
                except (OSError, ValueError, KeyError, TypeError) as exc:
                    print(f"杭州天气暂不可用，稍后重试。{exc}")
                    next_update = now + 120
                else:
                    save_weather(db, conditions)
                request = None
            fresh = recent_weather(db, weather_sent)
            if fresh:
                weather_sent, conditions = fresh
                link.write(weather_frame(conditions).encode("ascii"))
                print("杭州实况与预报已同步 · Open-Meteo https://open-meteo.com/")
                next_update = now + max(0, weather_sent + 900 - time.time())
    except KeyboardInterrupt:
        pass
    except serial.SerialException as exc:
        raise SystemExit(f"串口中断，请重新连接并启动。{exc}")
    finally:
        pool.shutdown(wait=False)
        link.close()


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest="action", required=True)
    commands.add_parser("preview")
    commands.add_parser("context-preview", help="从标准输入读取环境 JSONL，预览静默策略，不打开串口")
    commands.add_parser("hook")
    commands.add_parser("config")
    live = commands.add_parser("monitor")
    live.add_argument("--port", default="auto")
    live.add_argument("--no-weather", action="store_true")
    live.add_argument("--context-stdin", action="store_true", help="接收实时环境 JSONL，自动控制桌面提示")
    status = commands.add_parser("status")
    status.add_argument("state", choices=STATES)
    status.add_argument("--source", default="Script")
    args = cli.parse_args()
    if args.action == "config":
        return config()
    if args.action == "context-preview":
        for frame, rest, jobs in context_records(sys.stdin, live=False):
            print(frame.decode("ascii"), end="", flush=True)
            if rest:
                print("@QR|30", flush=True)
            for state in jobs:
                print(f"Watch {state}", flush=True)
        return
    db = database()
    if args.action == "hook":
        hook(db, json.loads(sys.stdin.buffer.read()))
    elif args.action == "status":
        if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9 ._-]{0,23}", args.source):
            cli.error("来源限 1–24 个英文字母、数字、空格、点、下划线、短横线，首位为字母或数字")
        report(db, "manual:" + args.source, args.source, args.state)
    else:
        monitor(db, getattr(args, "port", None), not getattr(args, "no_weather", False),
                getattr(args, "context_stdin", False))


if __name__ == "__main__":
    main()
