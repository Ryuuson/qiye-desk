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
            return result.text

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


class TestContextFeedback(unittest.TestCase):
    """Replay computer-side context reports without a serial port or real activity."""

    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        local = patch.dict(os.environ, LOCALAPPDATA=folder.name)
        local.start()
        self.addCleanup(local.stop)
        self.db = pc.database()
        self.addCleanup(self.db.close)

    def context_rows(self):
        base = dict(version="1.0", mode="live", application="Zoom", idle_seconds=0,
                    fullscreen=False, active_minutes=30, confidence=1)
        rows = []

        def add(ts, activity, events):
            rows.append(json.dumps(dict(base, ts=ts, activity=activity, events=events,
                                        application="Zoom" if activity == "meeting" else "VSCode")))

        add(1000, "meeting", ["job_started"])
        add(1020, "meeting", [])
        add(1040, "meeting", ["job_started"])
        add(1200, "meeting", ["continuous_work", "job_started"])
        add(1210, "meeting", ["job_ended"])
        add(1230, "meeting", ["job_ended"])
        add(1300, "coding", ["activity_changed"])
        add(1320, "coding", [])
        return rows

    def test_meeting_replay_dedups_task_and_keeps_waiting_task(self):
        pc.report(self.db, "codex-session", "Codex", "waiting")
        records = list(pc.context_records(self.context_rows(), live=False))
        reported = []
        original = pc.report

        def track(db, *args, **kwargs):
            reported.append((args[0], args[1], args[2]))
            return original(db, *args, **kwargs)

        with patch.object(pc, "Thread"):
            reader = pc.ContextReader(iter(()))
        rules = pc.NoticePolicy()
        emitted = []
        for index, record in enumerate(records):
            stamp = 100.0 + index * 1.5
            reader.inbox.append((stamp, *record))
            with patch.object(pc.time, "monotonic", return_value=stamp), \
                    patch.object(pc, "report", side_effect=track):
                frame = reader.frame(self.db)
                emitted.append(rules.decide(frame, stamp))

        watch_states = [state for _key, source, state in reported if source == "Watch"]
        self.assertEqual(watch_states, ["running", "done"])
        self.assertEqual(emitted[0], b"@QF|1\n")
        self.assertEqual(emitted[6], b"@QF|0\n")
        self.assertTrue(all(b"@QR|30" not in frame for frame in emitted))
        self.assertEqual(self.db.execute("SELECT count(*) FROM jobs WHERE id='context:watch'").fetchone()[0], 1)
        self.assertEqual(self.db.execute("SELECT state FROM jobs WHERE id='context:watch'").fetchone()[0],
                         pc.STATES.index("done"))
        state, _elapsed, source = pc.task(self.db)
        self.assertEqual((state, source), (2, "Codex"))
        self.assertFalse(reader.watching)

    def test_focus_quiet_drops_stale_rest_reminder_on_release(self):
        rules = pc.NoticePolicy()
        frames = []
        for now in (100.0, 102.0, 104.0):
            rules.observe_timer(1, now)
            frames.append(rules.decide(b"@QF|0\n@QR|30\n", now))
        self.assertEqual(frames, [b"@QF|1\n"] * 3)
        rules.observe_timer(0, 106.0)
        released = rules.decide(b"@QF|0\n", 106.0)
        self.assertEqual(released, b"@QF|0\n")
        self.assertNotIn(b"@QR", released)
        self.assertFalse(rules.quiet)
        # Repeated fullscreen/meeting policy frames stay quiet without a stale cue.
        meeting = pc.NoticePolicy()
        self.assertEqual(meeting.decide(b"@QF|1\n@QC|meeting\n", 0.0), b"@QF|1\n@QC|meeting\n")
        self.assertEqual(meeting.decide(b"@QF|1\n@QC|meeting\n", 2.0), b"@QF|1\n@QC|meeting\n")
        self.assertEqual(meeting.decide(b"@QF|0\n", 4.0), b"@QF|0\n")

    def test_delayed_watch_result_survives_fresh_policy_without_replaying_rest(self):
        for result in ("done", "failed"):
            with self.subTest(result=result), patch.object(pc, "Thread"):
                reader = pc.ContextReader(iter(()))
                reader.inbox.extend([
                    (1.0, b"@QF|1\n", False, ["running"]),
                    (3.0, b"@QF|0\n", True, [result]),
                    (9.0, b"@QF|0\n", False, []),
                ])
                with patch.object(pc.time, "monotonic", return_value=10.0), \
                        patch.object(pc.time, "time", return_value=100.0):
                    self.assertEqual(reader.frame(self.db), b"@QF|0\n")
                    self.assertEqual(pc.task(self.db), (pc.STATES.index(result), 2, "Watch"))
                with patch.object(pc.time, "time", return_value=184.0):
                    self.assertEqual(pc.task(self.db)[0], 0)

    def test_stale_context_drops_reminder_but_keeps_waiting_task(self):
        pc.report(self.db, "codex-wait", "Codex", "waiting")
        with patch.object(pc, "Thread"):
            reader = pc.ContextReader(iter(()))
        reader.inbox.append((0.0, b"@QF|0\n", True, ["running"]))
        with patch.object(pc.time, "monotonic", return_value=10.0):
            frame = reader.frame(self.db)
        self.assertEqual(frame, b"")
        self.assertIsNone(self.db.execute("SELECT state FROM jobs WHERE id='context:watch'").fetchone())
        state, _elapsed, source = pc.task(self.db)
        self.assertEqual((state, source), (2, "Codex"))


class Device:
    """Mirror the firmware's state/source change filter for simulated USB frames."""
    def __init__(self):
        self.state, self.source, self.events = 0, "", []

    def poll(self, db):
        state, _seconds, source = pc.task(db)
        if state == self.state and source == self.source:
            return False
        self.state, self.source = state, source
        if state >= 2:
            self.events.append((state, source))
            return True
        return False


class TestWorkbenchEvents(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        local = patch.dict(os.environ, LOCALAPPDATA=folder.name)
        local.start()
        self.addCleanup(local.stop)
        self.db = pc.database()
        self.addCleanup(self.db.close)

    def hook(self, name, session="s1", **extra):
        pc.hook(self.db, {"hook_event_name": name, "session_id": session, **extra})

    def test_duplicate_events_and_session_end(self):
        device = Device()
        for name in ("UserPromptSubmit", "PermissionRequest", "PermissionRequest",
                     "PostToolUse", "Stop", "Stop"):
            self.hook(name)
            device.poll(self.db)
        self.assertEqual(device.events, [(2, "Codex"), (3, "Codex")])
        self.assertEqual(pc.task(self.db)[0], 3)
        self.hook("SessionEnd")
        device.poll(self.db)
        self.assertEqual(pc.task(self.db), (0, 0, "AI"))
        self.assertEqual(device.events, [(2, "Codex"), (3, "Codex")])

    def test_waiting_cleared_on_session_end_and_unknown_ignored(self):
        self.hook("UserPromptSubmit")
        self.hook("PermissionRequest")
        self.assertEqual(pc.task(self.db)[0], 2)
        self.hook("SessionEnd")
        self.assertEqual(pc.task(self.db), (0, 0, "AI"))
        for name in ("SessionStart", "PreCompact", "PostCompact", "SubagentStart"):
            self.hook(name)
        self.assertEqual(pc.task(self.db), (0, 0, "AI"))

    def test_old_done_not_replayed_after_other_session_ends(self):
        device = Device()
        self.hook("UserPromptSubmit", "a")
        self.hook("Stop", "a")
        device.poll(self.db)
        self.assertEqual(device.events, [(3, "Codex")])
        self.hook("UserPromptSubmit", "b")
        device.poll(self.db)
        self.hook("PermissionRequest", "b")
        device.poll(self.db)
        self.hook("SessionEnd", "b")
        device.poll(self.db)
        self.assertEqual(pc.task(self.db), (0, 0, "AI"))
        self.assertEqual(device.events, [(3, "Codex"), (2, "Codex")])

    def test_reconnect_preserves_active_sessions_and_manual_reports(self):
        pc.report(self.db, "manual:Build", "Build", "done")
        pc.report(self.db, "manual:Codex", "Codex", "done")
        self.hook("UserPromptSubmit", "a")
        self.hook("PermissionRequest", "b")
        self.hook("Stop", "c")
        self.hook("Interrupt", "d")
        pc.clear_finished_hooks(self.db)
        self.assertEqual(pc.task(self.db)[0], 2)
        self.hook("SessionEnd", "b")
        self.assertEqual(pc.task(self.db)[0], 1)
        self.hook("SessionEnd", "a")
        rows = self.db.execute("SELECT id,state FROM jobs").fetchall()
        self.assertCountEqual(rows, [("manual:Build", 3), ("manual:Codex", 3)])

    def test_config_includes_session_end(self):
        output = io.StringIO()
        with patch("sys.stdout", output):
            pc.config()
        hooks = json.loads(output.getvalue())["hooks"]
        self.assertIn("SessionEnd", hooks)
        self.assertEqual(set(hooks), set(pc.EVENTS))


if __name__ == "__main__":
    unittest.main()
