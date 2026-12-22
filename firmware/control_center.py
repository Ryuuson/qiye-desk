"""栖页电脑端控制中心：统一管理后台、设备状态、资源工具与进程跟踪。"""
from __future__ import annotations

import json
from pathlib import Path
import queue
import socket
import subprocess
import sys
import threading
import time
import webbrowser

from PIL import Image, ImageDraw, ImageTk

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parent
for extra in (ROOT, ROOT / ".debug-tools" / "pc-libs", ROOT / ".debug-tools" / "esptool-py", REPO):
    if str(extra) not in sys.path:
        sys.path.insert(0, str(extra))

import process_picker as pp  # noqa: E402
import psutil  # noqa: E402
import pc_companion as pc  # noqa: E402

PAPER = "#F4F0E9"
CARD = "#FFFEFB"
INK = "#211F1C"
MUTED = "#716D66"
ORANGE = "#FF874D"
ORANGE_SOFT = "#FFF1E6"
LINE = "#ECE5DB"
SHADOW = "#E8E0D4"
SUCCESS = "#2F7D4F"
SUCCESS_BG = "#EAF4EC"
WARNING = "#A75B17"
WARNING_BG = "#FFF2E4"
ERROR = "#AA4933"
ERROR_BG = "#F8E9E3"
FAMILY = "Microsoft YaHei UI"
WIDTH = 800
COLLAPSED_HEIGHT = 580
EXPANDED_HEIGHT = 760
TOOL_HEIGHTS = {"resource": 760, "picker": 620}
LOG_URL = "http://127.0.0.1:5051/"
TOOL_SCRIPTS = {
    "resource_tool.py": "资源包工具",
    "process_picker.py": "进程跟踪",
    "agent_window.py": "栖页问答窗口",
}


def make_round_photo(width, height, radius, fill, border="", border_width=0):
    scale = 4
    img = Image.new("RGBA", (width * scale, height * scale), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    outline = border if border else None
    draw.rounded_rectangle(
        (0, 0, width * scale - 1, height * scale - 1),
        radius=radius * scale,
        fill=fill,
        outline=outline,
        width=max(1, border_width * scale) if outline else 0,
    )
    img = img.resize((width, height), Image.LANCZOS)
    return ImageTk.PhotoImage(img)


def shorten(text, limit):
    return text if len(text) <= limit else text[: max(1, limit - 1)] + "…"


NAIFROG_PET = ROOT / "assets" / "pet" / "naifrog" / "TF卡资源" / "qiye" / "pet"


def naifrog_image(pose, width, height):
    """Use the same animated pack and static Naifrog fallback as the device."""
    static = ROOT / "TF卡资源" / "qiye" / "pet"
    for folder in (NAIFROG_PET / pose, static / pose, NAIFROG_PET / "idle", static / "idle"):
        try:
            raw = (folder / "00.rgba").read_bytes()
        except OSError:
            continue
        if len(raw) == 96 * 104 * 4:
            image = Image.frombytes("RGBA", (96, 104), raw, "raw", "BGRA")
            return image.resize((width, height), Image.LANCZOS)
    # Keep a recognizable tray icon even in an incomplete installation.
    icon = Image.new("RGBA", (64, 64))
    draw = ImageDraw.Draw(icon)
    draw.ellipse((6, 5, 55, 54), outline=ORANGE, width=10)
    draw.line((37, 37, 57, 57), fill=ORANGE, width=9)
    return icon.resize((width, height), Image.LANCZOS)


class RoundedButton:
    def __init__(self, root, text, command, x, y, width, height, *, primary=False,
                 radius=14, font_size=12):
        self.width, self.height = width, height
        self.command = command
        self.state = "normal"
        self.primary = primary
        self.canvas = __import__("tkinter").Canvas(
            root, width=width, height=height, bg=CARD, highlightthickness=0, bd=0)
        self.canvas.place(x=x, y=y)
        if primary:
            self.styles = {
                "normal": ("#FF874D", INK, ""),
                "hover": ("#FF9D6D", INK, ""),
                "disabled": ("#F6D9C8", "#B4A196", ""),
            }
        else:
            self.styles = {
                "normal": ("#F1ECE4", INK, LINE),
                "hover": ("#E9E2D7", INK, LINE),
                "disabled": ("#F6F3EE", "#BDB6AC", LINE),
            }
        self.images = {
            name: make_round_photo(width, height, radius, fill, border, 1 if border else 0)
            for name, (fill, _fg, border) in self.styles.items()
        }
        self.bg_item = self.canvas.create_image(width / 2, height / 2, image=self.images["normal"])
        self.text_item = self.canvas.create_text(
            width / 2, height / 2, text=text, font=(FAMILY, -font_size, "bold"), fill=INK)
        self.canvas.bind("<Button-1>", self._click)
        self.canvas.bind("<Enter>", self._enter)
        self.canvas.bind("<Leave>", self._leave)
        self._paint()

    def _paint(self):
        key = "disabled" if self.state == "disabled" else ("hover" if getattr(self, "hover", False) else "normal")
        fill, fg, _border = self.styles[key]
        self.canvas.itemconfigure(self.bg_item, image=self.images[key])
        self.canvas.itemconfigure(self.text_item, fill=fg)
        self.canvas.configure(cursor="hand2" if self.state == "normal" else "")

    def _enter(self, _event):
        if self.state == "normal":
            self.hover = True
            self._paint()

    def _leave(self, _event):
        self.hover = False
        self._paint()

    def _click(self, _event):
        if self.state == "normal":
            self.command()

    def set_state(self, state, text=None):
        self.state = state
        if text is not None:
            self.canvas.itemconfigure(self.text_item, text=text)
        self._paint()


class TileButton:
    def __init__(self, root, number, title, subtitle, command, x, y, width, height):
        self.command = command
        self.state = "normal"
        self.width, self.height = width, height
        self.canvas = __import__("tkinter").Canvas(
            root, width=width, height=height, bg=CARD, highlightthickness=0, bd=0)
        self.canvas.place(x=x, y=y)
        fills = {"normal": ("#F7F3EC", LINE), "hover": ("#FFF0E4", "#F7D2BA"),
                 "disabled": ("#F7F5F1", "#EEE8DF")}
        self.images = {
            name: make_round_photo(width, height, 16, fill, border, 1)
            for name, (fill, border) in fills.items()
        }
        self.bg_item = self.canvas.create_image(width / 2, height / 2, image=self.images["normal"])
        self.num_item = self.canvas.create_text(
            18, 20, text=number, anchor="w", font=(FAMILY, -10, "bold"), fill=ORANGE)
        self.title_item = self.canvas.create_text(
            18, 43, text=title, anchor="w", font=(FAMILY, -13, "bold"), fill=INK)
        self.sub_item = self.canvas.create_text(
            18, 64, text=subtitle, anchor="w", font=(FAMILY, -10), fill=MUTED)
        self.canvas.bind("<Button-1>", self._click)
        self.canvas.bind("<Enter>", self._enter)
        self.canvas.bind("<Leave>", self._leave)

    def _paint(self):
        key = "disabled" if self.state == "disabled" else ("hover" if getattr(self, "hover", False) else "normal")
        self.canvas.itemconfigure(self.bg_item, image=self.images[key])
        self.canvas.configure(cursor="hand2" if self.state == "normal" else "")

    def _enter(self, _event):
        if self.state == "normal":
            self.hover = True
            self._paint()

    def _leave(self, _event):
        self.hover = False
        self._paint()

    def _click(self, _event):
        if self.state == "normal":
            self.command()

    def set_state(self, state):
        self.state = state
        self._paint()


class StatusPill:
    TONES = {
        "neutral": ("#F0ECE4", MUTED, "#B9B2A7"),
        "success": (SUCCESS_BG, SUCCESS, SUCCESS),
        "warning": (WARNING_BG, WARNING, ORANGE),
        "error": (ERROR_BG, ERROR, ERROR),
    }

    def __init__(self, root, x, y, text, width=150, height=34):
        self.width, self.height = width, height
        self.canvas = __import__("tkinter").Canvas(
            root, width=width, height=height, bg=PAPER, highlightthickness=0, bd=0)
        self.canvas.place(x=x, y=y)
        self.images = {}
        self.bg_item = self.canvas.create_image(width / 2, height / 2)
        self.dot_item = self.canvas.create_oval(15, height / 2 - 4, 23, height / 2 + 4, outline="")
        self.text_item = self.canvas.create_text(
            30, height / 2 + 1, text=text, anchor="w", font=(FAMILY, -12, "bold"), fill=MUTED)
        self.set(text, "neutral")

    def set(self, text, tone):
        fill, fg, dot = self.TONES.get(tone, self.TONES["neutral"])
        key = (tone,)
        if key not in self.images:
            self.images[key] = make_round_photo(self.width, self.height, self.height // 2, fill)
        self.canvas.itemconfigure(self.bg_item, image=self.images[key])
        self.canvas.itemconfigure(self.dot_item, fill=dot)
        self.canvas.itemconfigure(self.text_item, text=text, fill=fg)


def script_running(script):
    try:
        for proc in psutil.process_iter(["pid", "cmdline"]):
            cmd = proc.info.get("cmdline") or []
            if any(Path(str(arg)).name.lower() == script for arg in cmd):
                return True
    except (psutil.Error, OSError):
        pass
    return False


def collect_processes():
    """Read process roles once: backend details, tracked PID, and serial-risk tools."""
    voices, blockers, running = [], [], set()
    for proc in psutil.process_iter(["pid", "name", "cmdline"]):
        try:
            cmd = proc.info.get("cmdline") or []
        except (psutil.Error, OSError):
            continue
        parts = [str(arg) for arg in cmd]
        names = {Path(arg).name.lower() for arg in parts if arg}
        if "voice_agent.py" in names and "--stop" not in parts:
            watch = None
            for index, arg in enumerate(parts):
                if arg == "--watch-pid" and index + 1 < len(parts):
                    try:
                        watch = int(parts[index + 1])
                    except ValueError:
                        watch = None
            voices.append({"pid": proc.info.get("pid"), "context": "--context" in parts, "watch": watch})
        if "pc_companion.py" in names and "monitor" in parts:
            blockers.append(("电脑助手", proc.info.get("pid")))
        if "desk_pack.py" in names:
            blockers.append(("资源写入", proc.info.get("pid")))
        if "resource_tool.py" in names:
            blockers.append(("资源包工具", proc.info.get("pid")))
        for script in TOOL_SCRIPTS:
            if script in names:
                running.add(script)
    return {"voices": voices, "blockers": blockers, "tools": running}


def board_ports():
    try:
        return pc.board_ports()
    except (OSError, ValueError):
        return []


def port_is_open(port=5051):
    try:
        with socket.create_connection(("127.0.0.1", port), timeout=0.25):
            return True
    except OSError:
        return False


KEY_PROMPT_TITLE = "栖页语音后台"


def key_prompt_window():
    """Return (hwnd, pid) for the voice backend's API key prompt, if open."""
    if sys.platform != "win32":
        return None
    try:
        import ctypes
        from ctypes import wintypes
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.FindWindowW.argtypes = [wintypes.LPCWSTR, wintypes.LPCWSTR]
        user32.FindWindowW.restype = wintypes.HWND
        hwnd = user32.FindWindowW(None, KEY_PROMPT_TITLE)
        if not hwnd:
            return None
        user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND,
                                                    ctypes.POINTER(wintypes.DWORD)]
        pid = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
        return int(hwnd), int(pid.value)
    except Exception:
        return None


def close_key_prompt():
    """Dismiss the key prompt (same as clicking Cancel) so startup can end cleanly."""
    info = key_prompt_window()
    if not info:
        return False
    try:
        import ctypes
        from ctypes import wintypes
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        user32.PostMessageW.argtypes = [wintypes.HWND, wintypes.UINT,
                                        wintypes.WPARAM, wintypes.LPARAM]
        user32.PostMessageW.restype = wintypes.BOOL
        return bool(user32.PostMessageW(info[0], 0x0010, 0, 0))
    except Exception:
        return False


def describe_blockers(state):
    labels = {
        "电脑助手": "独立电脑助手（pc_companion 监控）",
        "资源写入": "资源写入（desk_pack.py）",
        "资源包工具": "独立打开的资源包工具",
    }
    items = []
    for name, pid in state.get("blockers", []):
        label = labels.get(name, name)
        items.append(f"{label}（PID {pid}）" if pid else label)
    return "、".join(dict.fromkeys(items))


def serial_where(state):
    return f"串口 {state['port']}" if state.get("port") else "串口"


class ControlCenter:
    def __init__(self, root, *, tray=True):
        import tkinter as tk
        from tkinter import messagebox

        self.tk = tk
        self.messagebox = messagebox
        self.root = root
        self.db = pc.database()
        self.busy = False
        self.center_starting = False
        self.launch_proc = None
        self.expect_context = False
        self.launched_context = False
        self.backend_since = None
        self.expanded = False
        self.closing = False
        self.poll_id = None
        self.tick_id = None
        self.window_height = COLLAPSED_HEIGHT
        self.last_state = None
        self.last_feedback = ""
        self.log_lines = []
        self.results = queue.Queue()
        self.bg_photo = None
        self.frog_photos = {}
        self.frog_pose = None
        self.tool_frame = None
        self.tool_view = None
        self.tool_kind = None
        self.tray_icon = None
        self.tray_enabled = tray
        self.hidden = False

        root.title("栖页 · 控制中心")
        try:
            self.window_icon = ImageTk.PhotoImage(naifrog_image("idle", 64, 64))
            root.iconphoto(True, self.window_icon)
        except Exception:
            self.window_icon = None
        root.configure(bg=PAPER)
        root.geometry(f"{WIDTH}x{COLLAPSED_HEIGHT}")
        root.resizable(False, False)
        root.protocol("WM_DELETE_WINDOW", self.on_close)

        self.canvas = tk.Canvas(root, width=WIDTH, height=COLLAPSED_HEIGHT, bg=PAPER,
                                highlightthickness=0, bd=0)
        self.canvas.place(x=0, y=0)
        self.bg_item = self.canvas.create_image(0, 0, anchor="nw")
        self.build_widgets()
        self.render_background()
        self.refresh_state(initial=True)
        self.setup_tray()
        self.root.bind("<Unmap>", self.on_minimize, add="+")
        self.poll_id = self.root.after(120, self.poll_results)
        self.tick_id = self.root.after(900, self.tick)

    # ---------- static layout ----------

    def build_widgets(self):
        tk = self.tk
        c = self.canvas
        title_font = (FAMILY, -23, "bold")
        c.create_text(24, 18, text="QIYE", anchor="nw", font=title_font, fill=ORANGE)
        c.create_text(100, 18, text="栖页", anchor="nw", font=(FAMILY, -22, "bold"), fill=INK)
        c.create_line(160, 23, 160, 49, fill="#DCD4C8", width=1)
        c.create_text(174, 27, text="电脑端控制中心", anchor="nw", font=(FAMILY, -12), fill=MUTED)
        c.create_text(174, 44, text="管理栖页后台、资源与连接", anchor="nw", font=(FAMILY, -10), fill=MUTED)

        self.top_pill = StatusPill(self.root, 626, 20, "未连接")

        # Device card
        c.create_text(44, 94, text="设备", anchor="nw", font=(FAMILY, -15, "bold"), fill=INK)
        c.create_text(260, 97, text="USB 实时状态", anchor="ne", font=(FAMILY, -10), fill=MUTED)
        self.frog_item = c.create_image(152, 164, anchor="center")
        self.load_frog_photos()

        self.device_values = {}
        device_rows = [("usb", "USB 连接", 246), ("port", "当前串口", 278),
                       ("sync", "最近同步", 310), ("focus", "当前专注", 342)]
        for key, label, y in device_rows:
            c.create_text(44, y, text=label, anchor="w", font=(FAMILY, -11), fill=MUTED)
            self.device_values[key] = c.create_text(
                260, y, text="—", anchor="e", font=(FAMILY, -12), fill=INK)

        # Services card
        c.create_text(316, 94, text="后台服务", anchor="nw", font=(FAMILY, -15, "bold"), fill=INK)
        self.service_badge = c.create_text(756, 98, text="● 已停止", anchor="ne",
                                           font=(FAMILY, -11, "bold"), fill=MUTED)
        cols = [("voice", "语音助手", 316), ("env", "环境感知", 464), ("track", "当前跟踪", 612)]
        for index, (key, label, x) in enumerate(cols):
            c.create_text(x, 126, text=label, anchor="w", font=(FAMILY, -11), fill=MUTED)
            if index:
                c.create_line(x - 12, 124, x - 12, 156, fill="#EFEAE1", width=1)
            self.device_values[key] = c.create_text(
                x, 148, text="—", anchor="w", font=(FAMILY, -12, "bold"), fill=INK)
        self.start_button = RoundedButton(self.root, "启动全部服务", self.start_backend,
                                          316, 173, 158, 34, primary=True, radius=13, font_size=12)
        self.stop_button = RoundedButton(self.root, "停止后台", self.stop_backend,
                                         486, 173, 108, 34, radius=13, font_size=12)
        c.create_text(608, 190, text="默认含语音、工作台、感知", anchor="w",
                      font=(FAMILY, -10), fill=MUTED)

        # Shortcuts card
        c.create_text(316, 252, text="快捷功能", anchor="nw", font=(FAMILY, -15, "bold"), fill=INK)
        c.create_text(756, 256, text="日常交互仍在设备屏幕", anchor="ne", font=(FAMILY, -10), fill=MUTED)
        tiles = [
            ("01", "资源中心", "编辑与导出", self.open_resource_center),
            ("02", "主题与角色", "预览与安装", self.open_resource_tool),
            ("03", "进程跟踪", "选择程序", self.open_process_picker),
            ("04", "专注记录", "近七天与问答", self.open_focus_window),
        ]
        self.tiles = []
        for index, (number, title, subtitle, action) in enumerate(tiles):
            self.tiles.append(TileButton(self.root, number, title, subtitle, action,
                                         316 + index * 113, 281, 101, 89))

        # Footer
        self.feedback_dot = c.create_oval(44, 438, 52, 446, fill=ORANGE, outline="")
        self.feedback_item = c.create_text(60, 442, text="就绪 · 统一管理栖页后台与电脑工具",
                                           anchor="w", font=(FAMILY, -13, "bold"), fill=INK)
        self.detail_item = c.create_text(44, 470, text="日常交互仍在设备屏幕完成；关闭窗口会隐藏到系统托盘，后台继续运行。",
                                         anchor="w", font=(FAMILY, -11), fill=MUTED)
        self.hint_item = c.create_text(44, 496, text="展开日志可查看启动、串口连接和工具操作记录。",
                                       anchor="w", font=(FAMILY, -10), fill="#928C83")
        self.toggle_item = c.create_text(756, 442, text="展开日志 ▾", anchor="e",
                                         font=(FAMILY, -11, "bold"), fill=ORANGE)
        c.tag_bind(self.toggle_item, "<Button-1>", lambda _event: self.toggle_log())
        c.tag_bind(self.toggle_item, "<Enter>", lambda _event: self.canvas.configure(cursor="hand2"))
        c.tag_bind(self.toggle_item, "<Leave>", lambda _event: self.canvas.configure(cursor=""))
        self.log_widget = tk.Text(self.root, bg="#F8F5EF", fg="#55514B", relief="flat", bd=0,
                                  font=(FAMILY, -10), wrap="word", padx=0, pady=0,
                                  highlightthickness=0, spacing1=2, spacing3=2, state="disabled")

    def load_frog_photos(self):
        for pose in ("idle", "focus"):
            self.frog_photos[pose] = ImageTk.PhotoImage(naifrog_image(pose, 126, 136))
        self.frog_pose = "idle"
        self.canvas.itemconfigure(self.frog_item, image=self.frog_photos["idle"])

    def render_background(self):
        width, height = WIDTH, self.window_height
        scale = 2
        img = Image.new("RGB", (width * scale, height * scale), PAPER)
        draw = ImageDraw.Draw(img)

        def card(x, y, w, h, radius=22, fill=CARD):
            draw.rounded_rectangle(
                ((x) * scale, (y + 4) * scale, (x + w) * scale, (y + h + 4) * scale),
                radius=radius * scale, fill=SHADOW)
            draw.rounded_rectangle(
                (x * scale, y * scale, (x + w) * scale, (y + h) * scale),
                radius=radius * scale, fill=fill, outline=LINE, width=scale)

        card(24, 76, 256, 318)
        card(296, 76, 480, 146)
        card(296, 236, 480, 158)
        footer_height = height - 420 - 28
        card(24, 420, 752, footer_height)

        # Frog stage inside the device card.
        draw.ellipse((112 * scale, 211 * scale, 192 * scale, 229 * scale), fill="#EDE3D8")
        draw.ellipse((94 * scale, 107 * scale, 210 * scale, 223 * scale),
                     fill=ORANGE_SOFT, outline="#F8D6BF", width=scale)
        draw.arc((101 * scale, 114 * scale, 203 * scale, 216 * scale), 205, 322,
                 fill="#FFE0CB", width=2 * scale)

        if self.expanded:
            log_top = 482
            log_height = height - 28 - 18 - log_top
            draw.rounded_rectangle((38 * scale, log_top * scale, (width - 38) * scale,
                                    (log_top + log_height) * scale),
                                   radius=14 * scale, fill="#F8F5EF", outline="#EEE7DC", width=scale)

        img = img.resize((width, height), Image.LANCZOS)
        self.bg_photo = ImageTk.PhotoImage(img)
        self.canvas.itemconfigure(self.bg_item, image=self.bg_photo)

    # ---------- state ----------

    def read_device(self):
        try:
            row = self.db.execute("SELECT received,summary FROM device WHERE id=1").fetchone()
        except Exception:
            row = None
        if not row:
            return None, None
        try:
            return float(row[0]), json.loads(row[1])
        except (TypeError, ValueError, json.JSONDecodeError):
            return None, None

    def analyze(self):
        roles = collect_processes()
        ports = board_ports()
        port = ports[0] if len(ports) == 1 else None
        received, summary = self.read_device()
        now = time.time()
        fresh = bool(received and now - received <= 12)
        prompt = key_prompt_window()
        voice_pids = {item["pid"] for item in roles["voices"] if item.get("pid")}
        prompting = bool(prompt and (not voice_pids or prompt[1] in voice_pids))
        backend = (pp.backend_running() or bool(roles["voices"])) and not prompting
        if backend:
            if self.backend_since is None:
                self.backend_since = time.monotonic()
        else:
            self.backend_since = None
            self.expect_context = False
        if self.launch_proc is not None and backend:
            self.launch_proc = None
            self.launched_context = True
        starting = bool(self.launch_proc and self.launch_proc.poll() is None
                        and not backend and not prompting)
        context = any(item["context"] for item in roles["voices"])
        if not roles["voices"] and backend and (self.launched_context or self.expect_context):
            context = True
        watch_pid = next((item["watch"] for item in roles["voices"] if item.get("watch")), None)
        tracking = "无"
        if watch_pid:
            try:
                proc = psutil.Process(watch_pid)
                if proc.status() != psutil.STATUS_ZOMBIE:
                    tracking = f"{shorten(proc.name(), 12)} · {watch_pid}"
                else:
                    tracking = f"PID {watch_pid} · 已结束"
            except (psutil.Error, OSError):
                tracking = f"PID {watch_pid} · 已结束"
        blockers = roles["blockers"]
        if prompting:
            status, tone = "等待输入密钥", "warning"
        elif starting:
            status, tone = "后台启动中", "warning"
        elif backend and port and fresh:
            status, tone = "已连接", "success"
        elif backend and port and not fresh:
            if self.backend_since is not None and time.monotonic() - self.backend_since < 4:
                status, tone = "连接中", "warning"
            else:
                status, tone = "设备无响应", "warning"
        elif port and fresh:
            status, tone = "已连接", "success"
        elif port:
            status, tone = "待启动后台", "warning"
        else:
            status, tone = "未连接", "neutral"
        return {
            "ports": ports, "port": port, "received": received, "summary": summary,
            "fresh": fresh, "backend": backend, "starting": starting, "prompting": prompting,
            "context": context, "tracking": tracking, "watch_pid": watch_pid,
            "blockers": blockers,
            "tools": roles["tools"], "status": status, "tone": tone,
        }

    def format_sync(self, received):
        if not received:
            return "尚未同步", MUTED
        moment = time.localtime(received)
        now = time.localtime()
        same_day = moment[:3] == now[:3]
        text = time.strftime("%H:%M:%S" if same_day else "%m-%d %H:%M", moment)
        return text, INK if time.time() - received <= 12 else MUTED

    def format_focus(self, summary, fresh):
        if not summary:
            return "—", MUTED
        if not fresh:
            return "数据已过期", MUTED
        timer = summary.get("timer", 0)
        remaining = int(summary.get("remaining", 0))
        if timer == 1:
            return f"专注中 · 还剩 {remaining // 60:02d}:{remaining % 60:02d}", INK
        if timer == 2:
            return f"暂停 · 还剩 {remaining // 60:02d}:{remaining % 60:02d}", WARNING
        return "未在专注", INK

    def refresh_state(self, initial=False):
        state = self.analyze()
        if self.launch_proc is not None and self.launch_proc.poll() is not None:
            code = self.launch_proc.returncode
            self.launch_proc = None
            if not state["backend"] and not initial:
                self.append_log(f"后台进程已退出（代码 {code}），启动可能被取消")
                self.set_feedback("后台未启动，可能已取消启动或未输入密钥")
        self.current_state = state

        # Top pill
        self.top_pill.set(state["status"], state["tone"])

        # Device facts
        if not state["ports"]:
            usb_text, usb_color = "未连接", MUTED
        elif len(state["ports"]) == 1:
            usb_text, usb_color = "已接入", INK
        else:
            usb_text, usb_color = "多个串口", WARNING
        port_text = state["port"] or ("未发现" if not state["ports"] else "多个候选")
        sync_text, sync_color = self.format_sync(state["received"])
        focus_text, focus_color = self.format_focus(state["summary"], state["fresh"])
        for key, text, color in (("usb", usb_text, usb_color), ("port", port_text, INK),
                                 ("sync", sync_text, sync_color), ("focus", focus_text, focus_color)):
            self.canvas.itemconfigure(self.device_values[key], text=text, fill=color)

        # Services
        if state["prompting"]:
            voice_text, voice_color = "等待密钥", WARNING
            badge, badge_color = "● 等待输入密钥", WARNING
        elif state["backend"]:
            voice_text, voice_color = "运行中", SUCCESS
            badge, badge_color = "● 后台运行中", SUCCESS
        elif state["starting"]:
            voice_text, voice_color = "启动中", WARNING
            badge, badge_color = "● 后台启动中", WARNING
        else:
            voice_text, voice_color = "已停止", MUTED
            badge, badge_color = "● 后台已停止", MUTED
        if state["prompting"]:
            env_text = "待启动"
        elif state["backend"] and state["context"]:
            env_text = "已启用"
        elif state["starting"]:
            env_text = "启动中"
        else:
            env_text = "未启用"
        env_color = SUCCESS if state["backend"] and state["context"] else MUTED
        track_text = state["tracking"]
        track_color = INK if state["watch_pid"] else MUTED
        self.canvas.itemconfigure(self.device_values["voice"], text=voice_text, fill=voice_color)
        self.canvas.itemconfigure(self.device_values["env"], text=env_text, fill=env_color)
        self.canvas.itemconfigure(self.device_values["track"], text=track_text, fill=track_color)
        self.canvas.itemconfigure(self.service_badge, text=badge, fill=badge_color)

        # Buttons
        if self.busy:
            self.start_button.set_state("disabled", "请稍候…")
            self.stop_button.set_state("disabled", "停止后台")
        elif state["prompting"]:
            self.start_button.set_state("disabled", "等待密钥…")
            self.stop_button.set_state("normal", "取消启动")
        elif state["backend"]:
            self.start_button.set_state("disabled", "后台运行中")
            self.stop_button.set_state("normal", "停止后台")
        elif state["starting"]:
            self.start_button.set_state("disabled", "正在启动…")
            self.stop_button.set_state("disabled", "停止后台")
        else:
            self.start_button.set_state("normal", "启动全部服务")
            self.stop_button.set_state("disabled", "停止后台")

        # Frog pose follows real focus state once fresh data exists.
        timer = state["summary"].get("timer", 0) if state["summary"] and state["fresh"] else 0
        pose = "focus" if timer == 1 else "idle"
        if pose != self.frog_pose:
            self.frog_pose = pose
            self.canvas.itemconfigure(self.frog_item, image=self.frog_photos[pose])

        self.report_transitions(state, initial)

    def report_transitions(self, state, initial):
        previous = self.last_state
        self.last_state = state
        if initial:
            self.append_log("控制中心已打开")
            backend = "后台运行中" if state["backend"] else "后台未运行"
            device = state["status"]
            self.append_log(f"初始状态：{backend} · 设备{device}")
            return
        if previous is None:
            return
        if state["backend"] != previous["backend"]:
            if state["backend"]:
                self.append_log("检测到语音后台已启动")
                self.set_feedback("后台已启动 · 语音、工作台与环境感知")
            else:
                self.launched_context = False
                self.append_log("检测到语音后台已停止，串口已释放")
                self.set_feedback("后台已停止，串口已释放")
        if state["status"] != previous["status"]:
            self.append_log(f"状态：{previous['status']} → {state['status']}")
            if state["status"] == "已连接":
                self.set_feedback("设备已连接，正在同步状态")
            elif state["status"] == "设备无响应":
                self.set_feedback("串口已打开，但设备暂无响应，请检查屏幕与数据线")
            elif state["status"] == "等待输入密钥":
                self.set_feedback("等待输入密钥 · 可点「取消启动」关闭弹窗")
                self.append_log("后台尚未运行，正在等待输入 DeepSeek API Key")
            elif state["status"] == "未连接" and previous["status"] not in (
                    "后台启动中", "等待输入密钥", "连接中"):
                self.set_feedback("设备连接已断开")
        if state["tracking"] != previous["tracking"]:
            if state["tracking"] == "无":
                self.append_log("当前没有跟踪中的程序")
            else:
                self.append_log(f"开始跟踪：{state['tracking']}")
                self.set_feedback(f"正在跟踪 {state['tracking']}")

    # ---------- actions ----------

    def set_feedback(self, text):
        self.last_feedback = text
        self.canvas.itemconfigure(self.feedback_item, text=text)

    def append_log(self, message):
        stamp = time.strftime("%H:%M:%S")
        self.log_lines.append(f"[{stamp}] {message}")
        if len(self.log_lines) > 240:
            self.log_lines = self.log_lines[-240:]
        if self.expanded:
            text = "\n".join(self.log_lines) + "\n"
            self.log_widget.configure(state="normal")
            self.log_widget.delete("1.0", "end")
            self.log_widget.insert("1.0", text)
            self.log_widget.see("end")
            self.log_widget.configure(state="disabled")

    def toggle_log(self):
        self.expanded = not self.expanded
        self.window_height = EXPANDED_HEIGHT if self.expanded else COLLAPSED_HEIGHT
        self.root.geometry(f"{WIDTH}x{self.window_height}")
        self.canvas.configure(height=self.window_height)
        self.render_background()
        if self.expanded:
            self.canvas.itemconfigure(self.hint_item, state="hidden")
            self.log_widget.place(x=48, y=490, width=704, height=self.window_height - 28 - 18 - 490)
            content = "\n".join(self.log_lines)
            self.log_widget.configure(state="normal")
            self.log_widget.delete("1.0", "end")
            self.log_widget.insert("1.0", content + ("\n" if content else ""))
            self.log_widget.see("end")
            self.log_widget.configure(state="disabled")
            self.canvas.itemconfigure(self.toggle_item, text="收起日志 ▴")
        else:
            self.log_widget.place_forget()
            self.canvas.itemconfigure(self.hint_item, state="normal")
            self.canvas.itemconfigure(self.toggle_item, text="展开日志 ▾")

    # ---------- system tray ----------

    def setup_tray(self):
        if not self.tray_enabled or sys.platform != "win32":
            return
        try:
            import pystray
            image = naifrog_image("idle", 64, 64)
            menu = pystray.Menu(
                pystray.MenuItem("显示栖页控制中心",
                                 lambda _icon, _item: self.results.put(("tray", "show")),
                                 default=True),
                pystray.MenuItem("启动全部服务",
                                 lambda _icon, _item: self.results.put(("tray", "start"))),
                pystray.MenuItem("停止后台",
                                 lambda _icon, _item: self.results.put(("tray", "stop"))),
                pystray.Menu.SEPARATOR,
                pystray.MenuItem("退出",
                                 lambda _icon, _item: self.results.put(("tray", "quit"))),
            )
            self.tray_icon = pystray.Icon("qiye_control_center", image,
                                          "栖页 · 控制中心", menu)
            self.tray_icon.run_detached()
        except Exception as exc:  # 托盘不可用时仍可正常使用窗口
            self.tray_icon = None
            self.append_log(f"系统托盘不可用：{exc}")

    def tray_notify(self, message):
        if not self.tray_icon or not message or not self.hidden:
            return
        try:
            self.tray_icon.notify(message, "栖页")
        except Exception:
            pass

    def handle_tray(self, action):
        if action == "show":
            self.show_window()
        elif action == "start":
            self.start_backend()
            self.tray_notify(self.last_feedback)
        elif action == "stop":
            self.stop_backend()
            self.tray_notify(self.last_feedback)
        elif action == "quit":
            self.exit_app()

    def show_window(self):
        self.hidden = False
        try:
            self.root.deiconify()
            self.root.state("normal")
            self.root.lift()
            self.root.attributes("-topmost", True)
            self.root.after(120, lambda: self.root.attributes("-topmost", False))
        except Exception:
            pass
        self.refresh_state()

    def hide_to_tray(self):
        if not self.tray_icon:
            self.exit_app()
            return
        self.hidden = True
        try:
            self.root.withdraw()
        except Exception:
            pass
        self.append_log("窗口已隐藏到系统托盘，后台继续运行")

    def on_minimize(self, event=None):
        if self.closing or self.hidden:
            return
        try:
            if event is not None and event.widget is not self.root:
                return
            if self.root.state() == "iconic":
                self.hide_to_tray()
        except Exception:
            pass

    # ---------- embedded tools ----------

    def show_tool(self, kind):
        self.shutdown_tool()
        if self.expanded:
            self.expanded = False
            self.log_widget.place_forget()
            self.canvas.itemconfigure(self.hint_item, state="normal")
            self.canvas.itemconfigure(self.toggle_item, text="展开日志 ▾")
        self.tool_kind = kind
        self.window_height = TOOL_HEIGHTS[kind]
        self.root.geometry(f"{WIDTH}x{self.window_height}")
        self.canvas.place_forget()
        self.tool_frame = self.tk.Frame(self.root, bg=PAPER)
        self.tool_frame.place(x=0, y=0, width=WIDTH, height=self.window_height)
        if kind == "resource":
            import resource_tool as rt
            self.tool_view = rt.ResourceTool(
                self.tool_frame, embedded=True, on_close=self.close_tool,
                guard=self.guard_resource_action)
        else:
            self.tool_view = pp.Picker(
                self.tool_frame, embedded=True, on_done=self.on_track_started,
                on_cancel=self.close_tool, guard=self.guard_picker_start)

    def shutdown_tool(self):
        view, self.tool_view = self.tool_view, None
        if view is not None and hasattr(view, "shutdown"):
            try:
                view.shutdown()
            except Exception:
                pass
        frame, self.tool_frame = self.tool_frame, None
        if frame is not None:
            try:
                frame.destroy()
            except Exception:
                pass
        self.tool_kind = None

    def close_tool(self):
        view = self.tool_view
        if view is not None and getattr(view, "busy", False):
            return
        self.shutdown_tool()
        self.window_height = EXPANDED_HEIGHT if self.expanded else COLLAPSED_HEIGHT
        self.root.geometry(f"{WIDTH}x{self.window_height}")
        self.canvas.configure(height=self.window_height)
        self.canvas.place(x=0, y=0)
        self.render_background()
        self.refresh_state()
        state = self.current_state
        if state["prompting"]:
            suffix = "等待输入密钥"
        elif state["backend"]:
            suffix = "后台运行中"
        elif state["starting"]:
            suffix = "后台启动中"
        else:
            suffix = "后台未运行"
        self.set_feedback(f"已返回总览 · {suffix}")

    def guard_picker_start(self, info):
        state = self.analyze()
        if state["prompting"]:
            return "语音后台正在等待输入密钥，尚未运行。\n请先完成或取消密钥输入，再开始跟踪。"
        if state["starting"]:
            return "语音后台正在启动，请稍候再开始跟踪。"
        if state["blockers"]:
            names = describe_blockers(state)
            return (f"{serial_where(state)} 正被 {names} 占用。\n"
                    "进程跟踪启动时需要重启语音后台，请先关闭占用程序后再试。")
        return None

    def guard_resource_action(self, action):
        state = self.analyze()
        if state["prompting"]:
            return ("语音后台正在等待输入密钥，尚未启动。\n"
                    "请先返回总览点「取消启动」，关闭密钥窗口后再操作设备。")
        if state["starting"]:
            return "语音后台正在启动，请稍候再操作设备。"
        if state["blockers"]:
            names = describe_blockers(state)
            return (f"{serial_where(state)} 正被 {names} 占用。\n"
                    "设备预览与安装需要独占串口，请先关闭占用程序后再试。")
        if not state["backend"]:
            return None
        confirmed = self.messagebox.askyesno(
            "后台正在占用串口",
            f"{serial_where(state)} 正被语音与感知后台占用。\n"
            "预览或安装需要独占串口，将先停止后台再继续。\n\n是否停止后台并继续？",
            parent=self.root)
        if not confirmed:
            return "已取消操作，语音后台仍在运行。"
        if not pp.stop_backend():
            return "未能停止语音后台，串口仍被占用。请先运行「停止语音后台.cmd」。"
        self.launched_context = False
        self.expect_context = False
        self.append_log("设备操作前已停止语音后台并释放串口")
        self.refresh_state()
        return None

    def on_track_started(self, info):
        self.append_log(f"开始跟踪：{info.name}（PID {info.pid}）")
        self.set_feedback(f"正在跟踪 {info.name}")
        self.close_tool()

    def poll_results(self):
        try:
            while True:
                kind, payload = self.results.get_nowait()
                if kind == "tray":
                    self.handle_tray(payload)
                elif kind == "task":
                    done, result, error = payload
                    self.busy = False
                    if error:
                        self.append_log(f"操作失败：{error}")
                        self.set_feedback("操作失败，请查看详细日志")
                        self.refresh_state()
                    else:
                        self.refresh_state()
                        done(result)
                elif kind == "center":
                    self.center_starting = False
                    ok = payload
                    if ok:
                        webbrowser.open(LOG_URL)
                        self.append_log("资源中心已启动并打开页面")
                        self.set_feedback("资源中心已打开 · 可编辑并导出资源包")
                    else:
                        self.append_log("资源中心未能启动，请查看运行环境")
                        self.set_feedback("资源中心启动失败，请稍后重试")
        except queue.Empty:
            pass
        if not self.closing:
            self.poll_id = self.root.after(120, self.poll_results)

    def run_async(self, feedback, work, done):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        self.busy = True
        self.set_feedback(feedback)
        self.refresh_state_button_only()

        def worker():
            try:
                result = work()
                self.results.put(("task", (done, result, None)))
            except Exception as exc:  # surface to the UI log, never crash the window
                self.results.put(("task", (done, None, str(exc))))

        threading.Thread(target=worker, daemon=True).start()

    def refresh_state_button_only(self):
        if self.busy:
            self.start_button.set_state("disabled", "请稍候…")
            self.stop_button.set_state("disabled", "停止后台")

    def start_backend(self):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        state = self.analyze()
        if state["prompting"]:
            self.set_feedback("正在等待输入密钥，未重复启动")
            self.append_log("重复启动已忽略：后台正在等待密钥输入")
            self.refresh_state()
            return
        if state["backend"]:
            if state["context"]:
                self.set_feedback("后台已在运行，未重复启动")
            else:
                self.set_feedback("后台已在运行（未启用感知），如需完整模式请先停止")
            self.append_log("重复启动已忽略：语音后台已在运行")
            self.refresh_state()
            return
        if state["starting"]:
            self.set_feedback("后台正在启动，请稍候")
            return
        if state["blockers"]:
            names = describe_blockers(state)
            message = (f"{serial_where(state)} 正被 {names} 占用。\n"
                       "请先关闭占用程序，再启动语音后台。")
            self.messagebox.showwarning("串口正被占用", message, parent=self.root)
            self.set_feedback("未启动：串口正被占用")
            self.append_log(f"启动已阻止：{serial_where(state)}被{names}占用")
            return
        try:
            command = [pp.backend_python(), str(pp.VOICE_AGENT), "--context"]
            flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(
                subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
            self.launch_proc = subprocess.Popen(
                command, cwd=str(ROOT), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL, close_fds=True, creationflags=flags)
        except OSError as exc:
            self.append_log(f"启动后台失败：{exc}")
            self.set_feedback("启动失败，请检查 Python 环境")
            return
        self.expect_context = True
        self.set_feedback("正在启动后台，如需密钥请在弹出的窗口输入…")
        self.append_log("已请求启动语音后台：语音助手、电脑工作台与环境感知")
        self.refresh_state()

    def stop_backend(self):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        state = self.analyze()
        if state["prompting"]:
            self.append_log("已请求取消后台启动并关闭密钥输入窗口")

            def work():
                close_key_prompt()
                return pp.stop_backend(timeout=6)

            def done(ok):
                if ok:
                    self.launched_context = False
                    self.expect_context = False
                    self.append_log("已取消后台启动，密钥窗口已关闭")
                    self.set_feedback("已取消启动，后台未运行")
                else:
                    self.append_log("未能关闭密钥窗口或后台仍在退出")
                    self.set_feedback("未能取消启动，请手动关闭密钥窗口")

            self.run_async("正在取消后台启动…", work, done)
            return
        if not state["backend"]:
            if state["starting"]:
                self.set_feedback("后台正在启动，请稍候")
            else:
                self.set_feedback("后台当前未运行")
                self.append_log("停止请求已忽略：后台未运行")
            return
        self.append_log("已请求停止语音后台")
        self.run_async("正在停止后台…", pp.stop_backend, self.after_stop)

    def after_stop(self, ok):
        if ok:
            self.launched_context = False
            self.expect_context = False
            self.append_log("语音后台已停止，串口已释放")
            self.set_feedback("后台已停止，串口已释放")
        else:
            self.append_log("停止后台超时，未能释放后台")
            self.set_feedback("未能停止后台，请稍后重试")

    def _launch_tool(self, script, label, extra_feedback=None):
        if script_running(script):
            self.set_feedback(f"{label}已打开，未重复启动")
            self.append_log(f"{label}窗口已存在，未重复启动")
            return False
        try:
            flags = getattr(subprocess, "DETACHED_PROCESS", 0) | getattr(
                subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
            subprocess.Popen([pp.backend_python(), str(ROOT / script)], cwd=str(ROOT),
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL, close_fds=True, creationflags=flags)
        except OSError as exc:
            self.append_log(f"打开{label}失败：{exc}")
            self.set_feedback(f"未能打开{label}")
            return False
        self.append_log(f"已打开{label}")
        self.set_feedback(extra_feedback or f"已打开{label}")
        return True

    def open_resource_center(self):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        if self.center_starting:
            self.set_feedback("资源中心正在启动，请稍候")
            return
        if port_is_open():
            webbrowser.open(LOG_URL)
            self.append_log("资源中心已在运行，已打开页面")
            self.set_feedback("资源中心已打开 · 可编辑并导出资源包")
            return
        self.center_starting = True
        self.append_log("正在启动资源中心")
        self.set_feedback("正在启动资源中心…")

        def work():
            try:
                flags = getattr(subprocess, "CREATE_NO_WINDOW", 0) | getattr(
                    subprocess, "CREATE_NEW_PROCESS_GROUP", 0)
                proc = subprocess.Popen(
                    [pp.backend_python(), "-m", "modules.resource_center.app"], cwd=str(REPO),
                    stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                    close_fds=True, creationflags=flags)
            except OSError:
                return False
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                if port_is_open():
                    return True
                if proc.poll() is not None:
                    return False
                time.sleep(0.2)
            return port_is_open()

        def worker():
            ok = work()
            self.results.put(("center", ok))

        threading.Thread(target=worker, daemon=True).start()

    def open_resource_tool(self):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        if self.tool_kind == "resource":
            self.set_feedback("资源包工具已打开")
            return
        if script_running("resource_tool.py"):
            self.set_feedback("资源包工具已在独立窗口打开")
            self.append_log("资源包工具窗口已存在，未重复启动")
            return
        state = self.analyze()
        external = [(name, pid) for name, pid in state["blockers"] if name != "资源包工具"]
        if external:
            names = describe_blockers({**state, "blockers": external})
            self.messagebox.showwarning(
                "串口正被占用",
                f"{serial_where(state)} 正被 {names} 占用。\n\n"
                "资源包工具需要独占串口。请先关闭占用程序，再重新点击「主题与角色」；\n"
                "若正在写入资源，请等待写入完成后重试。",
                parent=self.root)
            self.set_feedback("未打开：串口正被其他程序占用")
            self.append_log(f"打开资源包工具已阻止：{serial_where(state)}被{names}占用")
            return
        if state["starting"]:
            self.set_feedback("后台正在启动，请稍候再打开资源包工具")
            return
        if state["prompting"]:
            confirmed = self.messagebox.askyesno(
                "后台正在等待密钥",
                "语音后台尚未启动，正在等待输入 DeepSeek API Key。\n"
                "是否取消本次启动，关闭密钥窗口并打开资源包工具？",
                parent=self.root)
            if not confirmed:
                self.set_feedback("已取消；后台仍在等待输入密钥")
                return
            self.append_log("为打开资源包工具，取消等待密钥的后台启动")

            def cancel_work():
                close_key_prompt()
                return pp.stop_backend(timeout=6)

            def cancel_done(ok):
                if ok:
                    self.launched_context = False
                    self.expect_context = False
                    self.append_log("已取消后台启动，密钥窗口已关闭")
                    self.show_tool("resource")
                    self.set_feedback("已取消启动 · 已打开主题与角色安装")
                else:
                    self.append_log("后台未能取消，未打开资源包工具")
                    self.set_feedback("后台未能取消，请重试")

            self.run_async("正在取消后台启动并打开资源包工具…", cancel_work, cancel_done)
            return
        if state["backend"]:
            confirmed = self.messagebox.askyesno(
                "后台正在占用串口",
                f"{serial_where(state)} 正被语音与感知后台占用。\n"
                "预览或安装需要独占串口，将先停止后台再打开资源包工具。\n\n是否停止后台并继续？",
                parent=self.root)
            if not confirmed:
                self.set_feedback("已取消；可先停止后台再打开资源包工具")
                self.append_log("打开资源包工具已取消：后台仍占用串口")
                return
            self.append_log("为打开资源包工具，先停止后台")

            def work():
                return pp.stop_backend()

            def done(ok):
                if ok:
                    self.launched_context = False
                    self.expect_context = False
                    self.append_log("后台已停止，串口已释放")
                    self.show_tool("resource")
                    self.set_feedback("后台已停止 · 已打开主题与角色安装")
                else:
                    self.append_log("后台未能停止，未打开资源包工具")
                    self.set_feedback("后台未能停止，请重试")

            self.run_async("正在停止后台并打开资源包工具…", work, done)
            return
        self.show_tool("resource")
        self.append_log("已打开内嵌资源包工具")
        self.set_feedback("主题与角色安装 · 可预览或安装")

    def open_process_picker(self):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        if self.tool_kind == "picker":
            self.set_feedback("进程跟踪已打开")
            return
        if script_running("process_picker.py"):
            self.set_feedback("进程跟踪已在独立窗口打开")
            self.append_log("进程跟踪窗口已存在，未重复启动")
            return
        if self.analyze()["backend"]:
            self.append_log("打开进程跟踪：后台正在运行，启动跟踪前会再次确认")
        self.show_tool("picker")
        self.append_log("已打开内嵌进程跟踪")
        self.set_feedback("选择要跟踪的程序")

    def open_focus_window(self):
        if self.busy:
            self.set_feedback("正在处理，请稍候")
            return
        self._launch_tool("agent_window.py", "栖页问答窗口", "已打开专注记录与问答窗口")

    # ---------- loop ----------

    def tick(self):
        if self.closing:
            return
        self.refresh_state()
        self.tick_id = self.root.after(900, self.tick)

    def on_close(self):
        if self.tray_icon and not self.closing:
            self.hide_to_tray()
            return
        self.exit_app()

    def exit_app(self):
        if self.closing:
            return
        self.closing = True
        self.shutdown_tool()
        for pending in (self.poll_id, self.tick_id):
            if pending is not None:
                try:
                    self.root.after_cancel(pending)
                except Exception:
                    pass
        icon, self.tray_icon = self.tray_icon, None
        if icon is not None:
            try:
                icon.stop()
            except Exception:
                pass
        try:
            self.db.close()
        except Exception:
            pass
        try:
            self.root.destroy()
        except Exception:
            pass


def main():
    if sys.platform != "win32":
        raise SystemExit("栖页控制中心仅支持 Windows")
    import tkinter as tk
    from tkinter import messagebox

    root = tk.Tk()
    tk.messagebox = messagebox
    ControlCenter(root)
    root.mainloop()


if __name__ == "__main__":
    main()
