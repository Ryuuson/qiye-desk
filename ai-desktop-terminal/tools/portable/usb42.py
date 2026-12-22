"""One request to the team's 4.2-inch display. Never retry a write."""
import json
import ipaddress
import sys
import time
import serial
from serial.tools.list_ports import comports

def board_link():
    device = next((p.device for p in comports()
                   if (p.serial_number or "").upper() == "44:B1:76:B8:6B:CC"), None)
    if not device:
        return None
    link = serial.Serial(baudrate=115200, timeout=0.3, write_timeout=1)
    link.port = device
    link.dtr = link.rts = False
    return link


def exchange(link, action, fields=b"", timeout=2):
    cmd = b"@Q42|" + action
    prefix = cmd + b"|"
    link.reset_input_buffer()
    link.write(b"\n" + cmd + fields + b"\n")
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = link.readline(512)
        if prefix in line and line.endswith(b"\n"):
            return line.split(prefix, 1)[1].strip()
    return None


def wifi(link, settings):
    ssid, password = (value.encode("utf-8") for value in settings)
    if not 1 <= len(ssid) <= 32 or b"\0" in ssid:
        return "Wi-Fi 名称应为 1–32 个 UTF-8 字节"
    if password and not (8 <= len(password) <= 63 or
                         len(password) == 64 and all(c in b"0123456789abcdefABCDEF" for c in password)):
        return "密码应为 8–63 字节或 64 位十六进制密钥，开放网络请留空"
    with link:
        # Probe before sending credentials. Never retry the write on a lost ACK.
        if exchange(link, b"ip") is None:
            return "未检测到配网接口，请先更新 4.2 寸固件"
        fields = ("|" + ssid.hex() + "|" + password.hex()).encode("ascii")
        result = exchange(link, b"wifi", fields, 4)
        if result is None:
            return "未收到保存确认，请在反射屏的网页入口检查联网状态"
        if result != b"ESP_OK":
            return "保存失败，请检查网络名称、密码长度和设备存储"
    time.sleep(2)
    deadline = time.monotonic() + 22
    while time.monotonic() < deadline:
        try:
            port = board_link()
            if port:
                with port:
                    ip = exchange(port, b"ip", timeout=1)
                if ip and ip != b"-":
                    return "已连接 Wi-Fi · " + str(ipaddress.IPv4Address(ip.decode("ascii")))
        except (serial.SerialException, OSError, ValueError):
            pass  # The USB device re-enumerates during restart.
        time.sleep(1)
    return "已保存，尚未获取 IP。请检查 2.4 GHz 热点和密码，或在网页入口查看"


def request(action):
    link = board_link()
    if not link:
        return "未找到 4.2 寸反射屏，请检查 USB 数据线"
    if action == "wifi":
        return wifi(link, json.loads(sys.stdin.buffer.read().decode("utf-8")))
    with link:
        result = exchange(link, action.encode(), b"|" + str(int(time.time())).encode(), 6)
    if result is None:
        return "未收到 USB 确认，请检查新版固件并刷新待办，避免重复写入"
    if action == "list":
        n, found = result.split(b"|")
        return f"USB 已连接 · 待办 {int(n)} 项 · " + ("「示例任务」在列" if found == b"1" else "暂无「示例任务」")
    if result == b"ESP_OK":
        return "已预置七天专注、任务、便签和奶蛙记录" if action == "seed" else "已安排 · 约 30 秒后提醒，响铃时长按 KEY 开始专注"
    if result == b"ESP_ERR_INVALID_STATE":
        return "请先结束正在进行或暂停的专注"
    if result == b"ESP_ERR_NO_MEM":
        return "任务已满，请先完成或删除一项"
    return "设备写入失败，请刷新待办"

if __name__ == "__main__":
    try:
        print(request(sys.argv[1]))
    except (serial.SerialException, OSError, ValueError):
        print("USB 通信异常，请关闭串口占用程序，重新连接后刷新待办")
