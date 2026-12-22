"""栖页环境感知引擎（B 模块）规则实现。

本文件只做纯规则处理：导入、回放都不会初始化 Windows 采集器，也不会读取真实机器。
实时采集放在同目录的 sampler.py，仅由命令行显式 --live 延迟导入。
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import time
from collections import defaultdict
from pathlib import Path
from typing import Any

VERSION = "1.0"
MODE_VALUES = ("replay", "live")
ACTIVITY_VALUES = (
    "coding",
    "study",
    "office",
    "entertainment",
    "meeting",
    "gaming",
    "idle",
    "unknown",
)
KNOWN_ACTIVITIES = frozenset(
    ("coding", "study", "office", "entertainment", "meeting", "gaming")
)
JOB_VALUES = ("running", "ended", "failed")
JOB_EVENTS = {
    "running": "job_started",
    "ended": "job_ended",
    "failed": "job_failed",
}
ALIAS_PATTERN = re.compile(r"^[A-Za-z0-9][A-Za-z0-9 ._-]{0,23}$")

MODULE_DIR = Path(__file__).resolve().parent
CONFIG_PATH = MODULE_DIR / "mapping.json"
REPO_ROOT = MODULE_DIR.parents[1]
DEFAULT_REPLAY = REPO_ROOT / "modules" / "contracts" / "examples" / "input.jsonl"


def normalize_process(process: Any) -> str | None:
    """把进程名归一成小写基名；空值或非字符串返回 None。"""
    if not isinstance(process, str):
        return None
    name = process.strip().strip('"')
    if not name:
        return None
    name = name.replace("/", "\\").rsplit("\\", 1)[-1]
    return name.lower() or None


def load_config(path: Path | str | None = None) -> tuple[dict[str, Any], dict[str, dict[str, Any]]]:
    """读取 mapping.json，校验别名、类别和置信度。"""
    config_path = Path(path) if path is not None else CONFIG_PATH
    data = json.loads(config_path.read_text(encoding="utf-8"))
    if not isinstance(data, dict):
        raise ValueError("mapping.json: top level must be an object")
    settings = dict(data.get("settings", {}))
    for key in (
        "idle_threshold_seconds",
        "continuous_work_minutes",
        "gap_reset_seconds",
        "fullscreen_tolerance_px",
    ):
        if key in settings:
            value = settings[key]
            if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
                raise ValueError(f"mapping.json: {key} must be a positive integer")
    raw_apps = data.get("apps", {})
    if not isinstance(raw_apps, dict):
        raise ValueError("mapping.json: apps must be an object")
    apps: dict[str, dict[str, Any]] = {}
    for process, rule in raw_apps.items():
        key = normalize_process(process)
        if not key or not isinstance(rule, dict):
            raise ValueError(f"mapping.json: invalid application entry {process!r}")
        alias = rule.get("alias")
        activity = rule.get("activity")
        confidence = rule.get("confidence", 1)
        if not isinstance(alias, str) or not ALIAS_PATTERN.match(alias):
            raise ValueError(f"mapping.json: invalid alias for {process!r}: {alias!r}")
        if activity not in KNOWN_ACTIVITIES:
            raise ValueError(f"mapping.json: invalid activity for {process!r}: {activity!r}")
        if (
            isinstance(confidence, bool)
            or not isinstance(confidence, (int, float))
            or not 0 <= confidence <= 1
        ):
            raise ValueError(f"mapping.json: invalid confidence for {process!r}: {confidence!r}")
        apps[key] = {
            "alias": alias,
            "activity": activity,
            "confidence": confidence,
        }
    return settings, apps


class ContextEngine:
    """把一条环境采样转成 v1.0 快照，并维护事件与计时状态。"""

    def __init__(self, mode: str = "replay", config_path: str | Path | None = None) -> None:
        if mode not in MODE_VALUES:
            raise ValueError(f"mode must be one of {MODE_VALUES}")
        self.mode = mode
        settings, apps = load_config(config_path)
        self._idle_threshold = int(settings.get("idle_threshold_seconds", 300))
        self._continuous_minutes = int(settings.get("continuous_work_minutes", 30))
        self._gap_reset = int(settings.get("gap_reset_seconds", 60))
        self.fullscreen_tolerance = int(settings.get("fullscreen_tolerance_px", 2))
        self._apps = apps
        self._reset_state()

    def _reset_state(self) -> None:
        self._initialized = False
        self._last_ts: int | None = None
        self._last_snapshot: dict[str, Any] | None = None
        self._was_idle = False
        self._reported_activity: str | None = None
        self._last_known_activity: str | None = None
        self._last_known_alias: str | None = None

        self._active_seconds = 0
        self._continuous_work_sent = False
        self._last_job: str | None = None

        self._category_seconds: dict[str, float] = defaultdict(float)
        self._daily_seconds: dict[str, dict[str, float]] = defaultdict(
            lambda: defaultdict(float)
        )

    @staticmethod
    def _validate_sample(sample: Any) -> None:
        if not isinstance(sample, dict):
            raise ValueError("sample must be a JSON object")
        ts = sample.get("ts")
        if isinstance(ts, bool) or not isinstance(ts, int) or ts < 0:
            raise ValueError("ts must be a non-negative integer")
        process = sample.get("process")
        if process is not None and not isinstance(process, str):
            raise ValueError("process must be a string or null")
        idle_seconds = sample.get("idle_seconds")
        if (
            isinstance(idle_seconds, bool)
            or not isinstance(idle_seconds, int)
            or idle_seconds < 0
        ):
            raise ValueError("idle_seconds must be a non-negative integer")
        if not isinstance(sample.get("fullscreen"), bool):
            raise ValueError("fullscreen must be a boolean")
        job = sample.get("job")
        if job is not None and job not in JOB_VALUES:
            raise ValueError("job must be running, ended, failed or absent")

    def update(self, sample: dict[str, Any]) -> dict[str, Any]:
        """处理一条采样，返回符合 context.schema.json 的字典。"""
        self._validate_sample(sample)
        ts = sample["ts"]
        process = sample.get("process")
        idle_seconds = sample["idle_seconds"]
        fullscreen = sample["fullscreen"]
        job = sample.get("job")

        # 重复或逆序时间戳：返回上一次快照并清空事件，不倒退内部时钟。
        if self._last_snapshot is not None and ts <= self._last_ts:
            previous = dict(self._last_snapshot)
            previous["events"] = []
            return previous

        first = not self._initialized
        gap = 0 if first else ts - (self._last_ts if self._last_ts is not None else ts)
        gap_reset = (not first) and gap > self._gap_reset

        rule = self._apps.get(normalize_process(process) or "")
        idle = idle_seconds >= self._idle_threshold

        if idle:
            activity = "idle"
            confidence = 1
            if rule is not None:
                application = rule["alias"]
                self._last_known_alias = application
            else:
                application = self._last_known_alias or "Other"
        elif rule is not None:
            activity = rule["activity"]
            application = rule["alias"]
            confidence = rule["confidence"]
            self._last_known_alias = application
        else:
            activity = "unknown"
            application = "Other"
            confidence = 0

        events: list[str] = []
        if not first:
            if idle:
                if not self._was_idle:
                    events.append("idle_started")
            elif self._was_idle:
                events.append("returned")
            elif activity != "unknown":
                # 短暂 unknown 不产生切换提示；恢复原类别时也不重复提示。
                previous_category = self._last_known_activity
                if previous_category is None or previous_category != activity:
                    events.append("activity_changed")

        if not idle and activity != "unknown":
            self._last_known_activity = activity

        if gap_reset:
            self._active_seconds = 0
            self._continuous_work_sent = False

        if idle:
            self._active_seconds = 0
            self._continuous_work_sent = False
            active_minutes = 0
        else:
            if first or self._was_idle:
                self._active_seconds = 0
            elif not gap_reset:
                self._active_seconds += gap
            active_minutes = int(self._active_seconds // 60)
            if (
                not self._continuous_work_sent
                and active_minutes >= self._continuous_minutes
            ):
                events.append("continuous_work")
                self._continuous_work_sent = True

        # 分类累计时长：只记录已知类别的有效时间段，空闲与断档不计入。
        if (
            not first
            and not gap_reset
            and gap > 0
            and not self._was_idle
            and activity in KNOWN_ACTIVITIES
        ):
            self._category_seconds[activity] += gap
            day = time.strftime("%Y-%m-%d", time.localtime(ts))
            self._daily_seconds[day][activity] += gap

        if job is not None and job != self._last_job:
            events.append(JOB_EVENTS[job])
            self._last_job = job

        snapshot = {
            "version": VERSION,
            "ts": ts,
            "mode": self.mode,
            "activity": activity,
            "application": application,
            "idle_seconds": idle_seconds,
            "fullscreen": fullscreen,
            "active_minutes": active_minutes,
            "confidence": confidence,
            "events": events,
        }
        self._initialized = True
        self._last_ts = ts
        self._last_snapshot = snapshot
        self._was_idle = idle
        self._reported_activity = activity
        return dict(snapshot, events=list(events))

    # B07 / B09 的统计只通过方法读取，不改变实时 JSON 协议。
    def category_minutes(self) -> dict[str, float]:
        return {
            category: round(seconds / 60.0, 3)
            for category, seconds in sorted(self._category_seconds.items())
        }

    def daily_category_minutes(self) -> dict[str, dict[str, float]]:
        return {
            day: {
                category: round(seconds / 60.0, 3)
                for category, seconds in sorted(categories.items())
            }
            for day, categories in sorted(self._daily_seconds.items())
        }

    def stats(self) -> dict[str, Any]:
        return {
            "category_minutes": self.category_minutes(),
            "daily_category_minutes": self.daily_category_minutes(),
        }


# ---------------------------------------------------------------------------
# 命令行
# ---------------------------------------------------------------------------


def _emit(record: dict[str, Any], output_file) -> None:
    line = json.dumps(record, ensure_ascii=False, separators=(",", ":"))
    sys.stdout.write(line + "\n")
    sys.stdout.flush()
    if output_file is not None:
        output_file.write(line + "\n")
        output_file.flush()


def _run_replay(path: str, engine: ContextEngine, output_file) -> None:
    if path == "-":
        stream = sys.stdin
        should_close = False
    else:
        stream = open(path, "r", encoding="utf-8-sig")
        should_close = True
    try:
        for lineno, raw in enumerate(stream, 1):
            line = raw.strip()
            if not line:
                continue
            try:
                sample = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValueError(f"{path}:{lineno}: JSON 格式错误: {exc}") from exc
            try:
                record = engine.update(sample)
            except ValueError as exc:
                raise ValueError(f"{path}:{lineno}: {exc}") from exc
            _emit(record, output_file)
    finally:
        if should_close:
            stream.close()


def _run_live(args: argparse.Namespace, engine: ContextEngine, output_file) -> None:
    try:
        from .sampler import JobWatcher, WindowsSampler
    except ImportError:  # 允许直接以脚本方式运行 context_engine.py
        from sampler import JobWatcher, WindowsSampler

    sampler = WindowsSampler(tolerance_px=engine.fullscreen_tolerance)
    watcher = JobWatcher(args.watch_pid) if args.watch_pid is not None else None
    try:
        while True:
            sample = sampler.snapshot()
            if watcher is not None:
                state = watcher.job_state()
                if state is not None:
                    sample["job"] = state
            record = engine.update(sample)
            _emit(record, output_file)
            if args.once:
                break
            time.sleep(args.interval)
    finally:
        if watcher is not None:
            watcher.close()


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="python -m modules.context_engine.context_engine",
        description="栖页环境感知引擎：默认回放四行公共样例，只有 --live 才读取本机信号。",
    )
    parser.add_argument(
        "--replay",
        nargs="?",
        const="__default__",
        metavar="PATH",
        help="按行回放 JSONL；省略 PATH 时使用公共四行样例，- 表示标准输入",
    )
    parser.add_argument(
        "--live",
        action="store_true",
        help="显式启动 Windows 实时采集",
    )
    parser.add_argument(
        "--once",
        action="store_true",
        help="实时模式只采样一次",
    )
    parser.add_argument(
        "--interval",
        type=float,
        default=2.0,
        metavar="SECONDS",
        help="实时采样间隔，默认 2 秒",
    )
    parser.add_argument(
        "--watch-pid",
        type=int,
        metavar="PID",
        help="实时模式跟踪指定进程的开始与退出",
    )
    parser.add_argument(
        "--output",
        metavar="PATH",
        help="同时把快照 JSONL 写入指定本地文件（可选）",
    )
    return parser


def main(argv: list[str] | None = None) -> int:
    if hasattr(sys.stderr, "reconfigure"):
        try:
            sys.stderr.reconfigure(errors="replace")
        except Exception:
            pass
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.live and args.replay is not None:
        parser.error("--live 与 --replay 不能同时使用")
    if not args.live and (args.once or args.watch_pid is not None):
        parser.error("--once 和 --watch-pid 只用于 --live")
    if args.watch_pid is not None and args.watch_pid <= 0:
        parser.error("--watch-pid 必须为正整数")
    if args.interval <= 0:
        parser.error("--interval 必须大于 0")
    if args.live and sys.platform != "win32":
        parser.error("实时采集仅支持 Windows")

    engine = ContextEngine("live" if args.live else "replay")
    output_file = None
    if args.output:
        output_file = open(args.output, "w", encoding="utf-8")
    try:
        if args.live:
            _run_live(args, engine, output_file)
        else:
            path = str(DEFAULT_REPLAY) if args.replay in (None, "__default__") else args.replay
            _run_replay(path, engine, output_file)
    except (OSError, ValueError, RuntimeError) as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print("已停止采集。", file=sys.stderr)
        return 0
    finally:
        if output_file is not None:
            output_file.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
