# B · 环境感知引擎

**交付分支 `feature/context-engine`** · [GitHub Desktop 操作步骤](../../CONTRIBUTING.md)。已交的源码已入库，下方保留阶段目标和示例，只提交后续改动。

[分步提示词参考](AI_PROMPT.md) · [输入样例](../contracts/examples/input.jsonl) · [预期输出](../contracts/examples/context.jsonl) · [快速自测](ACCEPTANCE.md)

**12 月 16 日交首版，12 月 18 日交完整模块。** 只在 `modules/context_engine/` 开发。按[快照接口 v1.0](INTERFACE.md)提供 `ContextEngine.update(sample)` 和逐行 JSON 输出。提醒策略、串口和设备反馈由整合人负责。

## 第一轮 · 12 月 16 日 · [#3](https://github.com/Ryuuson/qiye-desk/issues/3)

1. **B01–B03** 在 Windows 读取前台程序、系统空闲秒数和全屏状态。普通最大化与全屏分开判断。只用公开应用别名，不收集按键、窗口标题和私人内容。
2. **B04** 按应用映射分类，覆盖编程、学习、办公、娱乐、会议、游戏、空闲和未知。会议与全屏分开输出，不能判断时用 unknown。
3. **B05** 默认连续 300 秒无输入记为电脑空闲。进入空闲和恢复操作各报一次，保留连续使用时长。用[四行样例](../contracts/examples/input.jsonl)回放即可，不必等五分钟。
4. 提供 `start.bat`、依赖清单和启动方法。默认回放，实际采集由用户主动启动。切换两个程序试一下，确认状态会变化。

### 第一轮运行示例

实现后从仓库根目录运行。第一条回放公共样例，第二条只读取一次本机状态。

```powershell
python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl
python -m modules.context_engine.context_engine --live --once
```

| 样例 | activity | events |
| --- | --- | --- |
| 打开编辑器，建立基线 | coding | [] |
| 空闲 300 秒 | idle | ["idle_started"] |
| 空闲 305 秒 | idle | [] |
| 恢复操作 | coding | ["returned"] |

四行的 application 都是 VSCode。若第三行重复发出事件，检查是否只在状态变化时生成事件。电脑空闲表示一段时间没有输入，不能据此断定用户已经离开座位。

## 第二轮 · 12 月 18 日 · [#4](https://github.com/Ryuuson/qiye-desk/issues/4)

1. **B06** 跟踪指定测试进程的开始与退出。仅在明确取得非零退出码时标记失败。
2. **B07** 按类别统计有效活动时长，空闲和采样中断期间不累计。
3. **B08** 状态不变时不重复通知，连续工作满 30 分钟只报一次。沿用接口约定，不用另写一套边界测试。
4. **B09 选做。** 按本地日期汇总分类分钟数，不改实时协议。

## 完成后怎么交

回放一次空闲与恢复，跟踪一个自己启动的测试程序，看退出事件是否只出现一次。推送到 `feature/context-engine` 后告诉整合人改了什么、如何试和遗留问题。无需额外报告。
