"""Bailian settings shared by the HTTP endpoints and Qiye plan model."""
import os

BASE = "https://dashscope.aliyuncs.com/compatible-mode/v1"


def key():
    return os.getenv("DASHSCOPE_API_KEY", "").strip()


def chat_model():
    return os.getenv("QIYE_BAILIAN_CHAT_MODEL", "").strip() or "qwen-plus"


def asr_model():
    return os.getenv("QIYE_BAILIAN_ASR_MODEL", "").strip() or "qwen3-asr-flash"


def load_user_key():
    """An already-running Windows shell may predate the user's environment change."""
    if os.name != "nt" or key():
        return
    import winreg
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, "Environment") as env:
            value = winreg.QueryValueEx(env, "DASHSCOPE_API_KEY")[0]
            if isinstance(value, str) and value.strip():
                os.environ["DASHSCOPE_API_KEY"] = value.strip()
    except OSError:
        pass
