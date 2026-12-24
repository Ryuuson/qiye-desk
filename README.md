# 栖页 QIYE · ESP32-S3 桌面助手

在电脑上写报告时，按住彩屏说“明晚七点提醒我交报告”，核对任务后开始专注。电脑程序等待确认时，桌面工作台会显示进度。开会期间可以暂缓提示，结束后再看汇总。

| 3.5B 彩屏 · 横屏外壳渲染 | 4.2 寸反射屏 · 外壳分件与配色 |
| :---: | :---: |
| [![3.5B 彩屏 · 横屏外壳渲染](docs/images/case-color.png)](docs/images/case-color.png) | [![4.2 寸反射屏 · 外壳分件与配色](docs/images/case-rlcd.png)](docs/images/case-rlcd.png) |

[硬件选型](#硬件选型) · [界面一览](#界面一览) · [无设备体验](#无设备体验) · [复用指南](#复用指南) · [构建与连接](#构建与连接)

## 硬件选型

| | 3.5B 彩色触摸屏 | 4.2 寸全反射液晶屏 |
| --- | --- | --- |
| 微雪开发板及原厂资料 | [ESP32-S3-Touch-LCD-3.5B](https://docs.waveshare.com/ESP32-S3-Touch-LCD-3.5B) | [ESP32-S3-RLCD-4.2](https://docs.waveshare.com/ESP32-S3-RLCD-4.2) |
| 显示 | IPS，原生 320 × 480，横向 480 × 320，AXS15231B，QSPI | 单色 RLCD，横向 400 × 300，SPI，依靠环境光 |
| 操作方式 | 电容触摸、按住说话、摇动交互 | KEY、BOOT 双键，浏览器编辑长文本 |
| 固件 | Arduino-ESP32 3.3.10、LVGL 9.2.2 | ESP-IDF 5.5.5、LVGL 8.4 |
| 语音路径 | USB 数据线 → 电脑后台 → 百炼 | 2.4 GHz Wi-Fi → 电脑 HTTP 网关 → 百炼 |
| 适合参考 | 触摸任务编辑、语音确认、彩色动画、电脑工作台 | 常驻时钟、温湿度、按键专注、局域网管理 |

两款设备独立保存任务和专注记录。电脑关机后仍可使用本地任务和计时。彩屏的便签、角色动画和部分中文字库依赖 TF 卡。反射屏有独立供电时，配网后可以拔掉 USB 使用语音，电脑网关仍需运行。

**公开范围**　仓库包含 3.5B 板端源码、Windows 控制中心、电脑助手和语音网关。4.2 寸仅提供电脑侧代码与交互参考，接入需要已装兼容固件的设备。

## 界面一览

点击图片查看原图。界面使用示例数据，包含模拟器画面和不同开发阶段的预览。

### 从今日安排到专注记录

| 桌面提醒与快捷开始 | 简报推荐下一项 | 月历按日查看 |
| :---: | :---: | :---: |
| [![桌面提醒与快捷开始](docs/images/home.png)](docs/images/home.png) | [![简报推荐下一项](docs/images/brief.png)](docs/images/brief.png) | [![月历按日查看](docs/images/calendar.png)](docs/images/calendar.png) |

| 待办与预计时长 | 把回答保存为便签 | 近七天专注趋势 |
| :---: | :---: | :---: |
| [![待办与预计时长](docs/images/tasks.png)](docs/images/tasks.png) | [![把回答保存为便签](docs/images/notes.png)](docs/images/notes.png) | [![近七天专注趋势](docs/images/history.png)](docs/images/history.png) |

首页上的“开始”直接进入计时。任务的所属日期、提醒时间和预计时长可以分开设置。想调整这套交互，先读 [首页与页面切换](firmware/QiyeHome/ExperimentUI.h)、[任务存储](firmware/QiyeHome/TaskBook.h) 和 [便签存储](firmware/QiyeHome/NoteStore.h)。

### 语音怎样变成可确认的操作

| 按住录音，松开发送 | 核对任务和专注计划 | 执行后逐项显示结果 |
| :---: | :---: | :---: |
| [![按住录音，松开发送](docs/images/listen.png)](docs/images/listen.png) | [![核对任务和专注计划](docs/images/preview.png)](docs/images/preview.png) | [![执行后逐项显示结果](docs/images/done.png)](docs/images/done.png) |

例如说“给我创建一个跑步的任务”，再说“改成四十分钟”。电脑维护待确认的草稿，设备展示修改后的标题和时长。用户确认后才提交。沿着 [电脑端计划生成](firmware/qiye_agent.py) → [串口收发](firmware/QiyeHome/VoiceBridge.h) → [预览界面](firmware/QiyeHome/AgentView.h) → [设备执行](firmware/QiyeHome/AgentCommand.h) 可以追到每一步。

### 工作台和奶蛙小屋

> **奶蛙动画来源**　3.5B 彩屏的奶蛙动画取自 timerring 的开源项目 [Codex 奶蛙桌宠](https://github.com/timerring/codex-pet-naiwa)。栖页从[原始动画图集](firmware/assets/pet/naifrog/spritesheet.webp)中选帧、缩放并转换为设备资源，按待机、聆听、思考、回答等状态播放。上游原创内容采用 [MIT 许可](firmware/assets/pet/naifrog/LICENSE)，其[致谢中列出的第三方素材](firmware/assets/pet/naifrog/README.md#credits--致谢)除外。

| 电脑任务运行中 | 会议期间暂缓提醒 | 摇动与触摸工具箱 |
| :---: | :---: | :---: |
| [![电脑任务运行中](docs/images/workbench.png)](docs/images/workbench.png) | [![会议期间暂缓提醒](docs/images/meeting.png)](docs/images/meeting.png) | [![摇动与触摸工具箱](docs/images/tools.png)](docs/images/tools.png) |

| 小屋白天与投喂 | 夜间灯光与互动 | 相伴天数与成长 |
| :---: | :---: | :---: |
| [![小屋白天与投喂](docs/images/room-day.png)](docs/images/room-day.png) | [![夜间灯光与互动](docs/images/room-night.png)](docs/images/room-night.png) | [![相伴天数与成长](docs/images/growth.png)](docs/images/growth.png) |

[工作台](firmware/QiyeHome/Workbench.h) 展示电脑上报的事件。[成长规则](firmware/QiyeHome/PetCare.h) 根据相伴、专注和投喂更新状态，[角色播放器](firmware/QiyeHome/PetPlayer.h) 负责显示动作。替换角色前先看 [TF 卡目录与素材格式](firmware/角色页面与TF资源说明.md)。

### 反射屏与网页管理

在工具箱里短按 KEY 切换到“今天吃什么”，长按进入。设备按时段随机推荐一餐，短按可以再选一次。下图用固件的 LVGL 页面代码和字库模拟 400 × 300 单色屏显示。

| ① 短按选中“今天吃什么” | ② 长按查看午餐推荐 |
| :---: | :---: |
| [![工具箱选中今天吃什么](docs/images/rlcd-menu.png)](docs/images/rlcd-menu.png) | [![午餐推荐红烧牛肉面](docs/images/rlcd-meal.png)](docs/images/rlcd-meal.png) |

| 反射屏上的奶蛙小屋 | 手机浏览器中的便签管理页 |
| :---: | :---: |
| [![单色小屋预览](docs/images/rlcd-room.png)](docs/images/rlcd-room.png) | [![手机便签管理](docs/images/rlcd-web.png)](docs/images/rlcd-web.png) |

输入较长的便签时，从首页双击 BOOT 进入菜单，打开“网页入口”，用同一局域网的浏览器访问设备地址。语音问答页短按 KEY 录音，再短按上传。

电脑侧从 [USB 管理](ai-desktop-terminal/tools/portable/usb42.py) 和 [语音网关](ai-desktop-terminal/gateway/gateway_server.py) 开始读。

### Windows 双机控制中心

| 彩屏后台与专注统计 | 反射屏任务与倒计时 |
| :---: | :---: |
| [![彩屏后台与专注统计](docs/images/pc-color.png)](docs/images/pc-color.png) | [![反射屏任务与倒计时](docs/images/pc-rlcd.png)](docs/images/pc-rlcd.png) |

[窗口与设备管理](ai-desktop-terminal/tools/portable/Center.cs) · [仪表盘](ai-desktop-terminal/tools/portable/Dashboard.cs) · [USB 任务管理](ai-desktop-terminal/tools/portable/task_usb.py) · [反射屏网关启动](ai-desktop-terminal/tools/portable/gateway42.py)

## 无设备体验

从仓库根目录运行。只想看电脑怎样判断空闲和返回，用 Python 3.10 或更高版本即可，无需接板或配置密钥。

```powershell
python -m modules.context_engine.context_engine
```

默认回放 [四条合成输入](modules/contracts/examples/input.jsonl)。第二条触发 `idle_started`，第三条保持空闲但不重复提醒，第四条触发 `returned`。要接入自己的桌面程序，可以读取输出中每行 JSON 的 `activity` 和 `events` 字段。

想替换桌面封面，可以在虚拟环境中运行资源中心。

```powershell
python -m pip install -r modules/contracts/requirements.txt -r modules/resource_center/requirements.txt
python -m modules.resource_center.app
```

打开 <http://127.0.0.1:5051/>，选择图片、裁剪并预览，导出 `qiye-resources.zip`。包内清单和图片路径见 [资源接口](modules/resource_center/INTERFACE.md)。

## 复用指南

| 想做的改动 | 从哪里开始 | 需要一起检查 |
| --- | --- | --- |
| 换一块触摸屏 | [QiyeHome.ino](firmware/QiyeHome/QiyeHome.ino) | 显示驱动、引脚、缓冲区和触摸坐标。横屏旋转后点四角检查映射 |
| 给其他设备加摇动操作 | [MotionGesture.h](firmware/QiyeHome/MotionGesture.h) | 先适配加速度轴向和采样间隔，再调整连续交替与静止判定 |
| 接入自己的电脑提醒 | [环境规则](modules/context_engine/context_engine.py) · [电脑助手](firmware/pc_companion.py) | 用 [事件样例](modules/contracts/examples/context.jsonl) 区分持续状态和一次性事件 |
| 增加语音操作 | [计划解析](firmware/agent_actions.py) · [确认执行](firmware/QiyeHome/AgentCommand.h) | 电脑与设备都要认识新动作，校验参数并保留取消路径 |
| 替换云端服务 | [语音网关](ai-desktop-terminal/gateway/gateway_server.py) · [百炼适配](ai-desktop-terminal/gateway/bailian.py) | 分别检查录音识别、文字回复、语音合成，密钥留在电脑 |
| 调整桌面外壳 | [结构和装配说明](hardware/enclosure/当前设计说明.md) | 核对板型、按键、拾音孔和背面 USB-C 弯头空间 |

## 构建与连接

### Windows 控制中心

使用 Windows x64、Python 3.10 x64 和 .NET Framework 4 的 C# 编译器。从仓库根目录运行下列命令。

```powershell
py -3.10 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r firmware/requirements.txt -r ai-desktop-terminal/gateway/requirements.txt
.\.venv\Scripts\python.exe ai-desktop-terminal/tools/portable/build.py
.\启动栖页.cmd
```

生成的程序在 `ai-desktop-terminal/build/windows-x64/栖页控制中心/`。移动时保留整个目录。

- **彩屏**　用 USB 数据线接入，启动 3.5B 后台。云端问答需要在控制中心配置自己的百炼密钥。录音和问题会发送给云服务。
- **反射屏**　USB 用于配网和任务管理。语音走局域网，将设备网关设为电脑当前的 IPv4 地址和端口 `18080`。可用 `http://电脑IP:18080/health` 检查服务。网关只应在可信网络开放。
- **保留数据**　首次接入先刷新待办。点击“预置数据”会覆盖设备记录。详见 [控制中心使用说明](ai-desktop-terminal/tools/portable/使用说明.txt)。

### 3.5B 彩屏固件

安装 Arduino CLI 并加入 PATH，先完成上面的 Python 环境准备。首次运行需要联网下载 ESP32 核心。以下命令生成角色扩展动作并编译，不会自动烧录。

```powershell
.\.venv\Scripts\python.exe firmware/make_extra_pet_art.py
powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\setup-team.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\firmware\build.ps1
```

应用镜像输出到 `firmware/build/QiyeHome.ino.bin`。使用 16 MB Flash、OPI PSRAM、DIO 40 MHz 和 3 MiB 应用分区。烧录前核对型号与分区，退出占用串口的后台。两款固件不能混刷。详见 [编译与上板](firmware/README.md#重新编译)。

## 来源与许可

项目基于微雪开发板和现有驱动，使用 LVGL 绘制界面。仓库没有覆盖全部内容的统一许可证。复用或分发前，请按 [第三方说明](ai-desktop-terminal/NOTICE.md) 逐项核对代码、字体、角色素材和外壳设计的授权。

