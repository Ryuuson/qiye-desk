#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <lvgl.h>
#include <time.h>
#include <math.h>
#include "ExperimentState.h"
#include "Companion.h"
#include "DeskPack.h"
#include "TaskBook.h"
#include "TaskManager.h"
#include "PetPlayer.h"
#include "VoiceAudio.h"
#include "VoiceChat.h"
#include "BoardClock.h"
#include "Workbench.h"
#include "DeskMotion.h"
#include "QiyeFont.h"
#include <esp_random.h>
#include <WebServer.h>
#include <sys/time.h>

#include "NoteStore.h"
LV_FONT_DECLARE(qiye_cn);
LV_FONT_DECLARE(qiye_heading);
LV_FONT_DECLARE(qiye_meta);
LV_FONT_DECLARE(qiye_digits);
LV_FONT_DECLARE(qiye_watch);
LV_FONT_DECLARE(qiye_label);
LV_FONT_DECLARE(qiye_ui);
LV_FONT_DECLARE(qiye_caption);
#include "RoomArt.h"
#include "FlipClock.h"

namespace desk_home {
enum Page { Home, Tasks, Focus, Settings, History, Calendar, Editor, Connect, DeleteConfirm, Assistant,
            Network, NetworkPassword, ClockSettings, AudioSettings, TouchCheck, Workbench, Fortune, Toolbox, ToolPlay, WeekView, PcEvents, PetDiary, PetProfile, PetDay, Album, Facts, WeatherDetails, AgentPage,
            Notes, NoteDay, NoteDelete, NoteEdit, Brief, PetRoom };
static Page page = Home;
static Page profileReturn = PetRoom;
static qiye::FocusTimer timer;
static qiye::SavedState saved;
static qiye::FocusWeek focusWeek;
static qiye::PetWeek petWeek;
static qiye::Companion memory;
static Preferences preferences;
static bool storageReady = false;
static bool storageOK = true;
static int monthOffset = 0;
static lv_obj_t *body, *notice, *timeText, *timerText, *timerHint, *mainAction, *progress, *homeColon;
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
static bool showCompleted = false;
static uint32_t taskAnchor = 0;
static lv_obj_t *editTitle, *editMinutes, *editReminder, *editorMessage;
static uint32_t editorDelay = 0;
static Page editorReturn = Tasks;
static Page recordsReturn = Focus;
static Page focusReturn = Tasks;
static bool editorDateChanged = false;
static void editorRestoreDraft();
static void moveCalendarTo(uint32_t day);
static void noteToast(const char *message);
static uint32_t editorDate = 0;
static bool editorFromNote = false;
static char editorDraftTitle[128] = {};
static char editorDraftMinutes[8] = {};
static char editorDraftReminder[24] = {};
static bool editorDraftValid = false;
static lv_obj_t *reminderOverlay, *reminderNotice, *reminderSound;
static unsigned unacknowledgedReminders = 0;
static struct { uint32_t id; uint64_t at; } alertTasks[8];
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
           page == NetworkPassword || page == ClockSettings || page == NoteEdit || page == NoteDay ||
           page == NoteDelete;
}
static bool saveCare() {
    return storageReady && preferences.putBytes("petcare1",&memory.care,sizeof(memory.care))==sizeof(memory.care);
}
static bool saveTasks(const qiye::TaskBook &candidate) {
    if (!candidate.valid()) return false;
    storageOK = storageReady && preferences.putBytes("tasks", &candidate, sizeof(candidate)) == sizeof(candidate);
    if (storageOK) {
        bool changed=false;
        for (unsigned i=0;i<candidate.count;++i) {
            const auto &item=candidate.items[i];
            if (!item.done) continue;
            const int old=tasks.find(item.id);
            if (old>=0 && !tasks.items[old].done) {
                memory.care.taskDone(item.id);
                changed=true;
            }
        }
        tasks = candidate;
        if (changed) saveCare();
    }
    return storageOK;
}
static void persist() {
    storageOK = storageReady && preferences.putBytes("state", &saved, sizeof(saved)) == sizeof(saved);
    Serial.println(storageOK ? "[QIYE] state saved" : "[QIYE] save failed");
}

static lv_obj_t *text(lv_obj_t *parent, const char *value, int x, int y, int width = 280,
                      const lv_font_t *font = &qiye_ui) {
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
    lv_obj_set_style_radius(obj, primary || selectedTab ? 16 : 13, 0);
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
    const Page target = static_cast<Page>(eventValue(event));
    if (target==PetProfile && page!=PetDiary) profileReturn=page;
    if ((target==WeekView || target==History) && page!=WeekView && page!=History)
        recordsReturn=page;
    if (target==Focus && page!=WeekView && page!=History) focusReturn=page;
    page=target;
    if (page==Assistant) page=AgentPage;
    render();
}
static void openClockSettings(lv_event_t *) {
    clockReturn = page;
    page = ClockSettings;
    render();
}

enum class LineIcon { Sun, Moon, Touch, Calendar, Wifi, Phone, Speaker };
static void drawLineIcon(lv_event_t *e) {
    auto layer=lv_event_get_layer(e);
    auto target=static_cast<lv_obj_t *>(lv_event_get_target(e));
    lv_area_t a;
    lv_obj_get_coords(target,&a);
    const int ox=a.x1, oy=a.y1;
    const uint32_t color=lv_color_to_u32(lv_obj_get_style_bg_color(target,0));
    const auto kind=static_cast<LineIcon>(eventValue(e));
    auto pen=[&](float x1,float y1,float x2,float y2,int width=2) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color=lv_color_hex(color); d.width=width;
        d.round_start=d.round_end=1;
        d.p1.x=ox+(int)lroundf(x1); d.p1.y=oy+(int)lroundf(y1);
        d.p2.x=ox+(int)lroundf(x2); d.p2.y=oy+(int)lroundf(y2);
        lv_draw_line(layer,&d);
    };
    auto box=[&](int x,int y,int w,int h,int r,bool fill=false,int width=2) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.radius=r;
        d.bg_opa=fill?LV_OPA_COVER:LV_OPA_TRANSP;
        d.bg_color=d.border_color=lv_color_hex(color);
        d.border_width=fill?0:width;
        lv_area_t rect={ox+x,oy+y,ox+x+w-1,oy+y+h-1};
        lv_draw_rect(layer,&d,&rect);
    };
    auto curve=[&](float cx,float cy,float r,float from,float to) {
        const int raw=(int)(fabsf(to-from)/9.0f)+1;
        const int steps=raw>2?raw:2;
        float px=cx+r*cosf(from*0.0174533f), py=cy+r*sinf(from*0.0174533f);
        for (int i=1;i<=steps;++i) {
            const float deg=from+(to-from)*i/steps;
            const float nx=cx+r*cosf(deg*0.0174533f), ny=cy+r*sinf(deg*0.0174533f);
            pen(px,py,nx,ny,2);
            px=nx; py=ny;
        }
    };
    switch (kind) {
        case LineIcon::Sun:
            box(6,6,7,7,3);
            for (int i=0;i<8;++i) {
                const float rad=i*45*0.0174533f;
                pen(9+5.0f*cosf(rad),9+5.0f*sinf(rad),9+7.0f*cosf(rad),9+7.0f*sinf(rad),2);
            }
            break;
        case LineIcon::Moon:
            curve(9,9,6.2f,40,320);
            curve(12.5f,9,4.05f,286,74);
            break;
        case LineIcon::Touch:
            pen(5,2,5,15,2);
            pen(5,15,8,12,2);
            pen(8,12,10,16,2); pen(10,16,12,15,2);
            pen(12,15,10,11,2); pen(10,11,14,11,2);
            pen(14,11,5,2,2);
            break;
        case LineIcon::Calendar:
            box(2,4,14,13,2);
            pen(2,8,16,8,2);
            pen(6,2,6,6,2); pen(12,2,12,6,2);
            break;
        case LineIcon::Wifi:
            curve(9,15,3.5f,220,320);
            curve(9,15,6.5f,220,320);
            curve(9,15,9.5f,220,320);
            box(8,13,3,3,1,true);
            break;
        case LineIcon::Phone:
            box(4,2,10,14,2);
            pen(8,13,10,13,2);
            break;
        case LineIcon::Speaker:
            pen(2,7,5,7,2); pen(5,7,9,3,2); pen(9,3,9,15,2);
            pen(9,15,5,11,2); pen(5,11,2,11,2); pen(2,11,2,7,2);
            curve(8,9,4.0f,-50,50);
            curve(8,9,7.0f,-50,50);
            break;
    }
}
static lv_obj_t *lineIcon(lv_obj_t *parent,int x,int y,LineIcon kind,uint32_t color) {
    auto obj=panel(parent,x,y,18,18,color,0);
    lv_obj_set_style_bg_opa(obj,LV_OPA_TRANSP,0);
    lv_obj_remove_flag(obj,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj,drawLineIcon,LV_EVENT_DRAW_MAIN,reinterpret_cast<void *>(intptr_t(kind)));
    return obj;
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
    if (!timeText && !clockShortcut && !flip_clock::active()) return;
    tm now = {};
    const bool valid = clockNow(now);
    hideWhen(clockShortcut, valid);
    if (dateText) hideWhen(lv_obj_get_parent(dateText), !valid);
    if (homeColon) hideWhen(homeColon, !valid);
    char value[16] = "--:--";
    if (valid) strftime(value, sizeof(value), "%H:%M", &now);
    if (flip_clock::active()) flip_clock::update(value, valid);
    else if (timeText) updateLabel(timeText, value);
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
    char running[48];
    if (timer.state == qiye::TimerState::Running) {
        const auto seconds=timer.duration/1000;
        snprintf(running,sizeof(running),seconds<60?"专注中 · %lu 秒":"专注中 · %lu 分钟",
                 (unsigned long)(seconds<60?seconds:seconds/60));
        status=running;
        action="暂停";
    }
    if (timer.state == qiye::TimerState::Paused) { status = "已暂停"; action = "继续"; }
    if (timer.state == qiye::TimerState::Finished) { status = timer.demo?"10 秒演示完成":"本轮专注完成"; action = "再来一次"; }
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
static bool focusDone = false;
static void advance() {
    const uint32_t now = millis();
    if (timer.tick(now)) {
        recordFocus(timer);
        if (timer.demo ? memory.care.focusDone(60) : memory.care.focusDone(timer.duration/1000)) saveCare();
        const int index = tasks.find(timerTaskId);
        if (index >= 0 && !timer.demo) {
            qiye::TaskBook candidate = tasks;
            candidate.items[index].done = 1;
            candidate.setReminder(timerTaskId, 0);
            saveTasks(candidate);
        }
        focusDone = true;
        pet_player::hold(pet_player::Complete, pet_player::Task, now, 2200);
        Serial.printf("[QIYE] completed: %lus demo=%d\n", (unsigned long)(timer.duration / 1000), timer.demo);
        if (!pageHasDraft()) render();
    }
}
static void timerAction(lv_event_t *) {
    advance();
    if (timer.state == qiye::TimerState::Running) timer.pause();
    else {
        pet_player::clearLayer(pet_player::Complete, millis());
        focusDone = false;
        timer.start(millis());
    }
    render();
}
static void resetTimer(lv_event_t *) {
    advance();
    pet_player::clearLayer(pet_player::Complete, millis());
    focusDone = false;
    timer.reset();
    render();
}
static void setDuration(lv_event_t *event) {
    const uint32_t seconds = eventValue(event);
    if (timer.configure(seconds * 1000, seconds == 10)) {
        pet_player::clearLayer(pet_player::Complete, millis());
        focusDone = false;
        timerTaskId = 0;
        render();
    }
}
static bool taskCelebratePending;
static lv_obj_t *taskSeparators[8];
static bool taskAnimActive;
static lv_obj_t *taskAnimRow, *taskAnimTitle, *taskAnimSep;
static int taskAnimStage;
static void taskFadeTree(lv_obj_t *obj, lv_opa_t opa) {
    if (!obj) return;
    lv_obj_set_style_opa(obj, opa, 0);
    const uint32_t count = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < count; ++i) taskFadeTree(lv_obj_get_child(obj, i), opa);
}
static void taskCheckAnimExec(void *, int32_t value);
static void cancelTaskAnim() {
    if (!taskAnimActive) return;
    taskAnimActive = false;
    lv_obj_t *row = taskAnimRow;
    taskAnimRow = taskAnimTitle = taskAnimSep = nullptr;
    if (row) lv_anim_delete(row, taskCheckAnimExec);
}
static void taskCheckAnimExec(void *, int32_t value) {
    if (!taskAnimActive) return;
    if (value >= 120 && taskAnimStage < 1) {
        taskAnimStage = 1;
        if (taskAnimTitle) {
            colorText(taskAnimTitle, muted);
            lv_obj_set_style_text_decor(taskAnimTitle, LV_TEXT_DECOR_STRIKETHROUGH, 0);
        }
    }
    if (value >= 260) {
        taskAnimStage = 2;
        const int32_t progress = value > 420 ? 160 : value - 260;
        const lv_opa_t opa = (lv_opa_t)(255 - (255 * progress) / 160);
        taskFadeTree(taskAnimRow, opa);
        if (taskAnimSep) lv_obj_set_style_opa(taskAnimSep, opa, 0);
    }
}
static void taskCheckAnimReady(lv_anim_t *) {
    taskAnimActive = false;
    taskAnimRow = taskAnimTitle = taskAnimSep = nullptr;
    if (page == Tasks) render();
}
static void taskToggle(lv_event_t *event) {
    if (taskAnimActive) return;
    const int index = tasks.find(eventValue(event));
    if (index < 0) return;
    qiye::TaskBook candidate = tasks;
    const bool wasDone = candidate.items[index].done != 0;
    candidate.items[index].done = !wasDone;
    if (candidate.items[index].done) candidate.setReminder(candidate.items[index].id, 0);
    if (!saveTasks(candidate)) return;
    if (wasDone) {
        render();
        return;
    }
    bool allDone = candidate.count > 0;
    for (uint32_t i = 0; i < candidate.count; ++i)
        if (!candidate.items[i].done) { allDone = false; break; }
    if (allDone) taskCelebratePending = true;
    auto *check = static_cast<lv_obj_t *>(lv_event_get_target(event));
    auto *row = check ? lv_obj_get_parent(check) : nullptr;
    auto *circle = check ? lv_obj_get_child(check, 0) : nullptr;
    auto *detail = row && lv_obj_get_child_count(row) > 1 ? lv_obj_get_child(row, 1) : nullptr;
    auto *title = detail ? lv_obj_get_child(detail, 0) : nullptr;
    if (!row || !circle || !title) {
        render();
        return;
    }
    lv_obj_set_style_bg_color(circle, lv_color_hex(accent), 0);
    lv_obj_set_style_border_color(circle, lv_color_hex(accent), 0);
    symbol(circle, LV_SYMBOL_OK, onAccent);
    taskAnimActive = true;
    taskAnimRow = row;
    taskAnimTitle = title;
    taskAnimSep = taskSeparators[index];
    taskAnimStage = 0;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, row);
    lv_anim_set_values(&anim, 0, 420);
    lv_anim_set_duration(&anim, 420);
    lv_anim_set_path_cb(&anim, lv_anim_path_linear);
    lv_anim_set_exec_cb(&anim, taskCheckAnimExec);
    lv_anim_set_ready_cb(&anim, taskCheckAnimReady);
    lv_anim_start(&anim);
}
static void openEditor(uint32_t id, uint32_t day, const char *title=nullptr) {
    editorReturn=page;
    if(page==Tasks) taskAnchor=id;
    editId=id;
    editorDate=day;
    editorDateChanged=false;
    editorFromNote=title!=nullptr;
    editorDraftValid=false;
    if(title) qiye::note_store::copyClipped(editorDraftTitle,96,title);
    page=Editor;
    render();
}
static void editTask(lv_event_t *event) {
    const uint32_t id=eventValue(event);
    const int index=tasks.find(id);
    if(id && index<0) return;
    openEditor(id,index>=0?tasks.items[index].date:0);
}
static void rememberEditor() {
    strlcpy(editorDraftTitle,lv_textarea_get_text(editTitle),sizeof(editorDraftTitle));
    strlcpy(editorDraftMinutes,lv_textarea_get_text(editMinutes),sizeof(editorDraftMinutes));
    strlcpy(editorDraftReminder,lv_textarea_get_text(editReminder),sizeof(editorDraftReminder));
    editorDraftValid=true;
}
static void backFromEditor(lv_event_t *) {
    editorFromNote = false;
    page = editorReturn;
    render();
}
static void filterTasks(lv_event_t *event) {
    showCompleted = eventValue(event) != 0;
    render();
}
static void beginTaskFocus(int index) {
    focusReturn=page==Editor?editorReturn:page;
    if (timer.configure(tasks.items[index].minutes * 60000, false)) {
        timerTaskId = tasks.items[index].id;
        pet_player::clearLayer(pet_player::Complete, millis());
        focusDone = false;
        timer.start(millis());
    }
    page = Focus;
    render();
}
static void startTask(lv_event_t *event) {
    const int index = tasks.find(eventValue(event));
    if (index >= 0) beginTaskFocus(index);
}
static void saveEditor(lv_event_t *event) {
    const bool startNow=event && eventValue(event);
    if(startNow && timer.active()) {
        lv_label_set_text(editorMessage,"已有专注进行中");
        return;
    }
    if (!editId && tasks.count>=8) {
        lv_label_set_text(editorMessage,"任务已满");
        return;
    }
    String title = lv_textarea_get_text(editTitle);
    title.trim();
    const String reminder = lv_textarea_get_text(editReminder);
    if (!editId && !title.length() && (editorDelay || reminder.length())) title = "临时提醒";
    const String minutes = lv_textarea_get_text(editMinutes);
    if (!editId && editorReturn == Calendar) {
        if (!board_clock::validEpoch(time(nullptr))) {
            lv_label_set_text(editorMessage, "请先在设置里校时");
            return;
        }
    }
    qiye::TaskBook candidate = tasks;
    if (!candidate.put(editId, title.c_str(), minutes.toInt())) {
        lv_label_set_text(editorMessage, "名称不能为空，时长为1至120分钟");
        return;
    }
    auto &task = candidate.items[editId ? candidate.find(editId) : candidate.count - 1];
    // An explicit date takes precedence over the first reminder's default day.
    if (editorDate && (!editId || editorDateChanged)) candidate.setDate(task.id,editorDate);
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
    if(editorDateChanged && !editorDate) candidate.setDate(task.id,0);
    if(!saveTasks(candidate)) { lv_label_set_text(editorMessage,"保存失败，请重试"); return; }
    if(!editId) showCompleted=false;
    if(editorReturn==Tasks) taskAnchor=task.id;
    editorFromNote=false;
    if(editorReturn==Calendar && editorDateChanged && task.date) moveCalendarTo(task.date);
    if(startNow) { beginTaskFocus(tasks.find(task.id)); return; }
    page=editorReturn;
    render();
    if(page==Notes || page==AgentPage) noteToast("已添加到任务");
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
        page = editorReturn;
        render();
    }
}
static void requestDelete(lv_event_t *) {
    rememberEditor();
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
    snprintf(value, sizeof(value), "%lu%%", (unsigned long)saved.brightness);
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
static lv_obj_t *pcMeters[3], *pcLinkDot;
static lv_obj_t *pcDot, *eventsLabel, *eventAges[workbench::EventLimit];
static lv_obj_t *wbIconBase, *wbIconArt, *wbMeetingPill;
enum class WorkbenchIcon { Idle, Running, Waiting, Done, Failed, Offline };
static WorkbenchIcon wbIcon = WorkbenchIcon::Idle;
static uint32_t wbIconColor = 0x999a96;
static uint32_t wbIconLastOpa = 255;
static int wbIconDots = -1;
static bool wbCheckAnim = false;
static uint32_t wbCheckStart = 0;
static void drawWorkbenchIcon(lv_event_t *e) {
    auto layer=lv_event_get_layer(e);
    auto target=static_cast<lv_obj_t *>(lv_event_get_target(e));
    lv_area_t a;
    lv_obj_get_coords(target,&a);
    const int ox=a.x1, oy=a.y1;
    const uint32_t color=wbIconColor;
    auto pen=[&](int x,int y,int u,int v,int width=2) {
        lv_draw_line_dsc_t d;
        lv_draw_line_dsc_init(&d);
        d.color=lv_color_hex(color); d.width=width;
        d.round_start=d.round_end=1;
        d.p1.x=ox+x; d.p1.y=oy+y; d.p2.x=ox+u; d.p2.y=oy+v;
        lv_draw_line(layer,&d);
    };
    auto box=[&](int x,int y,int w,int h,int r,bool fill=false,int width=2,lv_opa_t opa=LV_OPA_COVER) {
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.radius=r;
        d.bg_opa=fill?opa:LV_OPA_TRANSP;
        d.bg_color=d.border_color=lv_color_hex(color);
        d.border_width=fill?0:width;
        d.border_opa=opa;
        lv_area_t rect={ox+x,oy+y,ox+x+w-1,oy+y+h-1};
        lv_draw_rect(layer,&d,&rect);
    };
    auto monitor=[&]() {
        box(8,10,32,20,4,false,2);
        pen(24,30,24,35,2);
        pen(17,37,31,37,2);
    };
    switch (wbIcon) {
        case WorkbenchIcon::Running:
            monitor();
            for (int i=0;i<3;++i)
                box(15+i*6,20,4,4,2,true,0,i==wbIconDots?LV_OPA_COVER:(lv_opa_t)90);
            break;
        case WorkbenchIcon::Waiting:
            box(10,10,28,28,14,false,2);
            pen(24,16,24,25,3);
            box(22,29,4,4,2,true);
            break;
        case WorkbenchIcon::Done: {
            box(10,10,28,28,14,false,2);
            float t=1.0f;
            if (wbCheckAnim) {
                const float elapsed=(millis()-wbCheckStart)/240.0f;
                t=elapsed<1.0f?elapsed:1.0f;
            }
            const float ax=16, ay=24, bx=22, by=30, cx=33, cy=17;
            if (t<=0.45f) {
                const float f=t/0.45f;
                pen((int)lroundf(ax), (int)lroundf(ay),
                    (int)lroundf(ax+(bx-ax)*f), (int)lroundf(ay+(by-ay)*f), 3);
            } else {
                pen(16,24,22,30,3);
                const float f=(t-0.45f)/0.55f;
                pen(22,30,(int)lroundf(bx+(cx-bx)*f),(int)lroundf(by+(cy-by)*f),3);
            }
            break;
        }
        case WorkbenchIcon::Failed:
            box(10,10,28,28,14,false,2);
            pen(17,17,31,31,2); pen(31,17,17,31,2);
            break;
        case WorkbenchIcon::Offline:
            monitor();
            pen(11,38,37,10,2);
            break;
        case WorkbenchIcon::Idle:
        default:
            monitor();
            break;
    }
}
static const char *pcStatus(unsigned state, const char *source) {
    static const char *names[] = {"空闲", "运行中", "等待处理", "本轮结束", "已中断"};
    const bool demo = !strcmp(source,"Demo");
    if (state == 2 && (demo || !strcmp(source,"Codex"))) return "等你确认";
    return demo && state == 3 ? "已完成" : names[state];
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
static void pageBack(const char *name,Page target) {
    auto key=button(name,344,6,120,44,navigate,target);
    lv_obj_set_style_border_width(key,0,0);
    lv_obj_align(lv_obj_get_child(key,0),LV_ALIGN_CENTER,10,0);
    lv_obj_align(symbol(key,LV_SYMBOL_LEFT,ink),LV_ALIGN_LEFT_MID,12,0);
}
static void pcEventsPage() {
    text(body, "最近动态", 16, 15, 130,&qiye_label);
    if (timer.active()) button("返回专注", 214, 6, 118, 44, navigate, Focus);
    pageBack("回工作台",Workbench);
    auto list = panel(body,16,58,448,248,paper,18);
    if (!workbench::eventCount) {
        pagePet=lv_image_create(list);
        lv_obj_set_pos(pagePet,176,34);
        pet_player::attach(pagePet,pet_player::Idle);
        auto empty = text(list, "还没有电脑任务动态", 0, 156, 448,&qiye_label);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        colorText(empty, muted);
    }
    for (unsigned i = 0; i < workbench::eventCount; ++i) {
        const auto &e = workbench::recent[i];
        const int y = 14 + 49*i;
        if (i) panel(list,56,y-14,376,1,line,0);
        const bool done=e.state==3;
        auto mark=panel(list,10,y-6,34,34,saved.dark?surface:done?0xe1f1e6:e.state==2?0xffeadb:0xf9e2df,12);
        symbol(mark,done?LV_SYMBOL_OK:e.state==2?LV_SYMBOL_BELL:LV_SYMBOL_CLOSE,
               done?(saved.dark?0x90dcb7:0x26734c):signal);
        singleLine(list,e.source,55,y,112);
        auto state = text(list,pcStatus(e.state,e.source),171,y,88);
        colorText(state,done?ink:signal);
        char elapsed[32];
        snprintf(elapsed,sizeof(elapsed),"%02u:%02u:%02u",e.seconds/3600,e.seconds/60%60,e.seconds%60);
        colorText(singleLine(list,elapsed,257,y,92),muted);
        eventAges[i] = text(list,"",350,y,84);
        lv_obj_set_style_text_align(eventAges[i],LV_TEXT_ALIGN_RIGHT,0);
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
    const uint32_t nowMs = millis();
    const auto &s = workbench::current;
    const bool online = workbench::online(nowMs);
    const char *status = pcStatus(s.state,s.source);
    if (page == Home) {
        hideWhen(pcShortcut, !online || !s.state);
        if (online && s.state) updateLabel(lv_obj_get_child(pcShortcut, 0), status);
        return;
    }
    char buf[80] = "最近动态";
    if (workbench::unread) snprintf(buf,sizeof(buf),"动态 %u",workbench::unread);
    updateLabel(eventsLabel,buf);
    const bool quiet=online && (timer.active() || workbench::quietNow(nowMs));
    const bool meetingQuiet=online && workbench::quietNow(nowMs) &&
        workbench::quietReason && !strcmp(workbench::quietReason,"会议中");
    const char *reason=timer.active() ? (timer.state==qiye::TimerState::Paused?"专注暂停":"专注中")
                      : workbench::quietReason;
    if (quiet) snprintf(buf,sizeof(buf),"%s · 静默",reason?reason:"已连接");
    const char *link=!online?"电脑已断开":quiet?buf:"电脑已连接";
    if (wbMeetingPill) hideWhen(wbMeetingPill,!meetingQuiet);
    if (pcLink) {
        hideWhen(pcLink,meetingQuiet);
        if (!meetingQuiet) {
            updateLabel(pcLink,link);
            if (pcLinkDot) {
                hideWhen(pcLinkDot,false);
                lv_obj_set_x(pcLinkDot,448-lv_text_get_width(link,strlen(link),&qiye_ui,0));
                lv_obj_set_style_bg_color(pcLinkDot,lv_color_hex(!online?muted:quiet?IndustrialOrange:
                    (saved.dark?0x8fc7aa:0x5f8f75)),0);
            }
            colorText(pcLink,quiet?signal:muted);
        } else if (pcLinkDot) hideWhen(pcLinkDot,true);
    }
    snprintf(buf,sizeof(buf),"%s %s",s.source,status);
    updateLabel(pcSource,!online?"电脑离线":!s.state?"电脑已连接":buf);
    colorText(pcSource,HeroInk);
    const char *hints[]={"暂无任务，等待电脑上报。","任务在电脑上运行，可继续专注。",
                         "请回电脑处理，栖页不会代你批准。","任务已结束，点此查看最近动态。",
                         "任务已中断，请回电脑查看。"};
    const char *hint=hints[s.state<=4?s.state:0];
    if (!online) hint="连接 USB，启动电脑端语音后台。";
    else if (s.state==2 && strcmp(s.source,"Codex")) hint="请回电脑查看待处理的任务。";
    else if (quiet && s.state!=2)
        hint=workbench::deferred?"新动态已保留，静默结束后汇总。":"暂缓电脑动态，本机提醒照常。";
    updateLabel(pcState,hint);
    buf[0]=0;
    if (online && s.state)
        snprintf(buf,sizeof(buf),"%02u:%02u:%02u",s.seconds/3600,s.seconds/60%60,s.seconds%60);
    updateLabel(pcClock,buf);
    unsigned values[] = {s.cpu, s.memory, s.disk};
    for (int i=0; i<3; i++) {
        snprintf(buf, sizeof(buf), "%u%%", values[i]);
        updateLabel(pcStats[i], online ? buf : "--");
        lv_obj_set_width(pcMeters[i],online ? (112*values[i]+50)/100 : 0);
    }
    snprintf(buf,sizeof(buf),"下载 %u KiB/s    上传 %u KiB/s",s.down,s.up);
    updateLabel(pcNetwork,online?buf:"");

    if (!wbIconBase || !wbIconArt) return;
    WorkbenchIcon next = WorkbenchIcon::Offline;
    uint32_t color = 0x999a96;
    if (online) {
        switch (s.state) {
            case 1: next=WorkbenchIcon::Running; color=0xff965f; break;
            case 2: next=WorkbenchIcon::Waiting; color=0xffbd62; break;
            case 3: next=WorkbenchIcon::Done; color=0x68c99a; break;
            case 4: next=WorkbenchIcon::Failed; color=0xef8075; break;
            default: next=WorkbenchIcon::Idle; color=0x999a96; break;
        }
    }
    if (next != wbIcon) {
        if (next == WorkbenchIcon::Done && (wbIcon == WorkbenchIcon::Running || wbIcon == WorkbenchIcon::Waiting)) {
            wbCheckAnim = true;
            wbCheckStart = nowMs;
        } else if (next != WorkbenchIcon::Done) {
            wbCheckAnim = false;
        }
        wbIcon = next;
        lv_obj_invalidate(wbIconArt);
    }
    wbIconColor = color;
    lv_obj_set_style_bg_color(wbIconBase, lv_color_hex(color), 0);
    const bool breathe = !quiet && (wbIcon == WorkbenchIcon::Running || wbIcon == WorkbenchIcon::Waiting);
    uint32_t opa = 38;
    if (breathe) {
        const uint32_t phase = nowMs % 1600;
        const uint32_t level = phase < 800 ? phase : 1600 - phase;
        opa = 24 + (level * 24 + 400) / 800;
    }
    if (opa != wbIconLastOpa) {
        lv_obj_set_style_bg_opa(wbIconBase, (lv_opa_t)opa, 0);
        wbIconLastOpa = opa;
    }
    if (wbIcon == WorkbenchIcon::Running) {
        const int dots = quiet ? 0 : (int)((nowMs % 1600) / 534);
        if (dots != wbIconDots) {
            wbIconDots = dots;
            lv_obj_invalidate(wbIconArt);
        }
    } else if (wbIconDots != -1) {
        wbIconDots = -1;
        lv_obj_invalidate(wbIconArt);
    }
    if (wbCheckAnim) {
        lv_obj_invalidate(wbIconArt);
        if (nowMs - wbCheckStart >= 250) wbCheckAnim = false;
    }
}
static void workbenchPage() {
    text(body,"工作台",16,15,90,&qiye_label);
    auto events=button("最近动态",108,6,120,44,navigate,PcEvents);
    styleButton(events,ButtonTone::Ghost);
    eventsLabel=lv_obj_get_child(events,0);
    colorText(eventsLabel,signal);
    pcLink=text(body,"",230,17,234);
    lv_obj_set_style_text_align(pcLink,LV_TEXT_ALIGN_RIGHT,0);
    pcLinkDot=panel(body,0,24,8,8,muted,4);
    wbMeetingPill=panel(body,352,15,112,30,saved.dark?0x3b2c23:0xfff1e6,15);
    lineIcon(wbMeetingPill,9,6,LineIcon::Moon,saved.dark?0xffb389:0xe85d04);
    auto pillText=text(wbMeetingPill,"会议静默",29,6,76,&qiye_caption);
    colorText(pillText,saved.dark?0xffb389:0xe85d04);
    hideWhen(wbMeetingPill,true);
    auto card=panel(body,16,55,448,99,hero,18);
    lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(card,navigate,LV_EVENT_CLICKED,reinterpret_cast<void *>(PcEvents));
    wbIcon = WorkbenchIcon::Idle;
    wbIconColor = 0x999a96;
    wbIconLastOpa = 255;
    wbIconDots = -1;
    wbCheckAnim = false;
    wbIconBase=panel(card,14,25,48,48,0x999a96,15);
    lv_obj_set_style_bg_opa(wbIconBase,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(wbIconBase,lv_color_hex(0x999a96),0);
    lv_obj_set_style_bg_opa(wbIconBase,(lv_opa_t)38,0);
    wbIconArt=panel(wbIconBase,0,0,48,48,0,0);
    lv_obj_set_style_bg_opa(wbIconArt,LV_OPA_TRANSP,0);
    lv_obj_remove_flag(wbIconArt,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(wbIconArt,drawWorkbenchIcon,LV_EVENT_DRAW_MAIN,nullptr);
    const uint32_t orange=0xff965f;
    pcSource=text(card,"",74,18,242,&qiye_label);
    lv_label_set_long_mode(pcSource,LV_LABEL_LONG_DOT);
    lv_obj_set_height(pcSource,29);
    pcClock=text(card,"",328,19,104);
    lv_obj_set_style_text_align(pcClock,LV_TEXT_ALIGN_RIGHT,0);
    colorText(pcClock,orange);
    pcState=text(card,"",74,54,358);
    colorText(pcState,0xe2e0d9);
    const char *names[]={"CPU","内存","系统盘"};
    for(int i=0;i<3;++i) {
        auto box=panel(body,16+i*153,164,142,68,paper,16);
        colorText(text(box,names[i],15,5,112),muted);
        pcStats[i]=text(box,"",15,26,112,&qiye_heading);
        auto track=panel(box,15,55,112,4,surface,2);
        pcMeters[i]=panel(track,0,0,0,4,IndustrialOrange,2);
    }
    pcNetwork=text(body,"",16,236,448);
    colorText(pcNetwork,muted);
    lv_obj_set_style_text_align(pcNetwork,LV_TEXT_ALIGN_CENTER,0);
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
static const char *fitClockText(char *out, size_t size, const char *text) {
    snprintf(out, size, "%s", text);
    while (out[0] && lv_text_get_width(out, strlen(out), &qiye_ui, 0) > 180) {
        size_t len = strlen(out);
        while (len) {
            --len;
            if ((static_cast<unsigned char>(out[len]) & 0xC0) != 0x80) break;
        }
        out[len] = '\0';
    }
    return out;
}
static void updateClockCaption(const char *text) {
    char fitted[96];
    updateLabel(clockCaption, fitClockText(fitted, sizeof(fitted), text));
}
static pet_player::Pose timerBasePose() {
    return timer.state == qiye::TimerState::Running ? pet_player::Focus : pet_player::Idle;
}
static void syncTimerPet(uint32_t now) {
    pet_player::hold(pet_player::Base, timerBasePose(), now, 0);
    if (timer.state == qiye::TimerState::Running && pet_player::layerActive(pet_player::Complete, now))
        pet_player::clearLayer(pet_player::Complete, now);
}
static char lastPatReply[64];
static const char *avoidPatRepeat(const char *primary, const char *alternate) {
    return strcmp(primary, lastPatReply) ? primary : alternate;
}
struct DailyBrief {
    unsigned pending=0, reminders=0, minutes=0;
    uint64_t next=0;
};
static DailyBrief dailyBrief(time_t now) {
    DailyBrief result;
    const bool valid=board_clock::validEpoch(now);
    const auto day=valid ? localDay(now) : 0;
    if (valid) result.minutes=focusWeek.secondsOn(day)/60;
    for (uint32_t i=0; i<tasks.count; ++i) {
        const auto &task=tasks.items[i];
        if (!task.done) ++result.pending;
        if (valid && task.reminderPending() && task.reminderAt>uint64_t(now) &&
            localDay(task.reminderAt)==day) {
            ++result.reminders;
            if (!result.next || task.reminderAt<result.next) result.next=task.reminderAt;
        }
    }
    return result;
}
static void petReply(const char *message, pet_player::Pose pose, uint32_t now) {
    if (sleeping) lv_image_set_scale(pet_player::image,190);
    sleeping=false;
    surprised=true;
    petStart=now;
    homeSince=now;
    nextTrick=35000+esp_random()%30001;
    updateClockCaption(message);
    colorText(clockCaption,0xffb389);
    pet_player::hold(pet_player::Reaction, pose, now, 2200);
    hideWhen(petBadge,true);
}
static const char *patReply(time_t now,pet_player::Pose &pose) {
    const auto tick=millis();
    char primary[64]={}, alternate[64]={};
    bool companion = false;
    tm local{};
    if (board_clock::validEpoch(now) && localtime_r(&now,&local)) {
        const auto day = localDay(now);
        const bool first = petWeek.visits(day)==0;
        if (petWeek.greet(day,local.tm_hour)) {
            memory.remember(now,0);
            const char *hello[]={"夜深啦，早点睡","早上好呀!","下午好呀!","晚上好呀!"};
            if (first && memory.streak > 1) {
                snprintf(primary,sizeof(primary),"连续见面 %u 天啦!",unsigned(memory.streak));
                snprintf(alternate,sizeof(alternate),"已经连续 %u 天啦!",unsigned(memory.streak));
            } else if (first) {
                snprintf(primary,sizeof(primary),"%s",hello[local.tm_hour/6]);
                snprintf(alternate,sizeof(alternate),"新朋友，你好呀!");
            } else {
                snprintf(primary,sizeof(primary),"又见面啦!");
                snprintf(alternate,sizeof(alternate),"又到新时段啦!");
            }
            companion=true;
        } else if (memory.lastFocus && now >= memory.lastFocus && now-memory.lastFocus < 600) {
            snprintf(primary,sizeof(primary),"辛苦啦，歇一会");
            snprintf(alternate,sizeof(alternate),"刚专注完，喝口水");
            companion=true;
        } else if (memory.days>=7 && (esp_random()&1)) {
            snprintf(primary,sizeof(primary),"老朋友，来啦!");
            snprintf(alternate,sizeof(alternate),"老朋友，又见面啦!");
            companion=true;
        }
    }
    if (!companion) {
        if (sleeping) {
            snprintf(primary,sizeof(primary),"醒啦，我在呢!");
            snprintf(alternate,sizeof(alternate),"我醒啦，陪你!");
        } else {
            static const char *const lines[]={"摸摸头，收到啦!","一起加油吧!","摸摸头，好舒服!"};
            unsigned start=esp_random()%3;
            const char *firstLine=lines[start];
            if (!strcmp(firstLine,lastPatReply)) firstLine=lines[(start+1)%3];
            const char *secondLine=lines[(start+2)%3];
            if (!strcmp(secondLine,lastPatReply)) secondLine=lines[(start+1)%3];
            snprintf(primary,sizeof(primary),"%s",firstLine);
            snprintf(alternate,sizeof(alternate),"%s",secondLine);
        }
    }
    pose = pet_player::Speaking;
    const auto &job=workbench::current;
    if (timer.active()) {
        char left[8];
        timer.formatRemaining(left);
        const bool paused=timer.state==qiye::TimerState::Paused;
        if (paused) {
            snprintf(primary,sizeof(primary),"暂停中 %s",left);
            snprintf(alternate,sizeof(alternate),"歇一下 %s",left);
            pose=pet_player::Listening;
        } else {
            snprintf(primary,sizeof(primary),"还剩 %s",left);
            snprintf(alternate,sizeof(alternate),"一起专注 %s",left);
            pose=pet_player::Focus;
        }
    } else if (workbench::online(tick) && job.state) {
        static const char *const primaryStatus[]={"","电脑任务进行中","回电脑看一下","电脑任务完成啦","电脑任务中断了"};
        static const char *const alternateStatus[]={"","电脑正在忙","电脑在等你确认","电脑那边做好啦","电脑任务中止了"};
        const pet_player::Pose poses[]={pet_player::Idle,pet_player::Thinking,
            pet_player::Listening,pet_player::Task,pet_player::Thinking};
        const unsigned state = job.state <= 4 ? job.state : 4;
        snprintf(primary,sizeof(primary),"%s",primaryStatus[state]);
        snprintf(alternate,sizeof(alternate),"%s",alternateStatus[state]);
        pose=poses[state];
    } else if (!companion && !sleeping) {
        const auto brief=dailyBrief(now);
        if (brief.next && brief.next-uint64_t(now)<=3600) {
            snprintf(primary,sizeof(primary),"%u 分钟后提醒你",unsigned((brief.next-now+59)/60));
            snprintf(alternate,sizeof(alternate),"今天还有 %u 条提醒",brief.reminders);
            pose=pet_player::Thinking;
        } else if (brief.minutes && !brief.pending) {
            snprintf(primary,sizeof(primary),"今天专注 %u 分钟",brief.minutes);
            snprintf(alternate,sizeof(alternate),"待办都清空啦!");
            pose=pet_player::Task;
        }
    }
    snprintf(lastPatReply,sizeof(lastPatReply),"%s",avoidPatRepeat(primary,alternate));
    return lastPatReply;
}
static void openPetRoom(lv_event_t *) {
    if (motionPrompt || desk_motion::recording || reminderOverlay) return;
    page=PetRoom;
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
    text(body,"相伴日记",16,15,120,&qiye_label);
    pageBack("成长记录",PetProfile);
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
        if (i==6) panel(card,x,5,51,195,saved.dark?0x503628:0xffede0,14);
        auto label = text(card,"今天",x,12,51);
        if (i!=6) {
            const time_t date = now-(6-i)*86400;
            tm local{};
            localtime_r(&date,&local);
            lv_label_set_text_fmt(label,"%d/%d",local.tm_mon+1,local.tm_mday);
        }
        lv_obj_set_style_text_align(label,LV_TEXT_ALIGN_CENTER,0);
        colorText(label,i==6 ? signal : muted);
        for (int j=0; j<4; ++j) {
            const bool seen=visits & (1u<<j);
            auto spot=panel(card,x+6,49+37*j,39,26,seen?IndustrialOrange:i==6?paper:surface,9);
            if(seen) symbol(spot,LV_SYMBOL_OK,HeroInk);
        }
        auto column=panel(card,x,4,51,193,0,9);
        lv_obj_set_style_bg_opa(column,LV_OPA_TRANSP,0);
        lv_obj_set_style_bg_opa(column,LV_OPA_10,LV_STATE_PRESSED);
        lv_obj_add_flag(column,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(column,openDiaryDay,LV_EVENT_CLICKED,reinterpret_cast<void *>(uintptr_t(today-6+i)));
    }
    auto summary=text(body,"",138,15,202);
    lv_label_set_text_fmt(summary,"近七天见面 %u 天",days);
    colorText(summary,signal);
    colorText(text(body,"点日期看见面和专注记录",22,279,420),muted);
}
enum CareAction { FeedPet, PatHead, PlayPet };
static void petProfilePage() {
    const time_t now=time(nullptr);
    text(body,"成长记录",16,15,152,&qiye_label);
    pageBack(profileReturn==Brief?"简报":profileReturn==Facts?"查数据":"回小屋",profileReturn);
    auto top=panel(body,16,56,448,124,hero,16);
    pagePet=lv_image_create(top);
    lv_obj_set_pos(pagePet,14,10);
    const unsigned energy=memory.energy(now);
    pet_player::attach(pagePet,energy>=60 ? pet_player::Laugh : energy>=25 ? pet_player::Listening : pet_player::Idle);

    auto careMood=text(top,"",132,18,300,&qiye_label);
    colorText(careMood,HeroInk);
    auto careStatus=text(top,"",132,45,310);
    colorText(careStatus,HeroMuted);
    auto careProgress=text(top,"",132,72,308);
    colorText(careProgress,0xff995c);
    auto gauge=lv_bar_create(top);
    lv_obj_set_pos(gauge,132,103);
    lv_obj_set_size(gauge,284,7);
    lv_obj_set_style_bg_color(gauge,lv_color_hex(0x505050),0);
    lv_obj_set_style_bg_color(gauge,lv_color_hex(0xff8745),LV_PART_INDICATOR);
    for(int i=0;i<2;i++) {
        auto stat=panel(body,16+i*229,190,219,68,paper,16);
        colorText(text(stat,i?"累计专注":"陪你专注",14,23,80),muted);
        auto value=text(stat,"",94,22,111,&qiye_label);
        lv_obj_set_style_text_align(value,LV_TEXT_ALIGN_RIGHT,0);
        lv_label_set_text_fmt(value,i?"%u 分钟":"%u 次",unsigned(i?memory.focusSeconds/60:memory.sessions));
    }
    lv_label_set_text_fmt(careMood,"%s   /   心情%s",memory.bond(),memory.mood(now));
    lv_label_set_text_fmt(careStatus,"见面 %u 天    连续 %u 天",unsigned(memory.days),memory.consecutive(now));
    const unsigned goal=memory.nextBond(),points=memory.growth();
    if (goal) lv_label_set_text_fmt(careProgress,"成长 %u / %u · 还差 %u 点",points,goal,goal-points);
    else lv_label_set_text_fmt(careProgress,"成长 %u · 最高等级",points);
    lv_bar_set_value(gauge,goal ? points*100/goal : 100,LV_ANIM_OFF);
    colorText(text(body,memory.journal ? "TF 卡日记" : "本机日记",148,16,160),muted);
    const auto &pet=memory.care;
    auto counts=text(body,"",18,279,288);
    lv_label_set_text_fmt(counts,"投喂 %u · 摸摸 %u · 玩耍 %u",unsigned(pet.feeds),unsigned(pet.pats),unsigned(pet.plays));
    colorText(counts,muted);
    button("相伴日记",308,268,156,44,navigate,PetDiary,true);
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
    if (focusDone) {
        focusDone=false;
        homeSince=now;
        nextTrick=35000+esp_random()%30001;
    }
    syncTimerPet(now);
    const bool busy=motionPrompt || desk_motion::recording || reminderOverlay;
    const bool interacting=surprised && now-petStart<2200;
    const bool occupied=busy || interacting || timer.active() || workbench::quietNow(now) ||
        pet_player::layerActive(pet_player::Complete,now) || !workbench::online(now);
    const bool cue=workbench::showCue(now,occupied);
    if (!cue) pet_player::clearLayer(pet_player::Notice, now);
    if (workbench::restRequested) {
        workbench::restRequested=false;
        if (!occupied && !cue) {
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
        const bool entering=!pet_player::layerActive(pet_player::Notice,now);
        const auto previousPose=pet_player::pose;
        if (workbench::recap) {
            pet_player::hold(pet_player::Notice, pet_player::Listening, now, 0);
            updateClockCaption(!strcmp(workbench::current.source,"Demo")?"Demo 有新动态":"工作台有新动态");
        } else {
            pet_player::hold(pet_player::Notice, state==2 ? pet_player::Listening : state==3 ? pet_player::Task : pet_player::Thinking, now, 0);
            const char *status=state==2 ? "等你确认" : state==3 ? "已完成" : "已中断";
            char notice[64];
            snprintf(notice,sizeof(notice),"%s %s",workbench::current.source,status);
            if (lv_text_get_width(notice,strlen(notice),&qiye_ui,0)>180)
                snprintf(notice,sizeof(notice),"电脑任务%s",status);
            updateClockCaption(notice);
        }
        colorText(clockCaption,0xffb389);
        if (entering || previousPose!=pet_player::pose) pet_player::hop(!workbench::recap && state==3);
        return;
    }
    if (!sleeping && !timer.active() && !workbench::quietNow(now) &&
        !pet_player::layerActive(pet_player::Complete, now) && now-homeSince>=nextTrick) {
        const auto mood=memory.energy(time(nullptr));
        const bool wave=mood>=60 || (esp_random()&1);
        const auto since=homeSince;
        petReply(mood>=60?"今天好开心呀!":wave?"嗨，我在这儿!":"想到了什么?",wave?pet_player::Speaking:pet_player::Thinking,now);
        homeSince=since;
        nextTrick+=now-homeSince;
        return;
    }
    const auto &w=workbench::weather;
    char caption[64]="北京时间";
    const bool rest=!workbench::quietNow(now) && timer.state==qiye::TimerState::Running && !timer.demo &&
        timer.duration-timer.remaining>=2700000 && ((timer.duration-timer.remaining)%2700000)<30000;
    if (rest) strcpy(caption,"起来活动一下吧!");
    else if (w.code>=0 && now-w.updated<1800000)
        snprintf(caption,sizeof(caption),"杭州 %s %d°C %d%%",sky(w.code),w.temperature,w.humidity);
    updateClockCaption(caption);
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
static bool clockFlipStyle = false;
static bool saveClockFlip(bool enabled) {
    if (!storageReady) return false;
    return preferences.putUChar("clockFlip", enabled ? 1 : 0) != 0;
}
static void toggleClockStyle(lv_event_t *) {
    clockFlipStyle = !clockFlipStyle;
    saveClockFlip(clockFlipStyle);
    render();
}
static void openClockAlbum(lv_event_t *) {
    if (!desk_pack::info.count) return;
    page = Album;
    render();
}
static void shortcutStyle(lv_obj_t *key, bool tools) {
    lv_obj_set_style_bg_color(key,lv_color_hex(surface),0);
    lv_obj_set_style_border_width(key,0,0);
    lv_obj_set_style_radius(key,14,0);
    auto label=lv_obj_get_child(key,0);
    lv_obj_align(label,LV_ALIGN_CENTER,12,0);
    colorText(label,ink);
    if (tools) {
        for(int i=0;i<4;++i)
            panel(key,9+9*(i%2),14+9*(i/2),7,7,i==1?IndustrialOrange:ink,2);
    } else lv_obj_align(symbol(key,LV_SYMBOL_SETTINGS,signal),LV_ALIGN_LEFT_MID,10,0);
}
static void homePage() {
    secretTaps = 0;
    homeSince=millis();
    nextTrick=35000+esp_random()%30001;
    sleeping=false;
    nextEpoch=0;
    surprised = false;
    panel(body,17,17,6,23,IndustrialOrange,3);
    auto title = text(body, "QIYE", 31, 15, 65, &qiye_label);
    lv_obj_add_flag(title, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(title, 10);
    lv_obj_add_event_cb(title, secretTap, LV_EVENT_CLICKED, nullptr);
    toolShortcut = button("工具箱", 96, 7, 96, 44, navigate, Toolbox);
    shortcutStyle(toolShortcut,true);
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

    auto clockCard = panel(body, 16, 58, 204, 188, hero, 20);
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
    if (clockFlipStyle) {
        timeText = nullptr;
        homeColon = nullptr;
        flip_clock::create(clockCard, toggleClockStyle, openClockAlbum);
    } else {
        timeText = text(clockCard, "--:--", 14, 48, 177, &qiye_watch);
        lv_obj_add_flag(timeText, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(timeText, openClockAlbum, LV_EVENT_SHORT_CLICKED, nullptr);
        lv_obj_add_event_cb(timeText, toggleClockStyle, LV_EVENT_LONG_PRESSED, nullptr);
        colorText(timeText, HeroInk);
        lv_obj_set_style_text_letter_space(timeText, -2, 0);
        // Tabular digits advance 32 px. Keep the full time label as the album touch target.
        // Uncalibrated "--:--" already has a white colon, so updateClock() hides this orange one until time is valid.
        homeColon=text(clockCard,":",14+2*(32-2),48,20,&qiye_watch);
        colorText(homeColon,0xff8745);
        lv_obj_remove_flag(homeColon,LV_OBJ_FLAG_CLICKABLE);
    }

    auto companion = lv_image_create(clockCard);
    pet_player::attach(companion, timer.state==qiye::TimerState::Running ? pet_player::Focus : pet_player::Idle);
    lv_image_set_scale(companion, 190);
    lv_obj_set_pos(companion, 115, 93);
    lv_obj_add_flag(companion, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(companion, openPetRoom, LV_EVENT_CLICKED, nullptr);
    petBadge=text(clockCard,"Zzz",155,99,44,&qiye_meta);
    colorText(petBadge,0xffb389);
    hideWhen(petBadge,true);

    auto reminder = panel(body, 232, 58, 232, 88, paper, 18,true);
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
        auto title=singleLine(reminder, upcoming->title, 14, 45, 184);
        lv_obj_set_style_text_font(title,&qiye_label,0);
        lv_obj_set_height(title,25);
        arrow(reminder, 205, 37);
        lv_obj_add_flag(reminder, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(reminder, lv_color_hex(surface), LV_STATE_PRESSED);
        lv_obj_add_event_cb(reminder, editTask, LV_EVENT_CLICKED, reinterpret_cast<void *>(upcoming->id));
    } else {
        colorText(text(reminder, "暂无提醒", 40, 14, 180), signal);
        text(reminder,tasks.count==8?"查看任务":"添加定时任务",14,45,184,&qiye_label);
        arrow(reminder,205,36);
        lv_obj_add_flag(reminder,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(reminder, tasks.count==8?navigate:editTask,LV_EVENT_CLICKED,
                            reinterpret_cast<void *>(tasks.count==8?intptr_t(Tasks):0));
    }

    char count[28];
    snprintf(count, sizeof(count), "待办 %u 项", pending);
    auto shortcut = button(count, 24, 188, 105, 44, [](lv_event_t *) {
        showCompleted = false; page = Tasks; render();
    });
    styleButton(shortcut, ButtonTone::Ghost);
    colorText(lv_obj_get_child(shortcut, 0), HeroInk);

    auto card = panel(body, 232, 158, 232, 88, paper, 18,true);
    auto taskName=singleLine(card, "", 14, 44, 122);
    lv_obj_set_style_text_font(taskName,&qiye_label,0);
    lv_obj_set_height(taskName,25);
    if (timer.active()) {
        const int index = tasks.find(timerTaskId);
        const bool paused = timer.state == qiye::TimerState::Paused;
        colorText(text(card, paused ? "已暂停" : "专注中", 14, 16, 56, &qiye_meta), muted);
        homeFocusTime = text(card, "", 72, 16, 66, &qiye_meta);
        updateLabel(taskName,index < 0 ? "自由专注" : tasks.items[index].title);
        button(paused ? "继续" : "返回", 374, 180, 78, 44, [](lv_event_t *) {
            focusReturn=Home;
            page = Focus;
            if (timer.state == qiye::TimerState::Paused) {
                pet_player::clearLayer(pet_player::Complete, millis());
                focusDone = false;
                timer.start(millis());
            }
            render();
        }, 0, true);
    } else {
        char duration[40];
        snprintf(duration, sizeof(duration), "%lu 分钟", next ? (unsigned long)next->minutes : 25ul);
        ring(card,14,16,17,signal);
        panel(card,22,19,2,6,signal,1);
        panel(card,22,24,5,2,signal,1);
        colorText(text(card, duration, 36, 14, 100), muted);
        updateLabel(taskName,next ? next->title : "自由专注");
        button("开始", 374, 180, 78, 44, next ? startTask : freeFocus, next ? next->id : 0, true);
    }
    refreshHome(millis(),0);
}
static void petAt(int x, int y, pet_player::Pose pose) {
    pagePet=lv_image_create(body);lv_obj_set_pos(pagePet,x,y);
    pet_player::attach(pagePet,pose);
}
#include "FortuneView.h"
static void noteOpen(Page origin);
static lv_obj_t *noteIconButton(lv_obj_t *parent, int x, int y, int size, int kind, uint32_t color);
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
    pet_player::clearLayer(pet_player::Complete, millis());
    focusDone = false;
    timer.reset();recordsReturn=Focus;page=History;render();
}
static void demoExpression(lv_event_t *) {
    expressionDemo=!expressionDemo;expressionStart=millis();expressionStep=-1;render();
}
static void freeFocus(lv_event_t *) {
    focusReturn=page;
    if (timer.configure(25*60000,false)) {
        timerTaskId=0;
        pet_player::clearLayer(pet_player::Complete, millis());
        focusDone = false;
        timer.start(millis());
    }
    page=Focus;render();
}
static void tasksPage() {
    memset(taskSeparators,0,sizeof(taskSeparators));
    unsigned completed=0;
    for (uint32_t i=0;i<tasks.count;++i) completed+=tasks.items[i].done;
    const unsigned pending=tasks.count-completed;
    const unsigned visible=showCompleted?completed:pending;
    const bool celebrate = !showCompleted && pending==0 && completed>0 && taskCelebratePending;
    if (celebrate) taskCelebratePending=false;
    char titleText[48],filterText[36];
    snprintf(titleText,sizeof(titleText),showCompleted?"已完成 %u":"待办 %u",visible);
    snprintf(filterText,sizeof(filterText),showCompleted?"待办 %u":"已完成 %u",showCompleted?pending:completed);
    text(body,titleText,8,16,76,&qiye_ui);
    auto phone=button("",85,7,42,44,navigate,Connect);
    lineIcon(phone,12,13,LineIcon::Phone,signal);
    auto calendar=button("月历",130,7,84,44,navigate,Calendar);
    styleButton(calendar,ButtonTone::Ghost);
    lv_obj_align(lv_obj_get_child(calendar,0),LV_ALIGN_CENTER,11,0);
    lineIcon(calendar,7,13,LineIcon::Calendar,signal);
    auto filter=button(filterText,219,7,121,44,filterTasks,!showCompleted);
    styleButton(filter,ButtonTone::Ghost);
    colorText(lv_obj_get_child(filter,0),muted);
    auto history=button("专注记录",344,7,120,44,navigate,WeekView);
    styleButton(history,ButtonTone::Ghost);
    colorText(lv_obj_get_child(history,0),signal);
    lv_obj_align(lv_obj_get_child(history,0),LV_ALIGN_CENTER,13,0);
    for(int i=0;i<3;i++) panel(history,10+6*i,24-5*i,4,7+5*i,signal,2);
    lv_obj_t *anchor=nullptr;
    auto list=panel(body,16,55,448,139,paper,15);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    if (!visible) {
        if (celebrate) {
            pagePet=lv_image_create(list);
            lv_obj_set_pos(pagePet,32,22);
            lv_image_set_scale(pagePet,210);
            pet_player::attach(pagePet,pet_player::Idle);
            pet_player::hold(pet_player::Reaction,pet_player::Laugh,millis(),1800);
            pet_player::hop(true);
            auto line1=text(list,"今天的待办都完成啦",128,39,304,&qiye_label);
            colorText(line1,ink);
            auto line2=text(list,"休息一下，做点喜欢的事。",128,75,304,&qiye_ui);
            colorText(line2,muted);
        } else {
            auto empty=text(list,showCompleted?"还没有已完成的任务":"暂无待办，点下方新增任务",0,57,448);
            lv_obj_set_style_text_align(empty,LV_TEXT_ALIGN_CENTER,0);
            colorText(empty,muted);
        }
    }
    const auto today=localDay(time(nullptr));
    int y=0;
    for (uint32_t i=0;i<tasks.count;++i) {
        const auto &task=tasks.items[i];
        if (bool(task.done)!=showCompleted) continue;
        const bool current=timer.active() && task.id==timerTaskId;
        const bool canStart=!task.done && !timer.active();
        if (y) taskSeparators[i]=panel(list,14,y,420,1,line,0);
        auto row=panel(list,0,y+1,448,45,paper,0);
        if(task.id==taskAnchor) anchor=row;
        lv_obj_set_style_bg_opa(row,LV_OPA_TRANSP,0);
        auto check=lv_button_create(row);
        lv_obj_remove_style_all(check);
        lv_obj_set_pos(check,3,0);
        lv_obj_set_size(check,44,44);
        styleButton(check,ButtonTone::Ghost);
        auto circle=panel(check,0,0,25,25,task.done?accent:paper,LV_RADIUS_CIRCLE);
        lv_obj_set_style_border_width(circle,2,0);
        lv_obj_set_style_border_color(circle,lv_color_hex(task.done?accent:current?signal:0xa6a59e),0);
        lv_obj_center(circle);
        if (task.done) symbol(circle,LV_SYMBOL_OK,onAccent);
        if (current) lv_obj_add_state(check,LV_STATE_DISABLED);
        lv_obj_add_event_cb(check,taskToggle,LV_EVENT_CLICKED,reinterpret_cast<void *>(task.id));
        auto detail=panel(row,47,0,canStart || current?306:383,45,paper,0);
        lv_obj_set_style_bg_opa(detail,LV_OPA_TRANSP,0);
        lv_obj_set_style_bg_opa(detail,LV_OPA_COVER,LV_STATE_PRESSED);
        lv_obj_add_flag(detail,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(detail,lv_color_hex(surface),LV_STATE_PRESSED);
        lv_obj_add_event_cb(detail,editTask,LV_EVENT_CLICKED,reinterpret_cast<void *>(task.id));
        char meta[48];
        int metaWidth=86;
        if (task.reminderPending()) {
            const bool sameDay=localDay(task.reminderAt)==today;
            formatReminder(task.reminderAt,meta,sizeof(meta),sameDay?"%H:%M 提醒":"%m/%d %H:%M");
            metaWidth=sameDay?106:126;
        } else if (task.reminderFired) strcpy(meta,"已提醒");
        else if(task.date) snprintf(meta,sizeof(meta),"%02u/%02u",unsigned(task.date/100%100),unsigned(task.date%100));
        else snprintf(meta,sizeof(meta),"%u 分钟",unsigned(task.minutes));
        const int right=canStart || current?296:344;
        auto title=singleLine(detail,task.title,4,12,right-metaWidth-10);
        if (current) colorText(title,signal);
        if (task.done) {
            lv_obj_set_style_text_decor(title,LV_TEXT_DECOR_STRIKETHROUGH,0);
            colorText(title,muted);
        }
        auto hint=text(detail,meta,right-metaWidth,12,metaWidth);
        lv_obj_set_style_text_align(hint,LV_TEXT_ALIGN_RIGHT,0);
        colorText(hint,task.reminderPending()?signal:muted);
        if (canStart || current) {
            auto start=button(current?"查看":"开始",0,0,76,38,current?navigate:startTask,current?intptr_t(Focus):task.id,current);
            lv_obj_set_parent(start,row);
            lv_obj_set_pos(start,362,3);
            lv_obj_set_ext_click_area(start,3);
            lv_obj_set_style_text_font(lv_obj_get_child(start,0),&qiye_label,0);
            lv_obj_set_style_radius(start,14,0);
            lv_obj_set_style_border_width(start,0,0);
        } else arrow(row,410,16);
        y+=46;
    }
    if(anchor) { lv_obj_update_layout(list); lv_obj_scroll_to_view(anchor,LV_ANIM_OFF); }
    taskAnchor=0;
    auto focus=button(timer.active()?"返回专注":"自由专注",16,203,219,46,freeFocus);
    if (!timer.active()) {
        lv_obj_align(lv_obj_get_child(focus,0),LV_ALIGN_CENTER,-22,0);
        auto choices=button("",190,203,45,46,navigate,Focus);
        styleButton(choices,ButtonTone::Ghost);
        panel(choices,0,12,1,22,saved.dark?line:0xceccc5,0);
        symbol(choices,LV_SYMBOL_DOWN,ink);
    }
    auto add=button(tasks.count==8?"任务已满":"新增任务",245,203,219,46,editTask,0,true);
    if (tasks.count!=8) {
        lv_obj_align(lv_obj_get_child(add,0),LV_ALIGN_CENTER,13,0);
        panel(add,49,22,16,2,onAccent,1);
        panel(add,56,15,2,16,onAccent,1);
    }
    for(auto key:{focus,add}) {
        lv_obj_set_style_text_font(lv_obj_get_child(key,0),&qiye_label,0);
        lv_obj_set_style_radius(key,14,0);
        lv_obj_set_style_border_width(key,0,0);
    }
    if (tasks.count == 8) lv_obj_add_state(add, LV_STATE_DISABLED);
}
static void editorPage() {
    if (!editorDraftValid) editorDelay = 0;
    button("返回", 8, 4, 64, 44, backFromEditor);
    if (!editId && !editorFromNote) button("手机",308,4,74,44,navigate,Connect);
    const int index = tasks.find(editId);
    if (!timer.active() && (index<0 || !tasks.items[index].done))
        button("保存并开始",78,4,108,44,saveEditor,1);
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
    editorMessage=text(body,"所属日期和提醒时间可分开设置",12,144,450);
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
    editorRestoreDraft();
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
    if (focusReturn==Calendar || focusReturn==Brief || focusReturn==Notes)
        styleButton(button(focusReturn==Calendar?"回月历":focusReturn==Brief?"回简报":"回便签",108,7,116,44,navigate,focusReturn),ButtonTone::Ghost);
    text(body, "专注", 16, 15, 96, &qiye_label);
    auto history = button("完成记录", 344, 7, 120, 44, navigate, History);
    lv_obj_set_style_border_width(history,0,0);
    lv_obj_align(lv_obj_get_child(history,0),LV_ALIGN_CENTER,11,0);
    lv_obj_align(symbol(history,LV_SYMBOL_LIST,signal),LV_ALIGN_LEFT_MID,12,0);
    const bool locked = timer.active();
    const bool finished=timer.state==qiye::TimerState::Finished;
    const int width=locked?280:204;
    auto card = panel(body, 16, 58, width, 188, hero, 20);
    const int current = tasks.find(timerTaskId);
    auto title = singleLine(card, current >= 0 ? tasks.items[current].title : timer.demo?"10 秒演示":"自由专注", 12, 16, width-24);
    colorText(title, HeroMuted);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
    timerText = text(card, "25:00", 4, locked?41:64, width-8, &qiye_watch);
    colorText(timerText, HeroInk);
    lv_obj_set_style_text_align(timerText, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_letter_space(timerText, -2, 0);
    progress = lv_bar_create(card);
    lv_obj_set_pos(progress, 16, locked?168:150);
    lv_obj_set_size(progress, width-32, 5);
    lv_obj_set_style_bg_color(progress, lv_color_hex(0x555555), 0);
    lv_obj_set_style_bg_color(progress, lv_color_hex(IndustrialOrange), LV_PART_INDICATOR);
    if (locked || finished) {
        pagePet=lv_image_create(card);
        lv_obj_set_pos(pagePet,locked?12:54,locked?81:40);
        lv_image_set_scale(pagePet,locked?150:232);
        pet_player::attach(pagePet,timerBasePose());
        if(finished) {
            hideWhen(timerText,true);
            hideWhen(progress,true);
            auto done=text(card,"专注完成",0,148,width,&qiye_label);
            lv_obj_set_style_text_align(done,LV_TEXT_ALIGN_CENTER,0);
            colorText(done,0xffad76);
            if (pet_player::layerActive(pet_player::Complete,millis())) pet_player::hop(true);
        }
    }
    if (!locked) {
        const char *labels[] = {"25 分钟", "5 分钟", "10 秒演示"};
        const uint32_t durations[] = {1500, 300, 10};
        for (int i = 0; i < 3; ++i) {
            auto choice = button(labels[i], 232 + i * 76, 58, i == 2 ? 80 : 74, 44, setDuration, durations[i]);
            lv_obj_set_style_text_font(lv_obj_get_child(choice, 0), &qiye_meta, 0);
            selectSegment(choice, timer.duration == durations[i] * 1000u && timerTaskId == 0);
        }
        timerHint = text(body, "", 232, 111, 232, &qiye_ui);
        colorText(timerHint, finished?signal:muted);
        mainAction = button("开始", 232, 144, 232, 48, timerAction, 0, true);
        lv_obj_set_style_text_font(lv_obj_get_child(mainAction,0),&qiye_label,0);
        lv_obj_align(lv_obj_get_child(mainAction,0),LV_ALIGN_CENTER,12,0);
        lv_obj_align(symbol(mainAction,finished?LV_SYMBOL_REFRESH:LV_SYMBOL_PLAY,saved.dark?signal:0xff9158),
                     LV_ALIGN_CENTER,finished?-44:-26,0);
        button("重置", 232, 202, 110, 44, resetTimer);
        button("近七天", 354, 202, 110, 44, navigate, WeekView);
    } else {
        timerHint=text(card,"",91,124,width-108);
        colorText(timerHint,0xffa16f);
        mainAction=button("暂停",308,58,156,90,timerAction,0,true);
        lv_obj_set_style_radius(mainAction,18,0);
        lv_obj_set_style_text_font(lv_obj_get_child(mainAction,0),&qiye_label,0);
        lv_obj_align(lv_obj_get_child(mainAction,0),LV_ALIGN_CENTER,13,0);
        lv_obj_align(symbol(mainAction,timer.state==qiye::TimerState::Running?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY,
                            saved.dark?signal:0xff9158),LV_ALIGN_CENTER,-26,0);
        auto reset=button("重置",234,7,96,44,resetTimer);
        styleButton(reset,ButtonTone::Ghost);
    }
    lv_obj_set_style_text_align(timerHint, LV_TEXT_ALIGN_CENTER, 0);
    if (locked) button("结束专注", 308, 157, 156, 89, [](lv_event_t *) {
        auto box = lv_msgbox_create(nullptr);
        lv_obj_set_style_text_font(box, &qiye_ui, 0);
        lv_msgbox_add_text(box, "确认结束专注？");
        for (int i = 0; i < 2; ++i) {
            auto action = lv_msgbox_add_footer_button(box, i ? "结束" : "取消");
            lv_obj_add_event_cb(action, [](lv_event_t *event) {
                lv_msgbox_close_async(static_cast<lv_obj_t *>(lv_event_get_user_data(event)));
            }, LV_EVENT_CLICKED, box);
            if (i) lv_obj_add_event_cb(action, finishFocus, LV_EVENT_CLICKED, nullptr);
        }
    });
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
static void dockIcon(lv_obj_t *item,int tab,uint32_t color);
static void agentNoteWidgets();
static void updateAgentNotes();
static void agentRestoreAnswer();
#include "AgentView.h"
static void syncAssistantPet(uint32_t now) {
    if (expressionDemo) return;
    using Phase = voice_audio::Phase;
    syncTimerPet(now);
    const auto audio = voice_audio::snapshot();
    if (!audio.canceled && audio.phase == Phase::Recording)
        pet_player::hold(pet_player::Voice, pet_player::Listening, now, 0);
    else if (!audio.canceled && audio.phase == Phase::Recognizing)
        pet_player::hold(pet_player::Voice, pet_player::Thinking, now, 0);
    else if (!audio.canceled && audio.phase == Phase::Playing)
        pet_player::hold(pet_player::Voice, pet_player::Speaking, now, 0);
    else
        pet_player::clearLayer(pet_player::Voice, now);
}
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
    }
    syncAssistantPet(millis());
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
        lv_obj_set_style_text_font(box, &qiye_ui, 0);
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
    button("返回", 366, 38, 98, 44, navigate, recordsReturn);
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
    styleButton(button("返回",368,6,96,44,navigate,recordsReturn),ButtonTone::Ghost);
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
static uint32_t calendarSelectedDate = 0;
static int calendarViewYear = 2026, calendarViewMonth = 12;
static int calendarFirstWeekday = 0, calendarMonthDays = 30;
static bool calendarSynced = false;
static bool calendarSwiped = false;
static lv_point_t calendarPressPoint = {};
static int32_t calendarListScroll = 0;
static lv_obj_t *calendarGrid = nullptr;
static lv_obj_t *calendarList = nullptr;
static lv_obj_t *calendarMonthLabel = nullptr;
static lv_obj_t *calendarWarning = nullptr;
static lv_obj_t *calendarDetailDate = nullptr;
static lv_obj_t *calendarDetailWeekday = nullptr;
static lv_obj_t *calendarDetailCount = nullptr;
static lv_obj_t *calendarAddButton = nullptr;
static lv_obj_t *calendarEmptyText = nullptr;
static uint32_t calendarTodayKey = 0;
static const char *const calendarWeekdays[] = {"日", "一", "二", "三", "四", "五", "六"};
static void noteSparkle(lv_layer_t *layer, float cx, float cy, float radius, uint32_t color);

static int calendarDaysInMonth(int y, int m) {
    static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int limit = days[constrain(m, 1, 12) - 1];
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) limit = 29;
    return limit;
}
static uint32_t calendarDateKey(int y, int m, int d) {
    return uint32_t(y * 10000 + m * 100 + d);
}
static int calendarWeekday(int y, int m, int d) {
    tm t{};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = 12; t.tm_isdst = -1;
    mktime(&t);
    return t.tm_wday;
}
static void calendarResolveView() {
    tm now{};
    calendarSynced = clockNow(now);
    int baseY = 2026, baseM = 11;
    if (calendarSynced) { baseY = now.tm_year + 1900; baseM = now.tm_mon + 1; }
    tm first{};
    first.tm_year = baseY - 1900;
    first.tm_mon = (baseM - 1) + monthOffset;
    first.tm_mday = 1; first.tm_hour = 12; first.tm_isdst = -1;
    mktime(&first);
    calendarViewYear = first.tm_year + 1900;
    calendarViewMonth = first.tm_mon + 1;
    calendarFirstWeekday = first.tm_wday;
    calendarMonthDays = calendarDaysInMonth(calendarViewYear, calendarViewMonth);
}
static void calendarShiftMonth(int delta) {
    monthOffset = constrain(monthOffset + delta, -120, 120);
    calendarResolveView();
    if (calendarSelectedDate) {
        int day = static_cast<int>(calendarSelectedDate % 100);
        if (day > calendarMonthDays) day = calendarMonthDays;
        calendarSelectedDate = calendarDateKey(calendarViewYear, calendarViewMonth, day);
    }
    calendarListScroll = 0;
    render();
}
static void calendarPrevMonth(lv_event_t *) { calendarShiftMonth(-1); }
static void calendarNextMonth(lv_event_t *) { calendarShiftMonth(1); }
static void calendarGoToday(lv_event_t *) {
    monthOffset = 0;
    tm now{};
    calendarSelectedDate = clockNow(now) ? calendarDateKey(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday) : 0;
    calendarListScroll = 0;
    render();
}
static void calendarPress(lv_event_t *) {
    calendarSwiped = false;
    lv_indev_t *indev = lv_indev_active();
    if (indev) lv_indev_get_point(indev, &calendarPressPoint);
}
static void calendarRelease(lv_event_t *) {
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t point{};
    lv_indev_get_point(indev, &point);
    const int dx = int(point.x) - int(calendarPressPoint.x);
    const int dy = int(point.y) - int(calendarPressPoint.y);
    if (abs(dx) >= 36 && abs(dx) > abs(dy)) {
        calendarSwiped = true;
        calendarShiftMonth(dx < 0 ? 1 : -1);
    }
}
static void calendarPressLost(lv_event_t *) { calendarSwiped = false; }
static void calendarClick(lv_event_t *) {
    if (calendarSwiped) { calendarSwiped = false; return; }
    if (!calendarGrid) return;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t point{};
    lv_indev_get_point(indev, &point);
    lv_area_t area{};
    lv_obj_get_coords(calendarGrid, &area);
    if (point.x < area.x1 || point.x > area.x2 || point.y < area.y1 || point.y > area.y2) return;
    const int col = (point.x - area.x1) / 40;
    const int row = (point.y - area.y1) / 28;
    if (col < 0 || col >= 7 || row < 0 || row >= 6) return;
    const int day = row * 7 + col - calendarFirstWeekday + 1;
    if (day < 1 || day > calendarMonthDays) return;
    const uint32_t date = calendarDateKey(calendarViewYear, calendarViewMonth, day);
    if (date == calendarSelectedDate) return;
    calendarSelectedDate = date;
    calendarListScroll = 0;
    render();
}
static void calendarFormatReminder(const qiye::Task &task, char *buffer, size_t size) {
    buffer[0] = '\0';
    if (!task.reminderAt) return;
    const time_t value = static_cast<time_t>(task.reminderAt);
    tm local{};
    if (!localtime_r(&value, &local)) return;
    const uint32_t day = calendarDateKey(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    if (day == task.date) snprintf(buffer, size, "%02d:%02d 提醒", local.tm_hour, local.tm_min);
    else snprintf(buffer, size, "%d/%d %02d:%02d", local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min);
}
static void moveCalendarTo(uint32_t day) {
    tm now{};
    if(!clockNow(now)) return;
    calendarSelectedDate=day;
    monthOffset=(int(day/10000)-now.tm_year-1900)*12 + int(day/100%100)-now.tm_mon-1;
    calendarListScroll=0;
}
static void openCalendarAdd(lv_event_t *) {
    if (!calendarSynced || !calendarSelectedDate || tasks.count >= 8 ||
        !board_clock::validEpoch(time(nullptr))) return;
    openEditor(0,calendarSelectedDate);
}
static void calendarToggleTask(lv_event_t *event) {
    const int index = tasks.find(eventValue(event));
    if (index < 0) return;
    if (calendarList) calendarListScroll = lv_obj_get_scroll_y(calendarList);
    qiye::TaskBook candidate = tasks;
    const bool wasDone = candidate.items[index].done != 0;
    candidate.items[index].done = !wasDone;
    if (candidate.items[index].done) candidate.setReminder(candidate.items[index].id, 0);
    if (!saveTasks(candidate)) return;
    render();
}
static void calendarDrawGrid(lv_event_t *event) {
    auto layer = lv_event_get_layer(event);
    auto target = static_cast<lv_obj_t *>(lv_event_get_target(event));
    lv_area_t area{};
    lv_obj_get_coords(target, &area);
    for (int day = 1; day <= calendarMonthDays; ++day) {
        const int index = calendarFirstWeekday + day - 1;
        const int col = index % 7, row = index / 7;
        const uint32_t date = calendarDateKey(calendarViewYear, calendarViewMonth, day);
        const bool selected = date == calendarSelectedDate;
        const bool today = date == calendarTodayKey;
        const int x = area.x1 + col * 40, y = area.y1 + row * 28;
        lv_area_t cell = {x, y, x + 39, y + 27};
        if (selected) {
            lv_draw_rect_dsc_t dsc;
            lv_draw_rect_dsc_init(&dsc);
            dsc.radius = 8;
            dsc.bg_color = lv_color_hex(hero);
            dsc.bg_opa = LV_OPA_COVER;
            lv_draw_rect(layer, &dsc, &cell);
        } else if (today) {
            lv_draw_rect_dsc_t dsc;
            lv_draw_rect_dsc_init(&dsc);
            dsc.radius = 8;
            dsc.bg_opa = LV_OPA_TRANSP;
            dsc.border_width = 1;
            dsc.border_color = lv_color_hex(signal);
            dsc.border_opa = LV_OPA_COVER;
            lv_draw_rect(layer, &dsc, &cell);
        }
        char number[4];
        snprintf(number, sizeof(number), "%d", day);
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.font = &qiye_meta;
        label.align = LV_TEXT_ALIGN_CENTER;
        label.color = lv_color_hex(selected ? 0xffffff : today ? signal
            : (col == 0 || col == 6) ? (saved.dark ? 0x9a978e : 0xa5a096) : ink);
        label.text = number;
        const int textY = y + (28 - 17) / 2;
        lv_area_t textArea = {x, textY, x + 39, textY + 16};
        lv_draw_label(layer, &label, &textArea);
        // Task dots stay as they are; a note on the same day adds a star.
        if (qiye::note_store::hasDay(date))
            noteSparkle(layer, float(x + 33), float(y + 6), 4, selected ? 0xff9b63 : signal);
    }
}
#include "NotesView.h"
#include "DailyView.h"
#include "RoomView.h"
static void calendarPage() {
    calendarGrid = calendarList = calendarMonthLabel = calendarWarning = nullptr;
    calendarDetailDate = calendarDetailWeekday = calendarDetailCount = nullptr;
    calendarAddButton = calendarEmptyText = nullptr;
    tm now{};
    if (clockNow(now) && !calendarSelectedDate) {
        calendarSelectedDate = calendarDateKey(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
        monthOffset = 0;
    }
    calendarResolveView();

    // 顶栏：视觉高度 52，按钮 32 高，触摸热区向外扩 4px 且互不重叠。
    panel(body, 16, 14, 6, 24, IndustrialOrange, 3);
    auto title = text(body, "月历", 30, 13, 58, &qiye_label);
    colorText(title, ink);
    calendarMonthLabel = text(body, "", 92, 16, 124, &qiye_ui);
    char monthText[32];
    snprintf(monthText, sizeof(monthText), "%d 年 %d 月", calendarViewYear, calendarViewMonth);
    lv_label_set_text(calendarMonthLabel, monthText);
    colorText(calendarMonthLabel, ink);
    calendarWarning = text(body, "设备时间未同步", 220, 18, 106, &qiye_meta);
    lv_obj_set_style_text_align(calendarWarning, LV_TEXT_ALIGN_RIGHT, 0);
    colorText(calendarWarning, signal);
    hideWhen(calendarWarning, calendarSynced);
    auto topButton = [&](int x, int width, const char *caption, lv_event_cb_t callback, bool arrow) {
        auto key = button("", x, 10, width, 32, callback, 0);
        styleButton(key, ButtonTone::Secondary);
        lv_obj_set_style_bg_color(key, lv_color_hex(surface), 0);
        lv_obj_set_style_bg_opa(key, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(key, 0, 0);
        lv_obj_set_style_radius(key, 11, 0);
        lv_obj_set_style_shadow_width(key, 0, 0);
        lv_obj_set_style_bg_color(key, lv_color_hex(saved.dark ? 0x464646 : 0xe7e3db), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(key, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_text_font(key, arrow ? LV_FONT_DEFAULT : &qiye_meta, 0);
        auto label = lv_obj_get_child(key, 0);
        lv_label_set_text(label, caption);
        lv_obj_set_style_text_font(label, arrow ? LV_FONT_DEFAULT : &qiye_meta, 0);
        colorText(label, saved.dark ? ink : 0x55524B);
        lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
        lv_obj_set_ext_click_area(key, 4);
        return key;
    };
    auto prevButton = topButton(338, 32, LV_SYMBOL_LEFT, calendarPrevMonth, true);
    auto todayButton = topButton(380, 46, "今天", calendarGoToday, false);
    auto nextButton = topButton(436, 32, LV_SYMBOL_RIGHT, calendarNextMonth, true);
    (void)prevButton; (void)todayButton; (void)nextButton;

    // 月历区域 x12 y55 282×194。
    auto calCard = panel(body, 12, 55, 282, 194, paper, 16, true);
    lv_obj_add_flag(calCard, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(calCard, calendarPress, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(calCard, calendarRelease, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(calCard, calendarPressLost, LV_EVENT_PRESS_LOST, nullptr);
    lv_obj_add_event_cb(calCard, calendarClick, LV_EVENT_CLICKED, nullptr);
    for (int i = 0; i < 7; ++i) {
        auto weekday = text(calCard, calendarWeekdays[i], i * 40, 2, 40, &qiye_meta);
        lv_obj_set_style_text_align(weekday, LV_TEXT_ALIGN_CENTER, 0);
        colorText(weekday, (i == 0 || i == 6) ? (saved.dark ? 0x9a978e : 0xb0aba1) : muted);
    }
    calendarGrid = panel(calCard, 0, 22, 280, 168, 0, 0);
    lv_obj_set_style_bg_opa(calendarGrid, LV_OPA_TRANSP, 0);
    calendarTodayKey = clockNow(now)
        ? calendarDateKey(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday) : 0;
    lv_obj_add_event_cb(calendarGrid, calendarDrawGrid, LV_EVENT_DRAW_MAIN, nullptr);

    // 右侧详情卡 x304 y55 164×194。
    auto detail = panel(body, 304, 55, 164, 194, paper, 16, true);
    int selectedY = 0, selectedM = 0, selectedD = 0;
    const bool hasSelection = calendarSelectedDate != 0;
    int matchIndices[8]; int matches = 0, pending = 0;
    if (hasSelection) {
        selectedY = static_cast<int>(calendarSelectedDate / 10000);
        selectedM = static_cast<int>(calendarSelectedDate / 100 % 100);
        selectedD = static_cast<int>(calendarSelectedDate % 100);
        for (uint32_t i = 0; i < tasks.count; ++i) {
            if (tasks.items[i].date != calendarSelectedDate) continue;
            matchIndices[matches++] = static_cast<int>(i);
            if (!tasks.items[i].done) ++pending;
        }
    }
    char dateText[28];
    if (hasSelection) snprintf(dateText, sizeof(dateText), "%d 月 %d 日", selectedM, selectedD);
    else strcpy(dateText, "设备时间未同步");
    calendarDetailDate = text(detail, dateText, 12, 8, hasSelection ? 102 : 138,
                               hasSelection ? &qiye_label : &qiye_ui);
    lv_label_set_long_mode(calendarDetailDate, LV_LABEL_LONG_CLIP);
    colorText(calendarDetailDate, ink);
    calendarDetailWeekday = text(detail, "", 118, 14, 32, &qiye_meta);
    lv_obj_set_style_text_align(calendarDetailWeekday, LV_TEXT_ALIGN_RIGHT, 0);
    colorText(calendarDetailWeekday, muted);
    if (hasSelection) {
        char weekText[8];
        snprintf(weekText, sizeof(weekText), "周%s", calendarWeekdays[calendarWeekday(selectedY, selectedM, selectedD)]);
        lv_label_set_text(calendarDetailWeekday, weekText);
    } else hideWhen(calendarDetailWeekday, true);
    calendarDetailCount = text(detail, "", 12, 36, 138, &qiye_meta);
    colorText(calendarDetailCount, pending ? signal : muted);
    if (hasSelection) {
        char countText[24];
        snprintf(countText, sizeof(countText), "待办 %d 项", pending);
        lv_label_set_text(calendarDetailCount, countText);
    } else hideWhen(calendarDetailCount, true);

    calendarList = panel(detail, 10, 56, 142, 92, 0, 0);
    lv_obj_set_style_bg_opa(calendarList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(calendarList, 0, 0);
    lv_obj_set_style_pad_right(calendarList, 4, 0);
    lv_obj_set_style_border_width(calendarList, 0, 0);
    lv_obj_add_flag(calendarList, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(calendarList, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(calendarList, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(calendarList, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(calendarList, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(calendarList, lv_color_hex(saved.dark ? 0x666666 : 0xdcd8cf), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(calendarList, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(calendarList, 2, LV_PART_SCROLLBAR);
    if (!hasSelection) {
        lv_obj_remove_flag(calendarList, LV_OBJ_FLAG_SCROLLABLE);
        auto message = text(calendarList, "请先在设置里校时", 0, 34, 138, &qiye_meta);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
        colorText(message, muted);
    } else if (!matches && !qiye::note_store::hasDay(calendarSelectedDate)) {
        lv_obj_remove_flag(calendarList, LV_OBJ_FLAG_SCROLLABLE);
        pagePet = lv_image_create(detail);
        pet_player::attach(pagePet, pet_player::Idle);
        lv_image_set_scale(pagePet, 116);
        lv_obj_set_pos(pagePet, 31, 35);
        calendarEmptyText = text(calendarList, "这一天还很空闲", 0, 59, 138, &qiye_meta);
        lv_obj_set_style_text_align(calendarEmptyText, LV_TEXT_ALIGN_CENTER, 0);
        colorText(calendarEmptyText, muted);
    } else {
        int y = 0;
        for (int m = 0; m < matches; ++m) {
            const auto &task = tasks.items[matchIndices[m]];
            char meta[28];
            calendarFormatReminder(task, meta, sizeof(meta));
            const bool hasMeta = meta[0] != '\0';
            const int rowHeight = hasMeta ? 46 : 30;
            if (y) panel(calendarList, 0, y, 138, 1, line, 0);
            const int top = y ? y + 1 : y;
            auto row = panel(calendarList, 0, top, 138, rowHeight, 0, 0);
            lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
            lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_set_style_bg_opa(row, LV_OPA_10, LV_STATE_PRESSED);
            lv_obj_set_style_bg_color(row, lv_color_hex(surface), LV_STATE_PRESSED);
            lv_obj_add_event_cb(row, editTask, LV_EVENT_CLICKED,
                                reinterpret_cast<void *>(task.id));
            auto check = lv_button_create(row);
            lv_obj_remove_style_all(check);
            lv_obj_set_pos(check, 6, (rowHeight - 18) / 2);
            lv_obj_set_size(check, 18, 18);
            lv_obj_set_ext_click_area(check, 6);
            lv_obj_set_style_radius(check, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(check, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(check, lv_color_hex(task.done
                ? (saved.dark ? 0x8e8b84 : 0xb8b4ac) : paper), 0);
            if (!task.done) {
                lv_obj_set_style_border_width(check, 2, 0);
                lv_obj_set_style_border_color(check, lv_color_hex(saved.dark ? 0x777777 : 0xb9b5ac), 0);
            }
            if (task.done) symbol(check, LV_SYMBOL_OK, 0xffffff);
            lv_obj_add_event_cb(check, calendarToggleTask, LV_EVENT_CLICKED,
                                reinterpret_cast<void *>(task.id));
            auto taskTitle = text(row, task.title, 30, 4, 98, &qiye_ui);
            lv_label_set_long_mode(taskTitle, LV_LABEL_LONG_DOT);
            lv_obj_set_height(taskTitle, 22);
            if (task.done) {
                lv_obj_set_style_text_decor(taskTitle, LV_TEXT_DECOR_STRIKETHROUGH, 0);
                colorText(taskTitle, muted);
            } else colorText(taskTitle, ink);
            if (hasMeta) {
                auto metaLabel = text(row, meta, 30, 26, 98, &qiye_meta);
                lv_label_set_long_mode(metaLabel, LV_LABEL_LONG_DOT);
                lv_obj_set_height(metaLabel, 17);
                colorText(metaLabel, signal);
            }
            y = top + rowHeight;
        }
        for (unsigned i=0;i<qiye::note_store::count();++i) {
            const auto &note=qiye::note_store::at(i);
            if (note.day!=calendarSelectedDate) continue;
            auto row=panel(calendarList,0,y,138,36,surface,8);
            lv_obj_add_flag(row,LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(row,[](lv_event_t *event){
                noteSelectedId=eventValue(event);
                noteOpen(Calendar);
            },LV_EVENT_CLICKED,reinterpret_cast<void *>(uintptr_t(note.id)));
            noteIconButton(row,6,10,16,0,signal);
            auto label=singleLine(row,note.title,27,9,108);
            lv_obj_set_style_text_font(label,&qiye_caption,0);
            y+=38;
        }
        lv_obj_update_layout(calendarList);
        if (calendarListScroll > 0)
            lv_obj_scroll_to_y(calendarList, calendarListScroll, LV_ANIM_OFF);
    }

    const bool canAdd = calendarSynced && hasSelection && tasks.count < 8;
    calendarAddButton = button(tasks.count >= 8 ? "任务已满" : "+ 添加任务",
                               316, 208, 140, 32, openCalendarAdd, 0, true);
    lv_obj_set_style_radius(calendarAddButton, 11, 0);
    lv_obj_set_style_border_width(calendarAddButton, 0, 0);
    lv_obj_set_style_shadow_width(calendarAddButton, 0, 0);
    lv_obj_set_ext_click_area(calendarAddButton, 4);
    lv_obj_set_style_text_font(lv_obj_get_child(calendarAddButton, 0), &qiye_ui, 0);
    if (!canAdd) lv_obj_add_state(calendarAddButton, LV_STATE_DISABLED);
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
    const unsigned states = pet_player::availableStates();
    const bool ready = pet_player::mounted && states && pet_player::buffer;
    text(body,"设置",16,16,62,&qiye_label);
    if (ready) {
        panel(body,83,22,7,7,saved.dark?0x6fc79a:0x3f9d6b,LV_RADIUS_CIRCLE);
        auto sd=text(body,"资源就绪",95,17,110,&qiye_caption);
        colorText(sd,muted);
    } else {
        const char *fault = !pet_player::mounted ? "SD 未挂载" :
                            !states ? "SD 无可用帧" : "SD 内存不足";
        auto sd=text(body,fault,83,18,135,&qiye_caption);
        colorText(sd,signal);
    }
    lv_obj_set_pos(notice,219,19);
    lv_obj_set_width(notice,135);
    lv_obj_set_style_text_align(notice,LV_TEXT_ALIGN_RIGHT,0);
    auto back=button("助手",370,6,94,44,navigate,AgentPage);
    lv_obj_set_style_border_width(back,0,0);
    lv_obj_align(lv_obj_get_child(back,0),LV_ALIGN_CENTER,10,0);
    lv_obj_align(symbol(back,LV_SYMBOL_LEFT,ink),LV_ALIGN_LEFT_MID,13,0);

    auto light=panel(body,16,56,204,88,hero,18);
    lineIcon(light,16,15,LineIcon::Sun,0xff965f);
    colorText(text(light,"屏幕亮度",40,14,90,&qiye_ui),HeroInk);
    char brightness[48];
    snprintf(brightness, sizeof(brightness), "%lu%%", (unsigned long)saved.brightness);
    brightnessText = text(light,brightness,112,13,76,&qiye_label);
    lv_obj_set_style_text_align(brightnessText,LV_TEXT_ALIGN_RIGHT,0);
    colorText(brightnessText,0xff965f);
    auto slider = lv_slider_create(light);
    lv_obj_set_pos(slider,20,56);
    lv_obj_set_size(slider,164,8);
    lv_obj_set_ext_click_area(slider,15);
    lv_slider_set_range(slider, 15, 100);
    lv_slider_set_value(slider, saved.brightness, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(slider,lv_color_hex(0x555550),0);
    lv_obj_set_style_bg_color(slider,lv_color_hex(0xff8745),LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider,lv_color_hex(HeroInk),LV_PART_KNOB);
    lv_obj_set_style_pad_all(slider,5,LV_PART_KNOB);
    lv_obj_set_style_radius(slider,LV_RADIUS_CIRCLE,LV_PART_KNOB);
    lv_obj_set_style_shadow_width(slider,0,LV_PART_KNOB);
    lv_obj_add_event_cb(slider, brightnessChanged, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(slider, brightnessChanged, LV_EVENT_RELEASED, nullptr);

    auto toggle=button("深色模式",16,151,204,46,setTheme);
    lv_obj_set_style_bg_color(toggle,lv_color_hex(paper),0);
    lv_obj_set_style_border_width(toggle,0,0);
    lv_obj_set_style_radius(toggle,16,0);
    lv_obj_set_width(lv_obj_get_child(toggle,0),128);
    lv_obj_set_style_text_align(lv_obj_get_child(toggle,0),LV_TEXT_ALIGN_LEFT,0);
    lv_obj_align(lv_obj_get_child(toggle,0),LV_ALIGN_LEFT_MID,40,0);
    lineIcon(toggle,14,14,LineIcon::Moon,ink);
    auto track=panel(toggle,146,11,44,24,saved.dark?IndustrialOrange:0xc9c8c2,12);
    panel(track,saved.dark?23:3,3,18,18,HeroInk,9);

    auto touch=button("触摸检查",16,204,204,46,navigate,TouchCheck);
    lv_obj_set_style_border_width(touch,0,0);
    lv_obj_set_style_radius(touch,16,0);
    lv_obj_set_style_bg_color(touch,lv_color_hex(paper),0);
    lv_obj_set_width(lv_obj_get_child(touch,0),128);
    lv_obj_set_style_text_align(lv_obj_get_child(touch,0),LV_TEXT_ALIGN_LEFT,0);
    lv_obj_align(lv_obj_get_child(touch,0),LV_ALIGN_LEFT_MID,40,0);
    lineIcon(touch,14,14,LineIcon::Touch,ink);
    lv_obj_align(symbol(touch,LV_SYMBOL_RIGHT,saved.dark?0x777777:0xb5b1a8),LV_ALIGN_RIGHT_MID,-12,0);

    panel(body,232,56,232,194,paper,16);
    auto row=[&](int i,LineIcon icon,const char *name,const char *value,
                 uint32_t valueColor,lv_event_cb_t cb,intptr_t dest) {
        const int y=57+i*48;
        if(i) panel(body,274,y,174,1,line,0);
        auto key=button("",234,y,228,48,cb,dest);
        styleButton(key,ButtonTone::Ghost);
        lineIcon(key,12,15,icon,ink);
        text(key,name,40,13,94);
        auto meta=text(key,value,134,14,58,&qiye_caption);
        lv_obj_set_style_text_align(meta,LV_TEXT_ALIGN_RIGHT,0);
        colorText(meta,valueColor);
        lv_obj_align(symbol(key,LV_SYMBOL_RIGHT,saved.dark?0x777777:0xb5b1a8),LV_ALIGN_RIGHT_MID,-12,0);
        return key;
    };
    tm local{};
    char timeValue[24]="未校时";
    if(clockNow(local)) strftime(timeValue,sizeof(timeValue),"%m/%d",&local);
    row(0,LineIcon::Calendar,"日期与时间",timeValue,muted,openClockSettings,0);
    const bool wifiConnected = WiFi.status()==WL_CONNECTED;
    const bool wifiAbnormal = !wifiConnected && station.ssid[0] &&
                              millis()-stationConnectStarted >= 15000;
    const char *wifiText = wifiConnected ? "已连接" : wifiAbnormal ? "异常" : "未连接";
    const uint32_t wifiColor = wifiConnected ? (saved.dark?0x8fc7aa:0x5f8f75)
                                           : wifiAbnormal ? signal : muted;
    row(1,LineIcon::Wifi,"无线网络",wifiText,wifiColor,scanNetwork,0);
    row(2,LineIcon::Phone,"手机管理页","",muted,navigate,Connect);
    char volume[12];
    snprintf(volume,sizeof(volume),"%u%%",voice_audio::volume());
    row(3,LineIcon::Speaker,"音量和试音",volume,muted,navigate,AudioSettings);
}
static void audioSettingsPage() {
    text(body, "音量和试音", 20, 57, 200, &qiye_ui);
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
        lv_obj_set_style_text_font(item, &qiye_ui, 0);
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

static void dockIcon(lv_obj_t *item,int tab,uint32_t color) {
    // 20 px stroke icons. LVGL keeps the point arrays for the life of each line.
    static const lv_point_precise_t house[]={{1,9},{10,1},{19,9},{17,8},{17,18},{12,18},{12,12},{8,12},{8,18},{3,18},{3,8}};
    static const lv_point_precise_t mic[]={{4,9},{4,11},{6,14},{9,15},{11,15},{14,14},{16,11},{16,9}};
    int x=tab==2?14:21;
    auto stroke=[&](const lv_point_precise_t *pts,int count){
        auto l=lv_line_create(item);
        lv_line_set_points(l,pts,count);
        lv_obj_set_pos(l,x,13);
        lv_obj_set_style_line_width(l,2,0);
        lv_obj_set_style_line_color(l,lv_color_hex(color),0);
        lv_obj_set_style_line_rounded(l,true,0);
    };
    auto outline=[&](int dx,int y,int w,int h,int r){
        auto box=panel(item,x+dx,13+y,w,h,color,r);
        lv_obj_set_style_bg_opa(box,LV_OPA_TRANSP,0);
        lv_obj_set_style_border_width(box,2,0);
        lv_obj_set_style_border_color(box,lv_color_hex(color),0);
    };
    if(tab==0) stroke(house,10);
    if(tab==1) for(int y:{16,22,28}){
        panel(item,x,y,3,3,color,1);
        panel(item,x+6,y,13,2,color,1);
    }
    if(tab==2) outline(0,2,20,14,3);
    if(tab==3){outline(6,0,8,13,4);stroke(mic,8);}
    if(tab>=2){
        panel(item,x+9,28,2,4,color,1);
        panel(item,x+5,32,10,2,color,1);
    }
}
static void render() {
    noteToastLabel=nullptr; noteToastUntil=0;
    const bool noteTrip = page == Notes || page == NoteDay || page == NoteDelete || page == NoteEdit ||
                          page == Editor || page == AgentPage;
    if (!noteTrip) keepAnswer = false;
    if (!keepAnswer && (voice_bridge::id || agentListening || agentContext)) agentClear("exit");
    bg = saved.dark ? 0x1b1b1b : 0xf7f7f5;
    paper = saved.dark ? 0x292929 : 0xffffff;
    ink = saved.dark ? 0xf5f5f5 : 0x24231f;
    muted = saved.dark ? 0xcacaca : 0x77746d;
    surface = saved.dark ? 0x393939 : 0xf1efe9;
    line = saved.dark ? 0x505050 : 0xeae7e0;
    accent = saved.dark ? 0xefefef : 0x242522;
    onAccent = saved.dark ? 0x181818 : 0xffffff;
    signal = saved.dark ? 0xffb389 : 0xe85d04;
    hero = saved.dark ? 0x111111 : 0x242522;
    const bool companionPage=page==Brief || page==PetDiary || page==PetDay || page==PetProfile || page==PetRoom || page==PcEvents;
    if (!saved.dark && (page==AgentPage || page==Focus || page==Tasks || page==Workbench ||
                        page==Settings || page==Toolbox || page==ToolPlay || companionPage)) {
        bg=0xf7f7f5; surface=0xf1efe9; ink=0x24231f; accent=0x242522;
        signal=0xe85d04; muted=0x77746d; line=0xeae7e0;
        if (page==AgentPage) bg=0xfffcf4;
    }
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
    timeText = timerText = timerHint = mainAction = progress = homeColon = nullptr;
    dateText = brightnessText = clockShortcut = homeFocusTime = nullptr;
    pcDot = nullptr;
    const auto audioState=voice_audio::snapshot();
    if(audioState.phase==voice_audio::Phase::Recording ||
        (audioState.phase==voice_audio::Phase::Playing && !audioState.reminderPlaying) ||
        audioState.phase==voice_audio::Phase::Recognizing) voice_audio::cancel();
    voiceTitle=voiceHint=voiceLevel=recordButton=replayButton=stopButton=nullptr;
    cancelTaskAnim();
    flip_clock::detach();
    if(calendarList && page!=Calendar) calendarListScroll=lv_obj_get_scroll_y(calendarList);
    calendarGrid = calendarList = calendarMonthLabel = calendarWarning = nullptr;
    calendarDetailDate = calendarDetailWeekday = calendarDetailCount = nullptr;
    calendarAddButton = calendarEmptyText = nullptr;
    wbIconBase=wbIconArt=wbMeetingPill=nullptr;
    pet_player::clearScene();
    pet_player::detach();pagePet=nullptr;
    body = lv_screen_active();
    lv_obj_clean(body);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(body, lv_color_hex(bg), 0);
    lv_obj_set_style_text_font(body, &qiye_ui, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    const bool fullScreen = page == Editor || page == NetworkPassword || page == ClockSettings || page == TouchCheck ||
                            page == Fortune || page == Toolbox || page == ToolPlay || page == WeekView ||
                            page == PcEvents || page == PetDiary || page == PetProfile || page == PetRoom || page == Album || page == Brief || page == Facts ||
                            page == WeatherDetails || page == PetDay || page == AgentPage ||
                            page == Notes || page == NoteDay || page == NoteDelete || page == NoteEdit;
    notice = text(body, "", 236, 10, 228, &qiye_meta);
    if (fullScreen || page == Home || page == Tasks || page == Focus || page == Assistant || page == Workbench || page == Calendar) {
        lv_obj_add_flag(notice, LV_OBJ_FLAG_HIDDEN);
    } else {
        if(page!=Settings) text(body, "栖页", 16, 10, 80);
        lv_obj_set_style_text_align(notice, LV_TEXT_ALIGN_RIGHT, 0);
        colorText(notice, muted);
    }
    switch (page) {
        case Home: homePage(); break;
        case Tasks: tasksPage(); break;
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
        case Notes: notesPage(); break;
        case NoteDay: notePickerPage(); break;
        case NoteDelete: noteDeletePage(); break;
        case NoteEdit: noteEditPage(); break;
        case Workbench: workbenchPage(); break;
        case PcEvents: pcEventsPage(); break;
        case PetDiary: petDiaryPage(); break;
        case PetDay: petDayPage(); break;
        case PetProfile: petProfilePage(); break;
        case PetRoom: petRoomPage(); break;
        case Album: albumPage(); break;
        case Brief: briefPage(); break;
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
    const Page destinations[] = {Home, Tasks, Workbench, Assistant};
    const Page tab = page == Workbench ? Workbench : page == Home || page == Calendar ? Home :
                     page == Tasks || page == Focus || page == History || page == DeleteConfirm ? Tasks : Assistant;
    for (int i = 0; i < 4; ++i) {
        const bool selected = tab == destinations[i];
        auto item = button(labels[i], 10 + i * 116, TabsTop + 6, 112, 46, navigate, destinations[i]);
        const bool assistant = i==3 && !selected;
        styleButton(item, assistant ? ButtonTone::Primary : selected ? ButtonTone::SelectedTab : ButtonTone::Ghost);
        auto label = lv_obj_get_child(item, 0);
        if (selected || assistant) lv_obj_set_style_text_font(label,&qiye_label,0);
        lv_obj_set_width(label, 66);
        lv_obj_align(label, LV_ALIGN_CENTER, 12, 0);
        colorText(label, assistant ? onAccent : selected ? ink : muted);
        dockIcon(item,i,selected || assistant ? IndustrialOrange : muted);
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
    if (page == Home || page == Tasks) render();
}
static void dismissReminder(lv_event_t *event) {
    const auto action=eventValue(event);
    if (action==2) {
        auto candidate=tasks;
        const time_t now=time(nullptr);
        if (!board_clock::validEpoch(now)) {
            lv_label_set_text(reminderNotice,"请先校时"); return;
        }
        unsigned changed=0;
        for (unsigned i=0;i<unacknowledgedReminders;++i) {
            const int index=candidate.find(alertTasks[i].id);
            if (index<0) continue;
            auto &t=candidate.items[index];
            if (t.done || !t.reminderFired || t.reminderAt!=alertTasks[i].at) continue;
            t.reminderAt=now+600;
            t.reminderFired=false;
            ++changed;
        }
        if (changed && !saveTasks(candidate)) {
            lv_label_set_text(reminderNotice,"保存失败，请重试"); return;
        }
    }
    lv_msgbox_close_async(reminderOverlay);
    reminderOverlay = nullptr;
    reminderChimePending = false;
    unacknowledgedReminders = 0;
    if (voice_audio::snapshot().reminderPlaying) voice_audio::cancel();
    if (action==1) {
        showCompleted = false;
        page = Tasks;
        render();
    } else if (action==2 && !pageHasDraft()) render();
}
static void showReminder(const qiye::Task &task) {
    if (!reminderOverlay) {
        reminderOverlay = lv_msgbox_create(nullptr);
        lv_obj_set_width(reminderOverlay, 436);
        lv_obj_set_style_bg_color(reminderOverlay, lv_color_hex(paper), 0);
        lv_obj_set_style_text_font(reminderOverlay, &qiye_ui, 0);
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
        auto later = lv_msgbox_add_footer_button(reminderOverlay, "10 分钟后");
        styleButton(later, ButtonTone::Secondary);
        colorText(lv_obj_get_child(later, 0), ink);
        lv_obj_add_event_cb(later, dismissReminder, LV_EVENT_CLICKED, reinterpret_cast<void *>(2));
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
    unsigned due = 0, mask = 0;
    for (uint32_t i = 0; i < candidate.count; ++i) {
        auto &task = candidate.items[i];
        if (!task.reminderDue(static_cast<uint64_t>(now))) continue;
        task.reminderFired = true;
        latest = i;
        mask |= 1u << i;
        ++due;
    }
    // Keep the press target accessible until the user releases the microphone.
    reminderDuringSpeech = due && (page == Assistant || page == AgentPage) &&
                           voice_audio::snapshot().phase == voice_audio::Phase::Recording;
    if (reminderDuringSpeech) return;
    if (due && saveTasks(candidate)) {
        if (page == Home || page == Tasks) render();
        // Keep only still-current alerts if tasks were edited while the dialog was open.
        unsigned count=0;
        for (unsigned i=0;i<unacknowledgedReminders;++i) {
            const int k=tasks.find(alertTasks[i].id);
            if (k>=0 && !(mask & (1u<<k)) && tasks.items[k].reminderFired &&
                tasks.items[k].reminderAt==alertTasks[i].at && !tasks.items[k].done)
                alertTasks[count++]=alertTasks[i];
        }
        for (unsigned i=0;i<tasks.count;++i) if (mask & (1u<<i))
            alertTasks[count++]={tasks.items[i].id,tasks.items[i].reminderAt};
        unacknowledgedReminders=count;
        showReminder(tasks.items[latest]);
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
    updateNotes();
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
            pet_player::hold(pet_player::Base, demo[step], millis(), 0);
        }
    }
    if (page!=Home || !sleeping) pet_player::tick(millis());
    if (page==PetRoom && !reminderOverlay) room_view::tick();
    if (page == Fortune) updateFortune(millis());
    if (page == ToolPlay) updateTool(millis());
    if (page == Album) updateAlbum(millis());
    if (page==Brief && !reminderOverlay && time(nullptr)/60!=briefMinute) render();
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
        else if (*p == '\n') result += "\\n";
        else if (*p == '\r') result += "\\r";
        else if (*p == '\t') result += "\\t";
        else if (*p < 32) result += ' ';
        else result += (char)*p;
    }
    return result + "\"";
}
// Called from the same poll loop as the touch UI. Keep only one note in RAM.
static void setupNotesWeb() {
    namespace ns=qiye::note_store;
    server.on("/notes", HTTP_GET, [] { server.send_P(200,"text/html; charset=utf-8",noteManagerHtml); });
    server.on("/api/notes", HTTP_GET, [] {
        if (!ns::available()) {server.send(503,"text/plain; charset=utf-8","未检测到 TF 卡");return;}
        server.sendHeader("Cache-Control","no-store");
        server.setContentLength(CONTENT_LENGTH_UNKNOWN);
        server.send(200,"application/json; charset=utf-8","");
        server.sendContent(String("{\"revision\":")+ns::revisionNow()+",\"notes\":[");
        for (unsigned i=0;i<ns::count();++i) {
            const auto &m=ns::at(i);
            char date[36];
            noteFormatTime(m.created,date,sizeof(date));
            String row=i?",{\"id\":" : "{\"id\":";
            row+=m.id;
            row+=",\"title\":"+jsonString(m.title)+",\"kindName\":"+jsonString(noteKindName(m.kind));
            row+=",\"day\":\"";
            if(m.day) row+=m.day;
            row+="\",\"dateText\":"+jsonString(date)+",\"edited\":"+String(int(m.edited));
            String question,content;
            if(ns::read(m.id,question,content))
                row+=",\"question\":"+jsonString(question.c_str())+",\"body\":"+jsonString(content.c_str());
            server.sendContent(row+"}");
        }
        server.sendContent("]}");
        server.sendContent("");
    });
    auto change=[](){
        auto fail=[](int status,const char *message){server.send(status,"text/plain; charset=utf-8",message);};
        if (!ns::available()) return fail(503,"未检测到 TF 卡");
        if (page==NoteEdit || page==NoteDay || page==NoteDelete)
            return fail(409,"请先结束屏幕上的便签编辑");
        if (server.arg("revision")!=String(ns::revisionNow()))
            return fail(409,"便签已经变化，请复制草稿后刷新页面");
        const uint32_t id=strtoul(server.arg("id").c_str(),nullptr,10);
        const bool adding=server.uri()=="/api/notes";
        if (!adding && (ns::find(id)<0 || server.arg("id")!=String(id))) return fail(404,"便签不存在");
        bool ok=false;
        if(server.uri()=="/api/notes/delete") ok=ns::remove(id);
        else {
            String title=server.arg("title"), content=server.arg("body"), date=server.arg("day");
            title.trim();content.trim();
            const uint32_t day=date.toInt();
            if (date.length() && (date.length()!=8 || date!=String(day) || !qiye::validTaskDate(day)))
                return fail(400,"日期无效");
            if (!content.length() || title.length()>ns::TitleBytes || content.length()>ns::BodyBytes)
                return fail(400,"请填写正文，标题最多 96 字节，正文最多 4096 字节");
            if (adding) ok=ns::create(ns::Kind::Manual,nullptr,content.c_str(),0,nullptr,title.c_str(),day);
            else {
                String question,old;
                ok=ns::read(id,question,old) && ns::edit(id,title.c_str(),question.c_str(),content.c_str(),&day);
            }
        }
        if(!ok) return fail(500,ns::error());
        server.send(200,"text/plain","OK");
        if(page==Notes || page==Calendar) render();
    };
    for (auto path:{"/api/notes","/api/notes/update","/api/notes/delete"})
        server.on(path,HTTP_POST,change);
}
// The serial parser dispatches this on the same loop as the web editor.
static uint32_t taskRevision(const qiye::Task &t) {
    uint32_t rev=2166136261u;
    for (size_t i=0;i<sizeof(t);++i) rev=(rev^reinterpret_cast<const uint8_t*>(&t)[i])*16777619u;
    return rev;
}
static void usbTasks(const char *request) {
    if(strlen(request)<10 || request[8]!='|') return;
    char prefix[16]; snprintf(prefix,sizeof(prefix),"@QK|%.8s|",request);
    auto reply=[&](const char *msg){Serial.printf("%s%s\n",prefix,msg);};
    const char *line=request+9;
    if(!strcmp(line,"list")){
        for(unsigned i=0;i<tasks.count;++i){
            const auto &t=tasks.items[i];
            char hex[192]={};
            for(unsigned j=0;t.title[j];++j) sprintf(hex+2*j,"%02x",(unsigned char)t.title[j]);
            Serial.printf("%srow|%u|%u|%u|%llu|%s|%u\n",prefix,unsigned(t.id),unsigned(taskRevision(t)),
                          unsigned(t.minutes),(unsigned long long)t.reminderAt,hex,unsigned(t.done));
        }
        reply("ok"); return;
    }
    char op; unsigned id,rev,mins,due,epoch; int off=0;
    if(sscanf(line,"%c|%u|%u|%u|%u|%u|%n",&op,&id,&rev,&mins,&due,&epoch,&off)!=6 || !off ||
       (op!='s' && op!='d') || (due && !board_clock::validEpoch(due))) return reply("invalid");
    int index=tasks.find(id);
    if(id && (index<0 || taskRevision(tasks.items[index])!=rev)) return reply("changed");
    qiye::TaskBook copy=tasks;
    if(op=='d'){
        if(!copy.erase(id)) return reply("changed");
    }else{
        char name[96]={};
        size_t len=strlen(line+off);
        if(!len || len%2 || len>=sizeof(name)*2) return reply("invalid");
        for(size_t i=0;i<len;i+=2){
            unsigned c;
            if(sscanf(line+off+i,"%2x",&c)!=1 || !c)return reply("invalid");
            name[i/2]=char(c);
        }
        if(!id && tasks.count==8)return reply("full");
        if(!copy.put(id,name,mins))return reply("invalid");
        if(due && !board_clock::setUnixTime(epoch))return reply("clock");
        copy.setReminder(id?id:copy.items[copy.count-1].id,due);
    }
    if(!saveTasks(copy))return reply("save");
    reply("ok");
    if(!pageHasDraft())render();
}

static void setupManager() {
    WiFi.persistent(false); // Station credentials are owned by the project preferences.
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("QIYE-Desk", "qiye2026");
    server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", taskManagerHtml); });
    server.on("/voice", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", voiceSetupHtml); });
    setupNotesWeb();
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
                      ",\"date\":" + String(t.date) +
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
        const uint32_t taskId = id ? id : candidate.items[candidate.count - 1].id;
        if (server.hasArg("reminderAt")) {
            const String input = server.arg("reminderAt");
            char *end;
            const uint64_t due = strtoull(input.c_str(), &end, 10);
            if (end == input.c_str() || *end ||
                (due && (due < uint64_t(board_clock::Earliest) || due >= uint64_t(board_clock::End)))) {
                server.send(400, "text/plain; charset=utf-8", "提醒时间无效"); return;
            }
            candidate.setReminder(taskId, due);
        }
        // Apply an explicit calendar choice after the reminder's default day.
        if (server.hasArg("date")) {
            const String day = server.arg("date");
            const uint32_t date = day.toInt();
            if (String(date) != day || !candidate.setDate(taskId, date)) {
                server.send(400, "text/plain; charset=utf-8", "月历日期无效"); return;
            }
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
                if (cmd.op == 'F') {
                    timerTaskId = 0;
                    pet_player::clearLayer(pet_player::Complete, millis());
                    focusDone = false;
                }
                if (cmd.op != 'A' && (page == Home || page == Tasks)) page = Focus;
                if (page == Home || page == Tasks || page == Focus || page == Facts)
                    render();
            }
        }
    }
    Serial.printf("@QA1|%08x|%s\n", cmd.id, result);
    cmd.id = 0;
}
static void applyDemoSeed(time_t supplied) {
    if (!board_clock::validEpoch(supplied) || pageHasDraft() || timer.active()) {
        Serial.println("@QD1|busy");
        return;
    }
    board_clock::setUnixTime(supplied);
    const time_t now = time(nullptr);
    if (!board_clock::validEpoch(now)) {
        Serial.println("@QD1|time");
        return;
    }
    if (reminderOverlay) {
        lv_msgbox_close_async(reminderOverlay);
        reminderOverlay = nullptr;
        reminderChimePending = false;
        unacknowledgedReminders = 0;
    }
    const uint32_t today = localDay(now);
    const uint32_t todayKey = qiye::taskDateFromEpoch(now);
    const uint32_t yesterdayKey = qiye::taskDateFromEpoch(now - 86400);
    const uint32_t defenseKey = todayKey <= 20261221 ? 20261221u : todayKey;

    qiye::TaskBook seeded;
    seeded.put(0, "整理发布演示稿", 25);
    seeded.setDate(1, todayKey);
    seeded.put(0, "提交周报", 15);
    seeded.setDate(2, todayKey);
    seeded.setReminder(2, uint64_t(now) + 10 * 60);
    seeded.put(0, "准备课堂展示", 15);
    seeded.setDate(3, todayKey);
    seeded.put(0, "整理设计草图", 25);
    seeded.setDate(4, yesterdayKey);
    seeded.items[3].done = 1;
    tasks = seeded;
    if (storageReady) preferences.putBytes("tasks", &tasks, sizeof(tasks));

    focusWeek = qiye::FocusWeek{};
    const unsigned weekMinutes[7] = {20, 35, 25, 50, 30, 60, 45};
    for (int i = 0; i < 7; ++i) {
        qiye::FocusTimer s;
        s.duration = weekMinutes[i] * 60000u;
        s.demo = false;
        focusWeek.add(today - 6 + i, s);
    }
    if (storageReady) preferences.putBytes("focusWeek", &focusWeek, sizeof(focusWeek));

    saved.completed = 11;
    saved.seconds = 265 * 60u;
    saved.count = 0;
    const unsigned recMin[5] = {25, 20, 35, 25, 30};
    for (int i = 4; i >= 0; --i) {
        qiye::FocusTimer s;
        s.duration = recMin[i] * 60000u;
        s.demo = false;
        saved.record(s);
    }
    saved.completed = 11;
    saved.seconds = 265 * 60u;
    persist();

    const char *csvPath = pet_player::mounted ? "/sdcard/qiye/companion.csv" : nullptr;
    memory = qiye::Companion{};
    petWeek = qiye::PetWeek{};
    struct { int ago; int hour; unsigned sec; } events[] = {
        {6, 10, 0}, {6, 10, 1200},
        {5, 14, 0}, {5, 15, 2100},
        {4,  9, 0}, {4, 10, 1500},
        {3, 14, 0}, {3, 15, 1500}, {3, 20, 0}, {3, 20, 1500},
        {2, 10, 0}, {2, 11, 1800},
        {1,  9, 0}, {1, 10, 1500}, {1, 19, 0}, {1, 20, 2100},
        {0,  9, 0}, {0, 10, 1500}, {0, 14, 0}, {0, 14, 1200},
    };
    FILE *csv = csvPath ? fopen(csvPath, "w") : nullptr;
    for (const auto &ev : events) {
        time_t base = time_t(today - ev.ago) * 86400 - 8 * 3600 + ev.hour * 3600 + 600;
        if (base > now - 60) base = now - 60;
        memory.apply(uint32_t(base), ev.sec);
        if (!ev.sec) petWeek.greet(localDay(base), (uint32_t(base) / 3600 + 8) % 24);
        if (csv) fprintf(csv, "%u,%u\n", unsigned(base), ev.sec);
    }
    if (csv) {
        fclose(csv);
        memory.journal = csvPath;
    }
    if (storageReady) preferences.putBytes("petWeek", &petWeek, sizeof(petWeek));

    memory.care = qiye::PetCare{};
    memory.care.food = 4;
    memory.care.feeds = 3;
    memory.care.pats = 8;
    memory.care.plays = 2;
    memory.care.lastCare = uint32_t(now);
    memory.care.joy = 72;
    saveCare();

    namespace ns = qiye::note_store;
    if (ns::available()) {
        bool hasDefense = false, hasAdvice = false;
        for (unsigned i = 0; i < ns::count(); ++i) {
            const auto &m = ns::at(i);
            if (!strcmp(m.title, "项目发布")) {
                hasDefense = true;
                if (m.day != defenseKey) ns::setDay(m.id, defenseKey);
            } else if (!strcmp(m.title, "发布开场怎样介绍栖页？")) {
                hasAdvice = true;
            }
        }
        if (!hasDefense)
            ns::create(ns::Kind::Manual, nullptr,
                       "核对双机电源、手机热点与投屏画面，先演示语音转任务，再进小屋互动。",
                       0, nullptr, "项目发布", defenseKey);
        if (!hasAdvice)
            ns::create(ns::Kind::AiAnswer, "发布开场怎样介绍栖页？",
                       "栖页把想法变成任务，在合适的时候提醒你。",
                       1, nullptr, "发布开场怎样介绍栖页？", 0);
    }
    calendarSelectedDate = 0;
    render();
    Serial.println("@QD1|ok");
}
inline void poll() {
    server.handleClient();
    if (workbench::demoSeedEpoch) {
        const time_t supplied = workbench::demoSeedEpoch;
        workbench::demoSeedEpoch = 0;
        applyDemoSeed(supplied);
    }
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

inline void refreshFontUi() {
    if (!pageHasDraft()) render();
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
    if (storageReady && preferences.getBytesLength("petcare1")==sizeof(memory.care))
        preferences.getBytes("petcare1",&memory.care,sizeof(memory.care));
    if (storageReady && preferences.isKey("petWeek") && preferences.getBytesLength("petWeek")==sizeof(petWeek))
        preferences.getBytes("petWeek",&petWeek,sizeof(petWeek));
    const size_t taskBytes = storageReady && preferences.isKey("tasks") ? preferences.getBytesLength("tasks") : 0;
    if (taskBytes == sizeof(qiye::TaskBook)) {
        qiye::TaskBook loadedTasks;
        if (preferences.getBytes("tasks", &loadedTasks, sizeof(loadedTasks)) == sizeof(loadedTasks) && loadedTasks.valid())
            tasks = loadedTasks;
    } else if (taskBytes == sizeof(qiye::TaskBookV2)) {
        qiye::TaskBookV2 oldTasks;
        qiye::TaskBook migrated;
        if (preferences.getBytes("tasks", &oldTasks, sizeof(oldTasks)) == sizeof(oldTasks) && migrated.migrate(oldTasks)) {
            tasks = migrated;
            saveTasks(migrated);
        }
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
    qiye::note_store::begin(pet_player::mounted);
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
    if (storageReady) clockFlipStyle = preferences.getUChar("clockFlip", 0) != 0;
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
    qiye_font::begin(pet_player::mounted);
    render();
    lv_timer_create(tick, 100, nullptr);
    Serial.printf("[QIYE] desk ready; tasks=%lu records=%lu; build=%s; resolution=%lux%lu\n",
                  (unsigned long)tasks.count, (unsigned long)saved.count, build,
                  (unsigned long)width, (unsigned long)height);
}
}
