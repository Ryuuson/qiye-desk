"""Optional desktop view of the same local tools used by qiye_agent.py."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from datetime import date, timedelta
from pathlib import Path
import subprocess
import sys
import time
import tkinter as tk
from tkinter import simpledialog

import qiye_agent as agent

PAPER, WHITE, INK, MUTED, ORANGE = "#F5F4F2", "#FFFFFF", "#1B1B1D", "#676769", "#FF874D"
FAMILY = "Microsoft YaHei UI"


def label(parent, value, size=14, color=INK, bold=False, **kwargs):
    return tk.Label(parent, text=value, font=(FAMILY, -size, "bold" if bold else "normal"),
                    bg=parent["bg"], fg=color, anchor="w", justify="left", **kwargs)


def button(parent, text, action, primary=False):
    return tk.Button(parent, text=text, font=(FAMILY, -14), command=action, cursor="hand2",
                     relief="flat", bd=0, bg=INK if primary else "#ECEBE9", fg=WHITE if primary else INK,
                     activebackground=ORANGE, activeforeground=INK, padx=12, pady=8)


def query(session, text, model, after):
    with closing(agent.pc.database()) as db:
        if text is None:
            return session.execute(db, after)
        return session.ask(text, db, model, after).text


class Window:
    def __init__(self, root):
        self.root = root
        self.db = agent.pc.database()
        self.pool = ThreadPoolExecutor(max_workers=1)
        self.session = agent.Session()
        self.monitor = None
        self.last_stop = 0
        self.busy = False
        self.was_online = False
        self.week = None
        self.model = tk.BooleanVar(value=False)
        self.provider = agent.Model.configured()
        root.title("栖页问答")
        root.configure(bg=PAPER)
        root.geometry("900x610")
        root.minsize(850, 570)
        root.protocol("WM_DELETE_WINDOW", self.close)
        bar = tk.Frame(root, bg=PAPER)
        bar.pack(fill="x", padx=24, pady=(20, 16))
        label(bar, "栖页问答", 24, bold=True).pack(side="left")
        self.setup = button(bar, "接入 DeepSeek", self.configure_model)
        self.setup.pack(side="left", padx=16)
        self.connect = button(bar, "连接设备", self.toggle, True)
        self.connect.pack(side="right")
        self.status = label(bar, "等待设备", 14, MUTED)
        self.status.pack(side="right", padx=14)

        main = tk.Frame(root, bg=PAPER)
        main.pack(fill="both", expand=True, padx=24, pady=(0, 24))
        left = tk.Frame(main, bg=INK, padx=22, pady=20)
        left.pack(side="left", fill="y")
        label(left, "今日专注", 15, ORANGE, True).pack(fill="x")
        self.total = label(left, "—", 28, WHITE, True)
        self.total.pack(fill="x", pady=(3, 20))
        label(left, "近七天  /  分钟      点日期查看详情", 13, "#C6C5C6").pack(fill="x")
        self.canvas = tk.Canvas(left, width=283, height=150, bg=INK, highlightthickness=0)
        self.canvas.pack(pady=(5, 15))
        self.canvas.bind("<Button-1>", self.pick_day)
        self.pending = label(left, "", 16, WHITE)
        self.pending.pack(fill="x")
        self.pet = label(left, "", 14, "#D7D6D5")
        self.pet.pack(fill="x", pady=8)

        right = tk.Frame(main, bg=WHITE, padx=20, pady=18)
        right.pack(side="right", fill="both", expand=True, padx=(14, 0))
        row = tk.Frame(right, bg=WHITE)
        row.pack(fill="x")
        label(row, "问问栖页", 18, bold=True).pack(side="left")
        self.cloud = tk.Checkbutton(row, text="允许模型读取问题并制定计划", variable=self.model, bg=WHITE,
                                    activebackground=WHITE, font=(FAMILY, -13), command=self.cancel,
                                    state="normal" if self.provider else "disabled")
        self.cloud.pack(side="right")
        self.question = label(right, "今天想了解什么？", 15, "#A6410C")
        self.question.pack(fill="x", pady=(18, 6))
        editor = tk.Frame(right, bg="#F2F1EF")
        editor.pack(side="bottom", fill="x", pady=(14, 0))
        self.send = button(editor, "发送", self.ask, True)
        self.send.pack(side="right")
        self.entry = tk.Entry(editor, relief="flat", bg=editor["bg"], font=(FAMILY, -15), fg=INK)
        self.entry.pack(side="left", fill="x", expand=True, padx=10)
        self.entry.bind("<Return>", lambda event: self.ask())
        self.entry.focus_set()
        shortcuts = tk.Frame(right, bg=WHITE)
        shortcuts.pack(side="bottom", fill="x")
        for i, title in enumerate(("今日简报", "近七天专注", "奶蛙心情", "电脑占用", "任务进度", "杭州天气")):
            shortcuts.grid_columnconfigure(i % 3, weight=1, uniform="query")
            button(shortcuts, title, lambda value=title: self.ask(value)).grid(
                row=i // 3, column=i % 3, sticky="ew", padx=3, pady=3)
        self.controls = tk.Frame(right, bg=WHITE)
        self.run_plan = button(self.controls, "确认执行", self.execute, True)
        self.run_plan.pack(side="right")
        button(self.controls, "取消", self.cancel).pack(side="right", padx=8)
        self.answer = tk.Text(right, wrap="char", width=34, height=6, relief="flat", bd=0,
                              fg=INK, bg=WHITE, font=(FAMILY, -15), spacing2=3, spacing3=6)
        self.answer.pack(fill="both", expand=True, pady=(2, 10))
        self.show("本地可查今日简报、专注记录和天气。\n接入模型后试试「明天下午三点提醒我交作业，再开始二十五分钟专注」。操作会先显示计划，确认后发送到屏幕。")
        self.refresh()

    def configure_model(self):
        key = simpledialog.askstring("接入 DeepSeek", "输入 API Key，仅当前窗口使用，关闭即清除。\n"
                                    "启用后，问题和工具说明会发送到 api.deepseek.com。\n"
                                    "留空并确定可切回本地模式。", show="*", parent=self.root)
        if key is None:
            return
        self.cancel()
        self.provider = agent.Model(key.strip()) if key.strip() else None
        self.model.set(bool(self.provider))
        self.cloud.config(state="normal" if self.provider else "disabled")
        self.setup.config(text="更换或清除密钥" if self.provider else "接入 DeepSeek")
        self.show("已选择 DeepSeek。点「任务进度」可测试模型调用，无需连接屏幕。" if self.provider else "已切回本地查询。")

    def cancel(self):
        pending = bool(self.session.pending)
        self.session.cancel()
        self.controls.pack_forget()
        if pending:
            self.show("已取消，未发送到设备。")

    def execute(self):
        if not self.busy and self.session.pending:
            self.submit(None, False)

    def show(self, message):
        self.answer.config(state="normal")
        self.answer.delete("1.0", "end")
        self.answer.insert("1.0", message)
        self.answer.yview_moveto(0)
        self.answer.config(state="disabled")

    def pick_day(self, event):
        day, week = self.week
        if not day or not week or self.busy:
            return
        index = min(6, max(0, event.x // 40))
        stamp = date(1970, 1, 1) + timedelta(days=day - 6 + index)
        self.ask(f"{stamp.month}月{stamp.day}日专注了多久", direct=True)

    def chart(self, data):
        key = (data.get("day"), data.get("week"))
        if key == self.week:
            return
        self.week = key
        canvas = self.canvas
        canvas.delete("all")
        day, week = key
        canvas.configure(cursor="hand2" if day and week else "")
        if not day or not week:
            text = "连接设备后显示专注记录" if not data else "等待设备同步近七天记录"
            canvas.create_text(140, 68, text=text, font=(FAMILY, -14), fill="#C6C5C6")
            return
        first = date(1970, 1, 1) + timedelta(days=day - 6)
        scale = 91 / max(60, max(week))
        for i, seconds in enumerate(week):
            x = 21 + i * 40
            y = 116 - max(2, int(seconds * scale))
            color = ORANGE if i == 6 else "#ECE9E4"
            canvas.create_rectangle(x - 11, y, x + 11, 116, fill=color if seconds else "#565558", width=0)
            value = "<1" if 0 < seconds < 60 else str(seconds // 60)
            canvas.create_text(x, y - 12, text=value, font=(FAMILY, -12), fill=color)
            caption = "今天" if i == 6 else (first + timedelta(days=i)).strftime("%m/%d")
            canvas.create_text(x, 137, text=caption, font=(FAMILY, -12), fill=color)

    def refresh(self):
        expired = self.session.expire()
        if expired:
            self.controls.pack_forget()
            self.show(expired.text)
        if self.monitor and self.monitor.poll() is not None:
            self.monitor = None
            self.last_stop = time.time()
            self.session.disconnect()
            self.controls.pack_forget()
            self.show("助手未能保持连接。请检查 USB 数据线，并关闭占用串口的程序。")
        data = agent.latest_summary(self.db, self.last_stop) or {}
        if self.was_online and not data:
            self.session.disconnect()
            self.controls.pack_forget()
        self.was_online = bool(data)
        self.connect.config(text="断开助手" if self.monitor else "已连接" if data else "连接设备",
                            state="disabled" if data and not self.monitor else "normal")
        self.status.config(text="设备在线" if data else "正在连接" if self.monitor else "设备离线")
        self.total.config(text=agent.duration(data["today"]) if data.get("day") else "—")
        self.pending.config(text=f'还有 {data["pending"]} 件待办' if data else "等待同步")
        self.pet.config(text=(f'与奶蛙相伴 {data["days"]} 天   /   连续 {data["streak"]} 天' if data else ""))
        self.chart(data)
        self.root.after(1500, self.refresh)

    def toggle(self):
        self.session.disconnect()
        self.controls.pack_forget()
        if self.monitor:
            self.monitor.terminate()
            self.monitor.wait()
            self.monitor = None
            self.last_stop = time.time()
        else:
            script = Path(__file__).with_name("pc_companion.py")
            self.monitor = subprocess.Popen([sys.executable, str(script), "monitor", "--no-weather"],
                                            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
        self.connect.config(state="disabled")

    def ask(self, text=None, direct=False):
        text = text or self.entry.get().strip()
        if self.busy or not text:
            return
        self.controls.pack_forget()
        if not direct:
            self.entry.delete(0, "end")
        self.question.config(text=text if len(text) <= 23 else text[:22] + "…")
        self.submit(text, self.provider if self.model.get() and not direct else False)

    def submit(self, text, model):
        self.busy = True
        self.controls.pack_forget()
        self.show("正在等待设备回执…" if text is None else "正在制定计划…" if model else "正在查询…")
        for widget in (self.send, self.setup, self.cloud):
            widget.config(state="disabled")
        result = self.pool.submit(query, self.session, text, model, self.last_stop)

        def done():
            if not result.done():
                self.root.after(100, done)
                return
            self.busy = False
            self.send.config(state="normal")
            self.setup.config(state="normal")
            self.cloud.config(state="normal" if self.provider else "disabled")
            if result.exception():
                self.session.cancel("error")
                self.show("未能取得结果，请先检查屏幕上的实际状态。")
                return
            self.show(result.result())
            if self.session.pending:
                self.run_plan.config(text=f"确认执行 {len(self.session.pending)} 项")
                self.controls.pack(side="bottom", fill="x", before=self.answer, pady=5)
        done()

    def close(self):
        self.session.cancel("exit")
        if self.monitor and self.monitor.poll() is None:
            self.monitor.terminate()
            self.monitor.wait()
        self.pool.shutdown(wait=False)
        self.db.close()
        self.root.destroy()


if __name__ == "__main__":
    root = tk.Tk()
    Window(root)
    root.mainloop()
