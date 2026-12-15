"""Interpret a model plan locally. Only confirmed, typed commands reach USB."""
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
import json
import os
from urllib.request import Request, urlopen

BEIJING = timezone(timedelta(hours=8))
DEEPSEEK = "https://api.deepseek.com"
DEFAULT_MODEL = "deepseek-flash"


@dataclass(repr=False)
class Model:
    key: str
    base: str = DEEPSEEK
    name: str = DEFAULT_MODEL

    @classmethod
    def configured(cls):
        key = os.getenv("QIYE_LLM_API_KEY")
        if key and os.getenv("QIYE_LLM_BASE_URL") and os.getenv("QIYE_LLM_MODEL"):
            return cls(key, os.environ["QIYE_LLM_BASE_URL"], os.environ["QIYE_LLM_MODEL"])
        if os.getenv("DEEPSEEK_API_KEY"):
            return cls(os.environ["DEEPSEEK_API_KEY"])

    def plan(self, question, reads):
        now = datetime.now(BEIJING).strftime("%Y-%m-%d %H:%M %a")
        choices = {k: v[0] for k, v in reads.items()}
        choices.update(add_task="新增待办，也可附带一个提醒，提醒本身即待办，勿重复创建",
                       start_focus="开始独立专注", pause_focus="暂停专注", resume_focus="继续专注")
        prompt = (
            f"你是栖页桌面助手。北京时间 {now}。只调用一次 desk_plan，把用户本次明确要求的步骤按原顺序放入 steps。"
            "查询、假设、举例、否定、引用、询问用法不做写入。不支持的操作不能替换成别的操作。"
            "只有新增待办需要 title，保留原意，去掉指令和提醒时间。minutes 是专注时长或待办预计分钟，默认25。"
            "相对提醒用 delay_minutes，绝对提醒用北京时间 remind_at，格式 YYYY-MM-DD HH:MM。"
            "没有要求提醒时省略时间。时间含糊、已过或缺少标题时不要猜测，返回空 steps 和简短 clarification。"
            "只填需要的参数。查询的结果由本机提供。没有可执行步骤也返回空列表。工具说明：" +
            json.dumps(choices, ensure_ascii=False))
        fields = {
            "name": {"type": "string", "enum": list(choices)},
            "title": {"type": "string"},
            "minutes": {"type": "integer", "minimum": 1, "maximum": 120},
            "delay_minutes": {"type": "integer", "minimum": 1},
            "remind_at": {"type": "string"},
        }
        params = {"type": "object", "required": ["steps"], "properties": {
            "steps": {"type": "array", "items": {"type": "object", "properties": fields, "required": ["name"]}},
            "clarification": {"type": "string", "description": "仅在需要补充信息时填写问题"}}}
        payload = {"model": self.name, "messages": [
            {"role": "system", "content": prompt}, {"role": "user", "content": question}],
            "tools": [{"type": "function", "function": {"name": "desk_plan",
                       "description": "返回待本机核对的查询和操作列表", "parameters": params}}]}
        base = self.base.rstrip("/")
        if base in (DEEPSEEK, DEEPSEEK + "/v1"):
            payload["thinking"] = {"type": "disabled"}
        request = Request(base + "/chat/completions", json.dumps(payload).encode(),
                          {"Content-Type": "application/json", "Authorization": "Bearer " + self.key})
        with urlopen(request, timeout=25) as response:
            choice = json.load(response)["choices"][0]
        calls = choice["message"].get("tool_calls") or []
        if not calls:
            return [], "未生成操作，请写明任务名称、时间或专注时长。"
        if len(calls) != 1 or calls[0]["function"]["name"] != "desk_plan" or choice.get("finish_reason") == "length":
            raise ValueError("Incomplete plan")
        plan = json.loads(calls[0]["function"]["arguments"])
        steps = plan["steps"]
        if not isinstance(steps, list) or any(step["name"] not in choices for step in steps):
            raise ValueError("Unknown action")
        return steps, plan.get("clarification") or ""


@dataclass(frozen=True)
class Action:
    label: str
    payload: str


def prepare(step, now):
    name = step["name"]
    if name in ("pause_focus", "resume_focus"):
        return Action("暂停专注", "P|0|0|") if name == "pause_focus" else Action("继续专注", "R|0|0|")
    minutes = step.get("minutes", 25)
    if type(minutes) is not int or not 1 <= minutes <= 120:
        raise ValueError("专注时长应为 1 至 120 分钟。")
    if name == "start_focus":
        return Action(f"开始 {minutes} 分钟自由专注", f"F|{minutes}|0|")
    if name != "add_task":
        raise ValueError("不支持这项操作。")
    title = step.get("title")
    if not isinstance(title, str) or not title.strip() or not title.isprintable() or len(title.encode()) > 95:
        raise ValueError("请提供简短的单行待办标题，最多 31 个汉字。")
    title = title.strip()
    label = f"新增待办「{title}」 · 预计 {minutes} 分钟"
    delay, stamp = step.get("delay_minutes"), step.get("remind_at")
    due = 0
    if delay is not None or stamp:
        if delay is not None:
            if stamp or type(delay) is not int or delay <= 0:
                raise ValueError("请只指定一个有效的提醒时间。")
            due = int(now.timestamp()) + delay * 60
        else:
            try:
                due = int(datetime.strptime(stamp, "%Y-%m-%d %H:%M").replace(tzinfo=BEIJING).timestamp())
            except (ValueError, TypeError):
                raise ValueError("请明确提醒的日期和时间。") from None
        if not now.timestamp() < due < 4102444800:
            raise ValueError("请指定未来的提醒时间。")
        label += datetime.fromtimestamp(due, BEIJING).strftime(" · %Y-%m-%d %H:%M:%S 提醒")
    return Action(label, f"A|{minutes}|{due}|{title.encode().hex()}")


ERRORS = {
    "active": "已有一轮专注，未覆盖原计时",
    "not_running": "没有进行中的专注", "not_paused": "没有暂停的专注",
    "busy": "请先结束屏幕上的编辑、提醒或校准", "time": "提醒时间已过或设备尚未校时",
    "full": "设备的 8 个任务位已满", "storage": "设备保存失败",
    "timeout": "未收到回执，请先查看屏幕，避免重复操作",
}
