// Load the complete Chinese font from /qiye/fonts/qiye_cn.qfont into PSRAM.
#include <Arduino.h>
#include <SD_MMC.h>
#include <lvgl.h>
#include <esp_rom_crc.h>
#include <string.h>
#include "QiyeFont.h"

extern "C" {
LV_FONT_DECLARE(qiye_cn);
}

namespace {
constexpr const char *FontPath = "/qiye/fonts/qiye_cn.qfont";
constexpr uint32_t HeaderSize = 96;
constexpr uint32_t MaxBytes = 2 * 1024 * 1024;

uint8_t *raw = nullptr;
uint32_t rawSize = 0;
lv_font_fmt_txt_glyph_dsc_t *glyphDsc = nullptr;
lv_font_fmt_txt_cmap_t *cmaps = nullptr;
lv_font_fmt_txt_kern_pair_t *kern = nullptr;
lv_font_fmt_txt_dsc_t *fontDsc = nullptr;
lv_font_t loadedFont = {};
bool activeLoaded = false;
uint32_t loadedBytes = 0;
const char *stateText = "内置兜底";

inline uint16_t u16(const uint8_t *p) { return uint16_t(p[0]) | uint16_t(p[1]) << 8; }
inline uint32_t u32(const uint8_t *p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
inline bool inside(uint32_t offset, uint32_t length, uint32_t total) {
    return offset <= total && length <= total - offset;
}

void discard() {
    free(raw); raw = nullptr; rawSize = 0;
    free(glyphDsc); glyphDsc = nullptr;
    free(cmaps); cmaps = nullptr;
    free(kern); kern = nullptr;
    free(fontDsc); fontDsc = nullptr;
    memset(&loadedFont, 0, sizeof(loadedFont));
    activeLoaded = false;
    loadedBytes = 0;
}

bool reject(const char *reason) {
    discard();
    stateText = reason;
    return false;
}

bool load() {
    if (!SD_MMC.exists(FontPath)) return reject("未安装外置字库");
    File file = SD_MMC.open(FontPath, FILE_READ);
    if (!file) return reject("外置字库无法打开");
    const size_t size = file.size();
    if (size < HeaderSize || size > MaxBytes) { file.close(); return reject("字库文件大小无效"); }
    uint8_t *buffer = static_cast<uint8_t *>(ps_malloc(size));
    if (!buffer) { file.close(); return reject("字库缓存内存不足"); }
    size_t got = 0;
    while (got < size) {
        const size_t n = file.read(buffer + got, size - got);
        if (!n) break;
        got += n;
    }
    file.close();
    if (got != size) { free(buffer); return reject("字库读取失败"); }
    raw = buffer;
    rawSize = static_cast<uint32_t>(size);

    if (memcmp(buffer, "QYF1", 4) || u16(buffer + 4) != 1 || u16(buffer + 6) != HeaderSize ||
        u32(buffer + 8) != rawSize)
        return reject("字库文件头无效");
    if (esp_rom_crc32_le(0, buffer + HeaderSize, rawSize - HeaderSize) != u32(buffer + 12))
        return reject("字库校验失败");

    const uint16_t lineHeight = u16(buffer + 16);
    const uint16_t baseLine = u16(buffer + 18);
    const uint8_t bpp = buffer[20];
    const uint8_t cmapCount = buffer[21];
    const uint8_t kernClasses = buffer[22];
    const uint32_t glyphCount = u32(buffer + 24);
    const uint32_t bitmapBytes = u32(buffer + 28);
    const uint32_t kernScale = u32(buffer + 32);
    const uint32_t pairCount = u32(buffer + 36);
    const int16_t underlinePos = static_cast<int16_t>(u16(buffer + 40));
    const uint16_t underlineThick = u16(buffer + 42);
    const uint32_t bitmapOffset = u32(buffer + 44);
    const uint32_t glyphsOffset = u32(buffer + 48);
    const uint32_t cmapMetaOffset = u32(buffer + 52);
    const uint32_t kernIdsOffset = u32(buffer + 60);
    const uint32_t kernValuesOffset = u32(buffer + 64);

    if (bpp != 2 || !cmapCount || cmapCount > 64 || kernClasses != 0 || glyphCount < 1 ||
        glyphCount > 12000 || !bitmapBytes || bitmapBytes > (1u << 20) || !lineHeight ||
        kernScale > 65535 || pairCount > 50000)
        return reject("字库参数无效");
    if (!inside(bitmapOffset, bitmapBytes, rawSize) ||
        !inside(glyphsOffset, glyphCount * 12u, rawSize) ||
        !inside(cmapMetaOffset, uint32_t(cmapCount) * 20u, rawSize))
        return reject("字库数据区无效");
    if (pairCount && (!inside(kernIdsOffset, pairCount * 4u, rawSize) ||
                      !inside(kernValuesOffset, pairCount, rawSize)))
        return reject("字库字距区无效");

    glyphDsc = static_cast<lv_font_fmt_txt_glyph_dsc_t *>(
        ps_malloc(glyphCount * sizeof(lv_font_fmt_txt_glyph_dsc_t)));
    if (!glyphDsc) return reject("字库缓存内存不足");
    memset(glyphDsc, 0, glyphCount * sizeof(lv_font_fmt_txt_glyph_dsc_t));
    const uint8_t *g = buffer + glyphsOffset;
    for (uint32_t i = 0; i < glyphCount; ++i, g += 12) {
        const uint32_t index = u32(g);
        const uint32_t adv = u16(g + 4);
        if (index > bitmapBytes || adv > 0xfff) return reject("字库字形索引无效");
        glyphDsc[i].bitmap_index = index;
        glyphDsc[i].adv_w = adv;
        glyphDsc[i].box_w = g[6];
        glyphDsc[i].box_h = g[7];
        glyphDsc[i].ofs_x = static_cast<int8_t>(g[8]);
        glyphDsc[i].ofs_y = static_cast<int8_t>(g[9]);
    }

    cmaps = static_cast<lv_font_fmt_txt_cmap_t *>(
        ps_malloc(cmapCount * sizeof(lv_font_fmt_txt_cmap_t)));
    if (!cmaps) return reject("字库缓存内存不足");
    memset(cmaps, 0, cmapCount * sizeof(lv_font_fmt_txt_cmap_t));
    for (uint32_t i = 0; i < cmapCount; ++i) {
        const uint8_t *m = buffer + cmapMetaOffset + i * 20;
        const uint8_t type = m[10];
        if (type > 3) return reject("字库字符映射无效");
        lv_font_fmt_txt_cmap_t &cm = cmaps[i];
        cm.range_start = u32(m);
        cm.range_length = u16(m + 4);
        cm.glyph_id_start = u16(m + 6);
        cm.list_length = u16(m + 8);
        cm.type = static_cast<lv_font_fmt_txt_cmap_type_t>(type);
        const uint32_t unicodeOffset = u32(m + 12);
        const uint32_t glyphOffset = u32(m + 16);
        if (type == LV_FONT_FMT_TXT_CMAP_SPARSE_TINY || type == LV_FONT_FMT_TXT_CMAP_SPARSE_FULL) {
            if (!cm.list_length || !inside(unicodeOffset, uint32_t(cm.list_length) * 2u, rawSize))
                return reject("字库字符映射无效");
            cm.unicode_list = reinterpret_cast<const uint16_t *>(buffer + unicodeOffset);
        }
        if (type == LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL || type == LV_FONT_FMT_TXT_CMAP_SPARSE_FULL) {
            const uint32_t bytes = uint32_t(cm.list_length) *
                                   (type == LV_FONT_FMT_TXT_CMAP_SPARSE_FULL ? 2u : 1u);
            if (!bytes || !inside(glyphOffset, bytes, rawSize))
                return reject("字库字符映射无效");
            cm.glyph_id_ofs_list = reinterpret_cast<const void *>(buffer + glyphOffset);
        }
    }

    if (pairCount) {
        kern = static_cast<lv_font_fmt_txt_kern_pair_t *>(ps_malloc(sizeof(*kern)));
        if (!kern) return reject("字库缓存内存不足");
        memset(kern, 0, sizeof(*kern));
        kern->glyph_ids = reinterpret_cast<const void *>(buffer + kernIdsOffset);
        kern->values = reinterpret_cast<const int8_t *>(buffer + kernValuesOffset);
        kern->pair_cnt = pairCount;
        kern->glyph_ids_size = 1;
    }

    fontDsc = static_cast<lv_font_fmt_txt_dsc_t *>(ps_malloc(sizeof(*fontDsc)));
    if (!fontDsc) return reject("字库缓存内存不足");
    memset(fontDsc, 0, sizeof(*fontDsc));
    fontDsc->glyph_bitmap = buffer + bitmapOffset;
    fontDsc->glyph_dsc = glyphDsc;
    fontDsc->cmaps = cmaps;
    fontDsc->kern_dsc = kern;
    fontDsc->kern_scale = static_cast<uint16_t>(kernScale);
    fontDsc->cmap_num = cmapCount;
    fontDsc->bpp = bpp;
    fontDsc->kern_classes = 0;
    fontDsc->bitmap_format = LV_FONT_FMT_TXT_PLAIN;

    memset(&loadedFont, 0, sizeof(loadedFont));
    loadedFont.get_glyph_dsc = lv_font_get_glyph_dsc_fmt_txt;
    loadedFont.get_glyph_bitmap = lv_font_get_bitmap_fmt_txt;
    loadedFont.line_height = lineHeight;
    loadedFont.base_line = baseLine;
    loadedFont.subpx = LV_FONT_SUBPX_NONE;
    loadedFont.kerning = LV_FONT_KERNING_NORMAL;
    loadedFont.underline_position = static_cast<int8_t>(underlinePos);
    loadedFont.underline_thickness = static_cast<uint8_t>(underlineThick);
    loadedFont.dsc = fontDsc;
    loadedFont.fallback = nullptr;
    loadedFont.user_data = nullptr;

    activeLoaded = true;
    loadedBytes = rawSize;
    stateText = "外置字库已加载";
    return true;
}
}

extern "C" const lv_font_t *qiye_font_active(void) {
    return activeLoaded ? &loadedFont : &qiye_cn;
}

namespace qiye_font {
bool begin(bool sdMounted) {
    if (!sdMounted) {
        discard();
        stateText = "未挂载 TF 卡";
        Serial.printf("[FONT] %s; using built-in fallback\n", stateText);
        return false;
    }
    const bool ok = reload();
    Serial.printf("[FONT] %s (%u bytes)\n", stateText, unsigned(loadedBytes));
    return ok;
}
bool reload() {
    discard();
    return load();
}
bool loaded() { return activeLoaded; }
uint32_t bytes() { return loadedBytes; }
const char *status() { return stateText; }
}
