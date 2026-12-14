# 栖页设备端工程

当前版本包含信息桌面、可编辑任务、关联专注计时、完成记录、设置、手机任务编辑和语音助手。云端对话与语音任务见[设备端说明](../README.md)，本地录音和电脑辅助识别见[语音识别试用](../语音识别试用.md)。

2026-12-13 的横屏应用镜像支持从 SD 卡读取角色资源，占 3 MiB 应用分区约 89.7%。已使用同分区栖页固件时，优先更新 `../build/QiyeHome.ino.bin` 到 `0x10000`，DIO 40 MHz，可保留任务与设置。见[上板步骤](../README.md)。

音频入口为 `VoiceAudio.cpp`、`VoiceState.h`；角色入口为 `PetPlayer.h`、`PetArt.cpp`。以下为早期 v0.2 的安装与实机记录，数值不代表当前音频版。

`QiyeHome.ino` 初始化显示、触摸和 LVGL 9，随后调用 `desk_home::begin()`。`ExperimentUI.h` 管理横屏页面。LVGL 画布为 480×320，刷新时将 RGB565 帧转入第二块缓冲，以面板原生的 320×480 顺序发送。两块缓冲共 600 KiB，位于 PSRAM。触摸驱动同步反向映射坐标。

## 早期整片烧录方式（会覆盖已有数据）

烧录上层 `build/QiyeHome.ino.merged.bin`，地址 `0x0`，16 MB 完整镜像。**必须用 DIO 40 MHz**：实测用 QIO 80 MHz 烧同一镜像会卡在 ROM 阶段被看门狗反复重启，屏幕停在旧画面。

```powershell
esptool.exe --chip esp32s3 -p COM5 -b 460800 write_flash `
  --flash_mode dio --flash_freq 40m --flash_size 16MB `
  0x0 firmware\build\QiyeHome.ino.merged.bin
```

Arduino IDE 直接上传时，Flash Mode 选 DIO、Flash Frequency 选 40MHz。

## 重新编译

在项目根目录的 PowerShell 中运行 `powershell -ExecutionPolicy Bypass -File .\firmware\build.ps1`。依赖已安装到 `firmware/.debug-tools`，脚本会使用这些依赖，并通过临时英文盘符绕过链接器的中文路径兼容问题。编译结束后移除临时盘符，输出保存在 `firmware/build`。

## 环境要求

- 已安装 Arduino CLI，esp32 by Espressif Systems 3.3.10。
- 微雪配套 Arduino_GFX、TCA9554、esp_lcd_touch_axs15231b 库，以及 LVGL 9.2.2 与配套 `lv_conf.h`。
- ESP32S3 Dev Module，Flash 16MB，OPI PSRAM，DIO 40MHz 烧录（FQBN 中 FlashMode=qio 也能编译，烧录时用上面的 DIO 参数），Hardware CDC and JTAG，USB CDC On Boot Enabled，3MB APP / 9MB FATFS 分区方案。

## 历史状态（2026-11-16 00:05）

- 应用 1,269,314 字节，占 3 MB 应用分区约 40%；静态 RAM 114,380 字节（34%）。
- 合并镜像 16,777,216 字节；应用区（0x10000）与独立 `.bin` 逐字节一致。
- 已烧录点亮：中文六页界面正常显示，触摸点按有效；串口输出 `V9.2.2`、`[QIYE] experiment v0.2 ready`、`Setup done`。
- 待确认：PWM 背光 15–100%、勾选/记录/主题的掉电恢复。

## 文件

- `ExperimentUI.h`：六页界面、事件与渲染。
- `ExperimentState.h`：计时状态机与保存数据结构。
- `qiye_cn.c` / `qiye_digits.c`：中文字模与大号数字字模。
- [上板步骤](../README.md) 包含横屏五点触摸检查和演示流程。

官方示例来源：https://github.com/waveshareteam/ESP32-S3-Touch-LCD-3.5B/blob/main/examples/arduino/examples/10_lvgl_arduino_v9/10_lvgl_arduino_v9.ino
