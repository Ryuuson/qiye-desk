# 栖页 QIYE · 第五组

**12 月 21 日交付。** 栖页采用设备与电脑协作的架构。ESP32-S3 负责本地交互和离线功能，电脑端负责环境感知、资源管理和 Agent 服务。本周优先完成下列两个独立模块。

## 组员从这里开工

| 负责人 | 今天第一步 | 12/16 第一轮 | 12/18 第二轮 |
| --- | --- | --- | --- |
| A · 资源管理中心 | [生成 A 的 AI 任务文本](组内开发说明.md#组员-a) | [#1 裁剪、相册、主题、预览和最小资源包](https://github.com/Ryuuson/qiye-desk/issues/1) | [#2 导入导出、角色与自定义内容](https://github.com/Ryuuson/qiye-desk/issues/2) |
| B · 环境感知引擎 | [生成 B 的 AI 任务文本](组内开发说明.md#组员-b) | [#3 前台应用、空闲、全屏和场景分类](https://github.com/Ryuuson/qiye-desk/issues/3) | [#4 进程跟踪、活动统计和事件去重](https://github.com/Ryuuson/qiye-desk/issues/4) |

先读[分步执行单](组内开发说明.md)，按 [A 的任务](modules/resource_center/TASKS.md) 或 [B 的任务](modules/context_engine/TASKS.md) 开工。每人一个分支和一个 PR。两人均可离线开发，无需主板和模型密钥。

[公共接口与本地自测](modules/contracts/README.md) · [提交方式](CONTRIBUTING.md) · [整合人开发和验收表 #5](https://github.com/Ryuuson/qiye-desk/issues/5)

## 已有成果

- **主机**为微雪 ESP32-S3-Touch-LCD-3.5B，480 × 320 横屏。4.2 寸只共用外壳配色与打印安排，请勿刷入本仓库固件。
- **实机**已确认 TF 卡加载奶蛙六组 66 帧，69 个文件读回通过。语音修订版完成过一次云端问答。板上版本以开机日志为准。
- **电脑端**已用模拟事件检查首页等待、恢复、断线和去重。真实客户端的事件覆盖另测。体感已有 26 秒采样，先用同一份数据回放。
- **结构**采用 20° 后倾、背面下沿 USB-C 和 10 cm 弯头数据延长线。两款各一套共 15 件，外壳负责人于 12 月 15 日安排送印。扩展板不进入本次装配。

| 需要做什么 | 从这里进入 |
| --- | --- |
| 看现有界面和交互 | [桌面](firmware/奶蛙桌面.png) · [等待提示](firmware/ai-wait.png) · [工具箱离线演示](汇报/栖页_工具箱演示.html) |
| 了解固件与电脑助手 | [设备使用与构建](firmware/README.md) · [源码入口](firmware/QiyeHome/README.md) · [电脑助手](firmware/pc_companion.py) |
| 复用角色和实验 | [奶蛙帧表](firmware/角色页面与TF资源说明.md) · [原始记录](firmware/.debug-tools/motion.csv) · [判定逻辑](firmware/QiyeHome/MotionGesture.h) |
| 送印和装配 | [配色与打印要求](hardware/enclosure/栖页-两款外壳-PLA送印/00_配色与打印要求.pdf) · [装配顺序](hardware/enclosure/当前设计说明.md) |
| 更新或提交 | [GitHub Desktop 操作与 PR 要求](CONTRIBUTING.md) · [任务列表](https://github.com/Ryuuson/qiye-desk/issues) |

当前任务以本页日期和 Issue 验收条件为准。HTML 演示克隆后用浏览器打开。历史设计与周报可从 [12 月 14 日快照](https://github.com/Ryuuson/qiye-desk/tree/45d3ca60dde1199616de23d500c51177ea367404) 查阅。打印母版由外壳负责人管理，设备私有配置留在本地。
