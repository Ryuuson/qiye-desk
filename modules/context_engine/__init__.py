"""栖页环境感知引擎（B 模块）。"""

__all__ = ["ContextEngine"]


def __getattr__(name: str):
    if name == "ContextEngine":
        from .context_engine import ContextEngine

        return ContextEngine
    raise AttributeError(f"module {__name__!r} has no attribute {name!r}")
