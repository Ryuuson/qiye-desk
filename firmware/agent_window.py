"""Optional desktop view of the same local tools used by qiye_agent.py."""
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing
from datetime import date, timedelta
import os
from pathlib import Path
import subprocess
import sys
import time
import tkinter as tk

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
        return session.ask(text, db, model, after)


class Window:
    def __init__(self, root):
        self.root = root
        self.db = agent.pc.database()
        self.pool = ThreadPoolExecutor(max_workers=1)
        self.session = agent.Session()
        self.monitor = None
        self.last_stop = 0
        self.busy = False
        self.week = None
        self.model = tk.BooleanVar(value=False)
        root.title("栖页问答")
        root.configure(bg=PAPER)
        root.geometry("840x550")
        root.minsize(815, 535)
        root.protocol("WM_DELETE_WINDOW", self.close)
        bar = tk.Frame(root, bg=PAPER)
        bar.pack(fill="x", padx=24, pady=(20, 16))
        label(bar, "栖页问答", 24, bold=True).pack(side="left")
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
        configured = all(os.getenv(key) for key in ("QIYE_LLM_BASE_URL", "QIYE_LLM_MODEL", "QIYE_LLM_API_KEY"))
        if configured:
            tk.Checkbutton(row, text="允许模型读取问题并选工具", variable=self.model, bg=WHITE,
                           activebackground=WHITE, font=(FAMILY, -12)).pack(side="right")
        else:
            label(row, "本地匹配", 13, MUTED).pack(side="right")
        self.question = label(right, "今天想了解什么？", 15, "#A6410C")
        self.question.pack(fill="x", pady=(18, 6))
        editor = tk.Frame(right, bg="#F2F1EF")
        editor.pack(side="bottom", fill="x", pady=(14, 0))
        self.send = button(editor, "查询", self.ask, True)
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
        self.answer = tk.Text(right, wrap="char", width=34, height=6, relief="flat", bd=0,
                              fg=INK, bg=WHITE, font=(FAMILY, -15), spacing2=3, spacing3=6)
        self.answer.pack(fill="both", expand=True, pady=(2, 10))
        self.show("连接后可以问「今天专注了多久，还有几件待办」，接着问「昨天呢」。\n电脑占用和工作台状态可直接查询。")
        self.refresh()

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
        if self.monitor and self.monitor.poll() is not None:
            self.monitor = None
            self.last_stop = time.time()
            self.show("助手未能保持连接。请检查 USB 数据线，并关闭占用串口的程序。")
        data = agent.latest_summary(self.db, self.last_stop) or {}
        self.connect.config(text="断开助手" if self.monitor else "已连接" if data else "连接设备",
                            state="disabled" if data and not self.monitor else "normal")
        self.status.config(text="设备在线" if data else "正在连接" if self.monitor else "设备离线")
        self.total.config(text=agent.duration(data["today"]) if data.get("day") else "—")
        self.pending.config(text=f'还有 {data["pending"]} 件待办' if data else "等待同步")
        self.pet.config(text=(f'与奶蛙相伴 {data["days"]} 天   /   连续 {data["streak"]} 天' if data else ""))
        self.chart(data)
        self.root.after(1500, self.refresh)

    def toggle(self):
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
        self.busy = True
        if not direct:
            self.entry.delete(0, "end")
        self.question.config(text=text if len(text) <= 23 else text[:22] + "…")
        self.show("正在查询…")
        self.send.config(state="disabled")
        result = self.pool.submit(query, self.session, text, self.model.get() and not direct, self.last_stop)

        def done():
            if not result.done():
                self.root.after(100, done)
                return
            self.busy = False
            self.send.config(state="normal")
            self.show(result.result() if not result.exception() else "查询暂时不可用，请检查电脑助手。")
        done()

    def close(self):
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
