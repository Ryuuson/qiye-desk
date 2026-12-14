# 3.5B 固件源码入口

[本周执行单](../../组内开发说明.md) · [设备使用和编译](../README.md)

| 要看什么 | 先打开 | 核对方法 |
| --- | --- | --- |
| 启动和触摸方向 | [QiyeHome.ino](QiyeHome.ino) | LVGL 使用 480 × 320 画布，送屏时旋转到原生 320 × 480。变更方向须一起核对触摸映射 |
| 首页、专注与提醒 | [ExperimentUI.h](ExperimentUI.h) · [ExperimentState.h](ExperimentState.h) | 查看 `refreshHome`、`updateWorkbench`、`petReply`。用同一次专注检查重复等待提示与提醒恢复 |
| 空档计划和手机任务编辑 | [GapPlan.h](GapPlan.h) · [TaskManager.h](TaskManager.h) | 在 ExperimentUI.h 中查看 gapPage、startGap 和 focusPage，手机复用 send 与 load |
| 任务与工作台 | [TaskBook.h](TaskBook.h) · [Workbench.h](Workbench.h) · [电脑助手](../pc_companion.py) | 电脑端模拟事件，设备端检查显示和断线清理 |
| 奶蛙 | [PetPlayer.h](PetPlayer.h) · [TF 资源说明](../角色页面与TF资源说明.md) | 按 Pose 对照选帧 |
| 摇一摇 | [MotionGesture.h](MotionGesture.h) · [回放](../.debug-tools/motion_capture.py) | 保留原始样本，离线回放 |
| 音频和对话 | [VoiceAudio.cpp](VoiceAudio.cpp) · [VoiceChat.cpp](VoiceChat.cpp) · [VoiceTask.h](VoiceTask.h) | 区分本地回放、电脑识别与云端对话 |

整合人负责共用逻辑。执行实机更新前保留可恢复版本，确认项目主板和应用分区一致。
