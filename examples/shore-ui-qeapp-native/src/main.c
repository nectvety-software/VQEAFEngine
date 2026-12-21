/* Shore Lab - playground for qeaf_shore.h (ABI v8, portrait 720x1560).
 *
 * Three pages share one app:
 *   Coast  tide curve with bay switch and scrubbing, timeline seek, sensor
 *          feed with gaps/duplicates, responsive layout readout;
 *   Light  brightness / colour temperature / power with warm+cool output;
 *   Input  numeric keypad with range, step and decimals from the library.
 *
 * Text uses qeaf_fonts.h (Inter) and buttons use qeaf_visual_feedback.h.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_shore.h"
#include "qeaf_fonts.h"
#include "qeaf_visual_feedback.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560

#define NAV_Y 1440
#define NAV_H 96
#define NAV_X 24
#define NAV_W 672

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static uint32_t g_now;
static qeaf_vf_touch_t g_touch;

static int32_t g_page;      /* 0 coast, 1 light, 2 input */
static int32_t g_theme;     /* palette index */
static qeaf_shore_theme_t g_palette;

static int32_t g_bay;
static int32_t g_minute;
static int32_t g_playing;
static uint32_t g_tide_accum;

static qeaf_shore_timeline_t g_timeline;
static const uint16_t g_samples[7] = { 170, 320, 810, 630, 430, 860, 550 };

static qeaf_shore_feed_t g_feed;
static uint32_t g_next_seq = 1;

static qeaf_shore_light_t g_light;
static qeaf_shore_keypad_t g_keypad;
static int32_t g_keypad_result;  /* 0 none, 1 committed, -1 rejected */

static qeaf_shore_layout_t g_layout;

/* 0 none, 1 brightness, 2 temperature, 3 tide curve, 4 timeline */
static int32_t g_drag;

static void draw(void);

/* ---- text helpers ------------------------------------------------------ */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int32_t v)
{
    char digits[12];
    int n = 0;
    uint32_t u;
    if(v < 0) {
        *p++ = '-';
        u = (uint32_t)(-(v + 1)) + 1u;
    } else {
        u = (uint32_t)v;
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
        (int32_t)size, 0xFFFFu, 0x0000u);
    if(s == NULL) return 0;
    return qeaf_fonts_measure(&style, s);
}

static int line_h(uint32_t size)
{
    return qeaf_fonts_line_height((int32_t)size);
}

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, QEAF_FONTS_REGULAR, (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_at_bold(int x, int y, const char *s, uint32_t size,
                         uint16_t fg, uint16_t bg)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, QEAF_FONTS_SEMIBOLD, (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_center(int cx, int y, const char *s, uint32_t size,
                        uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(cx - text_w(s, size, weight) / 2, y, s, size, fg, bg);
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

static void card(int x, int y, int w, int h)
{
    rect(x, y, w, h, 24, g_palette.panel);
}

static void log_text(const char *text)
{
    if(g_api != NULL) g_api->log_utf8(text);
}

static void log_int(const char *label, int32_t value)
{
    char buf[64];
    char *p = put_str(buf, label);
    p = put_int(p, value);
    *p = '\0';
    log_text(buf);
}

static void touch_press(int x, int y, int w, int h, int radius, uint16_t base)
{
    qeaf_vf_touch_begin(&g_touch, x, y, w, h, radius, base, g_now);
}

/* "0.52" for a 0..1000 tide level. */
static void format_level(char *out, int32_t level)
{
    char *p = put_int(out, level / 1000);
    *p++ = '.';
    int32_t frac = level % 1000 / 10;
    if(frac < 10) *p++ = '0';
    p = put_int(p, frac);
    *p = '\0';
}

/* ---- shared chrome ----------------------------------------------------- */
static const char *const THEME_NAMES[4] = { "Sand", "Deep", "Oled", "Amber" };

static void draw_header(void)
{
    text_at_bold(24, 8, "Shore Lab", 26, g_palette.text, g_palette.bg);
    text_at(24, 50, "qeaf_shore.h - C + Rust reference", 12, g_palette.muted,
            g_palette.bg);
    for(int i = 0; i < 4; i++) {
        int x = 24 + i * 168;
        int active = i == g_theme;
        uint16_t bg = active ? g_palette.accent : g_palette.panel;
        uint16_t fg = active ? g_palette.bg : g_palette.muted;
        rect(x, 72, 160, 32, 16, bg);
        text_center(x + 80, 72 + (32 - line_h(12)) / 2, THEME_NAMES[i], 12,
                    fg, bg, 0);
    }
}

static void draw_nav(void)
{
    static const char *const labels[3] = { "Coast", "Light", "Input" };
    rect(NAV_X, NAV_Y, NAV_W, NAV_H, NAV_H / 2, g_palette.panel);
    for(int i = 0; i < 3; i++) {
        int cx = NAV_X + NAV_W / 6 + i * NAV_W / 3;
        if(i == g_page) rect(cx - 90, NAV_Y + 12, 180, 72, 36,
                            g_palette.accent);
        uint16_t fg = i == g_page ? g_palette.bg : g_palette.muted;
        uint16_t bg = i == g_page ? g_palette.accent : g_palette.panel;
        text_center(cx, NAV_Y + 46, labels[i], 15, fg, bg, 0);
    }
}

static void draw_palette_card(int y)
{
    card(24, y, 672, 180);
    text_at_bold(48, y + 12, "Palette", 18, g_palette.text, g_palette.panel);
    for(int i = 0; i < 4; i++) {
        qeaf_shore_theme_t t = qeaf_shore_theme(i);
        int x = 48 + i * 156;
        rect(x, y + 46, 144, 116, 16, t.bg);
        rect(x + 10, y + 56, 124, 40, 10, t.panel);
        rect(x + 10, y + 102, 58, 10, 5, t.accent);
        rect(x + 74, y + 102, 60, 10, 5, t.curve);
        char label[24];
        char *p = put_str(label, THEME_NAMES[i]);
        p = put_str(p, " ");
        p = put_int(p, qeaf_shore_contrast(t.text, t.bg));
        *p = '\0';
        text_at(x + 10, y + 122, label, 11, t.text, t.bg);
    }
}

/* ---- Coast page -------------------------------------------------------- */
#define TIDE_CARD_Y 126
#define TIDE_CARD_H 360
#define TIDE_CURVE_Y 300
#define TIDE_CURVE_H 150

#define TIMELINE_CARD_Y 500
#define TIMELINE_CARD_H 230
#define TIMELINE_CURVE_Y 556
#define TIMELINE_CURVE_H 120
#define TIMELINE_BASE (TIMELINE_CURVE_Y + TIMELINE_CURVE_H)

#define FEED_CARD_Y 744
#define FEED_CARD_H 220

#define INFO_CARD_Y 978
#define PALETTE_CARD_Y 1112

static void draw_coast(void)
{
    qeaf_shore_tide_t tide = qeaf_shore_tide(g_bay, g_minute);
    char text[48];
    char *p;

    /* tide card */
    card(24, TIDE_CARD_Y, 672, TIDE_CARD_H);
    text_at_bold(48, TIDE_CARD_Y + 14, "Tide", 22, g_palette.text,
                 g_palette.panel);
    {
        int active = g_playing;
        uint16_t bg = active ? g_palette.accent : g_palette.muted;
        rect(560, TIDE_CARD_Y + 10, 112, 40, 20, bg);
        text_center(616, TIDE_CARD_Y + 10 + (40 - line_h(13)) / 2,
                    active ? "Pause" : "Play", 13, g_palette.bg, bg, 0);
    }
    for(int i = 0; i < QEAF_SHORE_BAYS; i++) {
        int x = 48 + i * 126;
        int active = i == g_bay;
        uint16_t bg = active ? g_palette.accent : g_palette.bg;
        rect(x, TIDE_CARD_Y + 52, 116, 38, 19, bg);
        p = put_str(text, "Bay ");
        p = put_int(p, i + 1);
        *p = '\0';
        text_center(x + 58, TIDE_CARD_Y + 52 + (38 - line_h(13)) / 2, text, 13,
                    active ? g_palette.bg : g_palette.muted, bg, 0);
    }
    format_level(text, tide.level);
    text_at_bold(48, TIDE_CARD_Y + 102, text, 44, g_palette.text,
                 g_palette.panel);
    text_at(150, TIDE_CARD_Y + 128, "/ 1.00", 14, g_palette.muted,
            g_palette.panel);
    p = put_str(text, tide.next_high ? "Next high in " : "Next low in ");
    p = put_int(p, tide.next_minute);
    p = put_str(p, " min");
    *p = '\0';
    text_at(48, TIDE_CARD_Y + 158, text, 14, g_palette.muted, g_palette.panel);

    for(int i = 0; i < 24; i++) {
        int32_t level = qeaf_shore_tide_level(g_bay, i * 60);
        int bar_h = level * (TIDE_CURVE_H - 10) / 1000 + 4;
        int x = 48 + i * 624 / 24;
        uint16_t color = i == g_minute / 60 ? g_palette.accent
                                           : g_palette.muted;
        rect(x, TIDE_CURVE_Y + TIDE_CURVE_H - bar_h, 22, bar_h, 4, color);
    }
    {
        int cursor = 48 + g_minute * 624 / 1440;
        rect(cursor, TIDE_CURVE_Y, 2, TIDE_CURVE_H, 1, g_palette.text);
    }

    /* timeline card */
    card(24, TIMELINE_CARD_Y, 672, TIMELINE_CARD_H);
    text_at_bold(48, TIMELINE_CARD_Y + 14, "Timeline", 20, g_palette.text,
                 g_palette.panel);
    text_at(180, TIMELINE_CARD_Y + 18, "drag to seek", 12, g_palette.muted,
            g_palette.panel);
    {
        int index = qeaf_shore_timeline_index(&g_timeline);
        for(int i = 0; i < g_timeline.count; i++) {
            int x = 48 + i * 624 / (g_timeline.count - 1);
            int bar_h = g_timeline.normalized[i] * (TIMELINE_CURVE_H - 10) / 1000 + 4;
            rect(x - 3, TIMELINE_BASE - bar_h, 6, bar_h, 3,
                 i == index ? g_palette.accent : g_palette.muted);
        }
        int cursor = 48 + g_timeline.cursor * 624 / 1000;
        rect(cursor, TIMELINE_CURVE_Y - 6, 2, TIMELINE_CURVE_H + 12, 1,
             g_palette.text);
        p = put_str(text, "position ");
        p = put_int(p, g_timeline.cursor);
        p = put_str(p, " - sample ");
        p = put_int(p, index);
        p = put_str(p, " - value ");
        p = put_int(p, qeaf_shore_timeline_value(&g_timeline));
        *p = '\0';
        text_at(48, TIMELINE_CARD_Y + 192, text, 13, g_palette.muted,
                g_palette.panel);
    }

    /* feed card */
    card(24, FEED_CARD_Y, 672, FEED_CARD_H);
    text_at_bold(48, FEED_CARD_Y + 12, "Sensor feed", 20, g_palette.text,
                 g_palette.panel);
    p = put_str(text, "n=");
    p = put_int(p, g_feed.count);
    p = put_str(p, "  missing=");
    p = put_int(p, (int32_t)g_feed.missing);
    p = put_str(p, "  dup=");
    p = put_int(p, (int32_t)g_feed.duplicates);
    p = put_str(p, "  last=");
    p = put_int(p, (int32_t)g_feed.last_seq);
    *p = '\0';
    text_at(48, FEED_CARD_Y + 42, text, 12, g_palette.muted, g_palette.panel);
    for(int i = 0; i < 4 && i < g_feed.count; i++) {
        int source = g_feed.count - 1 - i;
        int y = FEED_CARD_Y + 72 + i * 24;
        p = put_str(text, "seq ");
        p = put_int(p, (int32_t)g_feed.samples[source].seq);
        p = put_str(p, " = ");
        p = put_int(p, g_feed.samples[source].value);
        *p = '\0';
        text_at(48, y, text, 12, g_palette.text, g_palette.panel);
        rect(260, y + 4, 8, 8, 4,
             g_feed.samples[source].valid ? g_palette.accent
                                          : g_palette.muted);
    }
    rect(400, FEED_CARD_Y + 74, 272, 56, 28, g_palette.accent);
    text_center(536, FEED_CARD_Y + 74 + (56 - line_h(14)) / 2, "Add sample",
                14, g_palette.bg, g_palette.accent, 0);
    p = put_str(text, "next seq ");
    p = put_int(p, (int32_t)g_next_seq);
    *p = '\0';
    text_at(400, FEED_CARD_Y + 142, text, 11, g_palette.muted, g_palette.panel);

    /* layout / contrast info */
    card(24, INFO_CARD_Y, 672, 120);
    p = put_str(text, "Layout ");
    p = put_int(p, g_layout.width);
    p = put_str(p, "x");
    p = put_int(p, g_layout.height);
    p = put_str(p, " - ");
    p = put_str(p, (g_layout.flags & QEAF_SHORE_LAYOUT_SPLIT) ? "split"
                                                                  : "stack");
    p = put_str(p, " - pad ");
    p = put_int(p, g_layout.pad);
    p = put_str(p, " - touch ");
    p = put_int(p, g_layout.touch_target);
    *p = '\0';
    text_at(48, INFO_CARD_Y + 16, text, 13, g_palette.text, g_palette.panel);
    p = put_str(text, "Text/background contrast ");
    p = put_int(p, qeaf_shore_contrast(g_palette.text, g_palette.bg));
    p = put_str(p, "/1000");
    *p = '\0';
    text_at(48, INFO_CARD_Y + 44, text, 13, g_palette.muted, g_palette.panel);
    p = put_str(text, "Feed span closes gaps: ");
    p = put_int(p, g_feed.missing == 0 ? 1 : 0);
    *p = '\0';
    text_at(48, INFO_CARD_Y + 72, text, 13, g_palette.muted, g_palette.panel);
    draw_palette_card(PALETTE_CARD_Y);
}

/* ---- Light page -------------------------------------------------------- */
#define LIGHT_CARD_Y 126
#define LIGHT_CARD_H 580
#define LIGHT_SLIDER_X 48
#define LIGHT_SLIDER_W 624

static void draw_light(void)
{
    char text[32];
    char *p;
    int32_t warm = qeaf_shore_light_warm(&g_light);
    int32_t cool = qeaf_shore_light_cool(&g_light);

    card(24, LIGHT_CARD_Y, 672, LIGHT_CARD_H);
    text_at_bold(48, LIGHT_CARD_Y + 14, "Light", 24, g_palette.text,
                 g_palette.panel);
    {
        uint16_t bg = g_light.on ? g_palette.accent : g_palette.muted;
        rect(556, LIGHT_CARD_Y + 10, 116, 48, 24, bg);
        text_center(614, LIGHT_CARD_Y + 10 + (48 - line_h(14)) / 2,
                    g_light.on ? "ON" : "OFF", 14, g_palette.bg, bg, 0);
    }

    text_at(48, LIGHT_CARD_Y + 84, "Brightness", 16, g_palette.text,
            g_palette.panel);
    p = put_int(text, g_light.brightness);
    *p = '\0';
    text_at(672 - text_w(text, 16, 0), LIGHT_CARD_Y + 84, text, 16,
            g_palette.accent, g_palette.panel);
    rect(LIGHT_SLIDER_X, LIGHT_CARD_Y + 120, LIGHT_SLIDER_W, 16, 8,
         g_palette.muted);
    rect(LIGHT_SLIDER_X, LIGHT_CARD_Y + 120, LIGHT_SLIDER_W * g_light.brightness / 100,
         16, 8, g_palette.accent);
    rect(LIGHT_SLIDER_X + LIGHT_SLIDER_W * g_light.brightness / 100 - 18,
         LIGHT_CARD_Y + 118, 36, 36, 18, g_palette.text);

    text_at(48, LIGHT_CARD_Y + 184, "Temperature", 16, g_palette.text,
            g_palette.panel);
    p = put_int(text, g_light.temperature);
    *p = '\0';
    text_at(672 - text_w(text, 16, 0), LIGHT_CARD_Y + 184, text, 16,
            g_palette.accent, g_palette.panel);
    rect(LIGHT_SLIDER_X, LIGHT_CARD_Y + 220, LIGHT_SLIDER_W, 16, 8,
         g_palette.muted);
    rect(LIGHT_SLIDER_X, LIGHT_CARD_Y + 220,
         LIGHT_SLIDER_W * g_light.temperature / 100, 16, 8, g_palette.accent);
    rect(LIGHT_SLIDER_X + LIGHT_SLIDER_W * g_light.temperature / 100 - 18,
         LIGHT_CARD_Y + 218, 36, 36, 18, g_palette.text);

    text_at(48, LIGHT_CARD_Y + 284, "Warm output", 13, g_palette.muted,
            g_palette.panel);
    rect(48, LIGHT_CARD_Y + 308, 624, 22, 11, g_palette.muted);
    rect(48, LIGHT_CARD_Y + 308, warm * 624 / 1000, 22, 11, g_palette.curve);
    p = put_int(text, warm);
    *p = '\0';
    text_at(672 - text_w(text, 13, 0), LIGHT_CARD_Y + 284, text, 13,
            g_palette.curve, g_palette.panel);

    text_at(48, LIGHT_CARD_Y + 350, "Cool output", 13, g_palette.muted,
            g_palette.panel);
    rect(48, LIGHT_CARD_Y + 374, 624, 22, 11, g_palette.muted);
    rect(48, LIGHT_CARD_Y + 374, cool * 624 / 1000, 22, 11, 0x07FFu);
    p = put_int(text, cool);
    *p = '\0';
    text_at(672 - text_w(text, 13, 0), LIGHT_CARD_Y + 350, text, 13,
            0x07FFu, g_palette.panel);

    text_at(48, LIGHT_CARD_Y + 430,
            "Warm and cool sum to brightness x 10.", 13, g_palette.muted,
            g_palette.panel);
    text_at(48, LIGHT_CARD_Y + 462,
            "Drag the sliders, tap the power pill.", 13, g_palette.muted,
            g_palette.panel);

    draw_palette_card(726);

    card(24, 926, 672, 120);
    p = put_str(text, "Theme ");
    p = put_str(p, THEME_NAMES[g_theme]);
    p = put_str(p, " - contrast ");
    p = put_int(p, qeaf_shore_contrast(g_palette.text, g_palette.bg));
    *p = '\0';
    text_at(48, 942, text, 13, g_palette.text, g_palette.panel);
    text_at(48, 970, "ShoreUI light module ported to qeaf_shore_light_*.", 13,
            g_palette.muted, g_palette.panel);
    text_at(48, 998, "ABI v9 has no lamp driver; this is the model.", 13,
            g_palette.muted, g_palette.panel);

    card(24, 1066, 672, 220);
    text_at_bold(48, 1082, "Ported from ShoreUI", 18, g_palette.text,
                 g_palette.panel);
    text_at(48, 1116, "MIT - github.com/terry65536/ShoreUI", 13,
            g_palette.muted, g_palette.panel);
    text_at(48, 1148, "Model core: tide, timeline, feed, light, keypad,", 13,
            g_palette.muted, g_palette.panel);
    text_at(48, 1176, "layout and RGB565 palette. LVGL rendering is not", 13,
            g_palette.muted, g_palette.panel);
    text_at(48, 1204, "part of the QEAF port; this app draws the UI.", 13,
            g_palette.muted, g_palette.panel);
    text_at(48, 1244, "Rust reference: libs/shore-ui/rust/shore_ui.rs", 12,
            g_palette.muted, g_palette.panel);
}

/* ---- Input page -------------------------------------------------------- */
static void draw_input(void)
{
    char text[48];
    char *p;
    static const char *const KEYS[12] = {
        "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "0", "-"
    };

    card(24, 126, 672, 760);
    text_at_bold(48, 140, "Keypad", 22, g_palette.text, g_palette.panel);
    rect(48, 180, 624, 110, 18, g_palette.bg);
    text_at_bold(72, 192, g_keypad.text, 44, g_palette.text, g_palette.bg);
    p = put_str(text, "value ");
    p = put_int(p, qeaf_shore_keypad_value(&g_keypad));
    *p = '\0';
    text_at(72, 252, text, 13, g_palette.muted, g_palette.bg);
    if(g_keypad_result != 0) {
        const char *message = g_keypad_result > 0 ? "Accepted"
                              : "Out of range or step";
        uint16_t color = g_keypad_result > 0 ? g_palette.accent : 0xF800u;
        text_at(672 - text_w(message, 12, 0), 252, message, 12, color,
                g_palette.bg);
    }

    for(int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int x = 48 + col * 212;
        int y = 310 + row * 100;
        rect(x, y, 200, 88, 20, g_palette.bg);
        text_center(x + 100, y + (88 - line_h(30)) / 2, KEYS[i], 30,
                    g_palette.text, g_palette.bg, 0);
    }
    rect(48, 720, 200, 56, 28, g_palette.muted);
    text_center(148, 720 + (56 - line_h(14)) / 2, "DEL", 14, g_palette.bg,
                g_palette.muted, 0);
    rect(260, 720, 200, 56, 28, g_palette.accent);
    text_center(360, 720 + (56 - line_h(14)) / 2, "Cancel", 14, g_palette.bg,
                g_palette.accent, 0);
    rect(472, 720, 200, 56, 28, g_palette.accent);
    text_center(572, 720 + (56 - line_h(14)) / 2, "OK", 14, g_palette.bg,
                g_palette.accent, 0);

    card(24, 920, 672, 140);
    text_at(48, 936, "Range -20.00 .. 0.00 - step 0.05 - 2 decimals", 13,
            g_palette.text, g_palette.panel);
    p = put_str(text, "valid ");
    p = put_int(p, qeaf_shore_keypad_valid(&g_keypad));
    p = put_str(p, " - text ");
    p = put_str(p, g_keypad.text);
    *p = '\0';
    text_at(48, 966, text, 13, g_palette.muted, g_palette.panel);
    text_at(48, 996, "Tap OK to commit; invalid values are rejected.", 13,
            g_palette.muted, g_palette.panel);

    draw_palette_card(1080);
}

/* ---- input ------------------------------------------------------------- */
static void feed_add(void)
{
    uint32_t seq = g_next_seq;
    if(seq % 4u == 0u) g_next_seq++;   /* leave a gap on purpose */
    int32_t value = 400 + (int32_t)((seq * 37u) % 200u);
    (void)qeaf_shore_feed_push(&g_feed, seq, value, 1);
    if(seq % 5u == 0u) (void)qeaf_shore_feed_push(&g_feed, seq, value, 1);
    g_next_seq++;
}

static int32_t clamp_x(int32_t value, int32_t low, int32_t high)
{
    if(value < low) return low;
    if(value > high) return high;
    return value;
}

static void drag_update(int32_t x)
{
    if(g_drag == 1) {
        int32_t value = clamp_x((x - LIGHT_SLIDER_X) * 100 / LIGHT_SLIDER_W, 0, 100);
        qeaf_shore_light_brightness(&g_light, value);
    } else if(g_drag == 2) {
        int32_t value = clamp_x((x - LIGHT_SLIDER_X) * 100 / LIGHT_SLIDER_W, 0, 100);
        qeaf_shore_light_temperature(&g_light, value);
    } else if(g_drag == 3) {
        g_minute = clamp_x((x - 48) * 1440 / 624, 0, 1439);
    } else if(g_drag == 4) {
        (void)qeaf_shore_timeline_seek(&g_timeline,
                                       clamp_x((x - 48) * 1000 / 624, 0, 1000));
    }
}

static int palette_hit(int32_t x, int32_t y, int32_t card_y)
{
    for(int i = 0; i < 4; i++) {
        if(inside(x, y, 48 + i * 156, card_y + 46, 144, 116)) return i;
    }
    return -1;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    if(event->type != QEAF_INPUT_TOUCH) return;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : g_now;
    g_now = now;
    int32_t x = event->x;
    int32_t y = event->y;

    if(!event->pressed) {
        g_drag = 0;
        if(g_touch.active) {
            qeaf_vf_touch_end(&g_touch, now);
            draw();
        }
        return;
    }
    if(g_drag != 0) {
        drag_update(x);
        draw();
        return;
    }

    for(int i = 0; i < 4; i++) {
        if(inside(x, y, 24 + i * 168, 72, 160, 32)) {
            g_theme = i;
            touch_press(24 + i * 168, 72, 160, 32, 16, g_palette.accent);
            draw();
            return;
        }
    }
    for(int i = 0; i < 3; i++) {
        int32_t cx = NAV_X + NAV_W / 6 + i * NAV_W / 3;
        if(inside(x, y, cx - 90, NAV_Y + 12, 180, 72)) {
            g_page = i;
            touch_press(cx - 90, NAV_Y + 12, 180, 72, 36, g_palette.panel);
            draw();
            return;
        }
    }

    if(g_page == 0) {
        if(inside(x, y, 560, TIDE_CARD_Y + 10, 112, 40)) {
            g_playing = !g_playing;
            touch_press(560, TIDE_CARD_Y + 10, 112, 40, 20, g_palette.accent);
            draw();
            return;
        }
        for(int i = 0; i < QEAF_SHORE_BAYS; i++) {
            if(inside(x, y, 48 + i * 126, TIDE_CARD_Y + 52, 116, 38)) {
                g_bay = i;
                touch_press(48 + i * 126, TIDE_CARD_Y + 52, 116, 38, 19,
                            g_palette.accent);
                draw();
                return;
            }
        }
        if(inside(x, y, 48, TIDE_CURVE_Y, 624, TIDE_CURVE_H)) {
            g_drag = 3;
            drag_update(x);
            touch_press(48, TIDE_CURVE_Y, 624, TIDE_CURVE_H, 8, g_palette.panel);
            draw();
            return;
        }
        if(inside(x, y, 48, TIMELINE_CURVE_Y, 624, TIMELINE_CURVE_H)) {
            g_drag = 4;
            drag_update(x);
            touch_press(48, TIMELINE_CURVE_Y, 624, TIMELINE_CURVE_H, 8,
                        g_palette.panel);
            draw();
            return;
        }
        if(inside(x, y, 400, FEED_CARD_Y + 74, 272, 56)) {
            feed_add();
            touch_press(400, FEED_CARD_Y + 74, 272, 56, 28, g_palette.accent);
            draw();
            return;
        }
        int swatch = palette_hit(x, y, PALETTE_CARD_Y);
        if(swatch >= 0) {
            g_theme = swatch;
            draw();
        }
        return;
    }

    if(g_page == 1) {
        if(inside(x, y, 556, LIGHT_CARD_Y + 10, 116, 48)) {
            (void)qeaf_shore_light_toggle(&g_light);
            touch_press(556, LIGHT_CARD_Y + 10, 116, 48, 24, g_palette.accent);
            draw();
            return;
        }
        if(inside(x, y, LIGHT_SLIDER_X, LIGHT_CARD_Y + 104, LIGHT_SLIDER_W, 48)) {
            g_drag = 1;
            drag_update(x);
            touch_press(LIGHT_SLIDER_X, LIGHT_CARD_Y + 112, LIGHT_SLIDER_W, 32,
                        16, g_palette.accent);
            draw();
            return;
        }
        if(inside(x, y, LIGHT_SLIDER_X, LIGHT_CARD_Y + 204, LIGHT_SLIDER_W, 48)) {
            g_drag = 2;
            drag_update(x);
            touch_press(LIGHT_SLIDER_X, LIGHT_CARD_Y + 212, LIGHT_SLIDER_W, 32,
                        16, g_palette.accent);
            draw();
            return;
        }
        int swatch = palette_hit(x, y, 726);
        if(swatch >= 0) {
            g_theme = swatch;
            draw();
        }
        return;
    }

    for(int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int kx = 48 + col * 212;
        int ky = 310 + row * 100;
        if(!inside(x, y, kx, ky, 200, 88)) continue;
        touch_press(kx, ky, 200, 88, 20, g_palette.bg);
        g_keypad_result = 0;
        if(i < 9) (void)qeaf_shore_keypad_digit(&g_keypad, i + 1);
        else if(i == 9) (void)qeaf_shore_keypad_dot(&g_keypad);
        else if(i == 10) (void)qeaf_shore_keypad_digit(&g_keypad, 0);
        else (void)qeaf_shore_keypad_sign(&g_keypad);
        draw();
        return;
    }
    if(inside(x, y, 48, 720, 200, 56)) {
        (void)qeaf_shore_keypad_backspace(&g_keypad);
        g_keypad_result = 0;
        touch_press(48, 720, 200, 56, 28, g_palette.muted);
        draw();
        return;
    }
    if(inside(x, y, 260, 720, 200, 56)) {
        qeaf_shore_keypad_init(&g_keypad, -2000, 0, 5, 2, -1230);
        g_keypad_result = 0;
        touch_press(260, 720, 200, 56, 28, g_palette.accent);
        draw();
        return;
    }
    if(inside(x, y, 472, 720, 200, 56)) {
        int32_t out = 0;
        g_keypad_result = qeaf_shore_keypad_commit(&g_keypad, &out);
        if(g_keypad_result == 1) log_int("shore: commit ", out);
        else log_text("shore: reject");
        touch_press(472, 720, 200, 56, 28, g_palette.accent);
        draw();
        return;
    }
    int swatch = palette_hit(x, y, 1080);
    if(swatch >= 0) {
        g_theme = swatch;
        draw();
    }
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    g_now = (uint32_t)now_ms;
    int dirty = 0;
    if(g_playing && g_page == 0) {
        g_tide_accum += dt_ms;
        while(g_tide_accum >= 40u) {
            g_tide_accum -= 40u;
            g_minute = (g_minute + 1) % 1440;
            dirty = 1;
        }
    }
    qeaf_vf_touch_update(&g_touch, g_now);
    if(qeaf_vf_touch_animating(&g_touch)) dirty = 1;
    if(dirty) draw();
    return 0;
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_page;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    g_page = 0;
    g_theme = 0;
    g_palette = qeaf_shore_theme(g_theme);
    g_bay = 0;
    g_minute = 720;
    g_playing = 1;
    g_tide_accum = 0;
    g_drag = 0;
    (void)qeaf_shore_timeline_init(&g_timeline, g_samples, 7);
    qeaf_shore_feed_init(&g_feed);
    for(uint32_t seq = 1; seq <= 4; seq++) {
        if(seq == 3) continue;   /* leave a visible gap */
        (void)qeaf_shore_feed_push(&g_feed, seq, 410 + (int32_t)seq * 5, 1);
    }
    g_next_seq = 5;
    g_light = qeaf_shore_light_init();
    qeaf_shore_keypad_init(&g_keypad, -2000, 0, 5, 2, -1230);
    g_keypad_result = 0;
    g_layout = qeaf_shore_layout(SCREEN_W, SCREEN_H, QEAF_SHORE_SHAPE_RECT);
    log_text("shore-lab: start (ABI v8)");
    draw();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    g_drag = 0;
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
    log_text("shore-lab: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}

/* ---- frame ------------------------------------------------------------- */
static void draw(void)
{
    g_palette = qeaf_shore_theme(g_theme);
    rect(0, 0, SCREEN_W, SCREEN_H, 0, g_palette.bg);
    draw_header();
    if(g_page == 0) draw_coast();
    else if(g_page == 1) draw_light();
    else draw_input();
    draw_nav();
    qeaf_vf_touch_paint(g_api, &g_touch);
}


