#pragma once
#include <Arduino.h>
#include <SD_MMC.h>
#include <lvgl.h>
#include "PetArt.h"

namespace pet_player {
enum Pose { Idle, Task, Focus, Listening, Thinking, Speaking };
static const lv_image_dsc_t *fallback[] = {&pet_idle,&pet_task,&pet_focus,&pet_listening,&pet_thinking,&pet_speaking};
static lv_obj_t *image = nullptr;
static Pose pose = Idle;

static const char *names[] = {"idle", "task", "focus", "listening", "thinking", "speaking"};
constexpr size_t FrameBytes = 96 * 104 * 4;  // BGRA bytes, little-endian LVGL ARGB8888
constexpr uint8_t NoFrame = 255;
static bool mounted = false;
static uint8_t counts[6] = {};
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

inline void reload() {
    current = NoFrame;
    memset(counts, 0, sizeof(counts));
    char path[48];
    for (int state = 0; state < 6; ++state) {
        for (int n = 0; n < 60; ++n) {
            framePath(path, state, n);
            if (!SD_MMC.exists(path)) break;
            File file = SD_MMC.open(path, FILE_READ);
            if (!file || file.size() != FrameBytes) break;
            ++counts[state];
        }
    }
    Serial.printf("[PET] SD mounted; indexed %u/6 states\n", availableStates());
    if (!availableStates() || buffer) return;
    buffer = (uint8_t *)heap_caps_malloc(FrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buffer) {
        Serial.println("[PET] frame allocation failed; using built-in images");
        return;
    }
    frame = pet_idle;
    frame.data = buffer;
}
inline void begin() {
    // Waveshare 3.5B, one-bit mode, no format on mount failure.
    mounted = SD_MMC.setPins(11, 10, 9) && SD_MMC.begin("/sdcard", true, false, 10000);
    if (mounted) reload();
    else Serial.println("[PET] SD mount failed; using built-in images");
}
inline void detach() { image=nullptr; }
inline void tick(uint32_t now) {
    if (!image || !buffer || !counts[pose]) return;
    if (current != NoFrame && (counts[pose] == 1 || now - lastFrame < 250)) return;
    const uint8_t next = current == NoFrame ? 0 : (current + 1) % counts[pose];
    char path[48];
    framePath(path, pose, next);
    File file = SD_MMC.open(path, FILE_READ);
    if (!file || file.read(buffer, FrameBytes) != FrameBytes) {
        counts[pose] = 0;
        lv_image_set_src(image, fallback[pose]);
        Serial.printf("[PET] read failed: %s; using built-in image\n", path);
        return;
    }
    lv_image_cache_drop(&frame);
    current = next;
    lastFrame = now;
    lv_image_set_src(image, &frame);
}
inline void set(Pose value) {
    if (!image) return;
    if (pose == value && lv_image_get_src(image)) return;
    pose = value;
    current = NoFrame;
    if (buffer && counts[pose]) tick(millis());
    else lv_image_set_src(image, fallback[pose]);
}
inline void attach(lv_obj_t *object, Pose value) { image=object;set(value); }
}
