#!/usr/bin/env python3
"""LAN gateway for the ESP32-S3 AI desktop terminal.

The device talks only to this process.  Cloud API keys live here, never in the
ESP32 firmware.  Run this on a PC or small server that can reach both the
device's Wi-Fi network and the cloud provider.
"""

from __future__ import annotations

import argparse
import base64
import bailian
import array
import io
import hashlib
import tempfile
import json
import logging
import os
import re
import sys
import threading
import time
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any

import requests

try:
    import qiye_bridge
except Exception as _bridge_import_error:  # keep the gateway usable without the Qiye sources
    qiye_bridge = None
    BRIDGE_IMPORT_ERROR = str(_bridge_import_error)
else:
    BRIDGE_IMPORT_ERROR = ""

_bridge = None
_bridge_lock = threading.Lock()


def get_bridge():
    """Lazily create the Qiye Session bridge (tests may replace _bridge)."""
    global _bridge
    if qiye_bridge is None:
        return None
    if _bridge is None:
        with _bridge_lock:
            if _bridge is None:
                _bridge = qiye_bridge.QiyeBridge()
    return _bridge


LOG = logging.getLogger("ai-gateway")

DEFAULT_API_BASE = "https://api.siliconflow.cn/v1"
# SenseVoiceSmall returned upstream HTTP 500 on 2026-12-15 even for a valid
# mono 16 kHz WAV; TeleSpeechASR works with the same key and endpoint.
DEFAULT_ASR_MODEL = "TeleAI/TeleSpeechASR"
DEFAULT_CHAT_MODEL = "Qwen/Qwen2.5-7B-Instruct"
DEFAULT_TTS_MODEL = "FunAudioLLM/CosyVoice2-0.5B"
DEFAULT_TTS_VOICE = "FunAudioLLM/CosyVoice2-0.5B:anna"
DEFAULT_TTS_SPEED = 0.85
MAX_BODY_BYTES = 2 * 1024 * 1024
MAX_ASR_BODY_BYTES = 800 * 1024
MIN_CHAT_INPUT_CHARS = 1
MAX_CHAT_INPUT_CHARS = 500
MAX_TTS_INPUT_CHARS = 400
CHAT_SYSTEM_PROMPT = (
    "你是桌面信息终端的语音助手。请用简体中文、口语化、直接回答，"
    "一般控制在120字以内；需要解释或展开时可以到180字。"
    "不要使用Markdown、表情符号或分条列表。"
    "你可以回答常识问题；不确定时必须明确说“不确定”，不要猜测。"
    "涉及设备时间、天气、室内温湿度、联网状态时，只能依据下面提供的"
    "设备上下文回答；缓存数据要说明是缓存，未校准或缺失时要直说。"
    "如果上下文里提供了“网页搜索结果”，应优先依据这些结果回答实时问题，"
    "并自然说出主要来源名称；不得编造来源、链接、数字或日期，不要输出链接。"
    "如果没有提供网页搜索结果，涉及实时新闻、股价、汇率、赛事、航班"
    "或未来预测时不要编造，无法获取就说明；不要声称自己刚联网搜索。"
    "设备时间和天气仍以设备上下文为准。"
)
EMOJI_RE = re.compile(
    "["
    "\U0001F000-\U0001FAFF"
    "\U0001F1E6-\U0001F1FF"
    "\U00002600-\U000027BF"
    "\u200D\uFE0F"
    "]+"
)
SEARCH_DEFAULT_URL = "https://open.feedcoopapi.com/search_api/web_search"
SEARCH_KEYWORDS = (
    "新闻", "最新", "最近", "实时", "热点", "热搜", "今天", "今日", "现在",
    "目前", "当前", "发布", "政策", "价格", "股价", "汇率", "天气",
    "气温", "赛事", "比赛", "比分", "赛程", "航班", "车次", "票价",
    "票房", "排名", "榜单", "消息", "进展", "官方", "明天", "昨天",
    "本周", "本月", "今年", "什么时候", "截止", "预测", "即将", "新规",
    "上市", "预售", "多少钱",
)
SEARCH_DEVICE_PHRASES = (
    "现在几点", "几点了", "现在时间", "当前时间", "今天几号", "今天日期",
    "星期几", "室内温度", "室内湿度", "室内温湿度", "联网状态",
    "wifi", "电量",
)
SEARCH_GREETINGS = (
    "你好", "您好", "嗨", "hello", "hi", "谢谢", "再见", "拜拜",
    "早上好", "晚上好", "你是谁", "你能做什么", "你会什么",
)
SEARCH_SKIP_COMMANDS = (
    "翻译", "算一下", "计算", "写一首", "写首诗", "讲个笑话",
    "讲一个笑话", "讲个故事",
)
_search_cache: dict[str, tuple[float, str, list[dict[str, str]]]] = {}


def strip_emoji(text: str) -> str:
    """Remove emoji/pictographs the mono CJK font cannot render."""
    return EMOJI_RE.sub("", text).strip()
WEATHER_KEYWORDS = (
    "天气", "气温", "温度", "下雨", "降雨", "下雪", "降雪",
    "带伞", "预报", "风力", "风向", "多少度", "冷吗", "热吗",
    "穿衣", "穿什么",
)
WMO_WEATHER_CN = {
    0: "晴",
    1: "多云",
    2: "多云",
    3: "阴",
    45: "雾",
    48: "雾",
    51: "毛毛雨",
    53: "毛毛雨",
    55: "毛毛雨",
    56: "冻雨",
    57: "冻雨",
    61: "小雨",
    63: "中雨",
    65: "大雨",
    66: "冻雨",
    67: "冻雨",
    71: "小雪",
    73: "中雪",
    75: "大雪",
    77: "雪粒",
    80: "阵雨",
    81: "阵雨",
    82: "大雨",
    85: "小雪",
    86: "大雪",
    95: "雷雨",
    96: "雷雨",
    99: "雷雨",
}

_ai_lock = threading.Lock()


def load_dotenv(path: Path) -> None:
    """Load a small KEY=VALUE file without adding a dependency."""
    if not path.is_file():
        return
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip().strip('"').strip("'")
        if key and key not in os.environ:
            os.environ[key] = value


def env_text(name: str, default: str) -> str:
    return os.environ.get(name, default).strip()


def env_float(name: str, default: float, minimum: float, maximum: float) -> float:
    try:
        value = float(env_text(name, str(default)))
    except ValueError:
        value = default
    return min(max(value, minimum), maximum)


def api_key() -> str:
    return env_text("AI_API_KEY", "") or env_text("SILICONFLOW_API_KEY", "")


def api_base() -> str:
    return env_text("AI_API_BASE", DEFAULT_API_BASE).rstrip("/")


def request_timeout() -> tuple[float, float]:
    try:
        timeout = float(env_text("AI_HTTP_TIMEOUT", "60"))
    except ValueError:
        timeout = 60.0
    timeout = max(5.0, min(timeout, 180.0))
    return (min(10.0, timeout), timeout)


def chat_timeout() -> tuple[float, float]:
    """Keep chat below the device's 60 s HTTP timeout.

    Weather grounding can add up to ~6 s before the provider call.  Leaving
    enough room for the gateway to return a proper JSON error avoids the
    firmware timing out first and showing the misleading "网关连接失败".
    """
    connect, read = request_timeout()
    return (connect, min(read, 35.0))


def provider_headers() -> dict[str, str]:
    return {"Authorization": f"Bearer {api_key()}"}


def json_error(message: str, *, code: str = "error", status: int = 400) -> tuple[int, dict[str, Any]]:
    return status, {"error": code, "message": message}


def parse_json_body(raw: bytes) -> tuple[dict[str, Any] | None, str | None]:
    try:
        obj = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError):
        return None, "请求体不是有效 JSON"
    if not isinstance(obj, dict):
        return None, "请求体必须是 JSON 对象"
    return obj, None


# Same configuration contract as Qiye Home, without importing its 8 kHz
# transcoder or enrollment tools. No credential is stored in this cache.
_DASH_WS = "wss://cn-beijing.maas.qianwenaiapi.com/api-ws/v1/inference"
_TTS_FORMAT = "pcm_s16le_16000_stereo"
_TTS_MIME = "audio/L16;rate=16000;channels=2"
_TTS_MAX = 4 * 1024 * 1024  # ai_service.cpp response buffer limit
_tts_lock = threading.Lock()


def voice_settings():
    root = Path(os.getenv("LOCALAPPDATA") or Path.home() / ".local" / "share") / "Qiye"
    try:
        cfg = json.loads((root / "voice_config.json").read_text(encoding="utf-8-sig"))
    except (OSError, ValueError):
        cfg = {}
    if not isinstance(cfg, dict):
        cfg = {}
    voice = env_text("QIYE_VOICE_ID", "") or str(cfg.get("voice_id") or "").strip()
    model = env_text("QIYE_TTS_MODEL", "") or str(cfg.get("model") or "").strip() or "cosyvoice-v3.5-plus"
    return voice, model, root / "tts_cache_16k_stereo"


def tts_health():
    voice, model, cache = voice_settings()
    ready = False
    if voice and env_text("DASHSCOPE_API_KEY", ""):
        try:
            from dashscope.audio.tts_v2 import AudioFormat, SpeechSynthesizer
            ready = hasattr(AudioFormat, "PCM_16000HZ_MONO_16BIT")
        except Exception:
            pass
    fallback = bool(api_key())
    return {
        "backend": "dashscope" if ready else "siliconflow" if fallback else "cache_only" if voice else "unconfigured",
        "naifrog_available": ready,
        "voice_configured": bool(voice),
        "model": model if ready or not fallback else env_text("AI_TTS_MODEL", DEFAULT_TTS_MODEL),
        "cache_enabled": bool(voice) and (not cache.exists() or cache.is_dir()),
        "format": _TTS_FORMAT,
        "siliconflow_configured": fallback,
    }


def _dashscope_pcm(text, voice, model):
    import dashscope
    from dashscope.audio.tts_v2 import AudioFormat, SpeechSynthesizer

    dashscope.api_key = env_text("DASHSCOPE_API_KEY", "")
    synth = SpeechSynthesizer(model=model, voice=voice, url=_DASH_WS,
                              format=AudioFormat.PCM_16000HZ_MONO_16BIT)
    try:
        mono = synth.call(text, timeout_millis=int(min(12, request_timeout()[1]) * 1000))
    finally:
        synth.close()
    if not mono or len(mono) % 2 or len(mono) > _TTS_MAX // 2:
        raise ValueError("invalid mono PCM length")
    if mono.startswith(b"RIFF"):
        return normalize_wav_to_pcm16(mono)
    return interleave_mono16(mono)


def naifrog_pcm(text):
    voice, model, cache = voice_settings()
    if not voice:
        return b""
    key = json.dumps([model, voice, text, _TTS_FORMAT], ensure_ascii=False).encode()
    digest = hashlib.sha256(key).hexdigest()
    path = cache / (digest + ".pcm")
    try:
        size = path.stat().st_size
        if 0 < size <= _TTS_MAX and size % 4 == 0:
            data = path.read_bytes()
            if len(data) == size:
                return data
    except OSError:
        pass
    if not env_text("DASHSCOPE_API_KEY", ""):
        return b""
    try:
        data = _dashscope_pcm(text, voice, model)
        if not data or len(data) > _TTS_MAX or len(data) % 4:
            raise ValueError("invalid stereo PCM length")
    except Exception as exc:
        LOG.warning("DashScope TTS unavailable (%s)", type(exc).__name__)
        return b""
    try:
        cache.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=cache) as staging:
            tmp = Path(staging) / "audio.pcm"
            tmp.write_bytes(data)
            os.replace(tmp, path)
    except OSError:
        LOG.warning("16 kHz TTS cache write failed")
    return data


def interleave_mono16(mono: bytes) -> bytes:
    """Duplicate each LE int16 sample, preserving byte order on any host."""
    stereo = bytearray(len(mono) * 2)
    stereo[0::4] = stereo[2::4] = mono[0::2]
    stereo[1::4] = stereo[3::4] = mono[1::2]
    return bytes(stereo)


def normalize_wav_to_pcm16(raw: bytes, target_rate: int = 16000) -> bytes:
    """Return 16 kHz, stereo, signed 16-bit little-endian PCM.

    The device plays raw PCM directly.  This avoids needing an MP3/WAV decoder
    on the ESP32 and makes the playback path deterministic.
    """
    with wave.open(io.BytesIO(raw), "rb") as wav:
        channels = wav.getnchannels()
        sample_width = wav.getsampwidth()
        source_rate = wav.getframerate()
        frames = wav.readframes(wav.getnframes())

    if sample_width != 2:
        raise ValueError("TTS WAV 必须是 16-bit PCM")
    if channels not in (1, 2):
        raise ValueError(f"不支持的 TTS 声道数: {channels}")
    if not frames:
        raise ValueError("TTS 返回了空音频")

    samples = array.array("h")
    samples.frombytes(interleave_mono16(frames) if channels == 1 else frames)
    if sys.byteorder != "little":
        samples.byteswap()

    if source_rate != target_rate:
        samples = resample_pcm16(samples, source_rate, target_rate)

    # CosyVoice2 currently returns some sentences twice in one WAV.  The two
    # halves are byte-identical; drop the duplicate to keep one spoken pass.
    if len(samples) >= 4 and len(samples) % 4 == 0:
        half = len(samples) // 2
        if samples[:half] == samples[half:]:
            LOG.warning("tts duplicate halves detected; dropping the repeated half")
            samples = samples[:half]

    LOG.info(
        "tts source channels=%d width=%d rate=%d frames=%d -> pcm_frames=%d",
        channels,
        sample_width,
        source_rate,
        len(frames) // max(1, channels * sample_width),
        len(samples) // 2,
    )

    if sys.byteorder != "little":
        samples.byteswap()
    return samples.tobytes()


def resample_pcm16(samples: array.array, source_rate: int, target_rate: int) -> array.array:
    """Linear-interpolation resampler for a stereo or mono int16 stream."""
    if source_rate <= 0 or target_rate <= 0:
        raise ValueError("无效采样率")
    if source_rate == target_rate:
        return samples
    frames = len(samples) // 2
    if frames == 0:
        return array.array("h")
    step = source_rate / target_rate
    out_frames = max(1, int(frames * target_rate / source_rate))
    out = array.array("h")
    out.extend([0] * (out_frames * 2))
    left = samples[0::2]
    right = samples[1::2]
    for channel, source in enumerate((left, right)):
        for i in range(out_frames):
            position = i * step
            index = min(int(position), frames - 1)
            next_index = min(index + 1, frames - 1)
            fraction = position - index
            value = source[index] + (source[next_index] - source[index]) * fraction
            if value > 32767:
                value = 32767
            elif value < -32768:
                value = -32768
            out[i * 2 + channel] = int(round(value))
    return out


def is_weather_query(text: str) -> bool:
    return any(keyword in text for keyword in WEATHER_KEYWORDS)


def weather_condition_cn(code: Any) -> str:
    try:
        return WMO_WEATHER_CN.get(int(code), "未知")
    except (TypeError, ValueError):
        return "未知"


def valid_coordinate(value: Any, limit: float) -> float | None:
    try:
        coordinate = float(value)
    except (TypeError, ValueError):
        return None
    if not -limit <= coordinate <= limit:
        return None
    return coordinate


def fetch_open_meteo(latitude: float, longitude: float) -> dict[str, Any] | None:
    try:
        response = requests.get(
            "https://api.open-meteo.com/v1/forecast",
            params={
                "latitude": f"{latitude:.4f}",
                "longitude": f"{longitude:.4f}",
                "current": "temperature_2m,weather_code",
                "daily": (
                    "temperature_2m_max,temperature_2m_min,"
                    "weather_code,precipitation_probability_max"
                ),
                "timezone": "auto",
                "forecast_days": 3,
                "temperature_unit": "celsius",
            },
            timeout=(4.0, 6.0),
        )
        if not response.ok:
            LOG.warning("Open-Meteo HTTP %s", response.status_code)
            return None
        payload = response.json()
    except (requests.RequestException, ValueError) as exc:
        LOG.warning("Open-Meteo request failed: %s", exc)
        return None
    return payload if isinstance(payload, dict) else None


def build_chat_context(obj: dict[str, Any], text: str) -> str:
    """Build the factual device context injected into the chat system prompt."""
    location = obj.get("location")
    if not isinstance(location, dict):
        location = {}
    city = str(location.get("city") or "杭州").strip()[:32]
    latitude = valid_coordinate(location.get("latitude"), 90.0)
    longitude = valid_coordinate(location.get("longitude"), 180.0)

    lines: list[str] = [f"设备位置：{city}"]
    time_obj = obj.get("time")
    if isinstance(time_obj, dict):
        if time_obj.get("has_time"):
            try:
                date_text = (
                    f"{int(time_obj.get('year')):04d}-"
                    f"{int(time_obj.get('month')):02d}-"
                    f"{int(time_obj.get('day')):02d}"
                )
                clock_text = (
                    f"{int(time_obj.get('hour')):02d}:"
                    f"{int(time_obj.get('minute')):02d}:"
                    f"{int(time_obj.get('second')):02d}"
                )
                weekdays = ("星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六")
                weekday = weekdays[int(time_obj.get("weekday", 0)) % 7]
                state = "已校准" if time_obj.get("state") == "SYNCED" else "未校准"
                lines.append(f"设备时间：{date_text} {weekday} {clock_text}（{state}）")
            except (TypeError, ValueError):
                lines.append("设备时间：格式异常")
        else:
            lines.append("设备时间：未设置或未校准")
        lines.append(
            "设备联网：已连接" if time_obj.get("wifi_connected") else "设备联网：未连接"
        )

    indoor = obj.get("indoor")
    if isinstance(indoor, dict) and indoor.get("valid"):
        temp = indoor.get("temperature_c")
        humidity = indoor.get("humidity_rh")
        if isinstance(temp, (int, float)) and isinstance(humidity, (int, float)):
            lines.append(f"室内温湿度：{float(temp):.1f}°C，{float(humidity):.1f}%")
    else:
        lines.append("室内温湿度：当前不可用")

    weather_lines: list[str] = []
    if is_weather_query(text):
        forecast = None
        if latitude is not None and longitude is not None:
            forecast = fetch_open_meteo(latitude, longitude)
        if forecast is not None:
            current = forecast.get("current")
            daily = forecast.get("daily")
            if isinstance(current, dict):
                temp = current.get("temperature_2m")
                if isinstance(temp, (int, float)):
                    weather_lines.append(
                        f"当前实况：{weather_condition_cn(current.get('weather_code'))}，"
                        f"{float(temp):.1f}°C"
                    )
            if isinstance(daily, dict):
                day_labels = ("今天", "明天", "后天")
                for index, label in enumerate(day_labels):
                    def day_value(key: str) -> Any:
                        value = daily.get(key)
                        return value[index] if isinstance(value, list) and index < len(value) else None

                    high = day_value("temperature_2m_max")
                    low = day_value("temperature_2m_min")
                    if isinstance(high, (int, float)) and isinstance(low, (int, float)):
                        rain = day_value("precipitation_probability_max")
                        rain_text = (
                            f"，降水概率{float(rain):.0f}%"
                            if isinstance(rain, (int, float)) else ""
                        )
                        weather_lines.append(
                            f"{label}：最高{float(high):.1f}°C，最低{float(low):.1f}°C，"
                            f"{weather_condition_cn(day_value('weather_code'))}{rain_text}"
                        )
        if not weather_lines:
            device_weather = obj.get("weather")
            if isinstance(device_weather, dict) and device_weather.get("valid"):
                temp = device_weather.get("temperature_c")
                if isinstance(temp, (int, float)):
                    cached = "（终端缓存）" if device_weather.get("from_cache") else ""
                    weather_lines.append(
                        f"终端当前记录：{weather_condition_cn(device_weather.get('weather_code'))}，"
                        f"{float(temp):.1f}°C{cached}"
                    )
        if weather_lines:
            lines.append("天气数据（Open-Meteo，供回答天气问题）：")
            lines.extend(weather_lines)
        else:
            lines.append("天气数据：当前无法获取，请如实说明，不要猜测。")

    if qiye_bridge is not None and qiye_bridge.qiye_available():
        lines.extend(qiye_bridge.device_context_lines(obj))

    lines.append(
        "回答时只能把以上设备数据当作设备当前状态；"
        "没有提供的数据不要编造，不确定时明确说“不确定”。"
    )
    return "设备上下文：\n" + "\n".join(lines)


def search_api_key() -> str:
    return env_text("DOUBAO_SEARCH_API_KEY", "") or env_text("VOLC_SEARCH_API_KEY", "")


def search_api_url() -> str:
    return env_text("DOUBAO_SEARCH_URL", SEARCH_DEFAULT_URL).strip()


def search_enabled() -> bool:
    if not search_api_key():
        return False
    return env_text("DOUBAO_SEARCH_ENABLED", "1").lower() not in {
        "0", "false", "no", "off",
    }


def search_cache_ttl() -> float:
    return env_float("DOUBAO_SEARCH_CACHE_SECONDS", 600.0, 0.0, 86400.0)


def search_count() -> int:
    try:
        count = int(env_text("DOUBAO_SEARCH_COUNT", "5"))
    except ValueError:
        count = 5
    return max(1, min(count, 10))


def search_timeout() -> tuple[float, float]:
    read = env_float("DOUBAO_SEARCH_TIMEOUT_SECONDS", 6.0, 2.0, 20.0)
    return (min(3.0, read), read)


def should_search(text: str) -> bool:
    """Search only questions that plausibly need fresh external information.

    The 500-call monthly free quota is not unlimited, so pure greetings,
    device-only questions (RTC/SHTC3/Wi-Fi) and weather (Open-Meteo) do not
    spend a search call.  General factual questions with a question mark are
    allowed through so the assistant is not limited to a narrow keyword list.
    """
    if not search_enabled():
        return False
    normalized = text.strip().lower()
    if not normalized:
        return False
    if is_weather_query(text):
        return False
    if any(phrase in normalized for phrase in SEARCH_DEVICE_PHRASES):
        return False
    if normalized in SEARCH_GREETINGS:
        return False
    if len(normalized) <= 6 and any(word in normalized for word in SEARCH_GREETINGS):
        return False
    if any(normalized.startswith(word) for word in SEARCH_SKIP_COMMANDS):
        return False
    if any(keyword in normalized for keyword in SEARCH_KEYWORDS):
        return True
    if re.search(r"20\d{2}", normalized):
        return True
    return "?" in normalized or "？" in normalized


def web_search(query: str) -> tuple[str, list[dict[str, str]]]:
    """Query Volcengine Doubao Search and return prompt context + sources."""
    query = query.strip()
    if not query or not should_search(query):
        return "", []

    cache_key = query.casefold()
    ttl = search_cache_ttl()
    now = time.monotonic()
    cached = _search_cache.get(cache_key)
    if cached and ttl > 0 and (now - cached[0]) < ttl:
        LOG.info("search cache hit query=%r", query[:80])
        return cached[1], cached[2]

    count = search_count()
    payload: dict[str, Any] = {
        "Query": query[:100],
        "SearchType": "web",
        "Count": count,
        "Filter": {"NeedContent": False, "NeedUrl": True},
    }
    if any(word in query for word in (
        "最新", "最近", "今天", "今日", "本周", "目前", "现在", "实时", "热点", "热搜",
    )):
        payload["TimeRange"] = "OneWeek"

    started = time.monotonic()
    try:
        response = requests.post(
            search_api_url(),
            headers={
                "Authorization": f"Bearer {search_api_key()}",
                "Content-Type": "application/json",
            },
            json=payload,
            timeout=search_timeout(),
        )
    except requests.RequestException as exc:
        LOG.warning("doubao search request failed: %s", exc)
        return "", []

    if not response.ok:
        LOG.warning(
            "doubao search upstream %s: %s",
            response.status_code,
            response.text[:1000],
        )
        return "", []
    try:
        data = response.json()
    except ValueError:
        LOG.warning("doubao search returned non-JSON")
        return "", []
    metadata = data.get("ResponseMetadata") if isinstance(data, dict) else None
    if isinstance(metadata, dict) and metadata.get("Error"):
        LOG.warning("doubao search error: %s", metadata.get("Error"))
        return "", []

    result = data.get("Result") if isinstance(data, dict) else None
    items = result.get("WebResults") if isinstance(result, dict) else None
    if not isinstance(items, list):
        items = []

    sources: list[dict[str, str]] = []
    lines: list[str] = []
    for item in items:
        if not isinstance(item, dict):
            continue
        title = strip_emoji(str(item.get("Title") or "")).strip()
        url = str(item.get("Url") or "").strip()
        if not title or not url:
            continue
        site = strip_emoji(str(item.get("SiteName") or "")).strip()
        publish = strip_emoji(str(item.get("PublishTime") or "")).strip()
        summary = strip_emoji(str(item.get("Summary") or item.get("Snippet") or "")).strip()
        summary = re.sub(r"<[^>]+>", " ", summary)
        summary = re.sub(r"\s+", " ", summary).strip()[:700]
        lines.append(
            f"[{len(lines) + 1}] 标题：{title}\n"
            f"来源：{site or '未注明'} {publish}\n"
            f"摘要：{summary}\n"
            f"链接：{url}"
        )
        sources.append({
            "title": title,
            "site": site,
            "url": url,
            "published": publish,
        })
        if len(lines) >= count:
            break

    if not lines:
        LOG.info("doubao search returned no usable results query=%r", query[:80])
        return "", []

    context = (
        "网页搜索结果（来自豆包搜索，按相关性排序；"
        "只能依据这些结果回答实时问题，不得编造来源、链接或数字）：\n"
        + "\n".join(lines)
    )
    if len(_search_cache) >= 200:
        _search_cache.clear()
    if ttl > 0:
        _search_cache[cache_key] = (now, context, sources)
    LOG.info(
        "doubao search query=%r results=%d elapsed=%.2fs",
        query[:80],
        len(sources),
        time.monotonic() - started,
    )
    return context, sources


def bailian_asr(wav_bytes: bytes) -> tuple[int, bytes, str]:
    encoded = base64.b64encode(wav_bytes).decode("ascii")
    payload = {
        "model": bailian.asr_model(),
        "messages": [{"role": "user", "content": [{
            "type": "input_audio",
            "input_audio": {"data": "data:audio/wav;base64," + encoded},
        }]}],
        "stream": False,
        "asr_options": {"enable_itn": True},
    }
    response = requests.post(
        bailian.BASE + "/chat/completions",
        headers={"Authorization": "Bearer " + bailian.key()},
        json=payload, timeout=chat_timeout(),
    )
    if response.ok:
        try:
            text = response.json()["choices"][0]["message"]["content"]
            if isinstance(text, str):
                return 200, json.dumps({"text": strip_emoji(text)}, ensure_ascii=False).encode(), "application/json"
        except (ValueError, TypeError, IndexError, KeyError):
            pass
    LOG.warning("Bailian ASR failed (HTTP %s)", response.status_code)
    return (response.status_code if response.status_code>=400 else 502,
            json.dumps({"error":"asr_provider_error","message":"百炼语音识别失败"},ensure_ascii=False).encode(),
            "application/json")


def perform_asr(wav_bytes: bytes) -> tuple[int, bytes, str]:
    """Upload a WAV file to the provider and return UTF-8 JSON bytes."""
    if bailian.key():
        return bailian_asr(wav_bytes)
    configured_model = env_text("AI_ASR_MODEL", DEFAULT_ASR_MODEL)
    models = [configured_model]
    # SenseVoiceSmall returned HTTP 500 for a valid 16 kHz mono WAV on
    # 2026-12-15.  Keep a working fallback so a stale .env entry cannot take
    # the whole voice path down.
    if configured_model != "TeleAI/TeleSpeechASR":
        models.append("TeleAI/TeleSpeechASR")

    last_status = 502
    for model in models:
        response = requests.post(
            f"{api_base()}/audio/transcriptions",
            headers=provider_headers(),
            files={"file": ("speech.wav", wav_bytes, "audio/wav")},
            data={"model": model},
            timeout=request_timeout(),
        )
        if response.ok:
            payload = response.json()
            text = payload.get("text") if isinstance(payload, dict) else None
            if isinstance(text, str):
                text = strip_emoji(text)
                return 200, json.dumps({"text": text.strip()}, ensure_ascii=False).encode("utf-8"), "application/json"
            last_status = 502
            LOG.warning("asr model=%s returned no text: %s", model, str(payload)[:1000])
            continue
        last_status = response.status_code if response.status_code >= 400 else 502
        LOG.warning("asr model=%s upstream %s: %s", model, response.status_code, response.text[:1000])

    return last_status, json.dumps(
        {"error": "asr_provider_error", "message": "云端语音识别失败"},
        ensure_ascii=False,
    ).encode("utf-8"), "application/json"


def perform_chat(text: str, context: str = "", history=()) -> tuple[int, bytes, str]:
    """Call an OpenAI-compatible chat model, streaming to record first token."""
    dash = bailian.key()
    model = bailian.chat_model() if dash else env_text("AI_CHAT_MODEL", DEFAULT_CHAT_MODEL)
    search_context, search_sources = web_search(text)
    system_content = CHAT_SYSTEM_PROMPT + ("\n\n" + context if context else "")
    if search_context:
        system_content += "\n\n" + search_context
    started = time.monotonic()
    payload: dict[str, Any] = {
        "model": model,
        "messages": [
            {
                "role": "system",
                "content": system_content,
            },
            *history,
            {"role": "user", "content": text},
        ],
        "stream": True,
        "max_tokens": 400,
        "temperature": 0.2,
    }
    first_token_ms = None
    parts: list[str] = []
    with requests.post(
        (bailian.BASE if dash else api_base()) + "/chat/completions",
        headers={"Authorization": "Bearer " + (dash or api_key()), "Content-Type": "application/json"},
        json=payload,
        stream=True,
        timeout=chat_timeout(),
    ) as response:
        # SiliconFlow's SSE responses do not always carry a charset parameter.
        # requests otherwise falls back to ISO-8859-1, turning UTF-8 Chinese
        # into mojibake before we parse the event JSON.
        response.encoding = "utf-8"
        if not response.ok:
            LOG.warning("chat upstream status %s", response.status_code)
            return response.status_code, json.dumps({"error": "chat_provider_error", "message": "云端聊天接口失败"}, ensure_ascii=False).encode("utf-8"), "application/json"
        content_type = response.headers.get("Content-Type", "")
        if "text/event-stream" not in content_type:
            # Some compatible providers return a normal JSON completion even
            # when stream=true.  Treat that as a fallback, not as an error.
            data = response.json()
            message = data.get("choices", [{}])[0].get("message", {})
            answer = message.get("content", "") if isinstance(message, dict) else ""
            first_token_ms = int((time.monotonic() - started) * 1000)
            parts = [answer]
        else:
            for line in response.iter_lines(decode_unicode=True):
                if not line:
                    continue
                if not line.startswith("data:"):
                    continue
                data_text = line[5:].strip()
                if data_text == "[DONE]":
                    break
                try:
                    chunk = json.loads(data_text)
                except json.JSONDecodeError:
                    continue
                choices = chunk.get("choices") if isinstance(chunk, dict) else None
                if not choices:
                    continue
                delta = choices[0].get("delta", {}) if isinstance(choices[0], dict) else {}
                piece = delta.get("content", "") if isinstance(delta, dict) else ""
                if piece:
                    if first_token_ms is None:
                        first_token_ms = int((time.monotonic() - started) * 1000)
                    parts.append(piece)

    answer = strip_emoji("".join(parts).strip())
    if not answer:
        return 502, json.dumps({"error": "chat_empty", "message": "云端未返回回答"}, ensure_ascii=False).encode("utf-8"), "application/json"
    result = {
        "answer": answer,
        "first_token_ms": first_token_ms,
        "total_ms": int((time.monotonic() - started) * 1000),
        "used_search": bool(search_context),
        "sources": search_sources,
    }
    LOG.info(
        "chat used_search=%s sources=%d",
        bool(search_context),
        len(search_sources),
    )
    return 200, json.dumps(result, ensure_ascii=False).encode("utf-8"), "application/json"


def perform_tts(text: str) -> tuple[int, bytes, str]:
    """Serve the cloned voice first and keep SiliconFlow as fallback."""
    text = strip_emoji(text)
    if not text:
        return 400, json.dumps({"error": "tts_empty_text", "message": "语音合成文本为空"}, ensure_ascii=False).encode("utf-8"), "application/json"
    started = time.monotonic()
    pcm = naifrog_pcm(text)
    if pcm:
        return 200, pcm, _TTS_MIME
    if not api_key():
        return 503, json.dumps({"error":"tts_unavailable","message":"奶蛙语音暂不可用，未配置备用语音"},
                               ensure_ascii=False).encode("utf-8"), "application/json"
    connect, read = request_timeout()
    remaining = min(read, 57.0) - (time.monotonic() - started)
    if remaining <= 0:
        raise requests.Timeout()
    connect = min(connect, remaining / 3)
    model = env_text("AI_TTS_MODEL", DEFAULT_TTS_MODEL)
    voice = env_text("AI_TTS_VOICE", DEFAULT_TTS_VOICE)
    speed = env_float("AI_TTS_SPEED", DEFAULT_TTS_SPEED, 0.25, 4.0)
    payload = {
        "model": model,
        "input": text,
        "voice": voice,
        "speed": speed,
        "response_format": "wav",
        "sample_rate": 16000,
    }
    response = requests.post(
        f"{api_base()}/audio/speech",
        headers={**provider_headers(), "Content-Type": "application/json"},
        json=payload,
        timeout=(connect, remaining - connect),
    )
    if not response.ok:
        LOG.warning("tts upstream status %s", response.status_code)
        return response.status_code, json.dumps({"error": "tts_provider_error", "message": "云端语音合成失败"}, ensure_ascii=False).encode("utf-8"), "application/json"
    try:
        pcm = normalize_wav_to_pcm16(response.content, 16000)
    except (wave.Error, ValueError, EOFError) as exc:
        LOG.warning("tts audio normalize failed: %s", exc)
        return 502, json.dumps({"error": "tts_bad_audio", "message": f"云端音频格式无法处理: {exc}"}, ensure_ascii=False).encode("utf-8"), "application/json"
    return 200, pcm, _TTS_MIME


class GatewayHandler(BaseHTTPRequestHandler):
    server_version = "ESP32AIDesktopGateway/1.0"

    def log_message(self, fmt: str, *args: Any) -> None:
        LOG.info("%s - %s", self.address_string(), fmt % args)

    def send_json(self, status: int, obj: dict[str, Any]) -> None:
        body = json.dumps(obj, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def read_body(self, limit: int) -> bytes | None:
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            self.send_json(400, {"error": "bad_length", "message": "Content-Length 无效"})
            return None
        if length <= 0 or length > limit:
            self.send_json(413 if length > limit else 400, {"error": "bad_length", "message": "请求体为空或超过限制"})
            return None
        return self.rfile.read(length)

    def do_GET(self) -> None:
        if self.path.split("?", 1)[0] == "/health":
            tts = tts_health()
            self.send_json(
                200,
                {
                    "ok": True,
                    "service": "esp32-ai-desktop-gateway",
                    "provider": "bailian" if bailian.key() else "siliconflow",
                    "api_base": bailian.BASE if bailian.key() else api_base(),
                    "has_api_key": bool(bailian.key() or api_key()),
                    "tts": tts,
                    "models": {
                        "asr": bailian.asr_model() if bailian.key() else env_text("AI_ASR_MODEL", DEFAULT_ASR_MODEL),
                        "chat": bailian.chat_model() if bailian.key() else env_text("AI_CHAT_MODEL", DEFAULT_CHAT_MODEL),
                        "tts": tts["model"],
                    },
                    "tts_speed": env_float(
                        "AI_TTS_SPEED", DEFAULT_TTS_SPEED, 0.25, 4.0
                    ),
                    "search": {
                        "configured": bool(search_api_key()),
                        "enabled": search_enabled(),
                        "endpoint": search_api_url(),
                        "cache_ttl_seconds": search_cache_ttl(),
                    },
                    "qiye_agent": {
                        "available": bool(qiye_bridge is not None and qiye_bridge.qiye_available()),
                        "module_dir": str(qiye_bridge.QIYE_DIR) if qiye_bridge is not None and qiye_bridge.QIYE_DIR else "",
                        "error": BRIDGE_IMPORT_ERROR or (
                            qiye_bridge.QIYE_IMPORT_ERROR if qiye_bridge is not None else "qiye_bridge 导入失败"),
                    },
                },
            )
            return
        self.send_json(404, {"error": "not_found", "message": "未知路径"})

    def do_POST(self) -> None:
        path = self.path.split("?", 1)[0]
        limits = {
            "/v1/asr": MAX_ASR_BODY_BYTES,
            "/v1/chat": 16 * 1024,
            "/v1/tts": 16 * 1024,
            "/v1/receipt": 4 * 1024,
            "/v1/cancel": 4 * 1024,
        }
        if path not in limits:
            self.send_json(404, {"error": "not_found", "message": "未知路径"})
            return

        # Plan confirmation receipts and cancellations are purely local to the
        # Qiye Session; they must work even when no cloud key is configured.
        if path in ("/v1/receipt", "/v1/cancel"):
            raw = self.read_body(limits[path])
            if raw is None:
                return
            obj, parse_error = parse_json_body(raw)
            if parse_error or obj is None:
                self.send_json(400, {"error": "bad_json", "message": parse_error or "无效请求"})
                return
            bridge = get_bridge()
            if bridge is None or not qiye_bridge.qiye_available():
                self.send_json(503, {"ok": False, "error": "agent_unavailable",
                                     "message": "栖页 Agent 未就绪"})
                return
            plan_id = obj.get("plan_id")
            plan_id = plan_id.strip() if isinstance(plan_id, str) else ""
            session_id = obj.get("session_id") if isinstance(obj.get("session_id"), str) else "default"
            try:
                if path == "/v1/receipt":
                    done = obj.get("done", 0)
                    if type(done) is not int:
                        self.send_json(400, {"ok": False, "error": "bad_receipt", "message": "done 必须是整数"})
                        return
                    failed = bool(obj.get("failed", False))
                    status, result = bridge.receipt(plan_id, done, failed, session_id)
                else:
                    reason = obj.get("reason") if isinstance(obj.get("reason"), str) else "cancel"
                    status, result = bridge.cancel(plan_id, reason, session_id)
            except Exception:
                LOG.exception("plan receipt/cancel failed")
                self.send_json(500, {"ok": False, "error": "internal_error", "message": "网关内部错误"})
                return
            self.send_json(status, result)
            return

        if path != "/v1/tts" and not (bailian.key() or api_key()):
            self.send_json(
                503,
                {
                    "error": "missing_api_key",
                    "message": "请配置 DASHSCOPE_API_KEY 并重启网关",
                },
            )
            return
        raw = self.read_body(limits[path])
        if raw is None:
            return
        try:
            # A slow TTS request must not block ASR after a device interruption.
            with (_tts_lock if path == "/v1/tts" else _ai_lock):
                if path == "/v1/asr":
                    status, body, content_type = perform_asr(raw)
                else:
                    obj, parse_error = parse_json_body(raw)
                    if parse_error or obj is None:
                        self.send_json(400, {"error": "bad_json", "message": parse_error or "无效请求"})
                        return
                    text = obj.get("text")
                    if not isinstance(text, str) or not text.strip():
                        self.send_json(400, {"error": "empty_text", "message": "text 不能为空"})
                        return
                    text = text.strip()
                    if path == "/v1/chat":
                        if len(text) < MIN_CHAT_INPUT_CHARS or len(text) > MAX_CHAT_INPUT_CHARS:
                            self.send_json(400, {"error": "text_length", "message": "问题长度超出限制"})
                            return
                        context = build_chat_context(obj, text)
                        bridge = get_bridge()
                        if bridge is not None and qiye_bridge.qiye_available():
                            def fallback(chat_text: str, history) -> dict[str, Any]:
                                f_status, f_body, _ = perform_chat(chat_text, context, history)
                                if f_status != 200:
                                    raise qiye_bridge.ChatFallback(f_status, f_body)
                                return json.loads(f_body.decode("utf-8"))

                            result = bridge.chat(obj, fallback)
                            status = 200
                            content_type = "application/json; charset=utf-8"
                            body = json.dumps(result, ensure_ascii=False).encode("utf-8")
                            LOG.info("chat kind=%s plan=%s actions=%d",
                                     result.get("kind"), bool(result.get("plan_id")),
                                     len(result.get("actions") or []))
                        else:
                            status, body, content_type = perform_chat(text, context)
                    else:
                        if len(text) > MAX_TTS_INPUT_CHARS:
                            self.send_json(400, {"error": "text_length", "message": "TTS 文本过长"})
                            return
                        status, body, content_type = perform_tts(text)
        except qiye_bridge.ChatFallback as exc:
            self.send_response(exc.status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(exc.body)))
            self.end_headers()
            self.wfile.write(exc.body)
            return
        except requests.Timeout:
            LOG.warning("upstream request timed out")
            self.send_json(504, {"error": "upstream_timeout", "message": "云端 AI 响应超时，请重试"})
            return
        except requests.RequestException as exc:
            LOG.warning("upstream request failed: %s", exc)
            self.send_json(502, {"error": "upstream_unreachable", "message": "无法连接云端 AI 服务"})
            return
        except Exception:  # Keep the LAN server alive on malformed provider data.
            LOG.exception("unexpected gateway error")
            self.send_json(500, {"error": "internal_error", "message": "网关内部错误"})
            return

        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main() -> int:
    parser = argparse.ArgumentParser(description="ESP32-S3 AI desktop LAN gateway")
    parser.add_argument("--with-35b", action="store_true", help="Start the existing 3.5B control center with the same Bailian model")
    parser.add_argument("--host", default=None)
    parser.add_argument("--port", type=int, default=None)
    parser.add_argument("--env", default=str(Path(__file__).with_name(".env")))
    args = parser.parse_args()

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")
    load_dotenv(Path(args.env))
    bailian.load_user_key()
    host = args.host or env_text("GATEWAY_HOST", "0.0.0.0")
    try:
        port = args.port or int(env_text("GATEWAY_PORT", "18080"))
    except ValueError:
        port = 18080
    if not (bailian.key() or api_key()):
        LOG.warning("网关未配置密钥：/v1/asr、/v1/chat 会返回 503；语音合成独立配置")
    if not search_api_key():
        LOG.warning(
            "DOUBAO_SEARCH_API_KEY 未配置：聊天仍可用，但不会进行豆包网页搜索"
        )
    elif not search_enabled():
        LOG.info("豆包搜索已通过 DOUBAO_SEARCH_ENABLED 关闭")
    server = ThreadingHTTPServer((host, port), GatewayHandler)
    if args.with_35b:
        import subprocess
        root = Path(__file__).resolve().parents[2]
        center = root / "firmware" / "control_center.py"
        if not bailian.key() or not center.is_file():
            parser.error("--with-35b requires DASHSCOPE_API_KEY and the 3.5B control center")
        # Use the existing 3.5B Model.configured interface, only in its child process.
        env = dict(os.environ, QIYE_LLM_API_KEY=bailian.key(),
                   QIYE_LLM_BASE_URL=bailian.BASE, QIYE_LLM_MODEL=bailian.chat_model())
        subprocess.Popen([sys.executable, "-B", str(center)], cwd=root, env=env)
    LOG.info("listening on %s:%s; API base=%s", host, port, bailian.BASE if bailian.key() else api_base())
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        LOG.info("stopping")
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
