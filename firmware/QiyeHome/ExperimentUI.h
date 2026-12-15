#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <lvgl.h>
#include <time.h>
#include "ExperimentState.h"
#include "Companion.h"
#include "DeskPack.h"
#include "TaskBook.h"
#include "GapPlan.h"
#include "TaskManager.h"
#include "PetPlayer.h"
#include "VoiceAudio.h"
#include "BoardClock.h"
#include "Workbench.h"
#include "DeskMotion.h"
#include <esp_random.h>
#include <WebServer.h>
#include <sys/time.h>

LV_FONT_DECLARE(qiye_cn);
LV_FONT_DECLARE(qiye_heading);
LV_FONT_DECLARE(qiye_meta);
LV_FONT_DECLARE(qiye_digits);

namespace desk_home {
enum Page { Home, Tasks, Focus, Settings, History, Calendar, Editor, Connect, DeleteConfirm, Assistant,
            Network, NetworkPassword, ClockSettings, AudioSettings, TouchCheck, Workbench, Fortune, Toolbox, ToolPlay, WeekView, Gap, PcEvents, PetDiary, PetProfile, PetDay, Album, Facts, WeatherDetails, AgentPage };
static Page page = Home;
static qiye::FocusTimer timer;
static qiye::SavedState saved;
static qiye::FocusWeek focusWeek;
static qiye::PetWeek petWeek;
static qiye::Companion memory;
static Preferences preferences;
static bool storageReady = false;
static bool storageOK = true;
static int monthOffset = 0;
static lv_obj_t *body, *notice, *timeText, *timerText, *timerHint, *mainAction, *progress;
static lv_obj_t *dateText, *brightnessText;
static lv_obj_t *homeFocusTime;
constexpr uint32_t IndustrialOrange = 0xe85d04;
constexpr uint32_t HeroInk = 0xffffff;
constexpr uint32_t HeroMuted = 0xcdcdcd;
constexpr int TabsHeight = 58;
constexpr int TabsTop = 320 - TabsHeight;
static uint32_t bg, ink, muted, paper, surface, line, accent, onAccent, signal, hero;
static qiye::TaskBook tasks;
static WebServer server(IPAddress(192, 168, 4, 1), 80);
struct StationConfig {
    char ssid[33];
    char password[65];
};
static StationConfig station{};
static uint32_t stationConnectStarted = 0;
static void connectStation() {
    stationConnectStarted = millis();
    WiFi.setAutoReconnect(true);
    WiFi.begin(station.ssid, station.password);
    configTzTime("CST-8", "ntp.aliyun.com", "ntp.tencent.com");
}
static bool makeStation(StationConfig &next, const String &name, const String &password) {
    if (!name.length() || name.length() > 32 || password.length() > 64 ||
        (password.length() && password.length() < 8)) return false;
    name.toCharArray(next.ssid, sizeof(next.ssid));
    password.toCharArray(next.password, sizeof(next.password));
    return true;
}
static bool saveStation(const StationConfig &next) {
    if (!storageReady || preferences.putBytes("station", &next, sizeof(next)) != sizeof(next)) return false;
    station = next;
    return true;
}
static void applyStation() {
    if (station.ssid[0]) connectStation();
    else {
        WiFi.setAutoReconnect(false);
        WiFi.disconnect();
    }
}
static lv_obj_t *networkStatus, *networkPassword, *networkMessage;
static String selectedNetwork;
static bool selectedNetworkOpen = false;
static bool networkScanPending = false;
static lv_obj_t *clockInput, *clockMessage, *clockShortcut;
static Page clockReturn = Settings;
static uint32_t editId = 0, timerTaskId = 0;
static unsigned gapBudget = 20, gapLeft = 0;
static bool showCompleted = false;
static lv_obj_t *editTitle, *editMinutes, *editReminder, *editorMessage;
static uint32_t editorDelay = 0;
static lv_obj_t *reminderOverlay, *reminderNotice, *reminderSound;
static unsigned unacknowledgedReminders = 0;
static bool reminderChimePending = false;
static bool reminderDuringSpeech = false;
static char voiceTaskStatus[144] = {};
static Page deleteReturn = Editor;
static lv_obj_t *pagePet = nullptr;
static bool expressionDemo = false;
static uint32_t expressionStart = 0;
static int expressionStep = -1;
static void render();
static void assistantPage();
static lv_obj_t *voiceTitle, *voiceHint, *voiceLevel, *recordButton, *replayButton, *stopButton;
static lv_obj_t *volumeText;
static bool saveVolume(uint8_t value) {
    if (!storageReady || !preferences.putUChar("volume", value)) return false;
    voice_audio::setVolume(value);
    return true;
}
static int displayedVoicePhase = -1;
static bool cloudVoice = true;
static lv_obj_t *cloudModeButton, *localModeButton;
static void updateVoice();
static void scanNetwork(lv_event_t *);
static bool pageHasDraft() {
    return page == Editor || page == DeleteConfirm || page == Assistant || page == AgentPage || page == TouchCheck ||
           page == NetworkPassword || page == ClockSettings;
}
static bool saveTasks(const qiye::TaskBook &candidate) {
    if (!candidate.valid()) return false;
    storageOK = storageReady && preferences.putBytes("tasks", &candidate, sizeof(candidate)) == sizeof(candidate);
    if (storageOK) tasks = candidate;
    return storageOK;
}
static void persist() {
    storageOK = storageReady && preferences.putBytes("state", &saved, sizeof(saved)) == sizeof(saved);
    Serial.println(storageOK ? "[QIYE] state saved" : "[QIYE] save failed");
}

static lv_obj_t *text(lv_obj_t *parent, const char *value, int x, int y, int width = 280,
                      const lv_font_t *font = &qiye_cn) {
    lv_obj_t *obj = lv_label_create(parent);
    lv_label_set_text(obj, value);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_width(obj, width);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(ink), 0);
    return obj;
}

enum class ButtonTone { Primary, Secondary, Ghost, Segment, SelectedSegment, SelectedTab };

static void styleButton(lv_obj_t *obj, ButtonTone tone) {
    const bool primary = tone == ButtonTone::Primary;
    const bool filled = tone != ButtonTone::Ghost && tone != ButtonTone::Segment;
    const bool selectedTab = tone == ButtonTone::SelectedTab;
    const bool outlined = tone == ButtonTone::Secondary || tone == ButtonTone::SelectedSegment;
    const uint32_t fill = primary ? accent : tone == ButtonTone::SelectedSegment ? paper : surface;
    lv_obj_set_style_bg_color(obj, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(obj, filled ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_grad_dir(obj, LV_GRAD_DIR_NONE, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? signal : saved.dark ? 0x484848 : 0xd6d6d6),
                              LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_STATE_PRESSED);
    const uint32_t disabledFill = primary ? (saved.dark ? 0xa2a2a2 : 0x575757) : surface;
    lv_obj_set_style_bg_color(obj, lv_color_hex(disabledFill), LV_STATE_DISABLED);
    lv_obj_set_style_opa(obj, primary ? LV_OPA_COVER : LV_OPA_60, LV_STATE_DISABLED);
    lv_obj_set_style_radius(obj, primary || selectedTab ? 22 : 11, 0);
    lv_obj_set_style_border_side(obj, selectedTab ? LV_BORDER_SIDE_BOTTOM : LV_BORDER_SIDE_FULL, 0);
    lv_obj_set_style_border_width(obj, outlined ? 1 : 0, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(selectedTab ? IndustrialOrange : line), 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 0, 0);
    lv_obj_set_style_outline_width(obj, 2, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_outline_color(obj, lv_color_hex(IndustrialOrange), LV_STATE_FOCUS_KEY);
}

static lv_obj_t *button(const char *title, int x, int y, int width, int height,
                        lv_event_cb_t callback, intptr_t value = 0, bool primary = false) {
    lv_obj_t *obj = lv_button_create(body);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, width, height);
    styleButton(obj, primary ? ButtonTone::Primary : ButtonTone::Secondary);
    lv_obj_set_style_pad_all(obj, 0, 0);
    lv_obj_t *label = text(obj, title, 0, 0, width);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(primary ? onAccent : ink), 0);
    lv_obj_center(label);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, reinterpret_cast<void *>(value));
    return obj;
}

static lv_obj_t *panel(lv_obj_t *parent, int x, int y, int width, int height,
                       uint32_t color, int radius = 12, bool outline = false) {
    auto object = lv_obj_create(parent);
    lv_obj_set_pos(object, x, y);
    lv_obj_set_size(object, width, height);
    lv_obj_set_style_pad_all(object, 0, 0);
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, radius, 0);
    lv_obj_set_style_border_width(object, outline ? 1 : 0, 0);
    lv_obj_set_style_border_color(object, lv_color_hex(line), 0);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(object, LV_OBJ_FLAG_CLICKABLE);
    return object;
}

static void colorText(lv_obj_t *label, uint32_t color) {
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
}

static void styleField(lv_obj_t *field) {
    lv_obj_set_style_bg_color(field, lv_color_hex(paper), 0);
    lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(field, 1, 0);
    lv_obj_set_style_border_color(field, lv_color_hex(line), 0);
    lv_obj_set_style_border_color(field, lv_color_hex(IndustrialOrange), LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(field, 0, LV_STATE_FOCUSED);
    colorText(field, ink);
}

static void ring(lv_obj_t *parent, int x, int y, int size, uint32_t color) {
    auto circle = panel(parent, x, y, size, size, 0, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(circle, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(circle, 1, 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(color), 0);
}

static lv_obj_t *symbol(lv_obj_t *parent, const char *glyph, uint32_t color) {
    auto label = lv_label_create(parent);
    lv_label_set_text(label, glyph);
    lv_obj_set_style_text_font(label, LV_FONT_DEFAULT, 0);
    colorText(label, color);
    lv_obj_center(label);
    return label;
}

static lv_obj_t *singleLine(lv_obj_t *parent, const char *value, int x, int y, int width) {
    auto label = text(parent, value, x, y, width);
    lv_obj_set_height(label, 22);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    return label;
}

static void arrow(lv_obj_t *parent, int x, int y) {
    auto icon = symbol(parent, LV_SYMBOL_RIGHT, muted);
    lv_obj_align(icon, LV_ALIGN_TOP_LEFT, x, y);
}

static void selectSegment(lv_obj_t *item, bool selected) {
    styleButton(item, selected ? ButtonTone::SelectedSegment : ButtonTone::Segment);
    colorText(lv_obj_get_child(item, 0), selected ? ink : muted);
}

static intptr_t eventValue(lv_event_t *event) {
    return reinterpret_cast<intptr_t>(lv_event_get_user_data(event));
}
static void navigate(lv_event_t *event) {
    page = static_cast<Page>(eventValue(event));
    if (page==Assistant && voice_bridge::online(millis())) page=AgentPage;
    render();
}
static void openClockSettings(lv_event_t *) {
    clockReturn = page;
    page = ClockSettings;
    render();
}
static bool clockNow(tm &now) {
    const time_t value = time(nullptr);
    return board_clock::validEpoch(value) && localtime_r(&value, &now);
}
static void formatReminder(uint64_t seconds, char *result, size_t size, const char *format) {
    result[0] = '\0';
    if (!seconds) return;
    const auto value = static_cast<time_t>(seconds);
    tm local{};
    if (localtime_r(&value, &local)) strftime(result, size, format, &local);
}
static bool parseReminderDate(const String &input, uint64_t &seconds) {
    seconds = 0;
    if (!input.length()) return true;
    tm local{};
    int year, month, end = 0;
    if (sscanf(input.c_str(), "%d-%d-%d %d:%d%n", &year, &month, &local.tm_mday,
               &local.tm_hour, &local.tm_min, &end) != 5 || end != 16 || input.length() != 16 ||
        year < 2024 || year >= 2100 || month < 1 || month > 12 ||
        local.tm_mday < 1 || local.tm_mday > 31 || local.tm_hour < 0 || local.tm_hour > 23 ||
        local.tm_min < 0 || local.tm_min > 59) return false;
    local.tm_year = year - 1900;
    local.tm_mon = month - 1;
    const auto epoch = mktime(&local);
    if (!board_clock::validEpoch(epoch)) return false;
    char canonical[20];
    formatReminder(epoch, canonical, sizeof(canonical), "%Y-%m-%d %H:%M");
    if (input != canonical) return false;
    seconds = epoch;
    return true;
}
// With full-frame flush, even a redundant label write rotates the entire screen.
static void updateLabel(lv_obj_t *label, const char *value) {
    if (strcmp(lv_label_get_text(label), value) != 0) lv_label_set_text(label, value);
}
static void hideWhen(lv_obj_t *object, bool hidden) {
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) != hidden)
        lv_obj_update_flag(object, LV_OBJ_FLAG_HIDDEN, hidden);
}
static void updateClock() {
    if (!timeText && !clockShortcut) return;
    tm now = {};
    const bool valid = clockNow(now);
    hideWhen(clockShortcut, valid);
    if (dateText) hideWhen(lv_obj_get_parent(dateText), !valid);
    if (!timeText) return;
    char value[16] = "--:--";
    if (valid) strftime(value, sizeof(value), "%H:%M", &now);
    updateLabel(timeText, value);
    if (dateText && valid) {
        const char *week[] = {"日", "一", "二", "三", "四", "五", "六"};
        char date[48];
        snprintf(date, sizeof(date), "%d 月 %d 日 · 周%s", now.tm_mon + 1, now.tm_mday, week[now.tm_wday]);
        updateLabel(dateText, date);
    }
}
static void updateTimer() {
    if (!timerText && !homeFocusTime) return;
    char value[8];
    timer.formatRemaining(value);
    if (homeFocusTime) updateLabel(homeFocusTime, value);
    if (!timerText) return;
    updateLabel(timerText, value);
    if (progress) lv_bar_set_value(progress, (timer.duration - timer.remaining) * 100 / timer.duration, LV_ANIM_OFF);
    const char *status = "准备开始";
    const char *action = "开始";
    if (timer.state == qiye::TimerState::Running) { status = "正在计时 · 可切换页面"; action = "暂停"; }
    if (timer.state == qiye::TimerState::Paused) { status = "已暂停"; action = "继续"; }
    if (timer.state == qiye::TimerState::Finished) { status = "计时完成 · 已生成记录"; action = "再来一次"; }
    updateLabel(timerHint, status);
    updateLabel(lv_obj_get_child(mainAction, 0), action);
}
// The device clock uses CST-8 (UTC+8). Group sessions by their end date.
static uint32_t localDay(time_t epoch) { return qiye::Companion::date(epoch); }
static void recordFocus(const qiye::FocusTimer &session) {
    saved.record(session);
    persist();
    const time_t now = time(nullptr);
    if (session.demo || !board_clock::validEpoch(now)) return;
    focusWeek.add(localDay(now), session);
    memory.remember(now, session.duration / 1000);
    if (storageOK) storageOK = preferences.putBytes("focusWeek", &focusWeek, sizeof(focusWeek)) == sizeof(focusWeek);
}
// The desktop helper receives counters only, never task text or diary entries.
static void formatSummary(char (&frame)[192]) {
    const time_t now = time(nullptr);
    const unsigned day = board_clock::validEpoch(now) ? localDay(now) : 0;
    unsigned pending = 0;
    for (unsigned i=0; i<tasks.count; ++i) pending += !tasks.items[i].done;
    int used=snprintf(frame,sizeof(frame),"@QM3|%u|%u|%u|%u|%u|%u|%u|%u|%u|%u",
        day,unsigned(memory.days),memory.consecutive(now),memory.energy(now),
        unsigned(memory.sessions),unsigned(memory.focusSeconds),unsigned(focusWeek.secondsOn(day)),
        pending,unsigned(timer.state),timer.active() ? unsigned((timer.remaining+999)/1000) : 0);
    for (unsigned i=6;i>0;--i)
        used+=snprintf(frame+used,sizeof(frame)-used,"|%u",day ? unsigned(focusWeek.secondsOn(day-i)) : 0);
}
static void advance() {
    if (timer.tick(millis())) {
        recordFocus(timer);
        const int index = tasks.find(timerTaskId);
        if (index >= 0 && !timer.demo) {
            qiye::TaskBook candidate = tasks;
            candidate.items[index].done = 1;
            candidate.setReminder(timerTaskId, 0);
            saveTasks(candidate);
        }
        Serial.printf("[QIYE] completed: %lus demo=%d\n", (unsigned long)(timer.duration / 1000), timer.demo);
        if (!pageHasDraft()) render();
    }
}
static void timerAction(lv_event_t *) {
    advance();
    if (timer.state == qiye::TimerState::Running) timer.pause();
    else {
        if (timer.state != qiye::TimerState::Paused) gapLeft = 0;
        timer.start(millis());
    }
    render();
}
static void resetTimer(lv_event_t *) { advance(); timer.reset(); render(); }
static void setDuration(lv_event_t *event) {
    const uint32_t seconds = eventValue(event);
    if (timer.configure(seconds * 1000, seconds == 10)) { timerTaskId = 0; render(); }
}
static void taskToggle(lv_event_t *event) {
    const int index = tasks.find(eventValue(event));
    if (index < 0) return;
    qiye::TaskBook candidate = tasks;
    candidate.items[index].done = !candidate.items[index].done;
    if (candidate.items[index].done) candidate.setReminder(candidate.items[index].id, 0);
    saveTasks(candidate);
    render();
}
static void editTask(lv_event_t *event) { editId = eventValue(event); page = Editor; render(); }
static void filterTasks(lv_event_t *event) {
    showCompleted = eventValue(event) != 0;
    render();
}
static void beginTaskFocus(int index, unsigned remainingBudget = 0) {
    if (timer.configure(tasks.items[index].minutes * 60000, false)) {
        gapLeft = remainingBudget;
        timerTaskId = tasks.items[index].id;
        timer.start(millis());
    }
    page = Focus;
    render();
}
static void startTask(lv_event_t *event) {
    const int index = tasks.find(eventValue(event));
    if (index >= 0) beginTaskFocus(index);
}
static void saveEditor(lv_event_t *) {
    String title = lv_textarea_get_text(editTitle);
    title.trim();
    const String reminder = lv_textarea_get_text(editReminder);
    if (!editId && !title.length() && (editorDelay || reminder.length())) title = "临时提醒";
    const String minutes = lv_textarea_get_text(editMinutes);
    qiye::TaskBook candidate = tasks;
    if (!candidate.put(editId, title.c_str(), minutes.toInt())) {
        lv_label_set_text(editorMessage, "名称不能为空，时长为1至120分钟");
        return;
    }
    auto &task = candidate.items[editId ? candidate.find(editId) : candidate.count - 1];
    char previous[20];
    formatReminder(task.reminderAt, previous, sizeof(previous), "%Y-%m-%d %H:%M");
    if (editorDelay) {
        const time_t now = time(nullptr);
        if (!board_clock::validEpoch(now)) {
            lv_label_set_text(editorMessage, "请先在设置里校时"); return;
        }
        candidate.setReminder(task.id, static_cast<uint64_t>(now) + editorDelay);
    } else if (reminder != previous) {
        uint64_t due;
        if (!parseReminderDate(reminder, due)) {
            lv_label_set_text(editorMessage, "请输入 YYYY-MM-DD HH:MM"); return;
        }
        candidate.setReminder(task.id, due);
    }
    if (!saveTasks(candidate)) { lv_label_set_text(editorMessage, "保存失败，请重试"); return; }
    if (!editId) showCompleted = false;
    page = Tasks; render();
}
static void deleteTask(lv_event_t *) {
    qiye::TaskBook candidate = tasks;
    const bool found = candidate.erase(editId);
    const bool removed = found && saveTasks(candidate);
    if (deleteReturn == Assistant) {
        strlcpy(voiceTaskStatus, !found ? "任务已不存在" : removed ? "已删除任务" : "保存失败，请重试",
                sizeof(voiceTaskStatus));
        page = Assistant;
        render();
    } else if (removed) {
        page = Tasks;
        render();
    }
}
static void requestDelete(lv_event_t *) {
    deleteReturn = Editor;
    page = DeleteConfirm;
    render();
}
static void confirmPage() {
    text(body, "删除这项任务？", 16, 60, 448, &qiye_heading);
    const int index = tasks.find(editId);
    text(body, index >= 0 ? tasks.items[index].title : "任务已不存在", 16, 110, 448);
    button("确认删除", 240, 198, 224, 48, deleteTask, 0, true);
    button("取消", 16, 198, 212, 48, [](lv_event_t *) {
        if (deleteReturn == Assistant)
            strlcpy(voiceTaskStatus, "已取消删除", sizeof(voiceTaskStatus));
        page = deleteReturn;
        render();
    });
}
static void inputFocus(lv_event_t *event) {
    auto keyboard = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
    auto field = static_cast<lv_obj_t *>(lv_event_get_target(event));
    lv_keyboard_set_mode(keyboard, field == editReminder ? LV_KEYBOARD_MODE_USER_1 :
                                    field == editMinutes ? LV_KEYBOARD_MODE_NUMBER : LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(keyboard, field);
}
static lv_obj_t *createTouchKeyboard(int height) {
    auto keyboard = lv_keyboard_create(body);
    lv_obj_set_size(keyboard, lv_pct(100), height);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(surface), 0);
    lv_obj_set_style_bg_opa(keyboard, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(paper), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(keyboard, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_bg_grad_dir(keyboard, LV_GRAD_DIR_NONE, LV_PART_ITEMS);
    lv_obj_set_style_border_width(keyboard, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(keyboard, lv_color_hex(line), LV_PART_ITEMS);
    lv_obj_set_style_text_color(keyboard, lv_color_hex(ink), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(accent), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(keyboard, lv_color_hex(onAccent), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(keyboard, lv_color_hex(signal), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(keyboard, lv_color_hex(onAccent), LV_PART_ITEMS | LV_STATE_PRESSED);
    // Entry screens use their own Back button and the full width for typing.
    lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    return keyboard;
}
static void addDateKeyboard(lv_obj_t *keyboard) {
    static const char *const dateKeys[] = {
        "1", "2", "3", LV_SYMBOL_BACKSPACE, "\n",
        "4", "5", "6", "-", "\n",
        "7", "8", "9", ":", "\n",
        LV_SYMBOL_LEFT, "0", LV_SYMBOL_RIGHT, "Space", ""
    };
    constexpr auto keyWidth = static_cast<lv_buttonmatrix_ctrl_t>(1);
    static const lv_buttonmatrix_ctrl_t dateControls[] = {
        keyWidth, keyWidth, keyWidth, keyWidth, keyWidth, keyWidth, keyWidth, keyWidth,
        keyWidth, keyWidth, keyWidth, keyWidth, keyWidth, keyWidth, keyWidth, keyWidth
    };
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_USER_1, dateKeys, dateControls);
    lv_obj_remove_event_cb(keyboard, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(keyboard, [](lv_event_t *event) {
        auto keys = static_cast<lv_obj_t *>(lv_event_get_target(event));
        if (lv_keyboard_get_mode(keys) == LV_KEYBOARD_MODE_USER_1 &&
            lv_buttonmatrix_get_selected_button(keys) == 15) {
            lv_textarea_add_char(lv_keyboard_get_textarea(keys), ' ');
        } else {
            lv_keyboard_def_event_cb(event);
        }
    }, LV_EVENT_VALUE_CHANGED, nullptr);
}
static void pickEditorDelay(lv_event_t *event) {
    const auto delaySeconds = static_cast<uint32_t>(eventValue(event));
    if (delaySeconds) {
        lv_textarea_set_text(editReminder, "");
        editorDelay = delaySeconds;
        lv_label_set_text_fmt(editorMessage, "保存后 %lu 分钟提醒", static_cast<unsigned long>(delaySeconds / 60));
    } else {
        editorDelay = 0;
        lv_textarea_set_text(editReminder, "");
        lv_label_set_text(editorMessage, "已清除提醒时间，点保存生效");
    }
}
static void applyTheme() {
    auto display = lv_display_get_default();
    auto theme = lv_theme_default_init(display, lv_color_hex(IndustrialOrange),
                                       lv_color_hex(0x808080), saved.dark, LV_FONT_DEFAULT);
    lv_display_set_theme(display, theme);
}
static void setTheme(lv_event_t *) {
    saved.dark = !saved.dark;
    applyTheme();
    persist();
    render();
}
static void brightnessChanged(lv_event_t *event) {
    saved.brightness = lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(event)));
    analogWrite(6, saved.brightness * 255 / 100);
    char value[48];
    snprintf(value, sizeof(value), "屏幕亮度  %lu%%", (unsigned long)saved.brightness);
    if (brightnessText) lv_label_set_text(brightnessText, value);
    if (lv_event_get_code(event) == LV_EVENT_RELEASED) { persist(); render(); }
}
static void changeMonth(lv_event_t *event) {
    const int direction = eventValue(event);
    monthOffset = direction == 0 ? 0 : constrain(monthOffset + direction, -120, 120);
    render();
}

static void freeFocus(lv_event_t *);
static lv_obj_t *toolShortcut, *pcShortcut, *pcLink, *pcSource, *pcState, *pcClock, *pcStats[3], *pcNetwork;
static lv_obj_t *pcDot, *eventsLabel, *eventAges[workbench::EventLimit];
static const char *pcStatus(unsigned state, const char *source) {
    static const char *names[] = {"空闲", "运行中", "等待处理", "本轮结束", "已中断"};
    return state == 2 && !strcmp(source,"Codex") ? "等你确认" : names[state];
}
static void updateEventAges() {
    const auto now = millis();
    for (unsigned i = 0; i < workbench::eventCount; ++i) {
        const unsigned minutes = (now - workbench::recent[i].at) / 60000;
        char age[32] = "刚刚";
        if (minutes >= 1440) snprintf(age,sizeof(age),"%u 天前",minutes/1440);
        else if (minutes >= 60) snprintf(age,sizeof(age),"%u 小时前",minutes/60);
        else if (minutes) snprintf(age,sizeof(age),"%u 分前",minutes);
        updateLabel(eventAges[i], age);
    }
}
static void pcEventsPage() {
    text(body, "最近动态", 16, 15, 130);
    if (timer.active()) button("返回专注", 214, 6, 118, 44, navigate, Focus);
    styleButton(button("回工作台", 344, 6, 120, 44, navigate, Workbench), ButtonTone::Ghost);
    const char *headers[] = {"来源", "当时状态", "任务用时", "收到"};
    const int columns[] = {30, 166, 268, 382};
    for (int i = 0; i < 4; ++i)
        colorText(text(body,headers[i],columns[i],58,96), muted);
    auto list = panel(body,16,86,448,222,paper,16);
    if (!workbench::eventCount) {
        auto empty = text(list, "还没有电脑任务动态", 0, 92, 448);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        colorText(empty, muted);
    }
    for (unsigned i = 0; i < workbench::eventCount; ++i) {
        const auto &e = workbench::recent[i];
        const int y = 11 + 44*i;
        if (i) panel(list,14,y-10,420,1,line,0);
        singleLine(list,e.source,14,y,128);
        auto state = text(list,pcStatus(e.state,e.source),150,y,98);
        if (e.state == 4) colorText(state, signal);
        char elapsed[32];
        snprintf(elapsed,sizeof(elapsed),"%02u:%02u:%02u",e.seconds/3600,e.seconds/60%60,e.seconds%60);
        singleLine(list,elapsed,252,y,108);
        eventAges[i] = text(list,"",366,y,80);
        colorText(eventAges[i], muted);
    }
    updateEventAges();
    if (!reminderOverlay) {
        workbench::unread = 0;
        workbench::deferred = false;
    }
}
static void updateWorkbench() {
    if (pcDot) hideWhen(pcDot, !workbench::unread);
    if (page == PcEvents) {
        if (workbench::unread && !reminderOverlay) render();
        else if (!workbench::unread) updateEventAges();
        return;
    }
    if (page != Home && page != Workbench) return;
    const auto &s = workbench::current;
    bool online = workbench::online(millis());
    const char *status = pcStatus(s.state,s.source);
    if (page == Home) {
        hideWhen(pcShortcut, !online || !s.state);
        if (online && s.state) updateLabel(lv_obj_get_child(pcShortcut, 0), status);
        return;
    }
    char buf[80] = "最近动态";
    if (workbench::unread) snprintf(buf,sizeof(buf),"动态 %u",workbench::unread);
    updateLabel(eventsLabel,buf);
    updateLabel(pcLink, !online ? "电脑离线" : workbench::quietNow(millis()) ? "USB 已连接 · 静默" : "USB 已连接");
    updateLabel(pcSource, !online ? "USB" : s.state ? s.source : "AI");
    updateLabel(pcState, !online ? "连接数据线，启动电脑助手" :
                s.state ? status : "等待任务上报");
    buf[0] = 0;
    if (online && s.state)
        snprintf(buf, sizeof(buf), "%02u:%02u:%02u", s.seconds/3600, s.seconds/60%60, s.seconds%60);
    updateLabel(pcClock, buf);
    unsigned values[] = {s.cpu, s.memory, s.disk};
    for (int i=0; i<3; i++) {
        snprintf(buf, sizeof(buf), "%u%%", values[i]);
        updateLabel(pcStats[i], online ? buf : "--");
    }
    snprintf(buf, sizeof(buf), "下载 %u KiB/s      上传 %u KiB/s", s.down, s.up);
    updateLabel(pcNetwork, online ? buf : "连接后显示网络速率");
}
static void workbenchPage() {
    text(body, "工作台", 16, 15, 110);
    auto events = button("最近动态", 108, 5, 120, 44, navigate, PcEvents);
    styleButton(events, ButtonTone::Ghost);
    eventsLabel = lv_obj_get_child(events,0);
    colorText(eventsLabel,signal);
    pcLink = text(body, "", 246, 15, 218);
    lv_obj_set_style_text_align(pcLink, LV_TEXT_ALIGN_RIGHT, 0);
    colorText(pcLink, muted);
    auto card = panel(body, 16, 51, 448, 86, hero, 16);
    panel(card, 16, 20, 5, 46, IndustrialOrange, 2);
    pcSource = text(card, "", 34, 11, 260, &qiye_heading);
    lv_label_set_long_mode(pcSource, LV_LABEL_LONG_DOT);
    lv_obj_set_height(pcSource, 32);
    pcState = text(card, "", 34, 48, 380);
    pcClock = text(card, "", 282, 13, 150, &qiye_heading);
    lv_obj_set_style_text_align(pcClock, LV_TEXT_ALIGN_RIGHT, 0);
    colorText(pcSource, HeroInk);
    colorText(pcState, HeroMuted);
    colorText(pcClock, HeroInk);
    const char *names[] = {"CPU", "内存", "系统盘"};
    for (int i=0; i<3; i++) {
        auto box = panel(body, 16+i*152, 145, 144, 73, paper, 12);
        colorText(text(box, names[i], 14, 7, 116), muted);
        pcStats[i] = text(box, "", 14, 32, 116, &qiye_heading);
    }
    pcNetwork = text(body, "", 16, 227, 448);
    colorText(pcNetwork, muted);
    updateWorkbench();
}
static unsigned secretTaps;
static uint32_t secretStart, petStart;
static lv_obj_t *clockCaption;
static bool motionPrompt;
static uint32_t promptStart;
static void beginCapture(lv_event_t *) {
    if (!motionPrompt) return;
    motionPrompt=false;
    desk_motion::recordStart=millis();
    desk_motion::recording=true;
    Serial.println("IMU_START");
}
static bool surprised;
static lv_obj_t *nextSchedule, *petBadge;
static uint64_t nextEpoch;
static uint32_t nextTrick, homeSince;
static bool sleeping;
static const char *sky(int c) {
    if (c==0) return "晴";
    if (c<=2) return "多云";
    if (c==3) return "阴";
    if (c==45 || c==48) return "雾";
    if ((c>=71 && c<=77) || c==85 || c==86) return "雪";
    if (c>=95) return "雷雨";
    return "雨";
}
static void petReply(const char *message, pet_player::Pose pose, uint32_t now) {
    if (sleeping) lv_image_set_scale(pet_player::image,190);
    sleeping=false;
    surprised=true;
    petStart=now;
    homeSince=now;
    nextTrick=35000+esp_random()%30001;
    updateLabel(clockCaption,message);
    colorText(clockCaption,0xffb389);
    pet_player::set(pose);
    hideWhen(petBadge,true);
}
static void patPet(lv_event_t *) {
    if (motionPrompt || desk_motion::recording || reminderOverlay) return;
    const char *lines[]={"摸摸头，收到啦!","一起加油吧!","长按看看日记"};
    char reply[64];
    const char *message = lines[esp_random()%3];
    const time_t now = time(nullptr);
    tm local{};
    if (board_clock::validEpoch(now) && localtime_r(&now,&local)) {
        const auto day = localDay(now);
        const bool first = petWeek.visits(day)==0;
        if (petWeek.greet(day,local.tm_hour)) {
            memory.remember(now,0);
            const char *hello[]={"夜深啦，早点睡","早上好呀!","下午好呀!","晚上好呀!"};
            message = first ? hello[local.tm_hour/6] : "又见面啦!";
            if (first && memory.streak > 1) {
                snprintf(reply,sizeof(reply),"连续见面 %u 天啦!",unsigned(memory.streak));
                message = reply;
            }
        } else if (timer.active()) {
            message = "我陪你一起专注";
        } else if (memory.lastFocus && now >= memory.lastFocus && now-memory.lastFocus < 600) {
            message = "辛苦啦，歇一会";
        } else if (memory.days>=7 && (esp_random()&1)) {
            message = "老朋友，来啦!";
        }
    }
    petReply(sleeping ? "醒啦，我在呢!" : message,pet_player::Speaking,millis());
}
static void openPetDiary(lv_event_t *) {
    if (motionPrompt || desk_motion::recording || reminderOverlay) return;
    page=PetDiary;
    render();
}
static const char *diaryPeriods[]={"凌晨","上午","下午","晚上"};
static uint32_t diaryDay;
static void openDiaryDay(lv_event_t *e) {
    diaryDay=eventValue(e);
    page=PetDay;
    render();
}
static void petDayPage() {
    const auto today=localDay(time(nullptr));
    const auto *entry=memory.on(diaryDay);
    const time_t stamp=time_t(diaryDay)*86400;
    tm date{};
    localtime_r(&stamp,&date);
    char title[44];
    snprintf(title,sizeof(title),"%d 月 %d 日",date.tm_mon+1,date.tm_mday);
    text(body,title,20,16,130);
    auto prev=button("前一天",153,6,88,44,openDiaryDay,diaryDay-1);
    auto next=button("后一天",248,6,88,44,openDiaryDay,diaryDay+1);
    if (diaryDay<=today-6) lv_obj_add_state(prev,LV_STATE_DISABLED);
    if (diaryDay>=today) lv_obj_add_state(next,LV_STATE_DISABLED);
    styleButton(button("回日记",345,6,119,44,navigate,PetDiary),ButtonTone::Ghost);
    auto card=panel(body,16,59,448,191,paper,16);
    const int x[]={17,93,213,305};
    const char *labels[]={"时段","初次见面","专注","专注时长"};
    for (int i=0;i<4;++i) colorText(text(card,labels[i],x[i],11,114),muted);
    unsigned sessions=0,seconds=0;
    for (int i=0;i<4;++i) {
        const auto part=entry ? entry->periods[i] : qiye::Companion::Period{};
        const int y=49+35*i;
        text(card,diaryPeriods[i],x[0],y,63);
        char at[16]="--";
        if (part.greeting) formatReminder(part.greeting,at,sizeof(at),"%H:%M");
        colorText(text(card,at,x[1],y,110),part.greeting ? signal : muted);
        auto count=text(card,"--",x[2],y,88);
        auto duration=text(card,"--",x[3],y,136);
        if (part.count) {
            lv_label_set_text_fmt(count,"%u 次",part.count);
            lv_label_set_text_fmt(duration,"%u 分 %02u 秒",unsigned(part.seconds/60),unsigned(part.seconds%60));
        }
        sessions+=part.count;
        seconds+=part.seconds;
    }
    auto summary=text(body,"这一天还没有相伴记录",25,273,438);
    if (sessions) lv_label_set_text_fmt(summary,"陪你专注 %u 次，共 %u 分 %02u 秒",sessions,seconds/60,seconds%60);
    else if (entry) updateLabel(summary,"见过面啦，这一天还没有专注记录");
    colorText(summary,muted);
}
static void petDiaryPage() {
    text(body,"相伴日记",16,15,152);
    styleButton(button("返回桌面",348,6,116,44,navigate,Home),ButtonTone::Ghost);
    const time_t now=time(nullptr);
    if (!board_clock::validEpoch(now)) {
        text(body,"先校准时间，再记录我们的见面日期。",30,124,424);
        button("设置时间",130,180,220,48,openClockSettings,0,true);
        return;
    }
    const auto today = localDay(now);
    auto card=panel(body,16,55,448,206,paper,16);
    for (int j=0; j<4; ++j)
        colorText(text(card,diaryPeriods[j],14,50+37*j,56),muted);
    unsigned days = 0;
    for (int i=0; i<7; ++i) {
        const unsigned visits = petWeek.visits(today-6+i);
        if (visits) ++days;
        const int x = 66+53*i;
        auto label = text(card,"今天",x,12,51);
        if (i!=6) {
            const time_t date = now-(6-i)*86400;
            tm local{};
            localtime_r(&date,&local);
            lv_label_set_text_fmt(label,"%d/%d",local.tm_mon+1,local.tm_mday);
        }
        lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
        colorText(label,i==6 ? signal : muted);
        for (int j=0; j<4; ++j)
            panel(card,x+5,50+37*j,41,24,visits & (1u<<j) ? IndustrialOrange : surface,7);
        auto column=panel(card,x,4,51,193,0,9);
        lv_obj_set_style_bg_opa(column,LV_OPA_TRANSP,0);
        lv_obj_set_style_bg_opa(column,LV_OPA_10,LV_STATE_PRESSED);
        lv_obj_add_flag(column,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(column,openDiaryDay,LV_EVENT_CLICKED,reinterpret_cast<void *>(uintptr_t(today-6+i)));
    }
    auto summary=text(body,"",138,15,202);
    lv_label_set_text_fmt(summary,"近七天见面 %u 天",days);
    colorText(summary,muted);
    auto hint=text(body,"点日期看见面和专注记录",22,279,269);
    colorText(hint,muted);
    button("成长记录",300,269,164,44,navigate,PetProfile,true);
}
static void petProfilePage() {
    const time_t now=time(nullptr);
    text(body,"成长记录",16,15,152);
    styleButton(button("相伴日记",348,6,116,44,navigate,PetDiary),ButtonTone::Ghost);
    auto top=panel(body,16,56,448,124,hero,16);
    pagePet=lv_image_create(top);
    lv_obj_set_pos(pagePet,14,10);
    const unsigned energy=memory.energy(now);
    pet_player::attach(pagePet,energy>=60 ? pet_player::Speaking : energy>=25 ? pet_player::Listening : pet_player::Idle);
    auto mood=text(top,"",132,18,300);
    lv_label_set_text_fmt(mood,"%s   /   心情%s",memory.bond(),memory.mood(now));
    colorText(mood,HeroInk);
    auto status=text(top,"",132,58,310);
    if (!memory.days) updateLabel(status,"回到桌面，摸摸我的头吧!");
    else lv_label_set_text_fmt(status,"见面 %u 天    连续 %u 天",unsigned(memory.days),memory.consecutive(now));
    colorText(status,HeroMuted);
    panel(top,132,94,284,6,0x505050,3);
    if (energy) panel(top,132,94,284*energy/100,6,IndustrialOrange,3);
    auto focus=panel(body,16,190,448,68,paper,16);
    auto total=text(focus,"",16,22,418);
    lv_label_set_text_fmt(total,"陪你专注 %u 次    共 %u 分钟",unsigned(memory.sessions),unsigned(memory.focusSeconds/60));
    colorText(text(body,memory.journal ? "TF 卡记忆" : "本次开机记忆",22,279,230),muted);
    button("返回桌面",300,269,164,44,navigate,Home,true);
}
static void refreshHome(uint32_t now, uint32_t inactive) {
    if (nextEpoch) {
        char at[48];
        const time_t epoch=time(nullptr);
        const int64_t left=int64_t(nextEpoch)-int64_t(epoch);
        if (board_clock::validEpoch(epoch) && left>0 && left<=3600)
            snprintf(at,sizeof(at),"%lld 分钟后",(long long)((left+59)/60));
        else formatReminder(nextEpoch,at,sizeof(at),"%m/%d %H:%M");
        updateLabel(nextSchedule,at);
    }
    const bool busy=motionPrompt || desk_motion::recording || reminderOverlay;
    const bool interacting=surprised && now-petStart<2200;
    const bool cue=workbench::showCue(now,busy || interacting || timer.active() || !workbench::online(now));
    if (workbench::restRequested) {
        workbench::restRequested=false;
        if (!busy && !interacting && !cue && !timer.active() && !workbench::quietNow(now) && workbench::online(now)) {
            petReply("半小时啦，歇一歇",pet_player::Speaking,now);
            return;
        }
    }
    if (busy || interacting) return;
    surprised=false;
    const uint32_t idle=inactive<now-homeSince ? inactive : now-homeSince;
    const bool nap=!cue && !timer.active() && idle>=120000;
    if (nap!=sleeping) {
        sleeping=nap;
        hideWhen(petBadge,!nap);
        lv_image_set_scale(pet_player::image,nap?158:190);
    }
    if (cue) {
        const unsigned state = workbench::current.state;
        if (workbench::recap) {
            pet_player::set(pet_player::Listening);
            updateLabel(clockCaption,"工作台有新动态");
        } else {
            pet_player::set(state==2 ? pet_player::Listening : state==3 ? pet_player::Speaking : pet_player::Thinking);
            updateLabel(clockCaption,state==2 ? "看看工作台" : state==3 ? "电脑任务已结束" : "电脑任务已中断");
        }
        colorText(clockCaption,0xffb389);
        return;
    }
    if (!sleeping && !timer.active() && !workbench::quietNow(now) && now-homeSince>=nextTrick) {
        const auto mood=memory.energy(time(nullptr));
        const bool wave=mood>=60 || (esp_random()&1);
        const auto since=homeSince;
        petReply(mood>=60?"今天好开心呀!":wave?"嗨，我在这儿!":"想到了什么?",wave?pet_player::Speaking:pet_player::Thinking,now);
        homeSince=since;
        nextTrick+=now-homeSince;
        return;
    }
    pet_player::set(timer.active()?pet_player::Focus:pet_player::Idle);
    const auto &w=workbench::weather;
    char caption[64]="北京时间";
    const bool rest=timer.state==qiye::TimerState::Running && !timer.demo &&
        timer.duration-timer.remaining>=2700000 && ((timer.duration-timer.remaining)%2700000)<30000;
    if (rest) strcpy(caption,"起来活动一下吧!");
    else if (w.code>=0 && now-w.updated<1800000)
        snprintf(caption,sizeof(caption),"杭州 %s %d°C %d%%",sky(w.code),w.temperature,w.humidity);
    updateLabel(clockCaption,caption);
    colorText(clockCaption,rest?0xffb389:HeroMuted);
}
static void secretTap(lv_event_t *) {
    const auto now = millis();
    if (!secretTaps || now - secretStart > 2000) {
        secretStart = now;
        secretTaps = 0;
    }
    if (++secretTaps == 5) { page = Fortune; render(); }
}
#include "AlbumView.h"
static void homePage() {
    secretTaps = 0;
    homeSince=millis();
    nextTrick=35000+esp_random()%30001;
    sleeping=false;
    nextEpoch=0;
    surprised = false;
    auto title = text(body, "桌面", 16, 14, 72, &qiye_heading);
    lv_obj_add_flag(title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(title, 10);
    lv_obj_add_event_cb(title, secretTap, LV_EVENT_CLICKED, nullptr);
    toolShortcut = button("工具箱", 98, 7, 92, 44, navigate, Toolbox);
    styleButton(toolShortcut, ButtonTone::Ghost);
    colorText(lv_obj_get_child(toolShortcut, 0), signal);
    pcShortcut = button("", 194, 7, 110, 44, navigate, Workbench);
    styleButton(pcShortcut, ButtonTone::Ghost);
    colorText(lv_obj_get_child(pcShortcut, 0), signal);
    updateWorkbench();
    auto calendar = button("", 308, 7, 156, 44, navigate, Calendar);
    styleButton(calendar, ButtonTone::Ghost);
    dateText = lv_obj_get_child(calendar, 0);
    lv_obj_set_style_text_align(dateText, LV_TEXT_ALIGN_RIGHT, 0);
    colorText(dateText, muted);
    clockShortcut = button("点此校时", 344, 7, 116, 44, openClockSettings);

    auto clockCard = panel(body, 16, 58, 204, 188, hero, 16);
    clockBackground(clockCard);
    clockCaption = text(clockCard, "北京时间", 14, 16, 180);
    colorText(clockCaption, HeroMuted);
    lv_obj_add_flag(clockCaption, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(clockCaption, 12);
    lv_obj_add_event_cb(clockCaption, [](lv_event_t *e) {
        if (motionPrompt) beginCapture(e);
        else if (workbench::cueActive && !desk_motion::recording) {
            workbench::cueActive=false;
            page=PcEvents;
            render();
        } else if (!surprised && !desk_motion::recording && workbench::weather.code>=0 &&
                   millis()-workbench::weather.updated<1800000) {
            page=WeatherDetails;
            render();
        }
    }, LV_EVENT_CLICKED, nullptr);
    timeText = text(clockCard, "--:--", 14, 50, 177, &qiye_digits);
    if (desk_pack::info.count) {
        lv_obj_add_flag(timeText,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(timeText,navigate,LV_EVENT_CLICKED,reinterpret_cast<void *>(Album));
    }
    colorText(timeText, HeroInk);
    lv_obj_set_style_text_letter_space(timeText, -2, 0);

    auto companion = lv_image_create(clockCard);
    pet_player::attach(companion, timer.active() ? pet_player::Focus : pet_player::Idle);
    lv_image_set_scale(companion, 190);
    lv_obj_set_pos(companion, 115, 93);
    lv_obj_add_flag(companion, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(companion, patPet, LV_EVENT_SHORT_CLICKED, nullptr);
    lv_obj_add_event_cb(companion, openPetDiary, LV_EVENT_LONG_PRESSED, nullptr);
    petBadge=text(clockCard,"Zzz",155,99,44,&qiye_meta);
    colorText(petBadge,0xffb389);
    hideWhen(petBadge,true);

    auto reminder = panel(body, 232, 58, 232, 88, paper, 16);
    lv_obj_align(symbol(reminder, LV_SYMBOL_BELL, signal), LV_ALIGN_TOP_LEFT, 14, 17);
    const qiye::Task *upcoming = nullptr, *next = nullptr;
    unsigned pending = 0;
    for (uint32_t i = 0; i < tasks.count; ++i) {
        const auto &task = tasks.items[i];
        if (task.done) continue;
        ++pending;
        if (!next) next = &task;
        if (task.reminderPending() && (!upcoming || task.reminderAt < upcoming->reminderAt)) upcoming = &task;
    }
    if (upcoming) {
        char at[20];
        formatReminder(upcoming->reminderAt, at, sizeof(at), "%m/%d %H:%M");
        nextEpoch=upcoming->reminderAt;
        nextSchedule=text(reminder,at,40,14,160);
        colorText(nextSchedule,signal);
        singleLine(reminder, upcoming->title, 14, 48, 184);
        arrow(reminder, 205, 37);
        lv_obj_add_flag(reminder, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(reminder, lv_color_hex(surface), LV_STATE_PRESSED);
        lv_obj_add_event_cb(reminder, editTask, LV_EVENT_CLICKED, reinterpret_cast<void *>(upcoming->id));
    } else {
        colorText(text(reminder, "暂无定时提醒", 40, 14, 180), muted);
    }

    char count[28];
    snprintf(count, sizeof(count), "待办 %u 项", pending);
    auto shortcut = button(count, 24, 188, 105, 44, [](lv_event_t *) {
        showCompleted = false; page = Tasks; render();
    });
    styleButton(shortcut, ButtonTone::Ghost);
    colorText(lv_obj_get_child(shortcut, 0), HeroInk);

    auto card = panel(body, 232, 158, 232, 88, paper, 16);
    if (timer.active()) {
        const int index = tasks.find(timerTaskId);
        const bool paused = timer.state == qiye::TimerState::Paused;
        colorText(text(card, paused ? "已暂停" : "专注中", 14, 16, 56, &qiye_meta), muted);
        homeFocusTime = text(card, "", 72, 16, 66, &qiye_meta);
        singleLine(card, index < 0 ? "自由专注" : tasks.items[index].title, 14, 47, 120);
        button(paused ? "继续" : "返回", 374, 180, 78, 44, [](lv_event_t *) {
            page = Focus;
            if (timer.state == qiye::TimerState::Paused) timer.start(millis());
            render();
        }, 0, true);
    } else {
        char duration[40];
        snprintf(duration, sizeof(duration), "%lu 分钟", next ? (unsigned long)next->minutes : 25ul);
        colorText(text(card, duration, 14, 16, 130, &qiye_meta), muted);
        singleLine(card, next ? next->title : "自由专注", 14, 47, 120);
        button("开始", 374, 180, 78, 44, next ? startTask : freeFocus, next ? next->id : 0, true);
    }
    refreshHome(millis(),0);
}
static void petAt(int x, int y, pet_player::Pose pose) {
    pagePet=lv_image_create(body);lv_obj_set_pos(pagePet,x,y);
    pet_player::attach(pagePet,pose);
}
#include "FortuneView.h"
#include "ToolboxView.h"
static void motionFeedback(uint32_t now) {
    if (page == ToolPlay) {
        rollTool(nullptr);
    } else if (page == Fortune) {
        if (!drawing) {
            startFortune(cupsMode);
            updateLabel(fortuneTag, "感应到了");
        }
    } else if (page == Home) {
        petReply("感应到了!",pet_player::Listening,now);
    }
}
static void finishFocus(lv_event_t *) {
    advance();
    if (timer.state != qiye::TimerState::Running && timer.state != qiye::TimerState::Paused) return;
    const uint32_t seconds=(timer.duration-timer.remaining)/1000;
    if (seconds) {
        qiye::FocusTimer partial=timer;partial.duration=seconds*1000;
        recordFocus(partial);
    }
    timer.reset();page=History;render();
}
static void demoExpression(lv_event_t *) {
    expressionDemo=!expressionDemo;expressionStart=millis();expressionStep=-1;render();
}
static void freeFocus(lv_event_t *) {
    if(timer.configure(25*60000,false))timerTaskId=0;
    page=Focus;render();
}
static void openGap(lv_event_t *event) {
    gapBudget = eventValue(event);
    page = Gap;
    render();
}
static void startGap(lv_event_t *event) {
    const int index = tasks.find(eventValue(event));
    if (timer.active()) { page = Focus; render(); return; }
    if (index < 0 || tasks.items[index].done || tasks.items[index].minutes > gapBudget) {
        render();
        return;
    }
    beginTaskFocus(index, gapBudget - tasks.items[index].minutes);
}
static void gapPage() {
    const auto plan = qiye::planGap(tasks, gapBudget);
    text(body, "空档计划", 16, 16, 130);
    auto summary = text(body, "", 144, 16, 202);
    lv_label_set_text_fmt(summary, "安排 %u / %u 分钟", plan.minutes, gapBudget);
    colorText(summary, muted);
    styleButton(button("返回任务", 348, 6, 116, 44, navigate, Tasks), ButtonTone::Ghost);
    const unsigned options[] = {10, 20, 30, 45};
    for (int i = 0; i < 4; ++i) {
        char label[24];
        snprintf(label, sizeof(label), "%u 分钟", options[i]);
        auto choice = button(label, 16 + i * 114, 56, 106, 44, openGap, options[i]);
        selectSegment(choice, gapBudget == options[i]);
    }
    auto list = panel(body, 16, 110, 448, 140, paper, 16);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    unsigned first = 0, row = 0;
    for (unsigned i = 0; i < tasks.count; ++i) {
        if (!(plan.mask & (1u << i))) continue;
        const auto &task = tasks.items[i];
        if (!row) first = task.id;
        const int y = 10 + 45 * row++;
        auto number = text(list, "", 16, y, 34);
        lv_label_set_text_fmt(number, "%02u", row);
        colorText(number, signal);
        singleLine(list, task.title, 58, y, 278);
        auto duration = text(list, "", 342, y, 96);
        lv_label_set_text_fmt(duration, "%u 分钟", unsigned(task.minutes));
        colorText(duration, muted);
    }
    if (!first) {
        text(list, "没有合适的待办", 16, 34, 400);
        colorText(text(list, "换个时长，或添加一件小事。", 16, 76, 410), muted);
    }
    auto rest = text(body, "", 16, 276, 220);
    lv_label_set_text_fmt(rest, "%u 件  余 %u 分钟", plan.count, gapBudget - plan.minutes);
    if (timer.active()) button("返回专注", 242, 262, 222, 48, navigate, Focus, true);
    else if (first) button("开始第一项", 242, 262, 222, 48, startGap, first, true);
    else button("查看任务", 242, 262, 222, 48, navigate, Tasks, true);
}
static void tasksPage() {
    text(body, "任务", 16, 14, 90, &qiye_heading);
    panel(body, 194, 4, 270, 50, surface);
    unsigned completed = 0;
    for (uint32_t i = 0; i < tasks.count; ++i) completed += tasks.items[i].done;
    char pendingLabel[32], completedLabel[32];
    snprintf(pendingLabel, sizeof(pendingLabel), "待办 %u", unsigned(tasks.count - completed));
    snprintf(completedLabel, sizeof(completedLabel), "已完成 %u", completed);
    auto pending = button(pendingLabel, 197, 7, 132, 44, filterTasks, 0);
    auto done = button(completedLabel, 329, 7, 132, 44, filterTasks, 1);
    selectSegment(pending, !showCompleted);
    selectSegment(done, showCompleted);

    const unsigned visible = showCompleted ? completed : tasks.count - completed;
    auto list = panel(body, 16, 58, 448, 150, paper, 15);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    if (!visible) {
        colorText(text(list, showCompleted ? "暂无已完成任务" : "暂无待办任务", 13, 13, 250), muted);
    }
    int y = 0;
    for (uint32_t i = 0; i < tasks.count; ++i) {
        const auto &task = tasks.items[i];
        if (bool(task.done) != showCompleted) continue;
        if (y != 0) panel(list, 0, y, 440, 1, line, 0);
        auto row = panel(list, 0, y + 1, 440, 49, paper, 0);
        auto check = lv_button_create(row);
        lv_obj_remove_style_all(check);
        lv_obj_set_pos(check, 4, 2);
        lv_obj_set_size(check, 44, 44);
        styleButton(check, ButtonTone::Ghost);
        lv_obj_set_style_pad_all(check, 0, 0);
        auto circle = panel(check, 0, 0, 19, 19, task.done ? accent : paper, LV_RADIUS_CIRCLE, true);
        lv_obj_set_style_border_color(circle, lv_color_hex(accent), 0);
        lv_obj_center(circle);
        if (task.done) symbol(circle, LV_SYMBOL_OK, onAccent);
        lv_obj_add_event_cb(check, taskToggle, LV_EVENT_CLICKED, reinterpret_cast<void *>(task.id));

        auto detail = panel(row, 46, 0, 298, 49, paper, 0);
        lv_obj_add_flag(detail, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(detail, lv_color_hex(surface), LV_STATE_PRESSED);
        lv_obj_add_event_cb(detail, editTask, LV_EVENT_CLICKED, reinterpret_cast<void *>(task.id));
        auto title = text(detail, task.title, 6, 2, 285);
        lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
        lv_obj_set_height(title, 22);
        if (task.done) {
            lv_obj_set_style_text_decor(title, LV_TEXT_DECOR_STRIKETHROUGH, 0);
            colorText(title, muted);
        }
        char meta[56];
        if (task.reminderPending()) {
            char at[20];
            formatReminder(task.reminderAt, at, sizeof(at), "%m/%d %H:%M");
            snprintf(meta, sizeof(meta), "%s · %lu 分钟", at, (unsigned long)task.minutes);
        } else if (task.reminderFired) {
            snprintf(meta, sizeof(meta), "%lu 分钟 · 已提醒", (unsigned long)task.minutes);
        } else {
            snprintf(meta, sizeof(meta), "%lu 分钟", (unsigned long)task.minutes);
        }
        colorText(text(detail, meta, 6, 25, 285, task.reminderFired ? &qiye_cn : &qiye_meta), muted);
        if (!task.done && !timer.active()) {
            auto start = button("开始", 354, 2, 80, 44, startTask, task.id);
            lv_obj_set_parent(start, row);
            lv_obj_set_pos(start, 354, 2);
            lv_obj_set_style_radius(start, 22, 0);
        } else {
            arrow(row, 410, 16);
        }
        if (timer.active() && task.id == timerTaskId) lv_obj_add_state(check, LV_STATE_DISABLED);
        y += 50;
    }
    button(timer.active() ? "返回计时" : "自由专注", 16, 213, 140, 44, freeFocus);
    button("空档计划", 164, 213, 140, 44, openGap, 20);
    auto add = button(tasks.count == 8 ? "任务已满" : "+ 新增", 316, 213, 148, 44, editTask, 0, true);
    if (tasks.count == 8) lv_obj_add_state(add, LV_STATE_DISABLED);
}
static void editorPage() {
    editorDelay = 0;
    button("返回", 8, 4, 64, 44, navigate, Tasks);
    const int index = tasks.find(editId);
    if (index >= 0 && !timer.active() && !tasks.items[index].done)
        button("开始专注", 80, 4, 100, 44, startTask, editId);
    text(body, "名称", 12, 61, 44);
    editTitle = lv_textarea_create(body);
    styleField(editTitle);
    lv_obj_set_pos(editTitle, 58, 52); lv_obj_set_size(editTitle, 245, 40);
    lv_textarea_set_one_line(editTitle, true); lv_textarea_set_max_length(editTitle, 31);
    lv_textarea_set_text(editTitle, index >= 0 ? tasks.items[index].title : "");
    lv_textarea_set_placeholder_text(editTitle, "临时提醒");
    text(body, "分钟", 315, 61, 54);
    editMinutes = lv_textarea_create(body);
    styleField(editMinutes);
    lv_obj_set_pos(editMinutes, 374, 52); lv_obj_set_size(editMinutes, 96, 40);
    lv_textarea_set_one_line(editMinutes, true); lv_textarea_set_accepted_chars(editMinutes, "0123456789");
    lv_textarea_set_max_length(editMinutes, 3);
    char value[8]; snprintf(value, sizeof(value), "%lu", index >= 0 ? (unsigned long)tasks.items[index].minutes : 25ul);
    lv_textarea_set_text(editMinutes, value);
    button("保存", 390, 4, 80, 44, saveEditor, 0, true);
    if (editId) button("删除", 308, 4, 74, 44, requestDelete);
    text(body, "提醒", 12, 106, 44);
    editReminder = lv_textarea_create(body);
    styleField(editReminder);
    lv_obj_set_pos(editReminder, 58, 96);
    lv_obj_set_size(editReminder, 190, 40);
    lv_textarea_set_one_line(editReminder, true);
    lv_textarea_set_accepted_chars(editReminder, "0123456789- :");
    lv_textarea_set_max_length(editReminder, 16);
    lv_textarea_set_placeholder_text(editReminder, "YYYY-MM-DD HH:MM");
    char at[20];
    formatReminder(index >= 0 ? tasks.items[index].reminderAt : 0, at, sizeof(at), "%Y-%m-%d %H:%M");
    lv_textarea_set_text(editReminder, at);
    button("1分", 252, 96, 50, 44, pickEditorDelay, 60);
    button("5分", 306, 96, 50, 44, pickEditorDelay, 300);
    button("15分", 360, 96, 56, 44, pickEditorDelay, 900);
    button("清除", 420, 96, 50, 44, pickEditorDelay);
    editorMessage = text(body, "点时间可输入 · 北京时间", 12, 144, 450);
    lv_obj_add_event_cb(editReminder, [](lv_event_t *) {
        editorDelay = 0;
        lv_label_set_text(editorMessage, "点保存后生效");
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    auto keyboard = createTouchKeyboard(150);
    addDateKeyboard(keyboard);
    lv_keyboard_set_textarea(keyboard, editTitle);
    lv_obj_add_event_cb(editTitle, inputFocus, LV_EVENT_FOCUSED, keyboard);
    lv_obj_add_event_cb(editMinutes, inputFocus, LV_EVENT_FOCUSED, keyboard);
    lv_obj_add_event_cb(editReminder, inputFocus, LV_EVENT_FOCUSED, keyboard);
}
static void connectPage() {
    text(body, "用手机，写下要做的事。", 16, 53, 448, &qiye_heading);
    text(body, "连接设备热点", 16, 110, 210);
    text(body, "QIYE-Desk", 16, 142, 210, &qiye_heading);
    text(body, "密码  qiye2026", 16, 180, 210);
    text(body, "浏览器打开", 236, 110, 220);
    text(body, "192.168.4.1", 236, 142, 224, &qiye_heading);
    text(body, "输入中文、编辑时长、同步时间", 16, 222, 310);
    button("回到任务", 344, 208, 120, 44, navigate, Tasks, true);
}
static void focusPage() {
    text(body, "专注", 16, 14, 96, &qiye_heading);
    if (timer.state == qiye::TimerState::Finished && gapLeft && timerTaskId &&
        qiye::planGap(tasks, gapLeft).count) {
        char label[40];
        snprintf(label, sizeof(label), "接着安排 %u 分钟", gapLeft);
        button(label, 112, 7, 224, 44, openGap, gapLeft, true);
    }
    auto history = button("完成记录", 344, 7, 120, 44, navigate, History);
    styleButton(history, ButtonTone::Ghost);
    auto card = panel(body, 16, 58, 204, 188, hero, 16);
    const int current = tasks.find(timerTaskId);
    auto title = singleLine(card, current >= 0 ? tasks.items[current].title : "自由专注", 12, 22, 180);
    colorText(title, HeroMuted);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    timerText = text(card, "25:00", 4, 73, 196, &qiye_digits);
    colorText(timerText, HeroInk);
    lv_obj_set_style_text_align(timerText, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_letter_space(timerText, -2, 0);
    progress = lv_bar_create(card);
    lv_obj_set_pos(progress, 16, 150);
    lv_obj_set_size(progress, 172, 6);
    lv_obj_set_style_bg_color(progress, lv_color_hex(0x555555), 0);
    lv_obj_set_style_bg_color(progress, lv_color_hex(IndustrialOrange), LV_PART_INDICATOR);
    const bool locked = timer.active();
    if (!locked) {
        const char *labels[] = {"25 分钟", "5 分钟", "10 秒演示"};
        const uint32_t durations[] = {1500, 300, 10};
        for (int i = 0; i < 3; ++i) {
            auto choice = button(labels[i], 232 + i * 76, 58, i == 2 ? 80 : 74, 44, setDuration, durations[i]);
            lv_obj_set_style_text_font(lv_obj_get_child(choice, 0), &qiye_meta, 0);
            selectSegment(choice, timer.duration == durations[i] * 1000u && timerTaskId == 0);
        }
    } else {
        panel(body, 232, 58, 232, 44, paper, 16);
        char duration[48];
        snprintf(duration, sizeof(duration), "%lu 分 %lu 秒", (unsigned long)(timer.duration / 60000), (unsigned long)(timer.duration / 1000 % 60));
        text(body, duration, 248, 70, 200);
    }
    timerHint = text(body, "", 232, 113, 232, &qiye_meta);
    lv_obj_set_style_text_align(timerHint, LV_TEXT_ALIGN_CENTER, 0);
    colorText(timerHint, muted);
    mainAction = button("开始", 232, 144, 232, 48, timerAction, 0, true);
    button("重置", 232, 202, 110, 44, resetTimer);
    auto finish = button("结束专注", 354, 202, 110, 44, [](lv_event_t *) {
        auto box = lv_msgbox_create(nullptr);
        lv_obj_set_style_text_font(box, &qiye_cn, 0);
        lv_msgbox_add_text(box, "确认结束专注？");
        for (int i = 0; i < 2; ++i) {
            auto action = lv_msgbox_add_footer_button(box, i ? "结束" : "取消");
            lv_obj_add_event_cb(action, [](lv_event_t *event) {
                lv_msgbox_close_async(static_cast<lv_obj_t *>(lv_event_get_user_data(event)));
            }, LV_EVENT_CLICKED, box);
            if (i) lv_obj_add_event_cb(action, finishFocus, LV_EVENT_CLICKED, nullptr);
        }
    });
    if (!locked) lv_obj_add_state(finish, LV_STATE_DISABLED);
    updateTimer();
}
static const char *voiceError(voice_audio::Fault fault) {
    using voice_audio::Fault;
    switch (fault) {
        case Fault::Memory: return "录音内存不足，请重启";
        case Fault::Codec: return "音频芯片初始化失败，请重启";
        case Fault::I2S: return "音频总线启动失败，请重启";
        case Fault::Worker: return "音频任务启动失败，请重启";
        case Fault::Read: return "录音超时，点重试再录一次";
        case Fault::Write: return "回放失败，点重试再录一次";
        default: return "音频尚未就绪";
    }
}
static void voiceHold(lv_event_t *event) {
    expressionDemo = false;
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
        voice_audio::retry();
        if (voice_audio::press(cloudVoice)) voiceTaskStatus[0] = '\0';
    } else if (lv_event_get_code(event) == LV_EVENT_RELEASED) {
        voice_audio::release();
    } else if (lv_event_get_code(event) == LV_EVENT_PRESS_LOST) {
        voice_audio::cancel();
    }
    updateVoice();
}
static void voiceReplay(lv_event_t *) { expressionDemo=false;voice_audio::replay();updateVoice(); }
static void voiceStop(lv_event_t *) { expressionDemo=false;voice_audio::cancel();updateVoice(); }
static void selectVoiceMode(lv_event_t *event) {
    cloudVoice = eventValue(event) != 0;
    selectSegment(cloudModeButton, cloudVoice);
    selectSegment(localModeButton, !cloudVoice);
    updateVoice();
}
static void previewPet(lv_event_t *event) {
    const auto phase=voice_audio::snapshot().phase;
    if (phase!=voice_audio::Phase::Recording && phase!=voice_audio::Phase::Playing &&
        phase!=voice_audio::Phase::Recognizing) demoExpression(event);
}
#include "FactsView.h"
#include "AgentView.h"
static void updateVoice() {
    if (page!=Assistant || !voiceTitle) return;
    using voice_audio::Phase;
    using voice_audio::SpeechResult;
    const auto audio=voice_audio::snapshot();
    const bool configured=voice_audio::gatewayConfigured();
    const bool clockValid = board_clock::validEpoch(time(nullptr));
    const bool online = WiFi.status() == WL_CONNECTED;
    const bool busy=audio.phase==Phase::Recording || audio.phase==Phase::Playing ||
        audio.phase==Phase::Recognizing;
    const bool recoverable=audio.phase==Phase::Error && !audio.working &&
        (audio.fault==voice_audio::Fault::Read || audio.fault==voice_audio::Fault::Write);
    const char *title=configured?"说一句，我来记录。":"说一句，我来回放。";
    const char *action = "按住说话";
    const char *releaseHint = cloudVoice ? "松开发送" : configured ? "松开后识别" : "松开后回放";
    char hint[100];
    snprintf(hint, sizeof(hint), "%s", releaseHint);
    const char *shownHint=hint;
    if (cloudVoice) {
        title="一分钟后提醒我交报告";
        snprintf(hint,sizeof(hint),"%s",!clockValid ? "请先校时，再使用云端对话" : online ?
            "松开后发送，显示字幕并播报" : "请先在设置中连接无线网络");
    }
    if (audio.phase==Phase::Recording) {
        title=reminderDuringSpeech ? "提醒到时，松开后查看" : "正在听你说。";
        action="松开处理";
        snprintf(hint, sizeof(hint), "%s · %.1f / 10 秒", releaseHint, audio.bytes / double(voice_audio::BytesPerSecond));
    } else if (audio.phase==Phase::Recognizing) {
        title="正在识别。";action="正在识别";
        snprintf(hint,sizeof(hint),"正在等待电脑返回文字");
        if (audio.chatTurn) { title="云端对话"; action="请稍候"; shownHint=audio.chatText[0]?audio.chatText:"点停止可取消"; }
    } else if (audio.phase==Phase::Playing) {
        title="这是刚才的声音。";action="正在回放";
        snprintf(hint,sizeof(hint),"回放 %.1f 秒 · 点停止可打断",audio.bytes/double(voice_audio::BytesPerSecond));
        if (audio.chatTurn && audio.working && audio.speech==SpeechResult::None) {
            title="正在回答"; action="正在回答";
            shownHint=audio.chatText[0]?audio.chatText:"点停止可打断";
        }
        if (audio.reminderPlaying) {
            title="提醒响铃";
            snprintf(hint,sizeof(hint),"点停止可打断");
        }
    } else if (audio.phase==Phase::TooShort) {
        title="再多说一点吧。";
        snprintf(hint,sizeof(hint),"录音不足0.25秒，请按住再说");
    } else if (audio.phase==Phase::Error || audio.phase==Phase::Unavailable) {
        title="音频还没准备好。";action=recoverable?"重试并录音":"音频不可用";
        snprintf(hint,sizeof(hint),"%s",voiceError(audio.fault));
    } else if (cloudVoice && (audio.speech==SpeechResult::Activation ||
               audio.speech==SpeechResult::ChatReply || audio.speech==SpeechResult::ChatError)) {
        title=audio.speech==SpeechResult::Activation?"首次绑定小智":
              audio.speech==SpeechResult::ChatReply?"刚才的回答":"对话未完成";
        shownHint=audio.chatText;
    } else if (audio.speech==SpeechResult::Recognized) {
        title=voiceTaskStatus[0] ? "语音任务" : "刚才说的是";
        shownHint=voiceTaskStatus[0] ? voiceTaskStatus : audio.transcript;
        auto query=audio.fact;
        if (query!=Fact::None) {
            title=topics[(int)query].label;
            readFact(query,hint);
            shownHint=hint;
        }
    } else if (audio.speech==SpeechResult::NoSpeech) {
        title="没听清，再试一次。";
        snprintf(hint,sizeof(hint),"可以先重放上一段");
    } else if (audio.speech==SpeechResult::GatewayUnavailable) {
        title="识别服务未响应";
        snprintf(hint,sizeof(hint),"请检查电脑服务，录音可重放");
    } else if (audio.bytes) {
        snprintf(hint,sizeof(hint),"上一段 %.1f 秒 · 可以重放",audio.bytes/double(voice_audio::BytesPerSecond));
    }
    if (expressionDemo && !busy) {
        snprintf(hint,sizeof(hint),"表情预览 · 点角色停止");
        shownHint=hint;
    }
    updateLabel(voiceTitle,title);
    updateLabel(voiceHint,shownHint);
    updateLabel(lv_obj_get_child(recordButton,0),action);
    lv_bar_set_value(voiceLevel,audio.peak*100u/32768,LV_ANIM_OFF);
    const bool unavailable=audio.phase==Phase::Unavailable || (audio.phase==Phase::Error && !recoverable);
    auto modeLabel = lv_obj_get_child(localModeButton, 0);
    const char *modeAction = configured ? "局域网识别" : "本地录音";
    updateLabel(modeLabel, modeAction);
    if (busy) {
        lv_obj_add_state(factsShortcut, LV_STATE_DISABLED);
        lv_obj_add_state(cloudModeButton, LV_STATE_DISABLED);
        lv_obj_add_state(localModeButton, LV_STATE_DISABLED);
    } else {
        lv_obj_remove_state(factsShortcut, LV_STATE_DISABLED);
        lv_obj_remove_state(cloudModeButton, LV_STATE_DISABLED);
        lv_obj_remove_state(localModeButton, LV_STATE_DISABLED);
    }
    if (unavailable || audio.phase==Phase::Recognizing || audio.phase==Phase::Playing ||
        (cloudVoice && !busy && (!online || !clockValid)))
        lv_obj_add_state(recordButton,LV_STATE_DISABLED);
    else lv_obj_remove_state(recordButton,LV_STATE_DISABLED);
    if (audio.phase==Phase::Ready && audio.bytes>=voice_audio::MinBytes && !audio.working) lv_obj_remove_state(replayButton,LV_STATE_DISABLED);
    else lv_obj_add_state(replayButton,LV_STATE_DISABLED);
    if (busy) lv_obj_remove_state(stopButton,LV_STATE_DISABLED);
    else lv_obj_add_state(stopButton,LV_STATE_DISABLED);
    if (displayedVoicePhase!=static_cast<int>(audio.phase)) {
        displayedVoicePhase=static_cast<int>(audio.phase);
        const bool recording = audio.phase == Phase::Recording;
        lv_obj_set_style_bg_color(recordButton, lv_color_hex(recording ? signal : accent), 0);
        if (!expressionDemo) pet_player::set(audio.phase==Phase::Recording?pet_player::Listening:
            audio.phase==Phase::Recognizing?pet_player::Thinking:
            audio.phase==Phase::Playing?pet_player::Speaking:pet_player::Idle);
    }
}
static void assistantPage() {
    expressionStep = -1;
    displayedVoicePhase = -1;
    text(body, "助手", 16, 14, 150, &qiye_heading);
    factsShortcut=button("查数据",89,7,82,44,navigate,Facts);
    auto help = button("用法", 304, 7, 72, 44, [](lv_event_t *) {
        auto box = lv_msgbox_create(nullptr);
        lv_obj_set_width(box, 440);
        lv_obj_set_style_bg_color(box, lv_color_hex(paper), 0);
        lv_obj_set_style_text_font(box, &qiye_cn, 0);
        lv_msgbox_add_title(box, "语音任务");
        lv_msgbox_add_text(box, "查一下今日专注 / 查一下电脑负载\n还有几个待办 / 奶蛙心情怎么样\n新增任务交报告\n一分钟后提醒我交报告\n把交报告改名为提交报告\n把交报告的提醒改到十分钟后\n完成任务交报告 / 删除任务交报告");
        auto close = lv_msgbox_add_footer_button(box, "知道了");
        styleButton(close, ButtonTone::Primary);
        colorText(lv_obj_get_child(close, 0), onAccent);
        lv_obj_add_event_cb(close, [](lv_event_t *e) {
            lv_msgbox_close_async(static_cast<lv_obj_t *>(lv_event_get_user_data(e)));
        }, LV_EVENT_CLICKED, box);
    });
    styleButton(help, ButtonTone::Ghost);
    button("设置", 384, 7, 80, 44, navigate, Settings);

    auto artCard = panel(body, 16, 58, 164, 138, paper, 16);
    ring(artCard, 19, 0, 126, line);
    ring(artCard, 30, 10, 104, line);
    petAt(50, 66, pet_player::Idle);
    lv_obj_add_flag(pagePet, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pagePet, previewPet, LV_EVENT_CLICKED, nullptr);
    voiceLevel = lv_bar_create(artCard);
    lv_obj_set_pos(voiceLevel, 32, 121);
    lv_obj_set_size(voiceLevel, 100, 4);
    lv_obj_set_style_bg_color(voiceLevel, lv_color_hex(surface), 0);
    lv_obj_set_style_bg_color(voiceLevel, lv_color_hex(IndustrialOrange), LV_PART_INDICATOR);
    button("智能助手",178,7,112,44,navigate,AgentPage,true);
    clockShortcut = button("点此校时", 178, 7, 112, 44, openClockSettings);

    voiceTitle = singleLine(body, "", 192, 56, 272);
    voiceHint = text(body, "", 192, 80, 272);
    lv_obj_set_height(voiceHint, 46);
    lv_label_set_long_mode(voiceHint, LV_LABEL_LONG_DOT);
    colorText(voiceHint, muted);
    panel(body, 192, 129, 272, 50, surface);
    cloudModeButton = button("云端对话", 195, 132, 133, 44, selectVoiceMode, 1);
    localModeButton = button("", 328, 132, 133, 44, selectVoiceMode, 0);
    selectSegment(cloudModeButton, cloudVoice);
    selectSegment(localModeButton, !cloudVoice);

    recordButton = button("按住说话", 192, 187, 272, 48, voiceHold, 0, true);
    lv_obj_remove_event_cb(recordButton, voiceHold);
    lv_obj_add_event_cb(recordButton, voiceHold, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(recordButton, voiceHold, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(recordButton, voiceHold, LV_EVENT_PRESS_LOST, nullptr);
    replayButton = button("重放录音", 16, 202, 92, 44, voiceReplay);
    stopButton = button("停止", 110, 202, 70, 44, voiceStop);
    styleButton(replayButton, ButtonTone::Ghost);
    styleButton(stopButton, ButtonTone::Ghost);
    updateVoice();
}
static void historyPage() {
    text(body, "完成记录", 16, 48, 160, &qiye_heading);
    button("近七天", 238, 38, 118, 44, navigate, WeekView, true);
    button("返回", 366, 38, 98, 44, navigate, Focus);
    char summary[100];
    snprintf(summary, sizeof(summary), "累计 %lu 次 · %lu 分钟", (unsigned long)saved.completed, (unsigned long)(saved.seconds / 60));
    text(body, summary, 16, 90, 448);
    text(body, "演示单独标记 · 最近六条", 16, 119, 448);
    if (saved.count == 0) text(body, "完成一次计时后会显示在这里", 16, 174, 448);
    for (uint32_t i = 0; i < saved.count; ++i) {
        char line[100];
        snprintf(line, sizeof(line), "%lu   %s  %lu分%02lu秒", (unsigned long)(i + 1), saved.records[i].demo ? "演示" : "专注",
                 (unsigned long)(saved.records[i].seconds / 60), (unsigned long)(saved.records[i].seconds % 60));
        text(body, line, 16 + (i / 3) * 230, 152 + i % 3 * 32, 218);
    }
}
static void weekPage() {
    text(body,"近七天专注",16,16,238);
    styleButton(button("完成记录",248,6,112,44,navigate,History),ButtonTone::Ghost);
    styleButton(button("返回",368,6,96,44,navigate,Focus),ButtonTone::Ghost);
    const time_t now=time(nullptr);
    if (!board_clock::validEpoch(now)) {
        text(body,"先校准时间，再按日期统计专注。",28,130,430);
        button("设置时间",130,184,220,48,openClockSettings,0,true);
        return;
    }
    const uint32_t today=localDay(now);
    uint32_t total=0, peak=0, seconds[7];
    int activeDays=0;
    for (int i=0;i<7;++i) {
        seconds[i]=focusWeek.secondsOn(today-6+i);
        total+=seconds[i];
        if (seconds[i]>peak) peak=seconds[i];
        if (seconds[i]) ++activeDays;
    }
    auto card=panel(body,16,57,448,211,paper,18);
    auto heading=text(card,"",15,14,420);
    lv_label_set_text_fmt(heading,"累计 %u 分钟    专注 %d 天    今天 %u 分钟",
                          (unsigned)(total/60),activeDays,(unsigned)(seconds[6]/60));
    for (int i=0;i<7;++i) {
        const int x=9+i*62;
        const int h=peak ? (int)(seconds[i]*80/peak) : 0;
        const auto color=i==6 ? IndustrialOrange : ink;
        panel(card,x+14,160-h,30,h+3,seconds[i]?color:line,5);
        auto number=text(card,"",x,132-h,58);
        if (seconds[i] && seconds[i]<60) updateLabel(number,"<1");
        else lv_label_set_text_fmt(number,"%u",(unsigned)(seconds[i]/60));
        lv_obj_set_style_text_align(number,LV_TEXT_ALIGN_CENTER,0);
        auto label=text(card,"今天",x,174,58);
        if (i!=6) {
            const time_t date=now-(6-i)*86400;
            tm t{};localtime_r(&date,&t);
            lv_label_set_text_fmt(label,"%d/%d",t.tm_mon+1,t.tm_mday);
        }
        lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
        colorText(label,i==6 ? signal : muted);
    }
    auto hint=text(body,total ? "按结束日期统计，演示计时不计入" : "完成一段专注后，图表会自动更新",0,282,480);
    lv_obj_set_style_text_align(hint,LV_TEXT_ALIGN_CENTER,0);
    colorText(hint,muted);
}
static void calendarPage() {
    tm now = {};
    const bool synced = clockNow(now);
    if (!synced) { now.tm_year = 126; now.tm_mon = 10; now.tm_mday = 1; }
    tm first = now;
    first.tm_mon += monthOffset;
    first.tm_mday = 1;
    first.tm_hour = 12;
    first.tm_isdst = -1;
    mktime(&first);
    char title[32];
    strftime(title, sizeof(title), "%Y / %m", &first);
    text(body, title, 16, 48, 140);
    if (!synced) text(body, "设备时间未同步", 16, 78, 140);
    const char *week[] = {"日", "一", "二", "三", "四", "五", "六"};
    for (int i = 0; i < 7; ++i) text(body, week[i], 168 + i * 44, 48, 32);
    tm last = first;
    ++last.tm_mon;
    last.tm_mday = 0;
    mktime(&last);
    for (int day = 1; day <= last.tm_mday; ++day) {
        char number[4];
        snprintf(number, sizeof(number), "%d", day);
        const int cell = first.tm_wday + day - 1;
        auto label = text(body, number, 168 + cell % 7 * 44, 78 + cell / 7 * 29, 34);
        if (synced && monthOffset == 0 && day == now.tm_mday) colorText(label, signal);
    }
    button("上个月", 16, 104, 124, 44, changeMonth, -1);
    button("本月", 16, 154, 124, 44, changeMonth, 0);
    button("下个月", 16, 204, 124, 44, changeMonth, 1);
}
static void touchCheckPage() {
    // Keep just one target active. A mirrored touch must not advance the sequence.
    static constexpr lv_point_t targets[] = {{32,32}, {448,32}, {448,288}, {32,288}, {240,160}};
    static unsigned step;
    step = 0;
    auto status = text(body, "请点击圆点中心", 80, 76, 320);
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    auto dot = button("1", targets[0].x - 24, targets[0].y - 24, 48, 48, [](lv_event_t *event) {
        auto target = static_cast<lv_obj_t *>(lv_event_get_target(event));
        auto label = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
        lv_point_t point;
        lv_indev_get_point(lv_indev_active(), &point);
        ++step;
        lv_label_set_text_fmt(label, "%u / 5    X %d    Y %d", step, (int)point.x, (int)point.y);
        if (step == 5) {
            lv_obj_add_flag(target, LV_OBJ_FLAG_HIDDEN);
            auto done = text(body, "五点触摸检查完成", 80, 148, 320);
            lv_obj_set_style_text_align(done, LV_TEXT_ALIGN_CENTER, 0);
            return;
        }
        lv_obj_set_pos(target, targets[step].x - 24, targets[step].y - 24);
        lv_label_set_text_fmt(lv_obj_get_child(target, 0), "%u", step + 1);
    }, reinterpret_cast<intptr_t>(status), true);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    button("返回设置", 170, 248, 140, 48, navigate, Settings);
}
static void settingsPage() {
    char source[48];
    const unsigned states = pet_player::availableStates();
    if (!pet_player::mounted) strcpy(source, "SD 未挂载");
    else if (!states) strcpy(source, "SD 无可用帧");
    else if (!pet_player::buffer) strcpy(source, "SD 内存不足");
    else snprintf(source, sizeof(source), "SD %u/6", states);
    colorText(text(body, source, 94, 10, 138), muted);
    text(body, "设置", 20, 43, 200, &qiye_heading);
    char brightness[48];
    snprintf(brightness, sizeof(brightness), "屏幕亮度  %lu%%", (unsigned long)saved.brightness);
    brightnessText = text(body, brightness, 20, 78, 180);
    auto slider = lv_slider_create(body);
    lv_obj_set_pos(slider, 32, 114);
    lv_obj_set_size(slider, 164, 14);
    lv_slider_set_range(slider, 15, 100);
    lv_slider_set_value(slider, saved.brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(accent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(accent), LV_PART_KNOB);
    lv_obj_add_event_cb(slider, brightnessChanged, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(slider, brightnessChanged, LV_EVENT_RELEASED, nullptr);
    button(saved.dark ? "切换浅色" : "切换深色", 16, 150, 204, 44, setTheme);
    button("触摸检查", 16, 204, 204, 44, navigate, TouchCheck);
    button("日期与时间", 232, 42, 232, 44, openClockSettings);
    button("无线网络", 232, 96, 232, 44, scanNetwork);
    button("手机管理页", 232, 150, 232, 44, navigate, Connect);
    button("音量和试音", 232, 204, 232, 44, navigate, AudioSettings);
}
static void audioSettingsPage() {
    text(body, "音量和试音", 20, 57, 200, &qiye_cn);
    button("返回", 364, 46, 100, 44, navigate, Settings);
    char value[32];
    snprintf(value, sizeof(value), "音量 %u%%", voice_audio::volume());
    volumeText = text(body, value, 20, 100, 420);
    auto slider = lv_slider_create(body);
    lv_obj_set_pos(slider, 32, 157);
    lv_obj_set_size(slider, 414, 14);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, voice_audio::volume(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider, lv_color_hex(surface), 0);
    lv_obj_set_style_bg_color(slider, lv_color_hex(IndustrialOrange), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_hex(accent), LV_PART_KNOB);
    lv_obj_add_event_cb(slider, [](lv_event_t *event) {
        const uint8_t percent = lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(event)));
        voice_audio::setVolume(percent);
        lv_label_set_text_fmt(volumeText, "音量 %u%%", percent);
    }, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(slider, [](lv_event_t *event) {
        const uint8_t percent = lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(event)));
        if (!saveVolume(percent)) lv_label_set_text(volumeText, "保存失败");
    }, LV_EVENT_RELEASED, nullptr);
    button("扬声器试音", 16, 201, 448, 44, [](lv_event_t *) {
        if (voice_audio::volume() == 0) lv_label_set_text(volumeText, "当前静音");
        else if (!voice_audio::testSpeaker()) lv_label_set_text(volumeText, "音频忙或不可用");
        else lv_label_set_text_fmt(volumeText, "音量 %u%%", voice_audio::volume());
    }, 0, true);
}
static void saveClockInput(lv_event_t *) {
    uint64_t epoch;
    if (!parseReminderDate(lv_textarea_get_text(clockInput), epoch) || !board_clock::setUnixTime(epoch)) {
        lv_label_set_text(clockMessage, "请输入有效日期和时间");
        return;
    }
    lv_label_set_text(clockMessage, "设备时间已更新");
}
static void clockSettingsPage() {
    text(body, "日期与时间", 16, 14, 200, &qiye_heading);
    button("返回", 364, 6, 100, 44, navigate, clockReturn);
    text(body, "北京时间", 16, 68, 88);
    clockInput = lv_textarea_create(body);
    styleField(clockInput);
    lv_obj_set_pos(clockInput, 108, 56);
    lv_obj_set_size(clockInput, 356, 44);
    lv_textarea_set_one_line(clockInput, true);
    lv_textarea_set_accepted_chars(clockInput, "0123456789- :");
    lv_textarea_set_max_length(clockInput, 16);
    lv_textarea_set_placeholder_text(clockInput, "YYYY-MM-DD HH:MM");
    const time_t now = time(nullptr);
    if (board_clock::validEpoch(now)) {
        char date[20];
        formatReminder(now, date, sizeof(date), "%Y-%m-%d %H:%M");
        lv_textarea_set_text(clockInput, date);
    }
    clockMessage = text(body, "例 2026-11-23 09:30", 16, 125, 306);
    button("保存时间", 332, 112, 132, 44, saveClockInput, 0, true);
    auto keyboard = createTouchKeyboard(150);
    addDateKeyboard(keyboard);
    lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_USER_1);
    lv_keyboard_set_textarea(keyboard, clockInput);
}
static String stationStatus() {
    if (!station.ssid[0]) return "尚未连接 Wi-Fi";
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == station.ssid)
        return String("已连接 ") + station.ssid;
    if (millis() - stationConnectStarted < 15000)
        return String("正在连接 ") + station.ssid;
    return String("未连接 ") + station.ssid;
}
static void chooseNetwork(lv_event_t *event) {
    const int index = eventValue(event);
    selectedNetwork = WiFi.SSID(index);
    selectedNetworkOpen = WiFi.encryptionType(index) == WIFI_AUTH_OPEN;
    page = NetworkPassword;
    render();
}
static void scanNetwork(lv_event_t *) {
    networkScanPending = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
    page = Network;
    render();
}
static void networkPage() {
    text(body, "无线网络", 16, 52, 200, &qiye_heading);
    button("返回", 16, 202, 140, 44, navigate, Settings);
    networkStatus = text(body, stationStatus().c_str(), 180, 50, 284);
    lv_label_set_long_mode(networkStatus, LV_LABEL_LONG_DOT);
    lv_obj_set_height(networkStatus, 23);
    button("刷新网络", 16, 94, 140, 44, scanNetwork);
    if (station.ssid[0]) button("忘记网络", 16, 148, 140, 44, [](lv_event_t *) {
        if (saveStation(StationConfig{})) {
            applyStation();
            render();
        } else {
            lv_label_set_text(networkStatus, "保存失败");
        }
    });
    const int count = WiFi.scanComplete();
    if (networkScanPending || count <= 0) {
        text(body, networkScanPending ? "正在搜索 2.4 GHz Wi-Fi" : "未找到网络，点刷新重试", 180, 112, 284);
        return;
    }
    auto list = lv_list_create(body);
    lv_obj_set_pos(list, 174, 82);
    lv_obj_set_size(list, 290, 166);
    lv_obj_set_style_bg_color(list, lv_color_hex(surface), 0);
    for (int i = 0; i < count; ++i) {
        const String name = WiFi.SSID(i);
        if (!name.length()) continue;
        bool duplicate = false;
        for (int j = 0; j < i; ++j) {
            if (name == WiFi.SSID(j)) { duplicate = true; break; }
        }
        if (duplicate) continue;
        auto item = lv_list_add_button(list, WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? nullptr : LV_SYMBOL_WIFI,
                                       name.c_str());
        styleButton(item, ButtonTone::Secondary);
        colorText(item, ink);
        lv_obj_set_style_text_font(item, &qiye_cn, 0);
        lv_obj_add_event_cb(item, chooseNetwork, LV_EVENT_CLICKED, reinterpret_cast<void *>(i));
    }
}
static void saveNetworkSelection(lv_event_t *) {
    StationConfig next{};
    const String password = selectedNetworkOpen ? "" : lv_textarea_get_text(networkPassword);
    if ((!selectedNetworkOpen && !password.length()) || !makeStation(next, selectedNetwork, password)) {
        lv_label_set_text(networkMessage, "密码需要 8 至 64 个字符");
        return;
    }
    if (!saveStation(next)) {
        lv_label_set_text(networkMessage, "保存失败");
        return;
    }
    applyStation();
    page = Network;
    render();
}
static void networkPasswordPage() {
    text(body, "连接 Wi-Fi", 16, 12, 200, &qiye_heading);
    button("返回", 364, 6, 100, 44, navigate, Network);
    auto name = text(body, selectedNetwork.c_str(), 16, 54, 448);
    lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
    lv_obj_set_height(name, 25);
    networkMessage = text(body, selectedNetworkOpen ? "开放网络" : "输入 Wi-Fi 密码", 16, 82, 448);
    button("保存并连接", 324, 112, 140, 44, saveNetworkSelection, 0, true);
    if (selectedNetworkOpen) return;
    networkPassword = lv_textarea_create(body);
    styleField(networkPassword);
    lv_obj_set_pos(networkPassword, 16, 112);
    lv_obj_set_size(networkPassword, 296, 44);
    lv_textarea_set_one_line(networkPassword, true);
    lv_textarea_set_max_length(networkPassword, 64);
    lv_textarea_set_password_mode(networkPassword, true);
    auto keyboard = createTouchKeyboard(155);
    lv_keyboard_set_textarea(keyboard, networkPassword);
}
static void updateNetwork() {
    static uint32_t lastCheck = 0;
    const uint32_t now = millis();
    if (now - lastCheck < 500) return;
    lastCheck = now;
    if (networkScanPending && WiFi.scanComplete() != WIFI_SCAN_RUNNING) {
        networkScanPending = false;
        if (page == Network) render();
    }
    if (page == Network) {
        const auto status = stationStatus();
        if (status != lv_label_get_text(networkStatus)) lv_label_set_text(networkStatus, status.c_str());
    }
}

static void render() {
    if (page!=AgentPage) { voice_bridge::reset(); agentListening=false; }
    bg = saved.dark ? 0x1b1b1b : 0xf2f2f2;
    paper = saved.dark ? 0x292929 : 0xffffff;
    ink = saved.dark ? 0xf5f5f5 : 0x141414;
    muted = saved.dark ? 0xcacaca : 0x535353;
    surface = saved.dark ? 0x393939 : 0xe7e7e7;
    line = saved.dark ? 0x505050 : 0xd8d8d8;
    accent = saved.dark ? 0xefefef : 0x181818;
    onAccent = saved.dark ? 0x181818 : 0xffffff;
    signal = saved.dark ? 0xffb389 : 0x9b3900;
    hero = saved.dark ? 0x111111 : 0x181818;
    if (desk_pack::info.count && !saved.dark && page==Home) {
        bg=desk_pack::info.background;
        ink=desk_pack::info.foreground;
        signal=desk_pack::info.accent;
        auto blend=[](uint8_t weight) {
            return lv_color_to_u32(lv_color_mix(lv_color_hex(ink),lv_color_hex(bg),weight));
        };
        muted=blend(184);
        surface=blend(35);
        line=blend(54);
        paper=lv_color_brightness(lv_color_hex(bg))<135 ? blend(16) : 0xffffff;
        accent=ink;
        onAccent=bg;
    }
    timeText = timerText = timerHint = mainAction = progress = nullptr;
    dateText = brightnessText = clockShortcut = homeFocusTime = nullptr;
    pcDot = nullptr;
    const auto audioState=voice_audio::snapshot();
    if(audioState.phase==voice_audio::Phase::Recording ||
        (audioState.phase==voice_audio::Phase::Playing && !audioState.reminderPlaying) ||
        audioState.phase==voice_audio::Phase::Recognizing) voice_audio::cancel();
    voiceTitle=voiceHint=voiceLevel=recordButton=replayButton=stopButton=nullptr;
    pet_player::detach();pagePet=nullptr;
    body = lv_screen_active();
    lv_obj_clean(body);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(body, lv_color_hex(bg), 0);
    lv_obj_set_style_text_font(body, &qiye_cn, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    const bool fullScreen = page == Editor || page == NetworkPassword || page == ClockSettings || page == TouchCheck ||
                            page == Fortune || page == Toolbox || page == ToolPlay || page == WeekView || page == Gap ||
                            page == PcEvents || page == PetDiary || page == PetProfile || page == Album || page == Facts ||
                            page == WeatherDetails || page == PetDay || page == AgentPage;
    notice = text(body, "", 236, 10, 228, &qiye_meta);
    if (fullScreen || page == Home || page == Tasks || page == Focus || page == Assistant || page == Workbench) {
        lv_obj_add_flag(notice, LV_OBJ_FLAG_HIDDEN);
    } else {
        text(body, "栖页", 16, 10, 80);
        lv_obj_set_style_text_align(notice, LV_TEXT_ALIGN_RIGHT, 0);
        colorText(notice, muted);
    }
    switch (page) {
        case Home: homePage(); break;
        case Tasks: tasksPage(); break;
        case Gap: gapPage(); break;
        case Focus: focusPage(); break;
        case Settings: settingsPage(); break;
        case History: historyPage(); break;
        case WeekView: weekPage(); break;
        case Calendar: calendarPage(); break;
        case Editor: editorPage(); break;
        case Connect: connectPage(); break;
        case DeleteConfirm: confirmPage(); break;
        case Assistant: assistantPage(); break;
        case AgentPage: agentPage(); break;
        case Workbench: workbenchPage(); break;
        case PcEvents: pcEventsPage(); break;
        case PetDiary: petDiaryPage(); break;
        case PetDay: petDayPage(); break;
        case PetProfile: petProfilePage(); break;
        case Album: albumPage(); break;
        case Facts: factsPage(); break;
        case WeatherDetails: weatherPage(); break;
        case Fortune: fortunePage(); break;
        case Toolbox: toolboxPage(); break;
        case ToolPlay: toolPlayPage(); break;
        case Network: networkPage(); break;
        case NetworkPassword: networkPasswordPage(); break;
        case ClockSettings: clockSettingsPage(); break;
        case AudioSettings: audioSettingsPage(); break;
        case TouchCheck: touchCheckPage(); break;
    }
    if (fullScreen) return;
    panel(body, 0, TabsTop, 480, TabsHeight, paper, 0);
    const char *labels[] = {"桌面", "任务", "工作台", "助手"};
    const char *icons[] = {LV_SYMBOL_HOME, LV_SYMBOL_LIST, LV_SYMBOL_DRIVE, LV_SYMBOL_VOLUME_MID};
    const Page destinations[] = {Home, Tasks, Workbench, Assistant};
    const Page tab = page == Workbench ? Workbench : page == Home || page == Calendar ? Home :
                     page == Tasks || page == Focus || page == History || page == DeleteConfirm ? Tasks : Assistant;
    for (int i = 0; i < 4; ++i) {
        const bool selected = tab == destinations[i];
        auto item = button(labels[i], 10 + i * 116, TabsTop + 6, 112, 46, navigate, destinations[i]);
        styleButton(item, selected ? ButtonTone::SelectedTab : ButtonTone::Ghost);
        auto label = lv_obj_get_child(item, 0);
        lv_obj_set_width(label, 66);
        lv_obj_align(label, LV_ALIGN_CENTER, 12, 0);
        colorText(label, selected ? ink : muted);
        lv_obj_align(symbol(item, icons[i], selected ? IndustrialOrange : muted), LV_ALIGN_CENTER, i == 2 ? -31 : -24, 0);
        if (i == 2) {
            pcDot = panel(item, 99, 7, 8, 8, IndustrialOrange, LV_RADIUS_CIRCLE);
            hideWhen(pcDot, !workbench::unread);
        }
    }
    updateClock();
    if (page == Home) updateTimer();
}
static void applySpokenTask() {
    using Action = qiye::VoiceTaskAction;
    qiye::VoiceTask spoken;
    uint64_t gatewayEpoch;
    if (!voice_audio::takeTaskCommand(spoken, gatewayEpoch)) return;
    auto status = [](const char *message) {
        strlcpy(voiceTaskStatus, message, sizeof(voiceTaskStatus));
    };
    if (spoken.action == Action::InvalidReminder) {
        status("请说清时长，例如十秒后");
        return;
    }
    if (spoken.action == Action::Invalid) {
        status("没听清任务指令，可点用法查看");
        return;
    }
    auto candidate = tasks;
    const bool adding = spoken.action == Action::Add || spoken.action == Action::AddReminder;
    int index;
    if (adding) {
        if (!candidate.put(0, spoken.title, 25)) {
            status("任务已满，请清理后再试");
            return;
        }
        index = candidate.count - 1;
    } else {
        index = qiye::resolveVoiceTask(candidate, spoken.title);
        if (index < 0) {
            status(index == -2 ? "有同名任务，请在任务列表选择" : "找不到这个任务，请说完整名称");
            return;
        }
    }
    auto &task = candidate.items[index];
    if (spoken.action == Action::Delete) {
        if (page != Assistant) return;
        editId = task.id;
        deleteReturn = Assistant;
        status("请在屏幕上确认删除");
        page = DeleteConfirm;
        render();
        return;
    }
    char result[32];
    switch (spoken.action) {
        case Action::AddReminder:
        case Action::Reschedule: {
            if (task.done) {
                status("任务已完成，请先恢复任务");
                return;
            }
            time_t now = time(nullptr);
            if (!board_clock::validEpoch(now) && gatewayEpoch && board_clock::setUnixTime(gatewayEpoch))
                now = time(nullptr);
            if (!board_clock::validEpoch(now)) {
                status("请先同步设备时间，再设置提醒");
                return;
            }
            const auto due = static_cast<uint64_t>(now) + spoken.value;
            candidate.setReminder(task.id, due);
            char when[20];
            formatReminder(due, when, sizeof(when), "%m/%d %H:%M:%S");
            snprintf(result, sizeof(result), "提醒 %s", when);
            break;
        }
        case Action::ClearReminder:
            candidate.setReminder(task.id, 0);
            strlcpy(result, "已取消提醒", sizeof(result));
            break;
        case Action::Rename:
            candidate.put(task.id, spoken.newTitle, task.minutes);
            strlcpy(result, "已改名", sizeof(result));
            break;
        case Action::SetDuration:
            task.minutes = spoken.value;
            snprintf(result, sizeof(result), "专注时长 %u 分钟", static_cast<unsigned>(task.minutes));
            break;
        case Action::Complete:
            task.done = true;
            candidate.setReminder(task.id, 0);
            strlcpy(result, "已完成", sizeof(result));
            break;
        case Action::Reopen:
            task.done = false;
            strlcpy(result, "已恢复任务", sizeof(result));
            break;
        case Action::Add:
            strlcpy(result, "已新增任务", sizeof(result));
            break;
        default:
            return;
    }
    if (!saveTasks(candidate)) {
        status("保存失败，请重试");
        return;
    }
    snprintf(voiceTaskStatus, sizeof(voiceTaskStatus), "%s\n%s", result, task.title);
    Serial.printf("[TASK] voice action=%d id=%lu\n", static_cast<int>(spoken.action),
                  static_cast<unsigned long>(task.id));
    if (page == Home || page == Tasks || page == Gap) render();
}
static void dismissReminder(lv_event_t *event) {
    lv_msgbox_close_async(reminderOverlay);
    reminderOverlay = nullptr;
    reminderChimePending = false;
    unacknowledgedReminders = 0;
    if (voice_audio::snapshot().reminderPlaying) voice_audio::cancel();
    if (eventValue(event)) {
        showCompleted = false;
        page = Tasks;
        render();
    }
}
static void showReminder(const qiye::Task &task, unsigned count) {
    unacknowledgedReminders += count;
    if (!reminderOverlay) {
        reminderOverlay = lv_msgbox_create(nullptr);
        lv_obj_set_width(reminderOverlay, 286);
        lv_obj_set_style_bg_color(reminderOverlay, lv_color_hex(paper), 0);
        lv_obj_set_style_text_font(reminderOverlay, &qiye_cn, 0);
        colorText(lv_msgbox_add_title(reminderOverlay, "事项提醒"), ink);
        auto badge = symbol(lv_msgbox_get_header(reminderOverlay), LV_SYMBOL_BELL, signal);
        lv_obj_move_to_index(badge, 0);
        reminderNotice = lv_msgbox_add_text(reminderOverlay, "");
        reminderSound = lv_msgbox_add_text(reminderOverlay, "");
        colorText(reminderNotice, ink);
        colorText(reminderSound, signal);
        lv_obj_add_flag(reminderSound, LV_OBJ_FLAG_HIDDEN);
        auto showTasks = lv_msgbox_add_footer_button(reminderOverlay, "查看任务");
        styleButton(showTasks, ButtonTone::Secondary);
        colorText(lv_obj_get_child(showTasks, 0), ink);
        lv_obj_add_event_cb(showTasks, dismissReminder, LV_EVENT_CLICKED, reinterpret_cast<void *>(1));
        auto dismiss = lv_msgbox_add_footer_button(reminderOverlay, "知道了");
        styleButton(dismiss, ButtonTone::Primary);
        colorText(lv_obj_get_child(dismiss, 0), onAccent);
        lv_obj_add_event_cb(dismiss, dismissReminder, LV_EVENT_CLICKED, nullptr);
    }
    if (unacknowledgedReminders == 1) lv_label_set_text(reminderNotice, task.title);
    else lv_label_set_text_fmt(reminderNotice, "%s\n共 %u 条提醒到时，请查看任务页", task.title, unacknowledgedReminders);
}
static void updateReminderSound() {
    if (!reminderOverlay) return;
    using voice_audio::ReminderOutput;
    const auto output = voice_audio::reminderOutput();
    if (reminderChimePending) {
        reminderChimePending = output == ReminderOutput::Available && !voice_audio::playReminder();
    }
    const char *status = "";
    if (output == ReminderOutput::Muted) status = "当前静音";
    else if (output == ReminderOutput::Unavailable) status = "音频输出不可用";
    else if (reminderChimePending) status = "音频忙，稍后响铃";
    updateLabel(reminderSound, status);
    hideWhen(reminderSound, !*status);
}
static void checkReminders() {
    static uint32_t lastCheck = 0;
    const auto uptime = millis();
    if (uptime - lastCheck < 1000) return;
    lastCheck = uptime;
    const time_t now = time(nullptr);
    if (!board_clock::validEpoch(now)) return;
    auto candidate = tasks;
    int latest = -1;
    unsigned due = 0;
    for (uint32_t i = 0; i < candidate.count; ++i) {
        auto &task = candidate.items[i];
        if (!task.reminderDue(static_cast<uint64_t>(now))) continue;
        task.reminderFired = true;
        latest = i;
        ++due;
    }
    // Keep the press target accessible until the user releases the microphone.
    reminderDuringSpeech = due && page == Assistant &&
                           voice_audio::snapshot().phase == voice_audio::Phase::Recording;
    if (reminderDuringSpeech) return;
    if (due && saveTasks(candidate)) {
        if (page == Home || page == Tasks) render();
        showReminder(tasks.items[latest], due);
        reminderChimePending = true;
        Serial.printf("[REMINDER] due count=%u last=%lu\n", due,
                      static_cast<unsigned long>(tasks.items[latest].id));
    }
}
static void tick(lv_timer_t *) {
    board_clock::poll();
    updateNetwork();
    advance();
    applySpokenTask();
    if (page==AgentPage && !reminderOverlay) updateAgent();
    checkReminders();
    updateReminderSound();
    if (desk_pack::changed && !reminderOverlay) {
        desk_pack::changed=false;
        loadedPhoto=UINT32_MAX;
        if (page==Home || page==Toolbox || page==Album) {
            if (page==Album && !desk_pack::info.count) page=Home;
            render();
        }
    }
    if(page==Assistant && expressionDemo){
        static const pet_player::Pose demo[] = {pet_player::Listening, pet_player::Thinking,
            pet_player::Speaking, pet_player::Task, pet_player::Focus, pet_player::Idle};
        const int step = ((millis() - expressionStart) / 1600) % 6;
        if (step != expressionStep) {
            expressionStep = step;
            pet_player::set(demo[step]);
        }
    }
    if (page!=Home || !sleeping) pet_player::tick(millis());
    if (page == Fortune) updateFortune(millis());
    if (page == ToolPlay) updateTool(millis());
    if (page == Album) updateAlbum(millis());
    if (page == Facts) updateFacts();
    if (page == WeatherDetails) updateWeatherPage();
    if (page==Home) refreshHome(millis(),lv_display_get_inactive_time(nullptr));
    else {
        workbench::restRequested=false;
        workbench::showCue(millis(),true);
    }
    updateWorkbench();
    updateClock();
    updateTimer();
    updateVoice();
    const char *status = "";
    if (timer.state == qiye::TimerState::Running) status = timer.demo ? "演示计时中" : "专注计时中";
    if (timer.state == qiye::TimerState::Paused) status = "计时已暂停";
    if (timer.state == qiye::TimerState::Finished) status = "计时已完成";
    if (!storageOK) status = "保存失败";
    updateLabel(notice, status);
}

static String jsonString(const char *value) {
    String result = "\"";
    for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
        if (*p == '"' || *p == '\\') { result += '\\'; result += (char)*p; }
        else if (*p < 32) result += ' ';
        else result += (char)*p;
    }
    return result + "\"";
}
static void setupManager() {
    WiFi.persistent(false); // Station credentials are owned by the project preferences.
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("QIYE-Desk", "qiye2026");
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", taskManagerHtml); });
    server.on("/voice", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", voiceSetupHtml); });
    server.on("/network", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", networkSetupHtml); });
    server.on("/api/network", HTTP_GET, [] {
        String status = "尚未配网";
        if (station.ssid[0]) {
            status = station.ssid;
            if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == station.ssid)
                status += " · 已连接 · " + WiFi.localIP().toString();
            else status += " · 尚未连接，请检查网络名称和密码";
        }
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "text/plain; charset=utf-8", status);
    });
    server.on("/api/network", HTTP_POST, [] {
        StationConfig next{};
        const bool forget = server.arg("forget") == "1";
        if (!forget && !makeStation(next, server.arg("ssid"), server.arg("password"))) {
            server.send(400, "text/plain; charset=utf-8", "请检查网络名称和密码长度"); return;
        }
        if (!saveStation(next)) {
            server.send(500, "text/plain; charset=utf-8", "配网设置保存失败"); return;
        }
        server.send(200, "text/plain; charset=utf-8", forget ? "已忘记网络" : "已保存，正在连接");
        applyStation();
    });
    server.on("/api/voice/gateway", HTTP_POST, [] {
        const String host = server.arg("enabled") == "1" ? server.client().remoteIP().toString() : "";
        if (!storageReady || (host.length() ? preferences.putString("voice-host", host) == 0 :
            preferences.isKey("voice-host") && !preferences.remove("voice-host"))) {
            server.send(500, "text/plain; charset=utf-8", "语音设置保存失败");
            return;
        }
        voice_audio::setGateway(host.c_str());
        server.send(200, "text/plain; charset=utf-8", host.length() ? host : "已切回本地回放");
    });
    server.on("/api/voice/transcript", HTTP_GET, [] {
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "text/plain; charset=utf-8", voice_audio::snapshot().transcript);
    });
    server.on("/api/voice/volume", HTTP_GET, [] {
        server.send(200, "text/plain", String(voice_audio::volume()));
    });
    server.on("/api/voice/test", HTTP_POST, [] {
        if (voice_audio::testSpeaker()) server.send(202, "text/plain; charset=utf-8", "正在播放一低一高两个提示音");
        else server.send(409, "text/plain; charset=utf-8", "音频忙或尚未就绪");
    });
    server.on("/api/voice/volume", HTTP_POST, [] {
        const String input = server.arg("percent");
        char *end;
        const long value = strtol(input.c_str(), &end, 10);
        if (end == input.c_str() || *end || value < 0 || value > 100) {
            server.send(400, "text/plain; charset=utf-8", "音量范围为 0 至 100"); return;
        }
        if (!saveVolume(value)) {
            server.send(500, "text/plain; charset=utf-8", "音量保存失败"); return;
        }
        server.send(200, "text/plain; charset=utf-8", "音量已保存，下次播放生效");
    });
    server.on("/api/tasks", HTTP_GET, [] {
        String result = "{\"tasks\":[";
        for (uint32_t i = 0; i < tasks.count; ++i) {
            if (i) result += ',';
            const auto &t = tasks.items[i];
            result += "{\"id\":" + String(t.id) + ",\"title\":" + jsonString(t.title) +
                      ",\"minutes\":" + String(t.minutes) + ",\"done\":" + String(t.done) +
                      ",\"reminderAt\":" + String(t.reminderAt) + ",\"reminderFired\":" +
                      String(static_cast<unsigned>(t.reminderFired)) + "}";
        }
        result += "]}";
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json; charset=utf-8", result);
    });
    server.on("/api/tasks", HTTP_POST, [] {
        String title = server.arg("title"); title.trim();
        const auto id = server.arg("id").toInt();
        qiye::TaskBook candidate = tasks;
        if (id < 0 || !candidate.put(id, title.c_str(), server.arg("minutes").toInt())) {
            server.send(400, "text/plain; charset=utf-8", "名称不能为空，分钟为1至120，最多8项任务"); return;
        }
        if (server.hasArg("reminderAt")) {
            const String input = server.arg("reminderAt");
            char *end;
            const uint64_t due = strtoull(input.c_str(), &end, 10);
            if (end == input.c_str() || *end ||
                (due && (due < uint64_t(board_clock::Earliest) || due >= uint64_t(board_clock::End)))) {
                server.send(400, "text/plain; charset=utf-8", "提醒时间无效"); return;
            }
            candidate.setReminder(id ? id : candidate.items[candidate.count - 1].id, due);
        }
        if (!saveTasks(candidate)) { server.send(500, "text/plain; charset=utf-8", "设备保存失败"); return; }
        server.send(200, "text/plain", "OK");
        if (!pageHasDraft()) render();
    });
    server.on("/api/tasks/delete", HTTP_POST, [] {
        qiye::TaskBook candidate = tasks;
        if (!candidate.erase(server.arg("id").toInt())) { server.send(404, "text/plain", "Task not found"); return; }
        if (!saveTasks(candidate)) { server.send(500, "text/plain", "Save failed"); return; }
        server.send(200, "text/plain", "OK");
        if (!pageHasDraft()) render();
    });
    server.on("/api/time", HTTP_POST, [] {
        const String input = server.arg("seconds");
        char *end;
        const auto seconds = strtoll(input.c_str(), &end, 10);
        if (end == input.c_str() || *end || !board_clock::setUnixTime(seconds)) {
            server.send(400, "text/plain", "Invalid time"); return;
        }
        server.send(200, "text/plain", "OK");
        if (!pageHasDraft()) render();
    });
    server.begin();
}
static void applySensitivity(unsigned packed) {
    desk_motion::gesture.accelLimit=(packed>>16)/1000.f;
    desk_motion::gesture.gyroLimit=packed&65535;
}
static void captureMotion(uint32_t now) {
    using namespace desk_motion;
    static bool baseline;
    if (workbench::motionSetting) {
        const unsigned value=workbench::motionSetting;
        workbench::motionSetting=0;
        if (storageReady && preferences.putUInt("shake",value)==sizeof(value)) {
            applySensitivity(value);
            Serial.printf("IMU_CAL,%u,%u\n",value>>16,value&65535);
        } else Serial.println("IMU_SAVE_FAILED");
    }
    if (workbench::requestMotion) {
        auto request=workbench::requestMotion;
        workbench::requestMotion=workbench::None;
        for (unsigned i=0;i<checks;i++) Serial.printf("IMU_BUS,%s\n",boot[i]);
        Serial.printf("IMU_BUS,retryMask=%x,last=%d,sda=%d\n",recovered,lastValue,gpio_get_level(GPIO_NUM_8));
        Serial.printf("IMU_BUS,reads=%u,errors=%u,reminder=%d\n",reads,sampleErrors,reminderOverlay!=nullptr);
        Serial.printf("IMU_ID,6b=%d,step=%s,ctrl7=%d,error=%d,mg=%.0f,dps=%.0f\n",
            id6b,stage,ctrl7,readError,gesture.accelLimit*1000,gesture.gyroLimit);
        Serial.printf("IMU_READY,%d,%d,%d\n",accelEnabled,gyroEnabled,page==Home);
        if (page==Home && (accelEnabled || gyroEnabled) && !recording) {
            surprised=false;
            motionPrompt=true;
            promptStart=now;
            colorText(clockCaption,0xffb389);
            updateLabel(clockCaption,"点此开始校准");
            baseline=request==workbench::Baseline;
            if (request!=workbench::Prompt) {
                beginCapture(nullptr);
                now=recordStart;
            }
        }
    }
    if (!motionPrompt && !recording) return;
    const uint32_t elapsed=now-recordStart;
    const uint32_t duration=baseline ? 6000 : 26000;
    if (page!=Home || (reminderOverlay && !baseline) || (motionPrompt ? now-promptStart>=120000 : elapsed>=duration)) {
        Serial.println(recording && elapsed>=duration ? "IMU_DONE" : "IMU_CANCEL");
        recording=motionPrompt=false;
        if (page==Home) {
            updateLabel(clockCaption,"北京时间");
            colorText(clockCaption,HeroMuted);
        }
    } else if (recording) {
        const char *steps[] = {"放稳静置","正常打字","左右轻转","左右晃动"};
        const unsigned stage=elapsed<6000 ? 0 : elapsed<12000 ? 1 : elapsed<19000 ? 2 : 3;
        const unsigned ends[]={6,12,19,26};
        char label[48];
        snprintf(label,sizeof(label),"%s  %u s",steps[stage],ends[stage]-unsigned(elapsed/1000));
        updateLabel(clockCaption,label);
    }
}
static void applyAgentCommand() {
    auto &cmd = workbench::pendingCommand;
    if (!cmd.id) return;
    static unsigned lastId;
    static const char *result;
    if (cmd.id != lastId) {
        lastId = cmd.id;
        result = "busy";
        if (!pageHasDraft() && !reminderOverlay && !desk_motion::recording) {
            advance();
            const time_t now = time(nullptr);
            result = cmd.apply(tasks, timer, board_clock::validEpoch(now) ? now : 0, millis(), saveTasks);
            if (!strcmp(result, "ok")) {
                if (cmd.op == 'F') timerTaskId = gapLeft = 0;
                if (cmd.op != 'A' && (page == Home || page == Tasks)) page = Focus;
                if (page == Home || page == Tasks || page == Focus || page == Gap || page == Facts)
                    render();
            }
        }
    }
    Serial.printf("@QA1|%08x|%s\n", cmd.id, result);
    cmd.id = 0;
}
inline void poll() {
    server.handleClient();
    if (workbench::hostEpoch) {
        const time_t supplied = workbench::hostEpoch;
        workbench::hostEpoch = 0;
        if (!board_clock::validEpoch(time(nullptr)) && board_clock::setUnixTime(supplied) && !pageHasDraft())
            render();
    }
    applyAgentCommand();
    if (workbench::summaryRequested) {
        workbench::summaryRequested = false;
        char frame[192];
        formatSummary(frame);
        Serial.println(frame);
    }
    captureMotion(millis());
    const uint32_t now=millis();
    if ((page == Home || page == Fortune || page == ToolPlay) && (!reminderOverlay || desk_motion::recording) && desk_motion::shook(now)
        && !motionPrompt && !desk_motion::recording) motionFeedback(now);
}

inline void begin(const char *build, uint32_t width, uint32_t height,
                  const char *ssid = "", const char *password = "") {
    setenv("TZ", "CST-8", 1);
    tzset();
    board_clock::begin();
    storageReady = preferences.begin("qiye-exp", false);
    storageOK = storageReady;
    qiye::SavedState loaded;
    const bool hasLegacy = storageReady && preferences.getBytesLength("state") == sizeof(loaded) &&
        preferences.getBytes("state", &loaded, sizeof(loaded)) == sizeof(loaded) && loaded.valid();
    if (hasLegacy) saved = loaded;
    if (storageReady && preferences.isKey("focusWeek") && preferences.getBytesLength("focusWeek")==sizeof(focusWeek))
        preferences.getBytes("focusWeek",&focusWeek,sizeof(focusWeek));
    if (storageReady && preferences.isKey("petWeek") && preferences.getBytesLength("petWeek")==sizeof(petWeek))
        preferences.getBytes("petWeek",&petWeek,sizeof(petWeek));
    const size_t taskBytes = storageReady && preferences.isKey("tasks") ? preferences.getBytesLength("tasks") : 0;
    if (taskBytes == sizeof(qiye::TaskBook)) {
        qiye::TaskBook loadedTasks;
        if (preferences.getBytes("tasks", &loadedTasks, sizeof(loadedTasks)) == sizeof(loadedTasks) && loadedTasks.valid())
            tasks = loadedTasks;
    } else if (taskBytes == sizeof(qiye::TaskBookV1)) {
        qiye::TaskBookV1 oldTasks;
        qiye::TaskBook migrated;
        if (preferences.getBytes("tasks", &oldTasks, sizeof(oldTasks)) == sizeof(oldTasks) && migrated.migrate(oldTasks)) {
            tasks = migrated;
            saveTasks(migrated);
        }
    } else if (hasLegacy && taskBytes == 0) {
        const char *legacy[] = {"整理汇报内容", "测试屏幕交互", "记录实验结果"};
        for (int i = 0; i < 3; ++i) { tasks.put(0, legacy[i], 25); tasks.items[i].done = (saved.tasks >> i) & 1; }
        saveTasks(tasks);
    }
    desk_motion::checkpoint("after_display");
    pet_player::begin();
    if (pet_player::mounted) {
        if (!SD_MMC.exists("/qiye")) SD_MMC.mkdir("/qiye");
        memory.begin("/sdcard/qiye/companion.csv",petWeek);
        desk_pack::load();
    }
    if (!desk_motion::checkpoint("after_sd")) {
        desk_motion::restartWire();
        desk_motion::checkpoint("retry");
    }
    desk_motion::begin();
    if (!desk_motion::checkpoint("after_imu")) {
        desk_motion::restartWire();
        desk_motion::checkpoint("restore");
    }
    if (storageReady && preferences.isKey("shake")) applySensitivity(preferences.getUInt("shake"));
    if (storageReady) voice_audio::setGateway(preferences.getString("voice-host", "").c_str());
    if (storageReady) voice_audio::setVolume(preferences.getUChar("volume", 50));
    voice_bridge::audio=static_cast<uint8_t*>(ps_malloc(80000));
    voice_audio::begin();
    desk_motion::checkpoint("after_audio");
    setupManager();
    if (storageReady && preferences.getBytesLength("station") == sizeof(station)) {
        preferences.getBytes("station", &station, sizeof(station));
    } else {
        strlcpy(station.ssid, ssid, sizeof(station.ssid));
        strlcpy(station.password, password, sizeof(station.password));
    }
    if (station.ssid[0]) connectStation();
    analogWrite(6, saved.brightness * 255 / 100);
    applyTheme();
    render();
    lv_timer_create(tick, 100, nullptr);
    Serial.printf("[QIYE] desk ready; tasks=%lu records=%lu; build=%s; resolution=%lux%lu\n",
                  (unsigned long)tasks.count, (unsigned long)saved.count, build,
                  (unsigned long)width, (unsigned long)height);
}
}
