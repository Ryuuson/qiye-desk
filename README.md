# 栖页 QIYE · 第五组

**12 月 21 日交付。** 栖页以 480 × 320 横屏为日常交互入口，ESP32-S3 负责本地交互，电脑后台提供环境感知、资源管理和 Agent 服务。

## 本周任务

**开发参考**　[A · 资源中心分步提示词](modules/resource_center/AI_PROMPT.md) · [B · 环境引擎分步提示词](modules/context_engine/AI_PROMPT.md)

A、B 已交源码，继续在各自分支上更新。A 重点核对资源预览和导入导出，B 重点验证 Windows 采集与事件。每个阶段都给出了操作示例和预期结果，可按进度选用。

| 负责人 | 12 月 16 日首版 | 12 月 18 日交付 |
| --- | --- | --- |
| [A · 资源管理中心](modules/resource_center/TASKS.md) | [#1 图片裁剪和预览已基本通过](https://github.com/Ryuuson/qiye-desk/issues/1) | [#2 首版修复、ZIP 导入、角色和工具箱](https://github.com/Ryuuson/qiye-desk/issues/2) |
| [B · 环境感知引擎](modules/context_engine/TASKS.md) | [#3 应用分类、空闲与全屏](https://github.com/Ryuuson/qiye-desk/issues/3) | [#4 进程跟踪、统计和去重](https://github.com/Ryuuson/qiye-desk/issues/4) |

**A 用 `feature/resource-center`，B 用 `feature/context-engine`。** [GitHub Desktop 操作步骤](CONTRIBUTING.md) · 修改自己的模块，提交并推送后通知整合人。无需重发源码 ZIP 或开 PR。整合人负责合并到 main 和设备测试。

[组内分工](组内开发说明.md) · [交付方式](CONTRIBUTING.md) · [公共接口 v1.0](modules/contracts/README.md) · [整合进度 #5](https://github.com/Ryuuson/qiye-desk/issues/5)

## 已有成果

[实机验收与演示步骤](firmware/早间验收.md) · [电脑端快速开始](firmware/README.md#电脑端快速开始) · [问答窗口](firmware/栖页问答窗口.cmd)

- **主机**为微雪 ESP32-S3-Touch-LCD-3.5B，480 × 320 横屏。4.2 寸只共用外壳配色与打印安排，请勿刷入本仓库固件。
- **实机**已确认 TF 卡加载奶蛙六组 66 帧，69 个文件读回通过。语音修订版完成过一次云端问答。板上版本以开机日志为准。
- **电脑端**可通过 USB 查询设备摘要、查看近七天专注、同步杭州实况和预报，支持本地规则与可选的模型选工具。资源中心和环境引擎的整合端已按 v1.0 接口接入样例。
- **结构**采用 20° 后倾、背面下沿 USB-C 和 10 cm 弯头数据延长线。两款各一套共 15 件，外壳负责人于 12 月 15 日安排送印。扩展板不进入本次装配。

| 需要做什么 | 从这里进入 |
| --- | --- |
| 看现有界面和交互 | [桌面](firmware/奶蛙桌面.png) · [等待提示](firmware/ai-wait.png) · [工具箱离线演示](汇报/栖页_工具箱演示.html) |
| 了解固件与电脑助手 | [设备使用与构建](firmware/README.md) · [源码入口](firmware/QiyeHome/README.md) · [电脑助手](firmware/pc_companion.py) |
| 复用角色和实验 | [奶蛙帧表](firmware/角色页面与TF资源说明.md) · [原始记录](firmware/.debug-tools/motion.csv) · [判定逻辑](firmware/QiyeHome/MotionGesture.h) |
| 送印和装配 | [配色与打印要求](hardware/enclosure/栖页-两款外壳-PLA送印/00_配色与打印要求.pdf) · [装配顺序](hardware/enclosure/当前设计说明.md) |
| 更新或提交 | [GitHub Desktop 分支交付](CONTRIBUTING.md) · [任务列表](https://github.com/Ryuuson/qiye-desk/issues) |

当前任务以两份任务单和本页日期为准。HTML 演示克隆后用浏览器打开。历史设计与周报可从 [12 月 14 日快照](https://github.com/Ryuuson/qiye-desk/tree/45d3ca60dde1199616de23d500c51177ea367404) 查阅。打印母版由外壳负责人管理，设备私有配置留在本地。
