"""Configure the paired 4.2-inch screen through its normal gateway settings API."""
import ipaddress
import socket
import sys

import requests
import serial
from usb42 import board_link, exchange


def configure():
    link = board_link()
    if not link:
        sys.exit("请用 USB 数据线连接 4.2 寸反射屏。")
    with link:
        ip = exchange(link, b"ip")
    if not ip or ip == b"-":
        sys.exit("未获取反射屏 IP，请先在控制中心完成 USB 配网。")
    board = str(ipaddress.IPv4Address(ip.decode("ascii")))
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.connect((board, 80))
        host = sock.getsockname()[0]
    target = f"http://{host}:18080"
    url = f"http://{board}/api/gateway"
    print(f"4.2 寸反射屏 {board}   本机网关 {target}")
    with requests.Session() as http:
        http.trust_env = False
        try:
            health = http.get(target + "/health", timeout=4).json()
            if health.get("service") != "esp32-ai-desktop-gateway":
                sys.exit("18080 端口未运行栖页网关。")
        except requests.RequestException:
            sys.exit(f"请在控制中心选择 {host} 并启动反射屏语音网关。")
        current = http.get(url, timeout=4).json()["url"]
        if current == target:
            print("当前地址正确，无需更改。")
            return
        print("原网关", current)
        result = http.post(url, json={"ip": host, "port": 18080}, timeout=5)
        if result.status_code == 403:
            sys.exit("请在反射屏首页双击 BOOT，短按 KEY 选网页入口，长按 KEY 进入，保持页面并再运行一次。")
        result.raise_for_status()
        if http.get(url, timeout=4).json()["url"] != target:
            sys.exit("地址未保存，请检查反射屏。")
        print("网关已保存并回读确认。回到 AI 问答即可使用，无需重启。")


if __name__ == "__main__":
    try:
        configure()
    except serial.SerialException:
        sys.exit("反射屏串口被占用，请先结束其他 USB 操作。")
    except (OSError, ValueError, KeyError) as exc:
        sys.exit(f"通信失败，请检查热点能否互访。{exc}")
