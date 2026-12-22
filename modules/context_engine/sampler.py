"""Windows 本机信号采集（仅 live 模式使用）。

只取前台程序的进程基名、系统空闲秒数、前台窗口与所在显示器的矩形关系，
以及指定进程的运行/退出状态。不读取按键内容、窗口标题、命令行或截图。
"""

from __future__ import annotations

import ctypes
import sys
import time
from ctypes import wintypes

PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
SYNCHRONIZE = 0x00100000
MONITOR_DEFAULTTONEAREST = 2
WAIT_OBJECT_0 = 0x00000000
WAIT_TIMEOUT = 0x00000102
MAX_PATH = 32768


class _LastInputInfo(ctypes.Structure):
    _fields_ = [("cbSize", wintypes.UINT), ("dwTime", wintypes.DWORD)]


class _Rect(ctypes.Structure):
    _fields_ = [
        ("left", wintypes.LONG),
        ("top", wintypes.LONG),
        ("right", wintypes.LONG),
        ("bottom", wintypes.LONG),
    ]


class _MonitorInfo(ctypes.Structure):
    _fields_ = [
        ("cbSize", wintypes.DWORD),
        ("rcMonitor", _Rect),
        ("rcWork", _Rect),
        ("dwFlags", wintypes.DWORD),
    ]


def _require_windows() -> None:
    if sys.platform != "win32":
        raise RuntimeError("实时采集仅支持 Windows；回放模式可在任意平台运行")


def _load_kernel32():
    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel32.OpenProcess.restype = wintypes.HANDLE
    kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel32.CloseHandle.restype = wintypes.BOOL
    kernel32.QueryFullProcessImageNameW.argtypes = [
        wintypes.HANDLE,
        wintypes.DWORD,
        ctypes.c_wchar_p,
        ctypes.POINTER(wintypes.DWORD),
    ]
    kernel32.QueryFullProcessImageNameW.restype = wintypes.BOOL
    kernel32.GetTickCount64.argtypes = []
    kernel32.GetTickCount64.restype = ctypes.c_ulonglong
    return kernel32


def _load_user32():
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.GetForegroundWindow.argtypes = []
    user32.GetForegroundWindow.restype = wintypes.HWND
    user32.GetWindowThreadProcessId.argtypes = [
        wintypes.HWND,
        ctypes.POINTER(wintypes.DWORD),
    ]
    user32.GetWindowThreadProcessId.restype = wintypes.DWORD
    user32.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(_Rect)]
    user32.GetWindowRect.restype = wintypes.BOOL
    user32.IsWindowVisible.argtypes = [wintypes.HWND]
    user32.IsWindowVisible.restype = wintypes.BOOL
    user32.IsIconic.argtypes = [wintypes.HWND]
    user32.IsIconic.restype = wintypes.BOOL
    user32.IsZoomed.argtypes = [wintypes.HWND]
    user32.IsZoomed.restype = wintypes.BOOL
    user32.MonitorFromWindow.argtypes = [wintypes.HWND, wintypes.DWORD]
    user32.MonitorFromWindow.restype = wintypes.HANDLE
    user32.GetMonitorInfoW.argtypes = [
        wintypes.HANDLE,
        ctypes.POINTER(_MonitorInfo),
    ]
    user32.GetMonitorInfoW.restype = wintypes.BOOL
    user32.GetLastInputInfo.argtypes = [ctypes.POINTER(_LastInputInfo)]
    user32.GetLastInputInfo.restype = wintypes.BOOL
    return user32


class WindowsSampler:
    """读取一次前台窗口、系统空闲和全屏状态。"""

    def __init__(self, tolerance_px: int = 2) -> None:
        _require_windows()
        self._user32 = _load_user32()
        self._kernel32 = _load_kernel32()
        self._tolerance = max(0, int(tolerance_px))

    def snapshot(self) -> dict:
        hwnd = self._user32.GetForegroundWindow()
        process = self._foreground_process_name(hwnd)
        return {
            "ts": int(time.time()),
            "process": process,
            "idle_seconds": self._idle_seconds(),
            "fullscreen": self._is_fullscreen(hwnd),
        }

    def _foreground_process_name(self, hwnd) -> str | None:
        if not hwnd:
            return None
        pid = wintypes.DWORD(0)
        thread_id = self._user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        if not thread_id or not pid.value:
            return None
        handle = self._kernel32.OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION, False, pid.value
        )
        if not handle:
            return None
        try:
            buffer = ctypes.create_unicode_buffer(MAX_PATH)
            size = wintypes.DWORD(MAX_PATH)
            if not self._kernel32.QueryFullProcessImageNameW(
                handle, 0, buffer, ctypes.byref(size)
            ):
                return None
            full_path = buffer.value
            if not full_path:
                return None
            return full_path.replace("/", "\\").rsplit("\\", 1)[-1]
        finally:
            self._kernel32.CloseHandle(handle)

    def _idle_seconds(self) -> int:
        info = _LastInputInfo()
        info.cbSize = ctypes.sizeof(_LastInputInfo)
        if not self._user32.GetLastInputInfo(ctypes.byref(info)):
            return 0
        tick = int(self._kernel32.GetTickCount64()) & 0xFFFFFFFF
        delta_ms = (tick - int(info.dwTime)) & 0xFFFFFFFF
        return int(delta_ms // 1000)

    def _is_fullscreen(self, hwnd) -> bool:
        if not hwnd:
            return False
        # 最小化和普通最大化都不算全屏；最大化窗口覆盖的是工作区而不是整块显示器。
        if (
            not self._user32.IsWindowVisible(hwnd)
            or self._user32.IsIconic(hwnd)
            or self._user32.IsZoomed(hwnd)
        ):
            return False
        rect = _Rect()
        if not self._user32.GetWindowRect(hwnd, ctypes.byref(rect)):
            return False
        monitor = self._user32.MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)
        if not monitor:
            return False
        info = _MonitorInfo()
        info.cbSize = ctypes.sizeof(_MonitorInfo)
        if not self._user32.GetMonitorInfoW(monitor, ctypes.byref(info)):
            return False
        screen = info.rcMonitor
        tolerance = self._tolerance
        return (
            rect.left <= screen.left + tolerance
            and rect.top <= screen.top + tolerance
            and rect.right >= screen.right - tolerance
            and rect.bottom >= screen.bottom - tolerance
        )


class JobWatcher:
    """跟踪指定 PID 的运行、结束与失败；读不到时不推断退出。"""

    def __init__(self, pid: int) -> None:
        _require_windows()
        self.pid = int(pid)
        self._kernel32 = _load_kernel32()
        self._kernel32.WaitForSingleObject.argtypes = [wintypes.HANDLE, wintypes.DWORD]
        self._kernel32.WaitForSingleObject.restype = wintypes.DWORD
        self._kernel32.GetExitCodeProcess.argtypes = [
            wintypes.HANDLE,
            ctypes.POINTER(wintypes.DWORD),
        ]
        self._kernel32.GetExitCodeProcess.restype = wintypes.BOOL
        self._handle = None

    def _ensure_handle(self):
        if self._handle is not None:
            return self._handle
        handle = self._kernel32.OpenProcess(
            SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, False, self.pid
        )
        if handle:
            self._handle = handle
        return handle

    def job_state(self) -> str | None:
        handle = self._ensure_handle()
        if not handle:
            # 进程不存在、权限不足或暂时读不到都不推断退出。
            return None
        wait = self._kernel32.WaitForSingleObject(handle, 0)
        if wait == WAIT_TIMEOUT:
            return "running"
        if wait != WAIT_OBJECT_0:
            return None
        code = wintypes.DWORD(0)
        if not self._kernel32.GetExitCodeProcess(handle, ctypes.byref(code)):
            # 已确认退出但退出码未知：只能报告 ended。
            return "ended"
        return "failed" if code.value != 0 else "ended"

    def close(self) -> None:
        if self._handle:
            self._kernel32.CloseHandle(self._handle)
            self._handle = None
