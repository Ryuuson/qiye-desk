#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>
#include <time.h>

namespace desk_home {

static lv_obj_t *clock_label;
static lv_obj_t *status_label;
static lv_obj_t *month_label;
static lv_obj_t *days[42];
static int month_offset;

inline bool read_clock(struct tm &now) {
    const time_t seconds = time(nullptr);
    return seconds >= 1704067200 && localtime_r(&seconds, &now) != nullptr;
}

inline void refresh() {
    struct tm now = {};
    const bool synced = read_clock(now);
    if (!synced) {
        now.tm_year = 126;
        now.tm_mon = 10;
        now.tm_mday = 1;
    }
    char clock[12] = "--:--";
    if (synced) strftime(clock, sizeof(clock), "%H:%M", &now);
    lv_label_set_text(clock_label, clock);
    lv_label_set_text(status_label, synced
        ? (WiFi.status() == WL_CONNECTED ? "Wi-Fi connected" : "Offline clock")
        : "Clock not synced / Nov 2026 preview");

    struct tm first = now;
    first.tm_mon += month_offset;
    first.tm_mday = 1;
    first.tm_hour = 12;
    first.tm_isdst = -1;
    mktime(&first);
    char month[16];
    strftime(month, sizeof(month), "%Y / %m", &first);
    lv_label_set_text(month_label, month);

    struct tm last = first;
    last.tm_mon += 1;
    last.tm_mday = 0;
    mktime(&last);
    for (int i = 0; i < 42; ++i) {
        const int day = i - first.tm_wday + 1;
        const bool valid = day >= 1 && day <= last.tm_mday;
        const bool today = valid && synced && month_offset == 0 && day == now.tm_mday;
        char number[4] = "";
        if (valid) snprintf(number, sizeof(number), "%d", day);
        lv_label_set_text(days[i], number);
        lv_obj_set_style_text_color(days[i], lv_color_hex(today ? 0xB85A2E : 0x263B34), 0);
    }
}

inline lv_obj_t *label(lv_obj_t *parent, const char *value, int x, int y) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, value);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

inline void change_month(lv_event_t *event) {
    const int direction = static_cast<int>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    month_offset = direction == 0 ? 0 : constrain(month_offset + direction, -120, 120);
    refresh();
}

inline void button(lv_obj_t *screen, const char *title, int x, int direction) {
    lv_obj_t *obj = lv_button_create(screen);
    lv_obj_set_pos(obj, x, 394);
    lv_obj_set_size(obj, 83, 46);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x365C4B), 0);
    lv_obj_center(label(obj, title, 0, 0));
    lv_obj_add_event_cb(obj, change_month, LV_EVENT_CLICKED,
                        reinterpret_cast<void *>(static_cast<intptr_t>(direction)));
}

// Call once after the vendor sketch registers its LVGL display and touch input.
inline void begin(const char *ssid = "", const char *password = "") {
    setenv("TZ", "CST-8", 1);
    tzset();
    if (ssid[0] != '\0') {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
        WiFi.begin(ssid, password);
        configTzTime("CST-8", "ntp.aliyun.com", "ntp.tencent.com");
    }

    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xF5F2E9), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0x263B34), 0);
    label(screen, "QIYE  /  DESK HOME", 20, 18);
    clock_label = label(screen, "", 20, 47);
#if LV_FONT_MONTSERRAT_32
    lv_obj_set_style_text_font(clock_label, &lv_font_montserrat_32, 0);
#endif
    status_label = label(screen, "", 20, 96);
    month_label = label(screen, "", 20, 148);
    const char *week[] = {"Su", "Mo", "Tu", "We", "Th", "Fr", "Sa"};
    for (int col = 0; col < 7; ++col) {
        label(screen, week[col], 22 + col * 41, 187);
    }
    for (int i = 0; i < 42; ++i) {
        days[i] = label(screen, "", 22 + (i % 7) * 41, 219 + (i / 7) * 26);
    }
    button(screen, "PREV", 20, -1);
    button(screen, "TODAY", 119, 0);
    button(screen, "NEXT", 218, 1);
    refresh();
    lv_timer_create([](lv_timer_t *) { refresh(); }, 1000, nullptr);
}

}  // namespace desk_home
