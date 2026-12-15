# B · 自测与整合人验收

以下命令由组员实现模块后运行。在根目录安装依赖，按顺序执行。

```powershell
python -m pip install -r modules/contracts/requirements.txt -r modules/context_engine/requirements.txt
python -m modules.context_engine.context_engine --replay modules/contracts/examples/input.jsonl | python modules/contracts/check.py replay
python -m modules.context_engine.context_engine --live --once | python modules/contracts/check.py context
python -m unittest discover -s modules/context_engine/tests
```

1. **#3** 回放应显示 `PASS context: 4 rows`，四行结构和内容逐一吻合。Windows 实测一次输出一行。切换两个程序，对比普通最大化与全屏，核对类别、全屏标志与置信分值。演示会议应用映射，允许使用标注清楚的合成样例。不要暴露标题与路径。
2. 另建合成输入，分别试 299、300、301 秒及恢复。只出现一次 idle_started 和一次 returned。首行未知应用应为 Other、unknown、0。用 `check.py context` 检查自制数据的输出格式。
3. **#4** 用间隔不超过 60 秒的合成样本跨过 30 分钟，再重复上报，核对 `continuous_work` 仅出现一次。另测断档、乱序和重复时间戳，对照分类时长。跟踪自己新开的测试进程，结束后只报告一次结果。实际拿不到退出码时说明原因。用合成事件演示失败分支。最后运行上方的单元测试命令。
4. PR 附命令、终端输出、规则依据及自选案例。模拟与实机分开。整合人另换输入并通过 Python 导入入口核验，串口联调由整合人完成。
