"""Local Mandarin speech-to-text service for the Qiye ESP32."""

import argparse
import io
import json
import os
import re
import socket
import sys
import time
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.error import URLError
from urllib.request import ProxyHandler, Request, build_opener


ROOT = Path(__file__).resolve().parent
RUNTIME = ROOT / ".debug-tools" / "vosk-runtime"
DEFAULT_MODEL = ROOT / ".debug-tools" / "voice-models" / "vosk-model-small-cn-0.22"
SAMPLE_RATE = 16000
MAX_WAV_BYTES = 44 + SAMPLE_RATE * 2 * 10
MAX_TEXT_BYTES = 360
DEVICE_IP = "192.168.4.1"
DEVICE_GATEWAY_PORT = 8765


def read_pcm(payload):
    with wave.open(io.BytesIO(payload), "rb") as stream:
        if (stream.getnchannels(), stream.getsampwidth(), stream.getframerate()) != (1, 2, SAMPLE_RATE):
            raise ValueError("Expected mono 16 kHz 16-bit PCM WAV")
        frames = stream.getnframes()
        if not SAMPLE_RATE // 4 <= frames <= SAMPLE_RATE * 10:
            raise ValueError("Expected between 0.25 and 10 seconds of audio")
        pcm = stream.readframes(frames)
        if len(pcm) != frames * 2:
            raise ValueError("Truncated audio")
        return pcm


def recognizer(model, vosk):
    def transcribe(pcm):
        session = vosk.KaldiRecognizer(model, SAMPLE_RATE)
        segments = []
        for offset in range(0, len(pcm), 8000):
            if session.AcceptWaveform(pcm[offset:offset+8000]):
                segments.append(json.loads(session.Result())["text"])
        segments.append(json.loads(session.FinalResult())["text"])
        text = " ".join(segment for segment in segments if segment).strip()
        return re.sub(r"(?<=[\u3400-\u9fff])\s+(?=[\u3400-\u9fff])", "", text)

    return transcribe


def handler_for(transcribe):
    class Handler(BaseHTTPRequestHandler):
        def reply(self, status, text=""):
            body = text.encode("utf-8")[:MAX_TEXT_BYTES].decode("utf-8", "ignore").encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "text/plain; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Qiye-Unix-Time", str(int(time.time())))
            self.end_headers()
            if body:
                self.wfile.write(body)

        def do_GET(self):
            if self.path == "/health":
                self.reply(200, "ready")
            else:
                self.reply(404)

        def do_POST(self):
            if self.path != "/transcribe":
                self.reply(404)
                return
            if self.headers.get_content_type() != "audio/wav":
                self.reply(415, "Expected audio/wav")
                return
            length = self.headers.get("Content-Length", "")
            if not length.isdecimal() or len(length) > 6 or not 44 <= int(length) <= MAX_WAV_BYTES:
                self.reply(413, "Invalid audio length")
                return
            self.connection.settimeout(8)
            try:
                pcm = read_pcm(self.rfile.read(int(length)))
            except (ValueError, wave.Error, EOFError):
                self.reply(422, "Invalid WAV")
                return
            except TimeoutError:
                self.reply(408, "Upload timed out")
                return
            text = transcribe(pcm)
            self.reply(200 if text else 204, text)

    return Handler


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=DEVICE_GATEWAY_PORT)
    parser.add_argument("--model", type=Path, default=DEFAULT_MODEL)
    parser.add_argument("--device", action="store_true",
                        help="Register this gateway with Qiye over the QIYE-Desk hotspot")
    args = parser.parse_args()
    if args.device:
        if args.port != DEVICE_GATEWAY_PORT:
            parser.error(f"--device requires port {DEVICE_GATEWAY_PORT}, as configured in the firmware")
        try:
            with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
                route.connect((DEVICE_IP, 80))
                args.bind = route.getsockname()[0]
        except OSError as error:
            parser.exit(2, f"无法连接栖页热点：{error}\n")
        if not args.bind.startswith("192.168.4.") or args.bind == DEVICE_IP:
            parser.exit(2, "请打开栖页，把电脑连到 QIYE-Desk（密码 qiye2026），再重新运行此命令。\n")
    if not args.model.is_dir():
        parser.exit(2, f"Missing Vosk model: {args.model}\n")
    if RUNTIME.is_dir():
        sys.path.insert(0, str(RUNTIME))
    import vosk

    vosk.SetLogLevel(-1)
    # The Windows Vosk DLL cannot open a model via a non-ASCII absolute path.
    os.chdir(args.model)
    engine = recognizer(vosk.Model("."), vosk)
    with ThreadingHTTPServer((args.bind, args.port), handler_for(engine)) as server:
        if args.device:
            request = Request(f"http://{DEVICE_IP}/api/voice/gateway", data=b"enabled=1")
            try:
                with build_opener(ProxyHandler({})).open(request, timeout=4) as response:
                    configured_ip = response.read().decode().strip()
            except (OSError, URLError) as error:
                parser.exit(2, f"栖页语音设置未写入。请确认热点已连接、板子已启动。\n{error}\n")
            if configured_ip != args.bind:
                parser.exit(2, "板子返回的电脑地址与服务地址不一致，请检查热点连接后重试。\n")
            print(f"栖页语音已就绪（{configured_ip}:{args.port}）。"
                  "保持窗口打开，在板上进入「AI助手」，点「局域网识别」后按住说话。", flush=True)
            print(f"板上可点「返回对话」切回云端。如需解除网关配置，请打开 http://{DEVICE_IP}/voice。",
                  flush=True)
        else:
            print(f"Qiye voice gateway listening on {args.bind}:{args.port}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
