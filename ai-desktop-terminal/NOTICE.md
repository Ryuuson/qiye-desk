# Third-party notices / 第三方说明

**没有对仓库内全部内容添加统一的项目级许可证**。
本文件仅列出已知的第三方来源和注意事项，不替代上游许可证原文。

## 4.2 寸设备的上游依赖（板端工程未收录）

- **ESP-IDF**：Espressif Systems，Apache License 2.0。https://github.com/espressif/esp-idf
- **LVGL 8.4**：MIT License。https://github.com/lvgl/lvgl
- **espressif/esp_codec_dev、esp_lvgl_port、SensorLib 等 ESP-IDF 组件**：按其上游仓库和 `firmware/dependencies.lock` 对应的许可证使用。
- **Waveshare ESP32-S3-RLCD-4.2 官方例程**：部分屏幕/音频/按键 BSP 参考或移植自官方资料；具体许可以 Waveshare 上游仓库为准。https://github.com/waveshareteam/ESP32-S3-RLCD-4.2
- **小智 AI（78/xiaozhi-esp32）**：仅作为语音交互和产品形态的设计参考，未作为本项目固件基础；源码和许可证以上游为准。
- **MultiButton（`firmware/components/port_bsp/multi_button`）**：头文件标有 “All rights reserved”，仓库中未找到额外授权文件。**公开分发前请向原作者确认许可，或用自研按键状态机替换该组件。**
- **字体**：中文使用的 Noto Sans CJK / Noto Sans SC 子集来自 SIL Open Font License 1.1 字体；生成的位图字体文件是其衍生使用。OFL 全文见 [字体许可](../firmware/assets/NotoSans-LICENSE.txt)。
  上游：https://github.com/notofonts/noto-cjk

## 网关与测试工具

- **Python `requests`**：Apache License 2.0，通过 `gateway/requirements.txt` 安装，未在本仓库中复制源码。
- 测试脚本（`tools/`）由本项目维护，不包含第三方库源码。

## 云端服务

设备通过用户的 PC 网关访问可选云服务，项目本身不分发这些服务：

- SiliconFlow（`https://api.siliconflow.cn`）：ASR / LLM / TTS；
- Volcengine Doubao Search（豆包网页搜索）：可选；
- Open-Meteo（`https://api.open-meteo.com`）：天气数据。

使用这些服务需遵守各自的服务条款、计费规则和隐私政策；API Key 由使用者自行申请和保管。

## 奶蛙素材

[Naifrog](https://github.com/timerring/codex-pet-naiwa) 作者为 timerring。请参阅[素材说明](../firmware/assets/pet/naifrog/README.md)与[MIT 许可](../firmware/assets/pet/naifrog/LICENSE)。上游另列的第三方素材不在其 MIT 授权范围内。
