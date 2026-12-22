"""Ask about Qiye. Facts stay local; --model sends only a question and tool descriptions."""
import argparse
from copy import deepcopy
from threading import RLock
import secrets
import json
import os
import re
import sys
import time
from datetime import date, datetime, timedelta
from urllib.error import HTTPError

import pc_companion as pc
from agent_actions import BEIJING, ERRORS, Model, Reply, WRITE_TOOLS, conversational_text, prepare


def duration(seconds):
    minutes, rest = divmod(seconds, 60)
    if not minutes:
        return f"{rest} 秒"
    return f"{minutes} 分钟" + (f" {rest} 秒" if rest else "")


def spoken_duration(seconds):
    return duration(seconds).replace(" ", "")


def get_pet_status_answer(data):
    mood = "兴奋" if data["energy"] >= 60 else "开心" if data["energy"] >= 25 else "悠闲"
    screen = f'奶蛙现在很{mood}。你们见过 {data["days"]} 天，连续见面 {data["streak"]} 天。'
    speech = f'奶蛙现在很{mood}，你们见过{data["days"]}天，连续见面{data["streak"]}天。'
    return screen, speech


def get_pet_status(data):
    return get_pet_status_answer(data)[0]


def get_focus_stats_answer(data):
    if not data["day"]:
        return "设备还没校时，请先设置时间。", "设备还没校时，先设置时间。"
    screen = f'今天已记录专注 {duration(data["today"])}。'
    speech = f'今天已经专注了{spoken_duration(data["today"])}'
    screen = f'今天已记录专注 {duration(data["today"])}。'
    speech = f'今天已经专注了{spoken_duration(data["today"])}'
    if data["timer"] in (1, 2):
        phase = "进行中" if data["timer"] == 1 else "已暂停"
        screen += f'本轮{phase}，还剩 {duration(data["remaining"])}。'
        if data["timer"] == 1:
            speech += f'，还剩{spoken_duration(data["remaining"])}'
        else:
            speech += f'，目前暂停，还剩{spoken_duration(data["remaining"])}'
    elif data.get("sessions"):
        speech += f'，累计{data["sessions"]}次'
    if "sessions" in data and "total" in data:
        screen += f'从成长记录开始，共专注 {data["sessions"]} 次，合计 {duration(data["total"])}。'
    return screen, speech + "。"


def get_focus_stats(data):
    return get_focus_stats_answer(data)[0]


def get_tasks_answer(data):
    if data["pending"]:
        text = f'屏幕上还有 {data["pending"]} 件待办。'
        return text, text.replace("屏幕上", "")
    return "屏幕上的待办已清空。", "待办已经清空了。"


def get_tasks(data):
    return get_tasks_answer(data)[0]


FOCUS_DATE = re.compile(r"(?:(\d{4})\s*[年/-]\s*)?(\d{1,2})\s*[月/-]\s*(\d{1,2})\s*[日号]?")


def focus_day_answer(question, start, week):
    """Resolve a requested day against the board's seven local dates, including a year boundary."""
    match = FOCUS_DATE.search(question)
    if match:
        year, month, day = match.groups()
        for index in range(7):
            candidate = start + timedelta(days=index)
            if (not year or int(year) == candidate.year) and (int(month), int(day)) == (candidate.month, candidate.day):
                break
        else:
            return ("设备只上报了近七天的专注时长，请选图表中的日期。",
                    "只保存了近七天的专注记录，挑图表里的日期吧。")
    elif "大前天" in question:
        index = 3
    elif "前天" in question:
        index = 4
    elif "昨天" in question and "比" not in question and "今天" not in question:
        index = 5
    else:
        return None
    stamp = start + timedelta(days=index)
    text = f"{stamp.month} 月 {stamp.day} 日已记录专注 {duration(week[index])}。"
    labels = {6: "今天", 5: "昨天", 4: "前天", 3: "大前天"}
    label = labels.get(index) or "周" + "一二三四五六日"[stamp.weekday()]
    speech = f"{label}专注了{spoken_duration(week[index])}"
    if index:
        change = week[index] - week[index-1]
        previous = labels.get(index-1) or "周" + "一二三四五六日"[(stamp - timedelta(days=1)).weekday()]
        if change:
            text += f"比前一天{'多' if change > 0 else '少'} {duration(abs(change))}。"
            speech += f"，比{previous}{'多' if change > 0 else '少'}{spoken_duration(abs(change))}"
        else:
            text += "与前一天相同。"
            speech += "，和前一天一样"
    return text, speech + "。"


def focus_day(question, start, week):
    return focus_day_answer(question, start, week)[0]


def get_focus_week_answer(data, question=""):
    if not data["day"]:
        return "设备还没校时，暂时无法统计近七天。", "设备还没校时，先校准时间再查。"
    if "week" not in data:
        return "当前设备只上报了今天的专注记录。", "设备只同步了今天的专注记录。"
    week = data["week"]
    start = date(1970, 1, 1) + timedelta(days=data["day"] - 6)
    chosen = focus_day_answer(question, start, week)
    if chosen:
        return chosen
    if not sum(week):
        text = "近七天还没有专注记录。"
        return text, text
    best = start + timedelta(days=week.index(max(week)))
    days = sum(value > 0 for value in week)
    delta = week[-1] - week[-2]
    comparison = f"{'多' if delta > 0 else '少'} {duration(abs(delta))}" if delta else "一样长"
    screen = (f"近七天有 {days} 天专注，合计 {duration(sum(week))}。"
              f"{best.month} 月 {best.day} 日最长，{duration(max(week))}。"
              f"昨天 {duration(week[-2])}，今天已记录 {duration(week[-1])}，与昨天相比{comparison}。")
    if any(word in question for word in ("最多", "哪天", "哪一天")):
        speech = f"这七天最多的是{best.month}月{best.day}日，专注了{spoken_duration(max(week))}。"
    else:
        speech = (f"近七天一共专注了{spoken_duration(sum(week))}，"
                  f"最多的一天是{best.month}月{best.day}日，{spoken_duration(max(week))}。")
    return screen, speech


def get_focus_week(data, question=""):
    return get_focus_week_answer(data, question)[0]


def briefing_answer(data, db):
    lines = [get_tasks(data)]
    speech = ["还有%d件待办" % data["pending"] if data["pending"] else "待办清空了"]
    if data["day"]:
        lines.append(f'今天已记录专注 {duration(data["today"])}。')
        speech.append(f'今天已专注{spoken_duration(data["today"])}')
    state, elapsed, source = pc.task(db)
    if state == 2:
        lines.append(f"{source} 正在等你处理。")
        speech.append(f"{source}那边在等你处理")
    elif data["timer"] in (1, 2):
        phase = "已暂停" if data["timer"] == 2 else "正在专注"
        lines.append(f'{phase}，本轮还剩 {duration(data["remaining"])}。')
        speech.append(f'专注{"暂停中" if data["timer"] == 2 else "进行中"}，还剩{spoken_duration(data["remaining"])}')
    elif state:
        label = {1: "运行中", 3: "已结束", 4: "已中断"}[state]
        lines.append(f"{source} {label}，用时 {duration(elapsed)}。")
        speech.append(f"{source}{'已经结束' if state == 3 else '中断了' if state == 4 else '正在运行'}")
    lines.append(get_pet_status(data))
    return "\n".join(lines), "，".join(speech) + "。"


def briefing(data, db):
    return briefing_answer(data, db)[0]


def get_job_status_answer(db):
    state, elapsed, source = pc.task(db)
    if not state:
        return "工作台当前没有任务上报。", "工作台现在没有任务。"
    label = ("", "运行中", "等待处理", "本轮结束", "已中断")[state]
    screen = f"{source} {label}，用时 {duration(elapsed)}。"
    speech = f"{source}{'正在运行' if state == 1 else '在等你处理' if state == 2 else '本轮已结束' if state == 3 else '已中断'}，用时{spoken_duration(elapsed)}。"
    return screen, speech


def get_job_status(db):
    return get_job_status_answer(db)[0]


def weather_name(code):
    if code <= 3:
        sky = ("晴", "少云", "多云", "阴")[code]
    elif code in (45, 48):
        sky = "有雾"
    elif 71 <= code <= 77 or code in (85, 86):
        sky = "有雪"
    elif code >= 95:
        sky = "雷雨"
    else:
        sky = "有雨"
    return sky


def get_weather_answer(question, db):
    cached = pc.recent_weather(db)
    if cached:
        (temp, humidity, code), days = cached[1]
    else:
        snapshot = pc.weather_data()
        pc.save_weather(db, snapshot)
        (temp, humidity, code), days = snapshot
    forecast = any(word in question for word in ("明天", "后天", "最高", "最低", "预报", "带伞", "降水", "会下雨", "几率"))
    source = "数据来自 Open-Meteo。"
    if not forecast:
        return (f"杭州当前{weather_name(code)}，气温 {temp}°C，相对湿度 {humidity}%。{source}",
                f"杭州现在{weather_name(code)}，气温{temp}度，湿度{humidity}%。")
    today = int((time.time() + 8 * 3600) // 86400)
    offset = 2 if "后天" in question else 1 if "明天" in question else 0
    requested = today + offset
    if requested not in days:
        return "暂时查不到这一天的杭州预报。", "这一天杭州的预报暂时查不到。"
    stamp = date(1970, 1, 1) + timedelta(days=requested)
    low, high, probability, code = days[requested]
    result = f"杭州 {stamp.month} 月 {stamp.day} 日预报，{weather_name(code)}，{low} 至 {high}°C。"
    when = ("今天", "明天", "后天")[offset]
    speech = f"{when}杭州{weather_name(code)}，{low}到{high}度"
    if probability >= 0:
        result += f"日内最高降水概率 {probability}%。"
        speech += f"，最高降水概率{probability}%"
        if "带伞" in question:
            result += "建议带伞。" if probability >= 50 else "出门前再看一下实况。"
            speech += "，记得带伞" if probability >= 50 else "，出门前再看一眼"
    else:
        result += "暂时没有降水概率。"
    return result + source, speech + "。"


def get_weather(question, db):
    return get_weather_answer(question, db)[0]


def get_pc_status_answer():
    sys.path.append(str(pc.TOOLS / "pc-libs"))
    import psutil
    cpu = round(psutil.cpu_percent(interval=0.25))
    ram = round(psutil.virtual_memory().percent)
    disk = round(psutil.disk_usage(os.getenv("SystemDrive", "C:") + "/").percent)
    screen = f"电脑 CPU 占用 {cpu}%，内存 {ram}%，系统盘已用 {disk}%。"
    return screen, f"电脑 CPU 占用{cpu}%，内存{ram}%。"


def get_pc_status():
    return get_pc_status_answer()[0]


# Name, description, local keywords. Only these read-only tools can be dispatched.
TOOLS = {
    "get_briefing": ("合并查看今日待办、专注、电脑任务和陪伴状态", ("简报", "今日概览", "今天的情况", "今天的安排", "今日汇总")),
    "get_focus_week": ("查近七天的某天、前天、昨天的专注或对比时长", ("近七天", "近7天", "最近七天", "最近一周", "专注趋势", "昨天专注", "昨天学了")),
    "get_weather": ("杭州实况和今天至后天的气温范围、日内最高降水概率", ("天气", "气温", "湿度", "下雨", "带伞", "降水", "多少度")),
    "get_pc_status": ("电脑 CPU、内存和系统盘占用率", ("cpu", "内存", "占用", "系统盘", "电脑忙", "电脑现在忙", "电脑状态", "电脑负载")),
    "get_job_status": ("电脑工作台上报的任务状态和用时", ("工作台", "程序", "编译", "电脑任务", "任务进度", "运行完", "跑完")),
    "get_focus_stats": ("今日专注、剩余计时和累计专注", ("专注", "计时", "学习", "番茄", "学了")),
    "get_tasks": ("屏幕上未完成的待办数量", ("待办", "任务", "要做", "没做")),
    "get_pet_status": ("奶蛙的当前心情、相伴天数与连续见面天数", ("奶蛙", "宠物", "心情", "见面", "陪伴", "相伴")),
}
DEVICE_TOOLS = {"get_pet_status": get_pet_status, "get_focus_stats": get_focus_stats,
                "get_focus_week": get_focus_week, "get_tasks": get_tasks}


def local_choice(question):
    if any(word in question for word in TOOLS["get_weather"][1]):
        return "get_weather"
    if (("昨天" in question or "前天" in question or FOCUS_DATE.search(question) or
         any(word in question for word in ("哪天最多", "哪一天最多", "哪天专注", "最多是哪天", "哪天花时间"))) and
            any(w in question for w in ("专注", "学习", "学了"))):
        return "get_focus_week"
    return next((name for name, (_, words) in TOOLS.items()
                 if any(word in question.lower() for word in words)), None)


def latest_summary(db, after=0):
    # HTTP adapters (4.2 gateway) supply the device snapshot directly instead
    # of the USB writer's SQLite row.
    provider = getattr(db, "latest_summary", None)
    if callable(provider):
        return provider(after)
    row = db.execute("SELECT received,summary FROM device WHERE id=1").fetchone()
    if row and row[0] > after and time.time() - row[0] <= 10:
        return json.loads(row[1])


def read_tool_answer(name, question, db, data):
    if name in DEVICE_TOOLS or name == "get_briefing":
        if data is None:
            return ("未收到近期设备数据。请连接屏幕并启动电脑助手。",
                    "暂时没查到设备数据，先看屏幕。")
        if name == "get_focus_stats":
            return get_focus_stats_answer(data)
        if name == "get_focus_week":
            return get_focus_week_answer(data, question)
        if name == "get_tasks":
            return get_tasks_answer(data)
        if name == "get_pet_status":
            return get_pet_status_answer(data)
        return briefing_answer(data, db)
    if name == "get_job_status":
        return get_job_status_answer(db)
    if name == "get_pc_status":
        return get_pc_status_answer()
    if name == "get_weather":
        if any(word in question for word in ("昨天", "大后天", "下周", "一周", "七天", "周末")):
            return ("目前只接入了杭州今天、明天和后天的天气。",
                    "目前只能查杭州今天、明天和后天的天气。")
        location = re.split(r"天气|气温|湿度|下雨|带伞|降水|多少度", question)[0]
        location = re.sub(r"请问|帮我|告诉我|查一下|查询|看看|今天|今日|明天|后天|现在|当前|此刻|实时|室外|出门|我|想知道|要不要|需要|会不会|会|要|的|最高|最低|[，,。？?\s]", "", location)
        if location not in ("", "杭州", "杭州市"):
            return ("当前只接入了杭州的室外天气。可以问「杭州现在天气怎么样」。",
                    "我现在只能查杭州的室外天气。")
        try:
            return get_weather_answer(question, db)
        except (OSError, ValueError, KeyError, TypeError):
            return "天气服务暂不可用，没有取得杭州天气数据。", "天气没查到，等会儿再问我。"
    return "未取得工具结果。", "没查到这项数据，先看屏幕。"


def read_tool(name, question, db, data):
    return read_tool_answer(name, question, db, data)[0]


LOW_MOOD = re.compile(r"好累|(?:有点|很|太|挺|真)?累(?:了|啊|呀|坏|死)|疲惫|困了|没劲")
ACTION_HINT = re.compile(r"提醒我|提醒一下|帮我|记一下|记下|新增|添加|加个|加一个|新建|开始|暂停|继续|恢复|取消|退出|设置|创建|删除|改名|改到")
ADVICE_HINT = re.compile(r"适合|建议|要不要|该不该|能不能|可以吗|怎么办|为什么|如何|怎样|怎么(?!样)")


def fatigue_answer(data, modeled=""):
    """Ground a tired reply in the board's real focus state without changing anything."""
    state_screen = state_say = ""
    if data and data.get("day"):
        today, timer, remaining = data["today"], data["timer"], data["remaining"]
        if timer == 1:
            state_screen = f"今天已记录专注 {duration(today)}，本轮进行中，还剩 {duration(remaining)}。"
            state_say = f"今天已经专注了{spoken_duration(today)}，还剩{spoken_duration(remaining)}"
        elif timer == 2:
            state_screen = f"今天已记录专注 {duration(today)}，目前暂停，还剩 {duration(remaining)}。"
            state_say = f"今天已经专注了{spoken_duration(today)}，目前暂停，还剩{spoken_duration(remaining)}"
        elif today:
            state_screen = f"今天已记录专注 {duration(today)}。"
            state_say = f"今天已经专注了{spoken_duration(today)}"
        if not state_screen:
            care_screen = "今天还没开始专注，不着急；先歇会儿，计时和待办都不会动。"
            care_say = "今天还没开始专注，先歇会儿吧。"
        elif state_say:
            care_screen = "累了就先歇会儿，计时和待办都保持原样。"
            care_say = "先歇会儿吧，计时我不碰。"
    else:
        care_screen = "先歇会儿吧，屏幕上的计时和待办都保持原样。"
        care_say = "先歇会儿吧，计时和待办都不动。"
    screen = (state_screen + modeled.strip()) if modeled and modeled.strip() else (state_screen + care_screen)
    if modeled and modeled.strip() and not state_screen:
        screen = modeled.strip()
    return screen, (f"{state_say}，{care_say}" if state_say else care_say)


CONFIRM_TIMEOUT_SECONDS = 60
CONTEXT_TIMEOUT_SECONDS = 60


def send_action(db, payload):
    """Same USB queue as pc.send_command, retaining whether a write was dispatched."""
    key = f"{secrets.randbelow(0xffffffff)+1:08x}"
    frame = f"@QA|{key}|{payload}\n".encode("ascii")
    db.execute("INSERT INTO commands VALUES(?,?,?,NULL)", (key, time.time(), frame))
    deadline = time.monotonic() + 8
    try:
        while time.monotonic() < deadline:
            row = db.execute("SELECT result FROM commands WHERE id=?", (key,)).fetchone()
            if row and row[0]:
                return row[0]
            time.sleep(0.1)
        # Take the queue lock before inspecting/removing an unsent command.
        db.execute("BEGIN IMMEDIATE")
        row = db.execute("SELECT frame,result FROM commands WHERE id=?", (key,)).fetchone()
        db.execute("DELETE FROM commands WHERE id=?", (key,))
        db.commit()
        if row and row[1]:
            return row[1]
        return "not_sent" if row and row[0] is not None else "timeout"
    finally:
        db.execute("DELETE FROM commands WHERE id=?", (key,))


class Session:
    """Bounded context and one consumable proposal; clock is monotonic and injectable."""
    def __init__(self, confirm_timeout=CONFIRM_TIMEOUT_SECONDS, clock=None):
        self.confirm_timeout = confirm_timeout
        self.clock = clock or time.monotonic
        self.generation = 0
        self._lock = RLock()
        self.topics = ()
        self.subject = ""
        self.draft = None
        self.pending = []
        self.plan_key = None
        self.deadline = None
        self.history = []
        self.preview = []

    def _clear(self):
        self.topics = ()
        self.subject = ""
        self.draft = None
        self.pending = []
        self.plan_key = None
        self.deadline = None
        self.history = []
        self.preview = []

    def cancel(self, reason="cancel"):
        with self._lock:
            self.generation += 1
            self._clear()
        return Reply("reply", "已取消待确认操作并清空对话。", speech="好，取消了，没有执行操作。")

    def disconnect(self):
        return self.cancel("disconnect")

    def expire(self):
        with self._lock:
            if self.deadline is None or self.clock() < self.deadline:
                return None
            unconfirmed = bool(self.pending or self.draft)
            self.cancel("timeout")
            return Reply("reply", "等待已超时，未执行操作。" if unconfirmed else "对话上下文已过期，请重新提问。")

    def snapshot(self):
        with self._lock:
            other = Session(self.confirm_timeout, self.clock)
            other.generation = self.generation
            other._adopt(self)
            return other

    def _adopt(self, other):
        self.topics = other.topics
        self.subject = other.subject
        self.draft = deepcopy(other.draft)
        self.pending = list(other.pending)
        self.plan_key = other.plan_key
        self.deadline = other.deadline
        self.history = list(other.history)
        self.preview = deepcopy(other.preview)

    def context(self):
        return {"topics": list(self.topics), "subject": self.subject, "draft": deepcopy(self.draft)}

    def _set_draft(self, step, missing, steps):
        allowed = {"name", "title", "minutes", "delay_minutes", "remind_at"}
        step = {k: v for k, v in step.items() if k in allowed}
        if step["name"] not in WRITE_TOOLS or any(k not in ("title", "reminder_time", "minutes") for k in missing):
            raise ValueError("Invalid draft")
        if len(json.dumps(step, ensure_ascii=False)) > 512:
            raise ValueError("Draft too large")
        # The model may return just a draft, or the complete ordered plan.
        steps = steps or [step]
        targets = [i for i, s in enumerate(steps) if s["name"] == step["name"]
                   and s.get("title") == step.get("title")]
        if len(targets) != 1:
            raise ValueError("Ambiguous draft target")
        index = targets[0]
        ordered = [{k: v for k, v in s.items() if k in allowed} for s in steps]
        ordered[index].update(step)
        self.draft = {"step": ordered[index], "missing_slots": list(dict.fromkeys(missing)),
                      "steps": ordered, "index": index}

    def bind_plan(self, key):
        """Called only after the complete QV2/3 preview reaches the USB writer."""
        if self.pending:
            self.plan_key = key
            self.deadline = self.clock() + self.confirm_timeout

    def receipt(self, key, done, failed):
        """A correlated screen receipt consumes the proposal; never sends commands."""
        with self._lock:
            if self.expire() or not self.pending or key != self.plan_key:
                return None
            reply = self.receipt_text(len(self.pending), done, failed)
            if not reply:
                return None
            # Only the applied prefix can provide context for a follow-up.
            if done:
                self.topics = tuple(dict.fromkeys(
                    "get_tasks" if action.payload.startswith("A|") else "get_focus_stats"
                    for action in self.pending[:done]))
                self.subject = self.pending[done - 1].label
            self.pending = []
            self.preview = []
            self.draft = None
            self.plan_key = None
            self.deadline = self.clock() + CONTEXT_TIMEOUT_SECONDS
            self.generation += 1
        return reply

    @staticmethod
    def receipt_text(total, done, failed):
        if not 0 <= done <= total or failed != (done < total):
            return None
        text = f"已完成 {done}/{total} 项操作。" if done else "设备回执：未完成操作。"
        if failed:
            text += "后续操作已停止，请查看屏幕提示。"
        return Reply("reply", text)

    def execute(self, db, after=0):
        with self._lock:
            expired = self.expire()
            if expired:
                return expired.text
            if not self.pending:
                return "没有待确认的操作。"
            actions, self.pending = self.pending, []
            self.preview = []
            self.draft = None
            self.plan_key = None
            self.generation += 1
            generation = self.generation
            self.deadline = self.clock() + CONTEXT_TIMEOUT_SECONDS
        data = latest_summary(db, after)
        if not data or not data.get("actions"):
            self.disconnect()
            return "未执行。请连接设备并使用支持控制的新版固件。"
        results = []
        for i, action in enumerate(actions):
            with self._lock:
                if generation != self.generation:
                    results.append("后续操作已停止。")
                    break
            result = send_action(db, action.payload)
            if result != "ok":
                note = ("指令未发送，未执行操作" if result == "not_sent" else
                        "已发送指令但未收到回执，结果未知，请查看屏幕" if result == "timeout" else
                        ERRORS.get(result, "设备未接受此操作"))
                results.append(f"未确认 · {action.label}\n{note}。")
                if i + 1 < len(actions):
                    results.append("后续操作已停止。")
                break
            results.append(f"已执行 · {action.label}")
        return "\n".join(results)

    def ask(self, question, db, use_model=False, after=0):
        if question.strip(" 。！!\n") in ("取消", "算了", "退出", "不做了", "取消计划"):
            return self.cancel()
        with self._lock:
            self.expire()
            self.generation += 1
            generation = self.generation
            self.pending = []
            self.plan_key = None
            work = self.snapshot()
            self._clear()
        reply = work._ask(question.strip(), db, use_model, after)
        with self._lock:
            if self.generation != generation:
                return Reply("reply", "请求已失效，未执行操作。")
            self._adopt(work)
        return reply

    def _fatigue_reply(self, db, after, text=""):
        screen, speech = fatigue_answer(latest_summary(db, after), text)
        return Reply("reply", screen, speech=speech)

    def _ask(self, question, db, use_model, after):
        short = question.strip(" ？?。呢呀啊").removeprefix("那")
        followup = bool(self.subject and short in ("举个例子", "再解释一下", "详细说说", "继续说", "为什么", "然后"))
        if short in ("明天", "后天") and "get_weather" in self.topics:
            question, followup = short + "杭州天气", True
        if "get_tasks" in self.topics and short in ("还有几件", "还剩几件", "还有几项", "还剩几项"):
            question, followup = "待办有几件", True
        if any(key in self.topics for key in ("get_briefing", "get_focus_stats", "get_focus_week")):
            if short in ("还剩多久", "还要多久", "还有多久", "还剩几分钟", "还剩多少时间"):
                question, followup = "本轮专注还剩多久", True
            elif short in ("今天", "昨天", "前天", "大前天") or FOCUS_DATE.fullmatch(short):
                question, followup = short + "专注了多久", True
            elif short in ("和昨天比", "比昨天多吗"):
                question, followup = "今天比昨天专注多吗", True
            elif short in ("哪天最多", "哪一天最多", "哪天专注最多", "最多是哪天", "哪里最多"):
                question, followup = "近七天哪天专注最多", True
        # A standalone time can fill a live reminder draft, never revive an old one.
        time_only = bool(re.fullmatch(r"(?:半|\d+|[一二两三四五六七八九十百]+)(?:个)?(?:分钟|小时)后|(?:今天|明天|后天|明早|明晚|今早|今晚)?(?:早上|上午|中午|下午|晚上)?[\d一二两三四五六七八九十]+点(?:半|钟)?", short))
        draft_followup = bool(self.draft and (time_only or
                              (self.draft["missing_slots"] == ["title"] and len(short) <= 31 and
                               not re.search(r"什么|怎么|多久|多少|取消|退出|好累", short))))
        preview, self.preview = self.preview, []
        if not followup and not draft_followup:
            self.topics, self.subject, self.draft = (), "", None
        self.deadline = self.clock() + CONTEXT_TIMEOUT_SECONDS
        context = self.context()
        if preview:
            context["preview"] = preview
        if self.history:
            context["history"] = self.history
        old_draft = self.draft
        self.draft = None
        if time_only and not old_draft and not preview:
            return Reply("clarification", "这个时间要提醒你做什么？")
        parts = re.split(r"[，、。？！,?!\n]|以及|再查|顺便|还有|和", question)
        matches = {}
        for part in parts:
            name = local_choice(part)
            if name:
                matches.setdefault(name, part)
        # Calling the pet by name is not a request for its mood.
        if "get_pet_status" in matches and not re.search(r"心情|状态|成长|见面|相伴|陪了|开心|高兴|怎么样|连续", question):
            del matches["get_pet_status"]
        names = list(matches)
        steps = []
        text = ""
        kind = "query" if names else "reply"
        note = ""
        # Pure how-to/knowledge/emotional requests stay conversational even if an
        # over-eager model emits queries or writes. Mixed requests keep the
        # model's classification (e.g. "先暂停专注，再看看电脑为什么这么忙").
        clauses = [c.strip() for c in re.split(r"[，、。？！,?!；;\n]|(?<=好累)(?=帮我|请|麻烦)", question)]
        howto = re.compile(r"^(?:请问\s*)?(?:怎么(?!样)|如何|怎样)|什么是|"
                           r"(?:怎么(?!样)|如何|怎样).{0,8}(?:暂停|开始|继续|恢复|设置|使用|操作|创建|添加|删除|取消|查看|记|用|做|弄)|"
                           r"不是要你|不要你")
        command = re.compile(r"(?:顺便|帮我|先|然后|再|给我|请|麻烦|你|您|把)*"
                             r"(?:暂停|开始|继续|恢复|提醒我|设置|创建|添加|新增|记下|记到|记一下)")
        pure_fatigue = bool(LOW_MOOD.search(question)) and not names and not ACTION_HINT.search(question)
        explanatory = (any(howto.search(c) for c in clauses) or pure_fatigue) and not any(
            command.match(c) and not howto.search(c) for c in clauses)
        meaningful = [part for part in parts if part.strip(" ？?。！!，,")]
        # Clear local queries and focus follow-ups reuse the same local tools
        # without spending a model round trip. Mixed or advisory wording still
        # goes to the model so complex meaning is not flattened to keywords.
        if (not preview and not explanatory and not draft_followup and not old_draft and
                len(names) == 1 and len(meaningful) == 1 and
                not ACTION_HINT.search(question) and not ADVICE_HINT.search(question)):
            name = names[0]
            data = latest_summary(db, after) if name in DEVICE_TOOLS or name == "get_briefing" else None
            screen, speech = read_tool_answer(name, matches.get(name, question), db, data)
            self.topics = (name,)
            self.subject = self.subject or question[:160]
            return Reply("query", screen, speech=speech)
        if use_model:
            model = Model.configured() if use_model is True else use_model
            try:
                if not model:
                    return Reply("reply", "未配置模型。可在问答窗口接入 DeepSeek，或设置 DEEPSEEK_API_KEY。")
                reads = {k: v for k, v in TOOLS.items() if k != "get_briefing" or k in matches}
                plan = model.plan(question, reads, context)
                kind, steps = plan["kind"], plan["steps"]
                text = conversational_text(plan.get("text", ""))
                if kind == "revise":
                    change = plan.get("revision") or {}
                    index = change.get("index", 1 if len(preview) == 1 else None)
                    if type(index) is not int or not 1 <= index <= len(preview):
                        self.preview = preview
                        return Reply("clarification", "要修改第几项？")
                    step = preview[index-1]
                    times = [k for k in ("delay_minutes", "remind_at","clear_reminder") if change.get(k)]
                    if (step["name"] not in ("add_task","start_focus") or len(times)>1 or
                            (times and step["name"]!="add_task") or (not times and not change.get("minutes"))):
                        self.preview = preview
                        return Reply("clarification", "想改预计时长，还是提醒时间？")
                    if "minutes" in change:
                        step["minutes"] = change["minutes"]
                    if times:
                        step.pop("delay_minutes", None)
                        step.pop("remind_at", None)
                        if times[0] != "clear_reminder":
                            step[times[0]] = change[times[0]]
                    kind, steps = "plan", preview
                    old_draft = None
                elif preview and kind == "clarification":
                    self.preview = preview
                    return Reply("clarification",text or "想改预计时长，还是提醒时间？")
                if kind == "reply" and matches and not explanatory and not ACTION_HINT.search(question):
                    # A known local fact question must never be answered from prose.
                    kind, steps = "query", [{"name": name} for name in matches]
                draft = plan.get("draft")
                missing = plan.get("missing_slots", [])
                if not explanatory and (kind == "clarification" or (kind == "plan" and draft and missing)):
                    if draft:
                        if old_draft and draft["name"] == old_draft["step"]["name"]:
                            draft = {**old_draft["step"], **draft}
                            steps = old_draft["steps"]
                            steps[old_draft["index"]] = draft
                        self._set_draft(draft, missing, steps)
                    return Reply("clarification", "什么时候提醒你？" if missing == ["reminder_time"] else text or "请补充操作所需的信息。")
                if kind == "reply" or explanatory:
                    self.topics = ()
                    self.subject = self.subject or question[:160]
                    if pure_fatigue:
                        return self._fatigue_reply(db, after, text if kind == "reply" else "")
                    if not explanatory and (old_draft or re.search(r"提醒|创建|新建|新增|添加|记住|记下|记一下|(?:开始|暂停|继续|恢复)专注", question)):
                        return Reply("reply", "未生成可确认的操作计划，未执行操作。")
                    answer = self._natural(question) if explanatory and kind != "reply" else text or self._natural(question)
                    if kind == "reply" and text:
                        self.history = self.history[-4:] + [{"role":"user","content":question[:360]},
                                                          {"role":"assistant","content":answer[:600]}]
                    return Reply("reply", answer)
                if kind == "query" and any(s["name"] not in TOOLS for s in steps):
                    raise ValueError("Write in query")
                target_step = None
                if draft_followup and old_draft:
                    # A slot answer can fill only the requested fields. It cannot
                    # rename a task, change a sibling or introduce another write.
                    target = old_draft["step"]
                    candidates = [s for s in steps if s["name"] == target["name"]
                                  and (not target.get("title") or s.get("title", target["title"]) == target["title"])]
                    if len(candidates) != 1:
                        raise ValueError("A slot answer must complete exactly one draft")
                    fields = set(old_draft["missing_slots"])
                    if "reminder_time" in fields:
                        fields.update(("delay_minutes", "remind_at"))
                    steps = old_draft["steps"]
                    target_step = steps[old_draft["index"]]
                    target_step.update({k: v for k, v in candidates[0].items() if k in fields})
                elif "提醒" in question and plan["kind"] != "revise":
                    # Legacy plans may not identify a draft. Match the title in
                    # the reminder clause instead of assuming the first task.
                    tasks = [s for s in steps if s["name"] == "add_task"]
                    for clause in clauses:
                        if "提醒" not in clause:
                            continue
                        subject = clause.partition("提醒")[2]
                        named = [s for s in tasks if s.get("title") and s["title"] in subject]
                        if len(named) == 1:
                            target_step = named[0]
                            if not (target_step.get("delay_minutes") or target_step.get("remind_at")):
                                break
                    if not target_step and tasks and not any(s.get("delay_minutes") or s.get("remind_at") for s in tasks):
                        if len(tasks) > 1:
                            return Reply("clarification", "请说清要提醒的任务和时间。")
                        target_step = tasks[0]
                if (target_step and ("提醒" in question or (
                        old_draft and "reminder_time" in old_draft["missing_slots"]))
                        and not target_step.get("delay_minutes")
                        and not target_step.get("remind_at")):
                    self._set_draft(target_step, ["reminder_time"], steps)
                    return Reply("clarification", "什么时候提醒你？")
                names = list(dict.fromkeys(s["name"] for s in steps if s["name"] in TOOLS))
            except HTTPError as error:
                note = {401: "API Key 无效", 402: "模型账户余额不足", 429: "模型请求过于频繁"}.get(error.code, f"模型请求失败（HTTP {error.code}）")
            except (OSError, KeyError, ValueError, IndexError, TypeError, AttributeError):
                note = "模型服务不可用或未返回完整回复"
            if note:
                steps = []
                names = [] if ACTION_HINT.search(question) else list(matches)
                if not names and not explanatory:
                    return Reply("reply", note + "。未执行操作，请再说一次。")
        if explanatory:
            self.subject = self.subject or question[:160]
            if pure_fatigue:
                return self._fatigue_reply(db, after)
            return Reply("reply", self._natural(question))
        try:
            actions = list(dict.fromkeys(prepare(s, datetime.now(BEIJING)) for s in steps if s["name"] not in TOOLS))
        except (ValueError, KeyError, TypeError) as error:
            return Reply("reply", f"未执行操作。{error}")
        self.topics = tuple(names[:4])
        needs_device = actions or any(k in DEVICE_TOOLS or k == "get_briefing" for k in names)
        data = latest_summary(db, after) if needs_device else None
        answers = [read_tool_answer(k, matches.get(k, question), db, data) for k in names]
        results = [screen for screen, _ in answers]
        speech = "".join(dict.fromkeys(said for _, said in answers if said))
        if note:
            results.insert(0, note + "。仅使用本地查询，未执行操作。")
            if not speech:
                speech = "模型暂时没连上，我先查了本机，结果在屏幕上。"
        if actions:
            results.append("计划预览 · 尚未执行")
            results.extend(f"{i}. {a.preview or a.label}" for i, a in enumerate(actions, 1))
            if not data:
                results.append("请连接屏幕后重新发送。")
            elif not data.get("actions"):
                results.append("当前固件只支持查询，更新固件后可执行。")
            else:
                self.pending = actions
                self.preview = []
                for action in actions:
                    op, minutes, due, title = action.payload.split("|", 3)
                    item = {"name":{"A":"add_task","F":"start_focus","P":"pause_focus","R":"resume_focus"}[op]}
                    if op in ("A", "F"):
                        item["minutes"] = int(minutes)
                    if op == "A":
                        item["title"] = bytes.fromhex(title).decode()
                        if int(due):
                            item["remind_at"] = datetime.fromtimestamp(int(due), BEIJING).strftime("%Y-%m-%d %H:%M:%S")
                    self.preview.append(item)
                self.deadline = self.clock() + self.confirm_timeout
        result_kind = "plan" if self.pending else "query" if names else "reply"
        if result_kind == "reply" and not actions:
            self.subject = self.subject or question[:160]
        # Empty query/plan responses cannot turn model prose into a factual result.
        fallback = text if kind == "reply" else "未取得工具结果，也没有可确认的操作。"
        return Reply(result_kind, "\n".join(dict.fromkeys(results)) or fallback or self._natural(question),
                     tuple(self.pending), speech if result_kind == "query" else "")

    @staticmethod
    def _natural(question):
        if LOW_MOOD.search(question):
            return "先歇会儿吧。屏幕上的计时和待办都保持原样。"
        if "PID" in question.upper():
            return "PID 控制根据目标与实际值的偏差调节输出：比例项响应当前偏差，积分项消除累积偏差，微分项抑制变化过快。"
        if re.search(r"怎么|如何|怎样", question) and "暂停" in question:
            return "可以在屏幕的专注页面暂停计时；也可以明确说“暂停专注”，查看计划后再确认。"
        return "可以和我聊聊，或查询专注、待办和今日简报；操作会先给你确认。"


def answer(question, db, use_model=False, after=0):
    return Session().ask(question, db, use_model, after).text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("question", nargs="?")
    parser.add_argument("--model", action="store_true", help="使用模型查询或生成设备操作计划")
    args = parser.parse_args()
    db = pc.database()
    session = Session()
    def interact(question):
        print(session.ask(question, db, args.model).text)
        if session.pending and sys.stdin.isatty() and input("输入「执行」确认，回车取消 › ").strip() == "执行":
            print(session.execute(db))
        elif session.pending:
            session.cancel()
    if args.question:
        interact(args.question)
        return
    print("栖页问答    输入问题，按回车查询。直接回车退出。")
    print("今日简报  近七天专注  奶蛙心情怎么样？  还有几件待办？  电脑忙吗？")
    while question := input("› ").strip():
        interact(question)
    session.cancel("exit")
    db.close()


if __name__ == "__main__":
    main()
