/* ESP-SDR - 1840-2790 MHz spectrum analyzer and waterfall for QEAF native ABI v8.
 *
 * A port of dieron/esp-sdr-lilka (GPL-3.0), the Lilka v2 (ESP32-S3) front end
 * for ESPARGOS/esp-sdr. The upstream app tunes the ESP32-S3's own Wi-Fi radio,
 * grabs raw 10-bit I/Q snapshots through an undocumented ADC-dump path, and
 * runs a Welch FFT-1024 spectrum + waterfall with 27 band presets and buttons.
 *
 * A QEAF phone has no such radio path, so src/iqsim.c provides the same
 * sdr_* receiver API and fills each 16380-sample snapshot from a deterministic
 * emitter model in the exact upstream wire format. Everything downstream of
 * sdr_capture() is the upstream algorithm: DC removal, Hann window, 15
 * averaged FFT segments, dBFS normalisation, DC/LO notch, per-column maximum
 * with fftshift, 25th-percentile floor tracking, 65 dB scale with REF offset,
 * peak hold, waterfall ring buffer with 3-frame averaging and an absolute
 * level code per pixel, the black-blue-cyan-green-yellow-red-white palette,
 * Wi-Fi channel markers, axis ticks, preset list, status readouts and the
 * tune/ref/span/gain/peak/pause controls. The 5x7 pixel font is replaced by
 * embedded 4-bit antialiased Roboto (Google Fonts, OFL, Vietnamese charset)
 * and the Lilka buttons become on-screen touch buttons plus tap-to-tune.
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "font_data.h"
#include "iqsim.h"
#include "mathx.h"

/* ---- geometry (720x1560 portrait canvas) --------------------------------- */

#define W 720
#define CANVAS_H 1560
#define APP_H 104
#define STATUS_Y APP_H
#define STATUS_H 150
#define SPEC_Y (STATUS_Y + STATUS_H) /* 254 */
#define SPEC_H 372
#define AXIS_Y (SPEC_Y + SPEC_H) /* 626 */
#define AXIS_H 46
#define WF_Y (AXIS_Y + AXIS_H) /* 672 */
#define CTRL_H 344
#define CTRL_Y (CANVAS_H - CTRL_H) /* 1216 */
#define WF_H (CTRL_Y - WF_Y)       /* 544 rows of waterfall */
#define STRIP_H 24

/* ---- DSP constants (ported from lilka_app.c) ------------------------------ */

#define NFFT 1024
#define RANGE_DB 65.0f  /* vertical span of the spectrum and the colour map */
#define WF_AVG 3        /* frames averaged into one waterfall row */
#define FLOOR_BELOW 10.0f
#define SAMPLES SDR_MAX_SAMPLES
#define TUNE_SETTLE_MS 150u
#define TUNE_EVERY_MS 400u
#define HOLD_REPEAT_MS 130u
#define HOLD_FAST_REPS 12
#define FRAME_MS 35u /* ~28 snapshots per second like upstream */
#define STATS_MS 2000u
#define MSG_MS 1500u
#define NTEXT_MAX 96
#define TEXT_LEN 64
#define TWO_PI_F 6.2831853071795864769f

/* Overlay panel (preset list / about) over the status + spectrum + waterfall. */
#define OV_X 20
#define OV_W 680
#define OV_Y 110
#define OV_H 1074 /* y 110..1184 */
#define PL_HDR_Y 128
#define PL_HINT_Y 170
#define PL_LIST_Y 216
#define PL_LINE_H 70
#define PL_LINES 12
#define PL_BTN_Y (PL_LIST_Y + PL_LINES * PL_LINE_H + 22) /* 1078 */
#define PL_BTN_H 82
#define OV_BTN_W 200

/* ---- palette (RGB565) ----------------------------------------------------- */

#define C_BG QEAF_MD_RGB565(0, 0, 0)
#define C_STATUS QEAF_MD_RGB565(16, 20, 32)
#define C_GRID QEAF_MD_RGB565(28, 36, 44)
#define C_MARKER QEAF_MD_RGB565(40, 40, 70)
#define C_MAJOR QEAF_MD_RGB565(70, 70, 130)
#define C_CENTRE QEAF_MD_RGB565(90, 50, 50)
#define C_FILL QEAF_MD_RGB565(0, 70, 50)
#define C_LINE QEAF_MD_RGB565(90, 255, 140)
#define C_PEAK QEAF_MD_RGB565(255, 190, 0)
#define C_TEXT QEAF_MD_RGB565(230, 230, 230)
#define C_DIM QEAF_MD_RGB565(130, 140, 150)
#define C_WARN QEAF_MD_RGB565(255, 90, 60)
#define C_ACCENT QEAF_MD_RGB565(120, 200, 255)
#define C_CHAN QEAF_MD_RGB565(140, 140, 220)
#define C_MENU QEAF_MD_RGB565(12, 16, 26)
#define C_MENU_SEL QEAF_MD_RGB565(30, 60, 110)
#define C_BAR QEAF_MD_RGB565(12, 16, 26)
#define C_DECK QEAF_MD_RGB565(9, 12, 19)
#define C_BTN QEAF_MD_RGB565(22, 29, 44)
#define C_BTN_BORDER QEAF_MD_RGB565(46, 60, 84)
#define C_BTN_PRESS QEAF_MD_RGB565(30, 58, 100)
#define C_BTN_PRESS_B QEAF_MD_RGB565(96, 156, 226)
#define C_BTN_ON QEAF_MD_RGB565(16, 64, 50)
#define C_BTN_ON_B QEAF_MD_RGB565(70, 180, 120)
#define C_BTN_WARN QEAF_MD_RGB565(62, 34, 26)
#define C_BTN_WARN_B QEAF_MD_RGB565(200, 96, 70)
#define C_OV_BORDER QEAF_MD_RGB565(56, 74, 102)
#define C_OV_BTN QEAF_MD_RGB565(24, 32, 48)
#define C_OV_BTN_DIM QEAF_MD_RGB565(15, 19, 28)
#define C_CHIP QEAF_MD_RGB565(26, 42, 66)
#define C_CHIP_B QEAF_MD_RGB565(62, 100, 146)
#define C_WHITE QEAF_MD_RGB565(255, 255, 255)

/* ---- presets, spans and gains (values from lilka_app.c) ------------------ */

typedef struct {
    unsigned mhz;
    int rate_idx;     /* span: 0 = 80, 1 = 40, 2 = 16 MHz */
    const char *name; /* <= 11 characters: also shown in the status bar */
    const char *note; /* <= 15 characters, shown in the preset list */
} preset_t;

static const preset_t PRESETS[] = {
    {2442, 0, "ISM 2.4 GHZ", "WHOLE BAND"},
    {2412, 1, "WIFI CH 1", ""},
    {2437, 1, "WIFI CH 6", ""},
    {2462, 1, "WIFI CH 11", ""},
    {2472, 1, "WIFI CH 13", "EU, JAPAN"},
    {2484, 1, "WIFI CH 14", "JAPAN, 11B ONLY"},
    {2402, 2, "BLE ADV 37", "ADVERTISING"},
    {2426, 2, "BLE ADV 38", "ADVERTISING"},
    {2480, 2, "BLE ADV 39", "ADVERTISING"},
    {2425, 2, "ZIGBEE 15", "SMART HOME"},
    {2450, 2, "ZIGBEE 20", "SMART HOME"},
    {2475, 2, "ZIGBEE 25", "SMART HOME"},
    {2332, 1, "SIRIUSXM", "SAT RADIO, US"},
    {2492, 2, "GLOBALSTAR", "SAT PHONE DL"},
    {2405, 2, "QO-100 UP", "HAM SAT UPLINK"},
    {1843, 0, "LTE B3 DL", "1800, EU/ASIA"},
    {1890, 1, "DECT", "CORDLESS, EU"},
    {1925, 2, "DECT 6.0", "CORDLESS, US"},
    {1880, 0, "PCS UL", "PHONES TX, US"},
    {1960, 0, "PCS DL", "1900, US"},
    {1950, 0, "LTE B1 UL", "PHONES TX, EU"},
    {2140, 0, "LTE B1 DL", "2100, EU/ASIA"},
    {2160, 0, "AWS DL", "B4/B66, US"},
    {2350, 0, "LTE B40", "TDD, ASIA"},
    {2535, 0, "LTE B7 UL", "PHONES TX, EU"},
    {2600, 0, "5G N41", "TDD, US"},
    {2655, 0, "LTE B7 DL", "2600, EU"},
};
#define PRESET_COUNT ((int)(sizeof(PRESETS) / sizeof(PRESETS[0])))

static const struct {
    unsigned code, msps;
} RATES[] = {{SDR_RATE_80M, 80}, {SDR_RATE_40M, 40}, {SDR_RATE_16M, 16}};
#define RATE_COUNT ((int)(sizeof(RATES) / sizeof(RATES[0])))

static const unsigned GAIN_STEPS[] = {10, 20, 30, 40, 50, 60, 70, 80};
#define GAIN_STEP_COUNT ((int)(sizeof(GAIN_STEPS) / sizeof(GAIN_STEPS[0])))
#define DEFAULT_GAIN_IDX 5 /* 60 */

/* ---- buttons -------------------------------------------------------------- */

enum {
    BTN_TUNE_DN = 0,
    BTN_TUNE_UP,
    BTN_REF_DN,
    BTN_REF_UP,
    BTN_SPAN,
    BTN_GAIN,
    BTN_PEAK,
    BTN_PAUSE,
    BTN_PRESET,
    BTN_ABOUT,
    BTN_COUNT
};
enum { BTN_OV_PREV = BTN_COUNT, BTN_OV_CLOSE, BTN_OV_NEXT };

/* ---- state ---------------------------------------------------------------- */

typedef struct {
    int16_t x, y;
    uint8_t face;
    uint8_t bold;
    uint16_t color;
    char s[TEXT_LEN];
} text_t;

typedef struct {
    const qeaf_app_api_v6 *api;
    int started;
    int dirty;

    /* radio (simulated receiver API) */
    unsigned tuned_mhz, target_mhz;
    int rate_idx;
    int agc;
    int gain_idx;
    uint32_t last_freq_change_ms, last_tune_ms;
    uint32_t tune_dir;
    int tune_reps;
    uint32_t last_repeat_ms;

    /* view */
    int ref_offset_db;
    int peak_hold, paused;
    int preset_idx;
    int overlay; /* 0 none, 1 presets, 2 about */
    int menu_sel, menu_top;
    float floor_db, bottom_db, top_db;
    float col_db[W], col_lin[W], peak_db[W];
    int16_t fill_h[W], line_lo[W], line_hi[W], peak_px[W];
    /* Waterfall: WF_H rows of W absolute level codes, ring buffer. A code c is
     * c/2 - 128 dBFS, so colours follow REF and the floor for the whole
     * history instead of freezing at the scale each row was drawn with. */
    uint8_t wf[WF_H * W];
    int wf_head;
    float wf_acc[W];
    int wf_nacc;
    uint16_t wf_lut[256];
    float snap_gain;
    uint8_t grid_row[SPEC_H];
    uint8_t marker[W]; /* 0 none, 1 minor (Wi-Fi channel), 2 major (1/6/11), 3 centre */
    uint8_t tick[W];   /* axis ticks: 1 minor, 2 labelled */
    uint16_t palette[256];

    /* stats + timing */
    float fps;
    uint32_t capture_us;
    unsigned capture_errors;
    unsigned frames;
    uint32_t now_ms;
    uint32_t last_capture_ms, last_frame_ms, last_stats_ms;
    char msg[40];
    uint32_t msg_until_ms;

    /* touch */
    int press_active;
    int press_btn;
    int chip_x;

    /* text overlay for the current frame */
    text_t text[NTEXT_MAX];
    int ntext;
} app_t;

static app_t g;
static uint16_t g_strip[STRIP_H * W];
static float g_fft[2 * NFFT];
static float g_window[NFFT];
static float g_power[NFFT];
static float g_tw_re[NFFT / 2];
static float g_tw_im[NFFT / 2];

/* ---- small string helpers (no libc) --------------------------------------- */

static void s_copy(char *dst, int cap, const char *src)
{
    int i = 0;
    if(dst == NULL || cap <= 0) return;
    if(src == NULL) {
        dst[0] = '\0';
        return;
    }
    while(i < cap - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static char *p_str(char *p, const char *s)
{
    if(s == NULL) return p;
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *p_int(char *p, int v)
{
    char tmp[16];
    int n = 0;
    unsigned int u;
    if(v < 0) {
        *p++ = '-';
        u = (unsigned int)(-v);
    } else {
        u = (unsigned int)v;
    }
    if(u == 0u) tmp[n++] = '0';
    while(u > 0u) {
        tmp[n++] = (char)('0' + (u % 10u));
        u /= 10u;
    }
    while(n > 0) *p++ = tmp[--n];
    return p;
}

static char *p_fixed1(char *p, float v)
{
    int scaled;
    if(v < 0.0f) {
        *p++ = '-';
        v = -v;
    }
    scaled = mx_roundf(v * 10.0f);
    p = p_int(p, scaled / 10);
    *p++ = '.';
    *p++ = (char)('0' + (scaled % 10));
    return p;
}

static char *p_end(char *p)
{
    *p = '\0';
    return p;
}

static void log_line(const char *msg)
{
    if(g.api != NULL && g.api->log_utf8 != NULL && msg != NULL)
        g.api->log_utf8(msg);
}

static void show_message(const char *m)
{
    s_copy(g.msg, (int)sizeof g.msg, m);
    g.msg_until_ms = g.now_ms + MSG_MS;
    g.dirty = 1;
}

/* ---- text: embedded 4-bit Roboto with Vietnamese diacritics -------------- */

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

static int text_width_str(const char *s, int face, int bold)
{
    int w = 0;
    if(s == NULL) return 0;
    for(const char *p = s; *p != '\0';) {
        int used = 1;
        uint32_t cp = utf8_decode(p, &used);
        w += vq_font_advance(face, bold, cp);
        p += used;
    }
    return w;
}

static void add_str(int x, int y, int face, int bold, uint16_t color, const char *s)
{
    text_t *t;
    if(g.ntext >= NTEXT_MAX || s == NULL) return;
    t = &g.text[g.ntext++];
    t->x = (int16_t)x;
    t->y = (int16_t)y;
    t->face = (uint8_t)face;
    t->bold = (uint8_t)bold;
    t->color = color;
    s_copy(t->s, TEXT_LEN, s);
}

static void add_centered(int cx, int y, int face, int bold, uint16_t color, const char *s)
{
    add_str(cx - text_width_str(s, face, bold) / 2, y, face, bold, color, s);
}

static void add_right(int x_end, int y, int face, int bold, uint16_t color, const char *s)
{
    add_str(x_end - text_width_str(s, face, bold), y, face, bold, color, s);
}

static uint16_t blend565(uint16_t fg, uint16_t bg, int lvl)
{
    int fr = (fg >> 11) & 31, fgn = (fg >> 5) & 63, fb = fg & 31;
    int br = (bg >> 11) & 31, bgn = (bg >> 5) & 63, bb = bg & 31;
    int r = (fr * lvl + br * (15 - lvl) + 7) / 15;
    int g6 = (fgn * lvl + bgn * (15 - lvl) + 7) / 15;
    int b = (fb * lvl + bb * (15 - lvl) + 7) / 15;
    return (uint16_t)((r << 11) | (g6 << 5) | b);
}

static void text_render_row(int y, uint16_t *row)
{
    for(int i = 0; i < g.ntext; i++) {
        const text_t *t = &g.text[i];
        int h = vq_font_height(t->face);
        int gy = y - t->y;
        const char *p;
        int pen;
        if(gy < 0 || gy >= h) continue;
        pen = t->x;
        p = t->s;
        while(*p != '\0') {
            int used = 1;
            uint32_t cp = utf8_decode(p, &used);
            int adv;
            p += used;
            adv = vq_font_advance(t->face, t->bold, cp);
            if(adv <= 0) continue; /* face does not carry this glyph */
            if(pen + adv > 0 && pen < W) {
                const uint8_t *src = vq_font_alpha(t->face, t->bold, cp) + gy * ((adv + 1) / 2);
                for(int col = 0; col < adv; col++) {
                    int x = pen + col;
                    uint8_t byte;
                    int lvl;
                    if(x < 0 || x >= W) continue;
                    byte = src[col >> 1];
                    lvl = (col & 1) != 0 ? (byte >> 4) : (byte & 15);
                    if(lvl != 0) row[x] = blend565(t->color, row[x], lvl);
                }
            }
            pen += adv;
            if(pen >= W) break;
        }
    }
}

/* ---- geometry helpers ----------------------------------------------------- */

static int in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

/* Pixel (dx,dy) inside a w x h rounded rectangle of radius r (pixel centres). */
static int rr_inside(int dx, int dy, int w, int h, int r)
{
    int cx, cy, ax, ay;
    if(dx < 0 || dy < 0 || dx >= w || dy >= h) return 0;
    if(r <= 0) return 1;
    if(r > w / 2) r = w / 2;
    if(r > h / 2) r = h / 2;
    if(dx < r) cx = r;
    else if(dx >= w - r) cx = w - r;
    else return 1;
    if(dy < r) cy = r;
    else if(dy >= h - r) cy = h - r;
    else return 1;
    ax = 2 * dx + 1 - 2 * cx;
    ay = 2 * dy + 1 - 2 * cy;
    return ax * ax + ay * ay <= 4 * r * r;
}

static int tri_up_inside(int dx, int dy, int w, int h)
{
    int half;
    if(dx < 0 || dx >= w || dy < 0 || dy >= h) return 0;
    half = ((dy + 1) * w) / (2 * h);
    return dx >= w / 2 - half && dx <= w / 2 + half;
}

static void draw_button_pixels(uint16_t *row, int y, int bx, int by, int bw, int bh,
                               int radius, uint16_t bg, uint16_t border)
{
    int dy;
    if(y < by || y >= by + bh) return;
    dy = y - by;
    for(int dx = 0; dx < bw; dx++) {
        int x = bx + dx;
        if(x < 0 || x >= W) continue;
        if(!rr_inside(dx, dy, bw, bh, radius)) continue;
        row[x] = rr_inside(dx - 3, dy - 3, bw - 6, bh - 6, radius - 3) ? bg : border;
    }
}

/* ---- control button layout ------------------------------------------------ */

static void ctrl_rect(int id, int *x, int *y, int *w, int *h)
{
    static const int colx[4] = {24, 195, 366, 537};
    const int colw = 159;
    if(id < 4) {
        *x = colx[id];
        *y = CTRL_Y + 12;
        *w = colw;
        *h = 104;
    } else if(id < 8) {
        *x = colx[id - 4];
        *y = CTRL_Y + 126;
        *w = colw;
        *h = 104;
    } else if(id == BTN_PRESET) {
        *x = 24;
        *y = CTRL_Y + 240;
        *w = 330;
        *h = 94;
    } else {
        *x = 366;
        *y = CTRL_Y + 240;
        *w = 330;
        *h = 94;
    }
}

static void ov_btn_rect(int id, int *x, int *y, int *w, int *h)
{
    *y = PL_BTN_Y;
    *w = OV_BTN_W;
    *h = PL_BTN_H;
    if(id == BTN_OV_PREV) *x = 48;
    else if(id == BTN_OV_CLOSE) *x = 260;
    else *x = 472;
}

static void button_colors(int id, uint16_t *bg, uint16_t *border)
{
    if(g.press_active && g.press_btn == id) {
        *bg = C_BTN_PRESS;
        *border = C_BTN_PRESS_B;
        return;
    }
    if(id >= BTN_COUNT) {
        int enabled = 1;
        if(id == BTN_OV_PREV) enabled = g.menu_top > 0;
        if(id == BTN_OV_NEXT) enabled = g.menu_top + PL_LINES < PRESET_COUNT;
        if(!enabled) {
            *bg = C_OV_BTN_DIM;
            *border = C_GRID;
        } else {
            *bg = C_OV_BTN;
            *border = C_BTN_BORDER;
        }
        return;
    }
    if(id == BTN_PAUSE && g.paused) {
        *bg = C_BTN_WARN;
        *border = C_BTN_WARN_B;
    } else if(id == BTN_PEAK && g.peak_hold) {
        *bg = C_BTN_ON;
        *border = C_BTN_ON_B;
    } else {
        *bg = C_BTN;
        *border = C_BTN_BORDER;
    }
}

/* ---- DSP (ported from lilka_app.c, libm replaced by mathx.c) -------------- */

static void build_palette(void)
{
    /* black -> blue -> cyan -> green -> yellow -> red -> white */
    static const uint8_t stops[][3] = {{0, 0, 0},     {0, 0, 140},   {0, 150, 220}, {0, 220, 80},
                                       {250, 230, 0}, {255, 60, 0},  {255, 255, 255}};
    const int nstops = (int)(sizeof(stops) / sizeof(stops[0]));
    for(int i = 0; i < 256; i++) {
        float f = (float)i / 255.0f * (float)(nstops - 1);
        int k = (int)f;
        float t;
        int r, gr, b;
        if(k >= nstops - 1) k = nstops - 2;
        t = f - (float)k;
        r = (int)((float)stops[k][0] + (float)(stops[k + 1][0] - stops[k][0]) * t);
        gr = (int)((float)stops[k][1] + (float)(stops[k + 1][1] - stops[k][1]) * t);
        b = (int)((float)stops[k][2] + (float)(stops[k + 1][2] - stops[k][2]) * t);
        g.palette[i] = QEAF_MD_RGB565(r, gr, b);
    }
}

static void fft_init(void)
{
    for(int i = 0; i < NFFT; i++) {
        float s, c;
        mx_sincos(2.0 * 3.14159265358979323846 * (double)i / (double)NFFT, &s, &c);
        g_window[i] = 0.5f - 0.5f * c;
    }
    for(int k = 0; k < NFFT / 2; k++) {
        float s, c;
        mx_sincos(-2.0 * 3.14159265358979323846 * (double)k / (double)NFFT, &s, &c);
        g_tw_re[k] = c;
        g_tw_im[k] = s;
    }
}

/* In-place radix-2 complex FFT, natural order out (dsps_fft2r + bit_rev). */
static void fft_run(float *b)
{
    int j = 0;
    for(int i = 1; i < NFFT; i++) {
        int bit = NFFT >> 1;
        int ti;
        float tr;
        for(; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if(i < j) {
            ti = 2 * i;
            tr = b[ti];
            b[ti] = b[2 * j];
            b[2 * j] = tr;
            tr = b[ti + 1];
            b[ti + 1] = b[2 * j + 1];
            b[2 * j + 1] = tr;
        }
    }
    for(int len = 2; len <= NFFT; len <<= 1) {
        int half = len >> 1;
        int step = NFFT / len;
        for(int i = 0; i < NFFT; i += len) {
            for(int k = 0; k < half; k++) {
                float wr = g_tw_re[k * step];
                float wi = g_tw_im[k * step];
                int a = 2 * (i + k);
                int c = 2 * (i + k + half);
                float xr = b[c] * wr - b[c + 1] * wi;
                float xi = b[c] * wi + b[c + 1] * wr;
                b[c] = b[a] - xr;
                b[c + 1] = b[a + 1] - xi;
                b[a] += xr;
                b[a + 1] += xi;
            }
        }
    }
}

static int sext10(uint32_t v)
{
    return (int)((v & 0x3ffu) ^ 0x200u) - 0x200;
}

static void sort_floats(float *a, int n)
{
    for(int i = 1; i < n; i++) {
        float v = a[i];
        int j = i - 1;
        while(j >= 0 && a[j] > v) {
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = v;
    }
}

/* Welch-average the snapshot into g_power[] (natural FFT order, DC at 0). */
static void spectrum_from_samples(const uint32_t *s, unsigned n)
{
    float mi = 0.0f, mq = 0.0f;
    unsigned gsum = 0;
    unsigned segs;
    float edge, norm;
    int c;
    for(unsigned j = 0; j < n; j++) {
        mi += (float)sext10(s[j]);
        mq -= (float)sext10(s[j] >> 10); /* the dump stores -Q */
        gsum += (s[j] >> 20) & 0x7fu;    /* receiver gain index for this sample */
    }
    g.snap_gain = (float)gsum / (float)n;
    mi /= (float)n;
    mq /= (float)n;
    for(int k = 0; k < NFFT; k++) g_power[k] = 0.0f;
    segs = n / NFFT;
    for(unsigned seg = 0; seg < segs; seg++) {
        const uint32_t *p = s + seg * NFFT;
        for(int k = 0; k < NFFT; k++) {
            g_fft[2 * k] = ((float)sext10(p[k]) - mi) * g_window[k];
            g_fft[2 * k + 1] = (-(float)sext10(p[k] >> 10) - mq) * g_window[k];
        }
        fft_run(g_fft);
        for(int k = 0; k < NFFT; k++)
            g_power[k] += g_fft[2 * k] * g_fft[2 * k] + g_fft[2 * k + 1] * g_fft[2 * k + 1];
    }
    /* The residual DC/LO-leakage spike would dominate the scale: notch it. */
    edge = 0.5f * (g_power[3] + g_power[NFFT - 3]);
    g_power[0] = g_power[1] = g_power[2] = g_power[NFFT - 1] = g_power[NFFT - 2] = edge;

    /* dBFS: 10-bit full scale is 512, window coherent gain sum(w) = NFFT/2. */
    norm = (float)segs * 512.0f * 512.0f * (NFFT / 2.0f) * (NFFT / 2.0f);
    for(c = 0; c < W; c++) {
        int b0 = c * NFFT / W, b1 = (c + 1) * NFFT / W;
        float m = 0.0f;
        float lin;
        for(int b = b0; b < b1; b++) {
            float v = g_power[(b + NFFT / 2) % NFFT]; /* fftshift */
            if(v > m) m = v;
        }
        lin = m / norm;
        g.col_lin[c] = lin;
        g.col_db[c] = 10.0f * mx_log10f(lin + 1e-12f);
    }
}

static void update_scale(void)
{
    float sorted[W];
    float floor_now;
    int r;
    memcpy(sorted, g.col_db, sizeof(sorted));
    sort_floats(sorted, W);
    floor_now = sorted[W / 4];
    if(g.floor_db < -500.0f)
        g.floor_db = floor_now;
    else
        g.floor_db += 0.08f * (floor_now - g.floor_db);
    g.bottom_db = g.floor_db - FLOOR_BELOW + (float)g.ref_offset_db;
    g.top_db = g.bottom_db + RANGE_DB;
    for(r = 0; r < SPEC_H; r++) g.grid_row[r] = 0;
    for(float db = mx_ceilf(g.bottom_db / 10.0f) * 10.0f; db < g.top_db; db += 10.0f) {
        r = SPEC_H - 1 - (int)((db - g.bottom_db) / RANGE_DB * (float)SPEC_H);
        if(r >= 0 && r < SPEC_H) g.grid_row[r] = 1;
    }
}

static int db_to_px(float db)
{
    int h = (int)((db - g.bottom_db) / RANGE_DB * (float)SPEC_H);
    return h < 0 ? 0 : h > SPEC_H ? SPEC_H : h;
}

static void refresh_traces(void)
{
    for(int x = 0; x < W; x++) {
        if(g.peak_hold && g.col_db[x] > g.peak_db[x]) g.peak_db[x] = g.col_db[x];
        g.fill_h[x] = (int16_t)db_to_px(g.col_db[x]);
        g.peak_px[x] = g.peak_hold ? (int16_t)db_to_px(g.peak_db[x]) : (int16_t)-1;
    }
    for(int x = 0; x < W; x++) {
        int a = g.fill_h[x], b = x > 0 ? g.fill_h[x - 1] : a;
        g.line_lo[x] = (int16_t)((a < b ? a : b) - 1);
        g.line_hi[x] = (int16_t)(a > b ? a : b);
    }
}

static void update_traces(void)
{
    refresh_traces();
    /* Waterfall: one snapshot is only 0.2-1 ms of air time, so a single
     * frame per row flickers with every packet. Average a few. */
    for(int x = 0; x < W; x++) g.wf_acc[x] += g.col_lin[x];
    if(++g.wf_nacc < WF_AVG) return;
    g.wf_head = (g.wf_head + 1) % WF_H;
    {
        uint8_t *row = g.wf + g.wf_head * W;
        for(int x = 0; x < W; x++) {
            float db = 10.0f * mx_log10f(g.wf_acc[x] / (float)g.wf_nacc + 1e-13f);
            float c = (db + 128.0f) * 2.0f;
            row[x] = c < 1.0f ? 1 : c > 255.0f ? 255 : (uint8_t)c; /* 0 = no data */
            g.wf_acc[x] = 0.0f;
        }
    }
    g.wf_nacc = 0;
}

/* Forget the waterfall after a retune, span change or gain change. */
static void wf_clear(void)
{
    memset(g.wf, 0, sizeof(g.wf));
    memset(g.wf_acc, 0, sizeof(g.wf_acc));
    g.wf_nacc = 0;
}

/* ---- frequency layout ----------------------------------------------------- */

static unsigned span_mhz(void)
{
    return RATES[g.rate_idx].msps;
}

/* Screen column of an RF frequency, or -1 if off screen. */
static int freq_to_x(float mhz)
{
    float x = (mhz - (float)g.tuned_mhz) / (float)span_mhz() * (float)W + (float)W / 2.0f;
    return (x < 0.0f || x >= (float)W) ? -1 : (int)x;
}

static void build_markers(void)
{
    unsigned span = span_mhz();
    unsigned step = span / 4u; /* 20, 10 or 4 MHz between labels */
    unsigned minor = step / 2u;
    float lo;
    memset(g.marker, 0, sizeof(g.marker));
    memset(g.tick, 0, sizeof(g.tick));
    for(int ch = 1; ch <= 13; ch++) {
        int x = freq_to_x(2407.0f + 5.0f * (float)ch);
        if(x >= 0) g.marker[x] = (ch == 1 || ch == 6 || ch == 11) ? 2 : 1;
    }
    g.marker[W / 2] = 3;
    lo = (float)g.tuned_mhz - (float)span / 2.0f;
    for(unsigned f = ((unsigned)lo / minor + 1u) * minor; f < (unsigned)(lo + (float)span);
        f += minor) {
        int x = freq_to_x((float)f);
        if(x >= 0) g.tick[x] = (f % step == 0u) ? 2 : 1;
    }
}

static void build_wf_lut(void)
{
    g.wf_lut[0] = C_BG;
    for(int c = 1; c < 256; c++) {
        float db = (float)c * 0.5f - 128.0f;
        float f = (db - g.bottom_db) / RANGE_DB * 255.0f;
        g.wf_lut[c] = g.palette[f < 0.0f ? 0 : f > 255.0f ? 255 : (int)f];
    }
}

/* ---- rendering ------------------------------------------------------------ */

static void overlay_row(int y, uint16_t *row);
static void build_text(void);

static void render_row(int y, uint16_t *row)
{
    if(y < APP_H) {
        uint16_t bg = y >= APP_H - 2 ? C_GRID : C_BAR;
        for(int x = 0; x < W; x++) row[x] = bg;
        if(y < APP_H - 2) {
            /* Mini spectrum logo: four coloured bars, baseline y = 74. */
            static const int barx[4] = {24, 34, 44, 54};
            static const int barh[4] = {20, 36, 50, 28};
            static const uint16_t barc[4] = {C_LINE, C_PEAK, C_ACCENT, C_CHAN};
            for(int b = 0; b < 4; b++) {
                int top = 74 - barh[b];
                if(y >= top && y < 74) {
                    for(int dx = 0; dx < 6; dx++) row[barx[b] + dx] = barc[b];
                }
            }
            /* "MÔ PHỎNG I/Q" chip on the right. */
            {
                int x0 = g.chip_x;
                int cw = 696 - x0;
                if(cw > 0 && y >= 32 && y < 72 && x0 >= 0) {
                    int dy = y - 32;
                    for(int dx = 0; dx < cw; dx++) {
                        if(!rr_inside(dx, dy, cw, 40, 20)) continue;
                        row[x0 + dx] = rr_inside(dx - 2, dy - 2, cw - 4, 36, 18) ? C_CHIP : C_CHIP_B;
                    }
                }
            }
        }
    } else if(y < SPEC_Y) {
        uint16_t bg = y == SPEC_Y - 1 ? C_GRID : C_STATUS;
        for(int x = 0; x < W; x++) row[x] = bg;
    } else if(y < AXIS_Y) {
        int r = y - SPEC_Y; /* 0 = top */
        int h = SPEC_H - r; /* pixel height above the bottom, 1..SPEC_H */
        int grid = g.grid_row[r];
        for(int x = 0; x < W; x++) {
            uint16_t c = C_BG;
            uint8_t m = g.marker[x];
            if(m == 3 && (r & 2)) c = C_CENTRE;
            else if(m == 2) c = C_MAJOR;
            else if(m == 1 && (r & 1)) c = C_MARKER;
            else if(grid) c = C_GRID;
            if(h <= g.fill_h[x]) c = C_FILL;
            if(h > g.line_lo[x] && h <= g.line_hi[x]) c = C_LINE;
            if(h == g.peak_px[x] || h == g.peak_px[x] + 1) c = C_PEAK;
            row[x] = c;
        }
    } else if(y < WF_Y) {
        int r = y - AXIS_Y;
        for(int x = 0; x < W; x++) {
            uint8_t t = g.tick[x];
            row[x] = ((t == 2 && r < 8) || (t == 1 && r < 4)) ? C_DIM : C_BG;
        }
    } else if(y < CTRL_Y) {
        int r = y - WF_Y; /* 0 = newest (top) */
        const uint8_t *src = g.wf + ((g.wf_head - r + WF_H) % WF_H) * W;
        for(int x = 0; x < W; x++) row[x] = g.wf_lut[src[x]];
    } else {
        uint16_t bg = y < CTRL_Y + 2 ? C_GRID : C_DECK;
        for(int x = 0; x < W; x++) row[x] = bg;
        if(y >= CTRL_Y + 2) {
            for(int id = 0; id < BTN_COUNT; id++) {
                int bx, by, bw, bh;
                uint16_t bbg, bborder;
                ctrl_rect(id, &bx, &by, &bw, &bh);
                if(y < by || y >= by + bh) continue;
                button_colors(id, &bbg, &bborder);
                draw_button_pixels(row, y, bx, by, bw, bh, 18, bbg, bborder);
            }
        }
    }
    if(g.overlay != 0) overlay_row(y, row);
    text_render_row(y, row);
}

static void overlay_row(int y, uint16_t *row)
{
    int dy = y - OV_Y;
    if(dy >= 0 && dy < OV_H) {
        for(int dx = 0; dx < OV_W; dx++) {
            if(!rr_inside(dx, dy, OV_W, OV_H, 26)) continue;
            row[OV_X + dx] = rr_inside(dx - 3, dy - 3, OV_W - 6, OV_H - 6, 23) ? C_MENU : C_OV_BORDER;
        }
    }
    if(g.overlay == 1 && dy >= 0 && dy < OV_H) {
        int ly = y - PL_LIST_Y;
        if(ly >= 0 && ly < PL_LINES * PL_LINE_H) {
            int idx = ly / PL_LINE_H;
            int band = ly - idx * PL_LINE_H;
            int sel = g.menu_top + idx;
            if(sel >= 0 && sel < PRESET_COUNT) {
                if(sel == g.menu_sel) {
                    for(int dx = 18; dx < OV_W - 18; dx++) row[OV_X + dx] = C_MENU_SEL;
                } else if(band == PL_LINE_H - 1) {
                    for(int dx = 18; dx < OV_W - 18; dx++) row[OV_X + dx] = C_GRID;
                }
            }
        }
        /* Scroll hints: up arrow above the list, down arrow below it. */
        if(g.menu_top > 0) {
            int ty = y - (PL_LIST_Y + 4);
            if(ty >= 0 && ty < 12) {
                for(int t = 0; t < 22; t++)
                    if(tri_up_inside(t, ty, 22, 12)) row[662 + t] = C_ACCENT;
            }
        }
        if(g.menu_top + PL_LINES < PRESET_COUNT) {
            int top = PL_LIST_Y + PL_LINES * PL_LINE_H - 18;
            int ty = y - top;
            if(ty >= 0 && ty < 12) {
                for(int t = 0; t < 22; t++)
                    if(tri_up_inside(t, 11 - ty, 22, 12)) row[662 + t] = C_ACCENT;
            }
        }
    }
    for(int id = BTN_OV_PREV; id <= BTN_OV_NEXT; id++) {
        int bx, by, bw, bh;
        uint16_t bbg, bborder;
        if(g.overlay == 2 && id != BTN_OV_CLOSE) continue;
        ov_btn_rect(id, &bx, &by, &bw, &bh);
        button_colors(id, &bbg, &bborder);
        draw_button_pixels(row, y, bx, by, bw, bh, 18, bbg, bborder);
    }
}

/* ---- text for the current frame ------------------------------------------- */

static void add_appbar_text(void)
{
    int tw = text_width_str("ESP-SDR", VQ_FONT_FACE_TITLE, 1);
    add_str(76, 14, VQ_FONT_FACE_TITLE, 1, C_LINE, "ESP-SDR");
    add_str(76 + tw + 14, 24, VQ_FONT_FACE_CAPTION, 0, C_DIM, "PHỔ & WATERFALL 1.84–2.79 GHZ");
    g.chip_x = 696 - text_width_str("MÔ PHỎNG I/Q", VQ_FONT_FACE_CAPTION, 1) - 32;
    add_str(g.chip_x + 16, 41, VQ_FONT_FACE_CAPTION, 1, C_PEAK, "MÔ PHỎNG I/Q");
}

static void add_status_text(void)
{
    char b[48];
    char *p;
    int fw;
    int rx = 360;

    p = p_int(b, (int)g.target_mhz);
    p_end(p);
    fw = text_width_str(b, VQ_FONT_FACE_DISPLAY, 1);
    add_str(28, 108, VQ_FONT_FACE_DISPLAY, 1, g.target_mhz != g.tuned_mhz ? C_PEAK : C_TEXT, b);
    add_str(28 + fw + 8, 139, VQ_FONT_FACE_BODY, 0, C_DIM, "MHz");
    if(g.target_mhz == PRESETS[g.preset_idx].mhz && g.rate_idx == PRESETS[g.preset_idx].rate_idx &&
       g.tuned_mhz == g.target_mhz)
        add_str(28, 182, VQ_FONT_FACE_CAPTION, 1, C_ACCENT, PRESETS[g.preset_idx].name);
    else
        add_str(28, 182, VQ_FONT_FACE_CAPTION, 1, C_DIM, "TẦN SỐ TỰ CHỌN");

    p = b;
    p = p_str(p, "SPAN ");
    p = p_int(p, (int)span_mhz());
    p = p_str(p, "M");
    p_end(p);
    add_str(rx, 112, VQ_FONT_FACE_BODY, 0, C_TEXT, b);

    p = b;
    p = p_str(p, "GAIN ");
    if(g.agc) p = p_str(p, "AGC");
    else p = p_int(p, (int)GAIN_STEPS[g.gain_idx]);
    p_end(p);
    add_str(rx, 146, VQ_FONT_FACE_BODY, 0, C_ACCENT, b);

    p = b;
    p = p_str(p, "REF ");
    p = p_int(p, mx_roundf(g.top_db));
    p_end(p);
    add_str(536, 112, VQ_FONT_FACE_BODY, 0, C_TEXT, b);

    p = b;
    p = p_int(p, mx_roundf(g.fps));
    p = p_str(p, " FPS");
    p_end(p);
    add_right(696, 114, VQ_FONT_FACE_CAPTION, 0, C_DIM, b);

    if(g.paused) add_str(rx, 180, VQ_FONT_FACE_BODY, 1, C_WARN, "ĐANG DỪNG");
    else if(g.peak_hold) add_str(rx, 180, VQ_FONT_FACE_BODY, 1, C_PEAK, "GIỮ ĐỈNH");
    if(g.msg_until_ms > g.now_ms) add_right(696, 184, VQ_FONT_FACE_CAPTION, 1, C_PEAK, g.msg);
}

static void add_pane_text(void)
{
    char b[32];
    char *p;
    static const int major[3] = {1, 6, 11};
    unsigned span, step;
    float lo;

    /* Wi-Fi channel numbers along the top of the spectrum. */
    for(int i = 0; i < 3; i++) {
        int x = freq_to_x(2407.0f + 5.0f * (float)major[i]);
        if(x < 0) continue;
        p = p_int(b, major[i]);
        p_end(p);
        add_str(x + 6, SPEC_Y + 4, VQ_FONT_FACE_CAPTION, 1, C_CHAN, b);
    }
    /* dB grid labels on the right edge of the spectrum. */
    for(float db = mx_ceilf(g.bottom_db / 10.0f) * 10.0f; db < g.top_db; db += 10.0f) {
        int r = SPEC_H - 1 - (int)((db - g.bottom_db) / RANGE_DB * (float)SPEC_H);
        int ty;
        if(r < 0 || r >= SPEC_H) continue;
        ty = SPEC_Y + r - 11;
        if(ty < SPEC_Y + 2 || ty + 22 > SPEC_Y + SPEC_H - 2) continue;
        p = p_int(b, mx_roundf(db));
        p_end(p);
        add_right(696, ty, VQ_FONT_FACE_CAPTION, 0, C_DIM, b);
    }
    if(g.capture_errors != 0u) {
        p = b;
        p = p_str(p, "LỖI CAPTURE ");
        p = p_int(p, (int)g.capture_errors);
        p_end(p);
        add_str(16, SPEC_Y + 46, VQ_FONT_FACE_CAPTION, 1, C_WARN, b);
    }
    /* Frequency labels under the axis. */
    span = span_mhz();
    step = span / 4u;
    lo = (float)g.tuned_mhz - (float)span / 2.0f;
    for(unsigned f = ((unsigned)lo / step + 1u) * step; f < (unsigned)(lo + (float)span);
        f += step) {
        int x = freq_to_x((float)f);
        int w;
        if(x < 0) continue;
        p = p_int(b, (int)f);
        p_end(p);
        w = text_width_str(b, VQ_FONT_FACE_BODY, 0);
        if(x - w / 2 < 0 || x + w / 2 >= W) continue;
        add_str(x - w / 2, AXIS_Y + 10, VQ_FONT_FACE_BODY, 0, C_DIM, b);
    }
}

static void add_control_text(void)
{
    for(int id = 0; id < BTN_COUNT; id++) {
        int bx, by, bw, bh;
        const char *cap = "";
        char val[24];
        char *p = val;
        uint16_t cc = C_DIM, vc = C_TEXT;
        int cy;
        ctrl_rect(id, &bx, &by, &bw, &bh);
        switch(id) {
        case BTN_TUNE_DN: cap = "TẦN SỐ"; p = p_str(p, "-1 MHz"); break;
        case BTN_TUNE_UP: cap = "TẦN SỐ"; p = p_str(p, "+1 MHz"); break;
        case BTN_REF_DN: cap = "THAM CHIẾU"; p = p_str(p, "-5 dB"); break;
        case BTN_REF_UP: cap = "THAM CHIẾU"; p = p_str(p, "+5 dB"); break;
        case BTN_SPAN:
            cap = "BĂNG THÔNG";
            p = p_int(p, (int)span_mhz());
            p = p_str(p, " MHz");
            break;
        case BTN_GAIN:
            cap = "KHUẾCH ĐẠI";
            if(g.agc) p = p_str(p, "AGC");
            else p = p_int(p, (int)GAIN_STEPS[g.gain_idx]);
            break;
        case BTN_PEAK: cap = "GIỮ ĐỈNH"; p = p_str(p, g.peak_hold ? "BẬT" : "TẮT"); break;
        case BTN_PAUSE: cap = "TẠM DỪNG"; p = p_str(p, g.paused ? "ĐANG DỪNG" : "CHẠY"); break;
        case BTN_PRESET: cap = "DANH SÁCH PRESET"; p = p_str(p, "27 BĂNG TẦN"); break;
        default: cap = "TRỢ GIÚP"; p = p_str(p, "GIỚI THIỆU"); break;
        }
        p_end(p);
        if(g.press_active && g.press_btn == id) {
            cc = C_ACCENT;
            vc = C_WHITE;
        } else if(id == BTN_PAUSE && g.paused) {
            cc = C_WARN;
            vc = C_WARN;
        } else if(id == BTN_PEAK && g.peak_hold) {
            cc = C_LINE;
            vc = C_LINE;
        }
        cy = by + (bh - 57) / 2;
        add_centered(bx + bw / 2, cy, VQ_FONT_FACE_CAPTION, 0, cc, cap);
        add_centered(bx + bw / 2, cy + 26, VQ_FONT_FACE_BODY, 1, vc, val);
    }
}

static void add_preset_overlay_text(void)
{
    char b[48];
    char *p;
    int ty;
    p = b;
    p = p_str(p, "PRESET ");
    p = p_int(p, g.menu_sel + 1);
    p = p_str(p, "/");
    p = p_int(p, PRESET_COUNT);
    p_end(p);
    add_str(48, PL_HDR_Y, VQ_FONT_FACE_TITLE, 1, C_ACCENT, b);
    add_right(672, PL_HDR_Y + 8, VQ_FONT_FACE_CAPTION, 0, C_DIM, "CHẠM MỤC ĐỂ DÒ TẦN SỐ");
    add_str(48, PL_HINT_Y, VQ_FONT_FACE_CAPTION, 0, C_DIM,
            "WIFI · BLE · ZIGBEE · DECT · LTE · 5G");

    for(int i = 0; i < PL_LINES && g.menu_top + i < PRESET_COUNT; i++) {
        int idx = g.menu_top + i;
        const preset_t *pr = &PRESETS[idx];
        int sel = idx == g.menu_sel;
        int ry = PL_LIST_Y + i * PL_LINE_H;
        ty = ry + 20;
        add_str(48, ty, VQ_FONT_FACE_BODY, sel ? 1 : 0, sel ? C_ACCENT : C_TEXT, pr->name);
        p = b;
        p = p_int(p, (int)pr->mhz);
        p = p_str(p, " MHz");
        p_end(p);
        add_str(262, ty, VQ_FONT_FACE_BODY, sel ? 1 : 0, sel ? C_WHITE : C_DIM, b);
        p = b;
        p = p_int(p, (int)RATES[pr->rate_idx].msps);
        p = p_str(p, " MHz");
        p_end(p);
        add_str(418, ty, VQ_FONT_FACE_BODY, 0, C_DIM, b);
        if(pr->note[0] != '\0')
            add_str(512, ty + 3, VQ_FONT_FACE_CAPTION, 0, sel ? C_CHAN : C_DIM, pr->note);
    }
    add_centered(48 + OV_BTN_W / 2, PL_BTN_Y + 26, VQ_FONT_FACE_BODY, 1,
                 g.menu_top > 0 ? C_TEXT : C_DIM, "TRANG TRƯỚC");
    add_centered(260 + OV_BTN_W / 2, PL_BTN_Y + 26, VQ_FONT_FACE_BODY, 1, C_TEXT, "ĐÓNG");
    add_centered(472 + OV_BTN_W / 2, PL_BTN_Y + 26, VQ_FONT_FACE_BODY, 1,
                 g.menu_top + PL_LINES < PRESET_COUNT ? C_TEXT : C_DIM, "TRANG SAU");
}

static void add_about_overlay_text(void)
{
    static const char *const LINES[] = {
        "Port từ dieron/esp-sdr-lilka (Lilka v2, ESP32-S3).",
        "Phân tích phổ 1840–2790 MHz, FFT 1024 Hann,",
        "Welch 15 đoạn, thang 65 dB, giữ đỉnh, waterfall.",
        "",
        "NGUỒN DỮ LIỆU: MÔ PHỎNG I/Q",
        "Thiết bị này không có đường ghi ADC của radio",
        "Wi-Fi ESP32-S3 (ESPARGOS/esp-sdr), nên mỗi khung",
        "là một snapshot I/Q 10-bit tổng hợp tất định",
        "(16 380 mẫu) đưa qua đúng chuỗi DSP đã chuyển.",
        "Đây là mô hình tín hiệu, không phải thu sóng thật.",
        "",
        "ĐIỀU KHIỂN",
        "Chạm vào phổ hoặc trục tần số để dò tần số",
        "Giữ -1/+1 MHz để lặp, sau 12 bước nhảy 5 MHz",
        "REF ± đổi mức tham chiếu 5 dB",
        "SPAN 80/40/16 MHz · GAIN 60-80-AGC-10..60",
        "PRESET: 27 băng Wi-Fi, BLE, Zigbee, DECT, LTE",
        "Đỉnh DC giữa phổ được notched: dò lệch 1 MHz",
    };
    const int count = (int)(sizeof(LINES) / sizeof(LINES[0]));
    add_str(48, PL_HDR_Y, VQ_FONT_FACE_TITLE, 1, C_ACCENT, "ESP-SDR");
    add_right(672, PL_HDR_Y + 8, VQ_FONT_FACE_CAPTION, 0, C_DIM, "BẢN CHUYỂN VQEAF · GPL-3.0");
    for(int i = 0; i < count; i++) {
        const char *s = LINES[i];
        int y = PL_HINT_Y + 18 + i * 42;
        if(s[0] == '\0') continue;
        if(i == 4 || i == 11)
            add_str(48, y, VQ_FONT_FACE_BODY, 1, C_ACCENT, s);
        else if(i == 9)
            add_str(48, y, VQ_FONT_FACE_BODY, 0, C_PEAK, s);
        else
            add_str(48, y, VQ_FONT_FACE_BODY, 0, C_TEXT, s);
    }
    add_centered(260 + OV_BTN_W / 2, PL_BTN_Y + 26, VQ_FONT_FACE_BODY, 1, C_TEXT, "ĐÓNG");
}

static void build_text(void)
{
    g.ntext = 0;
    add_appbar_text();
    add_control_text();
    if(g.overlay == 1) {
        add_preset_overlay_text();
        return;
    }
    if(g.overlay == 2) {
        add_about_overlay_text();
        return;
    }
    add_status_text();
    add_pane_text();
}

static void draw(void)
{
    if(g.api == NULL || g.api->blit_pixels == NULL) return;
    build_text();
    build_wf_lut();
    for(int y0 = 0; y0 < CANVAS_H; y0 += STRIP_H) {
        int h = CANVAS_H - y0;
        if(h > STRIP_H) h = STRIP_H;
        for(int r = 0; r < h; r++) render_row(y0 + r, g_strip + r * W);
        (void)g.api->blit_pixels(0, y0, W, h, W, g_strip);
    }
}

/* ---- control (ported from lilka_app.c) ------------------------------------ */

static void log_tuned(void)
{
    char b[64];
    char *p = b;
    p = p_str(p, "esp-sdr: tuned ");
    p = p_int(p, (int)g.tuned_mhz);
    p = p_str(p, " MHz span ");
    p = p_int(p, (int)span_mhz());
    p_end(p);
    log_line(b);
}

static void log_gain(void)
{
    char b[48];
    char *p = b;
    if(g.agc) {
        p = p_str(p, "esp-sdr: gain agc");
    } else {
        p = p_str(p, "esp-sdr: gain manual ");
        p = p_int(p, (int)GAIN_STEPS[g.gain_idx]);
    }
    p_end(p);
    log_line(b);
}

static void apply_gain(void)
{
    unsigned code = GAIN_STEPS[g.gain_idx];
    if(!g.agc && code > sdr_gain_max()) code = sdr_gain_max();
    if(!sdr_gain_set(g.agc == 0, code)) show_message("LỖI GAIN");
    log_gain();
}

static void set_target(int mhz)
{
    if(mhz < (int)SDR_TUNE_MIN_MHZ) mhz = (int)SDR_TUNE_MIN_MHZ;
    if(mhz > (int)SDR_TUNE_MAX_MHZ) mhz = (int)SDR_TUNE_MAX_MHZ;
    if((unsigned)mhz != g.target_mhz) {
        g.target_mhz = (unsigned)mhz;
        g.last_freq_change_ms = g.now_ms;
        g.dirty = 1;
    }
}

static void retune_if_due(int holding)
{
    uint32_t t = g.now_ms;
    if(g.target_mhz == g.tuned_mhz) return;
    if(t - g.last_freq_change_ms < TUNE_SETTLE_MS &&
       !(holding && t - g.last_tune_ms >= TUNE_EVERY_MS))
        return;
    if(!sdr_tune(g.target_mhz)) {
        show_message("NGOÀI DẢI TẦN");
        g.target_mhz = g.tuned_mhz;
        return;
    }
    g.tuned_mhz = g.target_mhz;
    g.last_tune_ms = t;
    for(int x = 0; x < W; x++) g.peak_db[x] = -200.0f;
    build_markers();
    wf_clear();
    log_tuned();
    g.dirty = 1;
}

static void menu_move(int delta)
{
    int s = g.menu_sel + delta;
    if(s < 0) s = delta < -1 ? 0 : PRESET_COUNT - 1; /* single steps wrap, pages stop */
    if(s >= PRESET_COUNT) s = delta > 1 ? PRESET_COUNT - 1 : 0;
    g.menu_sel = s;
    if(s < g.menu_top) g.menu_top = s;
    if(s >= g.menu_top + PL_LINES) g.menu_top = s - PL_LINES + 1;
    if(g.menu_top < 0) g.menu_top = 0;
    if(g.menu_top > PRESET_COUNT - PL_LINES) g.menu_top = PRESET_COUNT - PL_LINES;
}

/* List paging: 12 rows per page (page 3 holds presets 25..27). */
static void menu_page(int dir)
{
    int page = g.menu_top / PL_LINES + dir;
    int top;
    if(page < 0) page = 0;
    top = page * PL_LINES;
    if(top >= PRESET_COUNT) top = ((PRESET_COUNT - 1) / PL_LINES) * PL_LINES;
    g.menu_top = top;
    g.menu_sel = top;
}

static void apply_preset(int idx)
{
    const preset_t *pr = &PRESETS[idx];
    char b[96];
    char *p;
    g.preset_idx = idx;
    if(pr->rate_idx != g.rate_idx) {
        g.rate_idx = pr->rate_idx;
        for(int x = 0; x < W; x++) g.peak_db[x] = -200.0f;
        build_markers();
        wf_clear();
    }
    set_target((int)pr->mhz);
    g.last_freq_change_ms = 0u; /* tune now */
    show_message(pr->name);
    p = b;
    p = p_str(p, "esp-sdr: preset ");
    p = p_int(p, idx + 1);
    p = p_str(p, " ");
    p = p_str(p, pr->name);
    p = p_str(p, " ");
    p = p_int(p, (int)pr->mhz);
    p = p_str(p, " MHz span ");
    p = p_int(p, (int)RATES[pr->rate_idx].msps);
    p_end(p);
    log_line(b);
    g.dirty = 1;
}

static void log_ref(void)
{
    char b[48];
    char *p = b;
    if(g.floor_db > -500.0f) {
        g.bottom_db = g.floor_db - FLOOR_BELOW + (float)g.ref_offset_db;
        g.top_db = g.bottom_db + RANGE_DB;
    }
    p = p_str(p, "esp-sdr: ref offset ");
    p = p_int(p, g.ref_offset_db);
    p = p_str(p, " top ");
    p = p_int(p, mx_roundf(g.top_db));
    p_end(p);
    log_line(b);
}

static void tune_step(int dir, int step)
{
    set_target((int)g.target_mhz + dir * step);
}

static void tune_press(int dir)
{
    g.tune_dir = dir > 0 ? 1u : 2u; /* 1 = up, 2 = down, 0 = released */
    g.tune_reps = 1;
    g.last_repeat_ms = g.now_ms;
    tune_step(dir, 1);
}

static void button_pressed(int id)
{
    char b[48];
    char *p;
    switch(id) {
    case BTN_TUNE_DN: tune_press(-1); break;
    case BTN_TUNE_UP: tune_press(1); break;
    case BTN_REF_DN:
        g.ref_offset_db -= 5;
        log_ref();
        show_message("REF -5 dB");
        break;
    case BTN_REF_UP:
        g.ref_offset_db += 5;
        log_ref();
        show_message("REF +5 dB");
        break;
    case BTN_SPAN:
        g.rate_idx = (g.rate_idx + 1) % RATE_COUNT;
        for(int x = 0; x < W; x++) g.peak_db[x] = -200.0f;
        build_markers();
        wf_clear();
        p = b;
        p = p_str(p, "esp-sdr: span ");
        p = p_int(p, (int)RATES[g.rate_idx].msps);
        p = p_str(p, " MHz");
        p_end(p);
        log_line(b);
        p = b;
        p = p_str(p, "SPAN ");
        p = p_int(p, (int)RATES[g.rate_idx].msps);
        p = p_str(p, " MHz");
        p_end(p);
        show_message(b);
        break;
    case BTN_GAIN:
        if(g.agc) {
            g.agc = 0;
            g.gain_idx = 0;
        } else if(g.gain_idx + 1 < GAIN_STEP_COUNT &&
                  GAIN_STEPS[g.gain_idx + 1] <= sdr_gain_max()) {
            g.gain_idx++;
        } else {
            g.agc = 1;
        }
        apply_gain();
        wf_clear();
        p = b;
        if(g.agc) {
            p = p_str(p, "GAIN AGC");
        } else {
            p = p_str(p, "GAIN ");
            p = p_int(p, (int)GAIN_STEPS[g.gain_idx]);
        }
        p_end(p);
        show_message(b);
        break;
    case BTN_PEAK:
        g.peak_hold = !g.peak_hold;
        for(int x = 0; x < W; x++) g.peak_db[x] = -200.0f;
        log_line(g.peak_hold ? "esp-sdr: peak on" : "esp-sdr: peak off");
        show_message(g.peak_hold ? "GIỮ ĐỈNH BẬT" : "GIỮ ĐỈNH TẮT");
        break;
    case BTN_PAUSE:
        g.paused = !g.paused;
        if(!g.paused) {
            g.last_capture_ms = 0u;
            g.last_frame_ms = g.now_ms;
        }
        log_line(g.paused ? "esp-sdr: pause" : "esp-sdr: resume");
        show_message(g.paused ? "TẠM DỪNG" : "TIẾP TỤC");
        break;
    case BTN_PRESET:
        g.overlay = 1;
        g.menu_sel = g.preset_idx;
        g.menu_top = 0;
        menu_move(0);
        log_line("esp-sdr: menu open");
        break;
    case BTN_ABOUT:
        g.overlay = 2;
        log_line("esp-sdr: about open");
        break;
    default: break;
    }
    g.dirty = 1;
}

static int overlay_button_at(int x, int y)
{
    if(y < PL_BTN_Y || y >= PL_BTN_Y + PL_BTN_H) return -1;
    if(g.overlay == 1) {
        if(x >= 48 && x < 48 + OV_BTN_W) return BTN_OV_PREV;
        if(x >= 260 && x < 260 + OV_BTN_W) return BTN_OV_CLOSE;
        if(x >= 472 && x < 472 + OV_BTN_W) return BTN_OV_NEXT;
    } else if(g.overlay == 2) {
        if(x >= 260 && x < 260 + OV_BTN_W) return BTN_OV_CLOSE;
    }
    return -1;
}

static void touch_down(int x, int y)
{
    if(x < 0 || x >= W || y < 0 || y >= CANVAS_H) return;
    if(g.overlay == 1) {
        int ly = y - PL_LIST_Y;
        if(ly >= 0 && ly < PL_LINES * PL_LINE_H && x >= 40 && x < 680) {
            int idx = g.menu_top + ly / PL_LINE_H;
            if(idx >= 0 && idx < PRESET_COUNT) {
                g.overlay = 0;
                log_line("esp-sdr: menu close");
                apply_preset(idx);
                g.dirty = 1;
                return;
            }
        }
        {
            int bid = overlay_button_at(x, y);
            if(bid >= 0) {
                if(bid == BTN_OV_PREV && g.menu_top <= 0) return; /* disabled */
                if(bid == BTN_OV_NEXT && g.menu_top + PL_LINES >= PRESET_COUNT) return;
                g.press_active = 1;
                g.press_btn = bid;
                g.dirty = 1;
                return;
            }
        }
        g.overlay = 0;
        log_line("esp-sdr: menu close");
        g.dirty = 1;
        return;
    }
    if(g.overlay == 2) {
        g.overlay = 0;
        log_line("esp-sdr: about close");
        g.dirty = 1;
        return;
    }
    if(y >= CTRL_Y) {
        for(int id = 0; id < BTN_COUNT; id++) {
            int bx, by, bw, bh;
            ctrl_rect(id, &bx, &by, &bw, &bh);
            if(in_rect(x, y, bx, by, bw, bh)) {
                g.press_active = 1;
                g.press_btn = id;
                button_pressed(id);
                g.dirty = 1;
                return;
            }
        }
        return;
    }
    if(y >= SPEC_Y && y < WF_Y) {
        unsigned span = span_mhz();
        /* Relative to the displayed (target) centre, so a tap that lands in
         * the same touch batch as a preset selection still tunes from it. */
        float f = (float)g.target_mhz + ((float)x / (float)W - 0.5f) * (float)span;
        int mhz = mx_roundf(f);
        set_target(mhz);
        g.last_freq_change_ms = 0u; /* tune at the next tick */
        {
            char b[48];
            char *p = b;
            p = p_str(p, "esp-sdr: tap tune ");
            p = p_int(p, (int)g.target_mhz);
            p = p_str(p, " MHz");
            p_end(p);
            log_line(b);
        }
        g.dirty = 1;
    }
}

static void touch_up(void)
{
    int id;
    if(!g.press_active) return;
    id = g.press_btn;
    g.press_active = 0;
    g.press_btn = -1;
    if(id == BTN_TUNE_DN || id == BTN_TUNE_UP) g.tune_dir = 0u;
    if(id == BTN_OV_PREV || id == BTN_OV_NEXT || id == BTN_OV_CLOSE) {
        if(g.overlay == 1) {
            if(id == BTN_OV_CLOSE) {
                g.overlay = 0;
                log_line("esp-sdr: menu close");
            } else if(id == BTN_OV_PREV) {
                menu_page(-1);
                {
                    char b[40];
                    char *p = b;
                    p = p_str(p, "esp-sdr: menu page ");
                    p = p_int(p, g.menu_top);
                    p_end(p);
                    log_line(b);
                }
            } else {
                menu_page(1);
                {
                    char b[40];
                    char *p = b;
                    p = p_str(p, "esp-sdr: menu page ");
                    p = p_int(p, g.menu_top);
                    p_end(p);
                    log_line(b);
                }
            }
        } else if(g.overlay == 2) {
            g.overlay = 0;
            log_line("esp-sdr: about close");
        }
    }
    g.dirty = 1;
}

static void update_held_tune(void)
{
    int step;
    if(g.tune_dir == 0u || !g.press_active) return;
    if(g.last_repeat_ms == 0u) g.last_repeat_ms = g.now_ms;
    if(g.now_ms - g.last_repeat_ms < HOLD_REPEAT_MS) return;
    g.last_repeat_ms = g.now_ms;
    g.tune_reps++;
    step = g.tune_reps > HOLD_FAST_REPS ? 5 : 1;
    tune_step(g.tune_dir == 1u ? 1 : -1, step);
}

/* ---- capture + stats ------------------------------------------------------ */

static int capture_frame(void)
{
    const uint32_t *s = NULL;
    uint32_t us = 0;
    sdr_status_t st = sdr_capture(SAMPLES, RATES[g.rate_idx].code, &s, &us);
    if(st == SDR_OK && s != NULL) {
        g.capture_us = us;
        spectrum_from_samples(s, SAMPLES);
        update_scale();
        update_traces();
        g.frames++;
        if(g.last_frame_ms != 0u && g.now_ms > g.last_frame_ms) {
            float inst = 1000.0f / (float)(g.now_ms - g.last_frame_ms);
            g.fps = g.fps > 0.0f ? g.fps + 0.1f * (inst - g.fps) : inst;
        }
        g.last_frame_ms = g.now_ms;
        return 1;
    }
    g.capture_errors++;
    return 0;
}

static void log_stats(void)
{
    char b[160];
    char *p = b;
    float top = -1000.0f;
    for(int x = 0; x < W; x++)
        if(g.col_db[x] > top) top = g.col_db[x];
    p = p_str(p, "esp-sdr: stats mhz=");
    p = p_int(p, (int)g.tuned_mhz);
    p = p_str(p, " span=");
    p = p_int(p, (int)span_mhz());
    p = p_str(p, g.agc ? " gain=agc" : " gain=fixed");
    p = p_str(p, " gainidx=");
    p = p_fixed1(p, g.snap_gain);
    p = p_str(p, " floor=");
    p = p_fixed1(p, g.floor_db);
    p = p_str(p, " top=");
    p = p_fixed1(p, g.top_db);
    p = p_str(p, " peak=");
    p = p_fixed1(p, top);
    p = p_str(p, " fps=");
    p = p_fixed1(p, g.fps);
    p = p_str(p, " frames=");
    p = p_int(p, (int)g.frames);
    p = p_str(p, " errors=");
    p = p_int(p, (int)g.capture_errors);
    p_end(p);
    log_line(b);
}

/* ---- lifecycle ------------------------------------------------------------ */

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)dt_ms;
    if(g.api == NULL) return 0;
    g.now_ms = (uint32_t)now_ms;

    update_held_tune();
    retune_if_due(g.tune_dir != 0u);

    if(!g.paused) {
        if(g.last_capture_ms == 0u || g.now_ms - g.last_capture_ms >= FRAME_MS) {
            if(g.last_capture_ms == 0u || g.now_ms - g.last_capture_ms > 3u * FRAME_MS)
                g.last_capture_ms = g.now_ms;
            else
                g.last_capture_ms += FRAME_MS;
            if(capture_frame() && g.overlay == 0) g.dirty = 1;
        }
    } else {
        refresh_traces();
    }

    if(g.now_ms - g.last_stats_ms >= STATS_MS && g.frames > 0u && g.now_ms > 0u) {
        g.last_stats_ms = g.now_ms;
        log_stats();
    }
    if(g.msg[0] != '\0' && g.now_ms >= g.msg_until_ms) {
        g.msg[0] = '\0';
        g.dirty = 1;
    }
    if(g.dirty) {
        g.dirty = 0;
        draw();
    }
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g.api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;
    if(event->pressed != 0u) touch_down(event->x, event->y);
    else touch_up();
}

void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g.api = (const qeaf_app_api_v6 *)api;
    if(qeaf_api_v8(g.api) == NULL) return NULL;
    g.started = 0;
    g.dirty = 1;
    g.press_btn = -1;
    g.chip_x = 560;
    log_line("esp-sdr: create (ABI v8, port of dieron/esp-sdr-lilka, GPL-3.0)");
    return &g;
}

int start(void *handle)
{
    (void)handle;
    if(g.api == NULL || g.started) return 0;
    g.started = 1;
    g.rate_idx = 0;
    g.agc = 0;
    g.gain_idx = DEFAULT_GAIN_IDX;
    g.ref_offset_db = 0;
    g.peak_hold = 0;
    g.paused = 0;
    g.preset_idx = 0;
    g.overlay = 0;
    g.menu_sel = 0;
    g.menu_top = 0;
    g.floor_db = -1000.0f;
    g.bottom_db = -100.0f;
    g.top_db = -35.0f;
    g.tuned_mhz = g.target_mhz = PRESETS[0].mhz;
    g.snap_gain = 0.0f;
    g.fps = 0.0f;
    g.capture_us = 0;
    g.capture_errors = 0;
    g.frames = 0;
    g.now_ms = 0;
    g.last_capture_ms = 0;
    g.last_frame_ms = 0;
    g.last_stats_ms = 0;
    g.last_freq_change_ms = 0;
    g.last_tune_ms = 0;
    g.last_repeat_ms = 0;
    g.tune_dir = 0;
    g.tune_reps = 0;
    g.press_active = 0;
    g.press_btn = -1;
    g.msg[0] = '\0';
    g.msg_until_ms = 0;
    g.wf_head = 0;
    for(int x = 0; x < W; x++) {
        g.peak_db[x] = -200.0f;
        g.col_db[x] = -120.0f;
        g.col_lin[x] = 0.0f;
        g.fill_h[x] = 0;
        g.line_lo[x] = 0;
        g.line_hi[x] = 0;
        g.peak_px[x] = -1;
    }
    wf_clear();
    fft_init();
    build_palette();
    log_line("esp-sdr: start (source=sim-iq, presets=27, nfft=1024, range=1840-2790)");
    sdr_bandwidth(0);
    sdr_tune(g.tuned_mhz);
    apply_gain();
    build_markers();
    log_tuned();
    (void)capture_frame();
    draw();
    g.dirty = 0;
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    log_line("esp-sdr: pause lifecycle");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    log_line("esp-sdr: resume lifecycle");
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g.started = 0;
    g.overlay = 0;
    g.press_active = 0;
    g.tune_dir = 0;
    log_line("esp-sdr: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g.api = NULL;
    g.started = 0;
}
