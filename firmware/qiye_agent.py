"""Ask about Qiye. Facts stay local; --model sends only a question and tool descriptions."""
import argparse
import json
import os
import re
import sys
import time
from datetime import date, datetime, timedelta
from urllib.error import HTTPError

import pc_companion as pc
from agent_actions import BEIJING, ERRORS, Model, prepare


def duration(seconds):
    minutes, rest = divmod(seconds, 60)
    if not minutes:
        return f"{rest} 秒"
    return f"{minutes} 分钟" + (f" {rest} 秒" if rest else "")


def get_pet_status(data):
    mood = "兴奋" if data["energy"] >= 60 else "开心" if data["energy"] >= 25 else "悠闲"
    return f'奶蛙现在很{mood}。你们见过 {data["days"]} 天，连续见面 {data["streak"]} 天。'


def get_focus_stats(data):
    if not data["day"]:
        return "设备还没校时，请先设置时间。"
    result = f'今天已记录专注 {duration(data["today"])}。'
    if data["timer"] in (1, 2):
        phase = "进行中" if data["timer"] == 1 else "已暂停"
        result += f'本轮{phase}，还剩 {duration(data["remaining"])}。'
    result += f'从成长记录开始，共专注 {data["sessions"]} 次，合计 {duration(data["total"])}。'
    return result


def get_tasks(data):
    return f'屏幕上还有 {data["pending"]} 件待办。' if data["pending"] else "屏幕上的待办已清空。"


FOCUS_DATE = re.compile(r"(?:(\d{4})\s*[年/-]\s*)?(\d{1,2})\s*[月/-]\s*(\d{1,2})\s*[日号]?")


def focus_day(question, start, week):
    """Resolve a requested day against the board's seven local dates, including a year boundary."""
    match = FOCUS_DATE.search(question)
    if match:
        year, month, day = match.groups()
        for index in range(7):
            candidate = start + timedelta(days=index)
            if (not year or int(year) == candidate.year) and (int(month), int(day)) == (candidate.month, candidate.day):
                break
        else:
            return "设备只上报了近七天的专注时长，请选图表中的日期。"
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
    if index:
        change = week[index] - week[index-1]
        if change:
            text += f"比前一天{'多' if change > 0 else '少'} {duration(abs(change))}。"
        else:
            text += "与前一天相同。"
    return text


def get_focus_week(data, question=""):
    if not data["day"]:
        return "设备还没校时，暂时无法统计近七天。"
    if "week" not in data:
        return "当前设备只上报了今天的专注记录。"
    week = data["week"]
    start = date(1970, 1, 1) + timedelta(days=data["day"] - 6)
    chosen = focus_day(question, start, week)
    if chosen:
        return chosen
    if not sum(week):
        return "近七天还没有专注记录。"
    best = start + timedelta(days=week.index(max(week)))
    days = sum(value > 0 for value in week)
    delta = week[-1] - week[-2]
    comparison = f"{'多' if delta > 0 else '少'} {duration(abs(delta))}" if delta else "一样长"
    return (f"近七天有 {days} 天专注，合计 {duration(sum(week))}。"
            f"{best.month} 月 {best.day} 日最长，{duration(max(week))}。"
            f"昨天 {duration(week[-2])}，今天已记录 {duration(week[-1])}，与昨天相比{comparison}。")


def briefing(data, db):
    lines = [get_tasks(data)]
    if data["day"]:
        lines.append(f'今天已记录专注 {duration(data["today"])}。')
    state, elapsed, source = pc.task(db)
    if state == 2:
        lines.append(f"{source} 正在等你处理。")
    elif data["timer"] in (1, 2):
        phase = "已暂停" if data["timer"] == 2 else "正在专注"
        lines.append(f'{phase}，本轮还剩 {duration(data["remaining"])}。')
    elif state:
        label = {1: "运行中", 3: "已结束", 4: "已中断"}[state]
        lines.append(f"{source} {label}，用时 {duration(elapsed)}。")
    lines.append(get_pet_status(data))
    return "\n".join(lines)


def get_job_status(db):
    state, elapsed, source = pc.task(db)
    if not state:
        return "工作台当前没有任务上报。"
    label = ("", "运行中", "等待处理", "本轮结束", "已中断")[state]
    return f"{source} {label}，用时 {duration(elapsed)}。"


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


def get_weather(question, db):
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
        return f"杭州当前{weather_name(code)}，气温 {temp}°C，相对湿度 {humidity}%。{source}"
    today = int((time.time() + 8 * 3600) // 86400)
    offset = 2 if "后天" in question else 1 if "明天" in question else 0
    requested = today + offset
    if requested not in days:
        return "暂时查不到这一天的杭州预报。"
    stamp = date(1970, 1, 1) + timedelta(days=requested)
    low, high, probability, code = days[requested]
    result = f"杭州 {stamp.month} 月 {stamp.day} 日预报，{weather_name(code)}，{low} 至 {high}°C。"
    if probability >= 0:
        result += f"日内最高降水概率 {probability}%。"
        if "带伞" in question:
            result += "建议带伞。" if probability >= 50 else "出门前再看一下实况。"
    else:
        result += "暂时没有降水概率。"
    return result + source


def get_pc_status():
    sys.path.append(str(pc.TOOLS / "pc-libs"))
    import psutil
    cpu = round(psutil.cpu_percent(interval=0.25))
    ram = round(psutil.virtual_memory().percent)
    disk = round(psutil.disk_usage(os.getenv("SystemDrive", "C:") + "/").percent)
    return f"电脑 CPU 占用 {cpu}%，内存 {ram}%，系统盘已用 {disk}%。"


# Name, description, local keywords. Only these read-only tools can be dispatched.
TOOLS = {
    "get_briefing": ("合并查看今日待办、专注、电脑任务和陪伴状态", ("今日简报", "今天的简报", "今日概览", "今天的情况", "桌面简报", "今天怎么样")),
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
    if ("昨天" in question or "前天" in question or FOCUS_DATE.search(question)) and any(
            w in question for w in ("专注", "学习", "学了")):
        return "get_focus_week"
    return next((name for name, (_, words) in TOOLS.items()
                 if any(word in question.lower() for word in words)), None)


def latest_summary(db, after=0):
    row = db.execute("SELECT received,summary FROM device WHERE id=1").fetchone()
    if row and row[0] > after and time.time() - row[0] <= 10:
        return json.loads(row[1])


def read_tool(name, question, db, data):
    if name in DEVICE_TOOLS or name == "get_briefing":
        if data is None:
            return "未收到近期设备数据。请连接屏幕并启动电脑助手。"
        if name == "get_focus_week":
            return get_focus_week(data, question)
        return briefing(data, db) if name == "get_briefing" else DEVICE_TOOLS[name](data)
    if name == "get_job_status":
        return get_job_status(db)
    if name == "get_pc_status":
        return get_pc_status()
    if name == "get_weather":
        if any(word in question for word in ("昨天", "大后天", "下周", "一周", "七天", "周末")):
            return "目前只接入了杭州今天、明天和后天的天气。"
        location = re.split(r"天气|气温|湿度|下雨|带伞|降水|多少度", question)[0]
        location = re.sub(r"请问|帮我|告诉我|查一下|查询|看看|今天|今日|明天|后天|现在|当前|此刻|实时|室外|出门|我|想知道|要不要|需要|会不会|会|要|的|最高|最低|[，,。？?\s]", "", location)
        if location not in ("", "杭州", "杭州市"):
            return "当前只接入了杭州的室外天气。可以问「杭州现在天气怎么样」。"
        try:
            return get_weather(question, db)
        except (OSError, ValueError, KeyError, TypeError):
            return "天气服务暂不可用，没有取得杭州天气数据。"


class Session:
    """One in-memory proposal. A new question or confirmation consumes it."""
    def __init__(self):
        self.topics = ()
        self.pending = []

    def execute(self, db, after=0):
        actions, self.pending = self.pending, []
        if not actions:
            return "没有待确认的操作。"
        data = latest_summary(db, after)
        if not data or not data.get("actions"):
            return "未执行。请连接设备并使用支持控制的新版固件。"
        results = []
        for i, action in enumerate(actions):
            result = pc.send_command(db, action.payload)
            if result != "ok":
                results.append(f"未确认 · {action.label}\n{ERRORS.get(result, '设备未接受此操作')}。")
                if i + 1 < len(actions):
                    results.append("后续操作已停止。")
                break
            results.append(f"已执行 · {action.label}")
        return "\n".join(results)

    def ask(self, question, db, use_model=False, after=0):
        self.pending = []
        short = question.strip(" ？?。呢呀啊")
        if short in ("明天", "那明天", "后天", "那后天") and "get_weather" in self.topics:
            question = short.lstrip("那") + "杭州天气"
        if any(key in self.topics for key in ("get_briefing", "get_focus_stats", "get_focus_week")):
            when = short.lstrip("那")
            if when in ("今天", "昨天", "前天", "大前天") or FOCUS_DATE.fullmatch(when):
                question = when + "专注了多久"
            elif short in ("和昨天比", "比昨天多吗"):
                question = "今天比昨天专注多吗"
        parts = re.split(r"[，、。？！,?!\n]|以及|再查|顺便|还有|和", question)
        matches = {}
        for part in parts:
            name = local_choice(part)
            if name:
                matches.setdefault(name, part)
        names = list(matches)
        actions = []
        note = ""
        if use_model:
            model = Model.configured() if use_model is True else use_model
            try:
                if not model:
                    return "未配置模型。可在问答窗口接入 DeepSeek，或设置 DEEPSEEK_API_KEY。"
                steps, clarification = model.plan(question, TOOLS)
                if clarification:
                    return "未执行操作。\n" + clarification
                names = [step["name"] for step in steps if step["name"] in TOOLS]
                now = datetime.now(BEIJING)
                try:
                    actions = list(dict.fromkeys(prepare(step, now) for step in steps if step["name"] not in TOOLS))
                except ValueError as error:
                    return f"未执行操作。{error}"
            except HTTPError as error:
                note = {401: "API Key 无效", 402: "模型账户余额不足", 429: "模型请求过于频繁"}.get(
                    error.code, f"模型请求失败（HTTP {error.code}）")
            except (OSError, KeyError, ValueError, IndexError, TypeError, AttributeError):
                note = "模型服务不可用或未返回完整计划"
        self.topics = tuple(dict.fromkeys(names))
        if not self.topics and not actions and not note:
            return "可以问我今日简报、近七天专注、奶蛙心情、专注时间、待办数量、电脑占用、工作台任务或杭州当前天气。"
        needs_device = actions or any(key in DEVICE_TOOLS or key == "get_briefing" for key in self.topics)
        data = latest_summary(db, after) if needs_device else None
        results = [read_tool(key, matches.get(key, question), db, data) for key in self.topics]
        if note:
            results.insert(0, note + "。仅使用本地查询，未执行操作。")
        if actions:
            results.append("计划预览 · 尚未执行")
            results.extend(f"{i}. {a.label}" for i, a in enumerate(actions, 1))
            if not data:
                results.append("请连接屏幕后重新发送。")
            elif not data.get("actions"):
                results.append("当前固件只支持查询，更新固件后可执行。")
            else:
                self.pending = actions
        return "\n".join(dict.fromkeys(results))


def answer(question, db, use_model=False, after=0):
    return Session().ask(question, db, use_model, after)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("question", nargs="?")
    parser.add_argument("--model", action="store_true", help="使用模型查询或生成设备操作计划")
    args = parser.parse_args()
    db = pc.database()
    session = Session()
    def interact(question):
        print(session.ask(question, db, args.model))
        if session.pending and sys.stdin.isatty() and input("输入「执行」确认，回车取消 › ").strip() == "执行":
            print(session.execute(db))
    if args.question:
        interact(args.question)
        return
    print("栖页问答    输入问题，按回车查询。直接回车退出。")
    print("今日简报  近七天专注  奶蛙心情怎么样？  还有几件待办？  电脑忙吗？")
    while question := input("› ").strip():
        interact(question)


if __name__ == "__main__":
    main()
