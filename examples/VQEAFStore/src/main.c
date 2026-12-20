/* VQEAF Store - app store front-end for QEAF OS.
 *
 * Play Store-style storefront: a white Material surface with a search pill
 * and profile avatar at the top, filter chips, a full-bleed featured page
 * carousel with pager dots, app rows with green "Cài đặt" pills, and a
 * Material bottom navigation bar. The detail page follows the Play Store
 * app page: brand-coloured header with the app icon, rounded white sheet,
 * three-column stats card, install / wishlist buttons, a horizontally
 * scrollable screenshot strip, "Giới thiệu" and the download link. The
 * installed tab is a library of apps really installed on the OS.
 *
 * The catalog embedded at build time by tools/airtable_sync.py is the offline
 * fallback. On ABI v9 the host brokers TCP/UDP sockets (qeaf_net.h), so the
 * app talks plain HTTP to the store service (tools/catalog_server.py):
 *   - GET  /catalog.txt     refresh the catalog
 *   - POST /install?id=...  ask the service to download the .qeapp and run
 *                           the OS installer (/usr/bin/qeaf-install)
 *   - GET  /status?id=...   install progress shown on the button
 *   - POST /uninstall?id=... remove the installed package from the OS
 *   - GET  /installed       the real installed apps (/opt/apps)
 * TLS is not part of ABI v9: Airtable itself is reached only by the host
 * tool, never by the app.
 *
 * A .qen has no libc and no threads: the socket is driven non-blocking from
 * on_tick(), and every touch repaints because the canvas keeps no state.
 * The runtime ignores manifest.font (and its own face lacks Vietnamese), so
 * text is painted with the embedded 4-bit antialiased Roboto font
 * (font_data.c, generated from Google Fonts Roboto by tools/make_font.py):
 * glyph coverage is blended onto the surface colour and blitted.
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_net.h"
#include "qeaf_visual_feedback.h"
#include "font_data.h"
#include "store_data.h"
#include "store_config.h"

#define CANVAS_W 720
#define CANVAS_H 1560

/* ---- layout (Play Store, 720x1560 canvas) -------------------------------- */

/* Top bar: search pill + avatar. */
#define TOPBAR_Y 28
#define SEARCH_X 24
#define SEARCH_W 584
#define SEARCH_H 72
#define AVATAR_X 624
#define AVATAR_Y 28
#define AVATAR_D 72

/* Filter chips. */
#define CHIP_Y 124
#define CHIP_H 56
#define CHIP_GAP 12

/* Featured carousel. */
#define HERO_X 24
#define HERO_Y 204
#define HERO_W 672
#define HERO_H 300
#define HERO_R 28
#define DOTS_Y 520
#define DOTS_MAX 6
#define DOTS_D 10
#define DOTS_GAP 8
#define DOTS_ACTIVE_W 26

/* Home list. */
#define SECTION_Y 548
#define LIST_TOP 590
#define LIST_BOTTOM 1322
#define LIST_H (LIST_BOTTOM - LIST_TOP)
#define ROW_H 148
#define ROW_ICON 96
#define ROW_PILL_X 528
#define ROW_PILL_W 168
#define ROW_PILL_H 60
#define ROW_PILL_Y ((ROW_H - ROW_PILL_H) / 2)
#define ROW_TEXT_W 372

/* Installed tab. */
#define INST_LIST_Y 148
#define INST_LIST_H (LIST_BOTTOM - INST_LIST_Y)

/* Bottom navigation and snackbar. */
#define NAV_Y 1440
#define NAV_H 120
#define SNACK_H 64
#define SNACK_HOME_Y 1364
#define SNACK_DETAIL_Y 1332

/* Detail page (fixed chrome). */
#define DETAIL_HEADER_H 300
#define DETAIL_SHEET_Y 276
#define DETAIL_TITLE_Y 294
#define DETAIL_SUB_Y 338
#define DETAIL_STATS_Y 382
#define DETAIL_STATS_H 116
#define DETAIL_ACT_Y 514
#define DETAIL_ACT_H 76
#define DETAIL_DIV_Y 612
#define DETAIL_VIEW_Y 616
#define DETAIL_BAR_Y 1408
#define DETAIL_VIEW_H (DETAIL_BAR_Y - DETAIL_VIEW_Y)
#define DETAIL_BACK_X 24
#define DETAIL_BACK_Y 36
#define DETAIL_BACK_D 60
#define DETAIL_INSTALL_X 32
#define DETAIL_INSTALL_W 348
#define DETAIL_FAV_X 400
#define DETAIL_FAV_W 288
#define DETAIL_BAR_PILL_Y (DETAIL_BAR_Y + 26)
#define DETAIL_BAR_PILL_H 80

/* Detail scroll content (offsets relative to DETAIL_VIEW_Y). */
#define SHOT_HEADER_REL 16
#define SHOT_TOP_REL 56
#define SHOT_W 160
#define SHOT_H 346
#define SHOT_GAP 16
#define STRIP_X 24
#define STRIP_VIEW_W 672
#define COVER_TOP_REL 56
#define COVER_H 280
#define ABOUT_TEXT_DY 40
#define ABOUT_LINE_H 32
#define LINK_HEADER_DY 28
#define LINK_TEXT_DY 36
#define LINK_LINE_H 32

/* Icon tile cache (square, up to 160 px) and masked screenshot buffer. */
#define ICON_BUF_MAX 160
#define SHOT_BUF_W 160
#define SHOT_BUF_H 346

#define TAB_EXPLORE 0
#define TAB_INSTALLED 1

#define MAX_INSTALLED 64
#define MAX_CATALOG 64
#define LIVE_MAX 24
#define TEXT_BUF_W 720
#define TEXT_BUF_H 48

/* Install job states shown on the button (mirrors the bridge job states). */
#define JOB_NONE 0
#define JOB_QUEUED 1
#define JOB_DOWNLOADING 2
#define JOB_INSTALLING 3

/* HTTP request kinds on the single ABI v9 socket. */
#define REQ_NONE 0
#define REQ_CATALOG 1
#define REQ_INSTALLED 2
#define REQ_INSTALL 3
#define REQ_STATUS 4
#define REQ_UNINSTALL 5
#define REQ_HEALTH 6

/* Play Store light palette. */
#define UI_BG QEAF_MD_RGB565(255, 255, 255)
#define UI_SURFACE QEAF_MD_RGB565(255, 255, 255)
#define UI_SOFT QEAF_MD_RGB565(241, 243, 244)
#define UI_CARD QEAF_MD_RGB565(244, 246, 249)
#define UI_INK QEAF_MD_RGB565(31, 31, 31)
#define UI_MUTED QEAF_MD_RGB565(95, 99, 104)
#define UI_FAINT QEAF_MD_RGB565(128, 134, 139)
#define UI_OUTLINE QEAF_MD_RGB565(227, 227, 227)
#define UI_GREEN QEAF_MD_RGB565(1, 135, 95)
#define UI_RED QEAF_MD_RGB565(180, 35, 35)
#define UI_GREEN_INK QEAF_MD_RGB565(0, 79, 58)
#define UI_GREEN_SOFT QEAF_MD_RGB565(206, 240, 226)
#define UI_BLUE QEAF_MD_RGB565(11, 87, 208)
#define UI_SNACK QEAF_MD_RGB565(48, 49, 52)

/* Store service defaults. STORE_NET_HOST / STORE_NET_PORT come from
 * store_config.h and can be overridden at build time with
 *   -DSTORE_NET_HOST=\"192.168.1.20\" -DSTORE_NET_PORT=8099
 * or at runtime by assets/store.conf / data/store.json (and, on the host
 * runtime, the VQEAF_STORE_ADDR environment variable). */
#define STORE_HEALTH_PATH "/health"
#define STORE_NET_PATH "/catalog.txt"
#define STORE_INSTALLED_PATH "/installed"
#define STORE_INSTALL_PATH "/install"
#define STORE_STATUS_PATH "/status"
#define STORE_UNINSTALL_PATH "/uninstall"
#define STORE_NET_TIMEOUT_MS 45000
#define STORE_HEALTH_TIMEOUT_MS 2500
#define STORE_POLL_MS 250

/* Service health / diagnostics states. */
#define SVC_CHECKING 0
#define SVC_OK 1
#define SVC_ERROR 2

#define NET_IDLE 0
#define NET_OPENING 1
#define NET_SENDING 2
#define NET_RECEIVING 3

#define DRAG_NONE 0
#define DRAG_LIST 1
#define DRAG_HERO 2
#define DRAG_STRIP 3

typedef struct {
    char id[80];
    char name[120];
    char category[48];
    char version[24];
    char url[240];
    int shots;
} live_app_t;

/* One package installed on the OS through the store (from /installed). */
typedef struct {
    char catalog_id[80];
    char pkg_id[96];
    char name[120];
    char version[24];
} os_installed_t;

static live_app_t g_live[LIVE_MAX];
static int g_live_count;
static int g_use_live;

static struct {
    const qeaf_app_api_v6 *api;
    int tab;
    int detail; /* -1 = list, otherwise the catalog index shown */
    int installed[MAX_INSTALLED]; /* catalog indices installed on the OS */
    int installed_count;
    int favorites[MAX_INSTALLED];
    int favorite_count;
    os_installed_t os_installed[MAX_INSTALLED];
    int os_installed_count;
    int filter;    /* 0 = all, 1 = Apps, 2 = Games */
    int home_page; /* featured carousel page */
    qeaf_md_list_view_t list;
    qeaf_md_list_view_t sheet; /* detail page scroll */
    int shot_x;                /* detail screenshot strip horizontal scroll */
    int pressed;
    int dragging;
    int drag_mode;
    int press_zone;
    int start_x, start_y;
    int last_x, last_y;
    /* one HTTP request at a time, driven non-blocking from on_tick */
    int net_sock;
    int net_phase;
    int net_sent;
    int net_len;
    uint64_t net_started;
    int req_kind;
    int req_app;           /* catalog index the in-flight request is about */
    char req_buf[768];
    /* queued intents for the request scheduler */
    int want_catalog;
    int want_installed;
    int pending_install;   /* catalog index, -1 = none */
    int pending_uninstall; /* catalog index, -1 = none */
    int op_app;            /* catalog index of the uninstall in flight */
    /* single active install job */
    int job_app; /* catalog index, -1 = none */
    int job_state;
    int job_percent; /* -1 = indeterminate */
    char job_id[96];
    char job_msg[160];
    uint64_t next_poll;
    uint64_t now;
    uint64_t status_at;
    char net_buf[32768];
    char status[280];
    /* configured store service endpoint + health diagnostics */
    store_cfg_t cfg;
    int cfg_valid;
    int cfg_loaded;
    int cfg_has_file;
    char cfg_source[32];
    char cfg_error[200];
    int want_health;
    int service_state; /* SVC_CHECKING / SVC_OK / SVC_ERROR */
    char service_code[20];
    char service_version[24];
    int service_apps;
    char service_detail[280];
    int svc_open; /* service details screen */
    /* banner/button hit rects recorded during the last draw */
    int banner_visible;
    int banner_x, banner_y, banner_w, banner_h;
    int banner_retry_x, banner_retry_y, banner_retry_w, banner_retry_h;
    int svc_retry_x, svc_retry_y, svc_retry_w, svc_retry_h;
    int svc_close_x, svc_close_y, svc_close_w, svc_close_h;
    int svc_back_x, svc_back_y, svc_back_d;
} g;

/* Touch feedback at the finger; this app's hit areas are drawn by many
 * helpers, so the overlay follows the press point instead of one widget. */
static qeaf_vf_touch_t g_touch;

/* Scratch buffers for scaled icons and rounded screenshots. */
static uint16_t g_icon_buf[ICON_BUF_MAX * ICON_BUF_MAX];
static int g_icon_buf_app = -1;
static int g_icon_buf_size = 0;
static uint16_t g_icon_buf_bg = 0;

static uint16_t g_shot_buf[SHOT_BUF_W * SHOT_BUF_H];
static int g_shot_buf_app = -1;
static int g_shot_buf_idx = -1;
static uint16_t g_shot_buf_bg = 0;

/* Per-app brand colours (hero cards, detail header, letter tiles). */
static const uint16_t k_brand_bg[6] = {
    QEAF_MD_RGB565(11, 87, 208),
    QEAF_MD_RGB565(1, 111, 73),
    QEAF_MD_RGB565(191, 74, 16),
    QEAF_MD_RGB565(107, 45, 150),
    QEAF_MD_RGB565(0, 106, 120),
    QEAF_MD_RGB565(173, 24, 80),
};
static const uint16_t k_brand_accent[6] = {
    QEAF_MD_RGB565(44, 123, 229),
    QEAF_MD_RGB565(12, 146, 102),
    QEAF_MD_RGB565(232, 120, 62),
    QEAF_MD_RGB565(139, 84, 181),
    QEAF_MD_RGB565(26, 143, 158),
    QEAF_MD_RGB565(208, 72, 124),
};

/* RGB565 text scratch buffer: one composed text line, blitted in one call. */
static uint16_t g_text_buf[TEXT_BUF_W * TEXT_BUF_H];

/* ---- tiny string helpers (freestanding: no libc) ------------------------- */

static int slen(const char *text)
{
    int n = 0;
    while(text[n] != '\0') n++;
    return n;
}

static char *put_str(char *p, const char *text)
{
    while(*text != '\0') *p++ = *text++;
    return p;
}

static char *put_int(char *p, int value)
{
    char digits[12];
    int n = 0;
    if(value < 0) { *p++ = '-'; value = -value; }
    if(value == 0) { *p++ = '0'; return p; }
    while(value > 0 && n < 12) {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static void copy_cap(char *dst, const char *src, int cap)
{
    int i = 0;
    if(cap <= 0) return;
    while(i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int starts_with(const char *text, const char *prefix)
{
    while(*prefix != '\0') {
        if(*text != *prefix) return 0;
        text++;
        prefix++;
    }
    return 1;
}

static int contains(const char *text, const char *needle)
{
    for(; *text != '\0'; text++)
        if(starts_with(text, needle)) return 1;
    return 0;
}

static int str_eq_ci(const char *a, const char *b)
{
    while(*a != '\0' && *b != '\0') {
        char ca = *a;
        char cb = *b;
        if(ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if(cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if(ca != cb) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int to_int(const char *text)
{
    int value = 0;
    while(*text >= '0' && *text <= '9') {
        value = value * 10 + (*text - '0');
        text++;
    }
    return value;
}

/* ---- drawing primitives -------------------------------------------------- */

static void fill(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g.api != NULL && g.api->fill_rounded_rect != NULL)
        (void)g.api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void circle(int x, int y, int d, uint16_t color)
{
    fill(x, y, d, d, d / 2, color);
}

static void h_line(int x, int y, int w, uint16_t color)
{
    fill(x, y, w, 2, 0, color);
}

/* Right-pointing triangle (Play mark, nav icon), drawn row by row. */
static void triangle_right(int x, int y, int h, uint16_t color)
{
    int w = h * 7 / 8;
    int half = h / 2;
    for(int r = 0; r < h; r++) {
        int dist = r < half ? r : h - 1 - r;
        int span = (dist * 2 + 1) * w / h;
        if(span <= 0) continue;
        fill(x, y + r, span, 1, 0, color);
    }
}

/* Four-colour Play Store mark: blue/green on the base, yellow/red on the tip. */
static void play_mark(int x, int y, int h)
{
    uint16_t top_l = QEAF_MD_RGB565(0, 176, 255);
    uint16_t top_r = QEAF_MD_RGB565(255, 196, 0);
    uint16_t bot_l = QEAF_MD_RGB565(0, 214, 132);
    uint16_t bot_r = QEAF_MD_RGB565(255, 58, 68);
    int w = h * 7 / 8;
    int half = h / 2;
    for(int r = 0; r < h; r++) {
        int dist = r < half ? r : h - 1 - r;
        int span = (dist * 2 + 1) * w / h;
        if(span <= 0) continue;
        uint16_t left = r < half ? top_l : bot_l;
        uint16_t right = r < half ? top_r : bot_r;
        int split = span * 52 / 100;
        if(split < 1) {
            fill(x, y + r, span, 1, 0, left);
            continue;
        }
        fill(x, y + r, split, 1, 0, left);
        if(span > split) fill(x + split, y + r, span - split, 1, 0, right);
    }
}

static void chevron_left(int cx, int cy, int span, int thick, uint16_t color)
{
    int ox = cx - (span + thick) / 2;
    int oy = cy - (2 * span + thick) / 2;
    for(int i = 0; i <= span; i++) {
        fill(ox + i, oy + span - i, thick, thick, 2, color);
        fill(ox + i, oy + span + i, thick, thick, 2, color);
    }
}

static void icon_grid(int x, int y, int s, uint16_t color)
{
    int c = (s - 4) / 2;
    fill(x, y, c, c, 4, color);
    fill(x + c + 4, y, c, c, 4, color);
    fill(x, y + c + 4, c, c, 4, color);
    fill(x + c + 4, y + c + 4, c, c, 4, color);
}

static void icon_download(int x, int y, int s, uint16_t color)
{
    int cx = x + s / 2;
    int bar_w = s / 5;
    if(bar_w < 3) bar_w = 3;
    int bar_h = s * 8 / 24;
    fill(cx - bar_w / 2, y + 1, bar_w, bar_h + 2, bar_w / 2, color);
    int tri_w = s * 14 / 24;
    int tri_h = s * 8 / 24;
    for(int r = 0; r < tri_h; r++) {
        int half = (tri_w / 2) * (tri_h - r) / tri_h;
        fill(cx - half, y + 1 + bar_h + r, half * 2 + 1, 1, 0, color);
    }
    fill(x + 1, y + s - 3, s - 2, 3, 1, color);
}

static void icon_stop(int x, int y, int s, uint16_t color)
{
    int b = s * 10 / 24;
    fill(x + (s - b) / 2, y + (s - b) / 2, b, b, 3, color);
}

static void icon_bookmark(int x, int y, int s, int filled, uint16_t fg,
                          uint16_t bg)
{
    int w = s * 16 / 24;
    int h = s * 20 / 24;
    int ox = x + (s - w) / 2;
    int oy = y + (s - h) / 2;
    int notch = h * 6 / 20;
    fill(ox, oy, w, h, 4, fg);
    if(!filled) {
        int th = 3;
        fill(ox + th, oy + th, w - 2 * th, h - 2 * th, 2, bg);
    }
    for(int i = 0; i < notch; i++) {
        int cw = w * (notch - i) / notch;
        fill(ox + (w - cw) / 2, oy + h - 1 - i, cw, 1, 0, bg);
    }
}

/* Profile silhouette avatar used in the top bar. */
static void draw_avatar(int x, int y, int d)
{
    circle(x, y, d, UI_GREEN_SOFT);
    int cx = x + d / 2;
    int cy = y + d / 2;
    int head = d * 28 / 100;
    circle(cx - head / 2, cy - d * 30 / 100, head, UI_GREEN);
    int sw = d * 46 / 100;
    fill(cx - sw / 2, cy + d * 10 / 100, sw, d * 30 / 100, sw / 2, UI_GREEN);
}

/* ---- text: embedded 4-bit Roboto with Vietnamese diacritics --------------
 * The runtime ignores manifest.font and its own 8x8 face has no Vietnamese
 * glyphs, so the app carries Google Fonts Roboto (font_data.c, generated by
 * tools/make_font.py) as 4-bit antialiased coverage at two sizes: body 22 px
 * (regular + bold) and title 30 px bold. A line is blended from fg over bg
 * into g_text_buf and blitted in one call, so edges are smooth and colours
 * come from the surface. */

static uint32_t utf8_decode(const char *s, int *used)
{
    const unsigned char *p = (const unsigned char *)s;
    unsigned char c = p[0];
    if(c < 0x80) {
        *used = 1;
        return c;
    }
    if((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
        *used = 2;
        return ((uint32_t)(c & 0x1F) << 6) | (uint32_t)(p[1] & 0x3F);
    }
    if((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
        *used = 3;
        return ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(p[1] & 0x3F) << 6) |
               (uint32_t)(p[2] & 0x3F);
    }
    if((c & 0xF8) == 0xF0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80 &&
       (p[3] & 0xC0) == 0x80) {
        *used = 4;
        return ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(p[1] & 0x3F) << 12) |
               ((uint32_t)(p[2] & 0x3F) << 6) | (uint32_t)(p[3] & 0x3F);
    }
    *used = 1;
    return '?';
}

/* Copies whole UTF-8 code points only, leaving room for the terminator. */
static void copy_utf8(char *dst, int cap, const char *src)
{
    if(cap <= 0) return;
    int i = 0;
    while(src[i] != '\0') {
        int used = 1;
        (void)utf8_decode(src + i, &used);
        if(i + used >= cap) break;
        for(int k = 0; k < used; k++) dst[i + k] = src[i + k];
        i += used;
    }
    dst[i] = '\0';
}

static int text_face(uint32_t size)
{
    return size >= QEAF_TEXT_SIZE_TITLE ? VQ_FONT_FACE_TITLE : VQ_FONT_FACE_BODY;
}

static int text_bold(uint32_t weight)
{
    return weight == QEAF_TEXT_WEIGHT_BOLD ? 1 : 0;
}

/* 16 blended RGB565 colours for fg coverage 0..15 over bg. */
static void blend_lut(uint16_t fg, uint16_t bg, uint16_t *lut)
{
    int fr = (fg >> 11) & 31;
    int fgn = (fg >> 5) & 63;
    int fb = fg & 31;
    int br = (bg >> 11) & 31;
    int bgn = (bg >> 5) & 63;
    int bb = bg & 31;
    for(int level = 0; level <= 15; level++) {
        int r = (fr * level + br * (15 - level) + 7) / 15;
        int g6 = (fgn * level + bgn * (15 - level) + 7) / 15;
        int b = (fb * level + bb * (15 - level) + 7) / 15;
        lut[level] = (uint16_t)((r << 11) | (g6 << 5) | b);
    }
}

static int text_width(const char *line, uint32_t size, uint32_t weight)
{
    if(line == NULL) return 0;
    int face = text_face(size);
    int bold = text_bold(weight);
    int w = 0;
    for(const char *p = line; *p != '\0';) {
        int used = 1;
        uint32_t cp = utf8_decode(p, &used);
        w += vq_font_advance(face, bold, cp);
        p += used;
    }
    return w;
}

static void text(int x, int y, const char *line, uint32_t size,
                 uint32_t weight, uint16_t fg, uint16_t bg)
{
    if(g.api == NULL || g.api->blit_pixels == NULL || line == NULL) return;
    int face = text_face(size);
    int bold = text_bold(weight);
    int height = vq_font_height(face);
    if(height > TEXT_BUF_H) height = TEXT_BUF_H;
    if(x >= CANVAS_W || x + TEXT_BUF_W <= 0 || y >= CANVAS_H || y + height <= 0)
        return;
    if(x < 0) x = 0;
    int max_w = CANVAS_W - x;
    if(max_w > TEXT_BUF_W) max_w = TEXT_BUF_W;
    if(max_w <= 0) return;

    uint16_t lut[16];
    blend_lut(fg, bg, lut);
    int count = max_w * height;
    for(int i = 0; i < count; i++) g_text_buf[i] = bg;

    int pen = 0;
    for(const char *p = line; *p != '\0';) {
        int used = 1;
        uint32_t cp = utf8_decode(p, &used);
        p += used;
        int adv = vq_font_advance(face, bold, cp);
        if(pen + adv <= 0) {
            pen += adv;
            continue;
        }
        if(pen >= max_w) break;
        const uint8_t *alpha = vq_font_alpha(face, bold, cp);
        int stride = (adv + 1) / 2;
        for(int row = 0; row < height; row++) {
            const uint8_t *src = alpha + row * stride;
            uint16_t *dst_row = g_text_buf + row * max_w;
            for(int col = 0; col < adv; col++) {
                int gx = pen + col;
                if(gx < 0 || gx >= max_w) continue;
                uint8_t byte = src[col >> 1];
                int level = (col & 1) != 0 ? (byte >> 4) : (byte & 15);
                if(level != 0) dst_row[gx] = lut[level];
            }
        }
        pen += adv;
    }
    int blit_w = pen < max_w ? pen : max_w;
    if(blit_w <= 0) return;

    /* Vertical clip against the canvas: blit only the visible rows. */
    int top = y < 0 ? -y : 0;
    int bottom = height;
    if(y + bottom > CANVAS_H) bottom = CANVAS_H - y;
    if(bottom <= top) return;
    (void)g.api->blit_pixels(x, y + top, blit_w, bottom - top, max_w,
                             g_text_buf + top * max_w);
}

static void text_center(int x, int y, int w, int h, const char *line,
                        uint32_t size, uint32_t weight, uint16_t fg,
                        uint16_t bg)
{
    int tw = text_width(line, size, weight);
    int th = vq_font_height(text_face(size));
    text(x + (w - tw) / 2, y + (h - th) / 2, line, size, weight, fg, bg);
}

/* Right-aligned single line ending at x_end. */
static void text_right(int x_end, int y, const char *line, uint32_t size,
                       uint32_t weight, uint16_t fg, uint16_t bg)
{
    int tx = x_end - text_width(line, size, weight);
    text(tx < 0 ? 0 : tx, y, line, size, weight, fg, bg);
}

/* Copies src into dst, trimming on a code point boundary and ending with an
 * ellipsis when the measured width would exceed max_w pixels. */
static void fit_text(char *dst, int cap, const char *src, uint32_t size,
                     uint32_t weight, int max_w)
{
    if(cap <= 1) return;
    if(src == NULL) {
        dst[0] = '\0';
        return;
    }
    int face = text_face(size);
    int bold = text_bold(weight);
    int fit = 0;
    int w = 0;
    const char *p = src;
    while(*p != '\0') {
        int used = 1;
        uint32_t cp = utf8_decode(p, &used);
        if(fit + used > cap - 1) break;
        int adv = vq_font_advance(face, bold, cp);
        if(w + adv > max_w) break;
        w += adv;
        fit += used;
        p += used;
    }
    if(*p == '\0') {
        for(int i = 0; i < fit; i++) dst[i] = src[i];
        dst[fit] = '\0';
        return;
    }
    int ell_w = vq_font_advance(face, bold, 0x2026);
    int keep = 0;
    w = 0;
    p = src;
    while(*p != '\0') {
        int used = 1;
        uint32_t cp = utf8_decode(p, &used);
        if(keep + used > cap - 4) break;
        int adv = vq_font_advance(face, bold, cp);
        if(w + adv + ell_w > max_w) break;
        w += adv;
        keep += used;
        p += used;
    }
    for(int i = 0; i < keep; i++) dst[i] = src[i];
    dst[keep] = (char)0xE2;
    dst[keep + 1] = (char)0x80;
    dst[keep + 2] = (char)0xA6;
    dst[keep + 3] = '\0';
}

/* Greedy word wrap measured in pixels on code points. Returns the line count
 * and paints the lines when draw != 0. A word longer than the line is cut at
 * the edge without splitting a UTF-8 sequence. */
static int wrap_text(int x, int y, int max_w, int line_h, const char *src,
                     uint32_t size, uint32_t weight, uint16_t fg, uint16_t bg,
                     int max_lines, int draw)
{
    if(src == NULL || max_lines <= 0) return 0;
    int face = text_face(size);
    int bold = text_bold(weight);
    int lines = 0;
    const char *p = src;
    while(*p != '\0' && lines < max_lines) {
        while(*p == ' ') p++;
        if(*p == '\0') break;
        int used_w = 0;
        const char *q = p;
        const char *last_space = 0;
        while(*q != '\0') {
            int used = 1;
            uint32_t cp = utf8_decode(q, &used);
            int adv = vq_font_advance(face, bold, cp);
            if(used_w + adv > max_w && q > p) break;
            used_w += adv;
            if(cp == ' ') last_space = q;
            q += used;
            if(used_w > max_w) break;
        }
        const char *end = q;
        const char *next = q;
        if(*q != '\0' && *q != ' ' && last_space != 0 && last_space > p) {
            end = last_space;
            next = last_space;
        }
        int n = (int)(end - p);
        if(n > 0) {
            if(n > 240) {
                n = 240;
                while(n > 0 && ((unsigned char)p[n] & 0xC0) == 0x80) n--;
            }
            if(draw) {
                char buf[244];
                for(int i = 0; i < n; i++) buf[i] = p[i];
                buf[n] = '\0';
                text(x, y + lines * line_h, buf, size, weight, fg, bg);
            }
        }
        lines++;
        if(next == p) break; /* no progress: single oversized character */
        p = next;
        while(*p == ' ') p++;
    }
    return lines;
}

static int wrap_lines(const char *src, uint32_t size, uint32_t weight,
                      int max_w, int max_lines)
{
    return wrap_text(0, 0, max_w, 0, src, size, weight, 0, 0, max_lines, 0);
}

/* ---- catalog: embedded snapshot or live download ------------------------- */

static int catalog_count(void)
{
    return g_use_live ? g_live_count : store_app_count();
}

/* Stable catalog key used with the store service (Airtable record id when
 * the catalog has one, matching tools/catalog_server.py catalog_key()). */
static const char *catalog_id(int index)
{
    if(g_use_live)
        return index >= 0 && index < g_live_count ? g_live[index].id : "";
    return store_app_id(index);
}

static const char *catalog_name(int index)
{
    if(g_use_live)
        return index >= 0 && index < g_live_count ? g_live[index].name : "";
    return store_app_name(index);
}

static const char *catalog_summary(int index)
{
    if(g_use_live) return "Dữ liệu trực tuyến - xem chi tiết";
    return store_app_summary(index);
}

static const char *catalog_category(int index)
{
    if(g_use_live)
        return index >= 0 && index < g_live_count ? g_live[index].category : "";
    return store_app_category(index);
}

static const char *catalog_version(int index)
{
    if(g_use_live)
        return index >= 0 && index < g_live_count ? g_live[index].version : "";
    return store_app_version(index);
}

static const char *catalog_url(int index)
{
    if(g_use_live)
        return index >= 0 && index < g_live_count ? g_live[index].url : "";
    return store_app_download_url(index);
}

static int catalog_shots(int index)
{
    if(g_use_live)
        return index >= 0 && index < g_live_count ? g_live[index].shots : 0;
    return store_app_screenshot_count(index);
}

static int palette_index(int app_index)
{
    int pal = app_index % 6;
    if(pal < 0) pal = 0;
    return pal;
}

/* ---- icons and screenshots ----------------------------------------------- */

/* Square RGB565 copy of the app icon resampled to size x size with rounded
 * corners blended into bg (blit_pixels has no alpha, so the corner mask is
 * baked with the surface colour). Returns 0 when the app has no bitmap. */
static const uint16_t *icon_scaled(int app_index, int size, uint16_t bg)
{
    if(g_use_live || app_index < 0) return 0;
    int iw = 0;
    int ih = 0;
    const uint16_t *src = store_app_icon(app_index, &iw, &ih);
    if(src == 0 || iw <= 0 || ih <= 0) return 0;
    if(size < 8) size = 8;
    if(size > ICON_BUF_MAX) size = ICON_BUF_MAX;
    if(g_icon_buf_app == app_index && g_icon_buf_size == size &&
       g_icon_buf_bg == bg) return g_icon_buf;

    int radius = size / 5;
    for(int dy = 0; dy < size; dy++) {
        int sy = dy * ih / size;
        for(int dx = 0; dx < size; dx++) {
            int qx = -1;
            int qy = -1;
            if(dx < radius && dy < radius) {
                qx = radius - dx;
                qy = radius - dy;
            } else if(dx >= size - radius && dy < radius) {
                qx = dx - (size - radius - 1);
                qy = radius - dy;
            } else if(dx < radius && dy >= size - radius) {
                qx = radius - dx;
                qy = dy - (size - radius - 1);
            } else if(dx >= size - radius && dy >= size - radius) {
                qx = dx - (size - radius - 1);
                qy = dy - (size - radius - 1);
            }
            int inside = 1;
            if(qx >= 0) {
                int ddx = 2 * qx - 1;
                int ddy = 2 * qy - 1;
                if(ddx * ddx + ddy * ddy > 4 * radius * radius) inside = 0;
            }
            int sx = dx * iw / size;
            if(sx >= iw) sx = iw - 1;
            g_icon_buf[dy * size + dx] = inside ? src[sy * iw + sx] : bg;
        }
    }
    g_icon_buf_app = app_index;
    g_icon_buf_size = size;
    g_icon_buf_bg = bg;
    return g_icon_buf;
}

/* Rounded app icon tile. Falls back to a brand-coloured letter tile when the
 * catalog has no bitmap for the app. */
static void draw_icon_tile(int app_index, int x, int y, int size, uint16_t bg)
{
    const uint16_t *pixels = icon_scaled(app_index, size, bg);
    if(pixels != 0 && g.api != NULL && g.api->blit_pixels != NULL) {
        (void)g.api->blit_pixels(x, y, size, size, size, pixels);
        return;
    }
    uint16_t color = k_brand_bg[palette_index(app_index)];
    uint16_t tile = color;
    uint16_t ink = UI_SURFACE;
    /* Keep the tile visible when the host surface is already the brand colour
     * (detail header, generated cover): invert to a white tile with a brand
     * letter instead of painting brand on brand. */
    if(tile == bg) {
        tile = UI_SURFACE;
        ink = color;
    }
    fill(x, y, size, size, size / 5, tile);
    const char *name = catalog_name(app_index);
    char letter[6];
    int used = 1;
    uint32_t cp = name[0] != '\0' ? utf8_decode(name, &used) : '?';
    if(cp >= 'a' && cp <= 'z') {
        letter[0] = (char)(cp - 32);
        letter[1] = '\0';
    } else {
        if(used > 5) used = 5;
        for(int i = 0; i < used; i++) letter[i] = name[i];
        letter[used] = '\0';
        if(letter[0] == '\0') {
            letter[0] = '?';
            letter[1] = '\0';
        }
    }
    text_center(x, y, size, size, letter,
                size >= 90 ? QEAF_TEXT_SIZE_TITLE : QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, ink, tile);
}

/* Embedded screenshot with baked rounded corners, cached per shot. */
static const uint16_t *shot_masked(int app_index, int shot, uint16_t bg)
{
    if(g_use_live || app_index < 0) return 0;
    int w = 0;
    int h = 0;
    const uint16_t *src = store_app_shot(app_index, shot, &w, &h);
    if(src == 0 || w <= 0 || h <= 0) return 0;
    if(w != SHOT_W || h != SHOT_H) return src;
    if(g_shot_buf_app == app_index && g_shot_buf_idx == shot &&
       g_shot_buf_bg == bg) return g_shot_buf;

    int r = 16;
    for(int dy = 0; dy < h; dy++) {
        for(int dx = 0; dx < w; dx++) {
            int qx = -1;
            int qy = -1;
            if(dx < r && dy < r) {
                qx = r - dx;
                qy = r - dy;
            } else if(dx >= w - r && dy < r) {
                qx = dx - (w - r - 1);
                qy = r - dy;
            } else if(dx < r && dy >= h - r) {
                qx = r - dx;
                qy = dy - (h - r - 1);
            } else if(dx >= w - r && dy >= h - r) {
                qx = dx - (w - r - 1);
                qy = dy - (h - r - 1);
            }
            int inside = 1;
            if(qx >= 0) {
                int ddx = 2 * qx - 1;
                int ddy = 2 * qy - 1;
                if(ddx * ddx + ddy * ddy > 4 * r * r) inside = 0;
            }
            g_shot_buf[dy * w + dx] = inside ? src[dy * w + dx] : bg;
        }
    }
    g_shot_buf_app = app_index;
    g_shot_buf_idx = shot;
    g_shot_buf_bg = bg;
    return g_shot_buf;
}

/* ---- store service over ABI v9 sockets -----------------------------------
 * One HTTP request at a time, built by hand and driven non-blocking from
 * on_tick(). The ABI has no install call: the host-side store service
 * (tools/catalog_server.py) downloads the .qeapp and runs the OS installer
 * (/usr/bin/qeaf-install, or its portable fallback), then reports progress:
 *   GET  /catalog.txt       refresh catalog     -> VQSTORE 2 ...
 *   GET  /installed         packages on the OS  -> VQSTORE-INSTALLED 1 ...
 *   POST /install?id=KEY    start install job   -> VQSTORE-JOB 1 ...
 *   GET  /status?id=KEY     job progress        -> VQSTORE-JOB 1 ...
 *   POST /uninstall?id=KEY  remove package      -> OK / ERROR msg
 * This app never writes under /opt/apps itself. */

static int net_busy(void)
{
    return g.net_phase == NET_OPENING || g.net_phase == NET_SENDING ||
           g.net_phase == NET_RECEIVING;
}

static void set_status_text(const char *value)
{
    copy_utf8(g.status, (int)sizeof(g.status), value);
    g.status_at = g.now;
}

static void set_status_app(const char *prefix, const char *name)
{
    char buf[240];
    char *p = buf;
    p = put_str(p, prefix);
    p = put_str(p, name);
    *p = '\0';
    set_status_text(buf);
}

static int str_eq(const char *a, const char *b)
{
    while(*a != '\0' && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static int parse_int_signed(const char *text)
{
    int sign = 1;
    if(*text == '-') {
        sign = -1;
        text++;
    } else if(*text == '+') {
        text++;
    }
    return sign * to_int(text);
}

static void net_close_socket(void)
{
    if(g.net_sock > 0 && g.api != NULL)
        (void)qeaf_net_close(g.api, g.net_sock);
    g.net_sock = 0;
}

/* ---- service address configuration / health diagnostics ---------------- */

static void addr_url(char *out, int cap)
{
    char *p = out;
    if(cap <= 0) return;
    p = put_str(p, "http://");
    p = put_str(p, g.cfg.host[0] ? g.cfg.host : STORE_NET_HOST);
    *p++ = ':';
    p = put_int(p, g.cfg.port > 0 ? g.cfg.port : STORE_NET_PORT);
    *p = '\0';
}

static int config_read_text(const char *path, char *out, int cap)
{
    void *raw = NULL;
    size_t n = 0;
    if(g.api == NULL || g.api->read_file == NULL || cap <= 0) return 0;
    if(g.api->read_file(path, &raw, &n) != 0 || raw == NULL) return 0;
    int copy = n < (size_t)(cap - 1) ? (int)n : cap - 1;
    for(int i = 0; i < copy; i++) out[i] = ((const char *)raw)[i];
    out[copy] = '\0';
    if(g.api->free != NULL) g.api->free(raw);
    return 1;
}

/* Reads assets/store.conf (packaged default) then data/store.json (optional
 * per-app override). Missing files leave defaults; malformed values return a
 * STORE_CFG_ERR_* so the UI can tell the user exactly what is wrong. */
static int config_load(store_cfg_t *cfg, char *source, int src_cap)
{
    char buf[1024];
    sc_defaults(cfg);
    sc_copy(source, src_cap, "mặc định");
    if(config_read_text("assets/store.conf", buf, (int)sizeof(buf))) {
        int rc = sc_parse_conf(buf, sc_len(buf), cfg);
        sc_copy(source, src_cap, "assets/store.conf");
        if(rc != STORE_CFG_OK) return rc;
    }
    if(config_read_text("data/store.json", buf, (int)sizeof(buf))) {
        int rc = sc_parse_json(buf, sc_len(buf), cfg);
        sc_copy(source, src_cap, "data/store.json");
        if(rc != STORE_CFG_OK) return rc;
    }
    return STORE_CFG_OK;
}

static void reset_network_state(void)
{
    net_close_socket();
    g.net_phase = NET_IDLE;
    g.net_sent = 0;
    g.net_len = 0;
    g.net_started = 0;
    g.net_buf[0] = '\0';
    g.req_kind = REQ_NONE;
    g.req_app = -1;
    g.want_health = 0;
    g.want_catalog = 0;
    g.want_installed = 0;
    g.pending_install = -1;
    g.pending_uninstall = -1;
    g.op_app = -1;
    if(g.job_app >= 0) {
        g.job_app = -1;
        g.job_state = JOB_NONE;
        g.job_percent = 0;
    }
}

static const char *hint_for_code(const char *code)
{
    if(str_eq(code, "timeout"))
        return "Kiểm tra Wi-Fi/firewall và địa chỉ dịch vụ rồi Thử lại.";
    if(str_eq(code, "bad-response"))
        return "Server trả lời sai định dạng/phiên bản; kiểm tra catalog_server.py.";
    if(str_eq(code, "config"))
        return "Sửa host/port (1..65535) trong assets/store.conf rồi Thử lại.";
    return "Chạy tools/catalog_server.py (PC: --host 0.0.0.0) rồi Thử lại.";
}

static void make_error_message(char *out, int cap, const char *code,
                               const char *hint)
{
    char url[96];
    char *p = out;
    if(cap <= 0) return;
    addr_url(url, (int)sizeof(url));
    p = put_str(p, "Không kết nối được dịch vụ cửa hàng ");
    p = put_str(p, url);
    p = put_str(p, " (");
    p = put_str(p, code);
    p = put_str(p, "). ");
    p = put_str(p, hint ? hint : hint_for_code(code));
    *p = '\0';
}

static void set_service_error(const char *code, const char *hint)
{
    char msg[280];
    char url[96];
    char logbuf[220];
    char *p;
    if(hint == NULL) hint = hint_for_code(code);
    make_error_message(msg, (int)sizeof(msg), code, hint);
    g.service_state = SVC_ERROR;
    copy_utf8(g.service_code, (int)sizeof(g.service_code), code);
    copy_utf8(g.service_detail, (int)sizeof(g.service_detail), msg);
    set_status_text(msg);
    addr_url(url, (int)sizeof(url));
    p = logbuf;
    p = put_str(p, "store: service error addr=");
    p = put_str(p, url);
    p = put_str(p, " code=");
    p = put_str(p, code);
    *p = '\0';
    if(g.api != NULL && g.api->log_utf8 != NULL) g.api->log_utf8(logbuf);
}

static void set_config_error(int err)
{
    char msg[280];
    char logbuf[220];
    char *p = msg;
    g.service_state = SVC_ERROR;
    copy_utf8(g.service_code, (int)sizeof(g.service_code), "config");
    p = put_str(p, "Cấu hình dịch vụ không hợp lệ (");
    p = put_str(p, g.cfg_source[0] ? g.cfg_source : "assets/store.conf");
    p = put_str(p, "): ");
    p = put_str(p, sc_error_text(err));
    p = put_str(p, ". Sửa host/port (1..65535) rồi Thử lại.");
    *p = '\0';
    copy_utf8(g.cfg_error, (int)sizeof(g.cfg_error), msg);
    copy_utf8(g.service_detail, (int)sizeof(g.service_detail), msg);
    set_status_text(msg);
    p = logbuf;
    p = put_str(p, "store: config error source=");
    p = put_str(p, g.cfg_source[0] ? g.cfg_source : "assets/store.conf");
    p = put_str(p, " reason=");
    p = put_str(p, sc_error_text(err));
    p = put_str(p, " code=config");
    *p = '\0';
    if(g.api != NULL && g.api->log_utf8 != NULL) g.api->log_utf8(logbuf);
}

/* Re-reads the endpoint config. Returns 1 when the address changed (and any
 * in-flight socket was closed); queues nothing itself. */
static int config_reload(void)
{
    store_cfg_t next;
    char source[32];
    int rc;
    int changed;
    char url[96];
    char logbuf[240];
    char *p;
    sc_defaults(&next);
    sc_copy(source, (int)sizeof(source), "mặc định");
    rc = config_load(&next, source, (int)sizeof(source));
    if(rc != STORE_CFG_OK) {
        if(g.cfg_loaded) reset_network_state();
        sc_copy(g.cfg_source, (int)sizeof(g.cfg_source), source);
        g.cfg_valid = 0;
        g.cfg_loaded = 1;
        g.cfg_has_file = (source[0] == 'a' || source[0] == 'd');
        set_config_error(rc);
        return 0;
    }
    changed = !g.cfg_loaded || !g.cfg_valid ||
              !str_eq(g.cfg.host, next.host) || g.cfg.port != next.port;
    if(changed && g.cfg_loaded) {
        reset_network_state();
        g.service_state = SVC_CHECKING;
        g.service_code[0] = '\0';
        g.service_detail[0] = '\0';
        g.service_version[0] = '\0';
        g.service_apps = 0;
    }
    sc_copy(g.cfg.host, (int)sizeof(g.cfg.host), next.host);
    g.cfg.port = next.port;
    g.cfg_valid = 1;
    g.cfg_loaded = 1;
    g.cfg_error[0] = '\0';
    sc_copy(g.cfg_source, (int)sizeof(g.cfg_source), source);
    g.cfg_has_file = (source[0] == 'a' || source[0] == 'd');
    addr_url(url, (int)sizeof(url));
    p = logbuf;
    p = put_str(p, changed ? "store: config " : "store: config source=");
    if(changed) {
        p = put_str(p, url);
        p = put_str(p, " source=");
        p = put_str(p, g.cfg_source);
    } else {
        p = put_str(p, g.cfg_source);
        p = put_str(p, " addr=");
        p = put_str(p, url);
    }
    *p = '\0';
    if(g.api != NULL && g.api->log_utf8 != NULL) g.api->log_utf8(logbuf);
    return changed;
}

static char *url_encode(char *dst, const char *src)
{
    static const char hex[] = "0123456789ABCDEF";
    for(const unsigned char *p = (const unsigned char *)src; *p != '\0'; p++) {
        unsigned char c = *p;
        int safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                   (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' ||
                   c == '~';
        if(safe) {
            *dst++ = (char)c;
        } else {
            *dst++ = '%';
            *dst++ = hex[c >> 4];
            *dst++ = hex[c & 15];
        }
    }
    *dst = '\0';
    return dst;
}

/* Failure before a response arrives: report the configured address, a stable
 * error code (refused / timeout) and an actionable hint; drop the state that
 * request was driving. */
static void start_failed(int kind, int app, int code)
{
    const char *ecode = (code == QEAF_NET_ERR_TIMEOUT) ? "timeout" : "refused";
    char logbuf[200];
    char url[96];
    char *p = logbuf;
    if(kind == REQ_HEALTH) {
        set_service_error(ecode, NULL);
        g.want_catalog = 0;
        g.want_installed = 0;
        addr_url(url, (int)sizeof(url));
        p = put_str(p, "store: health error addr=");
        p = put_str(p, url);
        p = put_str(p, " code=");
        p = put_str(p, ecode);
        p = put_str(p, " raw=");
        p = put_int(p, code);
        *p = '\0';
        if(g.api != NULL) g.api->log_utf8(logbuf);
        return;
    }
    set_service_error(ecode, NULL);
    if(kind == REQ_INSTALL || kind == REQ_STATUS) {
        if(g.job_app == app) {
            g.job_app = -1;
            g.job_state = JOB_NONE;
            g.job_percent = 0;
        }
        g.op_app = -1;
    } else if(kind == REQ_UNINSTALL) {
        g.op_app = -1;
    }
    p = logbuf;
    p = put_str(p, "store: net error kind=");
    p = put_int(p, kind);
    p = put_str(p, " addr=");
    addr_url(url, (int)sizeof(url));
    p = put_str(p, url);
    p = put_str(p, " code=");
    p = put_str(p, ecode);
    p = put_str(p, " raw=");
    p = put_int(p, code);
    *p = '\0';
    if(g.api != NULL) g.api->log_utf8(logbuf);
}

static void net_abort(int code)
{
    net_close_socket();
    g.net_phase = NET_IDLE;
    int kind = g.req_kind;
    int app = g.req_app;
    g.req_kind = REQ_NONE;
    g.req_app = -1;
    start_failed(kind, app, code);
}

/* Builds "GET/POST <path>?id=<query> HTTP/1.1" and opens the socket.
 * Returns 1 when the request is in flight. */
static int start_request(int kind, int app_index, const char *path, int post,
                         const char *query)
{
    if(g.api == NULL || net_busy() || !g.cfg_valid) return 0;
    if(qeaf_api_v9(g.api) == NULL) return 0;
    char *p = g.req_buf;
    p = put_str(p, post ? "POST " : "GET ");
    p = put_str(p, path);
    if(query != NULL && query[0] != '\0') {
        p = put_str(p, "?id=");
        p = url_encode(p, query);
        if((int)(p - g.req_buf) > (int)sizeof(g.req_buf) - 160) {
            /* Query too long for the buffer: drop the tail safely. */
            p = g.req_buf + (int)sizeof(g.req_buf) - 160;
            *p = '\0';
        }
    }
    p = put_str(p, " HTTP/1.1\r\nHost: ");
    p = put_str(p, g.cfg.host);
    *p++ = ':';
    p = put_int(p, g.cfg.port);
    p = put_str(p, "\r\nConnection: close\r\n");
    if(post) p = put_str(p, "Content-Length: 0\r\n");
    p = put_str(p, "\r\n");
    *p = '\0';

    g.req_kind = kind;
    g.req_app = app_index;
    g.net_sent = 0;
    g.net_len = 0;
    g.net_buf[0] = '\0';
    g.net_started = g.now;
    g.net_phase = NET_OPENING;

    char ip[32];
    int resolved = qeaf_net_resolve(g.api, g.cfg.host, ip, sizeof(ip));
    if(resolved <= 0) {
        g.net_phase = NET_IDLE;
        g.req_kind = REQ_NONE;
        g.req_app = -1;
        start_failed(kind, app_index, resolved);
        return 0;
    }
    int sock = qeaf_net_open(g.api, QEAF_NET_TCP, ip, g.cfg.port);
    if(sock <= 0) {
        g.net_phase = NET_IDLE;
        g.req_kind = REQ_NONE;
        g.req_app = -1;
        start_failed(kind, app_index, sock);
        return 0;
    }
    g.net_sock = sock;
    return 1;
}

static char *find_body(char *response)
{
    for(char *p = response; p[0] != '\0' && p[1] != '\0' && p[2] != '\0' &&
                            p[3] != '\0'; p++) {
        if(p[0] == '\r' && p[1] == '\n' && p[2] == '\r' && p[3] == '\n')
            return p + 4;
    }
    return 0;
}

static int http_status_ok(const char *response)
{
    if(!starts_with(response, "HTTP/")) return 0;
    const char *p = response;
    while(*p != '\0' && *p != ' ') p++;
    while(*p == ' ') p++;
    return p[0] == '2' && p[1] == '0' && p[2] == '0';
}

/* Splits the next line in place (strips LF and a trailing CR). */
static char *line_next(char **cursor)
{
    char *start = *cursor;
    if(start == 0 || *start == '\0') return 0;
    char *eol = start;
    while(*eol != '\0' && *eol != '\n') eol++;
    if(*eol == '\n') {
        *eol = '\0';
        *cursor = eol + 1;
    } else {
        *cursor = eol;
    }
    if(eol > start && eol[-1] == '\r') eol[-1] = '\0';
    return start;
}

/* ---- model helpers shared by the response handlers ----------------------- */

static int find_catalog_by_id(const char *catalog_key, const char *app_name)
{
    int count = catalog_count();
    if(catalog_key != 0 && catalog_key[0] != '\0') {
        for(int i = 0; i < count; i++) {
            const char *id = catalog_id(i);
            if(id[0] != '\0' && str_eq_ci(id, catalog_key)) return i;
        }
    }
    if(app_name != 0 && app_name[0] != '\0') {
        for(int i = 0; i < count; i++)
            if(str_eq_ci(catalog_name(i), app_name)) return i;
    }
    return -1;
}

/* Rebuilds the installed catalog-index list from the OS packages reported
 * by the store service, keeping the service's (name-sorted) order. */
static void rebuild_installed(void)
{
    g.installed_count = 0;
    for(int i = 0; i < g.os_installed_count; i++) {
        int app = find_catalog_by_id(g.os_installed[i].catalog_id,
                                     g.os_installed[i].name);
        if(app < 0) continue;
        int dup = 0;
        for(int k = 0; k < g.installed_count; k++) {
            if(g.installed[k] == app) {
                dup = 1;
                break;
            }
        }
        if(dup) continue;
        if(g.installed_count < MAX_INSTALLED)
            g.installed[g.installed_count++] = app;
    }
}

/* ---- response handlers --------------------------------------------------- */

/* VQSTORE 2: id|name|category|version|url|shots per line, END terminator. */
static int parse_catalog(char *body)
{
    char *cur = body;
    (void)line_next(&cur); /* VQSTORE 2 */
    int count = 0;
    for(char *line = line_next(&cur); line != 0; line = line_next(&cur)) {
        if(starts_with(line, "END")) break;
        if(*line == '\0') continue;
        if(count >= LIVE_MAX) continue;
        char *fields[6];
        int nf = 0;
        fields[nf++] = line;
        for(char *q = line; *q != '\0' && nf < 6; q++) {
            if(*q == '|') {
                *q = '\0';
                fields[nf++] = q + 1;
            }
        }
        if(nf < 5) continue;
        live_app_t *app = &g_live[count];
        copy_utf8(app->id, (int)sizeof(app->id), fields[0]);
        copy_utf8(app->name, (int)sizeof(app->name), fields[1]);
        copy_utf8(app->category, (int)sizeof(app->category), fields[2]);
        copy_utf8(app->version, (int)sizeof(app->version), fields[3]);
        copy_utf8(app->url, (int)sizeof(app->url), fields[4]);
        app->shots = nf >= 6 ? to_int(fields[5]) : 0;
        count++;
    }
    return count;
}

static void handle_catalog_response(void)
{
    char *body = find_body(g.net_buf);
    if(!http_status_ok(g.net_buf) || body == 0 ||
       !starts_with(body, "VQSTORE 2")) {
        set_service_error("bad-response",
                          "Dữ liệu danh mục sai định dạng (bad-response); kiểm tra catalog_server.py.");
        if(g.api != NULL) g.api->log_utf8("store: catalog error code=bad-response");
        return;
    }
    int count = parse_catalog(body);
    g_use_live = 1;
    g_live_count = count;
    g.installed_count = 0;
    g.favorite_count = 0;
    g.detail = -1;
    g.list.offset = 0;
    g.sheet.offset = 0;
    g.shot_x = 0;
    g.home_page = 0;
    g.job_app = -1;
    g.job_state = JOB_NONE;
    g.want_installed = 1;
    char buf[80];
    char *p = put_str(buf, "Đã tải danh mục: ");
    p = put_int(p, count);
    p = put_str(p, " ứng dụng");
    *p = '\0';
    set_status_text(buf);
    if(g.api != NULL) {
        char log[48];
        char *lp = put_str(log, "store: catalog ");
        lp = put_int(lp, count);
        *lp = '\0';
        g.api->log_utf8(log);
    }
}

/* VQSTORE-INSTALLED 1: catalog_id|pkg_id|name|version per line, END. */
static void handle_installed_response(void)
{
    char *body = find_body(g.net_buf);
    if(!http_status_ok(g.net_buf) || body == 0 ||
       !starts_with(body, "VQSTORE-INSTALLED 1")) {
        set_service_error("bad-response",
                          "Dữ liệu danh sách cài đặt sai định dạng (bad-response).");
        if(g.api != NULL) g.api->log_utf8("store: installed error code=bad-response");
        return;
    }
    g.os_installed_count = 0;
    char *cur = body;
    (void)line_next(&cur);
    for(char *line = line_next(&cur); line != 0; line = line_next(&cur)) {
        if(starts_with(line, "END")) break;
        if(*line == '\0') continue;
        if(g.os_installed_count >= MAX_INSTALLED) break;
        char *fields[4];
        int nf = 0;
        fields[nf++] = line;
        for(char *q = line; *q != '\0' && nf < 4; q++) {
            if(*q == '|') {
                *q = '\0';
                fields[nf++] = q + 1;
            }
        }
        if(nf < 2) continue;
        os_installed_t *entry = &g.os_installed[g.os_installed_count];
        copy_utf8(entry->catalog_id, (int)sizeof(entry->catalog_id), fields[0]);
        copy_utf8(entry->pkg_id, (int)sizeof(entry->pkg_id), fields[1]);
        copy_utf8(entry->name, (int)sizeof(entry->name), nf >= 3 ? fields[2] : "");
        copy_utf8(entry->version, (int)sizeof(entry->version), nf >= 4 ? fields[3] : "");
        g.os_installed_count++;
    }
    rebuild_installed();
    if(g.api != NULL) g.api->log_utf8("store: installed updated");
}

/* VQSTORE-JOB 1: state=..., percent=..., message=... ; applies progress to
 * the tracked job, or completes it and asks for a fresh installed list. */
static void handle_job_response(int app)
{
    char *body = find_body(g.net_buf);
    if(body == 0 || !starts_with(body, "VQSTORE-JOB 1")) {
        char msg[200];
        msg[0] = '\0';
        if(body != 0 && starts_with(body, "ERROR")) {
            char *q = body + 5;
            while(*q == ' ') q++;
            int n = 0;
            while(q[n] != '\0' && q[n] != '\n' && q[n] != '\r' && n < 196) n++;
            for(int i = 0; i < n; i++) msg[i] = q[i];
            msg[n] = '\0';
        }
        if(msg[0] == '\0') copy_utf8(msg, (int)sizeof(msg), "Phản hồi cài đặt không hợp lệ");
        if(g.job_app == app) {
            g.job_app = -1;
            g.job_state = JOB_NONE;
            g.job_percent = 0;
            g.op_app = -1;
            set_status_text(msg);
        }
        return;
    }
    char state[32];
    char msg[200];
    state[0] = '\0';
    msg[0] = '\0';
    int percent = -1;
    char *cur = body;
    (void)line_next(&cur); /* VQSTORE-JOB 1 */
    for(char *line = line_next(&cur); line != 0; line = line_next(&cur)) {
        if(starts_with(line, "END")) break;
        if(starts_with(line, "state=")) {
            copy_cap(state, line + 6, (int)sizeof(state));
        } else if(starts_with(line, "percent=")) {
            percent = parse_int_signed(line + 8);
        } else if(starts_with(line, "message=")) {
            copy_utf8(msg, (int)sizeof(msg), line + 8);
        }
    }
    if(str_eq(state, "done")) {
        g.job_app = -1;
        g.job_state = JOB_NONE;
        g.job_percent = 100;
        g.job_msg[0] = '\0';
        g.op_app = -1;
        if(app >= 0) set_status_app("Đã cài đặt ", catalog_name(app));
        g.want_installed = 1;
        if(g.api != NULL) g.api->log_utf8("store: install done");
        return;
    }
    if(str_eq(state, "error") || str_eq(state, "failed")) {
        if(g.job_app == app) {
            g.job_app = -1;
            g.job_state = JOB_NONE;
            g.job_percent = 0;
            if(msg[0] != '\0') set_status_text(msg);
            else set_status_text("Cài đặt thất bại");
        }
        g.op_app = -1;
        if(g.api != NULL) g.api->log_utf8("store: install error");
        return;
    }
    if(str_eq(state, "idle")) {
        if(g.job_app == app) {
            g.job_app = -1;
            g.job_state = JOB_NONE;
            g.job_percent = 0;
            set_status_text("Không tìm thấy tiến trình cài đặt");
        }
        g.want_installed = 1;
        return;
    }
    if(g.job_app != app) return; /* stale reply for a job no longer tracked */
    if(str_eq(state, "queued")) {
        g.job_state = JOB_QUEUED;
    } else if(str_eq(state, "downloading")) {
        g.job_state = JOB_DOWNLOADING;
    } else {
        g.job_state = JOB_INSTALLING;
    }
    g.job_percent = percent;
    if(msg[0] != '\0') copy_utf8(g.job_msg, (int)sizeof(g.job_msg), msg);
    g.next_poll = g.now + (uint64_t)STORE_POLL_MS;
}

static void handle_uninstall_response(int app)
{
    g.op_app = -1;
    char *body = find_body(g.net_buf);
    if(body == 0) {
        set_status_text("Không nhận được phản hồi gỡ cài đặt");
        return;
    }
    if(starts_with(body, "OK")) {
        if(app >= 0) {
            const char *key = catalog_id(app);
            int w = 0;
            for(int i = 0; i < g.os_installed_count; i++) {
                int drop = key[0] != '\0'
                               ? str_eq_ci(g.os_installed[i].catalog_id, key)
                               : str_eq_ci(g.os_installed[i].name, catalog_name(app));
                if(drop) continue;
                if(w != i) {
                    os_installed_t *dst = &g.os_installed[w];
                    os_installed_t *src = &g.os_installed[i];
                    copy_cap(dst->catalog_id, src->catalog_id, (int)sizeof(dst->catalog_id));
                    copy_cap(dst->pkg_id, src->pkg_id, (int)sizeof(dst->pkg_id));
                    copy_cap(dst->name, src->name, (int)sizeof(dst->name));
                    copy_cap(dst->version, src->version, (int)sizeof(dst->version));
                }
                w++;
            }
            g.os_installed_count = w;
            rebuild_installed();
            set_status_app("Đã gỡ cài đặt ", catalog_name(app));
            if(g.api != NULL) g.api->log_utf8("store: uninstall ok");
        }
        g.want_installed = 1;
        return;
    }
    if(starts_with(body, "ERROR")) {
        char *q = body + 5;
        while(*q == ' ') q++;
        char msg[200];
        int n = 0;
        while(q[n] != '\0' && q[n] != '\n' && q[n] != '\r' && n < 196) n++;
        for(int i = 0; i < n; i++) msg[i] = q[i];
        msg[n] = '\0';
        if(msg[0] == '\0') copy_utf8(msg, (int)sizeof(msg), "Không thể gỡ cài đặt");
        set_status_text(msg);
    }
}

/* ---- GET /health response -------------------------------------------------
 * {"ok":true,"version":"2.0","apps":N} — lets the app distinguish "no service
 * listening" (refused/timeout) from "wrong or broken service" (bad-response). */
static const char *json_value(const char *body, const char *key)
{
    char pat[32];
    char *pp = pat;
    pp = put_str(pp, "\"");
    pp = put_str(pp, key);
    pp = put_str(pp, "\"");
    *pp = '\0';
    const char *p = body;
    while(*p != '\0') {
        if(starts_with(p, pat)) {
            p += slen(pat);
            while(*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
            if(*p != ':') continue;
            p++;
            while(*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
            return p;
        }
        p++;
    }
    return 0;
}

static int json_bool_at(const char *p, int *out)
{
    if(p == 0 || out == 0) return 0;
    if(starts_with(p, "true")) {
        *out = 1;
        return 1;
    }
    if(starts_with(p, "false")) {
        *out = 0;
        return 1;
    }
    return 0;
}

static int json_string_at(const char *p, char *out, int cap)
{
    int n = 0;
    if(p == 0 || *p != '"' || cap <= 0) return 0;
    p++;
    while(*p != '\0' && *p != '"') {
        if(*p == '\\') return 0;
        if(n + 1 < cap) out[n++] = *p;
        p++;
    }
    if(*p != '"') return 0;
    out[n] = '\0';
    return 1;
}

static void health_log_error(const char *code)
{
    char url[96];
    char logbuf[200];
    char *p = logbuf;
    addr_url(url, (int)sizeof(url));
    p = put_str(p, "store: health error addr=");
    p = put_str(p, url);
    p = put_str(p, " code=");
    p = put_str(p, code);
    *p = '\0';
    if(g.api != NULL) g.api->log_utf8(logbuf);
}

static void health_bad_response(const char *why)
{
    (void)why;
    set_service_error("bad-response", NULL);
    g.want_catalog = 0;
    g.want_installed = 0;
    health_log_error("bad-response");
}

static void handle_health_response(void)
{
    char *body = find_body(g.net_buf);
    int ok = 0;
    int apps = 0;
    char ver[24];
    ver[0] = '\0';
    if(!http_status_ok(g.net_buf) || body == 0) {
        health_bad_response("status/body");
        return;
    }
    const char *pv = json_value(body, "ok");
    const char *pver = json_value(body, "version");
    const char *papps = json_value(body, "apps");
    if(pv == 0 || !json_bool_at(pv, &ok) || !ok) {
        health_bad_response("ok");
        return;
    }
    if(pver != 0) {
        if(*pver == '"') {
            if(!json_string_at(pver, ver, (int)sizeof(ver))) ver[0] = '\0';
        } else {
            int n = 0;
            while(*pver >= '0' && *pver <= '9' && n + 1 < (int)sizeof(ver))
                ver[n++] = *pver++;
            ver[n] = '\0';
        }
    }
    if(ver[0] != '\0' && !starts_with(ver, "2") && to_int(ver) < 2) {
        set_service_error("bad-response",
                          "Server sai phiên bản (bad-response); cập nhật catalog_server.py.");
        g.want_catalog = 0;
        g.want_installed = 0;
        health_log_error("bad-response");
        return;
    }
    if(papps != 0) {
        int sign = 1;
        if(*papps == '-') {
            sign = -1;
            papps++;
        }
        apps = sign * to_int(papps);
        if(apps < 0) apps = 0;
    }
    if(ver[0] == '\0') sc_copy(ver, (int)sizeof(ver), "?");
    g.service_state = SVC_OK;
    g.service_code[0] = '\0';
    g.service_detail[0] = '\0';
    g.cfg_error[0] = '\0';
    copy_utf8(g.service_version, (int)sizeof(g.service_version), ver);
    g.service_apps = apps;
    if(starts_with(g.status, "Không kết nối được dịch vụ cửa hàng") ||
       starts_with(g.status, "Cấu hình dịch vụ không hợp lệ"))
        g.status[0] = '\0';
    char logbuf[160];
    char *p = logbuf;
    p = put_str(p, "store: health ok version=");
    p = put_str(p, ver);
    p = put_str(p, " apps=");
    p = put_int(p, apps);
    *p = '\0';
    if(g.api != NULL) g.api->log_utf8(logbuf);
    g.want_installed = 1;
}

static void net_finish(void)
{
    net_close_socket();
    g.net_phase = NET_IDLE;
    int kind = g.req_kind;
    int app = g.req_app;
    g.req_kind = REQ_NONE;
    g.req_app = -1;
    if(kind == REQ_HEALTH) handle_health_response();
    else if(kind == REQ_CATALOG) handle_catalog_response();
    else if(kind == REQ_INSTALLED) handle_installed_response();
    else if(kind == REQ_INSTALL || kind == REQ_STATUS) handle_job_response(app);
    else if(kind == REQ_UNINSTALL) handle_uninstall_response(app);
}

/* Drives the non-blocking socket. Returns 1 when the screen needs a repaint. */
static int net_poll(uint64_t now_ms)
{
    if(g.net_sock <= 0) return 0;
    uint64_t limit = (g.req_kind == REQ_HEALTH)
                         ? (uint64_t)STORE_HEALTH_TIMEOUT_MS
                         : (uint64_t)STORE_NET_TIMEOUT_MS;
    if(now_ms > g.net_started + limit) {
        net_abort(QEAF_NET_ERR_TIMEOUT);
        return 1;
    }
    if(g.net_phase == NET_OPENING) {
        int state = qeaf_net_state(g.api, g.net_sock);
        if(state == QEAF_NET_OPEN) {
            g.net_phase = NET_SENDING;
            g.net_started = now_ms;
            if(g.api != NULL) g.api->log_utf8("store: net connected");
        } else if(state < 0) {
            net_abort(state);
            return 1;
        }
        return 0;
    }
    if(g.net_phase == NET_SENDING) {
        int total = slen(g.req_buf);
        int sent = qeaf_net_send(g.api, g.net_sock, g.req_buf + g.net_sent,
                                 (size_t)(total - g.net_sent));
        if(sent > 0) {
            g.net_sent += sent;
        } else if(sent != QEAF_NET_ERR_AGAIN) {
            net_abort(sent);
            return 1;
        }
        if(g.net_sent >= total) g.net_phase = NET_RECEIVING;
        return 0;
    }
    if(g.net_phase == NET_RECEIVING) {
        int room = (int)sizeof(g.net_buf) - 1 - g.net_len;
        if(room <= 0) {
            net_finish();
            return 1;
        }
        int got = qeaf_net_recv(g.api, g.net_sock, g.net_buf + g.net_len,
                                (size_t)room);
        if(got > 0) {
            g.net_len += got;
            g.net_buf[g.net_len] = '\0';
            g.net_started = now_ms; /* inactivity timeout, not a hard deadline */
        } else if(got == 0 || got == QEAF_NET_ERR_CLOSED) {
            net_finish();
            return 1;
        } else if(got != QEAF_NET_ERR_AGAIN) {
            net_abort(got);
            return 1;
        }
        /* Delimited bodies finish as soon as their terminator arrives; the
         * tiny OK/ERROR replies wait for the peer to close. */
        if(g.req_kind != REQ_UNINSTALL && g.net_len > 0 &&
           contains(g.net_buf, "\nEND")) {
            net_finish();
            return 1;
        }
        if(g.req_kind == REQ_UNINSTALL) {
            char *body = find_body(g.net_buf);
            if(body != 0 &&
               (starts_with(body, "OK") || starts_with(body, "ERROR")) &&
               contains(body, "\n")) {
                net_finish();
                return 1;
            }
        }
        return 0;
    }
    return 0;
}

/* ---- model --------------------------------------------------------------- */

static int matches_filter(int index, int filter)
{
    if(filter == 0) return 1;
    const char *category = catalog_category(index);
    return str_eq_ci(category, filter == 1 ? "Apps" : "Games");
}

static int filter_count(int filter)
{
    int n = 0;
    for(int i = 0; i < catalog_count(); i++)
        if(matches_filter(i, filter)) n++;
    return n;
}

static int filtered_app(int slot)
{
    int n = 0;
    for(int i = 0; i < catalog_count(); i++) {
        if(!matches_filter(i, g.filter)) continue;
        if(n++ == slot) return i;
    }
    return -1;
}

static int list_count(void)
{
    if(g.tab == TAB_INSTALLED) return g.installed_count;
    return filter_count(g.filter);
}

static int list_app(int slot)
{
    if(slot < 0 || slot >= list_count()) return -1;
    if(g.tab == TAB_INSTALLED) return g.installed[slot];
    return filtered_app(slot);
}

static int is_installed(int app_index)
{
    for(int i = 0; i < g.installed_count; i++)
        if(g.installed[i] == app_index) return 1;
    return 0;
}

static int job_active_for(int app_index)
{
    return app_index >= 0 && g.job_app == app_index &&
           g.job_state != JOB_NONE;
}

static int is_favorite(int app_index)
{
    for(int i = 0; i < g.favorite_count; i++)
        if(g.favorites[i] == app_index) return 1;
    return 0;
}

static void toggle_favorite(int app_index)
{
    for(int i = 0; i < g.favorite_count; i++) {
        if(g.favorites[i] != app_index) continue;
        for(int j = i; j + 1 < g.favorite_count; j++)
            g.favorites[j] = g.favorites[j + 1];
        g.favorite_count--;
        set_status_app("Đã bỏ yêu thích: ", catalog_name(app_index));
        return;
    }
    if(g.favorite_count >= MAX_INSTALLED) return;
    g.favorites[g.favorite_count++] = app_index;
    set_status_app("Đã yêu thích: ", catalog_name(app_index));
}

static const char *request_key(int app_index)
{
    const char *id = catalog_id(app_index);
    return id[0] != '\0' ? id : catalog_name(app_index);
}

static void refresh_installed(void)
{
    if(g.api != NULL && qeaf_api_v9(g.api) != NULL) g.want_installed = 1;
}

static void request_health_refresh(void)
{
    if(g.api == NULL || qeaf_api_v9(g.api) == NULL || !g.cfg_valid) return;
    g.want_health = 1;
    g.service_state = SVC_CHECKING;
    g.service_code[0] = '\0';
    g.service_detail[0] = '\0';
}

static void request_refresh(void)
{
    if(g.api == NULL || qeaf_api_v9(g.api) == NULL) {
        set_status_text("Cần ABI v9 để kết nối dịch vụ cửa hàng");
        return;
    }
    (void)config_reload();
    if(!g.cfg_valid) return;
    g.want_health = 1;
    g.want_catalog = 1;
    g.want_installed = 1;
    g.service_state = SVC_CHECKING;
    g.service_code[0] = '\0';
    g.service_detail[0] = '\0';
    set_status_text("Đang kiểm tra dịch vụ và làm mới danh mục…");
}

static void open_service_screen(void)
{
    g.svc_open = 1;
    (void)config_reload();
    request_health_refresh();
}

/* Ask the store service to download the package and install it on the OS. */
static void request_install(int app_index)
{
    if(app_index < 0 || app_index >= catalog_count()) return;
    if(is_installed(app_index)) return;
    if(job_active_for(app_index)) {
        set_status_text("Đang cài đặt ứng dụng này…");
        return;
    }
    if(g.job_app >= 0 && g.job_state != JOB_NONE) {
        set_status_app("Đang cài đặt ứng dụng khác: ", catalog_name(g.job_app));
        return;
    }
    if(catalog_url(app_index)[0] == '\0') {
        set_status_text("Ứng dụng chưa có liên kết tải xuống");
        return;
    }
    if(g.api == NULL || qeaf_api_v9(g.api) == NULL) {
        set_status_text("Cần ABI v9 để cài đặt ứng dụng");
        if(g.api != NULL) g.api->log_utf8("store: install needs abi v9");
        return;
    }
    if(!g.cfg_valid) {
        if(g.cfg_error[0] != '\0') set_status_text(g.cfg_error);
        return;
    }
    if(g.pending_install >= 0) return;
    g.job_app = app_index;
    g.job_state = JOB_QUEUED;
    g.job_percent = -1;
    copy_utf8(g.job_msg, (int)sizeof(g.job_msg), "Đang chờ dịch vụ cửa hàng…");
    copy_utf8(g.job_id, (int)sizeof(g.job_id), catalog_id(app_index));
    g.op_app = app_index;
    g.pending_install = app_index;
    g.next_poll = g.now + (uint64_t)STORE_POLL_MS;
    if(g.api != NULL) g.api->log_utf8("store: install request");
}

/* Ask the store service to remove the package from the OS. */
static void request_uninstall(int app_index)
{
    if(app_index < 0) return;
    if(job_active_for(app_index)) {
        set_status_text("Ứng dụng đang được cài đặt");
        return;
    }
    if(!is_installed(app_index)) {
        set_status_text("Ứng dụng chưa được cài đặt");
        return;
    }
    if(g.pending_uninstall >= 0 || g.req_kind == REQ_UNINSTALL) {
        set_status_text("Đang gỡ cài đặt…");
        return;
    }
    if(g.api == NULL || qeaf_api_v9(g.api) == NULL) {
        set_status_text("Cần ABI v9 để gỡ cài đặt");
        return;
    }
    if(!g.cfg_valid) {
        if(g.cfg_error[0] != '\0') set_status_text(g.cfg_error);
        return;
    }
    g.pending_uninstall = app_index;
    g.op_app = app_index;
    set_status_app("Đang gỡ cài đặt ", catalog_name(app_index));
    if(g.api != NULL) g.api->log_utf8("store: uninstall request");
}

/* Label shown on the install button while a job is active (returns 1). */
static int install_button_label(int app_index, char *buf, int cap, int compact)
{
    if(cap <= 0) return 0;
    buf[0] = '\0';
    if(!job_active_for(app_index)) return 0;
    char *p = buf;
    if(g.job_state == JOB_QUEUED) {
        p = put_str(p, compact ? "Đang chờ…" : "Đang chờ dịch vụ…");
        *p = '\0';
        return 1;
    }
    if(g.job_state == JOB_DOWNLOADING)
        p = put_str(p, compact ? "Tải…" : "Đang tải…");
    else
        p = put_str(p, compact ? "Cài…" : "Đang cài đặt…");
    if(g.job_percent >= 0 && (int)(p - buf) < cap - 8) {
        *p++ = ' ';
        p = put_int(p, g.job_percent);
        *p++ = '%';
    }
    *p = '\0';
    return 1;
}

/* Issues queued requests one at a time whenever the socket is free. Returns 1
 * when a request failed immediately (so the caller repaints the error UI). */
static int schedule_requests(void)
{
    if(g.api == NULL || g.net_phase != NET_IDLE) return 0;
    if(qeaf_api_v9(g.api) == NULL || !g.cfg_valid) {
        g.want_health = 0;
        g.want_catalog = 0;
        g.want_installed = 0;
        g.pending_install = -1;
        g.pending_uninstall = -1;
        return 0;
    }
    if(g.pending_install >= 0) {
        int app = g.pending_install;
        g.pending_install = -1;
        if(app >= catalog_count() ||
           !start_request(REQ_INSTALL, app, STORE_INSTALL_PATH, 1,
                          request_key(app))) {
            if(g.job_app == app) {
                g.job_app = -1;
                g.job_state = JOB_NONE;
            }
            g.op_app = -1;
            return 1;
        }
        return 0;
    }
    if(g.pending_uninstall >= 0) {
        int app = g.pending_uninstall;
        g.pending_uninstall = -1;
        if(app >= catalog_count() ||
           !start_request(REQ_UNINSTALL, app, STORE_UNINSTALL_PATH, 1,
                          request_key(app))) {
            g.op_app = -1;
            return 1;
        }
        return 0;
    }
    if(g.want_health) {
        g.want_health = 0;
        if(!start_request(REQ_HEALTH, -1, STORE_HEALTH_PATH, 0, 0)) {
            /* start_failed() already classified and displayed the error */
            return 1;
        }
        return 0;
    }
    if(g.job_app >= 0 && g.job_state != JOB_NONE && g.now >= g.next_poll) {
        int app = g.job_app;
        if(app >= catalog_count()) {
            g.job_app = -1;
            g.job_state = JOB_NONE;
            return 0;
        }
        if(!start_request(REQ_STATUS, app, STORE_STATUS_PATH, 0,
                          request_key(app))) {
            if(g.job_app == app) {
                g.job_app = -1;
                g.job_state = JOB_NONE;
            }
            return 1;
        }
        return 0;
    }
    if(g.want_catalog) {
        g.want_catalog = 0;
        if(!start_request(REQ_CATALOG, -1, STORE_NET_PATH, 0, 0)) return 1;
        return 0;
    }
    if(g.want_installed) {
        g.want_installed = 0;
        if(!start_request(REQ_INSTALLED, -1, STORE_INSTALLED_PATH, 0, 0))
            return 1;
        return 0;
    }
    return 0;
}

static void open_detail(int app_index)
{
    g.detail = app_index;
    g.sheet.offset = 0;
    g.shot_x = 0;
    g.status[0] = '\0';
}

/* ---- shared widgets ------------------------------------------------------ */

static void draw_snackbar(int y)
{
    if(g.status[0] == '\0') return;
    char buf[240];
    fit_text(buf, (int)sizeof(buf), g.status, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 600);
    fill(24, y, 672, SNACK_H, 16, UI_SNACK);
    int th = vq_font_height(VQ_FONT_FACE_BODY);
    text(52, y + (SNACK_H - th) / 2, buf, QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_REGULAR, UI_SURFACE, UI_SNACK);
}

/* Filled green pill: "Cài đặt" with the download glyph, a job state such as
 * "Đang tải… 42%", or a compact label on the row pill. */
static void draw_filled_button(int x, int y, int w, int h, const char *label,
                               int icon)
{
    fill(x, y, w, h, h / 2, UI_GREEN);
    uint32_t size = QEAF_TEXT_SIZE_BODY;
    int th = vq_font_height(VQ_FONT_FACE_BODY);
    int tw = text_width(label, size, QEAF_TEXT_WEIGHT_BOLD);
    int glyph = icon ? (h >= 72 ? 26 : 20) : 0;
    int gap = icon ? (h >= 72 ? 12 : 8) : 0;
    int total = glyph + gap + tw;
    if(total > w - 20) {
        char buf[64];
        fit_text(buf, (int)sizeof(buf), label, size, QEAF_TEXT_WEIGHT_BOLD,
                 w - 24);
        text_center(x, y, w, h, buf, size, QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE,
                    UI_GREEN);
        return;
    }
    int sx = x + (w - total) / 2;
    if(icon) icon_download(sx, y + (h - glyph) / 2, glyph, UI_SURFACE);
    text(sx + glyph + gap, y + (h - th) / 2, label, size,
         QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE, UI_GREEN);
}

/* Outlined green pill: "Mở" (installed row) or "Gỡ cài đặt" (detail page). */
static void draw_outline_button(int x, int y, int w, int h, const char *label)
{
    fill(x, y, w, h, h / 2, UI_GREEN);
    fill(x + 2, y + 2, w - 4, h - 4, h / 2 - 2, UI_BG);
    char buf[64];
    fit_text(buf, (int)sizeof(buf), label, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, w - 24);
    text_center(x, y, w, h, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
                UI_GREEN, UI_BG);
}

/* Wishlist toggle: tonal pill with bookmark when saved, outlined otherwise. */
static void draw_favorite_button(int x, int y, int w, int h, int selected)
{
    uint16_t bg;
    uint16_t fg;
    const char *label = "Yêu thích";
    if(selected) {
        bg = UI_GREEN_SOFT;
        fg = UI_GREEN_INK;
        fill(x, y, w, h, h / 2, bg);
    } else {
        fill(x, y, w, h, h / 2, UI_OUTLINE);
        fill(x + 2, y + 2, w - 4, h - 4, h / 2 - 2, UI_BG);
        bg = UI_BG;
        fg = UI_INK;
    }
    int th = vq_font_height(VQ_FONT_FACE_BODY);
    int tw = text_width(label, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD);
    int icon = 24;
    int gap = 10;
    int total = icon + gap + tw;
    int ix = x + (w - total) / 2;
    icon_bookmark(ix, y + (h - icon) / 2, icon, selected ? 1 : 0, fg, bg);
    text(ix + icon + gap, y + (h - th) / 2, label, QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, fg, bg);
}

/* The action pill of a store row: install, progress, or "Mở" when installed. */
static void draw_row_action(int app_index, int y)
{
    char label[48];
    if(install_button_label(app_index, label, (int)sizeof(label), 1)) {
        draw_filled_button(ROW_PILL_X, y + ROW_PILL_Y, ROW_PILL_W, ROW_PILL_H,
                           label, 0);
    } else if(is_installed(app_index)) {
        draw_outline_button(ROW_PILL_X, y + ROW_PILL_Y, ROW_PILL_W, ROW_PILL_H,
                            "Mở");
    } else {
        draw_filled_button(ROW_PILL_X, y + ROW_PILL_Y, ROW_PILL_W, ROW_PILL_H,
                           "Cài đặt", 1);
    }
}

static void draw_avatar_top(void)
{
    draw_avatar(AVATAR_X, AVATAR_Y, AVATAR_D);
}

static void draw_topbar(void)
{
    fill(SEARCH_X, TOPBAR_Y, SEARCH_W, SEARCH_H, SEARCH_H / 2, UI_SOFT);
    play_mark(56, TOPBAR_Y + 19, 34);
    int th = vq_font_height(VQ_FONT_FACE_BODY);
    text(110, TOPBAR_Y + (SEARCH_H - th) / 2, "Tìm ứng dụng & trò chơi",
         QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_SOFT);
    draw_avatar_top();
}

static const char *chip_label(int i)
{
    switch(i) {
    case 0: return "Tất cả";
    case 1: return "Ứng dụng";
    case 2: return "Trò chơi";
    default: return "";
    }
}

static int chip_width(int i)
{
    int tw = text_width(chip_label(i), QEAF_TEXT_SIZE_BODY,
                        QEAF_TEXT_WEIGHT_BOLD);
    int w = tw + 44;
    return w < 104 ? 104 : w;
}

static int chip_left(int i)
{
    int x = 24;
    for(int k = 0; k < i; k++) x += chip_width(k) + CHIP_GAP;
    return x;
}

static void draw_chips(void)
{
    for(int i = 0; i < 3; i++) {
        int x = chip_left(i);
        int w = chip_width(i);
        int selected = g.filter == i;
        uint16_t bg = selected ? UI_GREEN_SOFT : UI_SOFT;
        uint16_t fg = selected ? UI_GREEN_INK : UI_INK;
        fill(x, CHIP_Y, w, CHIP_H, CHIP_H / 2, bg);
        text_center(x, CHIP_Y, w, CHIP_H, chip_label(i),
                    QEAF_TEXT_SIZE_BODY,
                    selected ? QEAF_TEXT_WEIGHT_BOLD : QEAF_TEXT_WEIGHT_REGULAR,
                    fg, bg);
    }
}

static void pager_window(int count, int active, int *start, int *shown)
{
    int dots = count > DOTS_MAX ? DOTS_MAX : count;
    int s = 0;
    if(count > dots) {
        s = active - dots / 2;
        if(s < 0) s = 0;
        if(s > count - dots) s = count - dots;
    }
    *start = s;
    *shown = dots;
}

/* Returns the left edge of dot i (0-based within the window) and its width. */
static void pager_dot_box(int start, int shown, int active, int i, int *dx,
                          int *dw)
{
    int total = 0;
    for(int k = 0; k < shown; k++) {
        int w = (start + k == active) ? DOTS_ACTIVE_W : DOTS_D;
        total += w + (k ? DOTS_GAP : 0);
    }
    int x = CANVAS_W / 2 - total / 2;
    for(int k = 0; k < i; k++) {
        x += (start + k == active ? DOTS_ACTIVE_W : DOTS_D) + DOTS_GAP;
    }
    *dx = x;
    *dw = (start + i == active) ? DOTS_ACTIVE_W : DOTS_D;
}

static void draw_pager_dots(void)
{
    int count = catalog_count();
    if(count <= 1) return;
    int start = 0;
    int shown = 0;
    pager_window(count, g.home_page, &start, &shown);
    for(int i = 0; i < shown; i++) {
        int dx = 0;
        int dw = 0;
        pager_dot_box(start, shown, g.home_page, i, &dx, &dw);
        int active = (start + i == g.home_page);
        fill(dx, DOTS_Y, dw, DOTS_D, DOTS_D / 2, active ? UI_GREEN : UI_OUTLINE);
    }
}

static void draw_section_title(void)
{
    const char *title = "Gợi ý cho bạn";
    if(g.filter == 1) title = "Ứng dụng nổi bật";
    else if(g.filter == 2) title = "Trò chơi nổi bật";
    text(24, SECTION_Y, title, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, UI_BG);
}

/* One store row: icon tile, name, category/version, one-line summary and the
 * action pill on the right. */
static void draw_app_row(int app_index, int y)
{
    draw_icon_tile(app_index, 24, y + (ROW_H - ROW_ICON) / 2, ROW_ICON, UI_BG);

    char buf[120];
    fit_text(buf, (int)sizeof(buf), catalog_name(app_index),
             QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, ROW_TEXT_W);
    text(140, y + 18, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, UI_BG);

    char meta[96];
    char *p = meta;
    p = put_str(p, catalog_category(app_index));
    p = put_str(p, "  •  v");
    p = put_str(p, catalog_version(app_index));
    *p = '\0';
    fit_text(buf, (int)sizeof(buf), meta, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, ROW_TEXT_W);
    text(140, y + 50, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
         UI_MUTED, UI_BG);

    fit_text(buf, (int)sizeof(buf), catalog_summary(app_index),
             QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, ROW_TEXT_W);
    text(140, y + 82, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
         UI_FAINT, UI_BG);

    draw_row_action(app_index, y);
}

static void draw_empty_state(const char *title, const char *hint)
{
    int cx = CANVAS_W / 2;
    circle(cx - 60, 588, 120, UI_SOFT);
    fill(cx - 26, 622, 52, 52, 16, UI_OUTLINE);
    int th = vq_font_height(VQ_FONT_FACE_BODY);
    text_center(0, 738, CANVAS_W, th, title, QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);
    char buf[160];
    fit_text(buf, (int)sizeof(buf), hint, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 640);
    text_center(0, 778, CANVAS_W, th, buf, QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_BG);
}

static void draw_nav(void)
{
    fill(0, NAV_Y, CANVAS_W, CANVAS_H - NAV_Y, 0, UI_SURFACE);
    h_line(0, NAV_Y, CANVAS_W, UI_OUTLINE);
    int busy = net_busy() || g.want_catalog || g.want_installed;
    int th = vq_font_height(VQ_FONT_FACE_BODY);
    for(int i = 0; i < 3; i++) {
        int cx = 120 + i * 240;
        int active = (i == 0 && g.tab == TAB_EXPLORE) ||
                     (i == 1 && g.tab == TAB_INSTALLED);
        uint16_t color = active ? UI_GREEN : UI_MUTED;
        if(active) fill(cx - 36, NAV_Y + 18, 72, 36, 18, UI_GREEN_SOFT);
        if(i == 0) {
            triangle_right(cx - 10, NAV_Y + 24, 24, color);
        } else if(i == 1) {
            icon_grid(cx - 12, NAV_Y + 24, 24, color);
        } else if(busy) {
            icon_stop(cx - 12, NAV_Y + 24, 24, color);
        } else {
            icon_download(cx - 12, NAV_Y + 24, 24, color);
        }
        const char *label = "Cửa hàng";
        if(i == 1) label = "Đã cài";
        else if(i == 2) label = busy ? "Đang tải" : "Tải lại";
        text_center(cx - 90, NAV_Y + 70, 180, th, label, QEAF_TEXT_SIZE_BODY,
                    active ? QEAF_TEXT_WEIGHT_BOLD : QEAF_TEXT_WEIGHT_REGULAR,
                    color, UI_SURFACE);
    }
}

/* ---- home screen --------------------------------------------------------- */

static void draw_featured(void)
{
    int count = catalog_count();
    if(count <= 0) return;
    if(g.home_page >= count) g.home_page = count - 1;
    if(g.home_page < 0) g.home_page = 0;
    int app = g.home_page;
    int pal = palette_index(app);
    uint16_t bg = k_brand_bg[pal];
    uint16_t accent = k_brand_accent[pal];

    fill(HERO_X, HERO_Y, HERO_W, HERO_H, HERO_R, bg);
    circle(HERO_X + HERO_W - 250, HERO_Y + 14, 236, accent);

    /* White icon tile on the right of the highlight card. */
    int tile = 160;
    int tx = HERO_X + HERO_W - 28 - tile;
    int ty = HERO_Y + (HERO_H - tile) / 2;
    fill(tx, ty, tile, tile, 36, UI_BG);
    draw_icon_tile(app, tx + 16, ty + 16, 128, UI_BG);

    text(56, HERO_Y + 26, "NỔI BẬT", QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE, bg);

    char buf[120];
    fit_text(buf, (int)sizeof(buf), catalog_name(app), QEAF_TEXT_SIZE_TITLE,
             QEAF_TEXT_WEIGHT_BOLD, 430);
    text(56, HERO_Y + 54, buf, QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
         UI_SURFACE, bg);

    char meta[80];
    char *p = meta;
    p = put_str(p, catalog_category(app));
    p = put_str(p, "  •  Miễn phí");
    *p = '\0';
    fit_text(buf, (int)sizeof(buf), meta, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 420);
    text(56, HERO_Y + 98, buf, QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_REGULAR, UI_SURFACE, bg);

    wrap_text(56, HERO_Y + 132, 420, 30, catalog_summary(app),
              QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, UI_SURFACE, bg,
              2, 1);

    int pill_w = text_width("Xem ngay", QEAF_TEXT_SIZE_BODY,
                            QEAF_TEXT_WEIGHT_BOLD) + 52;
    fill(56, HERO_Y + 220, pill_w, 52, 26, UI_SURFACE);
    text_center(56, HERO_Y + 220, pill_w, 52, "Xem ngay",
                QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, bg, UI_SURFACE);

    draw_pager_dots();
}

/* Persistent error banner with address, code and a Retry button. */
static const char *banner_hint_for(const char *code)
{
    if(str_eq(code, "timeout")) return "Kiểm tra Wi-Fi/firewall rồi thử lại";
    if(str_eq(code, "bad-response")) return "Server sai định dạng/phiên bản";
    if(str_eq(code, "config")) return "Sửa host/port trong assets/store.conf";
    return "Chạy catalog_server.py rồi thử lại";
}

static void draw_service_banner(int y)
{
    if(g.service_state != SVC_ERROR || g.service_detail[0] == '\0') return;
    int x = 24;
    int w = 672;
    int h = 108;
    fill(x, y, w, h, 20, UI_SNACK);
    char title[96];
    char line[128];
    char url[96];
    char *p = title;
    p = put_str(p, "Dịch vụ cửa hàng · ");
    p = put_str(p, g.service_code[0] ? g.service_code : "lỗi");
    *p = '\0';
    fit_text(line, (int)sizeof(line), title, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, 460);
    text(x + 20, y + 12, line, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_SURFACE, UI_SNACK);
    addr_url(url, (int)sizeof(url));
    fit_text(line, (int)sizeof(line), url, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 460);
    text(x + 20, y + 42, line, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
         UI_GREEN_SOFT, UI_SNACK);
    fit_text(line, (int)sizeof(line), banner_hint_for(g.service_code),
             QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, 460);
    text(x + 20, y + 72, line, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
         UI_SURFACE, UI_SNACK);

    int bw = 136;
    int bh = 48;
    int bx = x + w - 20 - bw;
    int by = y + (h - bh) / 2;
    fill(bx, by, bw, bh, bh / 2, UI_GREEN);
    text_center(bx, by, bw, bh, "Thử lại", QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE, UI_GREEN);
    g.banner_visible = 1;
    g.banner_x = x;
    g.banner_y = y;
    g.banner_w = w;
    g.banner_h = h;
    g.banner_retry_x = bx;
    g.banner_retry_y = by;
    g.banner_retry_w = bw;
    g.banner_retry_h = bh;
}

/* Service details / Settings screen: current address, live /health status,
 * diagnostic message and a Retry button. Opened from the avatar or banner. */
static void draw_service_screen(void)
{
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);

    int bx = 24;
    int by = 28;
    int bd = 60;
    circle(bx, by, bd, UI_SOFT);
    chevron_left(bx + bd / 2, by + bd / 2, 9, 5, UI_INK);
    g.svc_back_x = bx;
    g.svc_back_y = by;
    g.svc_back_d = bd;
    text(104, 38, "Dịch vụ cửa hàng", QEAF_TEXT_SIZE_TITLE,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);

    int cx = 24;
    int cw = 672;
    fill(cx, 124, cw, 132, 20, UI_CARD);
    text(cx + 24, 144, "Địa chỉ hiện tại", QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, UI_MUTED, UI_CARD);
    char url[96];
    char line[160];
    addr_url(url, (int)sizeof(url));
    fit_text(line, (int)sizeof(line), url, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, cw - 48);
    text(cx + 24, 178, line, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, UI_CARD);
    char *p = line;
    p = put_str(p, "Nguồn: ");
    p = put_str(p, g.cfg_source[0] ? g.cfg_source : "mặc định");
    *p = '\0';
    text(cx + 24, 212, line, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
         UI_MUTED, UI_CARD);

    int sy = 280;
    int sh = 360;
    fill(cx, sy, cw, sh, 20, UI_CARD);
    text(cx + 24, sy + 20, "Trạng thái kết nối", QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, UI_MUTED, UI_CARD);
    char st[120];
    uint16_t stc = UI_INK;
    char *q = st;
    if(g.service_state == SVC_CHECKING) {
        q = put_str(q, "Đang kiểm tra /health…");
    } else if(g.service_state == SVC_OK) {
        q = put_str(q, "Đã kết nối · v");
        q = put_str(q, g.service_version[0] ? g.service_version : "?");
        q = put_str(q, " · ");
        q = put_int(q, g.service_apps);
        q = put_str(q, " ứng dụng");
        stc = UI_GREEN_INK;
    } else {
        q = put_str(q, "Không kết nối · ");
        q = put_str(q, g.service_code[0] ? g.service_code : "error");
        stc = UI_RED;
    }
    *q = '\0';
    char fitted[140];
    fit_text(fitted, (int)sizeof(fitted), st, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, cw - 48);
    text(cx + 24, sy + 54, fitted, QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, stc, UI_CARD);
    const char *detail = g.service_detail[0]
                             ? g.service_detail
                             : "Dịch vụ cửa hàng cung cấp danh mục và yêu cầu cài đặt/gỡ ứng dụng qua HTTP nội bộ.";
    wrap_text(cx + 24, sy + 92, cw - 48, 32, detail, QEAF_TEXT_SIZE_BODY,
              QEAF_TEXT_WEIGHT_REGULAR, UI_INK, UI_CARD, 6, 1);

    const char *tip =
        "PC: chạy tools/catalog_server.py --host 0.0.0.0, sau đó đặt IP LAN của PC và port 8099 trong assets/store.conf (cùng Wi-Fi, mở firewall). Mặc định 127.0.0.1 dành cho dịch vụ chạy ngay trên thiết bị.";
    text(cx + 8, 670, "Gợi ý", QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, UI_BG);
    wrap_text(cx + 8, 706, cw - 16, 32, tip, QEAF_TEXT_SIZE_BODY,
              QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, UI_BG, 6, 1);

    int by2 = 1320;
    int bh = 84;
    int bw = 320;
    int gap = 16;
    int rx = cx;
    int close_x = rx + bw + gap;
    fill(rx, by2, bw, bh, bh / 2, UI_GREEN);
    text_center(rx, by2, bw, bh, "Thử lại", QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_SURFACE, UI_GREEN);
    g.svc_retry_x = rx;
    g.svc_retry_y = by2;
    g.svc_retry_w = bw;
    g.svc_retry_h = bh;
    fill(close_x, by2, bw, bh, bh / 2, UI_GREEN);
    fill(close_x + 2, by2 + 2, bw - 4, bh - 4, bh / 2 - 2, UI_BG);
    text_center(close_x, by2, bw, bh, "Đóng", QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_GREEN, UI_BG);
    g.svc_close_x = close_x;
    g.svc_close_y = by2;
    g.svc_close_w = bw;
    g.svc_close_h = bh;
}

static void draw_home(void)
{
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);

    if(catalog_count() == 0) {
        draw_topbar();
        draw_chips();
        draw_empty_state("Chưa có ứng dụng",
                         "Đồng bộ Airtable: tools/airtable_sync.py pull");
        draw_service_banner(1320);
        draw_snackbar(g.banner_visible ? 1244 : SNACK_HOME_Y);
        draw_nav();
        return;
    }

    g.list.view_h = LIST_H;
    g.list.content_h = list_count() * ROW_H;
    qeaf_md_list_clamp(&g.list);

    for(int slot = 0; slot < list_count(); slot++) {
        int y = LIST_TOP + slot * ROW_H - g.list.offset;
        if(y + ROW_H <= LIST_TOP || y >= LIST_BOTTOM) continue;
        int app = list_app(slot);
        if(app >= 0) draw_app_row(app, y);
    }

    /* Rows scrolled past the viewport edges are painted over: the chrome is
     * redrawn after the list. */
    fill(0, 0, CANVAS_W, LIST_TOP, 0, UI_BG);
    draw_topbar();
    draw_chips();
    draw_featured();
    draw_section_title();
    fill(0, LIST_BOTTOM, CANVAS_W, CANVAS_H - LIST_BOTTOM, 0, UI_BG);
    if(list_count() == 0)
        draw_empty_state("Không có ứng dụng trong nhóm này",
                         "Chọn 'Tất cả' để xem tất cả.");
    draw_service_banner(1320);
    draw_snackbar(g.banner_visible ? 1244 : SNACK_HOME_Y);
    draw_nav();
}

/* ---- installed library --------------------------------------------------- */

static void draw_installed(void)
{
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);

    g.list.view_h = INST_LIST_H;
    g.list.content_h = g.installed_count * ROW_H;
    qeaf_md_list_clamp(&g.list);

    for(int slot = 0; slot < g.installed_count; slot++) {
        int y = INST_LIST_Y + slot * ROW_H - g.list.offset;
        if(y + ROW_H <= INST_LIST_Y || y >= LIST_BOTTOM) continue;
        draw_app_row(g.installed[slot], y);
    }

    fill(0, 0, CANVAS_W, INST_LIST_Y, 0, UI_BG);
    text(24, 26, "Đã cài đặt", QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
         UI_INK, UI_BG);
    char sub[96];
    char *p = put_int(sub, g.installed_count);
    p = put_str(p, " ứng dụng đã cài trên hệ thống");
    *p = '\0';
    fit_text(sub, (int)sizeof(sub), sub, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 560);
    text(24, 76, sub, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
         UI_MUTED, UI_BG);
    draw_avatar_top();
    fill(0, LIST_BOTTOM, CANVAS_W, CANVAS_H - LIST_BOTTOM, 0, UI_BG);
    if(g.installed_count == 0)
        draw_empty_state("Chưa cài ứng dụng nào",
                         "Mở tab Cửa hàng và chọn 'Cài đặt' cho một ứng dụng.");
    draw_service_banner(1320);
    draw_snackbar(g.banner_visible ? 1244 : SNACK_HOME_Y);
    draw_nav();
}

/* ---- detail page --------------------------------------------------------- */

/* Number of screenshots embedded in the module (live catalogs only carry the
 * count, no pixels). */
static int detail_shot_count(int app_index)
{
    if(g_use_live) return 0;
    int n = 0;
    while(n < 12 && store_app_shot(app_index, n, NULL, NULL) != 0) n++;
    return n;
}

static int detail_strip_max(int app_index)
{
    int n = detail_shot_count(app_index);
    if(n <= 0) return 0;
    int total = n * SHOT_W + (n - 1) * SHOT_GAP;
    int max = total - STRIP_VIEW_W;
    return max > 0 ? max : 0;
}

/* Screen y of the screenshot strip top (may lie above the viewport). */
static int detail_strip_top(int app_index)
{
    if(detail_shot_count(app_index) <= 0) return -1;
    return DETAIL_VIEW_Y - g.sheet.offset + SHOT_TOP_REL;
}

static void detail_link_text(int app_index, char *dst, int cap)
{
    const char *url = catalog_url(app_index);
    if(url[0] != '\0') copy_utf8(dst, cap, url);
    else copy_utf8(dst, cap, "(không có)");
}

typedef struct {
    int has_strip;
    int shots;
    int about_rel;
    int about_lines;
    int link_rel;
    int link_lines;
    int content_h;
} detail_layout_t;

static void detail_layout(int app_index, detail_layout_t *out)
{
    int n = detail_shot_count(app_index);
    out->has_strip = n > 0;
    out->shots = n;
    if(n > 0) out->about_rel = SHOT_TOP_REL + SHOT_H + 32;
    else out->about_rel = COVER_TOP_REL + COVER_H + 32;
        out->about_lines = wrap_lines(catalog_summary(app_index),
                                  QEAF_TEXT_SIZE_BODY,
                                  QEAF_TEXT_WEIGHT_REGULAR, 656, 8);
    if(out->about_lines < 1) out->about_lines = 1;
    out->link_rel = out->about_rel + ABOUT_TEXT_DY +
                    out->about_lines * ABOUT_LINE_H + LINK_HEADER_DY;
    char link[192];
    detail_link_text(app_index, link, (int)sizeof(link));
    out->link_lines = wrap_lines(link, QEAF_TEXT_SIZE_BODY,
                                 QEAF_TEXT_WEIGHT_REGULAR, 656, 3);
    if(out->link_lines < 1) out->link_lines = 1;
    out->content_h = out->link_rel + LINK_TEXT_DY +
                     out->link_lines * LINK_LINE_H + 48;
}

/* Generated cover shown when the app has no embedded screenshots: a brand
 * banner with the icon, name, category and a summary line. */
static void draw_cover(int app_index, int x, int y, int w, int h)
{
    int pal = palette_index(app_index);
    uint16_t bg = k_brand_bg[pal];
    uint16_t accent = k_brand_accent[pal];
    fill(x, y, w, h, 28, bg);
    circle(x + w - 240, y + 16, 220, accent);
    draw_icon_tile(app_index, x + w - 32 - 128, y + (h - 128) / 2, 128, bg);

    char buf[120];
    fit_text(buf, (int)sizeof(buf), catalog_name(app_index),
             QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD, 400);
    text(x + 32, y + 74, buf, QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
         UI_SURFACE, bg);

    char meta[80];
    char *p = meta;
    p = put_str(p, catalog_category(app_index));
    p = put_str(p, "  •  v");
    p = put_str(p, catalog_version(app_index));
    *p = '\0';
    fit_text(buf, (int)sizeof(buf), meta, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, 400);
    text(x + 32, y + 124, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_SURFACE, bg);

    fit_text(buf, (int)sizeof(buf), catalog_summary(app_index),
             QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, 400);
    text(x + 32, y + 162, buf, QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_REGULAR, UI_SURFACE, bg);
}

static void draw_detail_scroll(void)
{
    int app = g.detail;
    detail_layout_t lay;
    detail_layout(app, &lay);
    int base = DETAIL_VIEW_Y - g.sheet.offset;
    uint16_t bg = UI_BG;

    text(32, base + SHOT_HEADER_REL,
         lay.has_strip ? "Ảnh chụp màn hình" : "Hình ảnh",
         QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, UI_INK, bg);

    char label[32];
    if(lay.has_strip) {
        char *p = put_int(label, lay.shots);
        p = put_str(p, " ảnh");
        *p = '\0';
    } else {
        char *p = put_str(label, "Miễn phí");
        *p = '\0';
    }
    text_right(688, base + SHOT_HEADER_REL, label, QEAF_TEXT_SIZE_BODY,
               QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED, bg);

    if(lay.has_strip) {
        for(int i = 0; i < lay.shots; i++) {
            int sx = STRIP_X + i * (SHOT_W + SHOT_GAP) - g.shot_x;
            if(sx >= CANVAS_W || sx + SHOT_W <= 0) continue;
            const uint16_t *px = shot_masked(app, i, bg);
            if(px != 0 && g.api->blit_pixels != NULL)
                (void)g.api->blit_pixels(sx, base + SHOT_TOP_REL, SHOT_W, SHOT_H,
                                        SHOT_W, px);
        }
    } else {
        draw_cover(app, 24, base + COVER_TOP_REL, 672, COVER_H);
    }

    text(32, base + lay.about_rel, "Giới thiệu", QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, bg);
    wrap_text(32, base + lay.about_rel + ABOUT_TEXT_DY, 656, ABOUT_LINE_H,
              catalog_summary(app), QEAF_TEXT_SIZE_BODY,
              QEAF_TEXT_WEIGHT_REGULAR, UI_INK, bg, 8, 1);

    text(32, base + lay.link_rel, "Liên kết tải xuống", QEAF_TEXT_SIZE_BODY,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, bg);
    char link[192];
    detail_link_text(app, link, (int)sizeof(link));
    wrap_text(32, base + lay.link_rel + LINK_TEXT_DY, 656, LINK_LINE_H, link,
              QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, UI_BLUE, bg,
              3, 1);
}

static void draw_detail_stats(int app_index)
{
    fill(32, DETAIL_STATS_Y, 656, DETAIL_STATS_H, 20, UI_CARD);
    fill(250, DETAIL_STATS_Y + 22, 2, DETAIL_STATS_H - 44, 1, UI_OUTLINE);
    fill(468, DETAIL_STATS_Y + 22, 2, DETAIL_STATS_H - 44, 1, UI_OUTLINE);

    char value[64];
    fit_text(value, (int)sizeof(value), catalog_category(app_index),
             QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, 190);
    text_center(32, DETAIL_STATS_Y + 25, 218, 27, value, QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_CARD);
    text_center(32, DETAIL_STATS_Y + 58, 218, 27, "Thể loại",
                QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED,
                UI_CARD);

    char *p = value;
    p = put_str(p, "v");
    p = put_str(p, catalog_version(app_index));
    *p = '\0';
    text_center(250, DETAIL_STATS_Y + 25, 218, 27, value, QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_CARD);
    text_center(250, DETAIL_STATS_Y + 58, 218, 27, "Phiên bản",
                QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED,
                UI_CARD);

    p = put_int(value, catalog_shots(app_index));
    *p = '\0';
    text_center(468, DETAIL_STATS_Y + 25, 218, 27, value, QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_CARD);
    text_center(468, DETAIL_STATS_Y + 58, 218, 27, "Ảnh chụp",
                QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, UI_MUTED,
                UI_CARD);
}

/* Fixed parts of the detail page: brand header with the icon, the rounded
 * white sheet with title / stats / buttons, the bottom install bar and the
 * snackbar. Drawn after the scrolling body so it also clips it. */
static void draw_detail_chrome(void)
{
    int app = g.detail;
    int pal = palette_index(app);
    uint16_t bgbrand = k_brand_bg[pal];
    uint16_t accent = k_brand_accent[pal];

    /* Brand header. */
    fill(0, 0, CANVAS_W, DETAIL_HEADER_H, 0, bgbrand);
    circle(430, 18, 272, accent);
    circle(DETAIL_BACK_X, DETAIL_BACK_Y, DETAIL_BACK_D, UI_BG);
    chevron_left(DETAIL_BACK_X + DETAIL_BACK_D / 2,
                 DETAIL_BACK_Y + DETAIL_BACK_D / 2, 9, 5, UI_INK);
    circle(624, 62, 8, UI_BG);
    circle(648, 62, 8, UI_BG);
    circle(672, 62, 8, UI_BG);
    draw_icon_tile(app, (CANVAS_W - 128) / 2, 112, 128, bgbrand);

    /* Rounded top of the white sheet. */
    fill(0, DETAIL_SHEET_Y, CANVAS_W, 56, 28, UI_BG);
    fill(0, DETAIL_SHEET_Y + 28, CANVAS_W,
         DETAIL_VIEW_Y - (DETAIL_SHEET_Y + 28), 0, UI_BG);

    char buf[120];
    fit_text(buf, (int)sizeof(buf), catalog_name(app), QEAF_TEXT_SIZE_TITLE,
             QEAF_TEXT_WEIGHT_BOLD, 656);
    text(32, DETAIL_TITLE_Y, buf, QEAF_TEXT_SIZE_TITLE,
         QEAF_TEXT_WEIGHT_BOLD, UI_INK, UI_BG);

    char sub[96];
    char *p = sub;
    p = put_str(p, catalog_category(app));
    p = put_str(p, "  •  Miễn phí");
    *p = '\0';
    fit_text(buf, (int)sizeof(buf), sub, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, 656);
    text(32, DETAIL_SUB_Y, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
         UI_GREEN, UI_BG);

    draw_detail_stats(app);

    int installed = is_installed(app);
    char label[64];
    if(install_button_label(app, label, (int)sizeof(label), 0)) {
        draw_filled_button(DETAIL_INSTALL_X, DETAIL_ACT_Y, DETAIL_INSTALL_W,
                           DETAIL_ACT_H, label, 0);
    } else if(installed) {
        draw_outline_button(DETAIL_INSTALL_X, DETAIL_ACT_Y, DETAIL_INSTALL_W,
                            DETAIL_ACT_H, "Gỡ cài đặt");
    } else {
        draw_filled_button(DETAIL_INSTALL_X, DETAIL_ACT_Y, DETAIL_INSTALL_W,
                           DETAIL_ACT_H, "Cài đặt", 1);
    }
    draw_favorite_button(DETAIL_FAV_X, DETAIL_ACT_Y, DETAIL_FAV_W,
                         DETAIL_ACT_H, is_favorite(app));
    fill(0, DETAIL_DIV_Y, CANVAS_W, 2, 0, UI_OUTLINE);

    /* Bottom action bar. */
    fill(0, DETAIL_BAR_Y, CANVAS_W, CANVAS_H - DETAIL_BAR_Y, 0, UI_BG);
    h_line(0, DETAIL_BAR_Y, CANVAS_W, UI_OUTLINE);
    if(install_button_label(app, label, (int)sizeof(label), 0)) {
        draw_filled_button(32, DETAIL_BAR_PILL_Y, 656, DETAIL_BAR_PILL_H,
                           label, 0);
    } else if(installed) {
        draw_outline_button(32, DETAIL_BAR_PILL_Y, 656, DETAIL_BAR_PILL_H,
                            "Gỡ cài đặt");
    } else {
        draw_filled_button(32, DETAIL_BAR_PILL_Y, 656, DETAIL_BAR_PILL_H,
                           "Cài đặt", 1);
    }
}

static void draw_detail(void)
{
    if(g.detail < 0 || g.detail >= catalog_count()) {
        g.detail = -1;
        draw_home();
        return;
    }
    if(g.api == NULL) return;
    fill(0, 0, CANVAS_W, CANVAS_H, 0, UI_BG);

    detail_layout_t lay;
    detail_layout(g.detail, &lay);
    g.sheet.view_h = DETAIL_VIEW_H;
    g.sheet.content_h = lay.content_h;
    qeaf_md_list_clamp(&g.sheet);
    int maxx = detail_strip_max(g.detail);
    if(g.shot_x > maxx) g.shot_x = maxx;
    if(g.shot_x < 0) g.shot_x = 0;

    draw_detail_scroll();
    draw_detail_chrome();
    draw_service_banner(1288);
    draw_snackbar(g.banner_visible ? 1212 : SNACK_DETAIL_Y);
}

static void draw_all(void)
{
    if(g.api == NULL) return;
    g.banner_visible = 0;
    if(g.svc_open) draw_service_screen();
    else if(g.detail >= 0) draw_detail();
    else if(g.tab == TAB_INSTALLED) draw_installed();
    else draw_home();
    qeaf_vf_touch_paint(g.api, &g_touch);
}

/* ---- input --------------------------------------------------------------- */

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* Which area a press starts in; decides what a drag will scroll. */
static int press_region(int x, int y)
{
    (void)x;
    if(g.detail >= 0) {
        if(y < DETAIL_VIEW_Y || y >= DETAIL_BAR_Y) return DRAG_NONE;
        int strip_top = detail_strip_top(g.detail);
        if(strip_top >= 0 && y >= strip_top - 8 &&
           y < strip_top + SHOT_H + 8) return DRAG_STRIP;
        return DRAG_LIST;
    }
    if(g.tab == TAB_INSTALLED)
        return (y >= INST_LIST_Y && y < LIST_BOTTOM) ? DRAG_LIST : DRAG_NONE;
    if(y >= HERO_Y && y < HERO_Y + HERO_H) return DRAG_HERO;
    if(y >= LIST_TOP && y < LIST_BOTTOM) return DRAG_LIST;
    return DRAG_NONE;
}

static void handle_service_tap(int x, int y)
{
    if(inside(x, y, g.svc_back_x, g.svc_back_y, g.svc_back_d, g.svc_back_d) ||
       inside(x, y, g.svc_close_x, g.svc_close_y, g.svc_close_w,
              g.svc_close_h)) {
        g.svc_open = 0;
        return;
    }
    if(inside(x, y, g.svc_retry_x, g.svc_retry_y, g.svc_retry_w,
              g.svc_retry_h)) {
        request_refresh();
        return;
    }
}

static void handle_tap(int x, int y)
{
    if(g.banner_visible &&
       inside(x, y, g.banner_x, g.banner_y, g.banner_w, g.banner_h)) {
        if(inside(x, y, g.banner_retry_x, g.banner_retry_y,
                  g.banner_retry_w, g.banner_retry_h))
            request_refresh();
        else
            open_service_screen();
        return;
    }
    if(g.detail >= 0) {
        if(inside(x, y, DETAIL_BACK_X, DETAIL_BACK_Y, DETAIL_BACK_D,
                  DETAIL_BACK_D)) {
            g.detail = -1;
            g.list.offset = 0;
            g.sheet.offset = 0;
            g.shot_x = 0;
            return;
        }
        if(inside(x, y, DETAIL_INSTALL_X, DETAIL_ACT_Y, DETAIL_INSTALL_W,
                  DETAIL_ACT_H) ||
           inside(x, y, 32, DETAIL_BAR_PILL_Y, 656, DETAIL_BAR_PILL_H)) {
            if(job_active_for(g.detail)) {
                set_status_text("Đang cài đặt ứng dụng này…");
            } else if(is_installed(g.detail)) {
                request_uninstall(g.detail);
            } else {
                request_install(g.detail);
            }
            return;
        }
        if(inside(x, y, DETAIL_FAV_X, DETAIL_ACT_Y, DETAIL_FAV_W,
                  DETAIL_ACT_H)) {
            toggle_favorite(g.detail);
            return;
        }
        return;
    }

    /* Avatar opens the service details / diagnostics screen. */
    if(inside(x, y, AVATAR_X, AVATAR_Y, AVATAR_D, AVATAR_D)) {
        open_service_screen();
        return;
    }

    /* Bottom navigation. */
    if(y >= NAV_Y && y < CANVAS_H) {
        if(x < 240) {
            g.tab = TAB_EXPLORE;
            g.list.offset = 0;
            return;
        }
        if(x < 480) {
            g.tab = TAB_INSTALLED;
            g.list.offset = 0;
            refresh_installed();
            return;
        }
        /* "Tải lại" always queues a catalog + installed refresh; the scheduler
         * runs it after any in-flight request, so tapping while loading just
         * asks for one more refresh instead of being ignored. */
        request_refresh();
        return;
    }

    if(g.tab == TAB_INSTALLED) {
        if(y >= INST_LIST_Y && y < LIST_BOTTOM) {
            int slot = (y - INST_LIST_Y + g.list.offset) / ROW_H;
            if(slot >= 0 && slot < g.installed_count) {
                int row_y = INST_LIST_Y + slot * ROW_H - g.list.offset;
                if(y >= row_y && y < row_y + ROW_H)
                    open_detail(g.installed[slot]);
            }
        }
        return;
    }

    /* Filter chips. */
    if(y >= CHIP_Y && y < CHIP_Y + CHIP_H) {
        for(int i = 0; i < 3; i++) {
            if(inside(x, y, chip_left(i), CHIP_Y, chip_width(i), CHIP_H)) {
                g.filter = i;
                g.list.offset = 0;
                return;
            }
        }
    }

    /* Pager dots. */
    if(y >= DOTS_Y - 8 && y < DOTS_Y + DOTS_D + 8) {
        int count = catalog_count();
        if(count > 1) {
            int start = 0;
            int shown = 0;
            pager_window(count, g.home_page, &start, &shown);
            for(int i = 0; i < shown; i++) {
                int dx = 0;
                int dw = 0;
                pager_dot_box(start, shown, g.home_page, i, &dx, &dw);
                if(x >= dx - 8 && x < dx + dw + 8) {
                    g.home_page = start + i;
                    return;
                }
            }
        }
    }

    /* Featured card opens the app. */
    if(y >= HERO_Y && y < HERO_Y + HERO_H) {
        if(catalog_count() > 0) open_detail(g.home_page);
        return;
    }

    if(y >= LIST_TOP && y < LIST_BOTTOM) {
        int slot = (y - LIST_TOP + g.list.offset) / ROW_H;
        if(slot < 0 || slot >= list_count()) return;
        int app = list_app(slot);
        if(app < 0) return;
        int row_y = LIST_TOP + slot * ROW_H - g.list.offset;
        if(y < row_y || y >= row_y + ROW_H) return;
        if(inside(x, y, ROW_PILL_X, row_y + ROW_PILL_Y, ROW_PILL_W,
                  ROW_PILL_H)) {
            if(job_active_for(app)) {
                set_status_text("Đang cài đặt ứng dụng này…");
            } else if(is_installed(app)) {
                open_detail(app);
            } else {
                request_install(app);
            }
            return;
        }
        open_detail(app);
    }
}

/* ---- lifecycle ----------------------------------------------------------- */

void *create(const qeaf_app_api_v6 *api)
{
    /* Runs on ABI 6 (Máy ảo VQEAF / qeaf-sim.exe) and ABI 9 (network): the
     * catalog is embedded either way, only the live refresh needs v9. */
    if(api == NULL || api->abi_version < VQEAF_APP_API_V6_VERSION) return NULL;
    g.api = api;
    g.tab = TAB_EXPLORE;
    g.detail = -1;
    g.installed_count = 0;
    g.favorite_count = 0;
    g.os_installed_count = 0;
    g.filter = 0;
    g.home_page = 0;
    g.list.offset = 0;
    g.list.view_h = LIST_H;
    g.list.content_h = 0;
    g.sheet.offset = 0;
    g.sheet.view_h = DETAIL_VIEW_H;
    g.sheet.content_h = 0;
    g.shot_x = 0;
    g.pressed = 0;
    g.dragging = 0;
    g.drag_mode = DRAG_NONE;
    g.press_zone = DRAG_NONE;
    g.start_x = 0;
    g.start_y = 0;
    g.last_x = 0;
    g.last_y = 0;
    g.net_sock = 0;
    g.net_phase = NET_IDLE;
    g.net_sent = 0;
    g.net_len = 0;
    g.net_started = 0;
    g.req_kind = REQ_NONE;
    g.req_app = -1;
    g.req_buf[0] = '\0';
    g.want_catalog = 0;
    g.want_installed = 0;
    g.pending_install = -1;
    g.pending_uninstall = -1;
    g.op_app = -1;
    g.job_app = -1;
    g.job_state = JOB_NONE;
    g.job_percent = -1;
    g.job_id[0] = '\0';
    g.job_msg[0] = '\0';
    g.next_poll = 0;
    g.net_buf[0] = '\0';
    g.now = 0;
    g.status_at = 0;
    g.status[0] = '\0';
    sc_defaults(&g.cfg);
    g.cfg_valid = 1;
    g.cfg_loaded = 0;
    g.cfg_has_file = 0;
    g.cfg_source[0] = '\0';
    g.cfg_error[0] = '\0';
    g.want_health = 0;
    g.service_state = SVC_CHECKING;
    g.service_code[0] = '\0';
    g.service_version[0] = '\0';
    g.service_apps = 0;
    g.service_detail[0] = '\0';
    g.svc_open = 0;
    g.banner_visible = 0;
    g.banner_x = g.banner_y = g.banner_w = g.banner_h = 0;
    g.banner_retry_x = g.banner_retry_y = g.banner_retry_w = g.banner_retry_h = 0;
    g.svc_retry_x = g.svc_retry_y = g.svc_retry_w = g.svc_retry_h = 0;
    g.svc_close_x = g.svc_close_y = g.svc_close_w = g.svc_close_h = 0;
    g.svc_back_x = 24;
    g.svc_back_y = 28;
    g.svc_back_d = 60;
    char line[40];
    char *p = line;
    p = put_str(p, "store: create abi=");
    p = put_int(p, (int)api->abi_version);
    *p = '\0';
    api->log_utf8(line);
    (void)config_reload();
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g.api == NULL) return -1;
    g.api->log_utf8("store: start");
    /* Only queue the health check + refresh: requests need a real timestamp
     * from the first on_tick() call or their timeout would fire at once. */
    if(g.cfg_valid) {
        g.want_health = 1;
        g.want_installed = 1;
        g.service_state = SVC_CHECKING;
    }
    draw_all();
    return 0;
}

/* Optional v7+ callback; the runtime calls it at ~60 Hz while running. */
#define SNACK_TIMEOUT_MS 2600

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)dt_ms;
    if(g.api == NULL) return 0;
    g.now = now_ms;
    int dirty = 0;
    if(g.status[0] != '\0' && now_ms > g.status_at + SNACK_TIMEOUT_MS) {
        g.status[0] = '\0';
        dirty = 1;
    }
    if(net_poll(now_ms)) dirty = 1;
    if(schedule_requests()) dirty = 1;
    qeaf_vf_touch_update(&g_touch, (uint32_t)now_ms);
    if(qeaf_vf_touch_animating(&g_touch)) dirty = 1;
    if(dirty) draw_all();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g.api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;

    if(g.svc_open) {
        if(event->pressed) {
            if(!g.pressed) {
                g.pressed = 1;
                g.start_x = event->x;
                g.start_y = event->y;
            }
            draw_all();
            return;
        }
        if(g.pressed) {
            int tx = event->x - g.start_x;
            int ty = event->y - g.start_y;
            g.pressed = 0;
            if(tx > -24 && tx < 24 && ty > -24 && ty < 24)
                handle_service_tap(g.start_x, g.start_y);
            draw_all();
        }
        return;
    }

    if(event->pressed) {
        if(!g.pressed) {
            g.pressed = 1;
            g.dragging = 0;
            g.drag_mode = DRAG_NONE;
            g.start_x = event->x;
            g.start_y = event->y;
            g.last_x = event->x;
            g.last_y = event->y;
            g.press_zone = press_region(event->x, event->y);
            qeaf_vf_touch_begin(&g_touch, event->x - 60, event->y - 24, 120, 48,
                                24, 0x18E3, (uint32_t)g.now);
        } else {
            int dx = event->x - g.last_x;
            int dy = event->y - g.last_y;
            if(!g.dragging) {
                int tx = event->x - g.start_x;
                int ty = event->y - g.start_y;
                if(tx > 24 || tx < -24 || ty > 24 || ty < -24) {
                    g.dragging = 1;
                    if(g.press_zone == DRAG_STRIP) {
                        int horizontal = tx > ty || tx < -ty;
                        g.drag_mode = horizontal ? DRAG_STRIP : DRAG_LIST;
                    } else if(g.press_zone == DRAG_HERO) {
                        g.drag_mode = (tx > 24 || tx < -24) ? DRAG_HERO
                                                            : DRAG_NONE;
                    } else if(g.press_zone == DRAG_LIST) {
                        g.drag_mode = DRAG_LIST;
                    } else {
                        g.drag_mode = DRAG_NONE;
                    }
                }
            }
            if(g.drag_mode == DRAG_LIST) {
                if(g.detail >= 0) qeaf_md_list_scroll(&g.sheet, -dy);
                else qeaf_md_list_scroll(&g.list, -dy);
            } else if(g.drag_mode == DRAG_STRIP) {
                g.shot_x -= dx;
                int maxx = detail_strip_max(g.detail);
                if(g.shot_x > maxx) g.shot_x = maxx;
                if(g.shot_x < 0) g.shot_x = 0;
            }
            g.last_x = event->x;
            g.last_y = event->y;
        }
        draw_all();
        return;
    }

    if(g.pressed) {
        if(!g.dragging) {
            handle_tap(g.start_x, g.start_y);
        } else if(g.drag_mode == DRAG_HERO) {
            int tx = event->x - g.start_x;
            int count = catalog_count();
            if(tx <= -70 && g.home_page + 1 < count) g.home_page++;
            else if(tx >= 70 && g.home_page > 0) g.home_page--;
        }
        qeaf_vf_touch_end(&g_touch, (uint32_t)g.now);
        g.pressed = 0;
        g.dragging = 0;
        g.drag_mode = DRAG_NONE;
        g.press_zone = DRAG_NONE;
        draw_all();
    }
}

int pause(void *handle)
{
    (void)handle;
    g.pressed = 0;
    g.dragging = 0;
    g.drag_mode = DRAG_NONE;
    if(g.api) g.api->log_utf8("store: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g.api) g.api->log_utf8("store: resume");
    if(config_reload() || g.cfg_valid) {
        if(g.cfg_valid) {
            g.want_health = 1;
            g.want_installed = 1;
        }
    }
    draw_all();
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    net_close_socket();
    g.net_phase = NET_IDLE;
    g.req_kind = REQ_NONE;
    g.req_app = -1;
    if(g.api) g.api->log_utf8("store: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    net_close_socket();
    g.api = NULL;
    g.detail = -1;
    g.pressed = 0;
    g.dragging = 0;
    g.drag_mode = DRAG_NONE;
    g.net_phase = NET_IDLE;
    g.req_kind = REQ_NONE;
    g.req_app = -1;
    g.job_app = -1;
    g.job_state = JOB_NONE;
    g.pending_install = -1;
    g.pending_uninstall = -1;
    g.want_health = 0;
    g.want_catalog = 0;
    g.want_installed = 0;
    g.svc_open = 0;
    g.banner_visible = 0;
}
