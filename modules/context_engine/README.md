# B · 环境感知引擎

在 Windows 电脑上生成 v1.0 环境快照，供整合端决定提醒与静默。规则实现与系统采集分开：
`context_engine.py` 是纯规则，导入和回放都不会读取本机状态；`sampler.py` 只在显式
`--live` 时加载。运行时只用 Python 3.10+ 标准库。

## 启动

命令均从仓库根目录执行。

```powershell
# 回放公共四行样例（默认）
python -m modules.context_engine.context_engine

# 只读一次本机状态
python -m modules.context_engine.context_engine --live --once

# 每 2 秒采样，Ctrl+C 退出
python -m modules.context_engine.context_engine --live --interval 2

# 跟踪自己启动的测试进程
python -m modules.context_engine.context_engine --live --watch-pid 1234

# 可选：同时把快照写入本地文件
python -m modules.context_engine.context_engine --live --interval 2 --output snapshots.jsonl
```

`start.bat` 默认回放；`start.bat once` 采一次；`start.bat live` 连续采集。也可以双击或运行：

```powershell
.\modules\context_engine\start.bat
```

回放自测（需要 `modules/contracts/check.py` 的依赖，见 `requirements.txt`）：

```powershell
python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl | python modules/contracts/check.py replay
```

## 行为摘要

- 应用按 `mapping.json` 的进程基名（不区分大小写）映射到公开别名和类别。`Code.exe` → `VSCode` / `coding`；
  未映射或读不到进程时输出 `Other` / `unknown`、`confidence` 为 0。空闲达到 300 秒输出 `idle`，
  保留已知应用别名，`confidence` 为 1。
- 首条记录只建立基线。非空闲转空闲发一次 `idle_started`，空闲转非空闲发一次 `returned`；
  非空闲之间类别变化发 `activity_changed`。短暂读不到进程输出的 `unknown` 不产生切换提示，
  恢复原类别也不重复提示。
- `active_minutes` 是连续非空闲使用的整分钟，切换应用类别继续累计；进入空闲或相邻采样间隔
  超过 60 秒时清零。连续使用首次达到 30 分钟发一次 `continuous_work`。
- 重复或逆序时间戳返回上一次快照并清空 `events`，不倒退内部时钟。
- 可选的 `job` 字段（`running` / `ended` / `failed`）分别触发 `job_started` / `job_ended` /
  `job_failed`，同一状态只报一次；读不到进程时不推断退出。实时模式 `--watch-pid` 只有在确认
  取得非零退出码时才报 `job_failed`，退出码未知只报 `job_ended`。
- 事件顺序固定为：类别/空闲变化 → `continuous_work` → 进程变化。全屏与会议分开输出，
  浏览器全屏不会被归为游戏或会议。
- 浏览器、终端、DingTalk 按应用做了默认归类，未采集窗口标题，无法进一步细分，因此
  `confidence` 分别记为 0.7 / 0.6。其余明确映射为 1，未知为 0；该分数是规则匹配分，
  不代表预测准确率。

## 按类别统计（B07 / B09 选做）

快照 JSON 字段保持不变；累计时长通过引擎方法读取：

```python
from modules.context_engine.context_engine import ContextEngine

engine = ContextEngine()
for sample in samples:
    engine.update(sample)
print(engine.category_minutes())          # {"coding": 3.0, ...}
print(engine.daily_category_minutes())    # {"2026-12-15": {"coding": 3.0}, ...}
```

只累计已知类别的有效时间段，空闲、`unknown` 和采样断档不计入；日期按采样时间戳的本地日期汇总。

## 隐私与边界

仅在前台窗口变化时读取进程基名、系统空闲秒数、窗口与显示器的矩形关系；不读取按键内容、
窗口标题、命令行、浏览历史、文件名、截图、音频或用户标识。不常驻、不自启、不上传。
不接串口、不改数据库、不调用模型。

## 自测

```powershell
python -m unittest modules.context_engine.test_context_engine -v
```

已知限制：全屏判定要求前台窗口不是最小化/最大化，且窗口矩形覆盖所在显示器矩形（容差 2 像素）；
部分无边框全屏实现若同时被系统标记为最大化，可能被当作普通最大化。
