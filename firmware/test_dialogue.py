"""Offline unified-dialogue checks: simulated model, device summary and clock.

No network, no real model call, no serial port, no hardware. Cases mirror
tests/unified_dialogue_cases.md.
"""
from concurrent.futures import Future
from datetime import date
import io
import json
import os
from pathlib import Path
import re
import tempfile
import time
from types import MethodType
import unittest
from unittest.mock import patch

import agent_actions
import pc_companion as pc
import qiye_agent as agent
import voice_agent as voice

DAY = (date(2026, 12, 15) - date(1970, 1, 1)).days
# day, days, streak, energy, sessions, total, today=30, pending=1, timer=1(running), remaining=60, six earlier days (yesterday=120)
SUMMARY = f"@QM3|{DAY}|1|1|10|3|300|30|1|1|60|0|0|0|0|0|120\n".encode()
NO_WEEK = f"@QM1|{DAY}|1|1|10|3|300|30|0|0|0\n".encode()


class Clock:
    def __init__(self, now=0.0):
        self.now = now

    def __call__(self):
        return self.now

    def advance(self, seconds):
        self.now += seconds


class ManualPool:
    """Run submitted tasks in the order the test asks, not on worker threads."""
    def __init__(self):
        self.tasks = []

    def submit(self, fn, *args):
        future = Future()
        self.tasks.append((fn, args, future))
        return future

    def run(self, index=0):
        fn, args, future = self.tasks.pop(index)
        try:
            future.set_result(fn(*args))
        except BaseException as error:  # surface inside the test, like a worker failure
            future.set_exception(error)
        return future


class Link:
    def __init__(self):
        self.data = bytearray()

    def write(self, frame):
        self.data.extend(frame)


def tool_response(**plan):
    args = json.dumps(plan, ensure_ascii=False)
    call = {"function": {"name": "desk_plan", "arguments": args}}
    return io.BytesIO(json.dumps({"choices": [{"message": {"tool_calls": [call]}}]}).encode())


def question_frame(key, text):
    return f"@QV1|{key}|{text.encode().hex()}\n".encode()


def sent_packets(data):
    """Decode QV2 packet frames from a fake USB link (audio QV4 frames excluded)."""
    chunks = {}
    for line in bytes(data).splitlines():
        match = re.fullmatch(rb"@QV2\|([0-9a-f]{8})\|(\d+)\|([0-9a-f]*)", line)
        if match and int(match[2]) == len(chunks.get(match[1], b"")):
            chunks[match[1]] = chunks.get(match[1], b"") + bytes.fromhex(match[3].decode())
    return {key.decode(): value for key, value in chunks.items()}


class DialogueTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        local = patch.dict(os.environ, LOCALAPPDATA=folder.name)
        local.start()
        self.addCleanup(local.stop)
        self.db = pc.database()
        self.addCleanup(self.db.close)
        pc.receive_summary(self.db, SUMMARY)
        self.clock = Clock()
        self.model = agent.Model("demo")
        self.spoken = []
        synth = patch("voice_agent.synthesize", side_effect=lambda text: self.spoken.append(text) or b"")
        synth.start()
        self.addCleanup(synth.stop)

    # helpers

    def ask(self, session, text, plan):
        with patch("agent_actions.urlopen", return_value=tool_response(**plan)) as request:
            reply = session.ask(text, self.db, self.model)
        return reply, json.loads(request.call_args.args[0].data)

    def build(self, session, key, text, plan):
        with patch("agent_actions.urlopen", return_value=tool_response(**plan)) as request:
            packet, speech = voice.build_reply(session, self.model, key, text, self.db)
        return packet, speech, json.loads(request.call_args.args[0].data)

    def make_voice(self, clock=None, timeout=60):
        pool = ManualPool()
        instance = voice.VoiceAgent(self.model, lambda: False, clock=clock or self.clock,
                                    confirm_timeout=timeout, pool=pool)
        return instance, pool, Link()

    def drain(self, instance, link, rounds=20):
        for _ in range(rounds):
            before = len(link.data)
            instance.transmit(link)
            if len(link.data) == before:
                break

    def run_tasks(self, pool):
        while pool.tasks:
            pool.run(0)

    def run_speech(self, pool):
        while True:
            index = next((i for i, (fn, _, _) in enumerate(pool.tasks)
                          if not isinstance(fn, MethodType)), None)
            if index is None:
                return
            pool.run(index)

    def publish_plan(self, instance, pool, link, key, modern=False):
        text = "十分钟后提醒我交报告，再开始二十五分钟专注"
        plan = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告", "delay_minutes": 10},
            {"name": "start_focus", "minutes": 25},
        ]}
        with patch("agent_actions.urlopen", return_value=tool_response(**plan)):
            frame = question_frame(key, text).strip()
            instance.receive(frame + (b"|2" if modern else b""))
            pool.run(0)
        self.drain(instance, link)
        self.run_tasks(pool)
        self.drain(instance, link)
        self.assertEqual(instance.session.plan_key, key)
        self.assertEqual(len(instance.session.pending), 2)
        return plan

    def assert_no_write(self):
        self.assertFalse(pc.next_command(self.db))
        self.assertEqual(self.db.execute("SELECT count(*) FROM commands").fetchone()[0], 0)

    # D01/D02/D03: chat, knowledge, how-to stay plain replies

    def test_model_task_revision(self):
        session=agent.Session()
        first, payload=self.ask(session,"给我创建一个跑步的任务",{"kind":"plan","steps":[{"name":"add_task","title":"跑步"}]})
        self.assertEqual(first.kind,"plan")
        self.assertEqual(payload["messages"][-1]["content"],"给我创建一个跑步的任务")
        session.bind_plan("00000001")
        second,_=self.ask(session,"改成四十分钟",{"kind":"revise","revision":{"minutes":40}})
        self.assertEqual(second.actions[0].payload,"A|40|0|"+"跑步".encode().hex())
        self.assertIsNone(session.receipt("00000001",1,False))
        third,_=self.ask(session,"十分钟后提醒我",{"kind":"revise","revision":{"delay_minutes":10}})
        self.assertTrue(third.actions[0].payload.startswith("A|40|"))
        self.assertAlmostEqual(int(third.actions[0].payload.split("|")[2]),time.time()+600,delta=3)
        self.assert_no_write()

    def test_chat_context(self):
        session=agent.Session(clock=self.clock)
        self.ask(session,"说两种水果",{"kind":"reply","text":"苹果和桃子"})
        _,payload=self.ask(session,"第二种是什么",{"kind":"reply","text":"桃子"})
        self.assertEqual(payload["messages"][-2]["content"],"苹果和桃子")
        session.cancel()
        self.assertFalse(session.history)
        self.ask(session,"你好",{"kind":"reply","text":"你好呀"})
        self.clock.advance(61)
        _,payload=self.ask(session,"你好",{"kind":"reply","text":"你好呀"})
        self.assertEqual(len(payload["messages"]),2)

    def test_greeting_after_briefing_is_plain_chat(self):
        session = agent.Session()
        self.assertIn("待办", session.ask("今日简报", self.db, self.model).text)
        for text in ("你好。", "奶蛙，你好！", "西湖在哪里？"):
            body = {"choices":[{"message":{"content":json.dumps({"kind":"reply","text":"你好呀。"})}}]}
            with patch("agent_actions.urlopen",return_value=io.BytesIO(json.dumps(body).encode())) as call:
                reply = session.ask(text,self.db,agent.Model("demo","https://dashscope.aliyuncs.com/compatible-mode/v1","qwen-plus"))
            self.assertEqual(reply.text, "你好呀。")
            self.assertNotIn("tools",json.loads(call.call_args.args[0].data))
            self.assertFalse(session.pending)

    def test_text_reply_can_omit_empty_steps(self):
        reply, _ = self.ask(agent.Session(),"怎么暂停专注",{"kind":"reply","text":"点击暂停。"})
        self.assertEqual(reply.text,"点击暂停。")

    def test_conversational_replies_never_plan_or_write(self):
        cases = [
            ("今天好累", "今天辛苦了，先歇一会儿吧。"),
            ("什么是 PID 控制", "PID 控制根据目标与实际值的偏差调节输出。"),
            ("怎么暂停专注", "可以在专注页点暂停，计时会停住。"),
        ]
        for index, (text, answer) in enumerate(cases, 1):
            with self.subTest(text=text):
                session = agent.Session(clock=self.clock)
                packet, speech, payload = self.build(
                    session, f"0000000{index}", text, {"kind": "reply", "text": answer, "steps": []})
                self.assertNotIn(b"@QA|", packet)
                self.assertIn(answer, packet.decode())
                self.assertEqual(session.pending, [])
                self.assertEqual(session.draft, None)
                self.assertFalse(pc.next_command(self.db))
                self.assertEqual(self.db.execute("SELECT count(*) FROM commands").fetchone()[0], 0)
                self.assertEqual(payload["messages"][1]["content"], text)
                self.assertTrue(speech and len(speech) <= 32)

    # D04: clarify time, then fill the same draft; no write before confirm

    def test_clarify_then_fill_draft_and_confirm_once(self):
        clarify = {"kind": "clarification", "text": "什么时候提醒你？", "steps": [],
                   "draft": {"name": "add_task", "title": "交报告"},
                   "missing_slots": ["reminder_time"]}
        session = agent.Session(clock=self.clock)
        reply, _ = self.ask(session, "提醒我交报告", clarify)
        self.assertEqual(reply.kind, "clarification")
        self.assertIn("什么时候提醒", reply.text)
        self.assertEqual(session.pending, [])
        self.assertEqual(session.draft["step"]["title"], "交报告")
        self.assertEqual(session.draft["missing_slots"], ["reminder_time"])
        self.assertFalse(pc.next_command(self.db))

        plan = {"kind": "plan", "steps": [{"name": "add_task", "delay_minutes": 10}]}
        packet, speech, payload = self.build(session, "00000002", "十分钟后", plan)
        self.assertIn(b"@QA|00000002|A|", packet)
        self.assertEqual(len(session.pending), 1)
        self.assertIn("有1项操作", speech)
        self.assertFalse(pc.next_command(self.db))
        action = session.pending[0]
        _, _, due, title = action.payload.split("|")
        self.assertAlmostEqual(int(due) - time.time(), 600, delta=2)
        self.assertEqual(bytes.fromhex(title).decode(), "交报告")

        # The model saw only the draft/context, never device readings.
        system = payload["messages"][0]["content"]
        self.assertIn("交报告", system)
        self.assertIn('"draft"', system)
        self.assertNotIn("已记录专注", system)
        self.assertNotIn("30 秒", system)

        with patch("qiye_agent.send_action", return_value="ok") as send:
            result = session.execute(self.db)
        self.assertIn("已执行", result)
        self.assertEqual(session.pending, [])
        self.assertEqual(send.call_count, 1)
        self.assertEqual(send.call_args.args[1], action.payload)
        again = session.execute(self.db)
        self.assertIn("没有待确认", again)
        self.assertEqual(send.call_count, 1)

    # D04b: common time phrases in the clarify slot (e.g. 半小时后)

    def test_half_hour_followup_fills_draft(self):
        clarify = {"kind": "clarification", "text": "什么时候提醒你？", "steps": [],
                   "draft": {"name": "add_task", "title": "交报告"},
                   "missing_slots": ["reminder_time"]}
        session = agent.Session(clock=self.clock)
        self.ask(session, "提醒我交报告", clarify)
        plan = {"kind": "plan", "steps": [{"name": "add_task", "delay_minutes": 30}]}
        packet, _, _ = self.build(session, "00000012", "半小时后", plan)
        self.assertIn(b"@QA|00000012|A|", packet)
        self.assertEqual(len(session.pending), 1)
        _, _, due, title = session.pending[0].payload.split("|")
        self.assertAlmostEqual(int(due) - time.time(), 1800, delta=2)
        self.assertEqual(bytes.fromhex(title).decode(), "交报告")

    # D05/D05b: cancel, exit or topic change leaves no old draft to revive

    def test_cancel_exit_or_topic_change_does_not_revive_draft(self):
        clarify = {"kind": "clarification", "text": "什么时候提醒你？", "steps": [],
                   "draft": {"name": "add_task", "title": "交报告"},
                   "missing_slots": ["reminder_time"]}
        for mode in ("cancel", "exit", "topic"):
            with self.subTest(mode=mode):
                session = agent.Session(clock=self.clock)
                self.ask(session, "提醒我交报告", clarify)
                if mode == "cancel":
                    self.assertIn("已取消", session.cancel().text)
                elif mode == "exit":
                    self.assertIn("已取消", session.ask("退出", self.db).text)
                else:
                    reply, _ = self.ask(session, "今天好累",
                                        {"kind": "reply", "text": "今天辛苦了，先歇一会儿吧。", "steps": []})
                    self.assertEqual(reply.kind, "reply")
                self.assertIsNone(session.draft)
                packet, _ = voice.build_reply(session, None, "00000003", "十分钟后", self.db)
                self.assertNotIn(b"@QA|", packet)
                self.assertEqual(session.pending, [])
                self.assertFalse(pc.next_command(self.db))
                self.assertNotIn("交报告", packet.decode())

    # D06: today / yesterday / best day focus follow-ups reuse local tools without a model call

    def test_focus_topic_followup_uses_local_records(self):
        session = agent.Session(clock=self.clock)
        with patch("agent_actions.urlopen", side_effect=AssertionError("common focus queries must stay local")):
            reply = session.ask("今天专注了多久", self.db, self.model)
            self.assertEqual(reply.kind, "query")
            self.assertIn("今天已记录专注 30 秒", reply.text)
            self.assertIn("共专注 3 次", reply.text)
            self.assertNotIn("@QA", reply.text)
            self.assertIn("get_focus_stats", session.topics)
            self.assertEqual(reply.speech, "今天已经专注了30秒，还剩1分钟。")
            self.assertFalse(pc.next_command(self.db))

            reply2 = session.ask("昨天呢", self.db, self.model)
            self.assertEqual(reply2.kind, "query")
            self.assertIn("12 月 14 日", reply2.text)
            self.assertIn("2 分钟", reply2.text)
            self.assertIn("get_focus_week", session.topics)
            self.assertIn("昨天专注了2分钟", reply2.speech)
            self.assertFalse(pc.next_command(self.db))

            reply3 = session.ask("那哪天最多？", self.db, self.model)
            self.assertEqual(reply3.kind, "query")
            self.assertIn("12 月 14 日最长", reply3.text)
            self.assertIn("最多", reply3.speech)
            self.assertIn("2分钟", reply3.speech)
            self.assertNotIn("@QA", reply3.text)
            self.assertFalse(pc.next_command(self.db))

    def test_common_query_phrasings_stay_queries(self):
        session = agent.Session(clock=self.clock)
        with patch("agent_actions.urlopen", side_effect=AssertionError("plain local query must not call model")):
            todo = session.ask("今天有什么待办", self.db, self.model)
        self.assertEqual(todo.kind, "query")
        self.assertIn("待办", todo.text)
        mood, _ = self.ask(session, "今天心情如何", {"kind": "query", "steps": [{"name": "get_pet_status"}]})
        self.assertEqual(mood.kind, "query")
        self.assertIn("奶蛙", mood.text)
        self.assertFalse(pc.next_command(self.db))

    def test_topic_switch_and_cancel_leave_no_pending(self):
        session = agent.Session(clock=self.clock)
        with patch("agent_actions.urlopen", side_effect=AssertionError("local queries only")):
            tasks = session.ask("还有几件待办？", self.db, self.model)
            self.assertIn("1 件待办", tasks.text)
            self.assertEqual(session.topics, ("get_tasks",))
            focus = session.ask("那我今天专注了多久？", self.db, self.model)
            self.assertEqual(focus.kind, "query")
            self.assertIn("今天已记录专注 30 秒", focus.text)
            self.assertEqual(session.topics, ("get_focus_stats",))
        clarify = {"kind": "clarification", "text": "什么时候提醒你？", "steps": [],
                   "draft": {"name": "add_task", "title": "交报告"},
                   "missing_slots": ["reminder_time"]}
        with patch("agent_actions.urlopen", return_value=tool_response(**clarify)):
            asked = session.ask("提醒我交报告。", self.db, self.model)
        self.assertEqual(asked.kind, "clarification")
        self.assertEqual(session.draft["step"]["title"], "交报告")
        self.assertFalse(session.pending)
        cancelled = session.ask("算了。", self.db)
        self.assertIn("已取消", cancelled.text)
        self.assertIsNone(session.draft)
        self.assertEqual(session.pending, [])
        self.assertEqual(session.topics, ())
        self.assert_no_write()

    def test_tired_reply_uses_real_state_without_action(self):
        for plan, expected_kind in (
                ({"kind": "plan", "steps": [{"name": "pause_focus"}]}, "reply"),
                ({"kind": "reply", "text": "今天辛苦了，先歇一会儿吧。", "steps": []}, "reply")):
            with self.subTest(plan=plan["kind"]):
                session = agent.Session(clock=self.clock)
                with patch("agent_actions.urlopen", return_value=tool_response(**plan)):
                    reply = session.ask("我有点累了。", self.db, self.model)
                self.assertEqual(reply.kind, expected_kind)
                self.assertIn("30 秒", reply.text)
                self.assertIn("还剩 1 分钟", reply.text)
                self.assertIn("30秒", reply.speech)
                self.assertEqual(session.pending, [])
                self.assertNotIn("@QA", reply.text)
                self.assert_no_write()

    def test_screen_shows_full_info_while_speech_summarizes(self):
        session = agent.Session(clock=self.clock)
        packet, speech = voice.build_reply(session, self.model, "00000071", "今天专注了多久", self.db)
        screen = packet.decode().split("\0")[0]
        self.assertIn("今天已记录专注 30 秒", screen)
        self.assertIn("从成长记录开始，共专注 3 次，合计 5 分钟", screen)
        self.assertEqual(speech, "今天已经专注了30秒，还剩1分钟。")
        self.assertNotIn("成长记录", speech)
        self.assertFalse(pc.next_command(self.db))

    # Handoff item 4: low mood must not swallow an explicit action intent
    def test_low_mood_does_not_swallow_action_intent(self):
        session = agent.Session(clock=self.clock)
        reply, _ = self.ask(session, "今天好累，帮我暂停专注",
                            {"kind": "plan", "steps": [{"name": "pause_focus"}]})
        self.assertEqual(reply.kind, "plan")
        self.assertEqual([action.payload for action in session.pending], ["P|0|0|"])
        self.assertFalse(pc.next_command(self.db))
        # Pure low mood still stays conversational even if the model emits a write.
        chat = agent.Session(clock=self.clock)
        reply2, _ = self.ask(chat, "今天好累", {"kind": "plan", "steps": [{"name": "pause_focus"}]})
        self.assertEqual(reply2.kind, "reply")
        self.assertEqual(chat.pending, [])
        self.assertNotIn("@QA", reply2.text)

    # Handoff item 4: reminder clarifies only the first drafted task; other tasks survive
    def test_reminder_applies_to_first_task_only(self):
        session = agent.Session(clock=self.clock)
        first = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告"},
            {"name": "add_task", "title": "买牛奶"},
        ]}
        reply, _ = self.ask(session, "提醒我交报告，再添加待办买牛奶", first)
        self.assertEqual(reply.kind, "clarification")
        self.assertIn("什么时候提醒", reply.text)
        self.assertEqual(session.draft["step"]["title"], "交报告")
        self.assertEqual(session.draft["missing_slots"], ["reminder_time"])
        self.assertEqual(session.pending, [])
        self.assertFalse(pc.next_command(self.db))

        follow = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告", "delay_minutes": 10},
            {"name": "add_task", "title": "买牛奶"},
        ]}
        packet, speech, _ = self.build(session, "00000006", "十分钟后", follow)
        self.assertEqual(len(session.pending), 2)
        self.assertIn("有2项操作", speech)
        self.assertEqual(packet.count(b"@QA|00000006|A|"), 2)
        first_action, second_action = session.pending
        _, _, due, title = first_action.payload.split("|")
        self.assertAlmostEqual(int(due) - time.time(), 600, delta=2)
        self.assertEqual(bytes.fromhex(title).decode(), "交报告")
        _, _, due2, title2 = second_action.payload.split("|")
        self.assertEqual(due2, "0")
        self.assertEqual(bytes.fromhex(title2).decode(), "买牛奶")
        self.assertFalse(pc.next_command(self.db))
        with patch("qiye_agent.send_action", side_effect=["ok", "ok"]) as send:
            result = session.execute(self.db)
        self.assertEqual(result.count("已执行"), 2)
        self.assertEqual(send.call_count, 2)

    # Handoff review (2026-12-15): draft must remember the other task from the same utterance.
    def test_review_multi_task_keeps_unfilled_step(self):
        session = agent.Session(clock=self.clock)
        self.assert_no_write()
        first = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告"},
            {"name": "add_task", "title": "买牛奶"},
        ]}
        reply, _ = self.ask(session, "提醒我交报告，再添加待办买牛奶", first)
        self.assertEqual(reply.kind, "clarification")
        self.assertIn("什么时候提醒", reply.text)
        self.assertEqual(session.pending, [])
        self.assert_no_write()
        # The model only fills in 交报告; it does not repeat 买牛奶.
        follow = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告", "delay_minutes": 10},
        ]}
        packet, speech, _ = self.build(session, "00000041", "十分钟后", follow)
        self.assert_no_write()
        self.assertEqual(len(session.pending), 2, "应保留原顺序两项：交报告、买牛奶")
        self.assertEqual(packet.count(b"@QA|00000041|A|"), 2)
        self.assertIn("有2项操作", speech)
        first_action, second_action = session.pending
        _, _, due, title = first_action.payload.split("|")
        self.assertAlmostEqual(int(due) - time.time(), 600, delta=2)
        self.assertEqual(bytes.fromhex(title).decode(), "交报告")
        _, _, due2, title2 = second_action.payload.split("|")
        self.assertEqual(due2, "0")
        self.assertEqual(bytes.fromhex(title2).decode(), "买牛奶")
        self.assertIsNone(session.draft)
        self.assert_no_write()

    # Handoff review (2026-12-15): a reminder on the second task must not make the first ask for time.
    def test_review_reminder_on_second_task_previews_both(self):
        session = agent.Session(clock=self.clock)
        self.assert_no_write()
        plan = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "买牛奶"},
            {"name": "add_task", "title": "交报告", "delay_minutes": 10},
        ]}
        packet, speech, _ = self.build(
            session, "00000042", "先添加待办买牛奶，再十分钟后提醒我交报告", plan)
        self.assert_no_write()
        self.assertEqual(len(session.pending), 2, "应直接给出两项预览，不为普通待办追问时间")
        self.assertEqual(packet.count(b"@QA|00000042|A|"), 2)
        self.assertIn("有2项操作", speech)
        first_action, second_action = session.pending
        _, _, due, title = first_action.payload.split("|")
        self.assertEqual(due, "0")
        self.assertEqual(bytes.fromhex(title).decode(), "买牛奶")
        _, _, due2, title2 = second_action.payload.split("|")
        self.assertAlmostEqual(int(due2) - time.time(), 600, delta=2)
        self.assertEqual(bytes.fromhex(title2).decode(), "交报告")
        self.assertIsNone(session.draft)
        self.assert_no_write()

    # Handoff review (2026-12-15): "请问" is politeness, not an execution command.
    def test_review_polite_howto_ignores_model_pause_plan(self):
        self.assert_no_write()
        reply, _ = self.ask(agent.Session(clock=self.clock), "请问怎么暂停专注",
                            {"kind": "plan", "steps": [{"name": "pause_focus"}]})
        self.assert_no_write()
        session = agent.Session(clock=self.clock)
        packet, speech, _ = self.build(
            session, "00000043", "请问怎么暂停专注",
            {"kind": "plan", "steps": [{"name": "pause_focus"}]})
        self.assert_no_write()
        self.assertEqual(reply.kind, "reply")
        self.assertEqual(reply.actions, ())
        self.assertIn("暂停", reply.text)
        self.assertNotIn(b"@QA|", packet)
        self.assertEqual(session.pending, [])
        self.assert_no_write()

    def test_review_fill_second_task_only(self):
        milk = {"name": "add_task", "title": "买牛奶"}
        report = {"name": "add_task", "title": "交报告"}
        for extra in ({}, {"draft": report, "missing_slots": ["reminder_time"]}):
            with self.subTest(extra=extra):
                session = agent.Session(clock=self.clock)
                first = {"kind": "plan", "steps": [milk, report], **extra}
                reply, _ = self.ask(session, "先添加待办买牛奶，再提醒我交报告", first)
                self.assertEqual(reply.kind, "clarification")
                self.assertEqual(session.draft["index"], 1)
                self.assertFalse(session.pending)
                follow = {"kind": "plan", "steps": [
                    dict(report, delay_minutes=10), {"name": "pause_focus"}]}
                reply, _ = self.ask(session, "十分钟后", follow)
                self.assertEqual(len(reply.actions), 2)
                self.assertEqual(reply.actions[0].payload, "A|25|0|" + "买牛奶".encode().hex())
                _, _, due, title = reply.actions[1].payload.split("|")
                self.assertEqual(bytes.fromhex(title).decode(), "交报告")
                self.assertAlmostEqual(int(due) - time.time(), 600, delta=2)
                self.assert_no_write()

    def test_review_method_and_command_clauses(self):
        plan = {"kind": "plan", "steps": [{"name": "pause_focus"}]}
        for question, expected in (("请问如何暂停专注", "reply"), ("请问怎么先暂停专注", "reply"),
                                   ("请帮我暂停专注", "plan"), ("今天好累帮我暂停专注", "plan")):
            with self.subTest(question=question):
                reply, _ = self.ask(agent.Session(clock=self.clock), question, plan)
                self.assertEqual(reply.kind, expected)
                self.assertEqual(len(reply.actions), int(expected == "plan"))
                self.assert_no_write()

    # D07: multi-action plan is previewed, consumed once, partial failure is honest

    def test_multi_action_plan_executes_once(self):
        session = agent.Session(clock=self.clock)
        plan = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告", "delay_minutes": 10},
            {"name": "start_focus", "minutes": 25},
        ]}
        packet, speech, _ = self.build(session, "00000004", "十分钟后提醒我交报告，再开始二十五分钟专注", plan)
        self.assertIn(b"@QA|00000004|A|", packet)
        self.assertIn(b"@QA|00000004|F|", packet)
        self.assertEqual(len(session.pending), 2)
        self.assertIn("有2项操作", speech)
        self.assertFalse(pc.next_command(self.db))

        with patch("qiye_agent.send_action", side_effect=["ok", "ok"]) as send:
            result = session.execute(self.db)
        self.assertEqual(result.count("已执行"), 2)
        self.assertEqual(send.call_count, 2)
        self.assertEqual(session.pending, [])
        again = session.execute(self.db)
        self.assertIn("没有待确认", again)
        self.assertEqual(send.call_count, 2)

        partial = agent.Session(clock=self.clock)
        self.build(partial, "00000005", "十分钟后提醒我交报告，再开始二十五分钟专注", plan)
        with patch("qiye_agent.send_action", side_effect=["ok", "active"]) as send:
            result = partial.execute(self.db)
        self.assertIn("已执行", result)
        self.assertIn("未确认", result)
        self.assertIn("已有一轮专注", result)
        self.assertEqual(partial.pending, [])
        self.assertEqual(send.call_count, 2)

    # D08: model prose claiming success is never an execution receipt

    def test_model_claimed_success_is_not_trusted(self):
        session = agent.Session(clock=self.clock)
        reply, _ = self.ask(session, "帮我记一下，十分钟后提醒我交报告",
                            {"kind": "reply", "text": "已经帮你记好了，交报告十分钟后提醒。", "steps": []})
        self.assertEqual(reply.kind, "reply")
        self.assertNotIn("已经帮你记好了", reply.text)
        self.assertNotIn("已完成", reply.text)
        self.assertNotIn("已执行", reply.text)
        self.assertIn("未生成可确认的操作计划", reply.text)
        self.assertEqual(session.pending, [])
        self.assertFalse(pc.next_command(self.db))

        reply2, _ = self.ask(session, "今天好累", {"kind": "reply", "text": "已经帮你记好了", "steps": []})
        self.assertNotIn("记好了", reply2.text)
        self.assertIn("未确认", reply2.text)
        self.assertEqual(session.pending, [])
        self.assertFalse(pc.next_command(self.db))
        self.assertIn("未确认", agent_actions.conversational_text("已经帮你记好了"))

    # D09: a late old reply never overrides the newer answer or its context

    def test_late_reply_does_not_override_new_answer(self):
        instance, pool, link = self.make_voice()
        old_text, new_text = "帮我看看今天专注了多久", "今天好累"
        instance.receive(question_frame("00000011", old_text))
        instance.receive(question_frame("00000012", new_text))
        # New request B completes first.
        with patch("agent_actions.urlopen", return_value=tool_response(
                kind="reply", text="今天辛苦了，先歇一会儿吧。", steps=[])):
            pool.run(1)
        self.drain(instance, link)
        self.run_speech(pool)
        self.drain(instance, link)
        published = bytes(link.data)
        packets = b"".join(sent_packets(published).values())
        self.assertTrue(published)
        self.assertIn("今天辛苦了".encode(), packets)
        self.assertNotIn("从成长记录开始".encode(), packets)
        # Old request A completes late: its packet/audio must not be published.
        with patch("agent_actions.urlopen", return_value=tool_response(
                kind="query", steps=[{"name": "get_focus_stats"}])):
            pool.run(0)
        self.drain(instance, link)
        self.assertEqual(bytes(link.data), published)
        self.assertNotIn("get_focus_stats", instance.session.topics)
        self.assertEqual(instance.session.pending, [])
        self.assertFalse(pc.next_command(self.db))

    # D10: QV6 receipt correlation, dedupe, legacy random key, stale/invalid receipt

    def test_receipt_consumes_once_for_plan_key_and_legacy_key(self):
        instance, pool, link = self.make_voice()
        self.publish_plan(instance, pool, link, "00000021")
        instance.receive(b"@QV6|00000021|2|0\n")
        self.assertEqual(instance.session.pending, [])
        with patch("agent_actions.urlopen", side_effect=AssertionError("follow-up must stay local")):
            followup = instance.session.snapshot().ask("还剩多久？", self.db, self.model)
            self.assertEqual(followup.kind, "query")
            self.assertIn("还剩", followup.text)
            self.assertEqual(instance.session.snapshot().ask("还有几件？", self.db, self.model).kind, "query")
        self.run_tasks(pool)
        self.drain(instance, link)
        self.assertIn("已完成 2/2 项操作。", self.spoken[-1])
        # Duplicate receipt is ignored without another speech task.
        count, tasks = len(self.spoken), len(pool.tasks)
        instance.receive(b"@QV6|00000021|2|0\n")
        self.assertEqual(len(pool.tasks), tasks)
        self.assertEqual(len(self.spoken), count)

        legacy, legacy_pool, legacy_link = self.make_voice()
        self.publish_plan(legacy, legacy_pool, legacy_link, "00000022")
        legacy.receive(b"@QV6|deadbeef|2|0\n")
        self.assertEqual(legacy.session.pending, [])
        self.run_tasks(legacy_pool)
        self.drain(legacy, legacy_link)
        self.assertIn("已完成 2/2 项操作。", self.spoken[-1])

    def test_board_receipt_after_touch_deadline_uses_new_audio_key(self):
        instance, pool, link = self.make_voice()
        self.publish_plan(instance, pool, link, "00000051", modern=True)
        instance.receive(b"@QV6|deadbeef|2|0")
        self.assertEqual(len(instance.session.pending), 2)
        self.clock.advance(61)
        instance.transmit(link)
        self.assertFalse(instance.session.pending)
        receipt = b"@QV6|00000051|1|1|00000053"
        with patch("voice_agent.synthesize", return_value=b"audio") as synth:
            instance.receive(receipt)
            instance.receive(receipt)
            self.run_tasks(pool)
            synth.assert_called_once()
            self.assertIn("1/2", synth.call_args.args[0])
        instance.transmit(link)
        instance.transmit(link)
        self.assertIn(b"@QV4|00000053|", link.data)
        self.assert_no_write()

    def test_board_exit_revokes_receipt_grace(self):
        instance, pool, link = self.make_voice()
        self.publish_plan(instance, pool, link, "00000061", modern=True)
        self.clock.advance(61)
        instance.receive(b"@QV7|00000061|exit")
        instance.receive(b"@QV6|00000061|2|0|00000063")
        self.assertFalse(pool.tasks)
        self.assert_no_write()

    def test_invalid_or_stale_receipt_is_ignored(self):
        instance, pool, link = self.make_voice()
        self.publish_plan(instance, pool, link, "00000023")
        instance.receive(b"@QV6|00000023|1|0\n")  # count does not match total
        self.assertEqual(len(instance.session.pending), 2)
        self.assertEqual(len(pool.tasks), 0)
        instance.receive(b"@QV6|00000023|2|0\n")
        self.assertEqual(instance.session.pending, [])
        self.run_tasks(pool)
        self.drain(instance, link)

        # A new question retires the displayed plan; its old random-key receipt is stale.
        instance2, pool2, link2 = self.make_voice()
        self.publish_plan(instance2, pool2, link2, "00000024")
        instance2.receive(question_frame("00000025", "今天好累"))
        self.assertIsNone(instance2.session.plan_key)
        before = len(self.spoken)
        instance2.receive(b"@QV6|deadbeef|2|0\n")
        self.assertEqual(len(pool2.tasks), 1)  # only the new question task
        self.assertEqual(len(self.spoken), before)

    # D11: confirmation expiry, plan timeout vs sent-without-receipt

    def test_confirmation_expiry_and_unknown_result(self):
        clock = Clock(100.0)
        session = agent.Session(confirm_timeout=60, clock=clock)
        plan = {"kind": "plan", "steps": [
            {"name": "add_task", "title": "交报告", "delay_minutes": 10},
            {"name": "start_focus", "minutes": 25},
        ]}
        self.ask(session, "十分钟后提醒我交报告，再开始二十五分钟专注", plan)
        self.assertEqual(len(session.pending), 2)
        clock.advance(61)
        with patch("qiye_agent.send_action", return_value="ok") as send:
            result = session.execute(self.db)
        self.assertIn("等待已超时", result)
        self.assertIn("未执行操作", result)
        self.assertEqual(send.call_count, 0)
        self.assertEqual(session.pending, [])

        sent = agent.Session(clock=Clock(100.0))
        self.ask(sent, "十分钟后提醒我交报告，再开始二十五分钟专注", plan)
        with patch("qiye_agent.send_action", return_value="timeout") as send:
            result = sent.execute(self.db)
        self.assertIn("已发送指令但未收到回执", result)
        self.assertIn("结果未知", result)
        self.assertEqual(send.call_count, 1)

        unsent = agent.Session(clock=Clock(100.0))
        self.ask(unsent, "十分钟后提醒我交报告，再开始二十五分钟专注", plan)
        with patch("qiye_agent.send_action", return_value="not_sent"):
            result = unsent.execute(self.db)
        self.assertIn("指令未发送，未执行操作", result)
        self.assertNotIn("结果未知", result)

        # Waiting for a plan past the reply timeout states "not executed".
        instance, pool, link = self.make_voice()
        instance.receive(question_frame("00000031", "今天好累"))
        self.clock.advance(46)
        self.drain(instance, link)
        packets = b"".join(sent_packets(bytes(link.data)).values())
        self.assertIn("等待回答已超时，未执行操作。".encode(), packets)
        self.assertFalse(pool.tasks[0][2].done())

        # Expired confirmation: old plan receipt is not reported as success.
        expired, pool2, link2 = self.make_voice()
        self.publish_plan(expired, pool2, link2, "00000032")
        self.clock.advance(61)
        before = len(link2.data)
        expired.transmit(link2)
        self.assertEqual(len(link2.data), before)
        expired.receive(b"@QV6|00000032|2|0\n")
        self.assertEqual(expired.session.pending, [])
        self.assertEqual(len(pool2.tasks), 0)

    # D12: missing device data is stated as missing, never as zero

    def test_no_data_is_not_zero(self):
        self.db.execute("DELETE FROM device")
        session = agent.Session(clock=self.clock)
        with patch("agent_actions.urlopen", side_effect=AssertionError("local query must not call model")):
            reply = session.ask("今天专注了多久", self.db, self.model)
        self.assertEqual(reply.kind, "query")
        self.assertIn("未收到近期设备数据", reply.text)
        self.assertNotIn("已记录专注 0", reply.text)
        self.assertNotIn("0 秒", reply.text)
        self.assertFalse(pc.next_command(self.db))

        pc.receive_summary(self.db, NO_WEEK)
        week = agent.Session(clock=self.clock)
        with patch("agent_actions.urlopen", side_effect=AssertionError("local query must not call model")):
            reply2 = week.ask("昨天专注了多久", self.db, self.model)
        self.assertIn("只上报了今天的专注记录", reply2.text)
        self.assertNotIn("已记录专注 0", reply2.text)

    # Copy contract: the 15 reviewed keys and their corrected semantics

    def test_local_messages_contract(self):
        path = Path(__file__).resolve().parent.parent / "modules/persona/local_messages.json"
        messages = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(set(messages), {
            "offline", "timeout", "no_data", "clarify_time", "confirm", "canceled", "full",
            "active", "not_running", "not_paused", "busy", "time", "storage", "partial", "success"})
        for key, pair in messages.items():
            self.assertEqual(set(pair), {"screen", "speech"}, key)
            for field in ("screen", "speech"):
                self.assertTrue(0 < len(pair[field]) <= 24, f"{key}.{field}")
        self.assertIn("没查到", messages["no_data"]["screen"])
        self.assertNotIn("不是零", messages["no_data"]["screen"] + messages["no_data"]["speech"])
        self.assertNotIn("一半", messages["partial"]["screen"] + messages["partial"]["speech"])
        self.assertIn("删除", messages["full"]["screen"] + messages["full"]["speech"])
        self.assertIn("结束", messages["active"]["screen"] + messages["active"]["speech"])
        self.assertNotIn("正在跑", messages["not_paused"]["speech"])
        self.assertIn("设备正忙", messages["busy"]["screen"])
        self.assertIn("电脑", messages["offline"]["screen"])
        self.assertNotIn("结果未知", messages["timeout"]["screen"] + messages["timeout"]["speech"])


if __name__ == "__main__":
    unittest.main()
