/* qeaf_font.h - embedded typefaces for the CodeEditor QEAPP.
 *
 * The QEAF runtime rasterises every string with its fixed 8x8 ASCII face and
 * ignores manifest.font (docs/FONTS.md), and a freestanding .qen has no libc
 * or allocator for a TTF engine. So the app ships its own anti-aliased
 * bitmap faces - Roboto for chrome, Roboto Mono for code - generated offline
 * by tools/gen_font.py into qeaf_font_data.h (4-bit alpha per pixel).
 *
 * qeaf_font.c composites each glyph over fg/bg as RGB565 and hands whole
 * strings to api->blit_pixels: one call per run, not one per glyph. If a
 * table ever lacks blit_pixels it degrades to the runtime's own text call.
 *
 * All sizes are canvas pixels. "bold" is a real Bold face, not a smear.
 */
#ifndef QEAF_FONT_H
#define QEAF_FONT_H

#include <stdint.h>

#include "qeaf_api.h"

#define QF_ASCII_FIRST 32
#define QF_ASCII_COUNT 95

/* Canvas width, only used to stop blitting past the right edge of a very
 * long string. */
#define QF_CANVAS_W 720

/* Pixel sizes the app asks for at 100% OS font scale. */
#define QF_CODE_SIZE 20 /* Roboto Mono 20 px: 12 px cell, 27 px line */
#define QF_NAME_SIZE 30 /* Roboto Mono 30 px: 18 px cell, 41 px line */

/* One ASCII glyph. The ink box is relative to the pen position on the
 * baseline: x0 may be negative (left overhang), y0 is negative above it. */
typedef struct {
    uint8_t adv;  /* pen advance, whole pixels */
    int8_t x0;    /* ink box left edge */
    int8_t y0;    /* ink box top edge, <= 0 */
    uint8_t w;    /* ink box width, 0 for blank glyphs */
    uint8_t h;    /* ink box height */
    uint16_t off; /* byte offset into the face bitmap blob */
} qf_glyph_t;

typedef struct {
    uint8_t size;    /* em size in px */
    uint8_t ascent;  /* px above the baseline */
    uint8_t descent; /* px below the baseline */
    const qf_glyph_t *glyphs; /* 95 entries, ASCII 32..126 */
    const uint8_t *bits;      /* rows packed 2 pixels/byte, low nibble first */
} qf_face_t;

/* UI faces: nearest generated pixel size to base * pct / 100. */
int qf_ui_size(int base, int pct);
int qf_ui_line_h(int size, int bold);
int qf_text_w(int size, int bold, const char *s);

/* Draws `s` with its line box (ascent + descent) starting at (x, y). */
void qf_text(const qeaf_app_api_v6 *api, int x, int y, int size, int bold,
             const char *s, uint16_t fg, uint16_t bg);
void qf_text_centered(const qeaf_app_api_v6 *api, int x, int y, int w, int h,
                      int size, int bold, const char *s,
                      uint16_t fg, uint16_t bg);

/* Monospace face for the editor grid and the name field. */
int qf_mono_size(int base, int pct);
int qf_mono_adv(int size);
int qf_mono_line_h(int size);
void qf_mono_text(const qeaf_app_api_v6 *api, int x, int y, int size,
                  const char *s, uint16_t fg, uint16_t bg);

#endif /* QEAF_FONT_H */
