#pragma once
#include <stdint.h>
#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif
const lv_font_t *qiye_font_active(void);
#ifdef __cplusplus
}

namespace qiye_font {
// Load the complete TF font into PSRAM once at boot or after a USB install.
bool begin(bool sdMounted);
bool reload();
bool loaded();
uint32_t bytes();
const char *status();
}
#endif
