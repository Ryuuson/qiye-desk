"""Headless USB voice companion. The screen owns confirmation and execution."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import ctypes
from pathlib import Path
import re
import subprocess
import sys
import time

import pc_companion as pc
from qiye_agent import Session, Model


def frames(key, payload, kind=2):
    for offset in range(0, len(payload), 96):
        yield f"@QV{kind}|{key}|{offset}|{payload[offset:offset+96].hex()}\n".encode()
    yield f"@QV{kind+1}|{key}|{len(payload)}\n".encode()


def build_reply(session, model, key, text, db):
    answer = session.ask(text, db, model)
    items, session.pending = session.pending, []
    answer = answer.replace("计划预览 · 尚未执行\n", "").replace("「", "[").replace("」", "]")
    fields = [answer] + [f"@QA|{key}|{item.payload}" for item in items]
    packet = ("\0".join(fields) + "\0").encode()
    if len(items) > 4 or len(packet) > 3072 or "\0" in answer:
        spoken = "内容太多，请分开说。"
        return spoken.encode() + b"\0", spoken
    if items:
        spoken = f"有{len(items)}项操作，请在屏幕上确认。"
    else:
        spoken = answer.splitlines()[0] if answer else "请重新说一次。"
        if len(spoken) > 32:
            spoken = re.split("[。！？]", spoken)[0]
            if len(spoken) > 32:
                spoken = "结果已显示在屏幕上。"
    return packet, spoken


def synthesize(text):
    # Pass spoken text only as UTF-8 data to a fixed local speech script.
    proc = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
                           "-File", str(Path(__file__).with_name("voice_reply.ps1"))],
                          input=text.encode(), capture_output=True, timeout=12,
                          creationflags=subprocess.CREATE_NO_WINDOW)
    return proc.stdout if proc.returncode == 0 and 2000 <= len(proc.stdout) <= 80000 else b""


class VoiceAgent:
    def __init__(self, model, stopped):
        self.model = model
        self.stopped = stopped
        self.pool = ThreadPoolExecutor(max_workers=2)
        self.disconnect()

    def disconnect(self):
        self.session = Session()
        self.key = None
        self.request = self.speech = None
        self.out = iter(())

    def ask(self, session, key, text):
        with closing(pc.database()) as db:
            return build_reply(session, self.model, key, text, db)

    def receive(self, line):
        question = re.fullmatch(rb"@QV1\|([0-9a-f]{8})\|([0-9a-f]{2,720})", line.strip())
        receipt = re.fullmatch(rb"@QV6\|([0-9a-f]{8})\|([0-4])\|([01])", line.strip())
        if not (question or receipt):
            return
        key = (question or receipt)[1].decode()
        if key == self.key:
            return
        if question:
            try:
                text = bytes.fromhex(question[2].decode()).decode()
            except ValueError:
                return
            self.request = self.pool.submit(self.ask, self.session, key, text)
            self.speech = None
        else:
            count = int(receipt[2])
            spoken = f"已完成{count}项操作。" + ("请查看屏幕上的提示。" if receipt[3]==b"1" else "")
            self.request = None
            self.speech = self.pool.submit(synthesize, spoken)
        self.key = key
        self.out = iter(())

    def transmit(self, link):
        if self.request and self.request.done():
            if self.request.exception():
                spoken = "处理失败，请再说一次。"
                packet = spoken.encode() + b"\0"
            else:
                packet, spoken = self.request.result()
            self.request = None
            self.out = frames(self.key, packet)
            self.speech = self.pool.submit(synthesize, spoken)
        for _ in range(5):
            frame = next(self.out, None)
            if not frame:
                if self.speech and self.speech.done():
                    audio = b"" if self.speech.exception() else self.speech.result()
                    self.speech = None
                    if audio:
                        self.out = frames(self.key, audio, 4)
                break
            link.write(frame)


def main():
    from ctypes import wintypes as w
    import tkinter as tk
    from tkinter import messagebox, simpledialog
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateEventW.argtypes = (w.LPVOID, w.BOOL, w.BOOL, w.LPCWSTR)
    kernel.CreateEventW.restype = w.HANDLE
    event = w.HANDLE(kernel.CreateEventW(None, True, False, r"Local\QiyeVoiceStop"))
    running = ctypes.get_last_error() == 183
    if "--stop" in sys.argv:
        if running:
            kernel.SetEvent(event)
        return
    root = tk.Tk()
    root.withdraw()
    if running:
        messagebox.showinfo("栖页", "语音后台已启动，请在屏幕上点助手。")
        return
    model = Model.configured()
    if not model:
        key = simpledialog.askstring("栖页语音后台", "输入 DeepSeek API Key，仅在本次后台运行期间使用。\n"
                                     "智能助手会把识别文字发给模型。启动后请在屏幕上操作。", show="*")
        if not key or not key.strip():
            return
        model = Model(key.strip())
    root.destroy()
    def stopped():
        return kernel.WaitForSingleObject(event, 0) == 0
    voice = VoiceAgent(model, stopped)
    with closing(pc.database()) as db:
        while not stopped():
            try:
                pc.monitor(db, "auto", voice=voice)
            except (SystemExit, OSError):
                kernel.WaitForSingleObject(event, 2000)
    voice.pool.shutdown(wait=False, cancel_futures=True)


if __name__ == "__main__":
    main()
