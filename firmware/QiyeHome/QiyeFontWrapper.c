// LVGL fallback for text outside the built-in UI alphabet. Keep the advance
// and the actual pixels at the size of the label that requested the glyph.
#include "QiyeFont.h"

static int scaled(int value, int to, int from) {
    return (value * to + (value < 0 ? -from / 2 : from / 2)) / from;
}

static bool describe(const lv_font_t *font, lv_font_glyph_dsc_t *out,
                     uint32_t letter, uint32_t next) {
    const lv_font_t *real = qiye_font_active();
    if (!real->get_glyph_dsc(real, out, letter, next)) return false;
    // The original TF card and built-in fallback are 18px, newer cards 20px.
    lv_font_glyph_dsc_t em;
    if (!real->get_glyph_dsc(real, &em, 0x4e00, 0)) return false;
    const int to = *(const uint8_t *)font->dsc, from = em.adv_w;
    out->adv_w = scaled(out->adv_w, to, from);
    out->box_w = scaled(out->box_w, to, from);
    out->box_h = scaled(out->box_h, to, from);
    out->ofs_x = scaled(out->ofs_x, to, from);
    out->ofs_y = scaled(out->ofs_y, to, from);
    return true;
}

// Both QYF1 and qiye_cn use continuous, uncompressed 2-bit pixels.
static unsigned pixel(const uint8_t *bits, unsigned i) {
    return ((bits[i / 4] >> (6 - 2 * (i % 4))) & 3) * 85;
}

static const void *bitmap(lv_font_glyph_dsc_t *g, lv_draw_buf_t *buf) {
    const lv_font_t *real = qiye_font_active();
    const lv_font_fmt_txt_dsc_t *data = real->dsc;
    const lv_font_fmt_txt_glyph_dsc_t *src = &data->glyph_dsc[g->gid.index];
    if (src->box_w == g->box_w && src->box_h == g->box_h) {
        lv_font_glyph_dsc_t original = *g;
        original.resolved_font = real;
        return real->get_glyph_bitmap(&original, buf);
    }
    // Bilinear sampling directly into LVGL's A8 buffer, no allocation per glyph.
    const uint8_t *bits = data->glyph_bitmap + src->bitmap_index;
    const int w = src->box_w, h = src->box_h;
    const int dx = g->box_w > 1 ? 256 * (w - 1) / (g->box_w - 1) : 0;
    const int dy = g->box_h > 1 ? 256 * (h - 1) / (g->box_h - 1) : 0;
    for (int y = 0; y < g->box_h; ++y) {
        uint8_t *row = buf->data + y * buf->header.stride;
        const int sy = y * dy >> 8, fy = y * dy & 255;
        const int down = sy + 1 < h ? w : 0;
        for (int x = 0; x < g->box_w; ++x) {
            const int sx = x * dx >> 8, fx = x * dx & 255;
            const int a = sy * w + sx, b = a + (sx + 1 < w);
            const int top = (256 - fx) * pixel(bits, a) + fx * pixel(bits, b);
            const int bottom = (256 - fx) * pixel(bits, a + down) + fx * pixel(bits, b + down);
            row[x] = ((256 - fy) * top + fy * bottom + 32768) >> 16;
        }
    }
    return buf;
}

#define QIYE_FALLBACK(px) \
    static const uint8_t size_##px = px; \
    const lv_font_t qiye_fallback_##px = { \
        .get_glyph_dsc = describe, .get_glyph_bitmap = bitmap, \
        .line_height = px, .dsc = &size_##px, .fallback = LV_FONT_DEFAULT \
    }

QIYE_FALLBACK(14);
QIYE_FALLBACK(16);
QIYE_FALLBACK(18);
QIYE_FALLBACK(20);
QIYE_FALLBACK(22);
