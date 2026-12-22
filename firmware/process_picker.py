"""栖页进程跟踪启动器：选择本机正在运行的程序，复用 voice_agent.py --context --watch-pid。"""
from __future__ import annotations

import ctypes
from ctypes import wintypes
from dataclasses import dataclass
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parent
PC_LIBS = ROOT / ".debug-tools" / "pc-libs"
if str(PC_LIBS) not in sys.path:
    sys.path.insert(0, str(PC_LIBS))
import psutil

VOICE_AGENT = ROOT / "voice_agent.py"
EVENT_NAME = r"Local\QiyeVoiceStop"
EVENT_MODIFY_STATE = 0x0002
PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
SYNCHRONIZE = 0x00100000

PAPER, WHITE, INK, MUTED, ORANGE = "#F5F4F2", "#FFFFFF", "#1B1B1D", "#676769", "#FF874D"
FAMILY = "Microsoft YaHei UI"


@dataclass(frozen=True)
class ProcessInfo:
    pid: int
    name: str
    title: str = ""
    created: float | None = None


def _kernel32():
    if sys.platform != "win32":
        raise RuntimeError("进程跟踪启动器仅支持 Windows")
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    kernel.CloseHandle.restype = wintypes.BOOL
    kernel.CreateEventW.argtypes = [wintypes.LPVOID, wintypes.BOOL, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.CreateEventW.restype = wintypes.HANDLE
    kernel.OpenEventW.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.LPCWSTR]
    kernel.OpenEventW.restype = wintypes.HANDLE
    kernel.SetEvent.argtypes = [wintypes.HANDLE]
    kernel.SetEvent.restype = wintypes.BOOL
    return kernel


def backend_running() -> bool:
    """与 voice_agent.py 使用同一个命名事件判断后台是否在运行。"""
    kernel = _kernel32()
    handle = kernel.CreateEventW(None, True, False, EVENT_NAME)
    exists = ctypes.get_last_error() == 183
    if handle:
        kernel.CloseHandle(handle)
    return exists


def stop_backend(timeout: float = 8.0) -> bool:
    """沿用语音后台的停止事件，等待旧进程释放后再允许新后台启动。"""
    kernel = _kernel32()
    handle = kernel.OpenEventW(EVENT_MODIFY_STATE | SYNCHRONIZE, False, EVENT_NAME)
    if handle:
        kernel.SetEvent(handle)
        kernel.CloseHandle(handle)
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        if not backend_running():
            return True
        time.sleep(0.1)
    return not backend_running()


def _window_processes() -> list[tuple[int, str]]:
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    enum_proc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user32.EnumWindows.argtypes = [enum_proc, wintypes.LPARAM]
    user32.EnumWindows.restype = wintypes.BOOL
    user32.IsWindowVisible.argtypes = [wintypes.HWND]
    user32.IsWindowVisible.restype = wintypes.BOOL
    user32.GetWindowTextLengthW.argtypes = [wintypes.HWND]
    user32.GetWindowTextLengthW.restype = ctypes.c_int
    user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetWindowTextW.restype = ctypes.c_int
    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.GetWindowThreadProcessId.restype = wintypes.DWORD
    found: list[tuple[int, str]] = []

    @enum_proc
    def collect(hwnd, _lparam):
        if not user32.IsWindowVisible(hwnd):
            return True
        length = user32.GetWindowTextLengthW(hwnd)
        if length <= 0:
            return True
        buffer = ctypes.create_unicode_buffer(length + 1)
        user32.GetWindowTextW(hwnd, buffer, length + 1)
        title = " ".join(buffer.value.split())
        if not title:
            return True
        pid = wintypes.DWORD(0)
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        if pid.value:
            found.append((pid.value, title))
        return True

    user32.EnumWindows(collect, 0)
    return found


def _process_meta(pid: int) -> tuple[str | None, float | None]:
    try:
        proc = psutil.Process(pid)
        return proc.name(), proc.create_time()
    except (psutil.NoSuchProcess, psutil.AccessDenied, psutil.ZombieProcess, OSError):
        return None, None


def list_processes(include_background: bool = False) -> list[ProcessInfo]:
    """默认列出有可见窗口的程序；勾选后台进程时列出全部可访问进程。"""
    windows: dict[int, str] = {}
    for pid, title in _window_processes():
        windows.setdefault(pid, title)
    own_pid = os.getpid()
    entries: list[ProcessInfo] = []
    if include_background:
        for proc in psutil.process_iter(["pid", "name"]):
            pid = proc.info["pid"]
            if pid <= 4 or pid == own_pid:
                continue
            name = proc.info.get("name")
            if not name:
                continue
            try:
                created = proc.create_time()
            except (psutil.NoSuchProcess, psutil.AccessDenied, psutil.ZombieProcess, OSError):
                created = None
            entries.append(ProcessInfo(pid, name, windows.get(pid, ""), created))
    else:
        for pid, title in windows.items():
            if pid == own_pid:
                continue
            name, created = _process_meta(pid)
            if name:
                entries.append(ProcessInfo(pid, name, title, created))
    entries.sort(key=lambda item: (item.name.lower(), item.pid))
    return entries


def still_running(info: ProcessInfo) -> bool:
    try:
        proc = psutil.Process(info.pid)
        if proc.status() == psutil.STATUS_ZOMBIE:
            return False
        if info.created is not None and abs(proc.create_time() - info.created) > 0.01:
            return False
    except (psutil.NoSuchProcess, psutil.ZombieProcess):
        return False
    except (psutil.AccessDenied, OSError):
        # 读不到状态时交给 can_track 给出权限提示，不误报程序已结束。
        return True
    return True


def can_track(pid: int) -> bool:
    """与 JobWatcher 打开进程所需的权限一致；受限进程无法可靠回传状态。"""
    kernel = _kernel32()
    handle = kernel.OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
    if not handle:
        return False
    kernel.CloseHandle(handle)
    return True


def backend_python() -> str:
    executable = Path(sys.executable)
    if executable.name.lower() == "python.exe":
        windowless = executable.with_name("pythonw.exe")
        if windowless.exists():
            return str(windowless)
    return str(executable)


def backend_command(pid: int) -> list[str]:
    if not isinstance(pid, int) or isinstance(pid, bool) or pid < 1:
        raise ValueError("PID 必须为正整数")
    return [backend_python(), str(VOICE_AGENT), "--context", "--watch-pid", str(pid)]


def launch_backend(pid: int) -> subprocess.Popen:
    flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
    return subprocess.Popen(
        backend_command(pid),
        cwd=str(ROOT),
        stdin=subprocess.DEVNULL,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
        close_fds=True,
        creationflags=flags,
    )


class Picker:
    def __init__(self, root, *, embedded=False, on_done=None, on_cancel=None, guard=None):
        import tkinter as tk
        from tkinter import messagebox, ttk

        self.tk = tk
        self.messagebox = messagebox
        self.root = root
        self.embedded = embedded
        self.on_done = on_done
        self.on_cancel = on_cancel
        self.guard = guard
        self.window = root.winfo_toplevel() if embedded else root
        self.entries: list[ProcessInfo] = []
        self.shown: dict[str, ProcessInfo] = {}
        self.show_all = tk.BooleanVar(value=False)
        root.configure(bg=PAPER)
        if not embedded:
            root.title("栖页 · 进程跟踪")
            root.geometry("680x520")
            root.minsize(560, 420)

        def label(parent, value, size=13, color=INK, bold=False):
            return tk.Label(parent, text=value, font=(FAMILY, -size, "bold" if bold else "normal"),
                            bg=parent["bg"], fg=color, anchor="w", justify="left")

        def button(parent, text, action, primary=False):
            return tk.Button(parent, text=text, font=(FAMILY, -14), command=action, cursor="hand2",
                             relief="flat", bd=0, bg=INK if primary else "#ECEBE9",
                             fg=WHITE if primary else INK, activebackground=ORANGE,
                             activeforeground=INK, padx=14, pady=8, highlightthickness=0)

        header = tk.Frame(root, bg=PAPER)
        header.pack(fill="x", padx=22, pady=(18, 4))
        title_box = tk.Frame(header, bg=PAPER)
        title_box.pack(side="left", fill="x", expand=True)
        label(title_box, "选择要跟踪的程序", 22, bold=True).pack(anchor="w")
        label(title_box, "程序结束或失败后会通过现有工作台反馈，跟踪期间保持语音与环境感知后台运行。",
              12, MUTED).pack(anchor="w", pady=(4, 0))
        button(header, "刷新列表", self.refresh).pack(side="right")

        toolbar = tk.Frame(root, bg=PAPER)
        toolbar.pack(fill="x", padx=22, pady=(10, 8))
        label(toolbar, "搜索", 13, MUTED).pack(side="left")
        search_box = tk.Frame(toolbar, bg=WHITE)
        search_box.pack(side="left", fill="x", expand=True, padx=(10, 12))
        self.search = tk.Entry(search_box, relief="flat", bg=WHITE, font=(FAMILY, -13), fg=INK,
                               insertbackground=INK)
        self.search.pack(side="left", fill="x", expand=True, padx=10, ipady=7)
        self.search.bind("<KeyRelease>", lambda _event: self.apply_filter())
        tk.Checkbutton(toolbar, text="显示后台进程", variable=self.show_all, command=self.refresh,
                       bg=PAPER, activebackground=PAPER, selectcolor=WHITE, font=(FAMILY, -13),
                       fg=INK, highlightthickness=0, bd=0, cursor="hand2").pack(side="right")

        table = tk.Frame(root, bg=WHITE)
        table.pack(fill="both", expand=True, padx=22, pady=(0, 12))
        style = ttk.Style(root)
        try:
            style.theme_use("clam")
        except tk.TclError:
            pass
        style.configure("Picker.Treeview", background=WHITE, fieldbackground=WHITE, foreground=INK,
                        rowheight=30, font=(FAMILY, -13), borderwidth=0)
        style.configure("Picker.Treeview.Heading", background="#ECEBE9", foreground=MUTED,
                        relief="flat", font=(FAMILY, -12, "bold"))
        style.map("Picker.Treeview", background=[("selected", "#FFE3D3")], foreground=[("selected", INK)])
        style.map("Picker.Treeview.Heading", background=[("active", "#E3E2E0")])
        self.tree = ttk.Treeview(table, columns=("name", "pid", "title"), show="headings",
                                 selectmode="browse", style="Picker.Treeview")
        self.tree.heading("name", text="程序", anchor="w")
        self.tree.heading("pid", text="PID", anchor="center")
        self.tree.heading("title", text="窗口", anchor="w")
        self.tree.column("name", width=190, stretch=False, anchor="w")
        self.tree.column("pid", width=70, stretch=False, anchor="center")
        self.tree.column("title", width=330, stretch=True, anchor="w")
        scroll = ttk.Scrollbar(table, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        self.tree.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")
        self.tree.bind("<Double-1>", lambda _event: self.start())
        self.tree.bind("<Return>", lambda _event: self.start())

        footer = tk.Frame(root, bg=PAPER)
        footer.pack(fill="x", padx=22, pady=(0, 18))
        self.status = label(footer, "正在读取程序列表…", 12, MUTED)
        self.status.pack(side="left", fill="x", expand=True)
        self.close_button = button(footer, "返回总览" if embedded else "关闭", self.close)
        self.close_button.pack(side="right", padx=(8, 0))
        self.start_button = button(footer, "开始跟踪", self.start, primary=True)
        self.start_button.pack(side="right")

        self.refresh()
        self.search.focus_set()

    def close(self):
        if self.embedded:
            if self.on_cancel:
                self.on_cancel()
        else:
            self.window.destroy()

    def refresh(self):
        self.status.config(text="正在读取程序列表…")
        self.root.update_idletasks()
        try:
            self.entries = list_processes(self.show_all.get())
        except Exception as exc:  # 读取失败时保留窗口，方便用户重试
            self.entries = []
            self.tree.delete(*self.tree.get_children())
            self.shown.clear()
            self.status.config(text="读取程序列表失败")
            self.messagebox.showerror("栖页", f"读取程序列表失败：{exc}", parent=self.window)
            return
        self.apply_filter()

    def apply_filter(self):
        query = self.search.get().strip().lower()
        self.tree.delete(*self.tree.get_children())
        self.shown.clear()
        for entry in self.entries:
            haystack = f"{entry.name} {entry.title} {entry.pid}".lower()
            if query and query not in haystack:
                continue
            iid = str(len(self.shown))
            self.tree.insert("", "end", iid=iid, values=(entry.name, entry.pid, entry.title))
            self.shown[iid] = entry
        if not self.entries:
            hint = "没有可显示的程序" if not self.show_all.get() else "没有读取到可访问的进程"
        else:
            hint = f"显示 {len(self.shown)} 个，共 {len(self.entries)} 个"
            if not self.show_all.get():
                hint += " · 勾选「显示后台进程」查看更多"
        self.status.config(text=hint)

    def start(self):
        selection = self.tree.selection()
        if not selection:
            self.messagebox.showinfo("栖页", "请先在列表中选择一个正在运行的程序。", parent=self.window)
            return
        info = self.shown.get(selection[0])
        if info is None:
            return
        if not still_running(info):
            self.messagebox.showwarning("栖页", "该程序已经结束，请刷新列表后重新选择。", parent=self.window)
            self.refresh()
            return
        if not can_track(info.pid):
            self.messagebox.showwarning(
                "栖页",
                "当前权限无法跟踪该程序（可能由管理员启动）。\n请选择普通用户程序，或以管理员身份运行本工具。",
                parent=self.window)
            return
        if self.guard:
            blocked = self.guard(info)
            if blocked:
                self.messagebox.showwarning("栖页", blocked, parent=self.window)
                return
        if backend_running():
            if not self.messagebox.askyesno(
                    "栖页",
                    "语音后台已在运行。\n开始进程跟踪会先停止当前后台，再以感知与跟踪模式重新启动，"
                    "可能需要重新输入 API Key。\n是否继续？",
                    parent=self.window):
                return
            self.status.config(text="正在停止原有语音后台…")
            self.root.update_idletasks()
            if not stop_backend():
                self.status.config(text="未能停止原有语音后台")
                self.messagebox.showerror(
                    "栖页", "未能停止现有语音后台。请先运行「停止语音后台.cmd」后重试。", parent=self.window)
                return
        try:
            proc = launch_backend(info.pid)
        except (OSError, ValueError) as exc:
            self.status.config(text="后台启动失败")
            self.messagebox.showerror("栖页", f"后台启动失败：{exc}", parent=self.window)
            return
        self.start_button.config(state="disabled")
        self.status.config(text=f"已启动跟踪：{info.name}（PID {info.pid}）")
        self.root.update_idletasks()
        self.pending_info = info
        self.root.after(500, lambda: self.finish_launch(proc))

    def finish_launch(self, proc):
        info = getattr(self, "pending_info", None)
        self.pending_info = None
        if proc.poll() is not None:
            self.start_button.config(state="normal")
            self.status.config(text="跟踪后台启动后退出")
            self.messagebox.showwarning(
                "栖页",
                f"跟踪后台已退出（退出码 {proc.returncode}）。\n请确认密钥或运行环境后重试。",
                parent=self.window)
            return
        if self.embedded:
            self.start_button.config(state="normal")
            if self.on_done and info is not None:
                self.on_done(info)
            return
        self.root.destroy()


def main():
    if sys.platform != "win32":
        raise SystemExit("进程跟踪启动器仅支持 Windows")
    import tkinter as tk
    root = tk.Tk()
    Picker(root)
    root.mainloop()


if __name__ == "__main__":
    main()
