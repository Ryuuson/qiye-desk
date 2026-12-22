"""Headless USB voice companion. The screen owns confirmation and execution."""
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
import argparse
import io
import os
import wave
import ctypes
import json
from pathlib import Path
import re
import subprocess
import sys
import time

import pc_companion as pc
import cosyvoice_tts
from qiye_agent import Session, Model, CONFIRM_TIMEOUT_SECONDS

REPLY_TIMEOUT_SECONDS = 45
RECEIPT_GRACE_SECONDS = 5  # Two USB polling cycles, never extends the touch deadline.


def frames(key, payload, kind=2):
    for offset in range(0, len(payload), 96):
        yield f"@QV{kind}|{key}|{offset}|{payload[offset:offset+96].hex()}\n".encode()
    yield f"@QV{kind+1}|{key}|{len(payload)}\n".encode()


def speakable(text):
    """Screen copy may include formatting or diagnostics; speech stays clean and short."""
    text = re.sub(r"```.*?```", "", text, flags=re.S)
    text = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", text)
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    text = re.sub(r"[*_`~#>]", "", text)
    text = re.sub(r"HTTP\s*\d+|Traceback|Exception|错误码|API\s*Key", "刚才没连上", text, flags=re.I)
    return re.sub(r"\s+", " ", text).strip()


def spoken_summary(answer):
    spoken = speakable(answer.splitlines()[0] if answer else "") or "请重新说一次。"
    if len(spoken) > 32:
        spoken = re.split("[。！？；]", spoken)[0]
        if len(spoken) > 32:
            lead = re.split("[，：]", spoken)[0]
            spoken = lead + "，详情请看屏幕。" if 6 <= len(lead) <= 23 else "结果已显示在屏幕上。"
    return spoken


def build_reply(session, model, key, text, db):
    reply = session.ask(text, db, model)
    answer, items, hint = reply.text, reply.actions, reply.speech
    answer = answer.replace("计划预览 · 尚未执行\n", "").replace("「", "[").replace("」", "]")
    screen = "请补充\n" + answer if reply.kind == "clarification" else answer
    fields = [screen] + [f"@QA|{key}|{item.payload}" for item in items]
    packet = ("\0".join(fields) + "\0").encode()
    if len(items) > 4 or len(packet) > 3072 or "\0" in answer:
        session.cancel("oversize")
        spoken = "内容太多，请分开说。"
        return spoken.encode() + b"\0", spoken
    if items:
        spoken = f"有{len(items)}项操作，请在屏幕上确认。"
    elif hint:
        spoken = speakable(hint)
        if len(spoken) > 48:
            spoken = re.split("[。！？；]", spoken)[0] or spoken[:48]
    else:
        spoken = spoken_summary(answer)
    return packet, spoken


def synthesize(text):
    # Try cached/CosyVoice cloned voice first; fall back to local Windows SAPI.
    cloud = cosyvoice_tts.synthesize_pcm_u8(text)
    if 2000 <= len(cloud) <= 80000:
        return cloud
    # Pass spoken text only as UTF-8 data to a fixed local speech script.
    try:
        proc = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
                               "-File", str(Path(__file__).with_name("voice_reply.ps1"))],
                              input=text.encode(), capture_output=True, timeout=12,
                              creationflags=subprocess.CREATE_NO_WINDOW)
    except (OSError, subprocess.SubprocessError) as exc:
        cosyvoice_tts.log_tts(f"sapi error: {type(exc).__name__}: {exc}")
        return b""
    if proc.returncode == 0 and len(proc.stdout) >= 2000:
        audio = proc.stdout[:80000]
        cosyvoice_tts.log_tts(f"sapi fallback ok: {len(audio)}B raw={len(proc.stdout)}B")
        return audio
    cosyvoice_tts.log_tts(f"sapi fail: rc={proc.returncode} len={len(proc.stdout)}")
    return b""


def usb_asr(pcm):
    """Use the same Bailian adapter as the reflective display, without an HTTP listener."""
    import gateway_server
    buf = io.BytesIO()
    with wave.open(buf, "wb") as wav:
        wav.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
        wav.writeframes(pcm)
    status, body, _ = gateway_server.bailian_asr(buf.getvalue())
    if status in (401, 403):
        return "\x01请检查电脑端百炼密钥和语音权限"
    if status != 200:
        return f"\x01百炼语音识别失败 HTTP {status}"
    text = json.loads(body)["text"].strip()
    if len(text.encode()) > 360:
        return "\x01这句话太长，请分开说"
    return text


class VoiceAgent:
    """Only the current (connection generation, request number, key) may publish."""
    def __init__(self, model, stopped, *, clock=None, confirm_timeout=CONFIRM_TIMEOUT_SECONDS, pool=None):
        self.model = model
        gateway = Path(__file__).resolve().parents[1] / "ai-desktop-terminal" / "gateway"
        self.usb_asr = bool(os.getenv("DASHSCOPE_API_KEY") and (gateway / "gateway_server.py").is_file())
        if self.usb_asr and str(gateway) not in sys.path:
            sys.path.insert(0, str(gateway))
        self.stopped = stopped
        self.clock = clock or time.monotonic
        self.confirm_timeout = confirm_timeout
        self.pool = pool or ThreadPoolExecutor(max_workers=2)
        self.generation = 0
        self.sequence = 0
        self.seen_questions = deque(maxlen=256)
        self.seen_receipts = deque(maxlen=256)
        self.plan_keys = deque(maxlen=256)
        # Random legacy keys are ambiguous after an unacknowledged plan is retired.
        self.legacy_safe = True
        self.session = Session(confirm_timeout, self.clock)
        self.disconnect()

    def _stop_output(self):
        self.request = self.speech = None
        self.out = iter(())
        self.request_token = self.speech_token = self.out_token = None
        self.preview_key = None
        self.request_since = None

    def _retire_plan(self):
        self.late_receipt = None
        if self.session.plan_key:
            self.legacy_safe = False
        self.session.cancel()

    def disconnect(self):
        self.asr_job = self.asr_key = None
        self.pcm = bytearray()
        self._retire_plan()
        self.generation += 1
        self.sequence += 1
        self.key = None
        self.token = (self.generation, self.sequence, None)
        self._stop_output()

    def ask(self, session, key, text):
        with closing(pc.database()) as db:
            packet, spoken = build_reply(session, self.model, key, text, db)
        return session, packet, spoken

    def _expire(self):
        if self.late_receipt and self.clock() >= self.late_receipt[2]:
            self.late_receipt = None
        if self.request_since is not None and self.clock() - self.request_since >= REPLY_TIMEOUT_SECONDS:
            self._retire_plan()
            self.sequence += 1
            self.token = (self.generation, self.sequence, self.key)
            self._stop_output()
            spoken = "等待回答已超时，未执行操作。"
            self.out, self.out_token = frames(self.key, spoken.encode() + b"\0"), self.token
            return
        if self.session.deadline is not None and self.clock() >= self.session.deadline:
            if self.session.plan_key:
                self.legacy_safe = False
                until = self.session.deadline + RECEIPT_GRACE_SECONDS
                if self.modern and self.clock() < until:
                    self.late_receipt = (self.session.plan_key, len(self.session.pending), until)
            self.session.expire()
            self.sequence += 1
            self.token = (self.generation, self.sequence, self.key)
            self._stop_output()

    def _audio(self, line):
        match = re.fullmatch(rb"@QV([89])\|([0-9a-f]{8})\|(\d{1,6})(?:\|([0-9a-f]{2,768}))?", line.strip())
        if not match or not self.usb_asr:
            return
        key, offset = match[2].decode(), int(match[3])
        if match[1] == b"8" and offset == 0:
            self.asr_key, self.asr_job = key, None
            self.pcm.clear()
        if self.asr_key != key:
            return
        if match[1] == b"8":
            if match[4] and len(match[4]) % 4 == 0 and offset == len(self.pcm) and offset+len(match[4])//2 <= 320000:
                self.pcm.extend(bytes.fromhex(match[4].decode()))
            return
        if offset != len(self.pcm) or offset < 8000:
            self.asr_job = self.pool.submit(str, "\x01录音传输不完整，请再说一次")
        else:
            self.asr_job = self.pool.submit(usb_asr, bytes(self.pcm))
        self.pcm.clear()

    def receive(self, line):
        if line.startswith(b"[VOICE]"):
            cosyvoice_tts.log_tts(line.decode("ascii", "replace").strip())
            return
        if line.startswith((b"@QV8|", b"@QV9|")):
            self._audio(line)
            return
        self._expire()
        question = re.fullmatch(rb"@QV1\|([0-9a-f]{8})\|([0-9a-f]{2,720})(\|2)?", line.strip())
        receipt = re.fullmatch(rb"@QV6\|([0-9a-f]{8})\|([0-4])\|([01])(?:\|([0-9a-f]{8}))?", line.strip())
        invalid = re.fullmatch(rb"@QV7\|([0-9a-f]{8})\|(cancel|exit|disconnect|timeout)", line.strip())
        if invalid:
            if invalid[1].decode() == self.key:
                self._retire_plan()
                self.sequence += 1
                self.token = (self.generation, self.sequence, None)
                self.key = None
                self._stop_output()
            return
        if question:
            key = question[1].decode()
            if key == "00000000" or key in self.seen_questions or key in self.seen_receipts:
                return
            try:
                text = bytes.fromhex(question[2].decode()).decode()
            except ValueError:
                return
            if "\0" in text:
                return
            self.seen_questions.append(key)
            self.modern = bool(question[3])
            self.late_receipt = None
            if self.session.plan_key:
                self.legacy_safe = False
            # Keep the committed clarification/topic, discard any previous proposal.
            work = self.session.snapshot()
            # An overlapping question must not inherit the context of an older turn
            # whose replacement has not finished yet. Only committed turns continue.
            self.session.cancel("new_request")
            self.sequence += 1
            self.key = key
            self.token = (self.generation, self.sequence, key)
            self._stop_output()
            self.request_since = self.clock()
            self.request_token = self.token
            self.request = self.pool.submit(self.ask, work, key, text)
            return
        if not receipt:
            return
        key, done, failed = receipt[1].decode(), int(receipt[2]), receipt[3] == b"1"
        if key in self.seen_receipts or not (self.session.plan_key or self.late_receipt):
            return
        audio_key = receipt[4].decode() if receipt[4] else key
        if self.modern != bool(receipt[4]):
            return
        if self.modern and (key != self.key or audio_key in ("00000000", key)):
            return
        if key != self.session.plan_key and not self.late_receipt:
            if not self.legacy_safe or key in self.plan_keys or key in self.seen_questions:
                return
        if self.late_receipt:
            plan_key, total, _ = self.late_receipt
            if key != plan_key:
                return
            reply = Session.receipt_text(total, done, failed)
        else:
            reply = self.session.receipt(self.session.plan_key, done, failed)
        if reply is None:
            return
        self.late_receipt = None
        self.seen_receipts.append(key)
        self.sequence += 1
        self.key = audio_key
        self.token = (self.generation, self.sequence, audio_key)
        self._stop_output()
        self.speech_token = self.token
        self.speech = self.pool.submit(synthesize, reply.text)

    def transmit(self, link):
        if self.asr_job and self.asr_job.done():
            text = "\x01语音识别失败，请检查电脑网络" if self.asr_job.exception() else self.asr_job.result()
            for part in frames(self.asr_key, text.encode(), 8):
                link.write(part)
            self.asr_job = self.asr_key = None
        self._expire()
        if self.request and self.request.done():
            request, token = self.request, self.request_token
            self.request = None
            self.request_since = None
            if token != self.token:
                return
            if request.exception():
                self.session.cancel("error")
                spoken = "处理失败，未执行操作，请再说一次。"
                packet = spoken.encode() + b"\0"
            else:
                work, packet, spoken = request.result()
                self.session = work
                # Context time starts at publication, not at the model call's start.
                self.session.deadline = self.clock() + self.confirm_timeout
            self.out, self.out_token = frames(self.key, packet), self.token
            self.preview_key = self.key if self.session.pending else None
            self.speech_token = self.token
            self.speech = self.pool.submit(synthesize, spoken)
        # Keep audio bursts gentle so ESP32 serial reads never drop a frame mid-redraw.
        for _ in range(3):
            if self.out_token is not None and self.out_token != self.token:
                self.out = iter(())
            frame = next(self.out, None)
            if not frame:
                if self.speech and self.speech.done():
                    speech, token = self.speech, self.speech_token
                    self.speech = None
                    audio = b"" if speech.exception() else speech.result()
                    if not audio:
                        cosyvoice_tts.log_tts("no audio generated")
                    if audio and token == self.token:
                        self.out, self.out_token = frames(self.key, audio, 4), self.token
                break
            link.write(frame)
            if frame.startswith(b"@QV5|"):
                cosyvoice_tts.log_tts("USB sent %d bytes" % int(frame.split(b"|")[-1]))
            if self.preview_key and frame.startswith(b"@QV3|"):
                self.session.bind_plan(self.preview_key)
                self.plan_keys.append(self.preview_key)
                self.preview_key = None


def environment_samples(engine, sampler, watcher, stopped):
    """Only v1 snapshots reach the existing local notice policy."""
    while not stopped():
        sample = sampler.snapshot()
        if watcher:
            job = watcher.job_state()
            if job:
                sample["job"] = job
        yield json.dumps(engine.update(sample))
        time.sleep(2)


def start_environment(stopped, pid):
    sys.path.insert(0, str(pc.ROOT.parent))
    from modules.context_engine.context_engine import ContextEngine
    from modules.context_engine.sampler import WindowsSampler, JobWatcher
    engine = ContextEngine(mode="live")
    sampler = WindowsSampler(tolerance_px=engine.fullscreen_tolerance)
    watcher = JobWatcher(pid) if pid else None
    return pc.ContextReader(environment_samples(engine, sampler, watcher, stopped))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stop", action="store_true")
    parser.add_argument("--context", action="store_true", help="启用本地环境感知和静默提醒")
    parser.add_argument("--watch-pid", type=int, help="同时跟踪指定测试进程")
    args = parser.parse_args()
    if args.watch_pid is not None and (not args.context or args.watch_pid < 1):
        parser.error("--watch-pid 需要 --context 和正整数 PID")
    from ctypes import wintypes as w
    import tkinter as tk
    from tkinter import messagebox, simpledialog
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateEventW.argtypes = (w.LPVOID, w.BOOL, w.BOOL, w.LPCWSTR)
    kernel.CreateEventW.restype = w.HANDLE
    event = w.HANDLE(kernel.CreateEventW(None, True, False, r"Local\QiyeVoiceStop"))
    running = ctypes.get_last_error() == 183
    if args.stop:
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
    context = start_environment(stopped, args.watch_pid) if args.context else None
    with closing(pc.database()) as db:
        while not stopped():
            try:
                pc.monitor(db, "auto", voice=voice, context=context)
            except (SystemExit, OSError):
                kernel.WaitForSingleObject(event, 2000)
    voice.pool.shutdown(wait=False, cancel_futures=True)


if __name__ == "__main__":
    main()
