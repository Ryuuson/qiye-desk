# 栖页 QIYE · 第五组

**12 月 21 日（周一）交付。** 周日完成彩排并装包。项目主机为微雪 ESP32-S3-Touch-LCD-3.5B，480 × 320 横屏。4.2 寸只共用外壳配色与打印安排，请勿刷入本仓库固件。

## 开工先看这里

1. 打开[分步执行文档](组内开发说明.md)，按下面的分工进入对应任务，在 Issue 留言认领。
2. 从最新 `main` 建个人分支。第一轮最晚于 **12 月 17 日** 交样，第二轮最晚于 **12 月 18 日** 交完整结果。日期均按北京时间。
3. 提交带自测证据的 PR，回到 Issue 贴链接。[整合人复核表 #5](https://github.com/Ryuuson/qiye-desk/issues/5) 由整合人记录，组员不自行合并、关单或烧录。

| 谁负责 | 周四 12/17 | 周五 12/18 | 改动范围 |
| --- | --- | --- | --- |
| [组员 A · 奶蛙](组内开发说明.md#组员-a) | [#1 六个场景、两张对照图](https://github.com/Ryuuson/qiye-desk/issues/1) | [#2 两种动作候选与重建脚本](https://github.com/Ryuuson/qiye-desk/issues/2) | `team/pet/` |
| [组员 B · 体感](组内开发说明.md#组员-b) | [#3 实测曲线与行号](https://github.com/Ryuuson/qiye-desk/issues/3) | [#4 三档阈值与误触分析](https://github.com/Ryuuson/qiye-desk/issues/4) | `team/motion/` |
| [整合人](组内开发说明.md#整合人) | 试装、供电与串口、首轮复现 | 核对 PR、固定演示固件与结构 | 主程序、合并、烧录、实机验收 |

## 已有成果

- **实机**已确认 TF 卡加载奶蛙六组 66 帧，69 个文件读回通过。语音修订版完成过一次云端问答。板上版本以开机日志为准。
- **电脑端**已用模拟事件检查首页等待、恢复、断线和去重。真实客户端的事件覆盖另测。体感已有 26 秒采样，先用同一份数据回放。
- **结构**采用 20° 后倾、背面下沿 USB-C 和 10 cm 弯头数据延长线。两款各一套共 15 件，12 月 16 日送印。扩展板不进入本次装配。

| 需要做什么 | 从这里进入 |
| --- | --- |
| 看现有界面和交互 | [桌面](firmware/奶蛙桌面.png) · [等待提示](firmware/ai-wait.png) · [工具箱离线演示](汇报/栖页_工具箱演示.html) |
| 了解固件与电脑助手 | [设备使用与构建](firmware/README.md) · [源码入口](firmware/QiyeHome/README.md) · [电脑助手](firmware/pc_companion.py) |
| 复用角色和实验 | [奶蛙帧表](firmware/角色页面与TF资源说明.md) · [原始记录](firmware/.debug-tools/motion.csv) · [判定逻辑](firmware/QiyeHome/MotionGesture.h) |
| 送印和装配 | [配色与打印要求](hardware/enclosure/栖页-两款外壳-PLA送印/00_配色与打印要求.pdf) · [装配顺序](hardware/enclosure/当前设计说明.md) |
| 更新或提交 | [GitHub Desktop 操作与 PR 要求](CONTRIBUTING.md) · [任务列表](https://github.com/Ryuuson/qiye-desk/issues) |

当前任务以本页日期和 Issue 验收条件为准。HTML 演示克隆后用浏览器打开。历史设计与周报可从 [12 月 14 日快照](https://github.com/Ryuuson/qiye-desk/tree/45d3ca60dde1199616de23d500c51177ea367404) 查阅。打印母版和设备私有配置由整合人本地管理。
