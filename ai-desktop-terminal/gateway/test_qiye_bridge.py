#!/usr/bin/env python3
"""Offline checks for the 4.2 gateway -> qiye_agent Session bridge.

Uses an in-process HTTP server and a scripted fake model. No cloud key, no
serial port and no ESP32 hardware are touched.
"""

from __future__ import annotations

import json
import os
import threading
import time
import unittest
from datetime import date
from http.server import ThreadingHTTPServer
from urllib import error, request

import gateway_server
import qiye_bridge

DAY = (date(2026, 12, 17) - date(1970, 1, 1)).days


class Clock:
    def __init__(self, now: float = 1000.0):
        self.now = now

    def __call__(self) -> float:
        return self.now

    def advance(self, seconds: float) -> None:
        self.now += seconds


class FakeModel:
    """Scripted stand-in for agent_actions.Model.plan."""

    def __init__(self, clock: Clock):
        self.clock = clock
        self.calls: list[tuple[str, dict]] = []

    def plan(self, question: str, reads: dict, context: dict | None = None) -> dict:
        self.calls.append((question, context or {}))
        if question == "提醒我交报告":
            return {
                "kind": "clarification",
                "text": "什么时候提醒你？",
                "steps": [{"name": "add_task", "title": "交报告"}],
                "draft": {"name": "add_task", "title": "交报告"},
                "missing_slots": ["reminder_time"],
            }
        if question == "十分钟后":
            return {
                "kind": "plan",
                "text": "好的，十分钟后提醒你交报告。",
                "steps": [{"name": "add_task", "title": "交报告", "delay_minutes": 10}],
            }
        if question.startswith("添加买牛奶"):
            return {
                "kind": "plan",
                "text": "",
                "steps": [
                    {"name": "add_task", "title": "买牛奶"},
                    {"name": "add_task", "title": "交作业", "remind_at": "2026-12-18 15:00"},
                ],
            }
        if question == "开始二十五分钟专注":
            return {
                "kind": "plan",
                "text": "",
                "steps": [{"name": "start_focus", "minutes": 25}],
            }
        if question == "给我定个闹钟":
            return {
                "kind": "plan",
                "text": "",
                "steps": [{"name": "add_task", "title": "闹钟", "delay_minutes": 5}],
            }
        return {"kind": "reply", "text": "好的。", "steps": []}


def device_payload(text: str, **extra) -> dict:
    payload = {
        "text": text,
        "device": {"type": "rlcd42"},
        "time": {
            "has_time": True, "state": "SYNCED", "year": 2026, "month": 12,
            "day": 17, "hour": 10, "minute": 0, "second": 0, "weekday": 4,
            "wifi_connected": True,
        },
        "weather": {"valid": False},
        "indoor": {"valid": False},
        "focus": {
            "day": DAY, "today": 1800, "timer": 0, "remaining": 0,
            "week": [0, 0, 0, 0, 0, 120, 1800],
        },
        "tasks": {"pending": 3},
    }
    payload.update(extra)
    return payload


class BridgeTest(unittest.TestCase):
    def setUp(self):
        self.clock = Clock()
        self.model = FakeModel(self.clock)
        self.bridge = qiye_bridge.QiyeBridge(
            model_factory=lambda: self.model,
            confirm_timeout=60,
            clock=self.clock,
        )
        self._old_env = os.environ.get("AI_API_KEY")
        os.environ["AI_API_KEY"] = "test-key"
        self._old_bridge = gateway_server._bridge
        gateway_server._bridge = self.bridge
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), gateway_server.GatewayHandler)
        self.port = self.server.server_address[1]
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def tearDown(self):
        self.server.shutdown()
        self.server.server_close()
        gateway_server._bridge = self._old_bridge
        if self._old_env is None:
            os.environ.pop("AI_API_KEY", None)
        else:
            os.environ["AI_API_KEY"] = self._old_env

    def post(self, path: str, payload: dict) -> tuple[int, dict]:
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        req = request.Request(
            f"http://127.0.0.1:{self.port}{path}", data=data,
            headers={"Content-Type": "application/json"}, method="POST",
        )
        try:
            with request.urlopen(req, timeout=10) as resp:
                return resp.status, json.loads(resp.read().decode("utf-8"))
        except error.HTTPError as exc:
            return exc.code, json.loads(exc.read().decode("utf-8"))

    def chat(self, text: str, **extra) -> tuple[int, dict]:
        return self.post("/v1/chat", device_payload(text, **extra))

    def test_reminder_clarification_plan_receipt(self):
        status, reply = self.chat("提醒我交报告")
        self.assertEqual(status, 200)
        self.assertEqual(reply["kind"], "clarification")
        self.assertIn("什么时候提醒你", reply["answer"])
        self.assertEqual(reply["plan_id"], "")
        self.assertEqual(reply["actions"], [])
        self.assertTrue(reply["speech"])

        status, reply = self.chat("十分钟后")
        self.assertEqual(status, 200)
        self.assertEqual(reply["kind"], "plan")
        self.assertTrue(reply["plan_id"])
        self.assertEqual(len(reply["actions"]), 1)
        action = reply["actions"][0]
        self.assertEqual(action["name"], "add_task")
        self.assertEqual(action["title"], "交报告")
        self.assertEqual(action["minutes"], 25)
        self.assertGreater(action["due"], int(time.time()) + 590)
        self.assertIn("1项操作", reply["speech"])
        self.assertLessEqual(len(reply["speech"]), 40)

        status, receipt = self.post("/v1/receipt",
                                    {"plan_id": reply["plan_id"], "done": 1, "failed": False})
        self.assertEqual(status, 200)
        self.assertTrue(receipt["ok"])
        self.assertEqual(receipt["kind"], "result")
        self.assertIn("1/1", receipt["answer"])
        # Duplicate receipt is rejected and never re-opens the plan.
        status, again = self.post("/v1/receipt",
                                  {"plan_id": reply["plan_id"], "done": 1, "failed": False})
        self.assertEqual(status, 409)
        self.assertFalse(again["ok"])

    def test_two_action_plan_and_receipt(self):
        status, reply = self.chat("添加买牛奶，明天下午三点提醒我交作业")
        self.assertEqual(status, 200)
        self.assertEqual(reply["kind"], "plan")
        self.assertEqual([a["title"] for a in reply["actions"]], ["买牛奶", "交作业"])
        self.assertEqual(reply["actions"][0]["due"], 0)
        self.assertGreater(reply["actions"][1]["due"], int(time.time()))
        self.assertEqual(reply["actions"][1]["minutes"], 25)
        status, receipt = self.post("/v1/receipt",
                                    {"plan_id": reply["plan_id"], "done": 2, "failed": False})
        self.assertEqual(status, 200)
        self.assertIn("2/2", receipt["answer"])

    def test_focus_plan_and_device_queries(self):
        status, reply = self.chat("开始二十五分钟专注")
        self.assertEqual(reply["kind"], "plan")
        self.assertEqual(reply["actions"][0]["name"], "start_focus")
        self.assertEqual(reply["actions"][0]["minutes"], 25)

        status, reply = self.chat("今天专注了多久")
        self.assertEqual(status, 200)
        self.assertEqual(reply["kind"], "reply")
        self.assertIn("30 分钟", reply["answer"])
        status, reply = self.chat("那昨天呢")
        self.assertEqual(status, 200)
        self.assertIn("2 分钟", reply["answer"])
        self.assertIn("多 2 分钟", reply["answer"])
        self.assertIn("12 月 16 日", reply["answer"])

    def test_cancel_is_plan_scoped_and_no_stale_mix(self):
        status, plan1 = self.chat("给我定个闹钟")
        self.assertEqual(plan1["kind"], "plan")
        # Wrong / stale id must not cancel the current plan.
        status, res = self.post("/v1/cancel", {"plan_id": "deadbeef", "reason": "user"})
        self.assertEqual(status, 200)
        self.assertFalse(res["cancelled"])
        status, res = self.post("/v1/cancel", {"plan_id": plan1["plan_id"], "reason": "user"})
        self.assertEqual(status, 200)
        self.assertTrue(res["cancelled"])
        # Cancelled plan can never be confirmed afterwards.
        status, res = self.post("/v1/receipt",
                                {"plan_id": plan1["plan_id"], "done": 1, "failed": False})
        self.assertEqual(status, 409)

        # A new plan supersedes the old id; an old cancel/receipt must not touch it.
        status, plan2 = self.chat("给我定个闹钟")
        self.assertEqual(plan2["kind"], "plan")
        status, res = self.chat("开始二十五分钟专注")
        plan3 = res
        self.assertEqual(plan3["kind"], "plan")
        self.assertNotEqual(plan3["plan_id"], plan2["plan_id"])
        status, res = self.post("/v1/receipt",
                                {"plan_id": plan2["plan_id"], "done": 1, "failed": False})
        self.assertEqual(status, 409)
        status, res = self.post("/v1/cancel", {"plan_id": plan2["plan_id"]})
        self.assertFalse(res["cancelled"])
        # Current plan still confirmable.
        status, res = self.post("/v1/receipt",
                                {"plan_id": plan3["plan_id"], "done": 1, "failed": False})
        self.assertEqual(status, 200)

    def test_plan_expires_after_60_seconds(self):
        status, reply = self.chat("给我定个闹钟")
        plan_id = reply["plan_id"]
        self.assertTrue(plan_id)
        self.clock.advance(61)
        status, res = self.post("/v1/receipt", {"plan_id": plan_id, "done": 1, "failed": False})
        self.assertEqual(status, 410)
        self.assertEqual(res["error"], "expired")
        # A later cancel reports no pending plan; nothing lingers.
        status, res = self.post("/v1/cancel", {"plan_id": plan_id})
        self.assertFalse(res["cancelled"])


    def test_clarification_cancel_clears_context_only(self):
        status, reply = self.chat("提醒我交报告")
        self.assertEqual(reply["kind"], "clarification")
        # Empty plan_id clears the draft context (BOOT cancel on clarification page).
        status, res = self.post("/v1/cancel", {"plan_id": "", "reason": "cancel"})
        self.assertEqual(status, 200)
        self.assertTrue(res["cancelled"])
        status, reply = self.chat("十分钟后")
        self.assertEqual(reply["kind"], "clarification")
        self.assertEqual(reply["actions"], [])
        # Empty plan_id never cancels an active pending plan.
        status, plan = self.chat("给我定个闹钟")
        self.assertEqual(plan["kind"], "plan")
        status, res = self.post("/v1/cancel", {"plan_id": "", "reason": "cancel"})
        self.assertFalse(res["cancelled"])
        self.assertEqual(res["reason"], "plan_requires_id")
        status, res = self.post("/v1/receipt",
                                {"plan_id": plan["plan_id"], "done": 1, "failed": False})
        self.assertEqual(status, 200)

    def test_general_chat_and_weather_keep_existing_model_path(self):
        calls = []

        def fake_perform_chat(text, context, history):
            calls.append((text, context, history))
            body = {"answer": "比例项响应当前偏差，积分项消除累积偏差。",
                    "first_token_ms": 12, "total_ms": 34,
                    "used_search": False, "sources": []}
            return 200, json.dumps(body, ensure_ascii=False).encode("utf-8"), "application/json"

        self.addCleanup(lambda: None)
        from unittest.mock import patch
        with patch.object(gateway_server, "perform_chat", side_effect=fake_perform_chat):
            status, reply = self.chat("什么是PID控制")
            self.assertEqual(status, 200)
            self.assertEqual(reply["kind"], "reply")
            self.assertIn("比例项", reply["answer"])
            self.assertEqual(reply["plan_id"], "")
            self.assertEqual(reply["actions"], [])
            self.assertLessEqual(len(reply["speech"]), 48)
            self.assertEqual(len(calls), 1)

            self.chat("用一个例子解释一下")
            self.assertEqual(calls[1][2], [{"role": "user", "content": "什么是PID控制"},
                                           {"role": "assistant", "content": reply["answer"]}])
            self.post("/v1/cancel", {"plan_id": "", "reason": "home"})
            status, reply = self.chat("杭州今天天气怎么样")
            self.assertEqual(status, 200)
            self.assertEqual(reply["kind"], "reply")
            self.assertEqual(calls[2][2], [])
            self.assertIn("天气", calls[2][1])

    def test_health_reports_agent(self):
        with request.urlopen(f"http://127.0.0.1:{self.port}/health", timeout=5) as resp:
            health = json.loads(resp.read().decode("utf-8"))
        self.assertTrue(health["qiye_agent"]["available"])


if __name__ == "__main__":
    unittest.main()
