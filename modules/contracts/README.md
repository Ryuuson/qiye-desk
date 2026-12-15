# 栖页模块接口 v1.0

两套接口用于电脑端模块与整合程序交换数据。串口协议、设备写卡和云服务调用由整合人负责。当前版本的资源包和环境 JSON 都不直接发往设备。

| 模块 | 输入及示例 | 对外输出 | 使用方 |
| --- | --- | --- | --- |
| [A · 资源中心](../resource_center/INTERFACE.md) | 本地 PNG/JPEG、可选六组宠物帧，[清单样例](examples/manifest.json) | 带根清单的 ZIP，遵循 [resource.schema.json](resource.schema.json) | 整合端读取本地配置，按实际支持的设备格式转换 |
| [B · 环境引擎](../context_engine/INTERFACE.md) | Windows 本地信号或[合成输入](examples/input.jsonl) | Python 字典或 [JSONL](examples/context.jsonl)，每行遵循 [context.schema.json](context.schema.json) | 本地 Agent 接收状态及一次性事件 |

## 工具

命令均从仓库根目录执行，Python 3.10+。`brief.py` 仅需标准库，可按需汇总指定模块的五份说明、一个 Schema 和对应示例。输出到对应模块的 `out/`，不读取项目源代码和本机采集数据。

```powershell
python modules/contracts/brief.py A
python modules/contracts/brief.py B
python -m pip install -r modules/contracts/requirements.txt
python modules/contracts/check.py examples
```

`examples` 在内存中将已有的 [480 × 320 示例画面](../../firmware/ai-wait.png) 和示例清单组成最小资源包，另检查四行环境快照。无需实体设备。JSON Schema 使用 Draft 2020-12。

模块开发后，`check.py resource 文件.zip` 读取打包清单、图片和可选角色帧信息。`check.py context 文件.jsonl` 逐行核对字段。`check.py replay 文件.jsonl` 额外对比公共四行预期值。后两者均可从管道接收数据。退出码 0 表示检查通过。验收时仍需运行实际界面与程序，单个样例不能证明整个功能正确。

## 整合端模型约定

电脑端[问答工具](../../firmware/qiye_agent.py)默认使用本地匹配。可选的 Chat Completions 兼容调用由整合端配置，服务地址、模型名和密钥分别从 `QIYE_LLM_BASE_URL`、`QIYE_LLM_MODEL`、`QIYE_LLM_API_KEY` 读取。两套模块独立交付时均无需模型配置。也可单独设置 `DEEPSEEK_API_KEY` 或在[问答窗口](../../firmware/README.md#用-deepseek-控制栖页)临时接入。设备写入由整合端预览、确认并核对回执，A、B 的 v1.0 接口保持不变。

A、B 不安装模型 SDK，不持有密钥。模拟或实测数据先在本机处理。整合人按任务选择必要的摘要和本地工具结果，默认不上传原图、进程信息、原始事件或私人记录。无密钥、离线或请求失败时保留本地交互和规则判断。现有小智语音链路保持独立。

## 版本维护

本周固定字段名、枚举、文件名、时间单位与导入入口。新增需求先在任务单说明影响，整合人同步修改 Schema、样例、检查工具及双方说明后再切换。
