"""Optional CosyVoice (Alibaba Cloud Bailian) TTS backend with local cache.

Matches the project's existing voice_reply.ps1 contract:
8 kHz, mono, 8-bit unsigned PCM (no WAV header), 2000..80000 bytes.

Never stores API keys in the repository. Reads:
  - DASHSCOPE_API_KEY (required for cloud calls)
  - QIYE_VOICE_ID     (optional override; otherwise read from %LOCALAPPDATA%/Qiye/voice_config.json)
  - QIYE_TTS_MODEL    (optional; defaults to cosyvoice-v3.5-plus)

CLI usage:
  python firmware/cosyvoice_tts.py enroll <audio_url_or_local_file> [--prefix naifrog]
  python firmware/cosyvoice_tts.py test "圣诞快乐！陪我玩一会吧！"
"""
import argparse
import audioop
import base64
import hashlib
import json
import os
from pathlib import Path
import sys
import time
import wave

WS_URL = "wss://cn-beijing.maas.qianwenaiapi.com/api-ws/v1/inference"
HTTP_URL = "https://cn-beijing.maas.qianwenaiapi.com/api/v1"
DEFAULT_MODEL = "cosyvoice-v3.5-plus"
TARGET_RATE = 8000
MIN_BYTES = 2000
MAX_BYTES = 80000


def _local_dir() -> Path:
    base = os.getenv("LOCALAPPDATA") or str(Path.home() / ".local" / "share")
    d = Path(base) / "Qiye"
    d.mkdir(parents=True, exist_ok=True)
    return d


def _config_path() -> Path:
    return _local_dir() / "voice_config.json"


def _cache_dir() -> Path:
    d = _local_dir() / "tts_cache"
    d.mkdir(parents=True, exist_ok=True)
    return d


def log_tts(message: str) -> None:
    """Append lightweight TTS diagnostics without ever logging credentials."""
    try:
        log = _local_dir() / "tts.log"
        if log.exists() and log.stat().st_size > 256 * 1024:
            log.write_text("", encoding="utf-8")
        stamp = time.strftime("%Y-%m-%d %H:%M:%S")
        with log.open("a", encoding="utf-8") as fh:
            fh.write(f"[{stamp}] {message}\n")
    except OSError:
        pass


def load_voice_config() -> dict:
    p = _config_path()
    if p.exists():
        try:
            return json.loads(p.read_text(encoding="utf-8"))
        except Exception:
            return {}
    return {}


def save_voice_config(voice_id: str, model: str, prefix: str = "naifrog") -> Path:
    p = _config_path()
    p.write_text(
        json.dumps({"voice_id": voice_id, "model": model, "prefix": prefix}, ensure_ascii=False, indent=2),
        encoding="utf-8",
    )
    return p


def _configure_dashscope():
    import dashscope

    api_key = os.getenv("DASHSCOPE_API_KEY", "").strip()
    if not api_key:
        raise ValueError("DASHSCOPE_API_KEY environment variable not set.")
    dashscope.base_websocket_api_url = WS_URL
    dashscope.base_http_api_url = HTTP_URL
    dashscope.api_key = api_key
    return dashscope


def pcm16_to_pcm_u8_8k(pcm16: bytes, sample_rate: int = 16000) -> bytes:
    """Convert signed 16-bit mono PCM to 8 kHz unsigned 8-bit mono PCM."""
    raw = pcm16
    if sample_rate != TARGET_RATE:
        raw, _ = audioop.ratecv(raw, 2, 1, sample_rate, TARGET_RATE, None)
    pcm8_signed = audioop.lin2lin(raw, 2, 1)
    pcm8_unsigned = audioop.bias(pcm8_signed, 1, 128)
    return pcm8_unsigned[:MAX_BYTES]


def _pick_pcm_format(AudioFormat):
    # Prefer native 8 kHz 16-bit mono PCM; fall back to 16 kHz / 22.05 kHz.
    for attr, rate in (
        ("PCM_8000HZ_MONO_16BIT", 8000),
        ("PCM_16000HZ_MONO_16BIT", 16000),
        ("PCM_22050HZ_MONO_16BIT", 22050),
    ):
        fmt = getattr(AudioFormat, attr, None)
        if fmt is not None:
            return fmt, rate
    raise RuntimeError("No supported PCM AudioFormat found in dashscope.audio.tts_v2")


def _active_voice_and_model() -> tuple[str, str]:
    cfg = load_voice_config()
    voice_id = os.getenv("QIYE_VOICE_ID", "").strip() or str(cfg.get("voice_id", "")).strip()
    model = os.getenv("QIYE_TTS_MODEL", "").strip() or str(cfg.get("model", "")).strip() or DEFAULT_MODEL
    return voice_id, model


def _cache_file(model: str, voice_id: str, text: str) -> Path:
    digest = hashlib.sha1(f"{model}|{voice_id}|{text}".encode("utf-8")).hexdigest()[:20]
    return _cache_dir() / f"{digest}.pcm"


def synthesize_pcm_u8(text: str) -> bytes:
    """Return 8 kHz 8-bit unsigned mono PCM, or b'' to trigger local fallback."""
    clean = (text or "").strip()
    if not clean:
        return b""
    voice_id, model = _active_voice_and_model()
    if not voice_id:
        log_tts(f"skip cloud: no voice_id (len={len(clean)})")
        return b""

    cache = _cache_file(model, voice_id, clean)
    if cache.exists():
        cached = cache.read_bytes()
        if MIN_BYTES <= len(cached) <= MAX_BYTES:
            log_tts(f"cache hit: {len(cached)}B")
            return cached

    if not os.getenv("DASHSCOPE_API_KEY", "").strip():
        log_tts(f"skip cloud: no DASHSCOPE_API_KEY (len={len(clean)})")
        return b""

    last_err = ""
    for attempt in range(2):
        try:
            _configure_dashscope()
            from dashscope.audio.tts_v2 import AudioFormat, SpeechSynthesizer

            fmt, rate = _pick_pcm_format(AudioFormat)
            synthesizer = SpeechSynthesizer(model=model, voice=voice_id, format=fmt)
            pcm16 = synthesizer.call(clean)
            if not pcm16:
                last_err = "empty pcm16"
            else:
                audio = pcm16_to_pcm_u8_8k(pcm16, rate)
                if MIN_BYTES <= len(audio) <= MAX_BYTES:
                    cache.write_bytes(audio)
                    log_tts(f"cloud ok: {len(audio)}B attempt={attempt+1} rate={rate}")
                    return audio
                last_err = f"bad len={len(audio)}"
        except Exception as exc:
            last_err = type(exc).__name__
            print(f"[TTS] CosyVoice fallback ({exc})", file=sys.stderr)
        if attempt == 0:
            time.sleep(0.35)
    log_tts(f"cloud fail: {last_err}")
    return b""


def enroll(source: str, prefix: str = "naifrog", model: str = DEFAULT_MODEL) -> str:
    """Create a custom CosyVoice voice from a public URL or local audio file."""
    _configure_dashscope()
    from dashscope.audio.tts_v2 import VoiceEnrollmentService

    if source.startswith(("http://", "https://")):
        url = source
    else:
        path = Path(source)
        if not path.exists():
            raise FileNotFoundError(path)
        mime = "audio/mpeg" if path.suffix.lower() == ".mp3" else "audio/wav"
        b64 = base64.b64encode(path.read_bytes()).decode("ascii")
        url = f"data:{mime};base64,{b64}"

    service = VoiceEnrollmentService()
    voice_id = service.create_voice(target_model=model, prefix=prefix, url=url)
    print(f"Submitted. Request ID: {service.get_last_request_id()}")
    print(f"Voice ID: {voice_id}")

    for attempt in range(30):
        info = service.query_voice(voice_id=voice_id)
        status = info.get("status")
        print(f"Attempt {attempt + 1}/30: status = {status}")
        if status == "OK":
            cfg_path = save_voice_config(voice_id, model, prefix)
            print(f"Ready! Saved config to {cfg_path}")
            return voice_id
        if status == "UNDEPLOYED":
            raise RuntimeError(f"Voice processing failed: {voice_id}")
        time.sleep(10)
    raise TimeoutError(f"Timed out waiting for voice: {voice_id}")


def list_voices(prefix: str = ""):
    """List custom voices under the current Bailian account."""
    _configure_dashscope()
    from dashscope.audio.tts_v2 import VoiceEnrollmentService

    service = VoiceEnrollmentService()
    voices = service.list_voices(prefix=prefix or None)
    if not voices:
        print("No custom voices found.")
        return []
    for item in voices:
        vid = item.get("voice_id", "")
        status = item.get("status", "")
        model = item.get("target_model", "")
        print(f"{vid}  [{status}]  {model}")
    return voices


def main():
    parser = argparse.ArgumentParser(description="Qiye CosyVoice v3.5 TTS helper")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_list = sub.add_parser("list", help="List custom voices (including ones created in web console)")
    p_list.add_argument("--prefix", default="", help="Optional prefix filter")

    p_set = sub.add_parser("set", help="Save an existing web-console voice_id locally")
    p_set.add_argument("voice_id", help="Full voice ID from Bailian console (cosyvoice-v3.5-plus-bailian-...)")
    p_set.add_argument("--model", default=os.getenv("QIYE_TTS_MODEL", DEFAULT_MODEL))

    p_enroll = sub.add_parser("enroll", help="Create a cloned voice from URL or local WAV/MP3")
    p_enroll.add_argument("source", help="Public audio URL or local .wav/.mp3 path")
    p_enroll.add_argument("--prefix", default="naifrog", help="Lowercase letters/digits, <10 chars")
    p_enroll.add_argument("--model", default=os.getenv("QIYE_TTS_MODEL", DEFAULT_MODEL))

    p_test = sub.add_parser("test", help="Synthesize a sample phrase and save a preview WAV")
    p_test.add_argument("text", nargs="?", default="圣诞快乐！陪我玩一会吧！")
    p_test.add_argument("--out", type=Path, default=Path("firmware/.debug-tools/tts_test.wav"))

    args = parser.parse_args()
    if args.cmd == "list":
        list_voices(args.prefix)
    elif args.cmd == "set":
        cfg_path = save_voice_config(args.voice_id.strip(), args.model, "naifrog")
        print(f"Saved voice_id to {cfg_path}")
    elif args.cmd == "enroll":
        enroll(args.source, args.prefix, args.model)
    else:
        audio = synthesize_pcm_u8(args.text)
        if not audio:
            print("No audio returned. Check DASHSCOPE_API_KEY and QIYE_VOICE_ID/voice_config.json.")
            sys.exit(1)
        args.out.parent.mkdir(parents=True, exist_ok=True)
        with wave.open(str(args.out), "wb") as wf:
            wf.setnchannels(1)
            wf.setsampwidth(1)
            wf.setframerate(TARGET_RATE)
            wf.writeframes(audio)
        print(f"Saved {len(audio)} bytes ({len(audio)/TARGET_RATE:.2f}s) -> {args.out}")


if __name__ == "__main__":
    main()
