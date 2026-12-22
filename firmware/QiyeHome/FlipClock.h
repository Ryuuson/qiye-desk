#pragma once
#include <lvgl.h>
#include <stdint.h>
#include <string.h>

LV_FONT_DECLARE(qiye_watch);

// Flip-style home clock for the 204x188 card. Uses the existing qiye_watch
// digits and one-shot LVGL animations; it owns no periodic timer.
namespace flip_clock {
constexpr int TileCount = 4;
constexpr int TileW = 38;
constexpr int TileH = 56;
constexpr int TileRadius = 7;
constexpr int TileY = 46;
constexpr int TileX[TileCount] = {14, 55, 111, 152};
constexpr int LabelY = 6;
constexpr int ColonY = 46;
constexpr int AnimMs = 220;
constexpr int AreaW = 176;
constexpr uint32_t TileColor = 0x181A16;
constexpr uint32_t SeamColor = 0x2C2E29;
constexpr uint32_t DigitColor = 0xFFFFFF;
constexpr uint32_t ColonColor = 0xFF8745;

struct Digit {
    lv_obj_t *tile;
    lv_obj_t *oldLabel;
    lv_obj_t *newLabel;
    char shown;
    char target;
    bool moving;
};

static Digit digits[TileCount];
static lv_obj_t *touchArea;
static lv_obj_t *colonLabel;
static bool ready;
static bool placed;
static bool animating;
static char animTag;

inline void animExec(void *, int32_t offset);

inline void finishAnim(bool remove) {
    if (remove && animating) lv_anim_delete(&animTag, animExec);
    animating = false;
    for (int i = 0; i < TileCount; ++i) {
        Digit &d = digits[i];
        if (!d.moving) continue;
        d.moving = false;
        d.shown = d.target;
        if (d.oldLabel) lv_obj_add_flag(d.oldLabel, LV_OBJ_FLAG_HIDDEN);
        if (d.newLabel) lv_obj_set_y(d.newLabel, LabelY);
    }
}

inline void animExec(void *, int32_t offset) {
    if (!animating) return;
    for (int i = 0; i < TileCount; ++i) {
        Digit &d = digits[i];
        if (!d.moving) continue;
        lv_obj_set_y(d.oldLabel, LabelY - offset);
        lv_obj_set_y(d.newLabel, LabelY + TileH - offset);
    }
}

inline void animReady(lv_anim_t *) {
    finishAnim(false);
}

inline void detach() {
    if (animating) lv_anim_delete(&animTag, animExec);
    animating = false;
    ready = false;
    placed = false;
    touchArea = nullptr;
    colonLabel = nullptr;
    for (int i = 0; i < TileCount; ++i) digits[i] = Digit{};
}

inline void placeDirect(const char next[TileCount]) {
    for (int i = 0; i < TileCount; ++i) {
        Digit &d = digits[i];
        d.moving = false;
        d.shown = d.target = next[i];
        if (d.oldLabel) lv_obj_add_flag(d.oldLabel, LV_OBJ_FLAG_HIDDEN);
        if (d.newLabel) {
            char text[2] = {next[i], '\0'};
            if (strcmp(lv_label_get_text(d.newLabel), text) != 0) lv_label_set_text(d.newLabel, text);
            lv_obj_set_y(d.newLabel, LabelY);
        }
    }
}

inline lv_obj_t *create(lv_obj_t *parent, lv_event_cb_t longPress, lv_event_cb_t shortClick) {
    detach();
    ready = true;
    for (int i = 0; i < TileCount; ++i) {
        Digit &d = digits[i];
        d = Digit{};
        lv_obj_t *tile = lv_obj_create(parent);
        lv_obj_remove_style_all(tile);
        lv_obj_set_pos(tile, TileX[i], TileY);
        lv_obj_set_size(tile, TileW, TileH);
        lv_obj_set_style_bg_color(tile, lv_color_hex(TileColor), 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(tile, TileRadius, 0);
        lv_obj_set_style_border_width(tile, 0, 0);
        lv_obj_set_style_shadow_width(tile, 0, 0);
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_set_style_clip_corner(tile, true, 0);
        lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        d.tile = tile;

        // Low-contrast center seam stays behind the digit labels.
        lv_obj_t *seam = lv_obj_create(tile);
        lv_obj_remove_style_all(seam);
        lv_obj_set_pos(seam, 0, TileH / 2);
        lv_obj_set_size(seam, TileW, 1);
        lv_obj_set_style_bg_color(seam, lv_color_hex(SeamColor), 0);
        lv_obj_set_style_bg_opa(seam, LV_OPA_COVER, 0);
        lv_obj_remove_flag(seam, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_remove_flag(seam, LV_OBJ_FLAG_CLICKABLE);

        for (int layer = 0; layer < 2; ++layer) {
            lv_obj_t *label = lv_label_create(tile);
            lv_obj_set_pos(label, 0, LabelY);
            lv_obj_set_size(label, TileW, 44);
            lv_obj_set_style_text_font(label, &qiye_watch, 0);
            lv_obj_set_style_text_color(label, lv_color_hex(DigitColor), 0);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
            lv_label_set_text(label, "-");
            lv_obj_remove_flag(label, LV_OBJ_FLAG_CLICKABLE);
            if (layer == 0) {
                d.oldLabel = label;
                lv_obj_add_flag(label, LV_OBJ_FLAG_HIDDEN);
            } else {
                d.newLabel = label;
            }
        }
    }

    colonLabel = lv_label_create(parent);
    lv_obj_set_pos(colonLabel, 92, ColonY);
    lv_obj_set_size(colonLabel, 20, 44);
    lv_obj_set_style_text_font(colonLabel, &qiye_watch, 0);
    lv_obj_set_style_text_color(colonLabel, lv_color_hex(ColonColor), 0);
    lv_obj_set_style_text_align(colonLabel, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_long_mode(colonLabel, LV_LABEL_LONG_CLIP);
    lv_label_set_text(colonLabel, ":");
    lv_obj_remove_flag(colonLabel, LV_OBJ_FLAG_CLICKABLE);

    touchArea = lv_obj_create(parent);
    lv_obj_remove_style_all(touchArea);
    lv_obj_set_pos(touchArea, 14, TileY);
    lv_obj_set_size(touchArea, AreaW, TileH);
    lv_obj_set_style_bg_opa(touchArea, LV_OPA_TRANSP, 0);
    lv_obj_remove_flag(touchArea, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(touchArea, LV_OBJ_FLAG_CLICKABLE);
    if (longPress) lv_obj_add_event_cb(touchArea, longPress, LV_EVENT_LONG_PRESSED, nullptr);
    if (shortClick) lv_obj_add_event_cb(touchArea, shortClick, LV_EVENT_SHORT_CLICKED, nullptr);
    return touchArea;
}

inline bool active() { return ready; }

inline void update(const char *value, bool valid) {
    if (!ready) return;
    char next[TileCount];
    if (valid && value && strlen(value) >= 5 && value[2] == ':') {
        next[0] = value[0];
        next[1] = value[1];
        next[2] = value[3];
        next[3] = value[4];
    } else {
        next[0] = next[1] = next[2] = next[3] = '-';
        valid = false;
    }
    if (animating) {
        bool same = true;
        for (int i = 0; i < TileCount; ++i) {
            const char current = digits[i].moving ? digits[i].target : digits[i].shown;
            if (current != next[i]) { same = false; break; }
        }
        if (same) return;
        finishAnim(true);
    }
    if (!placed) {
        placeDirect(next);
        placed = true;
        return;
    }
    bool any = false;
    bool animate = valid;
    for (int i = 0; i < TileCount; ++i) {
        if (next[i] != digits[i].shown) any = true;
        if (digits[i].shown < '0' || digits[i].shown > '9' || next[i] < '0' || next[i] > '9') animate = false;
    }
    if (!any) return;
    if (!animate) {
        placeDirect(next);
        return;
    }
    for (int i = 0; i < TileCount; ++i) {
        if (next[i] == digits[i].shown) continue;
        Digit &d = digits[i];
        d.target = next[i];
        d.moving = true;
        char oldText[2] = {d.shown, '\0'};
        char newText[2] = {next[i], '\0'};
        lv_label_set_text(d.oldLabel, oldText);
        lv_label_set_text(d.newLabel, newText);
        lv_obj_remove_flag(d.oldLabel, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_y(d.oldLabel, LabelY);
        lv_obj_set_y(d.newLabel, LabelY + TileH);
    }
    animating = true;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, &animTag);
    lv_anim_set_values(&anim, 0, TileH);
    lv_anim_set_duration(&anim, AnimMs);
    lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
    lv_anim_set_exec_cb(&anim, animExec);
    lv_anim_set_ready_cb(&anim, animReady);
    lv_anim_start(&anim);
}
}
