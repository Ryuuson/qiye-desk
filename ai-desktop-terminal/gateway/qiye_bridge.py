"""HTTP bridge between the 4.2 inch LAN gateway and Qiye Home's qiye_agent.

The gateway keeps its existing ASR / TTS / search / weather responsibilities.
Chat requests are routed through the same qiye_agent.Session used by Qiye Home
(3.5 inch USB path), but device facts come from the HTTP request body and an
operation plan is confirmed on the device screen instead of the USB queue.
"""

from __future__ import annotations

import json
import bailian
from datetime import datetime, timedelta
import os
import re
import secrets
import sys
import threading
import time
from pathlib import Path
from typing import Any, Callable

MAX_PLAN_ACTIONS = 4
CONFIRM_TIMEOUT_SECONDS = 60
CONTEXT_IDLE_SECONDS = 600


def _find_qiye_module_dir() -> Path | None:
    candidates: list[Path] = []
    configured = os.environ.get("QIYE_AGENT_DIR", "").strip()
    if configured:
        candidates.append(Path(configured))
    here = Path(__file__).resolve()
    # In this repository: <root>/ai-desktop-terminal/gateway/qiye_bridge.py
    # and <root>/firmware/qiye_agent.py.
    candidates.append(here.parents[2] / "firmware")
    candidates.append(here.parent / "firmware")
    for candidate in candidates:
        if (candidate / "qiye_agent.py").is_file():
            return candidate
    return None


QIYE_DIR = _find_qiye_module_dir()
QIYE_IMPORT_ERROR = ""
if QIYE_DIR is not None:
    if str(QIYE_DIR) not in sys.path:
        sys.path.insert(0, str(QIYE_DIR))
    try:
        import agent_actions  # type: ignore
        import qiye_agent as qiye  # type: ignore
    except Exception as exc:  # pragma: no cover - reported through /health
        agent_actions = None
        qiye = None
        QIYE_IMPORT_ERROR = str(exc)
else:
    agent_actions = None
    qiye = None
    QIYE_IMPORT_ERROR = "未找到 firmware/qiye_agent.py，请设置 QIYE_AGENT_DIR"


def qiye_available() -> bool:
    return qiye is not None and agent_actions is not None


# ---------------------------------------------------------------------------
# Spoken summary helpers (same policy as the 3.5 inch voice companion)
# ---------------------------------------------------------------------------

def speakable(text: str) -> str:
    text = re.sub(r"```.*?```", "", text, flags=re.S)
    text = re.sub(r"!\[[^\]]*\]\([^)]*\)", "", text)
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    text = re.sub(r"[*_`~#>]", "", text)
    text = re.sub(r"HTTP\s*\d+|Traceback|Exception|错误码|API\s*Key", "刚才没连上", text, flags=re.I)
    return re.sub(r"\s+", " ", text).strip()


def spoken_summary(answer: str, limit: int = 48) -> str:
    text = str(answer or "").replace("「", "[").replace("」", "]")
    spoken = speakable(text.splitlines()[0] if text else "") or "请重新说一次。"
    if len(spoken) > 32:
        spoken = re.split("[。！？；]", spoken)[0]
        if len(spoken) > 32:
            lead = re.split("[，：]", spoken)[0]
            spoken = lead + "，详情请看屏幕。" if 6 <= len(lead) <= 23 else "结果已显示在屏幕上。"
    if len(spoken) > limit:
        spoken = spoken[:limit]
    return spoken


# ---------------------------------------------------------------------------
# Model adapter: reuse agent_actions.Model with the gateway's provider config
# ---------------------------------------------------------------------------

def default_model_factory():
    """Return a plan-capable model or None, using existing gateway credentials."""
    if not qiye_available():
        return None
    if bailian.key():
        return agent_actions.Model(bailian.key(), bailian.BASE, bailian.chat_model())
    key = os.environ.get("QIYE_LLM_API_KEY", "").strip()
    base = os.environ.get("QIYE_LLM_BASE_URL", "").strip()
    name = os.environ.get("QIYE_LLM_MODEL", "").strip()
    if key and base and name:
        return agent_actions.Model(key, base, name)
    key = (os.environ.get("AI_API_KEY", "") or os.environ.get("SILICONFLOW_API_KEY", "")).strip()
    if not key:
        return None
    base = os.environ.get("AI_API_BASE", "https://api.siliconflow.cn/v1").strip().rstrip("/")
    name = (os.environ.get("QIYE_CHAT_MODEL", "").strip()
            or os.environ.get("AI_CHAT_MODEL", "Qwen/Qwen2.5-7B-Instruct").strip())
    return agent_actions.Model(key, base, name)


# ---------------------------------------------------------------------------
# Device context adapter
# ---------------------------------------------------------------------------

class _EmptyCursor:
    rowcount = 0

    def fetchone(self):
        return None

    def fetchall(self):
        return []


class DeviceDB:
    """Minimal qiye_agent database stand-in backed by the HTTP device snapshot."""

    def __init__(self, summary: dict[str, Any]):
        self._summary = summary

    def latest_summary(self, after: int = 0) -> dict[str, Any]:
        return dict(self._summary)

    def execute(self, *args, **kwargs):
        # Read-only local tools must never fail on the missing SQLite tables.
        return _EmptyCursor()

    def commit(self):
        return None


def build_device_summary(payload: dict[str, Any]) -> dict[str, Any]:
    focus = payload.get("focus")
    if not isinstance(focus, dict):
        focus = {}
    tasks = payload.get("tasks")
    if not isinstance(tasks, dict):
        tasks = {}
    week_raw = focus.get("week")
    week: list[int] | None = None
    if isinstance(week_raw, list) and len(week_raw) == 7:
        try:
            week = [max(0, int(value)) for value in week_raw]
        except (TypeError, ValueError):
            week = None

    def as_int(value: Any, default: int = 0) -> int:
        try:
            return int(value)
        except (TypeError, ValueError):
            return default

    today = as_int(focus.get("today"), week[-1] if week else 0)
    data: dict[str, Any] = {
        "day": as_int(focus.get("day"), 0),
        "today": max(0, today),
        "timer": as_int(focus.get("timer"), 0),
        "remaining": max(0, as_int(focus.get("remaining"), 0)),
        "pending": max(0, as_int(tasks.get("pending"), 0)),
        # The 4.2 firmware saves tasks / starts focus locally after screen confirmation.
        "actions": True,
    }
    if week is not None:
        data["week"] = week
    return data


def device_context_lines(payload: dict[str, Any]) -> list[str]:
    """Short factual lines appended to the general chat model context."""
    lines: list[str] = []
    focus = payload.get("focus")
    if isinstance(focus, dict):
        try:
            today = int(focus.get("today", 0))
            week = focus.get("week") if isinstance(focus.get("week"), list) else []
            timer = int(focus.get("timer", 0))
            remaining = int(focus.get("remaining", 0))
            parts = [f"今天已记录专注 {today // 60} 分钟"]
            if timer == 1:
                parts.append(f"本轮专注进行中，还剩 {remaining // 60} 分钟")
            elif timer == 2:
                parts.append(f"本轮专注已暂停，还剩 {remaining // 60} 分钟")
            if len(week) == 7:
                parts.append("近七天每日专注秒数（从早到晚）：" + "、".join(str(int(v)) for v in week))
            lines.append("设备专注记录：" + "；".join(parts) + "。")
        except (TypeError, ValueError):
            pass
    tasks = payload.get("tasks")
    if isinstance(tasks, dict):
        try:
            lines.append(f"设备本地待办：{max(0, int(tasks.get('pending', 0)))} 件。")
        except (TypeError, ValueError):
            pass
    return lines


# ---------------------------------------------------------------------------
# Reply / action serialization
# ---------------------------------------------------------------------------

# The 4.2 board owns these records. Never let a model invent a slot or revision.
def _number(s):
    if s.isdecimal():
        return int(s)
    digits = "零一二三四五六七八九"
    s = s.replace("两", "二")
    if s in ("零","〇"):
        return 0
    if not s or not re.fullmatch("[零一二三四五六七八九]?十[一二三四五六七八九]?|[一二三四五六七八九]",s):
        raise ValueError("数字格式无效")
    if "十" in s:
        a, b = s.split("十", 1)
        return (digits.index(a) if a else 1)*10 + (digits.index(b) if b else 0)
    return digits.index(s)


def _reminder_time(value, now):
    if value in ("取消", "无", "不提醒"):
        return 0
    n = r"[0-9一二两三四五六七八九十零]{1,3}"
    delay = re.fullmatch(f"({n}|半)(?:个)?(分钟|小时)后", value)
    if delay:
        qty, unit = delay.groups()
        seconds = (0.5 if qty == "半" else _number(qty)) * (3600 if unit == "小时" else 60)
        if seconds > 0:
            return int(now.timestamp() + seconds)
    m = re.fullmatch(fr"(今天|明天|后天)?(上午|早上|中午|下午|晚上)?({n})(?:点|:|：)(半|{n})?(?:分|钟)?", value)
    if m:
        day, period, hour, minute = m.groups()
        h = _number(hour)
        if period in ("下午", "晚上", "中午") and 1 <= h < 12:
            h += 12
        minute = 30 if minute == "半" else _number(minute or "0")
        when = now.replace(hour=h, minute=minute, second=0, microsecond=0)
        when += timedelta(days={None: 0, "今天": 0, "明天": 1, "后天": 2}[day])
        if when > now:
            return int(when.timestamp())
    raise ValueError("请指定未来时间")


def _desk_request(text, payload):
    tasks = payload.get("tasks")
    if not isinstance(tasks, dict) or not isinstance(tasks.get("items"), list):
        return
    items = tasks["items"]
    if len(items) > 8 or any(not isinstance(t, dict) or not isinstance(t.get("title"), str)
                             or not all(type(t.get(k)) is int for k in ("slot","revision","minutes","due"))
                             for t in items):
        return
    q = re.sub(r"^(?:请)?(?:帮我|给我)?", "", text.strip(" 。！？!?"))
    q = re.sub(r'[「」“”"]', "", q)
    if re.search(r"然后|并且|接着|再帮我",q):
        return  # Preserve the shared agent's multi-action path.
    now = datetime.now(agent_actions.BEIJING)
    clock = payload.get("time")
    if isinstance(clock, dict) and clock.get("has_time"):
        try:
            now = datetime(*(int(clock[key]) for key in ("year","month","day","hour","minute","second")),
                           tzinfo=now.tzinfo)
        except (KeyError,TypeError,ValueError):
            pass

    # An explicit, single named task must not be reduced to a count query.
    # Leave compound instructions, reminder times and drafts to the shared agent.
    add = re.fullmatch(
        r"(?:新建|创建|添加|新增)(?:一项|一个|一条|个)?(?:待办|任务)(?:事项)?"
        r"[，,：: ]*(?:名字叫|名为|叫)?([^，,。；;！？?]+?)"
        r"(?:[，, ]*(?:预计|用时|时长)([0-9一二两三四五六七八九十]+)分钟)?", q)
    if add and not re.search(r"提醒|然后|并且|再加|专注|分钟|小时|明天|几点|不要|取消|怎么|能否|是否",add[1]):
        try:
            step = {"name":"add_task","title":add[1].strip(),"minutes":_number(add[2]) if add[2] else 25}
            return agent_actions.prepare(step,now)
        except ValueError as exc:
            return str(exc)

    def stamp(t):
        return datetime.fromtimestamp(t["due"], now.tzinfo)

    def description(t):
        due = stamp(t).strftime("%m/%d %H:%M") if t["due"] else "无提醒"
        if t.get("notified"):
            due += " 已提醒"
        return f'{items.index(t)+1}. {t["title"]} · {t["minutes"]}分钟 · {due}'

    if re.fullmatch(r"(?:我|我的)?(?:这轮|本轮|当前|现在)?专注(?:计时)?(?:还剩|剩余|还有)(?:多少时间|多久|几分钟|多少分钟)(?:了|啊)?", q):
        f = payload.get("focus", {})
        if f.get("timer") not in (1, 2):
            return "当前没有进行中的专注。"
        return ("专注已暂停，" if f["timer"]==2 else "本轮专注") + "还剩" + qiye.spoken_duration(f["remaining"]) + "。"

    if (re.search(r"待办|任务|提醒", q) and re.search(r"哪些|有什么|什么任务|什么提醒|几点|什么时候|下一|清单|列表|查一下|查看|列出|还有几|多少[个项件]|告诉我|读一下|今天的|明天的|有什么|有啥|还有什么", q)
            and not re.search(r"新增|添加|提醒我|改成|改到|标记|创建|新建|帮我记|取消|完成|关闭|改名|修改|改为|开始|设为", q)):
        reminders = "提醒" in q
        rows = items
        if reminders:
            rows = [t for t in items if t["due"] and not t.get("notified")]
            rows.sort(key=lambda t:t["due"])
        if "今天" in q or "明天" in q:
            day = now.date()+timedelta(days=int("明天" in q))
            rows = [t for t in rows if (t["due"] and stamp(t).date()==day) or
                    (not t["due"] and not reminders and "今天" in q)]
        named = [t for t in rows if t["title"] in q]
        if named:
            rows = named
        elif re.search("几点|什么时候", q) and not re.search("下|今天|明天|我|^提醒",q):
            return "没有匹配的提醒，请先问有哪些提醒。"
        if not rows:
            return "没有符合条件的提醒。" if reminders else "没有符合条件的待办。"
        if "下一" in q:
            rows = rows[:1]
        return "\n".join(description(t) for t in rows)

    q = re.sub(r"^(?:把|将)", "", q).strip()
    op, value = "", ""
    for pattern, kind in [
        (r"(?:完成|勾掉|标记完成)(.+)", "complete"),
        (r"(.+?)(?:标记为已?完成|标为已?完成|完成了|做完了|已完成)", "complete"),
        (r"(?:取消|关闭)(.+?)的?提醒", "clear"),
        (r"(.+?)(?:改到|推迟到)(.+)", "due_short"),
        (r"(.+?)的?提醒(?:时间)?(?:改到|改成|调到|设为|推迟到)(.+)", "due"),
        (r"(.+?)的?(?:预计)?时长(?:改为|改成|设为)(.+?)分钟", "duration"),
        (r"(.+?)(?:改名为|改名叫|重命名为|改成|改为)(.+)", "rename"),
        (r"(?:为|针对)(.+?)(?:开始|开启)专注(?:(.+?)分钟)?", "focus"),
        (r"(?:开始|开启)(.+?)的专注", "focus"),
    ]:
        m = re.fullmatch(pattern, q)
        if m:
            op, target = kind, m[1].strip()
            value = (m[2] or "").strip() if m.lastindex==2 else ""
            break
    if not op:
        return
    if op=="focus" and re.fullmatch(r"[0-9一二两三四五六七八九十百半]+(?:分钟|小时)",target):
        return
    if op=="due_short":
        target = re.sub(r"的?提醒(?:时间)?$","",target)
        op = "due"
    ordinal = re.fullmatch(r"第([一二两三四五六七八1-8])(?:个|项|条)?(?:任务|待办)?",target)
    if ordinal:
        i = _number(ordinal[1])-1
        matches = items[i:i+1]
    else:
        matches = [t for t in items if target==t["title"]]
        if not matches:
            target = re.sub(r"^(任务|待办)|(?:这个)?(?:任务|待办)$","",target).strip()
            matches = [t for t in items if target and target in t["title"]]
    if len(matches)!=1:
        if matches:
            return "有多个匹配，请用任务序号重新说。\n" + "\n".join(description(t) for t in matches)
        return "没找到对应的待办，请先问我有哪些任务。"
    t = matches[0]
    change = {k:t[k] for k in ("slot","revision","title","minutes","due")}
    change["name"] = {"complete":"complete_task","focus":"task_focus"}.get(op,"edit_task")
    try:
        if op in ("due","clear"):
            change["due"] = 0 if op=="clear" else _reminder_time(value,now)
        elif op=="rename":
            if not value or not value.isprintable() or len(value.encode())>95:
                return "新名称请用不超过 31 个汉字的单行文字。"
            change["title"] = value
        elif op=="duration" or (op=="focus" and value):
            change["minutes"] = _number(value)
            if not 1 <= change["minutes"] <= 120:
                return "请指定 1 到 120 分钟。"
    except ValueError:
        return "请说清新的时间，例如把交报告的提醒改到明天下午三点。" if op=="due" else "请说清时长，例如25分钟。"
    verb = {"complete":"完成","focus":"专注","clear":"取消提醒","due":"修改提醒","rename":"改名","duration":"修改时长"}[op]
    label = f'{verb} · 第{items.index(t)+1}项 {t["title"]}'
    return agent_actions.Action(label, "T|"+json.dumps(change,ensure_ascii=False), label)


def serialize_action(action: Any) -> dict[str, Any]:
    parts = str(action.payload or "").split("|")
    op = parts[0]
    item: dict[str, Any] = {
        "label": action.label,
        "preview": action.preview,
        "payload": action.payload,
    }
    if op == "T":
        return dict(label=action.label, preview=action.preview,
                    **json.loads(action.payload[2:]))
    if op == "A" and len(parts) >= 4:
        title = ""
        try:
            title = bytes.fromhex(parts[3]).decode("utf-8")
        except (ValueError, UnicodeDecodeError):
            title = action.preview
        item.update(name="add_task", title=title,
                    minutes=int(parts[1] or 0), due=int(parts[2] or 0))
    elif op == "F" and len(parts) >= 2:
        item.update(name="start_focus", title="", minutes=int(parts[1] or 0), due=0)
    elif op == "P":
        item.update(name="pause_focus", title="", minutes=0, due=0)
    elif op == "R":
        item.update(name="resume_focus", title="", minutes=0, due=0)
    else:
        raise ValueError(f"不支持的操作载荷: {action.payload!r}")
    return item


CANCEL_PHRASES = ("取消", "算了", "退出", "不做了", "取消计划")
ROUTE_TO_CHAT_TOOLS = {
    "get_weather", "get_pc_status", "get_job_status", "get_briefing", "get_pet_status",
}
ACTION_HINT = re.compile(
    r"提醒我|提醒一下|帮我|记一下|记下|新增|添加|加个|加一个|新建|开始|暂停|继续|恢复|取消|退出|设置|创建|删除|改名|改到|定个|订个|设个|设一个|定一下"
)
WEATHER_HINT = re.compile(r"天气|气温|温度|下雨|降雨|下雪|降雪|带伞|预报|风力|风向|多少度|冷吗|热吗|穿衣|穿什么")


class ChatFallback(Exception):
    """Raised by the fallback callback when the general chat provider fails."""

    def __init__(self, status: int, body: bytes):
        super().__init__(f"chat fallback HTTP {status}")
        self.status = status
        self.body = body


class _Entry:
    def __init__(self, clock, confirm_timeout: float):
        self.lock = threading.RLock()
        self.session = qiye.Session(confirm_timeout=confirm_timeout, clock=clock)
        self.history: list[dict[str, str]] = []
        self.last_used = time.monotonic()


class QiyeBridge:
    """One Qiye Session per gateway session id, with HTTP receipt/cancel."""

    def __init__(self, model_factory: Callable[[], Any] | None = None,
                 confirm_timeout: float = CONFIRM_TIMEOUT_SECONDS, clock: Callable[[], float] | None = None):
        self._entries: dict[str, _Entry] = {}
        self._map_lock = threading.Lock()
        self.model_factory = model_factory or default_model_factory
        self.confirm_timeout = confirm_timeout
        self.clock = clock or time.monotonic

    def _entry(self, session_id: str) -> _Entry:
        if not qiye_available():
            raise RuntimeError(QIYE_IMPORT_ERROR or "qiye_agent 不可用")
        now = time.monotonic()
        with self._map_lock:
            # Drop long-idle sessions; never keep stale pending plans around.
            for key in [k for k, e in self._entries.items() if now - e.last_used > CONTEXT_IDLE_SECONDS]:
                old = self._entries.pop(key)
                old.session.cancel("idle")
            entry = self._entries.get(session_id)
            if entry is None:
                if len(self._entries) >= 8:
                    oldest = min(self._entries, key=lambda k: self._entries[k].last_used)
                    self._entries.pop(oldest).session.cancel("evicted")
                entry = _Entry(self.clock, self.confirm_timeout)
                self._entries[session_id] = entry
            entry.last_used = now
            return entry

    @staticmethod
    def _session_id(payload: dict[str, Any]) -> str:
        value = payload.get("session_id")
        if isinstance(value, str) and value.strip():
            return value.strip()[:64]
        return "default"

    def _format_reply(self, reply: Any, session: Any) -> dict[str, Any]:
        kind = "reply"
        if reply.kind == "clarification":
            kind = "clarification"
        elif reply.kind == "plan":
            kind = "plan"
        elif reply.kind in ("query", "reply"):
            kind = "reply"
        result: dict[str, Any] = {
            "answer": reply.text,
            "kind": kind,
            "speech": reply.speech or spoken_summary(reply.text),
            "plan_id": "",
            "actions": [],
            "confirm_timeout_seconds": int(self.confirm_timeout),
        }
        if kind == "plan" and session.pending:
            if len(session.pending) > MAX_PLAN_ACTIONS:
                session.cancel("oversize")
                return {
                    "answer": "内容太多，请分开说。未执行任何操作。",
                    "kind": "reply",
                    "speech": "内容太多，请分开说。",
                    "plan_id": "",
                    "actions": [],
                    "confirm_timeout_seconds": int(self.confirm_timeout),
                }
            plan_id = secrets.token_hex(8)
            session.bind_plan(plan_id)
            result["plan_id"] = plan_id
            result["actions"] = [serialize_action(action) for action in session.pending]
            result["speech"] = f"有{len(session.pending)}项操作，请在屏幕上确认。"
        elif kind == "plan":
            result["kind"] = "reply"
        if kind == "clarification" and len(result["speech"]) > 60:
            result["speech"] = spoken_summary(result["answer"])
        return result

    def chat(self, payload: dict[str, Any], fallback: Callable | None = None) -> dict[str, Any]:
        """Run one user turn through the Qiye Session; fallback handles open chat."""
        if not qiye_available():
            if fallback is None:
                raise RuntimeError(QIYE_IMPORT_ERROR or "qiye_agent 不可用")
            return self._fallback(fallback, payload["text"])
        text = str(payload["text"]).strip()
        entry = self._entry(self._session_id(payload))
        summary = build_device_summary(payload)
        with entry.lock:
            entry.last_used = time.monotonic()
            session = entry.session
            session.expire()
            db = DeviceDB(summary)
            stripped = text.strip(" 。！!\n")
            if stripped in CANCEL_PHRASES:
                entry.history.clear()
                reply = session.ask(text, db, False)
                return self._format_reply(reply, session)

            desk = _desk_request(text, payload) if not session.draft else None
            if desk is not None:
                session.cancel("new_turn")
                entry.history.clear()
                if isinstance(desk, str):
                    return self._format_reply(qiye.Reply("query", desk), session)
                session.pending = [desk]
                return self._format_reply(qiye.Reply("plan", desk.label), session)

            choice = qiye.local_choice(text)
            draft = session.draft
            has_action_hint = bool(ACTION_HINT.search(text))
            if draft is None and (
                    choice in ROUTE_TO_CHAT_TOOLS or
                    (WEATHER_HINT.search(text) and not
                     re.search(r"提醒我|提醒一下|记一下|记下|新增|添加|新建|创建|删除|"
                               r"开始|暂停|继续|恢复|取消|设置|改名|改到", text))):
                if fallback is None:
                    return {"answer": "当前问题需要网关的联网/天气能力，请检查网关配置。",
                            "kind": "reply", "speech": "网关暂时无法联网回答。",
                            "plan_id": "", "actions": []}
                return self._fallback(fallback, text, entry)

            use_model = has_action_hint or draft is not None
            model: Any = False
            if use_model:
                try:
                    model = self.model_factory() or False
                except Exception:
                    model = False
            reply = session.ask(text, db, model)
            # Open conversation (no local query, no pending plan, no draft) is
            # answered by the gateway's existing search/weather chat model.
            if (fallback is not None and reply.kind == "reply" and not session.pending
                    and reply.text == qiye.Session._natural(text)):
                return self._fallback(fallback, text, entry)
            entry.history.clear()
            return self._format_reply(reply, session)

    def _fallback(self, fallback: Callable, text: str, entry: _Entry | None = None) -> dict[str, Any]:
        extra = fallback(text, list(entry.history) if entry else []) or {}
        answer = str(extra.get("answer") or "")
        if not answer:
            raise ChatFallback(502, json.dumps(
                {"error": "chat_empty", "message": "云端未返回回答"}, ensure_ascii=False).encode("utf-8"))
        if entry is not None:
            entry.history.extend([{"role": "user", "content": text},
                                  {"role": "assistant", "content": answer}])
            del entry.history[:-6]
        result: dict[str, Any] = {
            "answer": answer,
            "kind": "reply",
            "speech": spoken_summary(answer),
            "plan_id": "",
            "actions": [],
        }
        for key, value in extra.items():
            if key not in result:
                result[key] = value
        return result

    def receipt(self, plan_id: str, done: int, failed: bool,
                session_id: str = "default") -> tuple[int, dict[str, Any]]:
        """HTTP receipt after device-side execution / failure; consumes plan once."""
        if not qiye_available():
            return 503, {"ok": False, "error": "agent_unavailable", "message": QIYE_IMPORT_ERROR}
        entry = self._entry(session_id or "default")
        with entry.lock:
            session = entry.session
            expired = session.expire()
            if expired is not None:
                return 410, {"ok": False, "error": "expired", "message": expired.text}
            if not plan_id or not session.pending or plan_id != session.plan_key:
                return 409, {"ok": False, "error": "stale_plan", "message": "计划已失效或不属于当前对话"}
            task_change = session.pending[0].payload.startswith("T|") and serialize_action(session.pending[0])["name"] != "task_focus"
            reply = session.receipt(plan_id, done, failed)
            if reply and done and task_change:
                session.topics = ("get_tasks",)
            if reply is None:
                return 400, {"ok": False, "error": "bad_receipt", "message": "回执参数无效"}
            return 200, {
                "ok": True,
                "kind": "result",
                "answer": reply.text,
                "speech": reply.speech or spoken_summary(reply.text),
                "plan_id": plan_id,
            }

    def cancel(self, plan_id: str, reason: str = "cancel",
               session_id: str = "default") -> tuple[int, dict[str, Any]]:
        """Cancel only the matching pending plan; stale ids never touch a new turn."""
        if not qiye_available():
            return 503, {"ok": False, "error": "agent_unavailable", "message": QIYE_IMPORT_ERROR}
        entry = self._entry(session_id or "default")
        with entry.lock:
            session = entry.session
            session.expire()
            if not plan_id:
                # Device left a clarification/clarity turn: clear draft and
                # topic context, but never silently cancel a pending plan.
                if session.pending or session.plan_key:
                    return 200, {"ok": True, "cancelled": False,
                                 "reason": "plan_requires_id", "plan_id": ""}
                had_context = bool(session.draft or session.topics or session.subject or entry.history)
                entry.history.clear()
                session.cancel(reason or "cancel")
                return 200, {"ok": True, "cancelled": had_context,
                             "reason": reason or "cancel", "plan_id": ""}
            if not session.pending or not session.plan_key:
                return 200, {"ok": True, "cancelled": False, "reason": "no_pending", "plan_id": plan_id}
            if plan_id != session.plan_key:
                return 200, {"ok": True, "cancelled": False, "reason": "stale_plan", "plan_id": plan_id}
            session.cancel(reason or "cancel")
            return 200, {"ok": True, "cancelled": True, "reason": reason or "cancel", "plan_id": plan_id}

    def active_plan(self, session_id: str = "default") -> dict[str, Any]:
        if not qiye_available():
            return {"plan_id": "", "pending": 0}
        entry = self._entry(session_id)
        with entry.lock:
            entry.session.expire()
            return {
                "plan_id": entry.session.plan_key or "",
                "pending": len(entry.session.pending),
            }
