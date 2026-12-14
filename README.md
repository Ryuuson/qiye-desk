# 栖页 · 桌面信息终端

**第五组协作入口**　先看[组内开发说明](组内开发说明.txt)和[本周技术汇报](汇报/栖页_技术周报_2026-12-14.pdf)。克隆仓库后双击根目录的 `00_栖页组内交接.html`，离线看演示和模块索引。以 main 分支为共同基线，旧压缩包仅作快照。

| 方向 | 先复用 | 交回内容 |
| --- | --- | --- |
| A · 角色与交互 | [奶蛙播放器](firmware/QiyeHome/PetPlayer.h)、[现有素材](firmware/assets/pet/naifrog/) | [#1 六个场景](https://github.com/Ryuuson/qiye-desk/issues/1) → [#2 两组动画候选](https://github.com/Ryuuson/qiye-desk/issues/2) |
| B · 体感实验 | [动作判定](firmware/QiyeHome/MotionGesture.h)、[实验数据](firmware/.debug-tools/motion.csv) | [#3 复现波形](https://github.com/Ryuuson/qiye-desk/issues/3) → [#4 三组参数对照](https://github.com/Ryuuson/qiye-desk/issues/4) |
| 整合人 | [主界面](firmware/QiyeHome/ExperimentUI.h)、[构建脚本](firmware/build.ps1) | [#5 进度总表和独立复核](https://github.com/Ryuuson/qiye-desk/issues/5) · 核心算法、行为逻辑、合并、烧录与实机验收 |

开工先查看 Issues 并认领任务，再从最新 main 建个人分支。改动用 Pull Request 合并，说明改了什么、怎么验证、关联哪个任务。具体操作见[协作流程](CONTRIBUTING.md)。

2026-12-14 更新｜微雪 ESP32-S3-Touch-LCD-3.5B，USB 常供电，固定机身，无电池、无摄像头。

**下一阶段先让用户在专注工作时，一眼看出后台 AI 是否需要本人处理。** 先核对真实任务事件，再把状态接入奶蛙动作，最后用本地记录做简短的每日回顾。详见[近期任务与界面规划](近期任务与界面规划.md)。

奶蛙已通过 USB 写入 128 GB TF 卡，主板已加载六种动画共 66 帧。69 个文件均通过读回校验。可查看[奶蛙动态预览](firmware/assets/pet/naifrog/动态预览.html)和[传输与备份记录](firmware/角色页面与TF资源说明.md)。整机尚未完成试装，扩展板 V2 暂缓下单。

[USB 工作台](firmware/README.md#usb-工作台)显示电脑负载、网络速率和 AI 任务状态。[查看在线及离线画面](firmware/工作台.png)。包含[趣味工具箱](firmware/README.md#趣味工具箱)和[近七天专注](firmware/README.md#近七天专注)的固件已编译并做过模拟测试，最近确认烧录的是语音修订版。

2026-12-14 新增[今日运势彩蛋](firmware/README.md#今日运势彩蛋)。在首页左上角连点五次「桌面」，可抽签或掷杯。已依据实机动作调整识别。

## 从这里开始

| 用途 | 入口 | 注意事项 |
| --- | --- | --- |
| 使用设备 | [助手说明](firmware/README.md) · [局域网识别](firmware/语音识别试用.md) | 小智云端对话和电脑辅助识别是两条路径 |
| 修改固件 | [主程序](firmware/QiyeHome/QiyeHome.ino) · [界面与交互](firmware/QiyeHome/ExperimentUI.h) · [任务](firmware/QiyeHome/TaskBook.h) | 构建入口为 [build.ps1](firmware/build.ps1)，输出到 [firmware/build](firmware/build/)。[烧录脚本](firmware/flash.ps1)绑定指定主板 MAC |
| 查外壳 | [项目约定](AGENTS.md) · [参考模型评估](hardware/enclosure/参考模型评估.md) · [AURA2 装配预览](hardware/enclosure/aura2-assembly.html) | 指定参考与现存模型有差异，见下文 |
| 查扩展板 | [方案与 BOM](hardware/expansion-v2/方案与BOM说明.md) · [可编辑工程](hardware/expansion-v2/QiyeBase_V2.epro2) · [交付复核](hardware/交付包复核报告.md) | V1 留作历史参考。V2 的 release 目录保留原导出件，[布线执行记录](hardware/expansion-v2/布线执行记录/)按批次归档 |
| 做课程展示 | [12 月 14 日技术周报](汇报/栖页_技术周报_2026-12-14.pptx) · [投屏 PDF](汇报/栖页_技术周报_2026-12-14.pdf) · [工具箱演示](汇报/栖页_工具箱演示.html) | [历次汇报](汇报/归档/)按日期保存，包括两份不同的 11 月 23 日 PPTX。[早期生成脚本和素材](firmware/汇报_2026-11-16/)沿用原路径 |
| 看概念原型 | [离线展示](qiye-terminal/栖页.html) · [开发说明](qiye-terminal/README.md) | Three.js 原型采用 4.3 英寸概念机身，实物尺寸以 3.5B 为准 |
| 查驱动示例 | [微雪 Demo](ESP32-S3-Touch-LCD-3.5B-Demo/) | 厂商 Arduino 和 ESP-IDF 示例独立保留 |

## 影响下一步的事项

1. **先核对主板演示版本。** 串口启动行应包含 `[QIYE] desk ready`、构建时间和 `resolution=480x320`。先在助手的设置中做五点触摸检查，再试任务计时和语音提醒。首页已移除固定天气。角色优先读取 [FAT32 卡上的资源](firmware/TF卡资源/README.md)，缺卡时用内置图片。
2. **桌面版已选 480×320 横屏，外壳仍需核对。** [项目约定](AGENTS.md)指定 [MakerWorld 1360635](https://makerworld.com/en/models/1360635-waveshare-3-5-esp32-s3-case-battery-magsafe)。先参照[横屏装配核对图](hardware/enclosure/横屏装配核对.svg)核实三键朝上时的 USB 方向和主板尺寸。还需取得原始 3MF 并核对许可、孔柱和内腔。现存 AURA2 模型为独立参考。
3. **先定机械约束，再交由用户布板。** 对照[结构基准](hardware/功能与结构设计基准.md)，核对 38×31 mm 扩展板、旋钮转按空间、35×25×6 mm 扬声器及 USB 线缆。V2 复核指出去耦走线绕行、布局布线与丝印问题。旋钮、RGB、光感和温湿度尚无整机联调结论。
4. **公开演示前检查配网权限。** [设备端网络处理](firmware/QiyeHome/ExperimentUI.h)使用固定热点密码，配网写入处理处未见身份校验。建议先限制演示网络访问范围，并为配置修改增加设备端确认。

[横屏画面](firmware/横屏界面.png)来自项目 LVGL 与字库在电脑上的离屏渲染，使用示例任务和模拟输入。图中仍是原角色。
