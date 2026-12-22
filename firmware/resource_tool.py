"""栖页资源包工具：选择 ZIP、查看电脑预览，并复用 desk_pack.py 完成设备预览与安装。"""
from __future__ import annotations

import codecs
import contextlib
import io
import json
import os
from pathlib import Path
import queue
import subprocess
import sys
import threading
from zipfile import ZipFile

from PIL import Image, ImageTk

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from modules.contracts import check as resource_check
from modules.resource_center import pet as resource_pet
from modules.resource_center import preview as resource_preview

DESK_PACK = ROOT / "desk_pack.py"
LATEST_EXPORT = REPO / "modules/resource_center/out/qiye-resources.zip"

PAPER, WHITE, INK, MUTED, ORANGE = "#F5F4F2", "#FFFFFF", "#1B1B1D", "#676769", "#FF874D"
FAMILY = "Microsoft YaHei UI"

ACTION_LABELS = {
    "status": "读取设备状态",
    "revert": "退出临时预览",
    "rollback": "切回上一版",
    "preview": "设备预览",
    "install": "安装到 TF 卡",
    "pet": "安装包中角色",
    "fonts": "安装中文字库",
}


def load_bundle(path: Path):
    """用公共检查器校验 ZIP，并复用资源中心预览渲染 480×320 首页图。"""
    path = Path(path)
    with contextlib.redirect_stdout(io.StringIO()):
        resource_check.resource(path)
    with ZipFile(path) as pack:
        manifest = json.loads(pack.read("manifest.json").decode("utf-8"))
        with pack.open(manifest["wallpaper"]) as stream, Image.open(stream) as image:
            cover = image.convert("RGB")
        pet_frame = None
        if manifest["pet"]:
            pet_frame = resource_pet.decode_frame(pack.read("qiye/pet/idle/00.rgba"))
    rendered = resource_preview.render_home(cover, manifest["theme"], pet=pet_frame)
    meals = manifest["toolbox"]["meals"]
    slips = manifest["toolbox"]["slips"]
    parts = [
        manifest["name"],
        f"{len(manifest['gallery'])} 张图片",
        f"封面 {Path(manifest['wallpaper']).name}",
        f"{len(meals)} 项餐饮",
        f"{len(slips)} 条签文",
        "含角色（需单独安装）" if manifest["pet"] else "不含角色",
    ]
    return manifest, rendered, " · ".join(parts)


def cli_args(action: str, bundle: Path | None):
    """映射到 desk_pack.py 现有命令，不重复实现构建、传输与状态查询。"""
    if action == "status":
        return [str(bundle), "--status"] if bundle else ["--status"]
    if action == "rollback":
        return ["--rollback"]
    if action == "revert":
        return ["--revert"]
    if action == "fonts":
        return ["--write-fonts"]
    if action in ("preview", "install", "pet"):
        if bundle is None:
            raise ValueError("请先选择资源包")
        flag = {"preview": "--preview", "install": "--write", "pet": "--write-pet"}[action]
        return [str(bundle), flag]
    raise ValueError(f"未知操作：{action}")


def run_cli(args, on_line, on_progress):
    """运行现有 firmware/desk_pack.py，并逐行/逐进度回传中文输出。"""
    command = [sys.executable, "-X", "utf8", str(DESK_PACK), *map(str, args)]
    flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
    process = subprocess.Popen(
        command, cwd=str(ROOT), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT, creationflags=flags,
    )
    decoder = codecs.getincrementaldecoder("utf-8")(errors="replace")
    buffer = ""

    def emit_ready(final=False):
        nonlocal buffer
        while buffer:
            newline = buffer.find("\n")
            carriage = buffer.find("\r")
            positions = [index for index in (newline, carriage) if index != -1]
            if not positions:
                break
            cut = min(positions)
            separator, segment = buffer[cut], buffer[:cut].strip()
            buffer = buffer[cut + 1:]
            if separator == "\r" and buffer.startswith("\n"):
                # Windows 文本模式的 \r\n 是换行，只有单独的 \r 才是进度刷新。
                buffer = buffer[1:]
                separator = "\n"
            if segment:
                (on_progress if separator == "\r" else on_line)(segment)
        if final:
            tail = (buffer + decoder.decode(b"", final=True)).strip()
            buffer = ""
            if tail:
                on_line(tail)

    assert process.stdout is not None
    while True:
        data = os.read(process.stdout.fileno(), 256)
        if not data:
            break
        buffer += decoder.decode(data)
        emit_ready()
    emit_ready(final=True)
    process.stdout.close()
    return process.wait()


class ResourceTool:
    def __init__(self, root, initial: Path | None = None, *, embedded=False, on_close=None, guard=None):
        import tkinter as tk
        from tkinter import filedialog, messagebox

        self.tk = tk
        self.messagebox = messagebox
        self.filedialog = filedialog
        self.root = root
        self.embedded = embedded
        self.on_close_callback = on_close
        self.guard = guard
        self.window = root.winfo_toplevel() if embedded else root
        self.bundle: Path | None = None
        self.manifest: dict | None = None
        self.preview_photo = None
        self.busy = False
        self.current_action: str | None = None
        self.events: queue.Queue = queue.Queue()
        self.poll_id = None

        root.configure(bg=PAPER)
        if not embedded:
            root.title("栖页 · 资源包工具")
            root.geometry("740x690")
            root.minsize(700, 640)
            root.protocol("WM_DELETE_WINDOW", self.on_close)

        def label(parent, value, size=13, color=INK, bold=False, **kwargs):
            return tk.Label(parent, text=value, font=(FAMILY, -size, "bold" if bold else "normal"),
                            bg=parent["bg"], fg=color, anchor="w", justify="left", **kwargs)

        def button(parent, text, action, primary=False):
            return tk.Button(parent, text=text, font=(FAMILY, -13), command=action, cursor="hand2",
                             relief="flat", bd=0, bg=INK if primary else "#ECEBE9",
                             fg=WHITE if primary else INK, activebackground=ORANGE,
                             activeforeground=INK, padx=10, pady=7, highlightthickness=0,
                             disabledforeground="#A6A5A4")

        header = tk.Frame(root, bg=PAPER)
        header.pack(fill="x", padx=22, pady=(16, 4))
        title_box = tk.Frame(header, bg=PAPER)
        title_box.pack(side="left", fill="x", expand=True)
        label(title_box, "资源包工具", 22, bold=True).pack(anchor="w")
        label(title_box, "选择资源包 → 查看电脑预览 → 设备预览或安装到 TF 卡",
              12, MUTED).pack(anchor="w", pady=(3, 0))
        if embedded:
            button(header, "返回总览", self.on_close).pack(side="right", anchor="n")

        chooser = tk.Frame(root, bg=PAPER)
        chooser.pack(fill="x", padx=22, pady=(8, 2))
        label(chooser, "资源包", 13, MUTED).pack(side="left")
        path_box = tk.Frame(chooser, bg=WHITE)
        path_box.pack(side="left", fill="x", expand=True, padx=(10, 10))
        self.path_var = tk.StringVar()
        self.path_entry = tk.Entry(path_box, textvariable=self.path_var, relief="flat", bg=WHITE,
                                   font=(FAMILY, -13), fg=INK, insertbackground=INK)
        self.path_entry.pack(side="left", fill="x", expand=True, padx=10, ipady=6)
        self.path_entry.bind("<Return>", lambda _event: self.load_from_entry())
        button(chooser, "选择 ZIP…", self.choose_bundle).pack(side="left")
        button(chooser, "使用最新导出", self.use_latest).pack(side="left", padx=(8, 0))

        self.summary = label(root, "请选择资源中心导出的 qiye-resources.zip 资源包。", 12, MUTED,
                             wraplength=690)
        self.summary.pack(fill="x", padx=22, pady=(6, 8))

        preview_box = tk.Frame(root, bg=PAPER)
        preview_box.pack(pady=(0, 2))
        self.canvas = tk.Canvas(preview_box, width=480, height=320, bg="#ECEAE7",
                                highlightthickness=0)
        self.canvas.pack()
        self.show_placeholder("选择资源包后显示首页预览")
        label(root, "电脑端首页预览 · 封面、主题与角色来自所选资源包；实际效果以设备为准",
              11, MUTED).pack(pady=(6, 0))

        actions = tk.Frame(root, bg=PAPER)
        actions.pack(fill="x", padx=22, pady=(9, 4))
        left = tk.Frame(actions, bg=PAPER)
        left.pack(side="left")
        right = tk.Frame(actions, bg=PAPER)
        right.pack(side="right")
        self.buttons = {
            "status": button(left, "读取设备状态", lambda: self.start_action("status")),
            "revert": button(left, "退出临时预览", lambda: self.start_action("revert")),
            "rollback": button(left, "切回上一版", lambda: self.start_action("rollback")),
            "fonts": button(left, "安装中文字库", lambda: self.start_action("fonts")),
            "pet": button(right, "安装包中角色", lambda: self.start_action("pet")),
            "preview": button(right, "设备预览", lambda: self.start_action("preview")),
            "install": button(right, "安装到 TF 卡", lambda: self.start_action("install"), primary=True),
        }
        self.buttons["status"].pack(side="left")
        self.buttons["revert"].pack(side="left", padx=(8, 0))
        self.buttons["rollback"].pack(side="left", padx=(8, 0))
        self.buttons["fonts"].pack(side="left", padx=(8, 0))
        self.buttons["pet"].pack(side="left")
        self.buttons["preview"].pack(side="left", padx=(8, 0))
        self.buttons["install"].pack(side="left", padx=(8, 0))

        label(root, "设备操作会占用 USB 串口，请先停止语音后台和电脑助手；仅连接项目指定的 3.5B。",
              11, MUTED).pack(anchor="w", padx=22)
        self.status = label(root, "等待选择资源包。", 12, INK)
        self.status.pack(fill="x", padx=22, pady=(5, 2))

        log_box = tk.Frame(root, bg=WHITE)
        log_box.pack(fill="both", expand=True, padx=22, pady=(2, 14))
        self.log = tk.Text(log_box, height=5, bg=WHITE, fg=INK, font=(FAMILY, -12), relief="flat",
                           wrap="word", state="disabled", padx=10, pady=6, highlightthickness=0)
        log_scroll = tk.Scrollbar(log_box, orient="vertical", command=self.log.yview)
        self.log.configure(yscrollcommand=log_scroll.set)
        self.log.pack(side="left", fill="both", expand=True)
        log_scroll.pack(side="right", fill="y")

        self.refresh_buttons()
        self.poll_id = self.root.after(80, self.poll_events)
        if initial is not None:
            self.load_bundle(initial, quiet=True)
        elif LATEST_EXPORT.is_file():
            self.load_bundle(LATEST_EXPORT, quiet=True)

    def show_placeholder(self, text):
        self.canvas.delete("all")
        self.canvas.create_text(240, 160, text=text, fill=MUTED, font=(FAMILY, -13),
                                width=420, justify="center")

    def on_close(self):
        if self.busy:
            self.messagebox.showinfo("栖页", "正在执行设备操作，请等待完成后再关闭。", parent=self.window)
            return
        if self.embedded:
            if self.on_close_callback:
                self.on_close_callback()
            return
        self.window.destroy()

    def shutdown(self):
        if self.poll_id is not None:
            try:
                self.root.after_cancel(self.poll_id)
            except Exception:
                pass
            self.poll_id = None

    def append_log(self, text):
        self.log.config(state="normal")
        self.log.insert("end", text + "\n")
        self.log.see("end")
        self.log.config(state="disabled")

    def refresh_buttons(self):
        free = "normal" if not self.busy else "disabled"
        self.buttons["status"].config(state=free)
        self.buttons["revert"].config(state=free)
        self.buttons["rollback"].config(state=free)
        self.buttons["fonts"].config(state=free)
        ready = self.bundle is not None and self.manifest is not None and not self.busy
        self.buttons["preview"].config(state="normal" if ready else "disabled")
        self.buttons["install"].config(state="normal" if ready else "disabled")
        pet_ready = ready and bool(self.manifest and self.manifest.get("pet"))
        self.buttons["pet"].config(state="normal" if pet_ready else "disabled")

    def load_bundle(self, path: Path, quiet: bool = False):
        path = Path(path)
        self.path_var.set(str(path))
        if not path.is_file():
            self.bundle, self.manifest, self.preview_photo = None, None, None
            self.summary.config(text=f"找不到资源包：{path}")
            self.show_placeholder("找不到资源包")
            self.status.config(text="资源包不存在，请重新选择。")
            self.append_log(f"加载失败：找不到 {path}")
            self.refresh_buttons()
            if not quiet:
                self.messagebox.showwarning("栖页", f"找不到资源包：\n{path}", parent=self.window)
            return
        try:
            manifest, rendered, summary = load_bundle(path)
        except Exception as exc:
            self.bundle, self.manifest, self.preview_photo = None, None, None
            self.summary.config(text=f"资源包无效：{exc}")
            self.show_placeholder("资源包无效，请重新选择")
            self.status.config(text="资源包未通过校验，无法预览或安装。")
            self.append_log(f"加载失败：{path.name} · {exc}")
            self.refresh_buttons()
            if not quiet:
                self.messagebox.showerror("栖页", f"资源包未通过校验：\n{exc}", parent=self.window)
            return
        self.bundle = path.resolve()
        self.manifest = manifest
        self.preview_photo = ImageTk.PhotoImage(rendered)
        self.summary.config(text=summary, fg=INK)
        self.canvas.delete("all")
        self.canvas.create_image(0, 0, image=self.preview_photo, anchor="nw")
        self.status.config(text="资源包已加载，可预览或安装。")
        self.append_log(f"已加载：{self.bundle.name} · {summary}")
        self.refresh_buttons()

    def load_from_entry(self):
        value = self.path_var.get().strip().strip('"')
        if value:
            self.load_bundle(Path(value))
        else:
            self.status.config(text="请输入或选择资源包路径。")

    def choose_bundle(self):
        initial_dir = self.bundle.parent if self.bundle else LATEST_EXPORT.parent
        if not initial_dir.is_dir():
            initial_dir = REPO
        chosen = self.filedialog.askopenfilename(
            parent=self.window, title="选择资源中心导出的资源包", initialdir=str(initial_dir),
            filetypes=[("资源包 ZIP", "*.zip"), ("所有文件", "*.*")])
        if chosen:
            self.load_bundle(chosen)

    def use_latest(self):
        if not LATEST_EXPORT.is_file():
            self.messagebox.showinfo(
                "栖页", "还没有最新导出。\n请先在资源中心编辑并点击「导出资源包」，再使用最新导出。",
                parent=self.window)
            return
        self.load_bundle(LATEST_EXPORT)

    def start_action(self, action: str):
        if self.busy:
            return
        if action == "rollback" and not self.messagebox.askyesno(
                "切回上一版", "将退出临时预览，交换 TF 卡上的当前桌面与上一版。\n"
                "角色保持不变。再次切换可换回。继续吗？", parent=self.window):
            return
        if action in ("preview", "install", "pet") and self.bundle is None:
            self.messagebox.showinfo("栖页", "请先选择资源包。", parent=self.window)
            return
        if action == "pet" and not (self.manifest and self.manifest.get("pet")):
            self.messagebox.showinfo("栖页", "当前资源包不含角色。", parent=self.window)
            return
        try:
            args = cli_args(action, self.bundle)
        except ValueError as exc:
            self.messagebox.showwarning("栖页", str(exc), parent=self.window)
            return
        if self.guard:
            blocked = self.guard(action)
            if blocked:
                self.messagebox.showwarning("栖页", blocked, parent=self.window)
                return
        self.busy = True
        self.current_action = action
        self.refresh_buttons()
        self.status.config(text=f"{ACTION_LABELS[action]}…")
        self.append_log(f"—— {ACTION_LABELS[action]} ——")
        threading.Thread(target=self.worker, args=(action, args), daemon=True).start()

    def worker(self, action, args):
        last_line = ""

        def on_line(text):
            nonlocal last_line
            last_line = text
            self.events.put(("log", text))

        def on_progress(text):
            self.events.put(("progress", text))

        try:
            code = run_cli(args, on_line, on_progress)
        except Exception as exc:  # 启动失败等本地异常同样反馈到界面
            last_line = str(exc)
            self.events.put(("log", last_line))
            code = -1
        self.events.put(("done", action, code, last_line))

    def poll_events(self):
        try:
            while True:
                event = self.events.get_nowait()
                kind = event[0]
                if kind == "log":
                    self.append_log(event[1])
                elif kind == "progress":
                    if self.current_action:
                        self.status.config(text=f"{ACTION_LABELS[self.current_action]} · {event[1]}")
                elif kind == "done":
                    _, action, code, last_line = event
                    self.busy = False
                    self.current_action = None
                    self.refresh_buttons()
                    if code == 0:
                        self.status.config(text=f"{ACTION_LABELS[action]}完成")
                    else:
                        self.status.config(text=f"{ACTION_LABELS[action]}未完成")
                        self.messagebox.showerror(
                            "栖页", f"{ACTION_LABELS[action]}未完成：\n{last_line or '请查看下方日志'}",
                            parent=self.window)
        except queue.Empty:
            pass
        self.poll_id = self.root.after(80, self.poll_events)


def main():
    if sys.platform != "win32":
        raise SystemExit("资源包工具的设备操作仅支持 Windows")
    import tkinter as tk
    initial = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    root = tk.Tk()
    ResourceTool(root, initial=initial)
    root.mainloop()


if __name__ == "__main__":
    main()
