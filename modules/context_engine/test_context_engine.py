"""环境感知引擎的离线规则测试（只用合成记录）。"""

from __future__ import annotations

import json
import subprocess
import sys
import unittest
from pathlib import Path

from modules.context_engine.context_engine import ContextEngine

REPO_ROOT = Path(__file__).resolve().parents[2]
EXAMPLES = REPO_ROOT / "modules" / "contracts" / "examples"


def sample(ts: int, process="Code.exe", idle=0, fullscreen=False, **extra):
    data = {
        "ts": ts,
        "process": process,
        "idle_seconds": idle,
        "fullscreen": fullscreen,
    }
    data.update(extra)
    return data


def advance(engine, start, end, process="Code.exe", step=60, **extra):
    """按固定间隔喂入采样，避免把正常使用当成断档。"""
    last = None
    ts = start + step
    while ts <= end:
        last = engine.update(sample(ts, process, **extra))
        ts += step
    return last


class RuleTests(unittest.TestCase):
    def test_public_example(self):
        lines = (EXAMPLES / "input.jsonl").read_text(encoding="utf-8").splitlines()
        expected = [
            json.loads(line)
            for line in (EXAMPLES / "context.jsonl").read_text(encoding="utf-8").splitlines()
        ]
        engine = ContextEngine()
        actual = [engine.update(json.loads(line)) for line in lines if line.strip()]
        self.assertEqual(actual, expected)

    def test_idle_threshold_and_once(self):
        engine = ContextEngine()
        first = engine.update(sample(1000, "Code.exe", idle=0))
        self.assertEqual(first["activity"], "coding")
        self.assertEqual(first["events"], [])

        still = engine.update(sample(1010, "Code.exe", idle=299))
        self.assertEqual(still["activity"], "coding")
        self.assertEqual(still["events"], [])

        idle = engine.update(sample(1020, "Unknown.exe", idle=300))
        self.assertEqual(idle["activity"], "idle")
        self.assertEqual(idle["application"], "VSCode")
        self.assertEqual(idle["confidence"], 1)
        self.assertEqual(idle["events"], ["idle_started"])

        again = engine.update(sample(1030, None, idle=310))
        self.assertEqual(again["activity"], "idle")
        self.assertEqual(again["events"], [])

        back = engine.update(sample(1040, "Code.exe", idle=0))
        self.assertEqual(back["activity"], "coding")
        self.assertEqual(back["events"], ["returned"])

    def test_activity_change_and_unknown_transient(self):
        engine = ContextEngine()
        engine.update(sample(1000, "Code.exe"))
        unknown = engine.update(sample(1005, None))
        self.assertEqual(unknown["activity"], "unknown")
        self.assertEqual(unknown["application"], "Other")
        self.assertEqual(unknown["confidence"], 0)
        self.assertEqual(unknown["events"], [])

        recovery = engine.update(sample(1010, "Code.exe"))
        self.assertEqual(recovery["activity"], "coding")
        self.assertEqual(recovery["events"], [])

        changed = engine.update(sample(1020, "chrome.exe", fullscreen=True))
        self.assertEqual(changed["activity"], "entertainment")
        self.assertEqual(changed["application"], "Chrome")
        self.assertTrue(changed["fullscreen"])
        self.assertEqual(changed["events"], ["activity_changed"])

        repeat = engine.update(sample(1030, "chrome.exe", fullscreen=True))
        self.assertEqual(repeat["events"], [])

        other = engine.update(sample(1040, "Unknown.exe"))
        self.assertEqual(other["activity"], "unknown")
        self.assertEqual(other["application"], "Other")
        self.assertEqual(other["events"], [])

        study = engine.update(sample(1050, "Acrobat.exe"))
        self.assertEqual(study["activity"], "study")
        self.assertEqual(study["events"], ["activity_changed"])

    def test_unknown_first_then_known(self):
        engine = ContextEngine()
        engine.update(sample(1000, None))
        known = engine.update(sample(1010, "Code.exe"))
        self.assertEqual(known["events"], ["activity_changed"])

    def test_duplicate_and_backwards_timestamps(self):
        engine = ContextEngine()
        engine.update(sample(1000, "Code.exe"))
        eventful = engine.update(sample(1100, None, idle=300))
        self.assertEqual(eventful["events"], ["idle_started"])

        duplicate = engine.update(sample(1100, "Code.exe", idle=0))
        self.assertEqual(duplicate, dict(eventful, events=[]))

        backwards = engine.update(sample(900, "Code.exe", idle=0))
        self.assertEqual(backwards, dict(eventful, events=[]))

        later = engine.update(sample(1200, "Code.exe", idle=0))
        self.assertEqual(later["events"], ["returned"])
        self.assertEqual(later["active_minutes"], 0)

    def test_continuous_work_and_gap_reset(self):
        engine = ContextEngine()
        engine.update(sample(1000, "Code.exe"))
        advance(engine, 1000, 2740)
        at_30 = engine.update(sample(1000 + 1800, "Code.exe"))
        self.assertEqual(at_30["active_minutes"], 30)
        self.assertEqual(at_30["events"], ["continuous_work"])

        later = engine.update(sample(1000 + 1860, "Code.exe"))
        self.assertEqual(later["active_minutes"], 31)
        self.assertEqual(later["events"], [])

        # 间隔大于 60 秒视为断档：连续时长清零，重新累计到 30 分钟可再提醒一次。
        reset = engine.update(sample(1000 + 2000, "Code.exe"))
        self.assertEqual(reset["active_minutes"], 0)
        self.assertEqual(reset["events"], [])

        advance(engine, 1000 + 2000, 1000 + 3740)
        again = engine.update(sample(1000 + 3800, "Code.exe"))
        self.assertEqual(again["active_minutes"], 30)
        self.assertEqual(again["events"], ["continuous_work"])

    def test_category_switch_keeps_active_minutes(self):
        engine = ContextEngine()
        engine.update(sample(1000, "Code.exe"))
        advance(engine, 1000, 1240)
        first = engine.update(sample(1300, "Code.exe"))
        self.assertEqual(first["active_minutes"], 5)
        advance(engine, 1300, 1540, "Code.exe")
        switched = engine.update(sample(1600, "chrome.exe"))
        self.assertEqual(switched["activity"], "entertainment")
        self.assertEqual(switched["active_minutes"], 10)
        self.assertEqual(switched["events"], ["activity_changed"])

    def test_event_order_and_job_tracking(self):
        engine = ContextEngine()
        started = engine.update(sample(1000, "Code.exe", job="running"))
        self.assertEqual(started["events"], ["job_started"])

        same_job = engine.update(sample(1010, "Code.exe", job="running"))
        self.assertEqual(same_job["events"], [])

        advance(engine, 1010, 2750, "Code.exe", job="running")
        # 类别变化 → continuous_work → 进程变化
        combined = engine.update(sample(2800, "WinWord.exe", job="ended"))
        self.assertEqual(combined["activity"], "office")
        self.assertEqual(combined["active_minutes"], 30)
        self.assertEqual(
            combined["events"],
            ["activity_changed", "continuous_work", "job_ended"],
        )

        # 字段缺省保持上次进程状态，不推断退出。
        absent = engine.update(sample(2810, "WinWord.exe"))
        self.assertEqual(absent["events"], [])

        failed = engine.update(sample(2820, "WinWord.exe", job="failed"))
        self.assertEqual(failed["events"], ["job_failed"])

        restart = engine.update(sample(2830, "WinWord.exe", job="running"))
        self.assertEqual(restart["events"], ["job_started"])

    def test_fullscreen_does_not_infer_meeting_or_gaming(self):
        engine = ContextEngine()
        result = engine.update(sample(1000, "msedge.exe", fullscreen=True))
        self.assertEqual(result["activity"], "entertainment")
        self.assertEqual(result["application"], "Edge")
        self.assertTrue(result["fullscreen"])

    def test_category_statistics_exclude_idle_and_gaps(self):
        engine = ContextEngine()
        engine.update(sample(1000, "Code.exe"))
        engine.update(sample(1060, "Code.exe"))
        engine.update(sample(1120, "Code.exe"))
        engine.update(sample(1180, "Notepad.exe"))  # office
        engine.update(sample(1240, "Notepad.exe"))
        engine.update(sample(1300, "Notepad.exe", idle=300))  # idle 不计时
        engine.update(sample(1600, "Code.exe"))  # 间隔 300 秒断档，不计时
        engine.update(sample(1660, "Code.exe"))

        self.assertEqual(engine.category_minutes(), {"coding": 3.0, "office": 2.0})
        daily = engine.daily_category_minutes()
        self.assertEqual(len(daily), 1)
        self.assertEqual(next(iter(daily.values())), {"coding": 3.0, "office": 2.0})

    def test_invalid_input_rejected(self):
        engine = ContextEngine()
        with self.assertRaises(ValueError):
            engine.update({"ts": 1, "process": "Code.exe", "idle_seconds": 0})
        with self.assertRaises(ValueError):
            engine.update(sample(1, job="unknown"))
        with self.assertRaises(ValueError):
            engine.update(sample(-1))


class PackagingTests(unittest.TestCase):
    def test_replay_import_does_not_load_sampler(self):
        code = (
            "import sys; import modules.context_engine.context_engine; "
            "print('modules.context_engine.sampler' in sys.modules)"
        )
        proc = subprocess.run(
            [sys.executable, "-c", code],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            check=True,
        )
        self.assertEqual(proc.stdout.strip(), "False")

    def test_cli_default_replay_matches_examples(self):
        proc = subprocess.run(
            [sys.executable, "-m", "modules.context_engine.context_engine"],
            cwd=str(REPO_ROOT),
            capture_output=True,
            text=True,
            check=True,
        )
        actual = [json.loads(line) for line in proc.stdout.splitlines() if line.strip()]
        expected = [
            json.loads(line)
            for line in (EXAMPLES / "context.jsonl").read_text(encoding="utf-8").splitlines()
        ]
        self.assertEqual(actual, expected)


if __name__ == "__main__":
    unittest.main()
