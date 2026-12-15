"""Offline plan and USB checks. The host C++ harness is optional."""
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import threading
import time
import unittest
from unittest.mock import patch

import qiye_agent as agent
import pc_companion as pc

HARNESS = Path(__file__).parent / ".debug-tools/zig-cache/test-agent.exe"


def response(*steps):
    args = json.dumps({"steps": steps})
    call = {"function": {"name": "desk_plan", "arguments": args}}
    return io.BytesIO(json.dumps({"choices": [{"message": {"tool_calls": [call]}}]}).encode())


class TestAgent(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        local = patch.dict(os.environ, LOCALAPPDATA=folder.name)
        local.start()
        self.addCleanup(local.stop)
        self.db = pc.database()
        self.addCleanup(self.db.close)
        self.session = agent.Session()
        self.summary = b"@QM3|21000|1|1|10|0|0|0|3|0|0|0|0|0|0|0|0\n"
        pc.receive_summary(self.db, self.summary)

    def ask(self, *steps):
        with patch("agent_actions.urlopen", return_value=response(*steps)) as request:
            result = self.session.ask("还有几件待办，十分钟后提醒我交作业，再开始专注", self.db, agent.Model("demo"))
            payload = json.loads(request.call_args.args[0].data)
            self.assertEqual(payload["tools"][0]["function"]["name"], "desk_plan")
            self.assertEqual(len(payload["messages"]), 2)
            return result

    def test_preview(self):
        task = dict(name="add_task", title="交作业@图书馆|三楼", delay_minutes=10)
        result = self.ask(dict(name="get_tasks"), task, task, dict(name="start_focus", minutes=25))
        self.assertIn("3 件待办", result)
        self.assertEqual(len(self.session.pending), 2)
        _, _, due, title = self.session.pending[0].payload.split("|")
        self.assertAlmostEqual(int(due) - time.time(), 600, delta=2)
        self.assertEqual(bytes.fromhex(title).decode(), task["title"])
        self.assertFalse(pc.next_command(self.db))
        self.session.ask("还有多少待办", self.db)
        self.assertFalse(self.session.pending)
        pc.receive_summary(self.db, self.summary.replace(b"QM3", b"QM2"))
        self.assertIn("只支持查询", self.ask(task))
        self.assertFalse(self.session.pending)

    def test_invalid(self):
        for step in (dict(name="start_focus", minutes=121),
                     dict(name="add_task", title="过期", remind_at="2020-03-03 12:00"),
                     dict(name="unsupported")):
            self.ask(dict(name="start_focus", minutes=10), step)
            self.assertFalse(self.session.pending)

    @unittest.skipUnless(HARNESS.exists(), "Compile .debug-tools/test-agent.cpp to run USB simulation")
    def test_usb(self):
        stop = threading.Event()
        def bridge():
            db = pc.database()
            try:
                with subprocess.Popen([str(HARNESS)], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as board:
                    while not stop.wait(0.01):
                        frame = pc.next_command(db)
                        if frame:
                            board.stdin.write(frame)
                            board.stdin.flush()
                            pc.receive_summary(db, board.stdout.readline())
            finally:
                db.close()

        thread = threading.Thread(target=bridge)
        thread.start()
        try:
            task = dict(name="add_task", title="交作业@图书馆|三楼", remind_at="2037-12-01 15:00")
            start = dict(name="start_focus", minutes=25)
            self.ask(task, start)
            self.assertEqual(self.session.execute(self.db).count("已执行"), 2)
            self.assertIn("没有待确认", self.session.execute(self.db))
            self.ask(start, task)
            self.assertIn("后续操作已停止", self.session.execute(self.db))
            for name in ("pause_focus", "resume_focus"):
                self.ask(dict(name=name))
                self.assertIn("已执行", self.session.execute(self.db))
            self.assertEqual(self.db.execute("SELECT count(*) FROM commands").fetchone()[0], 0)
        finally:
            stop.set()
            thread.join()


if __name__ == "__main__":
    unittest.main()
