/* Moments Lab - interactive playground for qeaf_moments.h (ABI v8).
 *
 * Shows one UI Moment at a time with a dot ring, a central shape and a phase
 * bar; a 6x3 grid pages through all 36 presets from the UI Moments collection
 * (github.com/guanno-ai/ui-moments). Text uses qeaf_fonts.h (Inter).
 *
 * Canvas 720x1560, arm64 manifest; host builds override to x86_64.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_moments.h"
#include "qeaf_responsive.h"
#include "qeaf_fonts.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560
#define HDR_H 100

#define STAGE_X 24
#define STAGE_Y 116
#define STAGE_W 672
#define STAGE_H 470

#define ANIM_X 48
#define ANIM_Y 220
#define ANIM_W 624
#define ANIM_H 340

#define RING_CX 360
#define RING_CY 350
#define RING_R 110

#define BAR_X 48
#define BAR_Y 520
#define BAR_W 624
#define BAR_H 8

#define GRID_HEAD_Y 600
#define GRID_X0 24
#define GRID_Y0 636
#define CHIP_W 104
#define CHIP_H 64
#define CHIP_GX 8
#define CHIP_GY 10
#define GRID_COLS 6
#define GRID_ROWS 3
#define GRID_PER_PAGE (GRID_COLS * GRID_ROWS)

#define PAGE_Y 866
#define PAGE_CHIP_W 150
#define PAGE_CHIP_H 36

#define INFO_X 24
#define INFO_Y 920
#define INFO_W 672
#define INFO_H 300

#define COL_BG 0x0861u
#define COL_CARD 0x18E3u
#define COL_CARD_LIGHT 0x2945u
#define COL_PRIMARY 0x0A7Eu
#define COL_PRIMARY_LIGHT 0x2D7Fu
#define COL_ACCENT 0xFD20u
#define COL_TEXT 0xFFFFu
#define COL_SOFT 0x8410u
#define COL_DIM 0x4208u

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static uint32_t g_now;
static uint32_t g_start;
static int32_t g_index;
static int32_t g_page;

/* Responsive layout: one LayoutMetrics drives the grid, and the page/index
 * survive a metrics change through qeaf_resp_state_t. */
static qeaf_resp_metrics_t g_metrics;
static qeaf_resp_metrics_t g_prev_metrics;
static qeaf_resp_state_t g_resp_state;
static int32_t g_columns;
static int32_t g_per_page;
static int32_t g_page_count;
static int32_t g_chip_w;
static int32_t g_chip_h;
static int32_t g_margin;
static int32_t g_gap;

/* 12 points of a circle, radius 100 (integer). */
static const int8_t RING_X[12] = { 0, 50, 87, 100, 87, 50, 0, -50, -87, -100, -87, -50 };
static const int8_t RING_Y[12] = { -100, -87, -50, 0, 50, 87, 100, 87, 50, 0, -50, -87 };

/* ---- text helpers ------------------------------------------------------ */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    unsigned int u;
    if(v < 0) {
        *p++ = '-';
        u = (unsigned int)(-(v + 1)) + 1u;
    } else {
        u = (unsigned int)v;
    }
    if(u == 0u) {
        *p++ = '0';
        return p;
    }
    while(u > 0u && n < 12) {
        digits[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static int text_w(const char *s, uint32_t size, uint32_t weight)
{
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)size, COL_TEXT, COL_BG);
    if(s == NULL) return 0;
    return qeaf_fonts_measure(&style, s);
}

static int line_h(uint32_t size)
{
    return qeaf_fonts_line_height((int32_t)size);
}

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg, uint32_t weight)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_center(int cx, int y, const char *s, uint32_t size,
                        uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(cx - text_w(s, size, weight) / 2, y, s, size, fg, bg, weight);
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void rect(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g_api == NULL) return;
    (void)g_api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void log_text(const char *text)
{
    if(g_api != NULL) g_api->log_utf8(text);
}

/* Recomputes LayoutMetrics from the canvas and reflows the grid. Page and
 * selected preset are carried through qeaf_resp_state_t on purpose. */
static void layout_update(void)
{
    qeaf_resp_config_t config;
    for(size_t i = 0; i < sizeof(config); i++)
        ((unsigned char *)&config)[i] = 0;
    config.output.width_px = SCREEN_W;
    config.output.height_px = SCREEN_H;
    config.output.physical_w_mm = 68;    /* Redmi Note 7 Pro panel */
    config.output.physical_h_mm = 147;
    config.output.transform = 0;
    config.output.input = QEAF_RESP_INPUT_TOUCH;

    g_prev_metrics = g_metrics;
    g_resp_state.page = g_page;
    g_resp_state.focused = g_index;
    g_metrics = qeaf_resp_update(&config);
    (void)qeaf_resp_reflow(&g_prev_metrics, &g_metrics, &g_resp_state);
    g_page = g_resp_state.page;
    g_index = g_resp_state.focused;

    g_margin = qeaf_resp_dp_to_px(16, g_metrics.scale_q8);
    g_gap = qeaf_resp_dp_to_px(8, g_metrics.scale_q8);
    g_columns = qeaf_resp_columns(&g_metrics, 56, 8);
    int32_t safe_w_px = qeaf_resp_dp_to_px(g_metrics.safe_w,
                                          g_metrics.scale_q8);
    int32_t usable = safe_w_px - 2 * g_margin;
    if(usable < 40) usable = 40;
    if(g_columns > 1)
        g_chip_w = (usable - g_gap * (g_columns - 1)) / g_columns;
    else
        g_chip_w = usable;
    if(g_chip_w < 40) g_chip_w = 40;
    g_chip_h = qeaf_resp_dp_to_px(
        qeaf_resp_touch_target_dp(g_metrics.input), g_metrics.scale_q8);
    if(g_chip_h < 64) g_chip_h = 64;
    g_per_page = g_columns * GRID_ROWS;
    g_page_count = (QEAF_MOMENT_PRESET_COUNT + g_per_page - 1) / g_per_page;
    if(g_page_count < 1) g_page_count = 1;
    if(g_page >= g_page_count) g_page = g_page_count - 1;
}

static void log_metrics(void)
{
    char line[112];
    char *p = put_str(line, "moments-lab: metrics ");
    p = put_int(p, (int)g_metrics.width_dp);
    p = put_str(p, "x");
    p = put_int(p, (int)g_metrics.height_dp);
    p = put_str(p, " dp dpi=");
    p = put_int(p, (int)g_metrics.dpi);
    p = put_str(p, " scale=");
    p = put_int(p, (int)g_metrics.scale_q8);
    p = put_str(p, " cols=");
    p = put_int(p, (int)g_columns);
    p = put_str(p, " chip=");
    p = put_int(p, (int)g_chip_w);
    p = put_str(p, "x");
    p = put_int(p, (int)g_chip_h);
    p = put_str(p, " margin=");
    p = put_int(p, (int)g_margin);
    p = put_str(p, " gap=");
    p = put_int(p, (int)g_gap);
    *p = '\0';
    log_text(line);
}

static uint32_t elapsed_ms(void)
{
    return g_now >= g_start ? g_now - g_start : 0u;
}

/* ---- stage ------------------------------------------------------------- */
static void draw_ring(uint32_t phase)
{
    int32_t head = (int32_t)(phase * 12u / 256u);
    if(head > 11) head = 11;
    for(int i = 0; i < 12; i++) {
        int cx = RING_CX + RING_X[i] * RING_R / 100;
        int cy = RING_CY + RING_Y[i] * RING_R / 100;
        int32_t distance = (head + 12 - i) % 12;
        int r = distance == 0 ? 9 : (distance < 4 ? 5 : 3);
        uint16_t color = distance == 0 ? COL_ACCENT
                        : distance < 4 ? COL_PRIMARY_LIGHT : COL_DIM;
        rect(cx - r, cy - r, r * 2, r * 2, r, color);
    }
}

/* ---- glyph vocabulary -------------------------------------------------- */
static uint16_t mix565(uint16_t a, uint16_t b, uint32_t amount)
{
    if(amount == 0u) return a;
    if(amount >= 256u) return b;
    int32_t ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
    int32_t br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
    int32_t r = ar + (br - ar) * (int32_t)amount / 256;
    int32_t g = ag + (bg - ag) * (int32_t)amount / 256;
    int32_t bl = ab + (bb - ab) * (int32_t)amount / 256;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

static void disc(int cx, int cy, int r, uint16_t color)
{
    if(r > 0) rect(cx - r, cy - r, r * 2, r * 2, r, color);
}

static void bar(int x, int y, int w, int h, uint16_t color)
{
    rect(x, y, w, h, 0, color);
}

static void ring(int cx, int cy, int r, int thickness, uint16_t color)
{
    disc(cx, cy, r, color);
    disc(cx, cy, r - thickness, COL_CARD);
}

static void line(int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = x1 - x0, dy = y1 - y0;
    int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
    int steps = ax > ay ? ax : ay;
    if(steps <= 0) {
        bar(x0, y0, 2, 2, color);
        return;
    }
    for(int i = 0; i <= steps; i += 2)
        bar(x0 + dx * i / steps, y0 + dy * i / steps, 2, 2, color);
}

static void triangle(int cx, int cy, int size, uint16_t color)
{
    for(int row = 0; row < size; row += 3) {
        int half = row / 2;
        bar(cx - half, cy - size / 2 + row, half * 2 + 1, 3, color);
    }
}

static void check_mark(int cx, int cy, int size, uint16_t color)
{
    line(cx - size * 40 / 100, cy, cx - size * 10 / 100, cy + size * 35 / 100, color);
    line(cx - size * 10 / 100, cy + size * 35 / 100, cx + size * 40 / 100,
         cy - size * 35 / 100, color);
}

static void heart(int cx, int cy, int size, uint16_t color)
{
    int r = size / 4;
    disc(cx - r, cy - r / 2, r, color);
    disc(cx + r, cy - r / 2, r, color);
    for(int row = 0; row < size / 2; row += 2) {
        int half = (size / 2) * (size / 2 - row) / (size / 2);
        bar(cx - half, cy + row, half * 2 + 1, 2, color);
    }
}

static void star(int cx, int cy, int size, uint16_t color)
{
    static const int8_t px[5] = { 0, 95, 59, -59, -95 };
    static const int8_t py[5] = { -100, -31, 81, 81, -31 };
    for(int i = 0; i < 5; i++) {
        int j = (i + 2) % 5;
        line(cx + px[i] * size / 100, cy + py[i] * size / 100,
             cx + px[j] * size / 100, cy + py[j] * size / 100, color);
    }
}

/* direction: 0 right, 1 down, 2 plus */
static void arrow(int cx, int cy, int size, int direction, uint16_t color)
{
    if(direction == 0) {
        bar(cx - size / 2, cy - 3, size, 6, color);
        line(cx + size / 2 - 20, cy - 20, cx + size / 2, cy, color);
        line(cx + size / 2 - 20, cy + 20, cx + size / 2, cy, color);
    } else if(direction == 1) {
        bar(cx - 3, cy - size / 2, 6, size, color);
        line(cx - 20, cy + size / 2 - 20, cx, cy + size / 2, color);
        line(cx + 20, cy + size / 2 - 20, cx, cy + size / 2, color);
    } else {
        bar(cx - size / 2, cy - 3, size, 6, color);
        bar(cx - 3, cy - size / 2, 6, size, color);
    }
}

static void bell(int cx, int cy, int size, uint16_t color)
{
    int r = size / 3;
    disc(cx, cy - size / 6, r, color);
    bar(cx - r, cy + size / 6, r * 2, size / 10, color);
    disc(cx, cy + size / 3, size / 12, color);
}

static void lock(int cx, int cy, int size, uint16_t color)
{
    ring(cx, cy - size / 5, size / 3, size / 8, color);
    rect(cx - size / 2, cy - size / 10, size, size / 2, size / 8, color);
    disc(cx, cy + size / 8, size / 14, COL_CARD);
}

static void grid_dots(int cx, int cy, int size, uint32_t phase, uint16_t color)
{
    int step = size / 3;
    int head = (int)(phase * 9u / 256u);
    for(int row = 0; row < 3; row++) {
        for(int col = 0; col < 3; col++) {
            int i = row * 3 + col;
            int r = i == head ? size / 10 : size / 16;
            disc(cx + (col - 1) * step, cy + (row - 1) * step, r,
                 i == head ? COL_ACCENT : color);
        }
    }
}

static void speaker(int cx, int cy, int size, uint16_t color)
{
    rect(cx - size / 2, cy - size / 6, size / 4, size / 3, 2, color);
    for(int col = 0; col < size / 3; col += 2) {
        int half = col / 2;
        bar(cx - size / 4 + col, cy - half, 2, half * 2 + 1, color);
    }
    bar(cx + size / 6, cy - size / 4, 4, size / 2, color);
    bar(cx + size / 3, cy - size / 3, 4, size * 2 / 3, color);
}

static void cart(int cx, int cy, int size, uint16_t color)
{
    line(cx - size / 2, cy - size / 3, cx - size / 4, cy - size / 3, color);
    line(cx - size / 4, cy - size / 3, cx - size / 6, cy + size / 8, color);
    bar(cx - size / 6, cy + size / 8, size * 2 / 3, size / 6, color);
    disc(cx, cy + size / 2, size / 10, color);
    disc(cx + size / 2, cy + size / 2, size / 10, color);
}

static void cube(int cx, int cy, int size, uint32_t phase, uint16_t color)
{
    int wobble = (int)(phase / 16u);
    line(cx - size / 2, cy, cx, cy - size / 2 + wobble, color);
    line(cx, cy - size / 2 + wobble, cx + size / 2, cy, color);
    line(cx + size / 2, cy, cx, cy + size / 2 - wobble, color);
    line(cx, cy + size / 2 - wobble, cx - size / 2, cy, color);
    line(cx - size / 2, cy, cx + size / 2, cy, color);
    line(cx, cy - size / 2 + wobble, cx, cy + size / 2 - wobble, color);
}

static void sun_moon(int cx, int cy, int size, uint32_t value, uint16_t color)
{
    disc(cx, cy, size / 3, color);
    int offset = (int)(value * size / 2 / 256u);
    if(value < 256u && offset > 0)
        disc(cx + offset, cy - size / 6, size / 3, COL_CARD);
    if(value < 200u) {
        uint32_t alpha = (200u - value) * 256u / 200u;
        uint16_t ray = mix565(COL_CARD, color, alpha);
        for(int i = 0; i < 8; i++) {
            int idx = i * 12 / 8;
            line(cx + RING_X[idx] * (size / 3 + 6) / 100,
                 cy + RING_Y[idx] * (size / 3 + 6) / 100,
                 cx + RING_X[idx] * (size / 2 + 12) / 100,
                 cy + RING_Y[idx] * (size / 2 + 12) / 100, ray);
        }
    }
}

static void orbit_pair(int cx, int cy, int radius, uint32_t phase)
{
    int head = (int)(phase * 12u / 256u) % 12;
    int other = (head + 6) % 12;
    for(int i = 0; i < 12; i++) {
        int x = cx + RING_X[i] * radius / 100;
        int y = cy + RING_Y[i] * radius / 100;
        if(i == head) disc(x, y, 10, COL_ACCENT);
        else if(i == other) disc(x, y, 8, COL_TEXT);
        else disc(x, y, 2, COL_DIM);
    }
}

static void switch_pill(int cx, int cy, uint32_t value)
{
    int w = 180, h = 72;
    rect(cx - w / 2, cy - h / 2, w, h, h / 2,
         value > 128u ? COL_PRIMARY : COL_CARD_LIGHT);
    int knob = cx - w / 2 + h / 2 + (int)((w - h) * value / 256u);
    disc(knob, cy, h / 2 - 6, COL_TEXT);
}

static void play_pause(int cx, int cy, int size, uint32_t value)
{
    if(value < 128u) {
        triangle(cx - size / 8, cy, size, COL_TEXT);
    } else {
        bar(cx - size / 4, cy - size / 2, size / 6, size, COL_TEXT);
        bar(cx + size / 8, cy - size / 2, size / 6, size, COL_TEXT);
    }
}

static void ring_head(int cx, int cy, int radius, uint32_t phase)
{
    int head = (int)(phase * 12u / 256u) % 12;
    for(int i = 0; i < 12; i++) {
        int x = cx + RING_X[i] * radius / 100;
        int y = cy + RING_Y[i] * radius / 100;
        int r = i == head ? 9 : 4;
        uint16_t color = i == head ? COL_ACCENT
                        : (i < head ? COL_PRIMARY_LIGHT : COL_DIM);
        disc(x, y, r, color);
    }
}

static void search(int cx, int cy, int size, uint32_t value, uint16_t color)
{
    ring(cx - size / 8, cy - size / 8, size / 3, 8, color);
    line(cx + size / 8, cy + size / 8, cx + size / 2, cy + size / 2, color);
    int typing = (int)(size * value / 256u);
    bar(cx - size / 2, cy + size / 2 - 4, typing, 4, COL_ACCENT);
}

static void slider(int cx, int cy, int width, uint32_t value)
{
    int knob = cx - width / 2 + (int)(width * value / 256u);
    bar(cx - width / 2, cy - 3, width, 6, COL_CARD_LIGHT);
    bar(cx - width / 2, cy - 3, (int)(width * value / 256u), 6, COL_ACCENT);
    disc(knob, cy, 18, COL_TEXT);
}

static void lines(int cx, int cy, int size, uint32_t phase, uint16_t color)
{
    int head = (int)(phase * 3u / 256u) % 3;
    for(int i = 0; i < 3; i++) {
        int w = i == head ? size : size * 2 / 3;
        bar(cx - w / 2, cy - 16 + i * 16, w, 6, i == head ? COL_ACCENT : color);
    }
}

static void page_dots(int cx, int cy, uint32_t phase)
{
    int head = (int)(phase * 5u / 256u) % 5;
    for(int i = 0; i < 5; i++) {
        int r = i == head ? 10 : 5;
        disc(cx + (i - 2) * 32, cy, r, i == head ? COL_ACCENT : COL_SOFT);
    }
}

static void stepper(int cx, int cy, int width, uint32_t value)
{
    bar(cx - width / 2, cy - 2, width, 4, COL_CARD_LIGHT);
    disc(cx - width / 2 + (int)(width * value / 256u), cy, 16, COL_ACCENT);
}

static void pin(int cx, int cy, int size, uint32_t value, uint16_t color)
{
    int lift = (int)(value * size / 4 / 256u);
    disc(cx, cy - size / 4 - lift, size / 4, color);
    disc(cx, cy - size / 4 - lift, size / 12, COL_CARD);
    for(int row = 0; row < size / 3; row += 2) {
        int half = (size / 3 - row) / 2;
        bar(cx - half, cy + row - lift, half * 2 + 1, 2, color);
    }
}

static void constellation(int cx, int cy, int size, uint32_t phase,
                          uint16_t color)
{
    static const int8_t px[5] = { -70, -20, 40, 80, -40 };
    static const int8_t py[5] = { -40, 50, -60, 30, 70 };
    int head = (int)(phase * 5u / 256u) % 5;
    for(int i = 0; i < 5; i++) {
        int j = (i + 1) % 5;
        line(cx + px[i] * size / 100, cy + py[i] * size / 100,
             cx + px[j] * size / 100, cy + py[j] * size / 100,
             i == head ? COL_ACCENT : COL_DIM);
    }
    for(int i = 0; i < 5; i++)
        disc(cx + px[i] * size / 100, cy + py[i] * size / 100,
             i == head ? 8 : 4, i == head ? COL_ACCENT : color);
}

static void copy_glyph(int cx, int cy, int size, uint32_t value, uint16_t color)
{
    int offset = (int)(value * 12u / 256u);
    rect(cx - size / 2, cy - size / 2 - offset, size * 2 / 3, size * 2 / 3, 8,
         COL_CARD_LIGHT);
    rect(cx - size / 3 + offset, cy - size / 3 + offset, size * 2 / 3,
         size * 2 / 3, 8, color);
}

static void draw_glow(void)
{
    for(int r = 92; r >= 28; r -= 12)
        disc(RING_CX, RING_CY, r,
             mix565(COL_CARD, COL_PRIMARY, (uint32_t)(92 - r) * 2u));
}

static void draw_glyph(uint8_t index, uint32_t phase, uint32_t value)
{
    int cx = RING_CX;
    int cy = RING_CY;
    int size = 96 + (int)(value / 8u);
    switch(index) {
    case 0: orbit_pair(cx, cy, RING_R, phase); break;
    case 1: case 7: switch_pill(cx, cy, value); break;
    case 2: case 34: heart(cx, cy, 60 + (int)(value / 4u), COL_ACCENT); break;
    case 3: play_pause(cx, cy, size, value); break;
    case 4: case 10: check_mark(cx, cy, 130, COL_TEXT); break;
    case 5: case 22: case 28: case 35: ring_head(cx, cy, 100, phase); break;
    case 6: arrow(cx, cy, size, 0, COL_TEXT); break;
    case 8: case 12: copy_glyph(cx, cy, size, value, COL_TEXT); break;
    case 9: search(cx, cy, size, value, COL_TEXT); break;
    case 11: case 20: lines(cx, cy, size, phase, COL_TEXT); break;
    case 13: slider(cx, cy, 300, value); break;
    case 14: sun_moon(cx, cy, size, value, COL_ACCENT); break;
    case 15: cube(cx, cy, 140, phase, COL_TEXT); break;
    case 16: cart(cx, cy, 140, COL_TEXT); break;
    case 17: case 31: arrow(cx, cy, size, 2, COL_TEXT); break;
    case 18: {
        int head = (int)(phase * 12u / 256u) % 12;
        line(cx, cy - RING_R, cx + RING_X[head] * RING_R / 100,
             cy + RING_Y[head] * RING_R / 100, COL_DIM);
        disc(cx + RING_X[head] * RING_R / 100,
             cy + RING_Y[head] * RING_R / 100, 12, COL_ACCENT);
        break;
    }
    case 19: arrow(cx, cy, size, 1, COL_TEXT); break;
    case 21: case 26: star(cx, cy, 120, COL_ACCENT); break;
    case 23: speaker(cx, cy, 140, COL_TEXT); break;
    case 24: stepper(cx, cy, 260, value); break;
    case 25: page_dots(cx, cy, phase); break;
    case 27: bell(cx, cy, 130, COL_TEXT); break;
    case 29: lock(cx, cy, 130, COL_TEXT); break;
    case 30: grid_dots(cx, cy, 150, phase, COL_TEXT); break;
    case 32: constellation(cx, cy, 150, phase, COL_TEXT); break;
    case 33: pin(cx, cy, 130, value, COL_ACCENT); break;
    default: disc(cx, cy, 30 + (int)(value / 8u), COL_PRIMARY_LIGHT); break;
    }
}

static void draw_bar(uint32_t phase)
{
    int32_t fill = (int32_t)((int64_t)BAR_W * phase / 256);
    rect(BAR_X, BAR_Y, BAR_W, BAR_H, BAR_H / 2, COL_CARD_LIGHT);
    if(fill > 0) rect(BAR_X, BAR_Y, fill, BAR_H, BAR_H / 2, COL_ACCENT);
}

/* Redraws only the animated region: no text, so a tick stays cheap. */
static void draw_anim(void)
{
    uint32_t elapsed = elapsed_ms();
    uint32_t phase = qeaf_moment_phase((uint8_t)g_index, elapsed);
    const qeaf_moment_preset_t *preset = qeaf_moment_preset((uint8_t)g_index);
    uint32_t value = preset != NULL
        ? qeaf_moment_ease(preset->easing, phase)
        : qeaf_moment_phase_value((uint8_t)g_index, elapsed);
    rect(ANIM_X, ANIM_Y, ANIM_W, ANIM_H, 0, COL_CARD);
    draw_glow();
    draw_ring(phase);
    draw_glyph((uint8_t)g_index, phase, value);
    draw_bar(phase);
}

/* ---- stage text, grid, page and info ------------------------------------ */
static void draw_stage_text(void)
{
    const qeaf_moment_preset_t *preset = qeaf_moment_preset((uint8_t)g_index);
    char line[96];
    char *p;
    text_at(48, 136, preset != NULL ? preset->name : "-", 28, COL_TEXT,
            COL_CARD, 1);
    p = put_str(line, "#");
    p = put_int(p, (int)g_index);
    p = put_str(p, "  ");
    p = put_str(p, qeaf_moment_kind_name(preset != NULL ? preset->kind : 0));
    p = put_str(p, "  ");
    p = put_int(p, preset != NULL ? preset->duration_ms : 0);
    p = put_str(p, " ms  ");
    p = put_str(p, qeaf_moment_easing_name(preset != NULL ? preset->easing : 0));
    *p = '\0';
    text_at(48, 176, line, 14, COL_SOFT, COL_CARD, 0);
    {
        const char *badge = preset == NULL ? "ONCE"
            : preset->loop ? (preset->ping_pong ? "PING" : "LOOP") : "ONCE";
        int w = text_w(badge, 14, 0) + 20;
        rect(696 - w, 140, w, 26, 13, COL_PRIMARY);
        text_center(696 - w / 2, 140 + (26 - line_h(14)) / 2, badge, 14,
                    COL_TEXT, COL_PRIMARY, 0);
    }
}

static void draw_grid(void)
{
    text_at(g_margin, GRID_HEAD_Y, "Presets", 20, COL_TEXT, COL_BG, 1);
    for(int slot = 0; slot < g_per_page; slot++) {
        int32_t index = g_page * g_per_page + slot;
        if(index >= QEAF_MOMENT_PRESET_COUNT) break;
        int col = slot % g_columns;
        int row = slot / g_columns;
        int x = g_margin + col * (g_chip_w + g_gap);
        int y = GRID_Y0 + row * (g_chip_h + g_gap);
        int selected = index == g_index;
        uint16_t bg = selected ? COL_PRIMARY : COL_CARD;
        uint16_t fg = selected ? COL_TEXT : COL_SOFT;
        char number[8];
        char shortname[8];
        char *p = put_int(number, (int)index);
        const char *name = qeaf_moment_name((uint8_t)index);
        int n = 0;
        *p = '\0';
        while(name[n] != '\0' && n < 7) {
            shortname[n] = name[n];
            n++;
        }
        shortname[n] = '\0';
        rect(x, y, g_chip_w, g_chip_h, 14, bg);
        text_at(x + 8, y + 5, number, 11, fg, bg, 1);
        text_center(x + g_chip_w / 2, y + g_chip_h - line_h(11) - 8, shortname,
                    11, fg, bg, 0);
    }
}

static void draw_page(void)
{
    char line[16];
    char *p;
    int32_t next_x = SCREEN_W - g_margin - PAGE_CHIP_W;
    rect(g_margin, PAGE_Y, PAGE_CHIP_W, PAGE_CHIP_H, PAGE_CHIP_H / 2, COL_CARD);
    text_center(g_margin + PAGE_CHIP_W / 2,
                PAGE_Y + (PAGE_CHIP_H - line_h(13)) / 2,
                "< Prev", 13, COL_SOFT, COL_CARD, 0);
    rect(next_x, PAGE_Y, PAGE_CHIP_W, PAGE_CHIP_H, PAGE_CHIP_H / 2, COL_CARD);
    text_center(next_x + PAGE_CHIP_W / 2,
                PAGE_Y + (PAGE_CHIP_H - line_h(13)) / 2,
                "Next >", 13, COL_SOFT, COL_CARD, 0);
    p = put_int(line, (int)g_page + 1);
    p = put_str(p, " / ");
    p = put_int(p, (int)g_page_count);
    *p = '\0';
    text_center(360, PAGE_Y + (PAGE_CHIP_H - line_h(13)) / 2, line, 13,
                COL_SOFT, COL_BG, 0);
}

static void draw_info(void)
{
    const qeaf_moment_preset_t *preset = qeaf_moment_preset((uint8_t)g_index);
    uint32_t elapsed = elapsed_ms();
    uint32_t phase = qeaf_moment_phase((uint8_t)g_index, elapsed);
    uint32_t value = qeaf_moment_phase_value((uint8_t)g_index, elapsed);
    qeaf_moment_spring_t spring;
    char line[112];
    char *p;

    rect(INFO_X, INFO_Y, INFO_W, INFO_H, 24, COL_CARD);
    text_at(48, INFO_Y + 16, "Animation state", 18, COL_TEXT, COL_CARD, 1);

    p = put_str(line, "preset ");
    p = put_int(p, (int)g_index);
    p = put_str(p, " - ");
    p = put_str(p, preset != NULL ? preset->name : "-");
    *p = '\0';
    text_at(48, INFO_Y + 50, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "kind ");
    p = put_str(p, qeaf_moment_kind_name(preset != NULL ? preset->kind : 0));
    p = put_str(p, "  easing ");
    p = put_str(p, qeaf_moment_easing_name(preset != NULL ? preset->easing : 0));
    p = put_str(p, "  duration ");
    p = put_int(p, preset != NULL ? preset->duration_ms : 0);
    p = put_str(p, " ms");
    *p = '\0';
    text_at(48, INFO_Y + 78, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "phase ");
    p = put_int(p, (int)phase);
    p = put_str(p, " / 256   eased ");
    p = put_int(p, (int)value);
    *p = '\0';
    text_at(48, INFO_Y + 106, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "loop ");
    p = put_int(p, preset != NULL ? preset->loop : 0);
    p = put_str(p, "  ping-pong ");
    p = put_int(p, preset != NULL ? preset->ping_pong : 0);
    p = put_str(p, "  elapsed ");
    p = put_int(p, (int)elapsed);
    p = put_str(p, " ms");
    *p = '\0';
    text_at(48, INFO_Y + 134, line, 13, COL_SOFT, COL_CARD, 0);

    qeaf_moment_spring_init(&spring, 0, 120, 20);
    qeaf_moment_spring_target(&spring, (int32_t)phase);
    for(int i = 0; i < 6; i++) (void)qeaf_moment_spring_step(&spring, 16);
    p = put_str(line, "spring(target=phase) = ");
    p = put_int(p, (int)spring.value);
    p = put_str(p, "   stagger(3, 40) = ");
    p = put_int(p, (int)qeaf_moment_stagger(3, 40));
    *p = '\0';
    text_at(48, INFO_Y + 162, line, 13, COL_SOFT, COL_CARD, 0);

    text_at(48, INFO_Y + 190, "Rust reference: libs/moments/rust/moments.rs",
            13, COL_DIM, COL_CARD, 0);
    text_at(48, INFO_Y + 218, "Tap a chip to choose, the stage to replay.",
            13, COL_DIM, COL_CARD, 0);

    p = put_str(line, "metrics ");
    p = put_int(p, (int)g_metrics.width_dp);
    p = put_str(p, "x");
    p = put_int(p, (int)g_metrics.height_dp);
    p = put_str(p, " dp  ");
    p = put_int(p, (int)g_metrics.dpi);
    p = put_str(p, " dpi  ");
    p = put_str(p, qeaf_resp_window_class_name(g_metrics.window_class));
    p = put_str(p, "/");
    p = put_str(p, qeaf_resp_orientation_name(g_metrics.orientation));
    p = put_str(p, "  ");
    p = put_int(p, (int)g_columns);
    p = put_str(p, " cols");
    *p = '\0';
    text_at(48, INFO_Y + 246, line, 12, COL_DIM, COL_CARD, 0);
}

static void draw_all(void)
{
    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    rect(0, 0, SCREEN_W, HDR_H, 0, COL_PRIMARY);
    text_at(28, 4, "Moments Lab", 30, COL_TEXT, COL_PRIMARY, 1);
    text_at(28, 58, "qeaf_moments.h - 36 UI Moments - ABI v8", 14, 0xD71Fu,
            COL_PRIMARY, 0);
    rect(STAGE_X, STAGE_Y, STAGE_W, STAGE_H, 24, COL_CARD);
    draw_stage_text();
    draw_anim();
    draw_grid();
    draw_page();
    draw_info();
    text_center(SCREEN_W / 2, 1508,
                "Integer easing - spring - tween - preset catalog", 13,
                COL_DIM, COL_BG, 0);
}

/* ---- input ------------------------------------------------------------- */
static void log_int(const char *label, int value);

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    if(event->type != QEAF_INPUT_TOUCH || !event->pressed) return;
    int x = event->x;
    int y = event->y;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : g_now;

    if(inside(x, y, STAGE_X, STAGE_Y, STAGE_W, STAGE_H)) {
        g_start = now;
        log_text("moments: replay");
        draw_all();
        return;
    }
    if(inside(x, y, g_margin, PAGE_Y, PAGE_CHIP_W, PAGE_CHIP_H)) {
        if(g_page > 0) g_page--;
        log_int("moments: page ", (int)g_page);
        draw_all();
        return;
    }
    if(inside(x, y, SCREEN_W - g_margin - PAGE_CHIP_W, PAGE_Y, PAGE_CHIP_W,
              PAGE_CHIP_H)) {
        if(g_page + 1 < g_page_count) g_page++;
        log_int("moments: page ", (int)g_page);
        draw_all();
        return;
    }
    for(int slot = 0; slot < g_per_page; slot++) {
        int32_t index = g_page * g_per_page + slot;
        if(index >= QEAF_MOMENT_PRESET_COUNT) break;
        int col = slot % g_columns;
        int row = slot / g_columns;
        int cx = g_margin + col * (g_chip_w + g_gap);
        int cy = GRID_Y0 + row * (g_chip_h + g_gap);
        if(inside(x, y, cx, cy, g_chip_w, g_chip_h)) {
            g_index = index;
            g_start = now;
            log_int("moments: select ", (int)index);
            draw_all();
            return;
        }
    }
}

static void log_int(const char *label, int value)
{
    char buf[64];
    char *p = put_str(buf, label);
    p = put_int(p, value);
    *p = '\0';
    log_text(buf);
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)dt_ms;
    g_now = (uint32_t)now_ms;
    const qeaf_moment_preset_t *preset = qeaf_moment_preset((uint8_t)g_index);
    if(preset == NULL) return 0;
    if(qeaf_moment_is_loop((uint8_t)g_index) ||
       elapsed_ms() <= (uint32_t)preset->duration_ms + 200u)
        draw_anim();
    return 0;
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_index;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    g_start = g_now;
    g_index = 0;
    g_page = 0;
    layout_update();
    log_metrics();
    log_text("moments-lab: start (ABI v8)");
    draw_all();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    log_text("moments-lab: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}
