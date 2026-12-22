#pragma once
#include <Arduino.h>
#include <SD_MMC.h>
#include <lvgl.h>
#include "PetArt.h"
#include "PetArtExtra.h"

namespace pet_player {
enum Pose { Idle, Task, Focus, Listening, Thinking, Speaking, Laugh, Run, Sad, Sleep, PoseCount };
// Higher layers override lower ones without restarting the same base pose.
enum Layer { Base, Notice, Complete, Reaction, Voice, LayerCount };
static const lv_image_dsc_t *fallback[PoseCount] = {
    &pet_idle,&pet_task,&pet_focus,&pet_listening,&pet_thinking,&pet_speaking,
    &pet_laugh,&pet_run,&pet_sad,&pet_sleep
};
static lv_obj_t *image = nullptr;
static Pose pose = Idle;
struct Hold { Pose pose = Idle; uint32_t until = 0; bool active = false; };
static Hold holds[LayerCount];

static const char *names[PoseCount] = {
    "idle", "task", "focus", "listening", "thinking", "speaking",
    "laugh", "run", "sad", "sleep"
};
constexpr size_t FrameBytes = 96 * 104 * 4;  // BGRA bytes, little-endian LVGL ARGB8888
constexpr uint8_t NoFrame = 255;
static bool mounted = false;
static uint8_t counts[PoseCount] = {};
static uint8_t *buffer = nullptr;
static lv_image_dsc_t frame = {};
static uint8_t current = NoFrame;
static uint32_t lastFrame = 0;

inline unsigned availableStates() {
    unsigned total = 0;
    for (auto count : counts) total += count != 0;
    return total;
}

inline void framePath(char (&path)[48], int state, int number) {
    snprintf(path, sizeof(path), "/qiye/pet/%s/%02d.rgba", names[state], number);
}

inline void ensureBuffer() {
    if (buffer) return;
    buffer = (uint8_t *)heap_caps_malloc(FrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buffer) {
        Serial.println("[PET] frame allocation failed; using built-in images");
        return;
    }
    frame = pet_idle;
    frame.data = buffer;
}

// LVGL's line-by-line I8 decoder cannot safely transform a scaled sprite.
// Expand our 96x104 indexed poses once into the same BGRA buffer as TF frames.
inline void showBuiltin(uint32_t now) {
    const auto *src = fallback[pose];
    current = NoFrame;
    if (src->header.cf != LV_COLOR_FORMAT_I8) {
        lv_image_set_src(image, src);
        return;
    }
    ensureBuffer();
    if (!buffer) {
        lv_image_set_src(image, &pet_idle);
        return;
    }
    lv_image_cache_drop(&frame);
    const uint8_t *indices = src->data + 256 * 4;
    for (size_t i = 0; i < FrameBytes / 4; ++i)
        memcpy(buffer + 4*i, src->data + 4*indices[i], 4);
    lastFrame = now;
    lv_image_set_src(image, &frame);
}

inline void reload() {
    current = NoFrame;
    memset(counts, 0, sizeof(counts));
    char path[48];
    for (int state = 0; state < PoseCount; ++state) {
        for (int n = 0; n < 60; ++n) {
            framePath(path, state, n);
            if (!SD_MMC.exists(path)) break;
            File file = SD_MMC.open(path, FILE_READ);
            if (!file || file.size() != FrameBytes) break;
            ++counts[state];
        }
    }
    Serial.printf("[PET] SD mounted; indexed %u/%u states\n", availableStates(), unsigned(PoseCount));
    if (availableStates()) ensureBuffer();
}
inline void begin() {
    // Waveshare 3.5B, one-bit mode, no format on mount failure.
    mounted = SD_MMC.setPins(11, 10, 9) && SD_MMC.begin("/sdcard", true, false, 10000);
    memset(holds, 0, sizeof(holds));
    if (mounted) reload();
    else Serial.println("[PET] SD mount failed; using built-in images");
}
inline void detach() { image=nullptr; }
inline bool expired(const Hold &hold, uint32_t now) {
    return hold.until && int32_t(now - hold.until) >= 0;
}
inline Pose resolve(uint32_t now) {
    for (auto &hold : holds)
        if (hold.active && expired(hold, now)) hold.active = false;
    for (int i = LayerCount - 1; i >= 0; --i)
        if (holds[i].active) return holds[i].pose;
    return pose;
}
inline void animate(uint32_t now) {
    if (!image || !buffer || !counts[pose]) return;
    if (current != NoFrame && (counts[pose] == 1 || now - lastFrame < 250)) return;
    const uint8_t next = current == NoFrame ? 0 : (current + 1) % counts[pose];
    char path[48];
    framePath(path, pose, next);
    File file = SD_MMC.open(path, FILE_READ);
    if (!file || file.read(buffer, FrameBytes) != FrameBytes) {
        counts[pose] = 0;
        showBuiltin(now);
        Serial.printf("[PET] read failed: %s; using built-in image\n", path);
        return;
    }
    lv_image_cache_drop(&frame);
    current = next;
    lastFrame = now;
    lv_image_set_src(image, &frame);
}
inline void show(Pose value, uint32_t now) {
    if (!image) return;
    if (pose == value && lv_image_get_src(image)) return;
    pose = value;
    current = NoFrame;
    if (buffer && counts[pose]) animate(now);
    else showBuiltin(now);
}
inline void sync(uint32_t now) {
    const Pose want = resolve(now);
    if (image) show(want, now);
}
inline void hold(Layer layer, Pose value, uint32_t now, uint32_t duration = 0) {
    auto &slot = holds[layer];
    slot.pose = value;
    slot.until = duration ? now + duration : 0;
    slot.active = true;
    sync(now);
}
inline void clearLayer(Layer layer, uint32_t now) {
    holds[layer].active = false;
    sync(now);
}
// The object owns this short hop. LVGL removes it when the page is destroyed.
inline void hop(bool celebrate=false) {
    if (!image) return;
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a,image);
    lv_anim_set_values(&a,0,100);
    lv_anim_set_duration(&a,celebrate?420:310);
    lv_anim_set_repeat_count(&a,celebrate?2:1);
    lv_anim_set_exec_cb(&a,[](void *obj,int32_t t) {
        lv_obj_set_style_translate_y(static_cast<lv_obj_t *>(obj),-12*t*(100-t)/2500,0);
    });
    lv_anim_start(&a);
}
inline bool layerActive(Layer layer, uint32_t now) {
    if (holds[layer].active && expired(holds[layer], now)) holds[layer].active = false;
    return holds[layer].active;
}
inline void clearScene() {
    // Keep the one-shot completion pose across the redraw it triggers.
    holds[Base].active = holds[Notice].active = holds[Reaction].active = holds[Voice].active = false;
}
inline void set(Pose value) { hold(Base, value, millis(), 0); }
inline void tick(uint32_t now) {
    sync(now);
    animate(now);
}
inline void attach(lv_obj_t *object, Pose value) {
    image = object;
    const uint32_t now = millis();
    holds[Base] = {value, 0, true};
    const Pose want = resolve(now);
    if (pose == want && buffer && counts[want] && current != NoFrame) {
        lv_image_set_src(image, &frame);
    } else {
        show(want, now);
    }
}
}
