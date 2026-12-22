"""通过栖页 USB 串口更新板载 TF 卡的奶蛙动画。"""
from pathlib import Path
import sys
import time
import zlib

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / ".debug-tools/esptool-py"))
import serial
from serial.tools.list_ports import comports

PET = ROOT / "assets/pet/naifrog/TF卡资源/qiye/pet"
STATES = ("idle", "task", "focus", "listening", "thinking", "speaking")
MAC = "b8:1f:3f:d6:33:3c"


def package(root=PET):
    files, counts = [], []
    for state in STATES:
        frames = sorted((root / state).glob("*.rgba"))
        if not 1 <= len(frames) <= 60 or any(
            path.name != f"{i:02d}.rgba" or path.stat().st_size != 39936
            for i, path in enumerate(frames)
        ):
            raise SystemExit(f"{state} 的帧序号或大小不正确")
        counts.append(len(frames))
        files.extend(frames)
    for name in ("format.json", "LICENSE.txt", "SOURCE.txt"):
        path = root / name
        if not 1 <= path.stat().st_size <= 4096:
            raise SystemExit(f"{name} 不符合设备 USB 传输的 1 至 4096 字节要求，请使用读卡器复制完整角色。")
        files.append(path)
    return counts, [(path, path.read_bytes()) for path in files]


def reply(link, expected):
    until = time.monotonic() + 8
    while time.monotonic() < until:
        line = link.readline().decode("ascii", "ignore").strip()
        if "@PET|" not in line:
            continue
        kind, _, details = line.split("@PET|", 1)[1].partition("|")
        if kind != expected:
            raise SystemExit(f"主板响应异常 {kind} {details}")
        return details
    raise SystemExit(f"等待 {expected} 超时，请检查连接和固件版本")


def send(link, command, expected):
    link.write(f"@PET|{command}\n".encode("ascii"))
    return reply(link, expected)


def status(link):
    size, ready, *frames = map(int, send(link, "INFO", "INFO").split("|"))
    if not size:
        raise SystemExit("TF 卡未挂载。请关机检查卡片后再开机。")
    print(f"TF 卡 {size/1e9:.2f} GB，{len(frames)} 种动作的帧数 {frames}", flush=True)
    return ready, frames


def upload(link, counts, files):
    command = "BEGIN|" + ",".join(map(str, counts))
    block, stage = send(link, command, "READY").split("|")
    print(f"写入临时目录 {stage}", flush=True)
    for i, (path, data) in enumerate(files):
        link.write(f"@PET|FILE|{i}|{len(data)}|{zlib.crc32(data):08x}\n".encode("ascii"))
        for pos in range(0, len(data), int(block)):
            if int(reply(link, "NEXT")) != pos:
                raise SystemExit("分块位置不一致，停止传输")
            link.write(data[pos:pos + int(block)])
        if int(reply(link, "OK")) != i:
            raise SystemExit("文件序号不一致，停止传输")
        if (i + 1) % 10 == 0 or i + 1 == len(files):
            print(f"已写入并读回校验 {i + 1}/{len(files)}  {path.name}", flush=True)
    backup = send(link, "APPLY", "APPLIED")
    print(f"已切换资源，原目录备份 {backup}", flush=True)
    ready, actual = status(link)
    # INFO also reports optional poses after the six transferred by BEGIN.
    if not ready or actual[:len(counts)] != counts:
        raise SystemExit("新资源已写入，播放器未能完整加载，请检查设备")
    print("播放器已加载，更新完成。")


def project_board():
    target = next((p.device for p in comports() if (p.vid, p.pid) == (0x303A, 0x1001)
                   and (p.serial_number or "").lower() == MAC), None)
    if not target:
        raise SystemExit("找不到项目指定的栖页主板")
    print(f"已定位 {target}  {MAC}")
    link = serial.Serial(baudrate=115200, timeout=0.5, write_timeout=2)
    link.port = target
    link.dtr = link.rts = False
    return link


def main():
    with project_board() as link:
        link.reset_input_buffer()
        status(link)
        if sys.argv[1:] == ["--write"]:
            upload(link, *package())


if __name__ == "__main__":
    main()
