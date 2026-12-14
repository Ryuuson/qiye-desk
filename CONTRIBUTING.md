# 第五组协作

先按[分步执行单](组内开发说明.md)认领任务并新建分支。每人一个分支、一个 PR，第一轮可运行即可提交草稿，后续继续在原分支开发。

| 负责人 | 分支 | 只提交此目录的实现、测试与使用说明 | PR 关联 |
| --- | --- | --- | --- |
| A | `team/a-resource` | `modules/resource_center/` | `Refs #1`、`Refs #2` |
| B | `team/b-context` | `modules/context_engine/` | `Refs #3`、`Refs #4` |

1. GitHub Desktop 中只勾选本任务的变更。Commit 后 Publish branch 或 Push origin。点 Create Pull Request，目标选择 main，按模板写明启动方法、效果和实测结果。第一轮选择 Create draft pull request。
2. 在对应 Issue 贴 PR 链接。第二轮继续在原分支提交，完成后点 Ready for review。无需等待首轮合并。
3. 整合人在 [#5](https://github.com/Ryuuson/qiye-desk/issues/5) 记录复核的提交号和采用结果。组员收到修改意见后继续推同一分支，不自行合并、关闭任务或烧录。
4. 需要调整协议时在对应任务下说明具体输入、现有输出、建议输出和原因。由整合人统一更新公共格式、样例与检查工具。

## 允许使用 AI 辅助

本次随附的任务文本可给 DeepSeek、豆包等工具使用。提交人必须亲自运行交付物，解释一处关键实现，换一个自选输入展示结果，并说明 AI 辅助范围。不要向外部服务发送私有仓库、账号令牌、原始录音、真实采集记录和个人数据。

`out/`、虚拟环境、私人图片及本地记录不提交。测试使用自制、合成或有明确授权的素材。保留素材来源和许可。模块说明、公共检查工具及样例由整合人维护。组员无需安装固件编译工具。

## 整合人参考

[设备端构建](firmware/README.md#重新编译) · [公共接口](modules/contracts/README.md) · [整合排期](组内开发说明.md#整合人)
