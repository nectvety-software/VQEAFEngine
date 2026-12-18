/* qeaf_font.c - embedded bitmap-font renderer (see qeaf_font.h).
 *
 * Freestanding: no libc calls, one static band buffer (RGB565) that is
 * refilled per text run and blitted once. Glyphs are 4-bit alpha; a 16-entry
 * LUT per draw blends fg over bg with integer RGB565 maths.
 */
#include <stdint.h>

#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_font.h"
#include "qeaf_font_data.h"

/* One text run: at most the canvas width and the tallest line we ship
 * (Roboto Mono 30 px: ascent 32 + descent 9 = 41). */
#define QF_BAND_W QF_CANVAS_W
#define QF_BAND_H 44

static uint16_t g_band[QF_BAND_H * QF_BAND_W];

static const qf_face_t *face_nearest(const qf_face_t *table, int count,
                                     int size)
{
    const qf_face_t *best = 0;
    int best_d = 0, i;
    for(i = 0; i < count; i++) {
        int d = (int)table[i].size - size;
        if(d < 0) d = -d;
        if(best == 0 || d < best_d) {
            best = &table[i];
            best_d = d;
        }
    }
    return best;
}

static const qf_face_t *ui_face(int size, int bold)
{
    if(bold)
        return face_nearest(qf_ui_bold_faces, QF_UI_BOLD_FACES_N, size);
    return face_nearest(qf_ui_regular_faces, QF_UI_REGULAR_FACES_N, size);
}

static const qf_face_t *mono_face(int size)
{
    return face_nearest(qf_mono_regular_faces, QF_MONO_REGULAR_FACES_N, size);
}

int qf_ui_size(int base, int pct)
{
    const qf_face_t *t = qf_ui_bold_faces;
    int n = QF_UI_BOLD_FACES_N;
    int want, best = 0, best_d = 0, i;
    if(pct <= 0) pct = 100;
    want = (base * pct + 50) / 100;
    for(i = 0; i < n; i++) {
        int d = (int)t[i].size - want;
        if(d < 0) d = -d;
        if(i == 0 || d < best_d) {
            best = (int)t[i].size;
            best_d = d;
        }
    }
    return best;
}

int qf_mono_size(int base, int pct)
{
    const qf_face_t *t = qf_mono_regular_faces;
    int n = QF_MONO_REGULAR_FACES_N;
    int want, best = 0, best_d = 0, i;
    if(pct <= 0) pct = 100;
    want = (base * pct + 50) / 100;
    for(i = 0; i < n; i++) {
        int d = (int)t[i].size - want;
        if(d < 0) d = -d;
        if(i == 0 || d < best_d) {
            best = (int)t[i].size;
            best_d = d;
        }
    }
    return best;
}

int qf_ui_line_h(int size, int bold)
{
    const qf_face_t *f = ui_face(size, bold);
    if(f == 0) return 0;
    return (int)f->ascent + (int)f->descent;
}

int qf_mono_line_h(int size)
{
    const qf_face_t *f = mono_face(size);
    if(f == 0) return 0;
    return (int)f->ascent + (int)f->descent;
}

int qf_mono_adv(int size)
{
    const qf_face_t *f = mono_face(size);
    if(f == 0) return 0;
    return (int)f->glyphs['M' - QF_ASCII_FIRST].adv;
}

static const qf_glyph_t *glyph_of(const qf_face_t *f, unsigned char c)
{
    int idx;
    if(c < QF_ASCII_FIRST || c >= QF_ASCII_FIRST + QF_ASCII_COUNT)
        idx = '?' - QF_ASCII_FIRST;
    else
        idx = (int)c - QF_ASCII_FIRST;
    return &f->glyphs[idx];
}

int qf_text_w(int size, int bold, const char *s)
{
    const qf_face_t *f = ui_face(size, bold);
    int w = 0;
    if(f == 0 || s == 0) return 0;
    while(*s != '\0') {
        w += (int)glyph_of(f, (unsigned char)*s)->adv;
        s++;
    }
    return w;
}

static uint16_t mix565(uint16_t fg, uint16_t bg, unsigned a)
{
    unsigned fr = (fg >> 11) & 31u, fgc = (fg >> 5) & 63u, fb = fg & 31u;
    unsigned br = (bg >> 11) & 31u, bgc = (bg >> 5) & 63u, bb = bg & 31u;
    unsigned r = (br * (15u - a) + fr * a + 7u) / 15u;
    unsigned g = (bgc * (15u - a) + fgc * a + 7u) / 15u;
    unsigned b = (bb * (15u - a) + fb * a + 7u) / 15u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void fill_band(int w, int h, uint16_t colour)
{
    int y, x;
    for(y = 0; y < h; y++) {
        uint16_t *row = g_band + y * QF_BAND_W;
        for(x = 0; x < w; x++) row[x] = colour;
    }
}

static void composite_glyph(const qf_face_t *f, const qf_glyph_t *g,
                            int pen_x, int line_h, int band_w,
                            const uint16_t *lut)
{
    int row, col, stride, gx, gy;
    if(g->w == 0 || g->h == 0) return;
    /* pen_x is band-relative: composite_glyph writes into g_band, which is
     * blitted at the run origin. */
    gx = pen_x + (int)g->x0;
    gy = (int)f->ascent + (int)g->y0;
    stride = ((int)g->w + 1) >> 1;
    for(row = 0; row < (int)g->h; row++) {
        int py = gy + row;
        const uint8_t *src;
        uint16_t *dst;
        if(py < 0 || py >= line_h || py >= QF_BAND_H) continue;
        src = f->bits + g->off + row * stride;
        dst = g_band + py * QF_BAND_W;
        for(col = 0; col < (int)g->w; col++) {
            int px = gx + col;
            uint8_t byte;
            unsigned a;
            if(px < 0 || px >= band_w) continue;
            byte = src[col >> 1];
            a = (col & 1) ? (unsigned)(byte >> 4) : (unsigned)(byte & 15u);
            if(a != 0u) dst[px] = lut[a];
        }
    }
}

static void draw_face_text(const qeaf_app_api_v6 *api, const qf_face_t *f,
                           int x, int y, const char *s, uint16_t fg,
                           uint16_t bg)
{
    uint16_t lut[16];
    int line_h = (int)f->ascent + (int)f->descent;
    int a, origin_x;
    const char *p = s;

    if(line_h <= 0 || line_h > QF_BAND_H || api->blit_pixels == 0) return;
    for(a = 0; a < 16; a++) lut[a] = mix565(fg, bg, (unsigned)a);

    origin_x = x;
    while(*p != '\0' && origin_x < QF_CANVAS_W) {
        int chunk_w = 0, pen = 0;
        const char *q = p;
        while(*q != '\0') {
            int adv = (int)glyph_of(f, (unsigned char)*q)->adv;
            if(chunk_w + adv > QF_BAND_W) break;
            chunk_w += adv;
            q++;
        }
        if(chunk_w <= 0) break;
        fill_band(chunk_w, line_h, bg);
        while(p < q) {
            const qf_glyph_t *g = glyph_of(f, (unsigned char)*p);
            composite_glyph(f, g, pen, line_h, chunk_w, lut);
            pen += (int)g->adv;
            p++;
        }
        (void)api->blit_pixels(origin_x, y, chunk_w, line_h, QF_BAND_W,
                               g_band);
        origin_x += chunk_w;
    }
}

static void draw_runtime_text(const qeaf_app_api_v6 *api, int x, int y,
                              const char *s, int size, int bold,
                              uint16_t fg, uint16_t bg)
{
    qeaf_md_text(api, x, y, s, (uint32_t)size,
                 bold ? QEAF_TEXT_WEIGHT_BOLD : QEAF_TEXT_WEIGHT_REGULAR,
                 fg, bg);
}

void qf_text(const qeaf_app_api_v6 *api, int x, int y, int size, int bold,
             const char *s, uint16_t fg, uint16_t bg)
{
    const qf_face_t *f;
    if(api == 0 || s == 0) return;
    f = ui_face(size, bold);
    if(f == 0 || api->blit_pixels == 0) {
        draw_runtime_text(api, x, y, s, size, bold, fg, bg);
        return;
    }
    draw_face_text(api, f, x, y, s, fg, bg);
}

void qf_text_centered(const qeaf_app_api_v6 *api, int x, int y, int w, int h,
                      int size, int bold, const char *s,
                      uint16_t fg, uint16_t bg)
{
    const qf_face_t *f;
    int tw, lh;
    if(api == 0 || s == 0) return;
    f = ui_face(size, bold);
    if(f == 0 || api->blit_pixels == 0) {
        qeaf_md_text_centered(api, x, y, w, h, s, (uint32_t)size,
                              bold ? QEAF_TEXT_WEIGHT_BOLD
                                   : QEAF_TEXT_WEIGHT_REGULAR,
                              fg, bg);
        return;
    }
    tw = qf_text_w(size, bold, s);
    lh = (int)f->ascent + (int)f->descent;
    draw_face_text(api, f, x + (w - tw) / 2, y + (h - lh) / 2, s, fg, bg);
}

void qf_mono_text(const qeaf_app_api_v6 *api, int x, int y, int size,
                  const char *s, uint16_t fg, uint16_t bg)
{
    const qf_face_t *f;
    if(api == 0 || s == 0) return;
    f = mono_face(size);
    if(f == 0 || api->blit_pixels == 0) {
        draw_runtime_text(api, x, y, s, size, 0, fg, bg);
        return;
    }
    draw_face_text(api, f, x, y, s, fg, bg);
}
