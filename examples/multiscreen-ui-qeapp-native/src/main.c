/* Multi-Screen UI - three app screens in one QEAPP (ABI v8).
 *
 *   Phone      dialer keypad, recent calls, Calls/Contacts bar
 *   VPN        Home / Config / More tabs with cards, list rows and a nav pill
 *   Calculator circular keys with a working fixed-point engine
 *
 * A segmented switcher at the top changes app; the VPN screen has its own
 * three-tab bottom navigation. Uses qeaf_fonts.h (Inter) for real text and
 * qeaf_visual_feedback.h for the touch overlay. The layout is a 720x1560
 * portrait canvas.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_fonts.h"
#include "qeaf_os_services.h"
#include "qeaf_visual_feedback.h"
#include "icons.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560

/* app switcher */
#define SW_Y 20
#define SW_X0 24
#define SW_W 216
#define SW_H 52
#define SW_GAP 12
#define CONTENT_Y 88

#define COL_PHONE_BG 0xF7BEu
#define COL_LAVENDER 0xF77Eu
#define COL_WHITE 0xFFFFu
#define COL_INK 0x18E3u
#define COL_INK_SOFT 0x8410u
#define COL_LINE 0xE71Cu
#define COL_BLUE 0x0A7Eu
#define COL_GREEN 0x4D6Au
#define COL_ORANGE 0xFD20u
#define COL_RED 0xF800u
#define COL_GREY 0xEF5Du
#define COL_NAV 0xE71Cu

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static uint32_t g_now;
static qeaf_vf_touch_t g_touch;
static int32_t g_font_scale = 100;
static int32_t g_press_x = -1;
static int32_t g_press_y;
static int32_t g_press_w;
static int32_t g_press_h;

/* One place for type size: the OS font-scale setting plus a small bump so
 * Inter reads comfortably on the 720x1560 canvas. */
#define UI_TYPE_BUMP 112
static uint32_t fs(uint32_t size)
{
    int32_t scale = g_font_scale;
    if(scale < 50) scale = 50;
    if(scale > 200) scale = 200;
    return (uint32_t)((int64_t)size * scale * UI_TYPE_BUMP / 10000);
}

/* top-level app and VPN tab */
static int32_t g_app;        /* 0 phone, 1 vpn, 2 calculator */
static int32_t g_vpn_tab;    /* 0 home, 1 config, 2 more */

/* phone */
static char g_number[20];
static int32_t g_number_len;
static int32_t g_call_ticks;

/* vpn */
static int32_t g_outbound;   /* 0 global, 1 rule, 2 direct */
static int32_t g_vpn_running;
static uint32_t g_vpn_seconds;

/* calculator: all values are scaled by 100 (two decimals) */
static int64_t g_calc_acc;
static int64_t g_calc_cur;
static int64_t g_calc_last;
static int32_t g_calc_op;     /* 0 none, 1 add, 2 sub, 3 mul, 4 div */
static int32_t g_calc_point;
static int32_t g_calc_decimals;
static int32_t g_calc_fresh;
static int32_t g_calc_error;

/* ---- text helpers ------------------------------------------------------ */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int64_t v)
{
    char digits[24];
    int n = 0;
    uint64_t u;
    if(v < 0) {
        *p++ = '-';
        u = (uint64_t)(-(v + 1)) + 1u;
    } else {
        u = (uint64_t)v;
    }
    if(u == 0u) {
        *p++ = '0';
        return p;
    }
    while(u > 0u && n < 24) {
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
        (int32_t)fs(size), COL_INK, COL_WHITE);
    if(s == NULL) return 0;
    return qeaf_fonts_measure(&style, s);
}

static int line_h(uint32_t size)
{
    return qeaf_fonts_line_height((int32_t)fs(size));
}

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg, uint32_t weight)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)fs(size), fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_center(int cx, int y, const char *s, uint32_t size,
                        uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(cx - text_w(s, size, weight) / 2, y, s, size, fg, bg, weight);
}

static void text_right(int right, int y, const char *s, uint32_t size,
                       uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(right - text_w(s, size, weight), y, s, size, fg, bg, weight);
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

static void log_name(const char *prefix, const char *name)
{
    char buf[64];
    char *p = put_str(buf, prefix);
    p = put_str(p, name);
    *p = '\0';
    log_text(buf);
}

static void touch_press(int x, int y, int w, int h, int radius, uint16_t base)
{
    qeaf_vf_touch_begin(&g_touch, x, y, w, h, radius, base, g_now);
}

/* ---- Material icon blitting ------------------------------------------- */
#define ICON_BUF 48
static uint16_t g_icon_pixels[ICON_BUF * ICON_BUF];

static void draw_icon(int id, int cx, int cy, int size, uint16_t fg, uint16_t bg)
{
    const qeaf_icon_glyph_t *glyph = qeaf_icon(id);
    if(glyph == NULL || size <= 0 || size > ICON_BUF || g_api == NULL ||
       g_api->blit_pixels == NULL) return;
    for(int y = 0; y < size; y++) {
        int sy = y * glyph->height / size;
        uint32_t row = glyph->rows[sy];
        for(int x = 0; x < size; x++) {
            int sx = x * glyph->width / size;
            int set = (row >> (glyph->width - 1 - sx)) & 1u;
            g_icon_pixels[y * size + x] = set ? fg : bg;
        }
    }
    (void)g_api->blit_pixels(cx - size / 2, cy - size / 2, size, size, size,
                            g_icon_pixels);
}

/* Pressed geometry for one control: shrinks and springs back with the touch
 * state, and returns the scaled box so text/icons can scale with it. */
typedef struct {
    int32_t x, y, w, h;
    uint32_t scale;
    uint8_t active;
} press_box_t;

static press_box_t press_box(int x, int y, int w, int h, int radius,
                             uint16_t normal, uint16_t pressed) {
    press_box_t box;
    int active = g_press_x == x && g_press_y == y && g_press_w == w &&
                 g_press_h == h;
    box.active = active ? 1u : 0u;
    box.scale = active ? qeaf_vf_scale_q8(&g_touch.state, g_now) : QEAF_VF_ONE;
    qeaf_vf_scaled_rect(x, y, w, h, box.scale, &box.x, &box.y, &box.w, &box.h);
    rect(box.x, box.y, box.w, box.h, (int)((int64_t)radius * box.scale / 256),
         active ? pressed : normal);
    return box;
}

static int scaled_i(int value, uint32_t scale)
{
    return (int)((int64_t)value * scale / QEAF_VF_ONE);
}

/* ---- top switcher ------------------------------------------------------ */
static void draw_switcher(void)
{
    static const char *const labels[3] = { "Phone", "VPN", "Calculator" };
    rect(0, 0, SCREEN_W, CONTENT_Y, 0, COL_INK);
    for(int i = 0; i < 3; i++) {
        int x = SW_X0 + i * (SW_W + SW_GAP);
        int active = i == g_app;
        uint16_t bg = active ? COL_BLUE : 0x2945u;
        rect(x, SW_Y, SW_W, SW_H, SW_H / 2, bg);
        text_center(x + SW_W / 2, SW_Y + (SW_H - line_h(14)) / 2, labels[i],
                    14, active ? COL_WHITE : COL_INK_SOFT, bg, active);
    }
}

/* ---- Phone ------------------------------------------------------------- */
#define KEY_X0 36
#define KEY_Y0 230
#define KEY_W 208
#define KEY_H 118
#define KEY_GX 12
#define KEY_GY 14

static const char *const KEY_DIGIT[12] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "0", "#"
};
static const char *const KEY_LETTER[12] = {
    "oo", "ABC", "DEF", "GHI", "JKL", "MNO", "PQRS", "TUV", "WXYZ", ",", "+", ";"
};

static const char *const RECENTS[3][2] = {
    { "Mai Anh", "+84 90 123 4567" },
    { "Nova Support", "+84 28 7300 1000" },
    { "Duy", "+84 91 222 3344" },
};

static void draw_phone(void)
{
    rect(0, CONTENT_Y, SCREEN_W, SCREEN_H - CONTENT_Y, 0, COL_PHONE_BG);
    rect(300, CONTENT_Y + 16, 120, 8, 4, COL_LINE);
    text_center(360, 120, g_number_len > 0 ? g_number : "Enter number", 32,
                g_number_len > 0 ? COL_INK : COL_INK_SOFT, COL_PHONE_BG, 1);
    if(g_call_ticks > 0)
        text_center(360, 180, "Calling...", 15, COL_GREEN, COL_PHONE_BG, 0);

    for(int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int x = KEY_X0 + col * (KEY_W + KEY_GX);
        int y = KEY_Y0 + row * (KEY_H + KEY_GY);
        press_box_t box = press_box(x, y, KEY_W, KEY_H, KEY_H / 2,
                                    COL_WHITE, 0xE71Cu);
        uint16_t bg = box.active ? 0xE71Cu : COL_WHITE;
        text_center(box.x + box.w / 2, box.y + scaled_i(10, box.scale),
                    KEY_DIGIT[i], (uint32_t)scaled_i(38, box.scale), COL_INK,
                    bg, 1);
        if(KEY_LETTER[i][0] != '\0')
            text_center(box.x + box.w / 2, box.y + scaled_i(82, box.scale),
                        KEY_LETTER[i], (uint32_t)scaled_i(14, box.scale),
                        COL_INK_SOFT, bg, 0);
    }

    /* call row */
    press_box_t contacts = press_box(KEY_X0, 790, 150, 90, 45, COL_WHITE,
                                     0xE71Cu);
    draw_icon(QEAF_ICON_CONTACTS, contacts.x + contacts.w / 2,
              contacts.y + contacts.h / 2, scaled_i(44, contacts.scale),
              COL_INK, contacts.active ? 0xE71Cu : COL_WHITE);
    press_box_t call = press_box(240, 780, 240, 100, 50, COL_GREEN, 0x2C4Au);
    draw_icon(QEAF_ICON_CALL, call.x + call.w / 2, call.y + call.h / 2,
              scaled_i(48, call.scale), COL_WHITE, COL_GREEN);
    press_box_t del = press_box(534, 790, 150, 90, 45, COL_WHITE, 0xE71Cu);
    draw_icon(QEAF_ICON_BACKSPACE, del.x + del.w / 2, del.y + del.h / 2,
              scaled_i(36, del.scale), COL_INK_SOFT,
              del.active ? 0xE71Cu : COL_WHITE);

    /* recent calls */
    for(int i = 0; i < 3; i++) {
        int y = 930 + i * 110;
        rect(36, y, 648, 92, 24, COL_WHITE);
        rect(60, y + 24, 44, 44, 22, 0xEF5Du);
        draw_icon(QEAF_ICON_PERSON, 82, y + 46, 28, COL_WHITE, 0xEF5Du);
        text_at(120, y + 14, RECENTS[i][0], 18, COL_INK, COL_WHITE, 1);
        text_at(120, y + 46, RECENTS[i][1], 13, COL_INK_SOFT, COL_WHITE, 0);
        text_right(660, y + 34, "call", 13, COL_GREEN, COL_WHITE, 0);
    }

    /* bottom bar */
    rect(24, 1376, 672, 140, 70, COL_WHITE);
    draw_icon(QEAF_ICON_CALL, 220, 1420, 34, COL_INK, COL_WHITE);
    text_center(220, 1458, "Calls", 16, COL_INK, COL_WHITE, 1);
    draw_icon(QEAF_ICON_CONTACTS, 500, 1420, 34, COL_INK, COL_WHITE);
    text_center(500, 1458, "Contacts", 16, COL_INK, COL_WHITE, 1);
}

/* ---- VPN / proxy ------------------------------------------------------- */
static void card(int x, int y, int w, int h)
{
    rect(x, y, w, h, 28, COL_WHITE);
}

static void icon_tile(int x, int y, int size, uint16_t color, int icon)
{
    rect(x, y, size, size, size / 4, color);
    draw_icon(icon, x + size / 2, y + size / 2, size * 2 / 3, COL_WHITE, color);
}

static void draw_vpn_nav(void)
{
    static const char *const labels[3] = { "Home", "Config", "More" };
    rect(24, 1390, 672, 120, 60, COL_WHITE);
    for(int i = 0; i < 3; i++) {
        int cx = 136 + i * 224;
        if(i == g_vpn_tab) rect(cx - 70, 1402, 140, 52, 26, COL_NAV);
        int icon = i == 0 ? QEAF_ICON_HOME
                 : i == 1 ? QEAF_ICON_TUNE : QEAF_ICON_MORE_HORIZ;
        draw_icon(icon, cx, 1426, 28, COL_INK,
                  i == g_vpn_tab ? COL_NAV : COL_WHITE);
        text_center(cx, 1464, labels[i], 13, COL_INK, COL_WHITE, 0);
    }
}

static void draw_vpn_home(void)
{
    text_at(48, 104, "Home", 28, COL_INK, COL_LAVENDER, 1);
    draw_icon(QEAF_ICON_EXPAND_MORE, 48 + text_w("Home", 28, 1) + 20, 124, 24,
              COL_INK_SOFT, COL_LAVENDER);
    rect(SCREEN_W - 48 - 110, 100, 110, 52, 26,
         g_vpn_running ? COL_GREEN : COL_GREY);
    text_center(SCREEN_W - 48 - 55, 100 + (52 - line_h(14)) / 2,
                g_vpn_running ? "Stop" : "Start", 14, COL_WHITE,
                g_vpn_running ? COL_GREEN : COL_GREY, 1);
    text_at(48, 166, "Tokyo 02 - 118 ms - 02:15:43", 13, COL_INK_SOFT,
            COL_LAVENDER, 0);

    card(48, 200, 624, 300);
    text_at(76, 220, "Outbound Mode", 17, COL_BLUE, COL_WHITE, 1);
    static const char *const modes[3] = { "Global", "Rule", "Direct" };
    for(int i = 0; i < 3; i++) {
        int y = 264 + i * 70;
        if(i == g_outbound) rect(48, y, 624, 64, 12, COL_GREY);
        if(i == g_outbound)
            draw_icon(QEAF_ICON_CHECK, 88, y + 32, 22, COL_BLUE, COL_GREY);
        text_at(112, y + 14, modes[i], 18, COL_INK,
                i == g_outbound ? COL_GREY : COL_WHITE, 0);
        if(i == 1)
            text_at(112, y + 40, "Traffic follows the configured rules",
                    11, COL_INK_SOFT,
                    i == g_outbound ? COL_GREY : COL_WHITE, 0);
    }

    card(48, 520, 624, 120);
    text_at(76, 538, "Proxy", 20, COL_INK, COL_WHITE, 1);
    text_at(76, 576, "45 proxies - 4 groups", 13, COL_INK_SOFT, COL_WHITE, 0);
    draw_icon(QEAF_ICON_CHEVRON_RIGHT, 638, 580, 24, COL_INK_SOFT, COL_WHITE);

    card(48, 660, 624, 110);
    text_at(76, 678, "Rules", 20, COL_INK, COL_WHITE, 1);
    text_at(76, 716, "Lazy rules - 186 rules - 2 custom", 13, COL_INK_SOFT,
            COL_WHITE, 0);
    draw_icon(QEAF_ICON_CHEVRON_RIGHT, 638, 715, 24, COL_INK_SOFT, COL_WHITE);

    card(48, 790, 624, 90);
    text_at(76, 808, "Modules", 20, COL_INK, COL_WHITE, 1);
    text_at(76, 842, "2 enabled", 13, COL_INK_SOFT, COL_WHITE, 0);
    draw_icon(QEAF_ICON_CHEVRON_RIGHT, 638, 835, 24, COL_INK_SOFT, COL_WHITE);

    text_at(48, 1330, "8.7 Mbps up", 16, COL_GREEN, COL_LAVENDER, 1);
    text_at(360, 1330, "93.2 Mbps down", 16, COL_BLUE, COL_LAVENDER, 1);
    draw_vpn_nav();
}

static void draw_vpn_config(void)
{
    static const char *const names[3] = { "Everyday", "Backup", "Travel" };
    static const int percents[3] = { 65, 25, 80 };
    static const char *const used[3] = { "2027-03-01", "2027-06-18", "2027-01-09" };

    text_at(48, 104, "Config", 28, COL_INK, COL_LAVENDER, 1);
    rect(SCREEN_W - 48 - 52, 100, 52, 52, 26, COL_WHITE);
    draw_icon(QEAF_ICON_ADD, SCREEN_W - 48 - 26, 126, 24, COL_BLUE, COL_WHITE);
    rect(SCREEN_W - 48 - 52 - 12 - 52, 100, 52, 52, 26, COL_WHITE);
    draw_icon(QEAF_ICON_SWAP_VERT, SCREEN_W - 48 - 52 - 12 - 26, 126, 24,
              COL_BLUE, COL_WHITE);

    for(int i = 0; i < 3; i++) {
        int y = 190 + i * 120;
        card(48, y, 624, 104);
        text_at(76, y + 12, names[i], 18, COL_INK, COL_WHITE, 1);
        text_right(600, y + 14, "rule", 11, COL_INK_SOFT, COL_WHITE, 0);
        rect(76, y + 48, 420, 8, 4, COL_GREY);
        rect(76, y + 48, 420 * percents[i] / 100, 8, 4, COL_BLUE);
        char line[48];
        char *p = put_str(line, "Used ");
        p = put_int(p, percents[i]);
        p = put_str(p, "% - expires ");
        p = put_str(p, used[i]);
        *p = '\0';
        text_at(76, y + 70, line, 11, COL_INK_SOFT, COL_WHITE, 0);
        rect(628, y + 40, 24, 24, 12, COL_GREY);
        draw_icon(QEAF_ICON_INFO, 640, y + 52, 20, COL_BLUE, COL_GREY);
    }

    card(48, 560, 624, 64);
    text_center(360, 578, "Update all", 16, COL_BLUE, COL_WHITE, 1);

    card(48, 640, 624, 64);
    text_at(76, 656, "Modules", 16, COL_INK, COL_WHITE, 0);
    text_right(600, 656, "2 enabled >", 13, COL_INK_SOFT, COL_WHITE, 0);

    static const char *const rows[3][2] = {
        { "Node library", "3 >" }, { "Rule library", "5 >" },
        { "Override", "0 >" },
    };
    for(int i = 0; i < 3; i++) {
        int y = 716 + i * 64;
        card(48, y, 624, 56);
        text_at(76, y + 14, rows[i][0], 15, COL_INK, COL_WHITE, 0);
        text_right(600, y + 14, rows[i][1], 13, COL_INK_SOFT, COL_WHITE, 0);
    }
    text_at(48, 930, "Data", 13, COL_INK_SOFT, COL_LAVENDER, 0);
    draw_vpn_nav();
}

static void draw_vpn_more(void)
{
    text_at(48, 104, "More", 28, COL_INK, COL_LAVENDER, 1);
    text_at(48, 160, "This connection", 13, COL_INK_SOFT, COL_LAVENDER, 0);
    card(48, 190, 624, 88);
    icon_tile(72, 208, 52, COL_GREEN, QEAF_ICON_SHOW_CHART);
    text_at(140, 212, "Activity", 17, COL_INK, COL_WHITE, 1);
    text_at(140, 244, "6 active connections", 12, COL_INK_SOFT, COL_WHITE, 0);
    text_right(644, 224, ">", 20, COL_INK_SOFT, COL_WHITE, 0);

    text_at(48, 306, "Network tools", 13, COL_INK_SOFT, COL_LAVENDER, 0);
    static const char *const tools[4] = {
        "Network Quality", "STUN & NAT", "DNS Lookup", "LAN Proxy Share"
    };
    static const uint16_t tool_colors[4] = {
        COL_ORANGE, COL_GREEN, 0x05FFu, COL_ORANGE
    };
    static const int tool_icons[4] = {
        QEAF_ICON_SPEED, QEAF_ICON_LAN, QEAF_ICON_DNS, QEAF_ICON_SHARE
    };
    for(int i = 0; i < 4; i++) {
        int x = 48 + (i % 2) * 326;
        int y = 338 + (i / 2) * 128;
        card(x, y, 298, 116);
        icon_tile(x + 20, y + 18, 48, tool_colors[i], tool_icons[i]);
        text_at(x + 20, y + 76, tools[i], 13, COL_INK, COL_WHITE, 0);
    }

    text_at(48, 606, "Settings", 13, COL_INK_SOFT, COL_LAVENDER, 0);
    card(48, 636, 624, 352);
    static const char *const settings[4] = {
        "Connect on demand", "Different network modes", "VPN", "Client settings"
    };
    static const uint16_t setting_colors[4] = {
        COL_BLUE, COL_GREEN, 0x2D7Fu, 0xA81Fu
    };
    static const int setting_icons[4] = {
        QEAF_ICON_NOTIFICATIONS, QEAF_ICON_WIFI, QEAF_ICON_VPN_KEY,
        QEAF_ICON_SETTINGS
    };
    for(int i = 0; i < 4; i++) {
        int y = 636 + i * 88;
        if(i > 0) rect(96, y, 552, 1, 0, COL_GREY);
        icon_tile(72, y + 20, 48, setting_colors[i], setting_icons[i]);
        text_at(136, y + 30, settings[i], 15, COL_INK, COL_WHITE, 0);
        text_right(644, y + 30, ">", 18, COL_INK_SOFT, COL_WHITE, 0);
    }
    draw_vpn_nav();
}

static void draw_vpn(void)
{
    rect(0, CONTENT_Y, SCREEN_W, SCREEN_H - CONTENT_Y, 0, COL_LAVENDER);
    if(g_vpn_tab == 1) draw_vpn_config();
    else if(g_vpn_tab == 2) draw_vpn_more();
    else draw_vpn_home();
}

/* ---- Calculator -------------------------------------------------------- */
static const char *const CALC_KEYS[20] = {
    "AC", "%", "DEL", "÷", "7", "8", "9", "×",
    "4", "5", "6", "-", "1", "2", "3", "+", "00", "0", ".", "=",
};

static void calc_reset(void)
{
    g_calc_acc = 0;
    g_calc_cur = 0;
    g_calc_last = 0;
    g_calc_op = 0;
    g_calc_point = 0;
    g_calc_decimals = 0;
    g_calc_fresh = 0;
    g_calc_error = 0;
}

static void calc_format(char *out, int64_t value, int show_frac)
{
    char *p = out;
    if(value < 0) {
        *p++ = '-';
        value = -value;
    }
    p = put_int(p, value / 100);
    if(show_frac) {
        int frac = (int)(value % 100);
        *p++ = '.';
        *p++ = (char)('0' + frac / 10);
        *p++ = (char)('0' + frac % 10);
    }
    *p = '\0';
}

static int64_t calc_apply(int64_t a, int64_t b, int32_t op)
{
    switch(op) {
    case 1: return a + b;
    case 2: return a - b;
    case 3: return (a / 100) * b + (a % 100) * b / 100;
    case 4: return b == 0 ? 0 : (a / b) * 100 + (a % b) * 100 / b;
    default: return b;
    }
}

static void calc_digit(int digit)
{
    if(g_calc_error) calc_reset();
    if(g_calc_fresh) {
        g_calc_cur = 0;
        g_calc_point = 0;
        g_calc_decimals = 0;
        g_calc_fresh = 0;
    }
    if(!g_calc_point) {
        g_calc_cur = g_calc_cur * 10 + (int64_t)digit * 100;
    } else if(g_calc_decimals == 0) {
        g_calc_cur += (int64_t)digit * 10;
        g_calc_decimals = 1;
    } else if(g_calc_decimals == 1) {
        g_calc_cur += digit;
        g_calc_decimals = 2;
    }
}

static void calc_key(int index)
{
    if(index == 0) {
        calc_reset();
        return;
    }
    if(index == 1) {
        g_calc_cur /= 100;
        return;
    }
    if(index == 2) {
        if(g_calc_point) {
            if(g_calc_decimals == 2) {
                g_calc_cur -= g_calc_cur % 10;
                g_calc_decimals = 1;
            } else if(g_calc_decimals == 1) {
                g_calc_cur -= (g_calc_cur % 100) / 10 * 10;
                g_calc_decimals = 0;
            } else {
                g_calc_point = 0;
            }
        } else {
            g_calc_cur = (g_calc_cur / 100) / 10 * 100;
        }
        return;
    }
    if(index == 18) {
        g_calc_point = 1;
        g_calc_decimals = 0;
        return;
    }
    if(index == 19) {
        if(g_calc_op != 0) {
            g_calc_last = g_calc_cur;
            g_calc_acc = calc_apply(g_calc_acc, g_calc_cur, g_calc_op);
            g_calc_cur = g_calc_acc;
            g_calc_op = 0;
            g_calc_point = 0;
            g_calc_decimals = 0;
            g_calc_fresh = 1;
            char msg[40];
            char *p = put_str(msg, "calc: result ");
            p = put_int(p, g_calc_cur / 100);
            *p = '\0';
            log_text(msg);
        }
        return;
    }
    if(index == 3 || index == 7 || index == 11 || index == 15) {
        int32_t op = index == 3 ? 4 : index == 7 ? 3 : index == 11 ? 2 : 1;
        if(g_calc_op != 0) g_calc_acc = calc_apply(g_calc_acc, g_calc_cur, g_calc_op);
        else g_calc_acc = g_calc_cur;
        g_calc_cur = g_calc_acc;
        g_calc_op = op;
        g_calc_point = 0;
        g_calc_decimals = 0;
        g_calc_fresh = 1;
        return;
    }
    if(index == 16) {
        calc_digit(0);
        calc_digit(0);
        return;
    }
    if(index == 17) {
        calc_digit(0);
        return;
    }
    if(index >= 4 && index <= 6) calc_digit(index + 3);
    else if(index >= 8 && index <= 10) calc_digit(index - 4);
    else if(index >= 12 && index <= 14) calc_digit(index - 11);
}

static void draw_calc(void)
{
    rect(0, CONTENT_Y, SCREEN_W, SCREEN_H - CONTENT_Y, 0, COL_GREY);
    char expr[32];
    char display[32];
    char *p = expr;
    if(g_calc_op != 0) {
        p = put_int(p, g_calc_acc / 100);
        p = put_str(p, " ");
        p = put_str(p, g_calc_op == 1 ? "+" : g_calc_op == 2 ? "-"
                       : g_calc_op == 3 ? "x" : "/");
    }
    *p = '\0';
    if(expr[0] != '\0')
        text_right(696, 114, expr, 16, COL_INK_SOFT, COL_GREY, 0);
    calc_format(display, g_calc_cur,
                g_calc_point || (g_calc_cur % 100) != 0);
    text_right(696, 150, display, 64, COL_INK, COL_GREY, 1);
    text_right(696, 262, "Q8 fixed point - two decimals", 13, COL_INK_SOFT,
               COL_GREY, 0);

    for(int i = 0; i < 20; i++) {
        int col = i % 4, row = i / 4;
        int cx = 90 + col * 180;
        int cy = 400 + row * 168;
        int radius = 76;
        int top = row == 0 || col == 3;
        uint16_t bg = i == 19 ? COL_ORANGE : (top ? 0xF7BEu : COL_WHITE);
        uint16_t fg = i == 19 ? COL_WHITE : COL_INK;
        rect(cx - radius, cy - radius, radius * 2, radius * 2, radius, bg);
        if(i == 2) draw_icon(QEAF_ICON_BACKSPACE, cx, cy, 34, fg, bg);
        else text_center(cx, cy - line_h(28) / 2 + 4, CALC_KEYS[i], 28, fg, bg, 1);
    }
}

/* ---- full frame -------------------------------------------------------- */
static void draw(void)
{
    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_INK);
    draw_switcher();
    if(g_app == 0) draw_phone();
    else if(g_app == 1) draw_vpn();
    else draw_calc();
    if(g_app != 0) qeaf_vf_touch_paint(g_api, &g_touch);
}

/* ---- input ------------------------------------------------------------- */
static void copy_text(char *dst, size_t cap, const char *src)
{
    size_t i = 0;
    while(src[i] != '\0' && i + 1 < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void phone_input(int x, int y)
{
    for(int i = 0; i < 12; i++) {
        int col = i % 3, row = i / 3;
        int kx = KEY_X0 + col * (KEY_W + KEY_GX);
        int ky = KEY_Y0 + row * (KEY_H + KEY_GY);
        if(inside(x, y, kx, ky, KEY_W, KEY_H)) {
            g_press_x = kx;
            g_press_y = ky;
            g_press_w = KEY_W;
            g_press_h = KEY_H;
            touch_press(kx, ky, KEY_W, KEY_H, KEY_H / 2, COL_WHITE);
            if(g_number_len < 19) {
                g_number[g_number_len++] = KEY_DIGIT[i][0];
                g_number[g_number_len] = '\0';
            }
            return;
        }
    }
    if(inside(x, y, 240, 780, 240, 100)) {
        g_press_x = 240;
        g_press_y = 780;
        g_press_w = 240;
        g_press_h = 100;
        touch_press(240, 780, 240, 100, 50, COL_GREEN);
        log_name("phone: call ", g_number_len > 0 ? g_number : "-");
        g_call_ticks = 180;
        return;
    }
    if(inside(x, y, 534, 790, 150, 90)) {
        g_press_x = 534;
        g_press_y = 790;
        g_press_w = 150;
        g_press_h = 90;
        touch_press(534, 790, 150, 90, 45, COL_WHITE);
        if(g_number_len > 0) g_number[--g_number_len] = '\0';
        return;
    }
    if(inside(x, y, KEY_X0, 790, 150, 90)) {
        g_press_x = KEY_X0;
        g_press_y = 790;
        g_press_w = 150;
        g_press_h = 90;
        touch_press(KEY_X0, 790, 150, 90, 45, COL_WHITE);
        log_text("phone: contacts");
        return;
    }
    for(int i = 0; i < 3; i++) {
        int ry = 930 + i * 110;
        if(inside(x, y, 36, ry, 648, 92)) {
            touch_press(36, ry, 648, 92, 24, COL_WHITE);
            copy_text(g_number, sizeof(g_number), RECENTS[i][1]);
            g_number_len = 0;
            while(g_number[g_number_len] != '\0') g_number_len++;
            log_text("phone: recent");
            return;
        }
    }
    if(inside(x, y, 24, 1376, 672, 140)) {
        touch_press(24, 1376, 672, 140, 70, COL_WHITE);
        log_text(y < 1446 ? "phone: calls" : "phone: contacts bar");
    }
}

static void vpn_input(int x, int y)
{
    if(y >= 1390 && y < 1510) {
        for(int i = 0; i < 3; i++) {
            int cx = 136 + i * 224;
            if(inside(x, y, cx - 90, 1390, 180, 120)) {
                g_vpn_tab = i;
                touch_press(cx - 70, 1402, 140, 52, 26, COL_NAV);
                log_text("vpn: tab");
                return;
            }
        }
    }
    if(g_vpn_tab == 0) {
        if(inside(x, y, SCREEN_W - 158, 100, 110, 52)) {
            g_vpn_running = !g_vpn_running;
            touch_press(SCREEN_W - 158, 100, 110, 52, 26,
                        g_vpn_running ? COL_GREEN : COL_GREY);
            log_text(g_vpn_running ? "vpn: start" : "vpn: stop");
            return;
        }
        for(int i = 0; i < 3; i++) {
            int ry = 264 + i * 70;
            if(inside(x, y, 48, ry, 624, 64)) {
                g_outbound = i;
                touch_press(48, ry, 624, 64, 12, COL_GREY);
                log_text("vpn: outbound");
                return;
            }
        }
        if(inside(x, y, 48, 520, 624, 120) ||
           inside(x, y, 48, 660, 624, 110) ||
           inside(x, y, 48, 790, 624, 90)) {
            touch_press(48, y - 20, 624, 60, 20, COL_WHITE);
            log_text("vpn: card");
        }
        return;
    }
    if(g_vpn_tab == 1) {
        for(int i = 0; i < 3; i++) {
            int ry = 190 + i * 120;
            if(inside(x, y, 48, ry, 624, 104)) {
                touch_press(48, ry, 624, 104, 28, COL_WHITE);
                log_text("vpn: profile");
                return;
            }
        }
        if(inside(x, y, 48, 560, 624, 64) ||
           inside(x, y, 48, 640, 624, 64)) {
            touch_press(48, y - 10, 624, 64, 32, COL_WHITE);
            log_text("vpn: config row");
            return;
        }
        for(int i = 0; i < 3; i++) {
            int ry = 716 + i * 64;
            if(inside(x, y, 48, ry, 624, 56)) {
                touch_press(48, ry, 624, 56, 20, COL_WHITE);
                log_text("vpn: library row");
                return;
            }
        }
        return;
    }
    for(int i = 0; i < 4; i++) {
        int tx = 48 + (i % 2) * 326;
        int ty = 338 + (i / 2) * 128;
        if(inside(x, y, tx, ty, 298, 116)) {
            touch_press(tx, ty, 298, 116, 28, COL_WHITE);
            log_text("vpn: tool");
            return;
        }
    }
    for(int i = 0; i < 4; i++) {
        int ry = 636 + i * 88;
        if(inside(x, y, 48, ry, 624, 88)) {
            touch_press(48, ry + 10, 624, 68, 20, COL_WHITE);
            log_text("vpn: setting");
            return;
        }
    }
}

static void calc_input(int x, int y)
{
    for(int i = 0; i < 20; i++) {
        int col = i % 4, row = i / 4;
        int cx = 90 + col * 180;
        int cy = 400 + row * 168;
        int dx = x - cx, dy = y - cy;
        if(dx * dx + dy * dy <= 76 * 76) {
            int top = row == 0 || col == 3;
            touch_press(cx - 76, cy - 76, 152, 152, 76,
                        i == 19 ? COL_ORANGE : (top ? 0xEF5Du : COL_WHITE));
            calc_key(i);
            return;
        }
    }
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : g_now;
    g_now = now;
    if(!event->pressed) {
        if(g_touch.active) {
            qeaf_vf_touch_end(&g_touch, now);
            draw();
        }
        return;
    }
    int x = event->x;
    int y = event->y;
    for(int i = 0; i < 3; i++) {
        int sx = SW_X0 + i * (SW_W + SW_GAP);
        if(inside(x, y, sx, SW_Y, SW_W, SW_H)) {
            g_app = i;
            touch_press(sx, SW_Y, SW_W, SW_H, SW_H / 2, COL_BLUE);
            log_text("ui: switch app");
            draw();
            return;
        }
    }
    if(g_app == 0) phone_input(x, y);
    else if(g_app == 1) vpn_input(x, y);
    else calc_input(x, y);
    draw();
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)dt_ms;
    g_now = (uint32_t)now_ms;
    qeaf_vf_touch_update(&g_touch, g_now);
    int animating = qeaf_vf_touch_animating(&g_touch);
    if(g_call_ticks > 0) {
        g_call_ticks--;
        animating = 1;
    }
    if(g_vpn_running) g_vpn_seconds++;
    if(g_press_x >= 0 && !animating) {
        g_press_x = -1;
        draw();
    }
    if(animating) draw();
    return 0;
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_app;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    g_font_scale = qeaf_font_scale_percent(g_api);
    g_app = 0;
    g_vpn_tab = 0;
    g_outbound = 1;
    g_vpn_running = 1;
    g_vpn_seconds = 0;
    g_number[0] = '\0';
    g_number_len = 0;
    g_call_ticks = 0;
    calc_reset();
    log_text("multiscreen-ui: start (ABI v8)");
    draw();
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
    log_text("multiscreen-ui: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}

