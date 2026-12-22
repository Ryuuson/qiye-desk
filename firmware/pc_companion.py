"""Qiye desktop companion. USB status exchange and short-lived command delivery."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from collections import deque
import re
import secrets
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
          "PostToolUse": "running", "Stop": "done", "Interrupt": "failed",
          "SessionEnd": "idle"}


def data_folder():
    folder = Path(os.getenv("LOCALAPPDATA", Path.home())) / "Qiye"
    folder.mkdir(exist_ok=True)
    return folder


def demo_file():
    """Synthetic demo scene kept apart from the real workbench database."""
    return data_folder() / "demo_scene.json"


def read_demo():
    try:
        data = json.loads(demo_file().read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if not isinstance(data, dict) or data.get("active") is not True:
        return None
    state = data.get("state", 0)
    quiet = data.get("quiet")
    if type(state) is not int or not 0 <= state <= 4 or quiet not in (None, "meeting"):
        return None
    try:
        started = float(data.get("started") or 0)
        ended = float(data.get("ended") or 0)
    except (TypeError, ValueError):
        return None
    return {"state": state, "started": started, "ended": ended, "quiet": quiet}


def demo_policy(demo, notices, now, normal_frame=b""):
    """Route a demo scene through the existing notice policy, then restore normally."""
    if not demo:
        return notices.decide(normal_frame, now)
    frame = b"@QF|1\n" if demo["quiet"] == "meeting" else b""
    policy = notices.decide(frame, now)
    if demo["quiet"] == "meeting" and policy.startswith(b"@QF|1"):
        policy += b"@QC|meeting\n"
    return policy


def demo_task(demo, now=None):
    """Return the frame fields for a demo scene; the source stays visibly Demo."""
    now = time.time() if now is None else now
    state = demo["state"]
    started = demo["started"] or now
    if state in (1, 2):
        seconds = max(0, int(now - started))
    elif state in (3, 4):
        seconds = max(0, int((demo["ended"] or now) - started))
    else:
        seconds = 0
    return state, seconds, "Demo"


def database():
    db = sqlite3.connect(data_folder() / "workbench.db", isolation_level=None)
    db.execute("""CREATE TABLE IF NOT EXISTS jobs(
        id TEXT PRIMARY KEY, source TEXT, state INTEGER, started REAL, changed REAL)""")
    db.execute("CREATE TABLE IF NOT EXISTS report_link (id INTEGER PRIMARY KEY, state INTEGER, sent REAL)")
    db.execute("CREATE TABLE IF NOT EXISTS device (id INTEGER PRIMARY KEY, received REAL, summary TEXT)")
    db.execute("CREATE TABLE IF NOT EXISTS weather (id INTEGER PRIMARY KEY, received REAL, snapshot TEXT)")
    db.execute("CREATE TABLE IF NOT EXISTS commands (id TEXT PRIMARY KEY, created REAL, frame BLOB, result TEXT)")
    db.execute("DELETE FROM commands WHERE created < ?", (time.time() - 15,))
    return db


def receive_summary(db, line):
    if line.startswith(b"@QK|"):
        parts = line.strip().decode("ascii", "ignore").split("|", 2)
        if len(parts) == 3:
            db.execute("UPDATE commands SET result=COALESCE(result,'')||? WHERE id=? AND frame IS NULL",
                       (parts[2]+"\n", "tasks-"+parts[1]))
        return
    if line.startswith(b"@QD1|"):
        ack = re.fullmatch(rb"@QD1\|([a-z_]+)", line.strip())
        if ack:
            db.execute("UPDATE commands SET result=? WHERE id='demoseed' AND frame IS NULL",
                       (ack[1].decode(),))
        return
    if line.startswith(b"@QA1|"):
        ack = re.fullmatch(rb"@QA1\|([0-9a-f]{8})\|([a-z_]+)", line.strip())
        if ack:
            db.execute("UPDATE commands SET result=? WHERE id=? AND frame IS NULL",
                       (ack[2].decode(), ack[1].decode()))
        return
    if not line.startswith((b"@QM1|", b"@QM2|", b"@QM3|")):
        return
    fields = ("day", "days", "streak", "energy", "sessions", "total", "today", "pending", "timer", "remaining")
    values = line.strip().split(b"|")[1:]
    weekly = not line.startswith(b"@QM1|")
    if len(values) == len(fields) + (6 if weekly else 0) and all(value.isdigit() for value in values):
        data = dict(zip(fields, map(int, values)))
        data["actions"] = line.startswith(b"@QM3|")
        if weekly:
            data["week"] = list(map(int, values[-6:])) + [data["today"]]
        db.execute("INSERT OR REPLACE INTO device VALUES (1,?,?)", (time.time(), json.dumps(data)))
        return data


def send_demo_seed(db=None, epoch=None):
    """Seed realistic demo records over USB (works via active monitor or direct serial)."""
    epoch = int(time.time() if epoch is None else epoch)
    frame = f"@QD|{epoch:010d}\n".encode("ascii")
    own_db = db is None
    if own_db:
        db = database()
    try:
        row = db.execute("SELECT received FROM device WHERE id=1").fetchone()
        if row and time.time() - row[0] < 6.5:
            db.execute("INSERT OR REPLACE INTO commands VALUES('demoseed',?,?,NULL)",
                       (time.time(), frame))
            deadline = time.monotonic() + 8
            try:
                while time.monotonic() < deadline:
                    res = db.execute("SELECT result FROM commands WHERE id='demoseed'").fetchone()
                    if res and res[0]:
                        return res[0]
                    time.sleep(0.1)
                return "timeout"
            finally:
                db.execute("DELETE FROM commands WHERE id='demoseed'")
        sys.path.extend(str(TOOLS / d) for d in ("pc-libs", "esptool-py"))
        import serial
        ports = board_ports()
        if len(ports) != 1:
            return "no_device"
        link = serial.Serial(baudrate=115200, timeout=0.2, write_timeout=1)
        link.port = ports[0]
        link.dtr = link.rts = False
        link.open()
        try:
            link.reset_input_buffer()
            link.write(frame + b"@QM\n")
            deadline = time.monotonic() + 4
            result = "timeout"
            while time.monotonic() < deadline:
                line = link.readline()
                if not line:
                    continue
                receive_summary(db, line)
                if line.startswith(b"@QD1|"):
                    ack = re.fullmatch(rb"@QD1\|([a-z_]+)", line.strip())
                    if ack:
                        result = ack[1].decode()
                        if result != "ok":
                            return result
                elif line.startswith(b"@QM3|") and result == "ok":
                    return "ok"
            return result
        finally:
            link.close()
    except Exception:
        return "busy_port"
    finally:
        if own_db:
            db.close()


def send_command(db, payload):
    """Queue once for the sole owner of the serial port. Never retry an uncertain write."""
    key = f"{secrets.randbelow(0xffffffff)+1:08x}"
    frame = f"@QA|{key}|{payload}\n".encode("ascii")
    db.execute("INSERT INTO commands VALUES(?,?,?,NULL)", (key, time.time(), frame))
    deadline = time.monotonic() + 8
    try:
        while time.monotonic() < deadline:
            row = db.execute("SELECT result FROM commands WHERE id=?", (key,)).fetchone()
            if row and row[0]:
                return row[0]
            time.sleep(0.1)
        return "timeout"
    finally:
        db.execute("DELETE FROM commands WHERE id=?", (key,))


def next_command(db, tasks_only=False):
    row = db.execute("SELECT id,frame FROM commands WHERE frame IS NOT NULL AND created>? "
                     "AND (?=0 OR id LIKE 'tasks-%') ORDER BY created LIMIT 1", (time.time() - 5, tasks_only)).fetchone()
    if row and db.execute("UPDATE commands SET frame=NULL WHERE id=? AND frame IS NOT NULL",
                          (row[0],)).rowcount:
        return row[1]
    return b""


def report(db, key, source, state, restart=False, *, age=0):
    now = time.time() - age
    db.execute("BEGIN IMMEDIATE")
    if state == "idle":
        db.execute("DELETE FROM jobs WHERE id=?", (key,))
    else:
        if source == "Codex" and not key.startswith("manual:") and state in ("running", "waiting"):
            clear_finished_hooks(db)
        db.execute("""INSERT INTO jobs VALUES(?,?,?,?,?)
            ON CONFLICT(id) DO UPDATE SET state=excluded.state, changed=excluded.changed,
            started=CASE WHEN ? OR jobs.state>=3 THEN excluded.started ELSE jobs.started END""",
                   (key, source, STATES.index(state), now, now, restart))
    db.commit()


def clear_finished_hooks(db):
    """USB reconnects and new turns supersede old results, not active sessions."""
    db.execute("DELETE FROM jobs WHERE source='Codex' AND state>=3 AND id NOT LIKE 'manual:%'")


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
    name = event.get("hook_event_name") or event.get("event")
    state = EVENTS.get(name)
    if state is None:
        return
    session_id = next((event[key] for key in ("session_id", "thread_id", "conversation_id")
                       if event.get(key)), event.get("cwd") or "global")
    session = hashlib.sha256(str(session_id).encode()).hexdigest()
    report(db, session, "Codex", state, name == "UserPromptSubmit")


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


class ActivityGate:
    """After idle, wait for evidence of continued input before resuming cues."""
    def __init__(self):
        self.waiting = False
        self.first_input = None

    def frame(self, row):
        if row["version"] != "1.0" or type(row["fullscreen"]) is not bool:
            raise ValueError("unsupported context")
        if row["activity"] == "idle":
            self.waiting = True
            self.first_input = None
        elif self.waiting:
            # Repeated samples after a single mouse bump have the same estimated
            # last input time, apart from one second of integer rounding.
            last_input = row["ts"] - row["idle_seconds"]
            if self.first_input is None:
                self.first_input = last_input
            elif last_input - self.first_input >= 2:
                self.waiting = False
                self.first_input = None
        self.reason = ("idle" if row["activity"] == "idle" else
                       "meeting" if row["activity"] == "meeting" else
                       "fullscreen" if row["fullscreen"] else
                       "returning" if self.waiting else "")
        return b"@QF|1\n" if self.reason else b"@QF|0\n"


WATCH_EVENTS = {"job_started": "running", "job_ended": "done", "job_failed": "failed"}


class NoticePolicy:
    """Combine the board timer and computer quiet mode before sending a USB frame."""
    def __init__(self):
        self.focus_until = 0
        self.quiet = False

    def observe_timer(self, timer, now):
        # Running and paused sessions both remain active on the device.
        self.focus_until = now + 6.5 if timer in (1, 2) else 0

    def decide(self, frame, now):
        if now < self.focus_until or frame.startswith(b"@QF|1"):
            self.quiet = True
            return frame if frame.startswith(b"@QF|1") else b"@QF|1\n"
        if self.quiet:
            self.quiet = False
            # An explicit release lets the board summarize unread changes once.
            return b"@QF|0\n"
        return frame


def context_records(stream, live):
    gate = ActivityGate()
    last_ts = None
    last_job = None
    rest_sent = False
    for line in stream:
        try:
            row = json.loads(line)
            if live and (row["mode"] != "live" or abs(time.time() - row["ts"]) > 5):
                continue
            ts = row["ts"]
            if last_ts is not None and ts <= last_ts:
                continue
            events = row["events"]
            policy = gate.frame(row)
            if last_ts is not None and ts - last_ts > 60:
                rest_sent = False
            last_ts = ts
            if row["activity"] == "idle" or row["active_minutes"] < 30:
                rest_sent = False
            rest = "continuous_work" in events and not rest_sent and policy == b"@QF|0\n"
            rest_sent |= "continuous_work" in events
            jobs = []
            # Keep the last task transition across gaps: a repeated event for
            # the same task must not become a second workbench report.
            for event in events:
                if event in WATCH_EVENTS and event != last_job:
                    jobs.append(WATCH_EVENTS[event])
                    last_job = event
            if live and gate.reason:
                policy += f"@QC|{gate.reason}\n".encode("ascii")
            yield policy, rest, jobs
        except (KeyError, TypeError, ValueError):
            print("已忽略格式不符的环境记录", file=sys.stderr)


def policy_demo():
    """Run synthetic v1 snapshots through the live rules, without opening a port or database."""
    examples = ROOT.parent / "modules/contracts/examples/context.jsonl"
    base = json.loads(examples.read_text(encoding="utf-8").splitlines()[0])
    # Description, device timer, activity, minutes active, seconds idle, events.
    steps = [
        ("电脑开始任务", 0, "coding", 28, 0, ["job_started"]),
        ("屏幕开始专注", 1, "coding", 29, 0, []),
        ("连续使用满半小时", 1, "coding", 30, 0, ["continuous_work"]),
        ("专注暂停，电脑任务结束", 2, "coding", 30, 0, ["job_ended"]),
        ("收到重复结束事件", 2, "coding", 30, 0, ["job_ended"]),
        ("专注结束，电脑空闲满 5 分钟", 0, "idle", 0, 300, ["idle_started"]),
        ("碰了一下鼠标", 0, "coding", 0, 0, ["returned"]),
        ("2 秒后没有新输入", 0, "coding", 0, 2, []),
        ("继续无输入，再次空闲满 5 分钟", 0, "idle", 0, 300, ["idle_started"]),
        ("开始打字", 0, "coding", 0, 0, ["returned"]),
        ("2 秒后仍在打字", 0, "coding", 0, 0, []),
        ("再次连续使用半小时", 0, "coding", 30, 0, ["continuous_work"]),
        ("重复半小时事件", 0, "coding", 30, 0, ["continuous_work"]),
    ]
    # Skip uneventful intervals while keeping the idle clock in real seconds.
    samples = []
    ts = base["ts"]
    previous_idle = 0
    for _, _, activity, minutes, idle, events in steps:
        ts += max(2, idle - previous_idle)
        previous_idle = idle
        samples.append(json.dumps(dict(base, ts=ts, activity=activity,
                                       active_minutes=minutes, idle_seconds=idle, events=events)))
    rules = NoticePolicy()
    resumes = returns = 0
    print("栖页提醒策略回放 · 合成样例 · 时间已压缩 · 不连接设备")
    for i, (step, record) in enumerate(zip(steps, context_records(samples, live=False))):
        description, timer, activity, _, _, events = step
        returns += "returned" in events
        policy, rest, jobs = record
        rules.observe_timer(timer, i * 2)
        was_quiet = rules.quiet
        frame = rules.decide(policy + (b"@QR|30\n" if rest else b""), i * 2)
        if rules.quiet:
            message = "专注静默" if timer else ("电脑空闲，静默" if activity == "idle" else "等待后续输入")
        elif was_quiet:
            resumes += 1
            message = "解除静默，设备可合并提示未读动态"
        else:
            message = "提示休息" if b"@QR" in frame else "无额外提示"
        job = " · 上报 " + ", ".join(jobs) if jobs else ""
        print(f"{i+1:02d}  {description}  →  {message}{job}")
    print(f"本组合成样例中，系统从空闲恢复 {returns} 次，助手解除静默 {resumes} 次。")


class ContextReader:
    """Keep one-shot events between USB refreshes. Discard application details immediately."""
    def __init__(self, stream):
        # The voice process can stay open while the USB cable is disconnected.
        self.inbox = deque(maxlen=16)
        self.policy = b""
        self.watching = False
        self.watch_state = None
        self.last = 0
        Thread(target=self.read, args=(stream,), daemon=True).start()

    def read(self, stream):
        for record in context_records(stream, live=True):
            self.inbox.append((time.monotonic(), *record))

    def frame(self, db):
        rest = False
        while self.inbox:
            stamp, policy, event, jobs = self.inbox.popleft()
            age = time.monotonic() - stamp
            # A USB delay expires the reminder, not the Watch transition.
            # Preserve its timestamp so task() still expires old results normally.
            for state in jobs:
                if state == self.watch_state:
                    continue
                self.watch_state = state
                self.watching = state == "running"
                report(db, "context:watch", "Watch", state, restart=self.watching, age=age)
            if age >= 5:
                continue
            self.last, self.policy = stamp, policy
            rest = (rest or event) and self.policy == b"@QF|0\n"
        if not self.policy or time.monotonic() - self.last >= 5:
            if self.watching:
                report(db, "context:watch", "Watch", "idle")
                self.watching = False
                self.watch_state = None
            return b""
        if self.policy.startswith(b"@QF|1"):
            rest = False
        return self.policy + (b"@QR|30\n" if rest else b"")


def board_ports():
    # Both QIYE boards may enumerate as the same Espressif USB device.
    from upload_pet import MAC, comports
    target = (os.environ.get("QIYE_35_SERIAL") or MAC).strip().lower()
    return [p.device for p in comports()
            if (p.vid, p.pid) == (0x303A, 0x1001)
            and (p.serial_number or "").lower() == target]


def monitor(db, port, weather=True, context_stdin=False, voice=None, context=None):
    sys.path.extend(str(TOOLS / d) for d in ("pc-libs", "esptool-py"))
    import psutil
    import serial
    if port == "auto":
        ports = board_ports()
        if len(ports) != 1:
            raise SystemExit("未识别到指定的 3.5 寸栖页，请检查数据线或 QIYE_35_SERIAL")
        port = ports[0]
    link = serial.Serial(baudrate=115200, timeout=0.05, write_timeout=1)
    if port:
        link.port = port
        link.dtr = link.rts = False
        link.open()
        clear_finished_hooks(db)
        print(f"栖页已打开 {port}，按 Ctrl+C 停止。")
    if context_stdin:
        context = ContextReader(sys.stdin)
    notices = NoticePolicy()
    disk = os.getenv("SystemDrive", "C:") + "/"
    before = psutil.net_io_counters()
    last = time.monotonic()
    pool = ThreadPoolExecutor(max_workers=1)
    request = None
    next_update = 0
    weather_sent = 0
    next_clock = 0
    actions_until = 0
    partial = bytearray()

    def drain_serial():
        nonlocal actions_until
        available = link.in_waiting
        if not available:
            return
        partial.extend(link.read(available))
        lines = partial.split(b"\n")
        partial[:] = lines.pop()
        if len(partial) > 4096:
            partial.clear()
        for raw in lines:
            line = bytes(raw) + b"\n"
            if voice and line.startswith((b"@QV", b"[VOICE]")):
                voice.receive(line)
            else:
                summary = receive_summary(db, line)
                if summary:
                    now = time.monotonic()
                    notices.observe_timer(summary["timer"], now)
                    actions_until = now + 5 if summary["actions"] else 0

    try:
        while True:
            if port and weather and request is None and time.monotonic() >= next_update:
                request = pool.submit(weather_data)
            if voice:
                until = time.monotonic() + 2
                while time.monotonic() < until:
                    if voice.stopped():
                        return
                    if port:
                        drain_serial()
                    voice.transmit(link)
                    time.sleep(0.01)
                cpu = round(psutil.cpu_percent())
            else:
                cpu = round(psutil.cpu_percent(interval=2 if port else 0.5))
            memory = round(psutil.virtual_memory().percent)
            used = round(psutil.disk_usage(disk).percent)
            net = psutil.net_io_counters()
            now = time.monotonic()
            scale = (now - last) * 1024
            down = max(0, round((net.bytes_recv - before.bytes_recv) / scale))
            up = max(0, round((net.bytes_sent - before.bytes_sent) / scale))
            before, last = net, now
            if port:
                drain_serial()
            demo = read_demo()
            normal_frame = context.frame(db) if context and not demo else b""
            policy = demo_policy(demo, notices, now, normal_frame)
            if demo:
                state, seconds, source = demo_task(demo)
            else:
                state, seconds, source = task(db)
            frame = f"@QY1|{cpu}|{memory}|{used}|{down}|{up}|{state}|{seconds}|{source}\n"
            if not port:
                print(frame, end="")
                return
            if now >= next_clock:
                link.write(f"@QT|{int(time.time())}\n".encode("ascii"))
                next_clock = now + 30
            command = next_command(db, tasks_only=now >= actions_until)
            beat = b"@QV0\n" if voice else b""
            if getattr(voice, "usb_asr", False):
                beat += b"@QV8|asr\n"
            payload = policy + frame.encode("ascii") + command + beat + b"@QM\n"
            written = link.write(payload)
            if source == "Report" and written == len(payload):
                db.execute("INSERT OR REPLACE INTO report_link VALUES(1,?,?)", (state,time.time()))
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
        if voice:
            voice.disconnect()
        pool.shutdown(wait=False)
        link.close()


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest="action", required=True)
    commands.add_parser("preview")
    commands.add_parser("policy-demo", help="离线演示专注、电脑空闲、鼠标误碰和持续输入")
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
    if args.action == "policy-demo":
        return policy_demo()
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
