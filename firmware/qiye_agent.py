"""Ask about Qiye. Facts stay local; --model sends only a question and tool descriptions."""
import argparse
import json
import os
import sys
import time
from urllib.request import Request, urlopen

import pc_companion as pc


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


def get_job_status(db):
    state, elapsed, source = pc.task(db)
    if not state:
        return "工作台当前没有任务上报。"
    label = ("", "运行中", "等待处理", "本轮结束", "已中断")[state]
    return f"{source} {label}，用时 {duration(elapsed)}。"


def get_weather():
    _, temp, humidity, code = pc.weather_frame().strip().split("|")
    code = int(code)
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
    return f"杭州当前{sky}，气温 {temp}°C，相对湿度 {humidity}%。数据来自 Open-Meteo。"


def get_pc_status():
    sys.path.append(str(pc.TOOLS / "pc-libs"))
    import psutil
    cpu = round(psutil.cpu_percent(interval=0.25))
    ram = round(psutil.virtual_memory().percent)
    disk = round(psutil.disk_usage(os.getenv("SystemDrive", "C:") + "/").percent)
    return f"电脑 CPU 占用 {cpu}%，内存 {ram}%，系统盘已用 {disk}%。"


# Name, description, local keywords. Only these read-only tools can be dispatched.
TOOLS = {
    "get_weather": ("杭州此刻的室外天气、气温和湿度", ("天气", "气温", "湿度", "下雨", "带伞")),
    "get_pc_status": ("电脑 CPU、内存和系统盘占用率", ("cpu", "内存", "占用", "系统盘", "电脑忙", "电脑状态")),
    "get_job_status": ("电脑工作台上报的任务状态和用时", ("工作台", "程序", "编译", "电脑任务", "运行完", "跑完")),
    "get_focus_stats": ("今日专注、剩余计时和累计专注", ("专注", "计时", "学习", "番茄", "学了")),
    "get_tasks": ("屏幕上未完成的待办数量", ("待办", "任务", "要做", "没做")),
    "get_pet_status": ("奶蛙的当前心情、相伴天数与连续见面天数", ("奶蛙", "宠物", "心情", "见面", "陪伴", "相伴")),
}
DEVICE_TOOLS = {"get_pet_status": get_pet_status, "get_focus_stats": get_focus_stats, "get_tasks": get_tasks}


def local_choice(question):
    return next((name for name, (_, words) in TOOLS.items()
                 if any(word in question.lower() for word in words)), None)


def model_choice(question):
    base = os.environ["QIYE_LLM_BASE_URL"].rstrip("/")
    payload = {
        "model": os.environ["QIYE_LLM_MODEL"],
        "messages": [
            {"role": "system", "content": "选择一个能回答当前问题的只读工具。不支持的请求不要调用工具。天气仅支持杭州当前状况。"},
            {"role": "user", "content": question},
        ],
        "tools": [{"type": "function", "function": {
            "name": name, "description": spec[0], "parameters": {"type": "object", "properties": {}}
        }} for name, spec in TOOLS.items()],
    }
    request = Request(base + "/chat/completions", json.dumps(payload).encode(),
                      {"Content-Type": "application/json", "Authorization": "Bearer " + os.environ["QIYE_LLM_API_KEY"]})
    with urlopen(request, timeout=10) as response:
        calls = json.load(response)["choices"][0]["message"].get("tool_calls")
    if calls:
        name = calls[0]["function"]["name"]
        if name in TOOLS:
            return name


def answer(question, db, use_model=False):
    name = None
    if use_model:
        try:
            name = model_choice(question)
        except (OSError, KeyError, ValueError, IndexError, TypeError):
            print("模型服务不可用，已改用本地匹配。", file=sys.stderr)
    name = name or local_choice(question)
    if name in DEVICE_TOOLS:
        row = db.execute("SELECT received,summary FROM device WHERE id=1").fetchone()
        if not row or time.time() - row[0] > 10:
            return "未收到近期设备数据。请连接屏幕并启动电脑助手。"
        return DEVICE_TOOLS[name](json.loads(row[1]))
    if name == "get_job_status":
        return get_job_status(db)
    if name == "get_pc_status":
        return get_pc_status()
    if name == "get_weather":
        try:
            return get_weather()
        except (OSError, ValueError, KeyError, TypeError):
            return "暂时查不到杭州当前天气。"
    return "可以问我奶蛙心情、专注时间、待办数量、电脑占用、工作台任务或杭州当前天气。"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("question", nargs="?")
    parser.add_argument("--model", action="store_true", help="将问题交给配置的模型选择查询工具")
    args = parser.parse_args()
    db = pc.database()
    if args.question:
        print(answer(args.question, db, args.model))
        return
    print("栖页问答    输入问题，按回车查询。直接回车退出。")
    print("今天专注了多久？  奶蛙心情怎么样？  还有几件待办？  电脑忙吗？")
    while question := input("› ").strip():
        print(answer(question, db, args.model))


if __name__ == "__main__":
    main()
