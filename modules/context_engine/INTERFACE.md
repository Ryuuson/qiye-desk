# B · 环境快照接口 v1.0

## 对外入口

提供 `from modules.context_engine.context_engine import ContextEngine`。实例无参构造，`update(sample)` 接收一条模拟或采集记录，返回一个符合 [context.schema.json](../contracts/context.schema.json) 的字典。无参实例默认 replay，真实采集入口显式使用 `ContextEngine(mode="live")`。导入模块不采集、不联网、不写文件。

```powershell
python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl
python -m modules.context_engine.context_engine --live --once
python -m modules.context_engine.context_engine --live --interval 2
python -m modules.context_engine.context_engine --live --watch-pid 1234
```

最后一行的 PID 要换成本人启动的普通测试程序。第一轮完成前三行。回放按输入顺序立即处理，不等待真实时间。真实模式默认每 2 秒采样，Ctrl+C 退出。标准输出每行一条 UTF-8 JSON，即时刷新。诊断信息写标准错误。P1 支持 `--output 路径` 时可将日志写入指定本地文件，该选项为可选项。

## 输入

[四行输入样例](../contracts/examples/input.jsonl)。ts 为非负整数 Unix 秒，process 为本机进程基名或 null，idle_seconds 为非负整数，fullscreen 为布尔值。回放中的 process 只用公开测试名。P1 可选输入 job，枚举 running、ended、failed，缺省表示没有跟踪信号。

## 输出

所有字段必填，不能附带原始数据。[四行预期结果](../contracts/examples/context.jsonl) 对应上述输入。

| 字段 | 约定 |
| --- | --- |
| version、ts、mode | 固定字符串 `1.0`、原采样时间、live 或 replay |
| activity | coding、study、office、entertainment、meeting、gaming、idle 或 unknown |
| application | 配置中的展示别名，限 1 至 24 个 ASCII 字母、数字、空格、点、下划线、短横线，首位字母或数字。Code.exe 映射为 VSCode，未知用 Other |
| idle_seconds、fullscreen | 保留当前空闲秒数与全屏标志。全屏不等于游戏或会议 |
| active_minutes | 连续非空闲使用的整分钟，首次采样为 0，进入空闲或断档后归零 |
| confidence | 0 到 1 的规则匹配分。明确映射和系统空闲为 1，无法判断为 0。模糊匹配可用中间值并解释。该分数不代表预测准确率 |
| events | 当前样本首次产生的事件数组，无变化为 []，不含重复元素 |

### 判定顺序

1. 默认空闲阈值 300 秒，达到阈值时 activity 为 idle，保留已知应用别名。否则按进程名不区分大小写查映射。Code.exe 的类别固定为 coding。首条记录建立基线，不产生离开或返回事件。
2. 非空闲转空闲仅发 idle_started，空闲转非空闲仅发 returned，非空闲之间类别改变发 activity_changed。短暂无法读取进程时输出 unknown，恢复原类别时避免重复切换提示。
3. 进入空闲后连续工作计时清零。相邻时间差大于 60 秒时重置连续时长，仍按上次已知状态判断空闲和返回。重复或逆序时间戳返回上一次快照且 events 清空，不倒退内部时钟。
4. 连续使用首次达到 30 分钟发 continuous_work。P1 的 job 状态转换分别发 job_started、job_ended 或 job_failed。自然退出而退出码未知时只发 job_ended，观测失败不能推断进程退出。多事件按类别变化、连续工作、进程变化排序。

### 快照如何被整合端使用

| 场景 | B 输出的信号 | 整合端负责 |
| --- | --- | --- |
| 会议或全屏 | 映射得到的 `activity` 与独立的 `fullscreen` | 结合设备的专注状态决定静默 |
| 离开和返回 | `idle_started`、`returned` 各发一次，持续空闲期间继续报告 `idle` | 恢复后按未读变化合并提示 |
| 连续使用满半小时 | 首次跨过阈值发 `continuous_work` | 判断是否适合提醒休息 |
| 指定进程变化 | `job_started`、`job_ended` 或 `job_failed` | 以 Watch 为来源更新工作台，驱动角色反馈 |

不要因当前处于全屏或会议而丢弃事件。保持现有 v1.0 字段，无需增加静默开关、设备状态和提醒文案。
