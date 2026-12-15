# B · 环境感知引擎开发参考

以下可用作 AI 提示词参考。按当前进度选一段即可。已有实现可以直接跳到对应阶段。命令从仓库根目录执行。

[任务单](TASKS.md) · [接口 v1.0](INTERFACE.md) · [输入样例](../contracts/examples/input.jsonl) · [预期输出](../contracts/examples/context.jsonl) · [快速自测](ACCEPTANCE.md)

## B04、B05 · 先用四条样例跑通规则

```text
请先读 modules/context_engine/ 下的 TASKS.md 和 INTERFACE.md，检查已有代码，保留已完成部分。只在该模块内用 Python 3.10+ 实现 ContextEngine().update(sample) 和 --replay。回放不调用 Windows API，不等待真实时间。每条输入立即输出一行 v1.0 JSON，说明信息写到标准错误。

先让 Code.exe 映射到 VSCode 和 coding，未知应用用 Other 和 unknown。空闲达到 300 秒转 idle，保留应用别名。第一条建立基线，进入空闲和返回各发一次事件。用下面的命令运行，和 modules/contracts/examples/context.jsonl 对照。事件依次应为 []、["idle_started"]、[]、["returned"]。如果不同，找出第一条差异并修复。

python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl
```

## B01–B04 · Windows 实时采集

```text
请在 modules/context_engine 中按 INTERFACE.md 实现 --live --once 和 --live --interval 2，沿用回放的 update(sample)。仅在显式启动实时模式后采集。读取前台程序名、系统空闲秒数和窗口与所在显示器的边界，区分普通最大化与全屏。不要采集按键内容、窗口标题或截图，输出只用公开应用别名。

按接口做应用分类，会议应用可以是窗口模式，浏览器全屏也不自动归为会议或游戏。明确映射和空闲的 confidence 为 1，无法判断为 0。切换两个应用并试一次全屏，说明 activity、fullscreen 和 events 各自如何变化。补齐依赖说明与 start.bat，默认回放，提醒策略和串口交给整合端。
```

## B06 · 跟踪指定进程

```text
请在 modules/context_engine 内按 INTERFACE.md 为实时模式增加 --watch-pid，回放复用同一套 job 事件规则。只跟踪指定的测试程序。运行开始发 job_started，确认退出发 job_ended，明确取得非零退出码才发 job_failed。暂时读不到进程时不要推断退出。同一状态持续多个采样周期只报一次。

用自己启动的普通测试程序试一次启动和关闭，说明如何指定 PID 以及事件出现的顺序。保留 v1.0 输出格式，不增加弹窗和设备控制。
```

## B07、B08 · 活动统计与提醒去重

```text
请核对 modules/context_engine/INTERFACE.md，在现有 update(sample) 内区分分类累计时长和连续使用时长。使用输入时间戳，切换应用类别可继续累计连续时长，空闲或相邻采样间隔超过 60 秒时重置连续计时，不把断档计入分类用时。连续工作首次满 30 分钟发 continuous_work，持续同一段工作时不重复。遵循接口规定的事件顺序，保持 v1.0 字段不变。

用每 60 秒一个采样点的合成序列模拟 31 分钟工作，再进入空闲并恢复。说明第 29、30、31 分钟与返回时的 active_minutes 和 events。不需要真实等待或上传个人活动记录。
```

## 需要一次提供完整背景时

在仓库根目录运行 `python modules/contracts/brief.py B`，可把任务、接口、开发约定、提示词及样例合并到 `modules/context_engine/out/brief-B.txt`。文件只含说明和样例，已有源码需另行提供。此步骤可选。
