"""Interpret a model plan locally. Only confirmed, typed commands reach USB."""
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from functools import lru_cache
import json
import os
from pathlib import Path
import re
from typing import Literal
from urllib.request import Request, urlopen

BEIJING = timezone(timedelta(hours=8))
DEEPSEEK = "https://api.deepseek.com"
DEFAULT_MODEL = "deepseek-flash"
WRITE_TOOLS = ("add_task", "start_focus", "pause_focus", "resume_focus")


@dataclass(frozen=True)
class Reply:
    kind: Literal["reply", "clarification", "query", "plan"]
    text: str
    actions: tuple["Action", ...] = ()
    speech: str = ""

    def __str__(self):
        return self.text


@lru_cache(maxsize=1)
def persona_prompt():
    """Single source of truth for the spoken companion voice."""
    folder = Path(__file__).resolve().parent.parent / "modules/persona"
    parts = []
    for name in ("system_prompt_lite.md", "reply_style_zh.md"):
        try:
            text = (folder / name).read_text(encoding="utf-8").strip()
        except OSError:
            continue
        if text:
            parts.append(text)
    return "\n\n".join(parts)


def conversational_text(text):
    """Model prose is never an execution receipt or a wire command."""
    if not isinstance(text, str) or re.search(
            r"[\x00-\x08]|@Q[AV]|已.{0,12}(完成|执行|记住|记下|设置|创建|添加|保存|暂停|开始|恢复|安排|取消)|"
            r"(完成|执行|设置|创建|添加|保存|操作)成功|(?:帮你|为你|替你).{0,12}(好了|了)|"
            r"(?:记住|记下|设置好|安排好|保存好)了|搞定|办妥|安排上了", text):
        return "没有可核实的执行回执，未确认任何操作成功。"
    return text.strip()[:1200]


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
        if os.getenv("DASHSCOPE_API_KEY"):
            return cls(
                os.environ["DASHSCOPE_API_KEY"],
                "https://dashscope.aliyuncs.com/compatible-mode/v1",
                os.getenv("QIYE_BAILIAN_CHAT_MODEL") or "qwen-plus",
            )

    def plan(self, question, reads, context=None):
        now = datetime.now(BEIJING).strftime("%Y-%m-%d %H:%M %a")
        context = dict(context or {})
        history = context.pop("history", [])
        chat_only = reads is None
        choices = {k: v[0] for k, v in (reads or {}).items()}
        choices.update(add_task="新增待办，也可附带一个提醒，提醒本身即待办，勿重复创建",
                       start_focus="开始独立专注", pause_focus="暂停专注", resume_focus="继续专注")
        identity = persona_prompt() + "\n\n" + (
            "栖页是陪伴式桌面助手。3.5寸彩色触摸屏支持语音记录想法、便签转任务和电脑工作台，"
            "4.2寸黑白反射屏用实体按键操作，提供常显提醒和专注计时。")
        prompt = (
            identity +
            "介绍产品、撰写开场白、给出表达建议属于普通问答，返回 kind=reply、steps=[]，在 text 中直接给出文案。"
            "只有用户要求查询具体记录或当前状态时才读取设备数据。"
            f"当前北京时间 {now}。你只调用一次 desk_plan；屏幕会显示完整答案，语音只播报主要结论。"
            "把用户本次明确要求的步骤按原顺序放入 steps，由屏幕统一确认后执行。"
            "查询、假设、举例、否定、引用、询问用法不做写入。不支持的操作不能替换成别的操作。"
            "只有新增待办需要 title，保留原意，去掉指令和提醒时间。minutes 是专注时长或待办预计分钟，默认25。"
            "相对提醒用 delay_minutes，绝对提醒用北京时间 remind_at，格式 YYYY-MM-DD HH:MM。"
            "没有要求提醒时省略时间。时间含糊、已过或缺少标题时不要猜测，不要编造时间或标题。"
            "同一句有多个操作时，steps 按原顺序列出全部步骤，缺信息的步骤只填已知字段；电脑只追问缺项并保留其余步骤。"
            "提醒只作用于被提醒的那一项，不要向同句的普通待办追问时间。"
            "只填需要的参数。查询的结果由本机提供。没有可执行步骤也返回空列表。工具说明：" +
            json.dumps(choices, ensure_ascii=False) +
            "返回 kind：reply 普通交谈/知识/操作方法，clarification 补问，query 纯查询，plan 待确认写操作。"
            "普通回复写 text，按奶蛙口吻直接说给用户听；知识问题先用不超过30字的一句完整结论回答，再展开解释。"
            "不要声称已完成、已记住或已执行，不得编造设备事实。"
            "缺信息时返回 kind=clarification，draft 复制 steps 中待补的那一步，missing_slots 列出 title/reminder_time/minutes，并写简短 text。"
            "提醒缺时间只问时间。补充信息时只返回补齐后的目标步骤，电脑会按原顺序合并其余步骤。"
            "只用同题上下文，不要恢复已经取消的草稿。有限上下文：" +
            json.dumps(context or {"topics": [], "subject": "", "draft": None}, ensure_ascii=False))
        if context.get("preview"):
            prompt += (
                "preview 是上一轮未执行的预览。用户修改时间或补充时间时，返回 kind=revise、steps=[]，"
                "revision 只包含目标序号 index（从1开始）和要改的字段。预计时长或改成四十分钟用 minutes，"
                "几分钟后提醒用 delay_minutes，具体时刻用 remind_at，去掉提醒用 clear_reminder=true。"
                "多个目标不明确或只说改时间时返回 kind=clarification、steps=[]，用 text 追问改哪项、预计时长还是提醒时间。"
                "用户改为问其他问题时放弃预览。不可重放旧操作，不得把修改当成新建。")
        fields = {
            "name": {"type": "string", "enum": list(choices)},
            "title": {"type": "string"},
            "minutes": {"type": "integer", "minimum": 1, "maximum": 120},
            "delay_minutes": {"type": "integer", "minimum": 1},
            "remind_at": {"type": "string"},
        }
        params = {"type": "object", "required": ["steps"], "properties": {
            "steps": {"type": "array", "items": {"type": "object", "properties": fields, "required": ["name"]}},
            "kind": {"type": "string", "enum": ["reply", "clarification", "query", "plan"]},
            "text": {"type": "string"},
            "clarification": {"type": "string", "description": "兼容旧响应；优先使用 text"},
            "missing_slots": {"type": "array", "items": {"type": "string", "enum": ["title", "reminder_time", "minutes"]}},
            "draft": {"type": "object", "properties": fields, "required": ["name"]}}}
        if context.get("preview"):
            params["properties"]["kind"]["enum"].append("revise")
            params["properties"]["revision"] = {"type":"object","properties":{
                "index":{"type":"integer"}, "clear_reminder":{"type":"boolean"},
                **{k:fields[k] for k in ("minutes","delay_minutes","remind_at")}}}
        payload = {"model": self.name, "messages": [
            {"role": "system", "content": prompt}, *history, {"role": "user", "content": question}],
            "tools": [{"type": "function", "function": {"name": "desk_plan",
                       "description": "返回待本机核对的查询和操作列表", "parameters": params}}]}
        base = self.base.rstrip("/")
        if base in (DEEPSEEK, DEEPSEEK + "/v1"):
            payload["thinking"] = {"type": "disabled"}
        elif base == "https://dashscope.aliyuncs.com/compatible-mode/v1":
            payload["enable_thinking"] = False
            # Qwen can return text and structured operations in one JSON object.
            # No forced function call on a normal conversation.
            payload.pop("tools")
            payload["response_format"] = {"type":"json_object"}
            payload["temperature"] = 0.1
            payload["messages"][0]["content"] = prompt.replace("你只调用一次 desk_plan；", "") + (
                "历史仅用于理解指代，不是执行依据。只处理最后一个用户请求。"
                "问候、闲聊、知识问答用 reply，text 直接回答，steps 为空，勿主动汇报设备状态。"
                "只有明确要求创建或控制才用 plan。信息不足时 clarification 必须附 draft 和 missing_slots。"
                "只输出一个 JSON 对象，符合以下 JSON Schema：" + json.dumps(params,ensure_ascii=False) +
                '。普通回答格式为 {"kind":"reply","text":"回答内容","steps":[]}，禁止直接输出数组。')
            if context.get("preview"):
                payload["messages"][0]["content"] = (
                    identity + f"当前北京时间 {now}。用户正在确认下列未执行计划，序号从1开始："
                    + json.dumps(context["preview"], ensure_ascii=False) +
                    "。本轮只处理确认前的修改，不允许创建新任务。仅一项时自动选中第1项。"
                    '只返回 JSON 对象。修改时格式 {"kind":"revise","revision":{"index":1,"minutes":30}}。'
                    "revision 只返回用户要求更改的字段，保留其余字段由程序处理。"
                    "一段时长用 minutes。相对提醒用 delay_minutes，具体提醒用 remind_at（YYYY-MM-DD HH:MM），"
                    "删除提醒用 clear_reminder=true。只说改时间或目标不明时用 clarification 追问，"
                    '格式 {"kind":"clarification","text":"问题"}。普通问答用 {"kind":"reply","text":"回答"}。')
        if chat_only:
            payload.pop("tools", None)
            payload.pop("response_format", None)
            payload["messages"][0]["content"] = (
                identity + "直接回答用户当下的问题。问候就简短回应，不主动汇报设备状态。"
                "本轮没有设备数据，不能声称已查询或执行操作。"
                + "上个话题：" + (context or {}).get("subject", ""))
        request = Request(base + "/chat/completions", json.dumps(payload).encode(),
                          {"Content-Type": "application/json", "Authorization": "Bearer " + self.key})
        with urlopen(request, timeout=25) as response:
            choice = json.load(response)["choices"][0]
        calls = choice["message"].get("tool_calls") or []
        if choice.get("finish_reason") == "length":
            raise ValueError("Incomplete plan")
        if calls:
            if len(calls) != 1 or calls[0]["function"]["name"] != "desk_plan":
                raise ValueError("Unexpected tool")
            plan = json.loads(calls[0]["function"]["arguments"])
        elif "response_format" in payload:
            plan = json.loads(choice["message"]["content"])
            if isinstance(plan, list) and len(plan) == 1:
                plan = plan[0]
            if not isinstance(plan, dict):
                raise ValueError("Expected a plan object")
        else:
            text = choice["message"].get("content") if chat_only else None
            return {"kind":"reply","text":text or "未收到完整回复，请再说一次。","steps":[]}
        if plan.get("kind") in ("reply", "clarification", "revise"):
            plan.setdefault("steps", [])
        steps = plan["steps"]
        if not isinstance(steps, list) or len(steps) > 16 or any(step["name"] not in choices for step in steps):
            raise ValueError("Unknown action")
        # Old desk_plan responses remain valid for CLI and the USB simulator.
        plan.setdefault("kind", "clarification" if plan.get("clarification") else
                        "plan" if any(s["name"] in WRITE_TOOLS for s in steps) else "query" if steps else "reply")
        if plan["kind"] == "revise" and context.get("preview") and not steps:
            return plan
        if plan["kind"] not in ("reply", "clarification", "query", "plan"):
            raise ValueError("Unknown reply kind")
        plan.setdefault("text", plan.get("clarification") or "")
        return plan


@dataclass(frozen=True)
class Action:
    label: str
    payload: str
    preview: str = ""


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
    preview = f"新增待办  {title}"
    delay, stamp = step.get("delay_minutes"), step.get("remind_at")
    due = 0
    if delay is not None or stamp:
        if delay is not None:
            if stamp or type(delay) is not int or delay <= 0:
                raise ValueError("请只指定一个有效的提醒时间。")
            due = int(now.timestamp()) + delay * 60
        else:
            try:
                due = int(datetime.strptime(stamp, "%Y-%m-%d %H:%M:%S" if isinstance(stamp,str) and len(stamp)==19 else "%Y-%m-%d %H:%M").replace(tzinfo=BEIJING).timestamp())
            except (ValueError, TypeError):
                raise ValueError("请明确提醒的日期和时间。") from None
        if not now.timestamp() < due < 4102444800:
            raise ValueError("请指定未来的提醒时间。")
        when = datetime.fromtimestamp(due, BEIJING)
        label += when.strftime(" · %Y-%m-%d %H:%M:%S 提醒")
        date = when.strftime("%m/%d" if when.year == now.year else "%Y/%m/%d")
        preview += f"\n    {date} {when:%H:%M} 提醒"
    preview += f" · 预计 {minutes} 分钟"
    return Action(label, f"A|{minutes}|{due}|{title.encode().hex()}", preview)


ERRORS = {
    "active": "已有一轮专注，未覆盖原计时",
    "not_running": "没有进行中的专注", "not_paused": "没有暂停的专注",
    "busy": "请先结束屏幕上的编辑、提醒或校准", "time": "提醒时间已过或设备尚未校时",
    "full": "设备的 8 个任务位已满", "storage": "设备保存失败",
    "timeout": "未收到回执，请先查看屏幕，避免重复操作",
}
