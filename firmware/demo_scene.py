"""栖页演示场景快捷控制：一键准备、自动播放 Demo 任务，并复用现有后台与协议。"""
from __future__ import annotations

import json
import os
from pathlib import Path
import subprocess
import sys
import time
import urllib.parse
import urllib.request

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parent
for extra in (ROOT, ROOT / ".debug-tools" / "pc-libs", ROOT / ".debug-tools" / "esptool-py", REPO):
    if str(extra) not in sys.path:
        sys.path.insert(0, str(extra))

import pc_companion as pc  # noqa: E402
import process_picker as pp  # noqa: E402
import psutil  # noqa: E402

PAPER = "#F4F0E9"
CARD = "#FFFEFB"
INK = "#211F1C"
MUTED = "#716D66"
ORANGE = "#FF874D"
SOFT = "#F1ECE4"
LINE = "#E8E0D4"
SUCCESS = "#2F7D4F"
WARN = "#A75B17"
FAMILY = "Microsoft YaHei UI"
NAIFROG_PET = ROOT / "assets" / "pet" / "naifrog" / "TF卡资源" / "qiye" / "pet"
STATES = ("空闲", "任务运行中", "等待确认", "任务完成", "任务已中断")
DEVICE_API = "http://192.168.4.1"

PRESET_TASKS = (
    {"title": "整理发布演示稿", "minutes": 25},
    {"title": "提交周报", "minutes": 15, "remind_after": 10 * 60},
    {"title": "准备课堂展示", "minutes": 15},
)
PRESET_FOCUS = (
    {"label": "今天", "minutes": 45},
    {"label": "昨天", "minutes": 60},
    {"label": "前天", "minutes": 30},
    {"label": "3 天前", "minutes": 50},
    {"label": "4 天前", "minutes": 25},
    {"label": "5 天前", "minutes": 35},
    {"label": "6 天前", "minutes": 20},
)
# Label, workbench state, quiet mode, seconds to hold before the next step.
# The workbench state changes from running to done while quiet == meeting, so
# the device records an unread change and shows its recap after meeting ends.
AUTO_SEQUENCE = (
    ("运行中", 1, None, 3.5),
    ("等待确认", 2, None, 3.0),
    ("任务完成", 3, None, 2.8),
    ("新任务运行", 1, None, 3.5),
    ("进入会议静默", 1, "meeting", 3.0),
    ("会议中任务完成", 3, "meeting", 3.8),
    ("退出会议", 3, None, 3.5),
    ("奶蛙汇总提醒", 3, None, 3.0),
)


def duration(seconds):
    seconds = max(0, int(seconds))
    return f"{seconds // 60:02d}:{seconds % 60:02d}"


def focus_preset_summary():
    return " · ".join(f"{item['label']} {item['minutes']} 分" for item in PRESET_FOCUS)


def _device_request(path, data=None, timeout=1.2):
    body = urllib.parse.urlencode(data).encode("utf-8") if data is not None else None
    headers = {"Content-Type": "application/x-www-form-urlencoded"} if body is not None else {}
    request = urllib.request.Request(DEVICE_API + path, data=body, headers=headers)
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    with opener.open(request, timeout=timeout) as response:
        return response.read().decode("utf-8", errors="replace")


def device_tasks():
    return list(json.loads(_device_request("/api/tasks"))["tasks"])


def device_post(path, data):
    return _device_request(path, data)


def frog_photo(size=64):
    try:
        from PIL import Image, ImageTk
    except ImportError:
        return None
    for pose in ("idle", "focus"):
        frame = NAIFROG_PET / pose / "00.rgba"
        try:
            raw = frame.read_bytes()
        except OSError:
            continue
        if len(raw) == 96 * 104 * 4:
            image = Image.frombytes("RGBA", (96, 104), raw, "raw", "BGRA")
            image = image.resize((size, size), Image.LANCZOS)
            return ImageTk.PhotoImage(image)
    return None


def save_report(data, received):
    from datetime import date, timedelta
    week = data["week"]
    last = date(1970,1,1) + timedelta(days=data["day"])
    folder = pc.data_folder() / "周报"
    folder.mkdir(exist_ok=True)
    file = folder / time.strftime("栖页周报-%Y%m%d-%H%M%S.html")
    bars = "".join(f'<div><b>{v//60} 分</b><i style="height:{max(2, v*180//max(1,max(week)))}px"></i>{last-timedelta(days=6-i):%m/%d}</div>' for i,v in enumerate(week))
    file.write_text(f"""<!doctype html><meta charset="UTF-8"><title>栖页 · 七天专注周报</title>
<style>body{{background:#f6f2eb;color:#202a24;font:17px "Microsoft YaHei";margin:8vh auto;width:min(90%,850px)}}
section{{background:white;padding:5%;border-radius:24px}}small{{color:#895021}}article{{display:flex;align-items:end;justify-content:space-around;margin:55px 0 30px}}
div{{text-align:center}}i{{display:block;width:6vw;max-width:64px;background:#456353;border-radius:7px 7px 0 0;margin:10px auto}}div:last-child i{{background:#fa843e}}</style>
<section><small>QIYE　/　{last-timedelta(days=6)}　—　{last}</small><h1>七天专注　{sum(week)//60} 分钟</h1>
最近一天 {week[-1]//60} 分钟　·　读取时待办 {data["pending"]} 项
<article>{bars}</article><small>3.5B 彩屏记录（含已预置的数据）　·　{time.strftime("%Y-%m-%d %H:%M:%S",time.localtime(received))} 读取</small></section>""",encoding="utf8")
    return file


class DemoScene:
    def __init__(self, root):
        import tkinter as tk
        from tkinter import messagebox

        self.tk = tk
        self.messagebox = messagebox
        self.root = root
        self.db = pc.database()
        self.report_state("idle")
        self.output = None
        self.chart_week = False
        self.path = pc.demo_file()
        self.cleanup_path = pc.data_folder() / "demo_pending.json"
        self.proc = None
        self.active = False
        self.state = 0
        self.started = 0.0
        self.ended = 0.0
        self.quiet = None
        self.device_task_ids = []
        self.auto_active = False
        self.auto_step = None
        self.auto_index = 0
        self.auto_next = 0.0
        pending = self.load_pending()
        self.preset_note = (
            f"上次有 {len(pending)} 项热点临时任务待清理。"
            if pending else "尚未准备；连接 3.5B USB 后点击「一键演示准备」，直接写入近 7 天专注、待办、便签与养成记录。")
        self.feedback = "先启动后台。已有记录时可以直接生成周报。"
        self.backend_seen = ""
        if root is None:
            return
        self._frog = frog_photo()
        self._clear_file()

        root.title("栖页 · 演示场景")
        root.configure(bg=PAPER)
        root.geometry("700x680")
        root.resizable(False, True)
        root.protocol("WM_DELETE_WINDOW", self.on_close)
        self.build()
        self.update_report()
        self.refresh()
        self.root.after(250, self.tick)

    # ---------- demo state file ----------

    def _clear_file(self):
        try:
            self.path.unlink()
        except FileNotFoundError:
            pass
        except OSError:
            try:
                self.path.write_text('{"active": false}', encoding="utf-8")
            except OSError:
                pass

    def load_pending(self):
        try:
            data = json.loads(self.cleanup_path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return []
        if not isinstance(data, list):
            return []
        return [int(item) for item in data if isinstance(item, int) and not isinstance(item, bool)]

    def save_pending(self, ids):
        ids = list(dict.fromkeys(ids))
        if not ids:
            try:
                self.cleanup_path.unlink()
            except OSError:
                pass
            return
        try:
            self.cleanup_path.write_text(json.dumps(ids), encoding="utf-8")
        except OSError:
            pass

    def save(self):
        data = {
            "active": True,
            "source": "Demo",
            "state": self.state,
            "started": self.started,
            "ended": self.ended,
            "quiet": self.quiet,
            "updated": time.time(),
            "preset": {"tasks": [dict(item) for item in PRESET_TASKS],
                       "focus": [dict(item) for item in PRESET_FOCUS]},
            "device_task_ids": list(self.device_task_ids),
        }
        tmp = self.path.with_name(self.path.name + ".tmp")
        tmp.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
        os.replace(tmp, self.path)

    # ---------- device task presets via existing hotspot API ----------

    def cleanup_ids(self, ids):
        ids = list(dict.fromkeys(ids))
        if not ids:
            self.save_pending([])
            return True
        try:
            for task_id in ids:
                try:
                    device_post("/api/tasks/delete", {"id": task_id})
                except Exception:
                    pass
            remaining = {task["id"] for task in device_tasks()}
            left = [task_id for task_id in ids if task_id in remaining]
        except Exception:
            self.save_pending(ids)
            return False
        self.save_pending(left)
        return not left

    def apply_device_presets(self, now):
        result = pc.send_demo_seed(epoch=now)
        if result == "ok":
            return [], "已通过 USB 写入 3.5B：近 7 天专注（今天 45 分/昨天 60 分）、3 项待办、便签「项目发布」及奶蛙老朋友（4 份食物）。"
        if result == "busy":
            return None, "设备正在编辑或专注计时中，请先退回桌面后再点「一键演示准备」。"
        try:
            tasks = device_tasks()
        except Exception:
            if result == "no_device":
                return None, "未检测到 3.5B USB 连接：请插好数据线后再点「一键演示准备」。"
            return None, f"USB 预置未响应（{result}）：请确认 3.5B 已连接并刷入最新固件。"
        if len(tasks) + len(PRESET_TASKS) > 8:
            return None, f"设备已有 {len(tasks)} 项任务，空位不足 {len(PRESET_TASKS)} 项；未改动设备任务。"
        try:
            device_post("/api/time", {"seconds": int(now)})
        except Exception:
            pass
        known = {task["id"] for task in tasks}
        added = []
        try:
            for spec in PRESET_TASKS:
                data = {"title": spec["title"], "minutes": spec["minutes"]}
                if spec.get("remind_after"):
                    data["reminderAt"] = str(int(now) + spec["remind_after"])
                device_post("/api/tasks", data)
                after = device_tasks()
                fresh = [task for task in after if task["id"] not in known]
                if len(fresh) != 1:
                    raise RuntimeError("设备未确认新增任务")
                known.add(fresh[0]["id"])
                added.append(fresh[0]["id"])
        except Exception as exc:
            for task_id in added:
                try:
                    device_post("/api/tasks/delete", {"id": task_id})
                except Exception:
                    pass
            self.save_pending(added)
            return None, f"写入设备任务失败，已尝试回滚：{exc}"
        return added, f"已写入设备 {len(added)} 项演示任务（最后一项 10 分钟后提醒），退出演示时自动删除。"

    # ---------- UI ----------

    def report_state(self, state):
        self.phase = state
        pc.report(self.db, "manual:FocusReport", "Report", state, restart=state=="running")
        self.changed = time.time()

    def cancel_report(self):
        self.report_state("idle")
        self.feedback = "已取消周报，未写入文件。"

    def open_report(self):
        try:
            os.startfile(self.output)
        except OSError:
            self.feedback = "无法打开周报，请检查文件或默认浏览器。"

    def report_click(self):
        if self.phase == "waiting":
            try:
                self.output = save_report(self.snapshot, self.received)
            except OSError as exc:
                self.feedback = f"写入失败，请重试 · {exc}"
                return
            self.report_state("done")
            self.feedback = "已保存到本机 · " + self.output.name
        else:
            self.stop_auto()
            self.active = False
            self.quiet = None
            self._clear_file()
            self.ensure_backend()
            self.report_state("running")
            self.feedback = "正在等彩屏回传新的七天记录，不使用缓存。"
        self.update_report()

    def update_report(self):
        now = time.time()
        row = self.db.execute("SELECT received,summary FROM device WHERE id=1").fetchone()
        live = row and 0 <= now-row[0] < 6.5
        data = json.loads(row[1]) if live else {}
        if live:
            stamp = time.strftime("%H:%M:%S", time.localtime(row[0]))
            live_text = f"彩屏 → 电脑    {stamp} 收到    ·    待办 {data['pending']} 项    ·    今日专注 {data['today']//60} 分钟"
        else:
            live_text = "彩屏 → 电脑    暂无新数据，请接入 3.5B 并启动 USB 后台"
        sent = self.db.execute("SELECT state,sent FROM report_link WHERE id=1").fetchone()
        if self.phase=="running":
            if live and row[0]>self.changed and data.get("week") and data["day"] and sent and sent[0]==1 and sent[1]>=self.changed:
                self.snapshot, self.received = data, row[0]
                self.report_state("waiting")
                self.feedback = "请看彩屏工作台的 Report。等屏幕显示「等待处理」后，再点电脑上的确认导出。"
            elif now-self.changed>18:
                self.report_state("idle")
                self.feedback = "未完成双向通信，请启动新版后台并检查彩屏连接。"
        hint = "在彩屏勾选一项待办，看上方数字变化。再打开工作台，点击生成周报。"
        if self.phase!="idle":
            label = {"running":"运行中","waiting":"等待处理","done":"本轮结束"}[self.phase]
            sent_ok = sent and sent[0]==pc.STATES.index(self.phase) and sent[1]>=self.changed
            hint = ("USB 已发送" if sent_ok else "等待后台发送") + "   →   工作台  Report  " + label
            if self.phase!="running":
                hint += f"     ·     本次周报 {sum(self.snapshot['week'])//60} 分钟"
        week = (self.snapshot if self.phase in ("waiting","done") else data).get("week")
        if self.root is None:
            return dict(live=live_text, pending=data.get("pending"), connected=bool(live), phase=self.phase, week=week or [],
                        hint=hint, feedback=self.feedback, saved=bool(self.output),
                        active=self.active, auto=self.auto_active,
                        scene=(STATES[self.state] + (" · 会议静默" if self.quiet else "")) if self.active else "未启用")
        self.tx.configure(text=hint)
        self.live.configure(text=live_text,fg=SUCCESS if live else WARN)
        busy = self.phase in ("running","waiting")
        for b in self.buttons.values():
            b.configure(state="disabled" if busy else "normal")
        self.report_btn.configure(text={"waiting":"确认导出周报","running":"等彩屏回传…"}.get(self.phase,"生成七天周报"),state="disabled" if self.phase=="running" else "normal")
        self.cancel_btn.configure(state="normal" if busy else "disabled")
        self.open_btn.configure(state="normal" if self.output else "disabled")
        if week != self.chart_week:
            self.chart_week = week
            c = self.chart
            c.delete("all")
            if not week:
                c.create_text(302,37,text="连接后显示彩屏近七天记录",font=(FAMILY,-14),fill=MUTED)
            else:
                for i,v in enumerate(week):
                    x=43+i*86
                    y=54-int(34*v/max(1,max(week)))
                    c.create_rectangle(x-25,y,x+25,56,fill=ORANGE if i==6 else "#466354",outline="")
                    c.create_text(x,y-10,text=f"{v//60} 分",fill=INK,font=(FAMILY,-12,"bold"))
                    c.create_text(x,68,text="今天" if i==6 else f"{6-i} 天前",fill=MUTED,font=(FAMILY,-11))

    def build(self):
        tk = self.tk
        header = tk.Frame(self.root, bg=PAPER)
        header.pack(fill="x", padx=24, pady=(16, 8))
        if self._frog is not None:
            tk.Label(header, image=self._frog, bg=PAPER).pack(side="left", padx=(0, 14))
        titles = tk.Frame(header, bg=PAPER)
        titles.pack(side="left", fill="x", expand=True)
        tk.Label(titles, text="栖页 · 演示场景", font=(FAMILY, -22, "bold"), bg=PAPER, fg=INK).pack(anchor="w")
        tk.Label(titles, text="真实联动看 Report，自动播放看 Demo。两种操作分开进行。",
                 font=(FAMILY, -11), bg=PAPER, fg=MUTED).pack(anchor="w", pady=(4, 0))
        badge = tk.Label(header, text="3.5B   /   USB", font=(FAMILY, -10, "bold"),
                         bg="#FFF1E6", fg=ORANGE, padx=10, pady=5)
        badge.pack(side="right", anchor="n")

        panel = tk.Frame(self.root,bg=CARD,highlightbackground=LINE,highlightthickness=1)
        panel.pack(fill="x",padx=24,pady=(0,8))
        self.live=tk.Label(panel,bg=CARD,font=(FAMILY,-15,"bold"))
        self.live.pack(anchor="w",padx=16,pady=(9,0))
        self.chart=tk.Canvas(panel,width=604,height=80,bg=CARD,highlightthickness=0)
        self.chart.pack()
        self.tx=tk.Label(panel,bg=CARD,fg=INK,font=(FAMILY,-12))
        self.tx.pack(anchor="w",padx=16)
        bar=tk.Frame(panel,bg=CARD)
        bar.pack(fill="x",padx=12,pady=8)
        self.report_btn=self.make_button(bar,"生成七天周报",self.report_click,True)
        self.cancel_btn=self.make_button(bar,"取消",self.cancel_report)
        self.open_btn=self.make_button(bar,"打开已存周报",self.open_report)
        for button in (self.report_btn,self.cancel_btn,self.open_btn):
            button.pack(side="left",fill="x",expand=True,padx=4)
        prep = tk.Frame(self.root,bg=CARD)
        prep.pack(fill="x",padx=24,pady=(0,8))
        self.backend_label=tk.Label(prep,bg=CARD,font=(FAMILY,-11))
        self.backend_label.pack(anchor="w",padx=16,pady=(6,0))
        self.scene_title=tk.Label(prep,bg=CARD,fg=INK,font=(FAMILY,-13,"bold"))
        self.scene_title.pack(anchor="w",padx=16)
        self.scene_detail=tk.Label(prep,bg=CARD,fg=MUTED,font=(FAMILY,-11))
        self.scene_detail.pack(anchor="w",padx=16)
        row0 = tk.Frame(prep, bg=CARD)
        row0.pack(fill="x", padx=14, pady=(8, 4))
        self.buttons = {}
        self.buttons["prepare"] = self.make_button(row0, "一键演示准备", self.one_click_prepare, primary=True)
        self.buttons["prepare"].pack(side="left", fill="x", expand=True, padx=4)
        self.buttons["auto"] = self.make_button(row0, "自动播放电脑任务", self.toggle_auto)
        self.buttons["auto"].pack(side="left", fill="x", expand=True, padx=4)
        self.preset_label = tk.Label(prep, text=self.preset_note, font=(FAMILY, -10), bg=CARD, fg=WARN,
                                     justify="left", wraplength=620)
        self.preset_label.pack(anchor="w", padx=16, pady=(2, 10))

        task = tk.Frame(self.root, bg=CARD, highlightbackground=LINE, highlightthickness=1)
        task.pack(fill="x", padx=24, pady=(0, 10))
        tk.Label(task, text="手动模拟  ·  Demo", font=(FAMILY, -13, "bold"), bg=CARD, fg=INK).pack(anchor="w", padx=16, pady=(10, 4))
        row = tk.Frame(task, bg=CARD)
        row.pack(fill="x", padx=14, pady=(0, 12))
        specs = (
            ("run", "模拟任务运行", lambda: self.set_task(1)),
            ("wait", "等待确认", lambda: self.set_task(2)),
            ("done", "任务完成", lambda: self.set_task(3)),
        )
        for key, text, action in specs:
            button = self.make_button(row, text, action, primary=(key == "wait"))
            button.pack(side="left", fill="x", expand=True, padx=4)
            self.buttons[key] = button

        row2 = row
        self.buttons["meeting"] = self.make_button(row2, "会议静默", self.enter_meeting, primary=True)
        self.buttons["meeting"].pack(side="left", fill="x", expand=True, padx=4)
        self.buttons["resume"] = self.make_button(row2, "退出静默", self.resume_meeting)
        self.buttons["resume"].pack(side="left", fill="x", expand=True, padx=4)

        footer = tk.Frame(self.root, bg=PAPER)
        footer.pack(fill="x", padx=24)
        self.feedback_label = tk.Label(footer, text="", wraplength=640, font=(FAMILY, -11), bg=PAPER, fg=MUTED,
                                       justify="left", anchor="w")
        self.feedback_label.pack(fill="x", pady=(0, 8))
        controls = tk.Frame(footer, bg=PAPER)
        controls.pack(fill="x")
        self.make_small_button(controls, "启动/检测后台", self.ensure_backend).pack(side="left")
        self.make_small_button(controls, "退出模拟 · 恢复工作台", self.clear_demo).pack(side="right")

    def make_button(self, parent, text, action, primary=False):
        tk = self.tk
        return tk.Button(parent, text=text, command=action, font=(FAMILY, -13, "bold" if primary else "normal"),
                         bg=ORANGE if primary else SOFT, fg=INK, activebackground="#FFB187",
                         activeforeground=INK, relief="flat", bd=0, cursor="hand2",
                         highlightthickness=0, padx=10, pady=8)

    def make_small_button(self, parent, text, action):
        return self.tk.Button(parent, text=text, command=action, font=(FAMILY, -11),
                              bg=CARD, fg=INK, activebackground="#FFE3D3", relief="flat", bd=0,
                              cursor="hand2", highlightbackground=LINE, highlightthickness=1,
                              padx=12, pady=6)

    # ---------- backend ----------

    def detect_backends(self):
        roles = set()
        try:
            for proc in psutil.process_iter(["cmdline"]):
                cmd = [str(arg) for arg in (proc.info.get("cmdline") or [])]
                names = {Path(arg).name.lower() for arg in cmd if arg}
                if "voice_agent.py" in names and "--stop" not in cmd:
                    roles.add("语音后台")
                if "pc_companion.py" in names and "monitor" in cmd:
                    roles.add("电脑助手")
        except (psutil.Error, OSError):
            pass
        return sorted(roles)

    def ensure_backend(self):
        if self.root is None: return
        if self.proc is not None and self.proc.poll() is None:
            self.feedback = "演示后台已由本工具启动并在运行，未重复启动。"
            self.refresh()
            return self.feedback
        if self.proc is not None and self.proc.poll() is not None:
            self.proc = None
        found = self.detect_backends()
        if found or pp.backend_running():
            if not found:
                found = ["语音后台"]
            self.backend_seen = "、".join(found)
            self.feedback = f"已检测到{self.backend_seen}，场景通过现有后台发送。"
            self.refresh()
            return self.feedback
        command = [pp.backend_python(), str(ROOT / "voice_agent.py"), "--context"]
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        try:
            self.proc = subprocess.Popen(command, cwd=str(ROOT), stdin=subprocess.DEVNULL,
                                         stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                         close_fds=True, creationflags=flags)
            self.feedback = "已启动演示后台（语音助手 + 电脑工作台 + 环境感知）；如弹出密钥窗口请填写。"
        except OSError as exc:
            self.proc = None
            self.feedback = f"演示后台启动失败：{exc}"
        self.refresh()
        return self.feedback

    def stop_started_backend(self):
        proc, self.proc = self.proc, None
        if proc is None:
            return
        try:
            parent = psutil.Process(proc.pid)
            children = parent.children(recursive=True)
            for child in children:
                child.terminate()
            parent.terminate()
            psutil.wait_procs(children + [parent], timeout=2)
            for child in children + [parent]:
                if child.is_running():
                    child.kill()
        except (psutil.Error, OSError, ValueError):
            try:
                proc.terminate()
            except OSError:
                pass

    # ---------- actions ----------

    def start_demo(self):
        self.report_state("idle")
        if not self.active:
            self.active = True
            self.state = 0
            self.started = 0.0
            self.ended = 0.0
            self.quiet = None

    def stop_auto(self):
        if self.auto_active:
            self.auto_active = False
            self.auto_step = None

    def one_click_prepare(self):
        self.report_state("idle")
        self.stop_auto()
        pending = self.load_pending()
        if pending:
            self.cleanup_ids(pending)
        if self.device_task_ids:
            self.cleanup_ids(self.device_task_ids)
            self.device_task_ids = []
        now = time.time()
        backend_note = self.ensure_backend()
        added, note = self.apply_device_presets(now)
        if added:
            self.device_task_ids = added
        self.preset_note = note
        self.feedback = f"一键演示准备已执行。{backend_note}"
        self.refresh()

    def set_task(self, state):
        self.stop_auto()
        self.start_demo()
        now = time.time()
        if state in (1, 2):
            if self.state not in (1, 2) or not self.started:
                self.started = now
            self.ended = 0.0
            self.feedback = f"演示：{STATES[state]}。屏幕来源显示 Demo，等待电脑端采样同步。"
        else:
            if self.state not in (1, 2) or not self.started:
                self.started = now
                self.ended = now
            elif not self.ended:
                self.ended = now
            self.feedback = "演示：电脑任务完成。会议静默中完成会保留未读动态，恢复后再汇总。"
        self.state = state
        self.save()
        self.ensure_backend()
        self.feedback = f"演示：{STATES[state]}。屏幕来源显示 Demo，等待电脑端采样同步。"
        self.refresh()

    def enter_meeting(self):
        self.stop_auto()
        self.start_demo()
        self.quiet = "meeting"
        self.save()
        self.ensure_backend()
        self.feedback = "演示：会议静默中。新任务动态保留为未读，不弹出即时提示。"
        self.refresh()

    def resume_meeting(self):
        self.stop_auto()
        if not self.active or self.quiet != "meeting":
            self.feedback = "当前没有处于演示会议静默。"
            self.refresh()
            return
        self.quiet = None
        self.save()
        self.ensure_backend()
        self.feedback = "演示：已恢复，设备解除会议静默；存在未读动态时合并提示一次。"
        self.refresh()

    # ---------- auto play ----------

    def toggle_auto(self):
        if self.auto_active:
            self.stop_auto()
            self.feedback = "已停止自动播放，可继续手动切换场景。"
            self.refresh()
            return
        self.start_auto_play()

    def start_auto_play(self):
        self.report_state("idle")
        self.stop_auto()
        now = time.time()
        self.active = True
        self.state = 1
        self.started = now
        self.ended = 0.0
        self.quiet = None
        self.save()
        self.ensure_backend()
        self.auto_active = True
        self.auto_step = 0
        self.auto_index = 1
        self.auto_next = time.monotonic() + AUTO_SEQUENCE[0][3]
        self.feedback = f"自动播放 1/{len(AUTO_SEQUENCE)} · {AUTO_SEQUENCE[0][0]}"
        self.refresh()

    def _apply_auto_step(self, index):
        _, state, quiet, _ = AUTO_SEQUENCE[index]
        now = time.time()
        if state in (1, 2):
            if self.state not in (1, 2) or not self.started:
                self.started = now
            self.ended = 0.0
        elif self.state not in (1, 2) or not self.started:
            self.started = now
            self.ended = now
        elif not self.ended:
            self.ended = now
        self.state = state
        self.quiet = quiet
        self.save()

    def advance_auto(self, now=None):
        if not self.auto_active:
            return False
        now = time.monotonic() if now is None else now
        if now < self.auto_next:
            return False
        if self.auto_index >= len(AUTO_SEQUENCE):
            self.auto_active = False
            self.auto_step = None
            self.feedback = ("自动播放完成：运行中 → 等待确认 → 任务完成 → 新任务运行 → "
                             "进入会议静默 → 会议中任务完成 → 退出会议 → 奶蛙汇总提醒")
            self.refresh()
            return True
        self.auto_step = self.auto_index
        self._apply_auto_step(self.auto_index)
        label = AUTO_SEQUENCE[self.auto_index][0]
        step_number = self.auto_index + 1
        self.auto_index += 1
        self.auto_next = now + AUTO_SEQUENCE[self.auto_step][3]
        self.feedback = f"自动播放 {step_number}/{len(AUTO_SEQUENCE)} · {label}"
        self.refresh()
        return True

    def clear_demo(self):
        self.report_state("idle")
        self.stop_auto()
        ids = list(dict.fromkeys(self.device_task_ids + self.load_pending()))
        if ids:
            self.cleanup_ids(ids)
        remaining = self.load_pending()
        self.device_task_ids = []
        self.active = False
        self.state = 0
        self.started = 0.0
        self.ended = 0.0
        self.quiet = None
        self._clear_file()
        if remaining:
            self.preset_note = f"仍有 {len(remaining)} 项演示任务未删除，请连接栖页热点后再次点击「退出演示」。"
            self.feedback = "已退出演示并恢复真实工作台；部分设备演示任务待热点连接后清理。"
        else:
            self.preset_note = "尚未准备；点击「一键演示准备」预置任务并启动后台。"
            self.feedback = "已退出工作台模拟，设备上预置的记录保留。"
        self.refresh()

    # ---------- view ----------

    def refresh(self):
        if self.root is None: return
        now = time.time()
        if not self.active:
            title = "演示准备与模拟场景"
            detail = "预置会替换彩屏记录。以下自动播放和手动场景均为模拟。"
        else:
            state_name = STATES[self.state]
            if self.state in (1, 2) and self.started:
                elapsed = now - self.started
            elif self.state in (3, 4) and self.started:
                elapsed = (self.ended or now) - self.started
            else:
                elapsed = 0
            if self.quiet == "meeting":
                title = "演示：会议静默中"
                detail = f"任务状态：{state_name} · 计时 {duration(elapsed)} · 静默期间不弹提醒"
            else:
                title = "演示：" + (state_name if self.state else "已启用，暂无任务")
                detail = f"任务状态：{state_name} · 计时 {duration(elapsed)}" if self.state else "点击电脑任务按钮开始模拟"
            if self.auto_active:
                detail += f" · 自动播放 {min(self.auto_index, len(AUTO_SEQUENCE))}/{len(AUTO_SEQUENCE)}"
        self.scene_title.configure(text=title)
        self.scene_detail.configure(text=detail)
        self.preset_label.configure(text=self.preset_note)

        if self.proc is not None:
            if self.proc.poll() is None:
                backend = "后台：演示后台已启动（语音 + 工作台 + 环境感知）"
            else:
                self.proc = None
                self.feedback = "演示后台已退出：可能取消了密钥输入或串口被占用；可点「启动/检测后台」重试。"
                backend = "后台：启动失败"
        else:
            found = self.detect_backends()
            if pp.backend_running() and not found:
                found = ["语音后台"]
            if self.backend_seen and found:
                found = sorted(set(found) | {self.backend_seen})
            backend = ("后台：已检测到 " + "、".join(found)) if found else "后台：未运行（准备或切换场景时自动启动完整后台）"
        self.backend_label.configure(text=backend, fg=SUCCESS if "未运行" not in backend and "失败" not in backend else WARN)
        self.feedback_label.configure(text=self.feedback)
        self.buttons["auto"].configure(text="停止自动播放" if self.auto_active else "自动播放电脑任务",
                                       bg=ORANGE if self.auto_active else SOFT,
                                       activebackground="#FFB187" if self.auto_active else "#E8E2D8")

        selected = self.active and self.quiet != "meeting"
        for key, state in (("run", 1), ("wait", 2), ("done", 3)):
            active = selected and self.state == state
            self.buttons[key].configure(bg=ORANGE if active else SOFT,
                                        activebackground="#FFB187" if active else "#E8E2D8")
        meeting = self.active and self.quiet == "meeting"
        self.buttons["meeting"].configure(bg=ORANGE if meeting else SOFT,
                                          activebackground="#FFB187" if meeting else "#E8E2D8")
        self.buttons["resume"].configure(bg="#E6F0E8" if meeting else SOFT)

    def tick(self):
        self.update_report()
        self.advance_auto()
        self.refresh()
        self.root.after(250, self.tick)

    def on_close(self):
        self.report_state("idle")
        self.db.close()
        self.stop_auto()
        ids = list(dict.fromkeys(self.device_task_ids + self.load_pending()))
        if ids:
            self.cleanup_ids(ids)
        self.device_task_ids = []
        self._clear_file()
        self.stop_started_backend()
        try:
            self.root.destroy()
        except Exception:
            pass


def console_bridge():
    # One owner of the device link (the existing monitor), one UI (Center.cs).
    app = DemoScene(None)
    actions = {"report":app.report_click, "cancel":app.cancel_report, "open":app.open_report,
               "auto":app.toggle_auto, "meeting":app.enter_meeting, "resume":app.resume_meeting,
               "clear":app.clear_demo, "run":lambda:app.set_task(1),
               "wait":lambda:app.set_task(2), "done":lambda:app.set_task(3)}
    try:
        for line in sys.stdin:
            cmd = line.strip()
            if cmd == "quit":
                break
            try:
                if cmd == "seed":
                    if app.active:
                        app.clear_demo()
                    # Let the USB monitor open the port and receive its first summary.
                    for _ in range(40):
                        last = app.db.execute("SELECT received FROM device WHERE id=1").fetchone()
                        if last and 0 <= time.time()-last[0] < 6.5:
                            break
                        time.sleep(.2)
                    else:
                        app.feedback = "未收到彩屏数据，请检查 USB 连接与后台状态"
                        print(json.dumps(app.update_report()), flush=True)
                        continue
                    result = pc.send_demo_seed(app.db)
                    app.feedback = {"ok":"彩屏已确认预置 · 七天记录、待办、便签和成长已更新",
                                    "busy":"请先结束专注或编辑，再回桌面预置"}.get(result, "彩屏未确认预置，请检查 USB 和固件")
                elif cmd in actions:
                    actions[cmd]()
                app.advance_auto()
                reply = app.update_report()
            except Exception as exc:
                reply = {"error":"彩屏操作失败，请检查后台和 USB 连接 · " + type(exc).__name__}
            print(json.dumps(reply), flush=True)
    finally:
        app.report_state("idle")
        if app.active:
            app._clear_file()
        app.db.close()


def main():
    if sys.argv[1:] == ["--bridge"]:
        console_bridge()
        return
    if sys.platform != "win32":
        raise SystemExit("栖页演示场景工具仅支持 Windows")
    import tkinter as tk
    root = tk.Tk()
    DemoScene(root)
    root.mainloop()


if __name__ == "__main__":
    main()
