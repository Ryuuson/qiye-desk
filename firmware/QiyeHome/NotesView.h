#pragma once
// Note pages, the simplified date picker and the answer bookmark sheet.
// Included inside desk_home, after AgentView.h.
#include "NoteStore.h"

static uint32_t noteSelectedId = 0;
static Page notesReturn = Toolbox;
static uint32_t notePickerNote = 0;      // note being marked; 0 when picking a task day
static uint32_t notePickerDay = 0;
static uint32_t notePickerToday = 0;
static int notePickerYear = 2026, notePickerMonth = 12, notePickerFirst = 0, notePickerDays = 30;
static Page notePickerReturn = Notes;
static uint32_t noteDeleteId = 0;
static uint32_t noteEditId = 0;          // 0 creates a note
static lv_obj_t *noteList = nullptr, *noteListBox = nullptr, *noteBody = nullptr;
static lv_obj_t *noteMoreSheet = nullptr, *noteToastLabel = nullptr;
static lv_obj_t *notePickerGrid = nullptr;
static lv_obj_t *noteEditTitle = nullptr, *noteEditBody = nullptr, *noteEditMessage = nullptr;
static lv_obj_t *noteEditVoice = nullptr;
static bool noteVoiceHolding = false, noteDictated = false;
static uint32_t noteToastUntil = 0;
static int32_t noteListScroll = 0;

static void noteOpenPicker(uint32_t day);


static const char *noteKindName(qiye::note_store::Kind kind) {
    switch (kind) {
        case qiye::note_store::Kind::AiAnswer: return "AI 回答";
        case qiye::note_store::Kind::Voice: return "语音转写";
        default: return "手动便签";
    }
}

static void noteFormatDay(uint32_t day, char *buffer, size_t size) {
    if (!day) { strlcpy(buffer, "未指定日期", size); return; }
    snprintf(buffer, size, "%lu 月 %lu 日", static_cast<unsigned long>(day / 100 % 100),
             static_cast<unsigned long>(day % 100));
}

static void noteFormatTime(uint64_t seconds, char *buffer, size_t size) {
    if (!seconds) { strlcpy(buffer, "--", size); return; }
    const time_t value = static_cast<time_t>(seconds);
    tm local{};
    if (!localtime_r(&value, &local)) { strlcpy(buffer, "--", size); return; }
    snprintf(buffer, size, "%d 月 %d 日", local.tm_mon + 1, local.tm_mday);
}

static void fitWidth(const char *value, const lv_font_t *font, int width, char *out, size_t size) {
    const size_t length = strlen(value);
    if (lv_text_get_width(value, length, font, 0) <= width) { strlcpy(out, value, size); return; }
    const int dots = lv_text_get_width("…", 3, font, 0);
    char buffer[192];
    strlcpy(buffer, value, sizeof(buffer));
    size_t keep = strlen(buffer);
    while (keep && lv_text_get_width(buffer, keep, font, 0) + dots > width) {
        --keep;
        while (keep && (uint8_t(buffer[keep]) & 0xc0) == 0x80) --keep;
    }
    buffer[keep] = '\0';
    snprintf(out, size, "%s…", buffer);
}

static void noteLine(lv_layer_t *layer, float x1, float y1, float x2, float y2, uint32_t color, int width = 2) {
    lv_draw_line_dsc_t d;
    lv_draw_line_dsc_init(&d);
    d.color = lv_color_hex(color);
    d.width = width;
    d.round_start = d.round_end = 1;
    d.p1.x = int(lroundf(x1)); d.p1.y = int(lroundf(y1));
    d.p2.x = int(lroundf(x2)); d.p2.y = int(lroundf(y2));
    lv_draw_line(layer, &d);
}

static void noteRect(lv_layer_t *layer, int x, int y, int w, int h, int radius, uint32_t color,
                     bool fill = false, int width = 2) {
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.radius = radius;
    d.bg_opa = fill ? LV_OPA_COVER : LV_OPA_TRANSP;
    d.bg_color = d.border_color = lv_color_hex(color);
    d.border_width = fill ? 0 : width;
    lv_area_t area = {x, y, x + w - 1, y + h - 1};
    lv_draw_rect(layer, &d, &area);
}

static void noteTriangle(lv_layer_t *layer, float x1, float y1, float x2, float y2, float x3, float y3,
                         uint32_t color) {
    lv_draw_triangle_dsc_t d;
    lv_draw_triangle_dsc_init(&d);
    d.bg_color = lv_color_hex(color);
    d.bg_opa = LV_OPA_COVER;
    d.p[0].x = x1; d.p[0].y = y1;
    d.p[1].x = x2; d.p[1].y = y2;
    d.p[2].x = x3; d.p[2].y = y3;
    lv_draw_triangle(layer, &d);
}

// Four-point sparkle used for the AI source and for marked days.
static void noteSparkle(lv_layer_t *layer, float cx, float cy, float radius, uint32_t color) {
    const float thin = radius * 0.28f;
    noteRect(layer, int(cx - thin), int(cy - radius), int(thin * 2) + 1, int(radius * 2),
             int(thin), color, true);
    noteRect(layer, int(cx - radius), int(cy - thin), int(radius * 2), int(thin * 2) + 1,
             int(thin), color, true);
    noteTriangle(layer, cx - radius * 0.5f, cy - radius * 0.5f, cx + radius * 0.5f, cy - radius * 0.5f,
                 cx, cy + radius * 0.5f, color);
    noteTriangle(layer, cx - radius * 0.5f, cy + radius * 0.5f, cx + radius * 0.5f, cy + radius * 0.5f,
                 cx, cy - radius * 0.5f, color);
}

static void noteBookmarkIcon(lv_layer_t *layer, float x, float y, float size, uint32_t color, bool filled) {
    const float unit = size / 16.0f;
    const float ax = x + 4 * unit, bx = x + 12 * unit, mx = x + 8 * unit;
    const float top = y + 2.5f * unit, bottom = y + 14 * unit, notch = y + 11 * unit;
    if (filled) {
        noteTriangle(layer, ax, top, bx, top, mx, notch, color);
        noteTriangle(layer, bx, top, bx, bottom, mx, notch, color);
        noteTriangle(layer, ax, top, mx, notch, ax, bottom, color);
        return;
    }
    noteLine(layer, ax, top, bx, top, color);
    noteLine(layer, bx, top, bx, bottom, color);
    noteLine(layer, bx, bottom, mx, notch, color);
    noteLine(layer, mx, notch, ax, bottom, color);
    noteLine(layer, ax, bottom, ax, top, color);
}

static void noteSourceIcon(lv_layer_t *layer, float x, float y, float size, qiye::note_store::Kind kind,
                           uint32_t color) {
    const float u = size / 16.0f;
    switch (kind) {
        case qiye::note_store::Kind::AiAnswer:
            noteSparkle(layer, x + 7 * u, y + 7 * u, 5.5f * u, color);
            noteSparkle(layer, x + 12.5f * u, y + 12 * u, 2.4f * u, color);
            break;
        case qiye::note_store::Kind::Voice:
            noteRect(layer, int(x + 5.5f * u), int(y + 2 * u), int(5 * u), int(8 * u), int(2.5f * u), color);
            noteLine(layer, x + 3 * u, y + 8 * u, x + 3 * u, y + 10.5f * u, color);
            noteLine(layer, x + 13 * u, y + 8 * u, x + 13 * u, y + 10.5f * u, color);
            noteLine(layer, x + 3 * u, y + 10.5f * u, x + 13 * u, y + 10.5f * u, color);
            noteLine(layer, x + 8 * u, y + 10.5f * u, x + 8 * u, y + 13.5f * u, color);
            break;
        default:
            noteRect(layer, int(x + 3 * u), int(y + 2 * u), int(10 * u), int(12 * u), int(2 * u), color);
            noteLine(layer, x + 5.5f * u, y + 6 * u, x + 10.5f * u, y + 6 * u, color);
            noteLine(layer, x + 5.5f * u, y + 9.5f * u, x + 9 * u, y + 9.5f * u, color);
            break;
    }
}

static void noteChecklistIcon(lv_layer_t *layer, float x, float y, float size, uint32_t color) {
    const float u = size / 16.0f;
    for (int i = 0; i < 3; ++i) {
        const float row = y + (4 + i * 4) * u;
        noteLine(layer, x + 7 * u, row, x + 14 * u, row, color);
        noteLine(layer, x + 2 * u, row - 0.8f * u, x + 3.4f * u, row + 0.9f * u, color);
        noteLine(layer, x + 3.4f * u, row + 0.9f * u, x + 5.6f * u, row - 1.6f * u, color);
    }
}

static lv_obj_t *noteIconButton(lv_obj_t *parent, int x, int y, int size, int kind, uint32_t color) {
    auto icon = panel(parent, x, y, size, size, color, 0);
    lv_obj_set_style_bg_opa(icon, LV_OPA_TRANSP, 0);
    lv_obj_add_event_cb(icon, [](lv_event_t *e) {
        auto layer = lv_event_get_layer(e);
        auto target = static_cast<lv_obj_t *>(lv_event_get_target(e));
        lv_area_t area{};
        lv_obj_get_coords(target, &area);
        const auto which = static_cast<int>(eventValue(e));
        const uint32_t color = lv_color_to_u32(lv_obj_get_style_bg_color(target, 0));
        const float size = float(area.x2 - area.x1 + 1);
        if (which == 0) noteBookmarkIcon(layer, area.x1, area.y1, size, color, false);
        else if (which == 1) noteBookmarkIcon(layer, area.x1, area.y1, size, color, true);
        else if (which == 2) noteSourceIcon(layer, area.x1, area.y1, size, qiye::note_store::Kind::AiAnswer, color);
        else if (which == 3) noteSourceIcon(layer, area.x1, area.y1, size, qiye::note_store::Kind::Voice, color);
        else if (which == 4) noteSourceIcon(layer, area.x1, area.y1, size, qiye::note_store::Kind::Manual, color);
        else if (which == 5) noteChecklistIcon(layer, area.x1, area.y1, size, color);
        else noteSparkle(layer, area.x1 + size / 2, area.y1 + size / 2, size / 2 - 1, color);
    }, LV_EVENT_DRAW_MAIN, reinterpret_cast<void *>(intptr_t(kind)));
    return icon;
}

static void noteToast(const char *message) {
    if (!noteToastLabel) return;
    lv_label_set_text(noteToastLabel, message);
    hideWhen(noteToastLabel, false);
    noteToastUntil = millis() + 1650;
}

static void noteMakeToast() {
    noteToastLabel = lv_label_create(body);
    lv_obj_set_style_bg_color(noteToastLabel, lv_color_hex(0x242522), 0);
    lv_obj_set_style_bg_opa(noteToastLabel, LV_OPA_90, 0);
    lv_obj_set_style_radius(noteToastLabel, 16, 0);
    lv_obj_set_style_pad_hor(noteToastLabel, 14, 0);
    lv_obj_set_style_pad_ver(noteToastLabel, 8, 0);
    lv_obj_set_style_text_color(noteToastLabel, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_text_font(noteToastLabel, &qiye_caption, 0);
    lv_obj_add_flag(noteToastLabel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(noteToastLabel, LV_ALIGN_BOTTOM_MID, 0, -68);
}

static lv_obj_t *noteSheet(int height, const char *title) {
    auto mask = lv_obj_create(body);
    lv_obj_remove_style_all(mask);
    lv_obj_set_pos(mask, 0, 0);
    lv_obj_set_size(mask, 480, 320);
    lv_obj_set_style_bg_color(mask, lv_color_hex(0x181814), 0);
    lv_obj_set_style_bg_opa(mask, LV_OPA_40, 0);
    lv_obj_add_flag(mask, LV_OBJ_FLAG_CLICKABLE);
    auto sheet = panel(mask, 0, 320 - height, 480, height, paper, 0);
    lv_obj_set_style_radius(sheet, 20, 0);
    lv_obj_set_style_border_width(sheet, 0, 0);
    auto heading = text(sheet, title, 16, 12, 300, &qiye_ui);
    colorText(heading, ink);
    return mask;
}

static lv_obj_t *noteSheetRow(lv_obj_t *mask, int y, const char *title, int icon, uint32_t iconColor,
                              lv_event_cb_t callback, bool danger = false) {
    auto row = lv_button_create(lv_obj_get_child(mask,0));
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row, 8, y);
    lv_obj_set_size(row, 464, 44);
    lv_obj_set_style_radius(row, 12, 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_color(row, lv_color_hex(surface), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
    if (icon >= 0) noteIconButton(row, 12, 11, 22, icon, iconColor);
    auto label = text(row, title, icon >= 0 ? 44 : 0, 11, icon >= 0 ? 300 : 464, &qiye_ui);
    if (icon < 0) lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    colorText(label, danger ? 0xbf4418 : ink);
    lv_obj_add_event_cb(row, callback, LV_EVENT_CLICKED, nullptr);
    return row;
}

/* ---------------- 列表绘制：整页只用一个对象，避免占满 LVGL 堆 ---------------- */
static void noteListDraw(lv_event_t *e) {
    auto layer = lv_event_get_layer(e);
    auto target = static_cast<lv_obj_t *>(lv_event_get_target(e));
    lv_area_t area{}, visible{};
    lv_obj_get_coords(target, &area);
    lv_obj_get_coords(lv_obj_get_parent(target), &visible);
    const uint32_t total = qiye::note_store::count();
    for (uint32_t i = 0; i < total; ++i) {
        const int y = area.y1 + int(i) * 64;
        if (y + 62 < visible.y1 || y > visible.y2) continue;
        const auto &meta = qiye::note_store::at(i);
        const bool selected = meta.id == noteSelectedId;
        noteRect(layer, area.x1, y, 170, 62, 14, selected ? hero : surface, true);
        if (!selected) noteRect(layer, area.x1, y, 170, 62, 14, 0xf0ece4, false, 1);
        const uint32_t badge = selected ? 0x3a3b37 : meta.kind == qiye::note_store::Kind::AiAnswer ? 0xfff0e4
            : meta.kind == qiye::note_store::Kind::Voice ? 0xf0eee8 : 0xf7efe3;
        noteRect(layer, area.x1 + 9, y + 17, 28, 28, 9, badge, true);
        const uint32_t iconColor = selected ? 0xff9b63 : meta.kind == qiye::note_store::Kind::AiAnswer ? signal
            : meta.kind == qiye::note_store::Kind::Voice ? 0x59564f : 0x8a623f;
        noteSourceIcon(layer, float(area.x1 + 13), float(y + 21), 20, meta.kind, iconColor);
        char title[160];
        fitWidth(meta.title, &qiye_caption, 112, title, sizeof(title));
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.font = &qiye_caption;
        label.color = lv_color_hex(selected ? 0xffffff : ink);
        label.text_local=1; label.text = title;
        lv_area_t titleArea = {area.x1 + 44, y + 11, area.x1 + 44 + 118, y + 31};
        lv_draw_label(layer, &label, &titleArea);
        char date[24];
        noteFormatTime(meta.created, date, sizeof(date));
        label.font = &qiye_meta;
        label.color = lv_color_hex(selected ? 0xcfcbcf : muted);
        label.text = date;
        lv_area_t dateArea = {area.x1 + 44, y + 35, area.x1 + 44 + 118, y + 52};
        lv_draw_label(layer, &label, &dateArea);
        if (meta.day) {
            const int width = lv_text_get_width(date, strlen(date), &qiye_meta, 0);
            noteSparkle(layer, float(area.x1 + 44 + width + 10), float(y + 43), 5, signal);
        }
    }
}

static void noteListClick(lv_event_t *) {
    if (!noteList) return;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t point{};
    lv_indev_get_point(indev, &point);
    lv_area_t area{};
    lv_obj_get_coords(noteList, &area);
    if (point.x < area.x1 || point.x > area.x2) return;
    const int index = (point.y - area.y1) / 64;
    if (index < 0 || index >= int(qiye::note_store::count())) return;
    const uint32_t id = qiye::note_store::at(index).id;
    if (id == noteSelectedId) return;
    noteSelectedId = id;
    if (noteListBox) noteListScroll = lv_obj_get_scroll_y(noteListBox);
    render();
}

static void noteOpen(Page origin) {
    if (origin) notesReturn = origin;
    if (!noteSelectedId || qiye::note_store::find(noteSelectedId) < 0)
        noteSelectedId = qiye::note_store::count() ? qiye::note_store::at(0).id : 0;
    noteListScroll = 0;
    page = Notes;
    render();
}

static void noteBack(lv_event_t *) {
    page = notesReturn;
    render();
}

static void noteSelectFirst() {
    if (!qiye::note_store::count()) { noteSelectedId = 0; return; }
    if (qiye::note_store::find(noteSelectedId) < 0) noteSelectedId = qiye::note_store::at(0).id;
}

/* ---------------- 更多菜单 ---------------- */
static void noteOpenMore(lv_event_t *) {
    if (noteMoreSheet) hideWhen(noteMoreSheet, false);
}

static void noteCloseMore() {
    if (noteMoreSheet) hideWhen(noteMoreSheet, true);
}

static void noteOpenEdit(lv_event_t *) {
    noteCloseMore();
    noteEditId = noteSelectedId;
    page = NoteEdit;
    render();
}

static void noteOpenNew(lv_event_t *) {
    noteEditId = 0;
    page = NoteEdit;
    render();
}

static void noteOpenMark(lv_event_t *) {
    noteCloseMore();
    notePickerNote = noteSelectedId;
    notePickerReturn = Notes;
    const auto &meta = qiye::note_store::at(qiye::note_store::find(noteSelectedId));
    noteOpenPicker(meta.day);
}

static void noteOpenDelete(lv_event_t *) {
    noteCloseMore();
    noteDeleteId = noteSelectedId;
    page = NoteDelete;
    render();
}

static void noteOpenTask(lv_event_t *) {
    const int index = qiye::note_store::find(noteSelectedId);
    if (index < 0) return;
    const auto &meta = qiye::note_store::at(index);
    if(noteListBox) noteListScroll=lv_obj_get_scroll_y(noteListBox);
    openEditor(0,meta.day,meta.title);
}

/* ---------------- 详情与空状态 ---------------- */
static void notesPage() {
    noteList = noteListBox = noteBody = noteMoreSheet = noteToastLabel = nullptr;
    noteSelectFirst();
    const uint32_t total = qiye::note_store::count();

    auto back = button("", 8, 4, 44, 44, noteBack);
    styleButton(back, ButtonTone::Ghost);
    symbol(back, LV_SYMBOL_LEFT, ink);
    auto heading = text(body, "我的便签", 56, 13, 160, &qiye_label);
    colorText(heading, ink);
    auto add = button("新建", 388, 6, 82, 40, noteOpenNew);
    styleButton(add, ButtonTone::Ghost);
    auto addLabel = lv_obj_get_child(add, 0);
    lv_obj_align(addLabel, LV_ALIGN_LEFT_MID, 30, 0);
    lv_obj_set_width(addLabel, 46);
    lv_obj_set_style_text_align(addLabel, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(symbol(add, LV_SYMBOL_PLUS, signal), LV_ALIGN_LEFT_MID, 8, 0);

    if (!qiye::note_store::available()) {
        auto card = panel(body, 12, 54, 456, 254, paper, 16, true);
        auto message = text(card, "未检测到 TF 卡，无法保存便签。", 20, 96, 416, &qiye_ui);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
        colorText(message, signal);
        auto hint = text(card, "插入卡片后重新进入即可使用。助手、任务和其他功能不受影响。",
                         20, 128, 416, &qiye_caption);
        lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, 0);
        colorText(hint, muted);
        noteMakeToast();
        return;
    }

    if (!total) {
        auto empty = panel(body, 12, 54, 456, 254, paper, 16, true);
        pagePet = lv_image_create(empty);
        pet_player::attach(pagePet, pet_player::Idle);
        lv_image_set_scale(pagePet, 116);
        lv_obj_set_pos(pagePet, 180, 62);
        auto message = text(empty, "把想记住的事留在这里。", 0, 178, 456, &qiye_ui);
        lv_obj_set_style_text_align(message, LV_TEXT_ALIGN_CENTER, 0);
        colorText(message, muted);
        noteMakeToast();
        return;
    }

    noteListBox = panel(body, 12, 54, 174, 254, 0, 0);
    lv_obj_set_style_bg_opa(noteListBox, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(noteListBox, 0, 0);
    lv_obj_set_style_pad_all(noteListBox, 0, 0);
    lv_obj_add_flag(noteListBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(noteListBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(noteListBox, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(noteListBox, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(noteListBox, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(noteListBox, lv_color_hex(saved.dark ? 0x666666 : 0xdcd8cf), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(noteListBox, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(noteListBox, 2, LV_PART_SCROLLBAR);
    lv_obj_add_event_cb(noteListBox, noteListClick, LV_EVENT_CLICKED, nullptr);
    noteList = panel(noteListBox, 0, 0, 170, total * 64, 0, 0);
    lv_obj_set_style_bg_opa(noteList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(noteList, 0, 0);
    lv_obj_add_event_cb(noteList, noteListDraw, LV_EVENT_DRAW_MAIN, nullptr);

    auto detail = panel(body, 194, 54, 274, 254, paper, 16, true);
    const auto &meta = qiye::note_store::at(qiye::note_store::find(noteSelectedId));
    const uint32_t iconKind = meta.kind == qiye::note_store::Kind::AiAnswer ? 2
        : meta.kind == qiye::note_store::Kind::Voice ? 3 : 4;
    noteIconButton(detail, 12, 10, 16, iconKind, signal);
    auto source = text(detail, noteKindName(meta.kind), 33, 9, 150, &qiye_caption);
    colorText(source, muted);
    char date[32];
    noteFormatTime(meta.created, date, sizeof(date));
    auto savedDate = text(detail, date, 12, 31, 120, &qiye_meta);
    colorText(savedDate, muted);
    if (meta.day) {
        char mark[32];
        noteFormatDay(meta.day, mark, sizeof(mark));
        char line[48];
        snprintf(line, sizeof(line), "已标记 %s", mark);
        const int width = lv_text_get_width(date, strlen(date), &qiye_meta, 0);
        auto flag = text(detail, line, 12 + width + 8, 31, 150, &qiye_caption);
        colorText(flag, signal);
    }
    auto more = button("", 420, 59, 44, 44, noteOpenMore);
    styleButton(more, ButtonTone::Ghost);
    for (int i = 0; i < 3; ++i) {
        auto dot = panel(more, 18 + i * 4, 21, 3, 3, ink, LV_RADIUS_CIRCLE);
        lv_obj_set_style_bg_color(dot, lv_color_hex(ink), 0);
    }

    noteBody = panel(detail, 1, 54, 272, 148, 0, 0);
    lv_obj_set_style_bg_opa(noteBody, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(noteBody, 0, 0);
    lv_obj_set_style_pad_all(noteBody, 0, 0);
    lv_obj_add_flag(noteBody, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(noteBody, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(noteBody, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(noteBody, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(noteBody, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(noteBody, lv_color_hex(saved.dark ? 0x666666 : 0xdcd8cf), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(noteBody, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(noteBody, 2, LV_PART_SCROLLBAR);
    String question, content;
    if (!qiye::note_store::read(meta.id, question, content)) content="读取便签失败";
    int y = 2;
    if (question.length()) {
        auto asked = text(noteBody, question.c_str(), 12, y, 248, &qiye_caption);
        lv_label_set_long_mode(asked, LV_LABEL_LONG_WRAP);
        colorText(asked, muted);
        lv_obj_update_layout(asked);
        y += lv_obj_get_height(asked) + 8;
    }
    auto answer = text(noteBody, content.c_str(), 12, y, 248, &qiye_ui);
    lv_label_set_long_mode(answer, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(answer, 5, 0);
    colorText(answer, ink);

    auto mark = button("标记日期", 207, 259, 120, 38, noteOpenMark);
    styleButton(mark, ButtonTone::Ghost);
    lv_obj_set_style_bg_color(mark, lv_color_hex(meta.day && !saved.dark ? 0xfff1e7 : surface), 0);
    lv_obj_set_style_bg_opa(mark, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mark, 0, 0);
    lv_obj_set_style_radius(mark, 12, 0);
    colorText(lv_obj_get_child(mark, 0), meta.day ? signal : ink);
    noteIconButton(mark, 12, 11, 16, 6, meta.day ? signal : muted);
    lv_obj_align(lv_obj_get_child(mark, 0), LV_ALIGN_CENTER, 12, 0);
    auto convert = button("转为任务", 335, 259, 120, 38, noteOpenTask, 0, true);
    lv_obj_set_style_radius(convert, 12, 0);
    lv_obj_set_style_border_width(convert, 0, 0);
    noteIconButton(convert, 16, 11, 16, 5, onAccent);
    lv_obj_align(lv_obj_get_child(convert, 0), LV_ALIGN_CENTER, 12, 0);

    noteMoreSheet = noteSheet(246, "便签操作");
    noteSheetRow(noteMoreSheet, 46, "编辑便签", 4, ink, noteOpenEdit);
    noteSheetRow(noteMoreSheet, 92, "标记日期", 6, signal, noteOpenMark);
    noteSheetRow(noteMoreSheet, 138, "删除便签", -1, ink, noteOpenDelete, true);
    noteSheetRow(noteMoreSheet, 190, "取消", -1, ink, [](lv_event_t *) { noteCloseMore(); });
    lv_obj_add_event_cb(noteMoreSheet, [](lv_event_t *e) {
        if (lv_event_get_target(e) == lv_event_get_current_target(e)) noteCloseMore();
    }, LV_EVENT_CLICKED, nullptr);
    hideWhen(noteMoreSheet, true);
    noteMakeToast();
    if (noteListScroll > 0) lv_obj_scroll_to_y(noteListBox, noteListScroll, LV_ANIM_OFF);
}

/* ---------------- 简化月历：只有便签星标、今天和选中日期 ---------------- */
static void notePickerResolve() {
    tm now{};
    if (clockNow(now)) {
        notePickerToday = calendarDateKey(now.tm_year + 1900, now.tm_mon + 1, now.tm_mday);
    } else notePickerToday = 0;
    if (!notePickerDay) notePickerDay = notePickerToday;
    int year = 2026, month = 12;
    if (notePickerDay) {
        year = int(notePickerDay / 10000);
        month = int(notePickerDay / 100 % 100);
    } else if (notePickerToday) {
        year = int(notePickerToday / 10000);
        month = int(notePickerToday / 100 % 100);
    }
    notePickerYear = year;
    notePickerMonth = month;
    tm first{};
    first.tm_year = year - 1900;
    first.tm_mon = month - 1;
    first.tm_mday = 1;
    first.tm_hour = 12;
    first.tm_isdst = -1;
    mktime(&first);
    notePickerFirst = first.tm_wday;
    notePickerDays = calendarDaysInMonth(year, month);
}

static void noteOpenPicker(uint32_t day) {
    notePickerDay = day;
    notePickerResolve();
    page = NoteDay;
    render();
}

static void notePickerShift(int delta) {
    int month = notePickerMonth + delta, year = notePickerYear;
    if (month < 1) { month = 12; --year; }
    if (month > 12) { month = 1; ++year; }
    if (year<2000 || year>2100) return;
    notePickerDay=0;
    notePickerMonth = month;
    notePickerYear = year;
    tm first{};
    first.tm_year = year - 1900;
    first.tm_mon = month - 1;
    first.tm_mday = 1;
    first.tm_hour = 12;
    first.tm_isdst = -1;
    mktime(&first);
    notePickerFirst = first.tm_wday;
    notePickerDays = calendarDaysInMonth(year, month);
    render();
}

static void notePickerDraw(lv_event_t *e) {
    auto layer = lv_event_get_layer(e);
    auto target = static_cast<lv_obj_t *>(lv_event_get_target(e));
    lv_area_t area{};
    lv_obj_get_coords(target, &area);
    for (int day = 1; day <= notePickerDays; ++day) {
        const int index = notePickerFirst + day - 1;
        const int col = index % 7, row = index / 7;
        const uint32_t key = calendarDateKey(notePickerYear, notePickerMonth, day);
        const bool selected = key == notePickerDay;
        const bool today = key == notePickerToday;
        const int x = area.x1 + col * 40, y = area.y1 + row * 28;
        lv_area_t cell = {x, y, x + 39, y + 27};
        lv_draw_rect_dsc_t d;
        lv_draw_rect_dsc_init(&d);
        d.radius = 8;
        if (selected) {
            d.bg_color = lv_color_hex(hero);
            d.bg_opa = LV_OPA_COVER;
            lv_draw_rect(layer, &d, &cell);
        } else if (today) {
            d.bg_opa = LV_OPA_TRANSP;
            d.border_width = 1;
            d.border_color = lv_color_hex(signal);
            d.border_opa = LV_OPA_COVER;
            lv_draw_rect(layer, &d, &cell);
        }
        char number[4];
        snprintf(number, sizeof(number), "%d", day);
        lv_draw_label_dsc_t label;
        lv_draw_label_dsc_init(&label);
        label.font = &qiye_caption;
        label.align = LV_TEXT_ALIGN_CENTER;
        label.color = lv_color_hex(selected ? 0xffffff : today ? signal
            : (col == 0 || col == 6) ? (saved.dark ? 0x9a978e : 0xa5a096) : ink);
        label.text_local=1; label.text = number;
        const int textY = y + (28 - 17) / 2;
        lv_area_t textArea = {x, textY, x + 39, textY + 16};
        lv_draw_label(layer, &label, &textArea);
        if (qiye::note_store::hasDay(key))
            noteSparkle(layer, float(x + 33), float(y + 6), 4, selected ? 0xff9b63 : signal);
    }
}

static void notePickerClick(lv_event_t *) {
    if (!notePickerGrid) return;
    lv_indev_t *indev = lv_indev_active();
    if (!indev) return;
    lv_point_t point{};
    lv_indev_get_point(indev, &point);
    lv_area_t area{};
    lv_obj_get_coords(notePickerGrid, &area);
    if (point.x < area.x1 || point.x > area.x2 || point.y < area.y1 || point.y > area.y2) return;
    const int col = (point.x - area.x1) / 40, row = (point.y - area.y1) / 28;
    if (col < 0 || col >= 7 || row < 0 || row >= 6) return;
    const int day = row * 7 + col - notePickerFirst + 1;
    if (day < 1 || day > notePickerDays) return;
    notePickerDay = calendarDateKey(notePickerYear, notePickerMonth, day);
    render();
}

static void notePickerApply(uint32_t day) {
    if (notePickerNote) {
        const uint32_t id = notePickerNote;
        if (!qiye::note_store::setDay(id, day)) { noteToast(qiye::note_store::error()); return; }
        notePickerNote = 0;
        page = notePickerReturn;
        render();
        noteToast(day ? "已标记日期" : "已清除日期标记");
        return;
    }
    editorDate = day;
    editorDateChanged = true;
    page = Editor;
    render();
}

static void notePickerPage() {
    notePickerGrid = noteToastLabel = nullptr;
    auto card = panel(body, 70, 20, 340, 280, paper, 20, true);
    lv_obj_set_style_border_width(card, 0, 0);
    auto previous = button("", 78, 28, 44, 32, [](lv_event_t *) { notePickerShift(-1); });
    styleButton(previous, ButtonTone::Ghost);
    symbol(previous, LV_SYMBOL_LEFT, ink);
    auto next = button("", 358, 28, 44, 32, [](lv_event_t *) { notePickerShift(1); });
    styleButton(next, ButtonTone::Ghost);
    symbol(next, LV_SYMBOL_RIGHT, ink);
    char monthText[32];
    snprintf(monthText, sizeof(monthText), "%d 年 %d 月", notePickerYear, notePickerMonth);
    auto month = text(body, monthText, 160, 30, 160, &qiye_label);
    lv_obj_set_style_text_align(month, LV_TEXT_ALIGN_CENTER, 0);
    colorText(month, ink);
    for (int i = 0; i < 7; ++i) {
        auto weekday = text(body, calendarWeekdays[i], 100 + i * 40, 66, 40, &qiye_caption);
        lv_obj_set_style_text_align(weekday, LV_TEXT_ALIGN_CENTER, 0);
        colorText(weekday, (i == 0 || i == 6) ? (saved.dark ? 0x9a978e : 0xb0aba1) : muted);
    }
    notePickerGrid = panel(body, 100, 90, 280, 168, 0, 0);
    lv_obj_set_style_bg_opa(notePickerGrid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(notePickerGrid, 0, 0);
    lv_obj_add_event_cb(notePickerGrid, notePickerDraw, LV_EVENT_DRAW_MAIN, nullptr);
    lv_obj_add_flag(notePickerGrid, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(notePickerGrid, notePickerClick, LV_EVENT_CLICKED, nullptr);

    String info = "点击日期选择";
    if (!notePickerNote) info="仅改所属日期，不改提醒";
    else if (notePickerDay) {
        info = "当天没有便签";
        for (uint32_t i = 0; i < qiye::note_store::count(); ++i)
            if (qiye::note_store::at(i).day == notePickerDay) {
                info = String("关联便签 · ") + qiye::note_store::at(i).title;
                break;
            }
    }
    auto line = text(body, info.c_str(), 96, 262, 288, &qiye_caption);
    lv_label_set_long_mode(line, LV_LABEL_LONG_DOT);
    colorText(line, muted);

    const uint32_t current = notePickerNote ? qiye::note_store::at(
        qiye::note_store::find(notePickerNote)).day : editorDate;
    auto clear = button(notePickerNote ? "清除标记" : "清除日期", 92, 284, 96, 32,
                        [](lv_event_t *) { notePickerApply(0); });
    styleButton(clear, ButtonTone::Ghost);
    colorText(lv_obj_get_child(clear, 0), current ? signal : 0xb9b4aa);
    if (!current) lv_obj_add_state(clear, LV_STATE_DISABLED);
    auto cancel = button("取消", 250, 284, 68, 32, [](lv_event_t *) {
        const Page back = notePickerNote ? notePickerReturn : Editor;
        notePickerNote = 0;
        page = back;
        render();
    });
    styleButton(cancel, ButtonTone::Secondary);
    auto confirm = button("确定", 326, 284, 68, 32, [](lv_event_t *) {
        notePickerApply(notePickerDay);
    }, 0, true);
    if (!notePickerDay) lv_obj_add_state(confirm,LV_STATE_DISABLED);
    lv_obj_set_style_radius(confirm, 11, 0);
    lv_obj_set_style_border_width(confirm, 0, 0);
    noteMakeToast();
}

/* ---------------- 删除确认 ---------------- */
static void noteDeletePage() {
    noteToastLabel = nullptr;
    text(body, "删除这条便签？", 16, 60, 448, &qiye_heading);
    const int index = qiye::note_store::find(noteDeleteId);
    if (index >= 0) {
        auto name = text(body, qiye::note_store::at(index).title, 16, 110, 448, &qiye_ui);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        auto hint = text(body, "删除后无法恢复，已经创建的任务不受影响。", 16, 142, 448, &qiye_caption);
        colorText(hint, muted);
    } else {
        text(body, "便签已不存在", 16, 110, 448);
    }
    button("确认删除", 240, 198, 224, 48, [](lv_event_t *) {
        if (!qiye::note_store::remove(noteDeleteId)) { noteToast(qiye::note_store::error()); return; }
        noteSelectFirst();
        page = Notes;
        render();
        noteToast("便签已删除");
    }, 0, true);
    button("取消", 16, 198, 212, 48, [](lv_event_t *) {
        page = Notes;
        render();
    });
    noteMakeToast();
}

/* ---------------- 设备端编辑：沿用现有键盘，不新增输入法 ---------------- */
static void noteEditFocus(lv_event_t *event) {
    auto keyboard = static_cast<lv_obj_t *>(lv_event_get_user_data(event));
    lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(keyboard, static_cast<lv_obj_t *>(lv_event_get_target(event)));
}

static void noteEditSave(lv_event_t *) {
    const String title = lv_textarea_get_text(noteEditTitle);
    const String content = lv_textarea_get_text(noteEditBody);
    if (noteVoiceHolding) return;
    if (title.length()>96) { lv_label_set_text(noteEditMessage,"标题过长，请缩短"); return; }
    if (!content.length()) {
        lv_label_set_text(noteEditMessage, "内容不能为空");
        return;
    }
    bool ok = false;
    if (noteEditId) {
        String question, original;
        ok = qiye::note_store::read(noteEditId,question,original) &&
             qiye::note_store::edit(noteEditId, title.c_str(),question.c_str(), content.c_str());
    }
    else {
        uint32_t id = 0;
        ok = qiye::note_store::create(noteDictated ? qiye::note_store::Kind::Voice : qiye::note_store::Kind::Manual, nullptr, content.c_str(), 0, &id,title.c_str());
        if (ok) { noteSelectedId = id; noteEditId = id; }
    }
    if (!ok) {
        lv_label_set_text(noteEditMessage, qiye::note_store::error());
        return;
    }
    page = Notes;
    render();
    noteToast("已保存到便签");
}

static void noteEditVoicePress(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_PRESSED) {
        if (noteVoiceHolding) return;
        voice_audio::retry();
        if (!voice_audio::press(!voice_audio::gatewayConfigured(), true)) {
            lv_label_set_text(noteEditMessage,"暂时无法录音，请重试"); return;
        }
        noteVoiceHolding = true;
        lv_label_set_text(noteEditMessage, "正在录音，松开发送");
    } else if (noteVoiceHolding) {
        if (lv_event_get_code(event) == LV_EVENT_PRESS_LOST) { noteVoiceHolding=false; voice_audio::cancel(); }
        else voice_audio::release();
    }
}

static void noteEditPage() {
    noteEditTitle = noteEditBody = noteEditMessage = noteEditVoice = noteToastLabel = nullptr;
    noteVoiceHolding = noteDictated = false;
    String title, question, content;
    if (noteEditId) {
        if (!qiye::note_store::read(noteEditId, question, content)) {
            text(body,"读取便签失败",16,60,448);
            button("返回",16,198,212,48,[](lv_event_t *){page=Notes;render();});
            return;
        }
        title=qiye::note_store::at(qiye::note_store::find(noteEditId)).title;
    }
    if (!qiye::note_store::available()) {
        text(body, "未检测到 TF 卡，无法保存便签。", 16, 60, 448);
        button("返回", 16, 198, 212, 48, [](lv_event_t *) { page = Notes; render(); });
        return;
    }
    button("返回", 8, 4, 64, 44, [](lv_event_t *) {
        if (noteVoiceHolding) { noteVoiceHolding = false; voice_audio::cancel(); }
        page = Notes;
        render();
    });
    button("保存", 390, 4, 80, 44, noteEditSave, 0, true);
    text(body, "标题", 12, 61, 44);
    noteEditTitle = lv_textarea_create(body);
    styleField(noteEditTitle);
    lv_obj_set_pos(noteEditTitle, 58, 52);
    lv_obj_set_size(noteEditTitle, 300, 40);
    lv_textarea_set_one_line(noteEditTitle, true);
    lv_textarea_set_max_length(noteEditTitle, 96);
    lv_textarea_set_text(noteEditTitle, noteEditId ? title.c_str() : "");
    lv_textarea_set_placeholder_text(noteEditTitle, "留空则取正文首行");
    noteEditBody = lv_textarea_create(body);
    styleField(noteEditBody);
    lv_obj_set_pos(noteEditBody, 12, 100);
    lv_obj_set_size(noteEditBody, 456, 62);
    lv_textarea_set_max_length(noteEditBody, 4096);
    lv_textarea_set_text(noteEditBody, content.c_str());
    lv_textarea_set_placeholder_text(noteEditBody, "在这里输入，或按住下方按钮说话");
    noteEditMessage = text(body, "中文可用语音或手机输入",
                           12, 161, 448, &qiye_caption);
    colorText(noteEditMessage, muted);
    noteEditVoice = button("按住说话", 364, 52, 104, 40, noteEditVoicePress);
    lv_obj_remove_event_cb(noteEditVoice, noteEditVoicePress);
    for (auto code : {LV_EVENT_PRESSED, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST})
        lv_obj_add_event_cb(noteEditVoice, noteEditVoicePress, code, nullptr);
    lv_obj_set_style_radius(noteEditVoice, 11, 0);
    auto keyboard = createTouchKeyboard(140);
    lv_keyboard_set_textarea(keyboard, noteEditBody);
    lv_obj_add_event_cb(noteEditTitle, noteEditFocus, LV_EVENT_FOCUSED, keyboard);
    lv_obj_add_event_cb(noteEditBody, noteEditFocus, LV_EVENT_FOCUSED, keyboard);
    noteMakeToast();
}

/* ---------------- 任务编辑页的便签联动 ---------------- */
static void editorRestoreDraft() {
    if (page != Editor || !editTitle) return;
    if (editorFromNote && !editorDraftValid) lv_textarea_set_text(editTitle, editorDraftTitle);
    if (editorDraftValid) {
        lv_textarea_set_text(editTitle, editorDraftTitle);
        lv_textarea_set_text(editMinutes, editorDraftMinutes);
        const uint32_t delay=editorDelay;
        lv_textarea_set_text(editReminder, editorDraftReminder);
        editorDelay=delay;
        if (delay) lv_label_set_text_fmt(editorMessage,"保存后 %lu 分钟提醒",static_cast<unsigned long>(delay/60));
        editorDraftValid = false;
    }
    char label[32]="选日期";
    if(editorDate) snprintf(label,sizeof(label),"%02u/%02u",unsigned(editorDate/100%100),unsigned(editorDate%100));
    auto dayButton=button(label,192,4,110,44,[](lv_event_t *){
        rememberEditor();
        notePickerNote=0;
        noteOpenPicker(editorDate);
    });
    styleButton(dayButton,ButtonTone::Secondary);
    lineIcon(dayButton,9,13,LineIcon::Calendar,signal);
    lv_obj_align(lv_obj_get_child(dayButton,0),LV_ALIGN_CENTER,11,0);

}

static void updateNotes() {
    if (noteToastLabel && noteToastUntil && int32_t(millis() - noteToastUntil) >= 0) {
        noteToastUntil = 0;
        hideWhen(noteToastLabel, true);
    }
    if (page != NoteEdit || !noteEditBody || !noteVoiceHolding) return;
    const auto audio = voice_audio::snapshot();
    if (audio.phase == voice_audio::Phase::Recording && audio.held) return;
    if (audio.working || audio.phase == voice_audio::Phase::Recognizing) return;
    noteVoiceHolding = false;
    if (!audio.canceled && audio.speech == voice_audio::SpeechResult::Recognized && audio.transcript[0]) {
        noteDictated = true;
        lv_textarea_add_text(noteEditBody, audio.transcript);
        lv_label_set_text(noteEditMessage, "已填入识别文字，点保存生效");
    } else {
        lv_label_set_text(noteEditMessage, "没有识别到文字，请重试");
    }
}

/* ---------------- 助手页：书签、便签入口与收藏面板 ---------------- */
static lv_obj_t *agentBookmark = nullptr, *agentNoteEntry = nullptr, *briefEntry = nullptr, *agentNoteSheet = nullptr;
static lv_obj_t *agentBookmarkIcon[2] = {nullptr, nullptr};
static bool agentBookmarkSaved = false;

static void agentNoteSheetClose() {
    if (agentNoteSheet) hideWhen(agentNoteSheet, true);
}

static void agentSaveAnswer(lv_event_t *) {
    agentNoteSheetClose();
    if (!agentAnswerTurn) return;
    if (qiye::note_store::findTurn(agentAnswerTurn, qiye::note_store::Kind::AiAnswer) >= 0) {
        noteToast("已保存，可点查看便签");
        return;
    }
    uint32_t id = 0;
    if (!qiye::note_store::create(qiye::note_store::Kind::AiAnswer, agentQuestion,
                                  noteAnswerText.c_str(), agentAnswerTurn, &id)) {
        noteToast(qiye::note_store::error());
        return;
    }
    noteSelectedId = id;
    noteToast("已保存到便签");
}

static void agentSaveWords(lv_event_t *) {
    agentNoteSheetClose();
    if (!agentAnswerTurn || !agentQuestion[0]) { noteToast("没有可保存的语音文字"); return; }
    if (qiye::note_store::findTurn(agentAnswerTurn, qiye::note_store::Kind::Voice) >= 0) {
        noteToast("已保存，可点查看便签");
        return;
    }
    uint32_t id = 0;
    if (!qiye::note_store::create(qiye::note_store::Kind::Voice, nullptr, agentQuestion,
                                  agentAnswerTurn, &id)) {
        noteToast(qiye::note_store::error());
        return;
    }
    noteSelectedId = id;
    noteToast("已保存到便签");
}

static void agentNoteToTask(lv_event_t *) {
    agentNoteSheetClose();
    if (!agentAnswerTurn) return;
    char title[128];
    qiye::note_store::deriveTitle(title, sizeof(title), agentQuestion, noteAnswerText.c_str());
    keepAnswer=true;
    openEditor(0,0,title);
}

static void agentNoteView(lv_event_t *) {
    agentNoteSheetClose();
    keepAnswer = true;
    noteOpen(AgentPage);
}

static void agentNoteWidgets() {
    agentBookmark = agentNoteEntry = briefEntry = agentNoteSheet = nullptr;
    agentBookmarkIcon[0] = agentBookmarkIcon[1] = nullptr;
    agentBookmarkSaved = false;
    agentBookmark = button("", 417, 56, 44, 44, [](lv_event_t *) {
        if (agentNoteSheet) hideWhen(agentNoteSheet, false);
    });
    styleButton(agentBookmark, ButtonTone::Ghost);
    agentBookmarkIcon[0] = noteIconButton(agentBookmark, 11, 11, 22, 0, ink);
    agentBookmarkIcon[1] = noteIconButton(agentBookmark, 11, 11, 22, 1, signal);
    hideWhen(agentBookmarkIcon[1], true);

    briefEntry=button("今日简报",105,212,128,36,navigate,Brief);
    styleButton(briefEntry,ButtonTone::Ghost);
    colorText(lv_obj_get_child(briefEntry,0),signal);
    agentNoteEntry = button("我的便签", 247, 212, 128, 36, [](lv_event_t *) {
        keepAnswer = true;
        noteOpen(AgentPage);
    });
    styleButton(agentNoteEntry, ButtonTone::Ghost);
    noteIconButton(agentNoteEntry, 14, 8, 16, 0, signal);
    auto label = lv_obj_get_child(agentNoteEntry, 0);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, 34, 0);
    lv_obj_set_width(label, 82);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
    colorText(label, ink);

    agentNoteSheet = noteSheet(290, "留下这次对话");
    noteSheetRow(agentNoteSheet, 46, "保存回答", 0, ink, agentSaveAnswer);
    noteSheetRow(agentNoteSheet, 92, "保存我的话", 3, ink, agentSaveWords);
    noteSheetRow(agentNoteSheet, 138, "转为任务", 5, ink, agentNoteToTask);
    noteSheetRow(agentNoteSheet, 184, "查看便签", 4, ink, agentNoteView);
    noteSheetRow(agentNoteSheet, 234, "取消", -1, ink, [](lv_event_t *) { agentNoteSheetClose(); });
    lv_obj_add_event_cb(agentNoteSheet, [](lv_event_t *e) {
        if (lv_event_get_target(e) == lv_event_get_current_target(e)) agentNoteSheetClose();
    }, LV_EVENT_CLICKED, nullptr);
    hideWhen(agentNoteSheet, true);
    noteMakeToast();
}

static void updateAgentNotes() {
    if (!agentBookmark) return;
    namespace v = voice_bridge;
    const bool answer = agentAnswerTurn && !agentListening && !v::waiting && !v::count && !agentPrompt;
    hideWhen(agentBookmark, !answer);
    const bool saved = answer &&
        qiye::note_store::findTurn(agentAnswerTurn, qiye::note_store::Kind::AiAnswer) >= 0;
    if (saved != agentBookmarkSaved) {
        agentBookmarkSaved = saved;
        hideWhen(agentBookmarkIcon[0], saved);
        hideWhen(agentBookmarkIcon[1], !saved);
    }
    const bool idleEntry = lv_obj_get_style_x(pagePet,0)==192 && !agentListening && !v::waiting && !v::count && !agentPrompt && !agentAnswerTurn;
    hideWhen(agentNoteEntry, !idleEntry);
    hideWhen(briefEntry, !idleEntry);
    if (idleEntry) {
        lv_obj_set_y(agentBox,187);
        lv_obj_set_height(agentBox,26);
        lv_obj_set_y(agentTitle,158);
        lv_obj_set_y(agentNoteEntry,212);
    }
    if (!answer) agentNoteSheetClose();
}

static void agentRestoreAnswer() {
    if (!agentAnswerTurn || !noteAnswerText.length()) return;
    agentIdle = false;
    agentConnected = voice_bridge::online(millis());
    agentWifi = WiFi.status() == WL_CONNECTED;
    agentShow("栖页回答", noteAnswerText.c_str());
}
