# B · 快速自测

按[任务单](TASKS.md)切换应用并看一次回放。程序结束时观察一次退出事件即可。无需额外制作测试集或提交真实活动日志。

整合人需要核对四行样例时，可从仓库根目录运行以下命令。

```powershell
python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl | python modules/contracts/check.py replay
```
