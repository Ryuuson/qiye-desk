# 栖页 QIYE · 第五组

**12 月 21 日（周一）交付。** 这周把三件事接起来。手机一次加入一组待办，桌面屏按空余时间排出任务，电脑程序结束时从桌面屏看到结果。

## 先从自己的任务开始

1. 打开[分步执行文档](组内开发说明.md)，按分工认领第一项，从最新 main 建分支。两位组员都能在电脑上独立开发。
2. 12 月 16 日交可操作的第一版，18 日交可接入的版本。提交方式见[协作步骤](CONTRIBUTING.md)。整合人负责设备端开发、合并和实机验收。

| 负责人 | 12 月 16 日 | 12 月 18 日 | 代码范围 |
| --- | --- | --- | --- |
| [组员 A](组内开发说明.md#组员-a) | [#1 手机任务包选择与编辑](https://github.com/Ryuuson/qiye-desk/issues/1) | [#2 一键加入待办、断点重试](https://github.com/Ryuuson/qiye-desk/issues/2) | `team/kits/` |
| [组员 B](组内开发说明.md#组员-b) | [#3 跟踪电脑程序运行状态](https://github.com/Ryuuson/qiye-desk/issues/3) | [#4 失败反馈与耗时对比](https://github.com/Ryuuson/qiye-desk/issues/4) | `team/jobs/` |
| [整合人](组内开发说明.md#整合人) | 设备空档计划、接入两个模块 | [#5 完成与失败提示、串起演示](https://github.com/Ryuuson/qiye-desk/issues/5) | 3.5B 固件和电脑助手 |

## 今天可运行的新增功能

**任务 → 空档计划。** 选择 20 分钟，设备会在 18、5、15 分钟三件待办中挑出 5 + 15 分钟。第一项结束后可按剩余预算重排。下图来自 LVGL 模拟器。[操作和算法](firmware/README.md#空档计划)

![20 分钟计划的模拟器画面](firmware/空档计划.png)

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
