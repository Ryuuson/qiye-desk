"""One task operation per request. Do not replay writes after a timeout."""
import json
import secrets
import sys
import time

import serial
from serial.tools.list_ports import comports


def exchange(board, payload):
    key = secrets.token_hex(4)
    prefix = b"@QT|" if board == "42" else f"@QK|{key}|".encode()
    frame = prefix + payload.encode("ascii") + b"\n"
    if board == "35":
        import pc_companion as pc
        db = pc.database()
        live = db.execute("SELECT received FROM device WHERE id=1").fetchone()
        if live and time.time() - live[0] < 6:
            # Let the sole serial owner send the request once.
            token = "tasks-" + key
            db.execute("INSERT INTO commands VALUES(?,?,?,NULL)", (token, time.time(), frame))
            try:
                end = time.monotonic() + 8
                while time.monotonic() < end:
                    result = db.execute("SELECT result FROM commands WHERE id=?", (token,)).fetchone()
                    if result and result[0]:
                        lines = result[0].splitlines()
                        if not lines[-1].startswith("row|"):
                            return lines
                    time.sleep(.1)
                raise TimeoutError
            finally:
                db.execute("DELETE FROM commands WHERE id=?", (token,))
        ports = pc.board_ports()
    else:
        ports = [p.device for p in comports() if (p.serial_number or "").upper() == "44:B1:76:B8:6B:CC"]
    if len(ports) != 1:
        raise ValueError("未找到所选设备，请检查 USB 数据线")
    link = serial.Serial(baudrate=115200, timeout=.3, write_timeout=1)
    link.port = ports[0]
    link.dtr = link.rts = False
    lines = []
    with link:
        link.reset_input_buffer()
        link.write(b"\n" + frame)
        end = time.monotonic() + 5
        while time.monotonic() < end:
            line = link.readline(512)
            if prefix not in line:
                continue
            value = line.split(prefix, 1)[1].strip().decode("ascii")
            lines.append(value)
            if not value.startswith("row|"):
                return lines
    raise TimeoutError


def run(board, task):
    op = task["op"]
    payload = "list"
    if op in ("s", "d"):
        name = task["title"].strip().encode()
        if not 0 < len(name) <= 95:
            raise ValueError("请输入标题，最多约 31 个汉字")
        payload = "|".join(map(str, [op, task["id"], task["revision"], task["minutes"],
                                     task["due"], int(time.time()), name.hex()]))
    lines = exchange(board, payload)
    if lines[-1] != "ok":
        raise ValueError({"full":"设备任务已满，请先删除一项", "clock":"设备校时失败",
                          "changed":"任务已变化，请刷新后重新选择"}.get(lines[-1], "设备未保存，请刷新后检查"))
    rows = []
    for line in lines[:-1]:
        _, index, rev, mins, due, name, *done = line.split("|")
        rows.append(dict(id=int(index), revision=int(rev), minutes=int(mins), due=int(due),
                         title=bytes.fromhex(name).decode(), done=done == ["1"]))
    return {"rows": rows}


if __name__ == "__main__":
    try:
        print(json.dumps(run(sys.argv[1], json.load(sys.stdin))))
    except TimeoutError:
        print(json.dumps({"error":"未收到确认，请先刷新，检查固件及后台是否已更新"}))
    except OSError:
        print(json.dumps({"error":"串口被占用或设备断开，请检查连接"}))
    except ValueError as exc:
        print(json.dumps({"error":str(exc)}))
