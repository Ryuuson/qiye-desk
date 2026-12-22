# 栖页 QIYE · 桌面助手

**ESP32-S3 · 3.5 寸彩色触摸屏 / 4.2 寸全反射屏**

栖页把待办、专注计时和电脑任务状态放在桌边的一块小屏上。学习时，可以把一句话记成待办，选中任务开始专注。电脑上的长任务需要确认时，抬头就能看到提示。会议期间，栖页先记下动态，结束后再汇总。

## 两种桌面体验

| | 3.5B 彩色触摸屏 | 4.2 寸全反射屏 |
| --- | --- | --- |
| 交互 | 480 × 320，触摸与语音 | 400 × 300，双实体按键与网页 |
| 日常使用 | 翻页时钟、月历、任务和便签 | 常驻时钟、天气、室内温湿度和提醒 |
| 专注与陪伴 | 查看七天趋势，完成专注后给奶蛙投喂，在小屋里摸摸、玩耍 | 用按键开始专注，查看统计，照顾黑白小屋里的奶蛙 |
| 电脑联动 | USB 连接语音助手和工作台，按环境调整提醒 | 通过控制中心管理任务，可选接入语音网关 |

两台设备各自保存任务和专注记录。电脑关闭后，设备仍能使用本地任务、计时和小屋。语音问答和电脑任务通知需要对应的后台服务。

## 界面一览

| 桌面 | 电脑工作台 | 专注记录 |
| :---: | :---: | :---: |
| ![奶蛙桌面](firmware/奶蛙桌面.png) | ![电脑任务状态](firmware/工作台.png) | ![近七天专注趋势](firmware/近七天专注.png) |

## 快速开始

使用 Windows x64 和 Python 3.10 x64。在仓库根目录运行以下命令，构建双机控制中心。

```powershell
py -3.10 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r firmware/requirements.txt -r ai-desktop-terminal/gateway/requirements.txt
.\.venv\Scripts\python.exe ai-desktop-terminal/tools/portable/build.py
.\启动栖页.cmd
```

用 USB 数据线接入设备，在控制中心选择对应型号，打开「任务管理」即可查看和编辑设备上的待办。使用云端语音前，请在设置中配置自己的百炼 API Key。日常使用请跳过「预置数据」，该操作会覆盖设备记录。

## 源码导航

本仓库提供 3.5B 固件、双机 Windows 控制中心和电脑端语音网关。4.2 寸需要设备已有兼容固件，仓库未包含该型号的板端工程。详见[第三方说明](ai-desktop-terminal/NOTICE.md)。

| 目录 | 内容 |
| --- | --- |
| [3.5B 固件](firmware/QiyeHome/) · [构建说明](firmware/README.md) | ESP32-S3、LVGL 触摸界面、本地任务与专注计时 |
| [电脑助手](firmware/pc_companion.py) · [对话 Agent](firmware/qiye_agent.py) | 串口通信、工作台事件、问答与操作确认 |
| [资源管理中心](modules/resource_center/) | 制作桌面封面、主题和角色资源包 |
| [环境感知引擎](modules/context_engine/) | 识别电脑使用状态，跟踪进程并生成提醒策略 |
| [外壳设计](hardware/enclosure/) | 两款设备的结构设计与装配说明 |

| [双机控制中心](ai-desktop-terminal/tools/portable/) · [操作指南](ai-desktop-terminal/tools/portable/使用说明.txt) | Windows 桌面应用、USB 任务管理与设备状态 |
| [语音网关](ai-desktop-terminal/gateway/) | 语音识别、对话与语音合成 |

首次编译 3.5B 固件前，用上述虚拟环境运行 `.\.venv\Scripts\python.exe firmware/make_extra_pet_art.py` 生成扩展动作，再按[固件构建说明](firmware/README.md#重新编译)操作。两款主板的固件不能混刷。烧录前请先退出占用串口的后台。
