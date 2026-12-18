/* Playlist Player - video playlist app built on the vqeafengine-plyr-0.1.0
 * library (org.vqeafengine.plyr, header framework/application_api/qeaf_plyr.h).
 *
 *   qeaf_plyr.h          media player state machine: source, state, position,
 *                        duration, loop, speed, volume, captions, quality
 *                        selection, the 12-control bitmask, the ring event
 *                        queue and the milliseconds -> hh:mm:ss formatter.
 *   qeaf_videoplayer.h   the QVF media sink: reads the QVF container shipped
 *                        in the package (assets/media/clipN.qvf), decodes the
 *                        LZ4 RGB565 frames and blits them to the canvas.
 *   font_data.h          Google Fonts Roboto (OFL) rasterised to 4-bit
 *                        antialiased coverage with the Vietnamese charset
 *                        (tools/make_font.py), painted through blit_pixels.
 *
 * The plyr model is the single source of truth for playback state. A v7
 * on_tick() advances a clock at player.speed_milli, maps the clock onto the
 * QVF frame index (qeaf_videoplayer_seek decodes only when the frame moves),
 * pushes TIME_UPDATED through qeaf_plyr_update_position(), closes the clip
 * with qeaf_plyr_ended() and drains the event queue with
 * qeaf_plyr_next_event(): COMPLETE moves the playlist on, GOT_METADATA
 * refreshes the metadata snapshot and GOT_TEXT carries the active caption
 * cue. Loop, speed, caption tracks (vi/en) and quality selection all go
 * through the library setters, never through private state.
 *
 * ABI v7 freestanding C: no libc, no malloc, no threads. Coordinates are the
 * 720x1560 app canvas; touches arrive in on_input().
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_plyr.h"
#include "qeaf_videoplayer.h"
#include "font_data.h"

#define CANVAS_W 720
#define CANVAS_H 1560
#define APP_BAR_H 108

/* ---- palette (dark cinema theme, RGB565) -------------------------------- */

#define C_BG        QEAF_MD_RGB565(11, 15, 20)
#define C_SURFACE   QEAF_MD_RGB565(20, 26, 34)
#define C_SURFACE2  QEAF_MD_RGB565(30, 39, 50)
#define C_OUTLINE   QEAF_MD_RGB565(45, 57, 71)
#define C_INK       QEAF_MD_RGB565(243, 246, 249)
#define C_MUTED     QEAF_MD_RGB565(147, 161, 176)
#define C_FAINT     QEAF_MD_RGB565(104, 116, 130)
#define C_ACCENT    QEAF_MD_RGB565(255, 95, 82)
#define C_ACCENT_D  QEAF_MD_RGB565(58, 29, 27)
#define C_ACCENT_T  QEAF_MD_RGB565(255, 217, 212)
#define C_BLACK     QEAF_MD_RGB565(0, 0, 0)
#define C_WHITE     QEAF_MD_RGB565(255, 255, 255)
#define C_GREEN     QEAF_MD_RGB565(94, 230, 160)
#define C_GREEN_D   QEAF_MD_RGB565(18, 52, 39)
#define C_AMBER     QEAF_MD_RGB565(245, 196, 81)
#define C_AMBER_D   QEAF_MD_RGB565(56, 45, 18)
#define C_BLUE      QEAF_MD_RGB565(127, 184, 255)
#define C_BLUE_D    QEAF_MD_RGB565(26, 42, 62)
#define C_RED       QEAF_MD_RGB565(255, 138, 128)
#define C_RED_D     QEAF_MD_RGB565(63, 29, 27)

/* ---- layout (720x1560 portrait) ----------------------------------------- */

#define VIDEO_X 24
#define VIDEO_Y 162
#define VIDEO_W 672
#define VIDEO_H 378
#define FS_X 616
#define FS_Y 178
#define FS_D 60

#define BAR_X 24
#define BAR_Y 706
#define BAR_W 672
#define BAR_H 14
#define BAR_HIT_Y (BAR_Y - 16)
#define BAR_HIT_H 46

#define PLAY_CX 360
#define PLAY_Y 772
#define PLAY_D 112
#define SIDE_D 76
#define TRANSPORT_CY (PLAY_Y + PLAY_D / 2)
#define PREV_CX 178
#define REW_CX 262
#define FWD_CX 458
#define NEXT_CX 542

#define CHIP_Y 904
#define CHIP_H 56

#define ROW_TOP 1020
#define ROW_H 108
#define ROW_GAP 10
#define THUMB_W 128
#define THUMB_H 72

#define FOOTER_Y 1380

/* Fullscreen layout (the same widgets, recentred around the big video). */
#define FSV_X 0
#define FSV_Y 470
#define FSV_W 720
#define FSV_H 405
#define FS_EXIT_X 424
#define FS_EXIT_Y 148
#define FS_EXIT_W 264
#define FS_EXIT_H 52
#define FS_BAR_X 48
#define FS_BAR_Y 1000
#define FS_BAR_W 624
#define FS_BAR_HIT_Y (FS_BAR_Y - 16)
#define FS_PLAY_Y 1080
#define FS_TRANSPORT_CY (FS_PLAY_Y + PLAY_D / 2)
#define FS_CHIP_Y 1220

#define TEXT_BUF_W 720
#define TEXT_BUF_H 40

#define MAX_EVENT_LOG 8
#define MAX_CHAIN_SHOWN 5

/* ---- playlist data ------------------------------------------------------- */

typedef struct {
    uint32_t at_ms;     /* cue starts here, lasts until the next cue */
    const char *vi;
    const char *en;
} cue_t;

typedef struct {
    const char *path;
    const char *sub_vi;
    const char *sub_en;
    const char *title;
    const char *desc;
    const cue_t *cues;
    int cue_count;
} clip_t;

static const cue_t CUES_1[] = {
    { 0,    "Mặt trời ló dạng sau rặng đảo.",
             "The sun rises behind the islands." },
    { 2200, "Những tia nắng đầu ngày trải trên mặt biển.",
             "First light spreads across the sea." },
    { 4500, "Sóng nhỏ lấp lánh như dát bạc.",
             "Small waves shimmer like silver." },
    { 6800, "Một ngày mới bắt đầu thật yên bình.",
             "A calm new day begins." },
};

static const cue_t CUES_2[] = {
    { 0,    "Thành phố lên đèn khi màn đêm buông xuống.",
             "The city lights up as night falls." },
    { 2500, "Từng ô cửa sổ lần lượt sáng lên.",
             "Windows light up one by one." },
    { 5200, "Một chiếc xe lướt qua con phố vắng.",
             "A car glides down the quiet street." },
    { 7600, "Ánh trăng treo trên những toà tháp.",
             "The moon hangs over the towers." },
};

static const cue_t CUES_3[] = {
    { 0,    "Buổi chiều trên đồi, nắng đổi màu thu.",
             "Autumn afternoon on the hill." },
    { 2000, "Mây trôi chậm qua bầu trời vàng rực.",
             "Clouds drift across the golden sky." },
    { 4200, "Lá rơi xoay tròn trong gió.",
             "Leaves spin down in the wind." },
    { 6000, "Những rặng thông đứng lặng dưới nắng.",
             "Pine trees stand still in the sun." },
};

#define CLIP_COUNT 3
static const clip_t CLIPS[CLIP_COUNT] = {
    { "assets/media/clip1.qvf", "assets/media/clip1.vi.vtt",
      "assets/media/clip1.en.vtt", "Bình minh trên biển",
      "Mặt trời mọc sau rặng đảo, sóng lấp lánh ánh bạc.",
      CUES_1, 4 },
    { "assets/media/clip2.qvf", "assets/media/clip2.vi.vtt",
      "assets/media/clip2.en.vtt", "Thành phố về đêm",
      "Đèn cửa sổ bật sáng dần, xe chạy qua con đường.",
      CUES_2, 4 },
    { "assets/media/clip3.qvf", "assets/media/clip3.vi.vtt",
      "assets/media/clip3.en.vtt", "Đồi thu lá đổ",
      "Mây trôi trên đồi, lá rơi trong nắng thu.",
      CUES_3, 4 },
};

static const int CHIP_X[4] = { 24, 168, 330, 502 };
static const int CHIP_W[4] = { 132, 150, 160, 194 };

/* ---- state --------------------------------------------------------------- */

static struct {
    const qeaf_app_api_v6 *api;
    const qeaf_app_api_v7 *v7;
    int started;

    /* vqeafengine-plyr model + QVF sink */
    qeaf_plyr_t player;
    qeaf_videoplayer_t vp;
    int vp_ok;

    int index;
    uint32_t position_ms; /* clock mirror between TIME_UPDATED pushes */
    uint32_t pos_frac;    /* sub-millisecond remainder (ms * 1000) */
    uint32_t ui_acc_ms;   /* cadence of qeaf_plyr_update_position */

    /* per-clip metadata read from the real QVF headers at start */
    int clip_ok[CLIP_COUNT];
    uint32_t clip_ms[CLIP_COUNT];
    int clip_frames[CLIP_COUNT];
    int clip_fps[CLIP_COUNT];
    int clip_w[CLIP_COUNT];
    int clip_h[CLIP_COUNT];

    /* captions: 0 = off, 1 = tiếng Việt (track 1), 2 = English (track 2) */
    int caption_mode;
    char caption[QEAF_PLYR_MAX_TEXT];
    char caption_sent[QEAF_PLYR_MAX_TEXT];

    int seeking;

    char error_vn[128];
    char error_code[64];

    uint8_t ev_kind[MAX_EVENT_LOG];
    int ev_count;

    qeaf_plyr_event_t meta;
    int meta_valid;

    int dirty;

    uint16_t thumbs[CLIP_COUNT][THUMB_W * THUMB_H];
    int thumb_ok[CLIP_COUNT];
} g;

/* RGB565 scratch buffer: one composed text line, blitted in one call. */
static uint16_t g_text_buf[TEXT_BUF_W * TEXT_BUF_H];

/* ---- forward declarations ------------------------------------------------ */

static void draw(void);
static void pump_events(void);
static void load_item(int index, int play_now);
static void sync_frame(void);
static void update_caption(void);
static void apply_captions(int emit);

/* ---- tiny string helpers (freestanding: no libc) ------------------------- */

static char *put_str(char *p, const char *text)
{
    while(*text != '\0') *p++ = *text++;
    return p;
}

static char *put_int(char *p, int value)
{
    char digits[12];
    int n = 0;
    if(value < 0) {
        *p++ = '-';
        value = -value;
    }
    if(value == 0) {
        *p++ = '0';
        return p;
    }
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
    if(src == NULL) src = "";
    while(i + 1 < cap && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int str_eq(const char *a, const char *b)
{
    while(*a != '\0' && *b != '\0') {
        if(*a != *b) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* ---- text: embedded 4-bit Roboto with Vietnamese diacritics --------------
 * The runtime ignores manifest.font and its own 8x8 face has no Vietnamese
 * glyphs, so the app carries Google Fonts Roboto (font_data.c, generated by
 * tools/make_font.py) as 4-bit antialiased coverage at two sizes: body 22 px
 * (regular + bold) and title 30 px bold. A line is blended from fg over bg
 * into g_text_buf and blitted in one call. */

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

static void text_draw(int x, int y, const char *line, uint32_t size,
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
    text_draw(x + (w - tw) / 2, y + (h - th) / 2, line, size, weight, fg, bg);
}

static void text_right(int x_end, int y, const char *line, uint32_t size,
                       uint32_t weight, uint16_t fg, uint16_t bg)
{
    int tx = x_end - text_width(line, size, weight);
    text_draw(tx < 0 ? 0 : tx, y, line, size, weight, fg, bg);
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

static void triangle_left(int x_right, int y, int h, uint16_t color)
{
    int w = h * 7 / 8;
    int half = h / 2;
    for(int r = 0; r < h; r++) {
        int dist = r < half ? r : h - 1 - r;
        int span = (dist * 2 + 1) * w / h;
        if(span <= 0) continue;
        fill(x_right - span, y + r, span, 1, 0, color);
    }
}

static void icon_play(int cx, int cy, int h, uint16_t color)
{
    int w = h * 7 / 8;
    triangle_right(cx - w / 2 + h / 10, cy - h / 2, h, color);
}

static void icon_pause(int cx, int cy, int h, uint16_t color)
{
    int bar_w = h / 3;
    int gap = h / 4;
    fill(cx - gap / 2 - bar_w, cy - h / 2, bar_w, h, bar_w / 2, color);
    fill(cx + gap / 2, cy - h / 2, bar_w, h, bar_w / 2, color);
}

/* Skip-to-edge icon: triangle + bar. dir < 0 points left, dir > 0 right. */
static void icon_skip(int cx, int cy, int h, int dir, uint16_t color)
{
    int w = h * 7 / 8;
    int bar_w = h / 7;
    if(bar_w < 4) bar_w = 4;
    int total = w + 3 + bar_w;
    int x0 = cx - total / 2;
    if(dir > 0) {
        triangle_right(x0, cy - h / 2, h, color);
        fill(x0 + w + 3, cy - h / 2, bar_w, h, 2, color);
    } else {
        fill(x0, cy - h / 2, bar_w, h, 2, color);
        triangle_left(x0 + total, cy - h / 2, h, color);
    }
}

/* Skip-by-10s icon: double triangle + "10" painted over the button colour. */
static void icon_step10(int cx, int cy, int dir, uint16_t color, uint16_t bg)
{
    int th = 15;
    int tw = th * 7 / 8;
    int gap = 3;
    int total = tw * 2 + gap;
    int x0 = cx - total / 2;
    int y0 = cy - 25;
    if(dir > 0) {
        triangle_right(x0, y0, th, color);
        triangle_right(x0 + tw + gap, y0, th, color);
    } else {
        triangle_left(x0 + tw, y0, th, color);
        triangle_left(x0 + total, y0, th, color);
    }
    text_center(cx - 22, y0 + th + 1, 44, 26, "10", QEAF_TEXT_SIZE_BODY,
                QEAF_TEXT_WEIGHT_BOLD, color, bg);
}

static void icon_fullscreen(int x, int y, int s, uint16_t color)
{
    int t = s / 16;
    int arm = s / 4;
    int pad = s / 5;
    int x0 = x + pad;
    int y0 = y + pad;
    int x1 = x + s - pad;
    int y1 = y + s - pad;
    if(t < 3) t = 3;
    fill(x0, y0, arm, t, 2, color);
    fill(x0, y0, t, arm, 2, color);
    fill(x1 - arm, y0, arm, t, 2, color);
    fill(x1 - t, y0, t, arm, 2, color);
    fill(x0, y1 - t, arm, t, 2, color);
    fill(x0, y1 - arm, t, arm, 2, color);
    fill(x1 - arm, y1 - t, arm, t, 2, color);
    fill(x1 - t, y1 - arm, t, arm, 2, color);
}

/* ---- plyr state helpers -------------------------------------------------- */

static const char *ev_name(uint8_t kind)
{
    switch(kind) {
    case QEAF_PLYR_EVENT_ERROR: return "ERROR";
    case QEAF_PLYR_EVENT_READY: return "READY";
    case QEAF_PLYR_EVENT_PLAY: return "PLAY";
    case QEAF_PLYR_EVENT_PAUSE: return "PAUSE";
    case QEAF_PLYR_EVENT_COMPLETE: return "COMPLETE";
    case QEAF_PLYR_EVENT_FULLSCREEN_CHANGED: return "FULLSCREEN";
    case QEAF_PLYR_EVENT_GOT_METADATA: return "METADATA";
    case QEAF_PLYR_EVENT_TIME_UPDATED: return "TIME";
    case QEAF_PLYR_EVENT_GOT_TEXT: return "TEXT";
    case QEAF_PLYR_EVENT_TRACK_ADDED: return "TRACK";
    case QEAF_PLYR_EVENT_LOADING_STATE: return "LOADING";
    default: return "?";
    }
}

static void state_style(uint8_t state, const char **label, uint16_t *fg,
                        uint16_t *bg)
{
    switch(state) {
    case QEAF_PLYR_STATE_PLAYING:
        *label = "Đang phát";
        *fg = C_GREEN;
        *bg = C_GREEN_D;
        break;
    case QEAF_PLYR_STATE_PAUSED:
        *label = "Tạm dừng";
        *fg = C_AMBER;
        *bg = C_AMBER_D;
        break;
    case QEAF_PLYR_STATE_READY:
        *label = "Sẵn sàng";
        *fg = C_BLUE;
        *bg = C_BLUE_D;
        break;
    case QEAF_PLYR_STATE_LOADING:
        *label = "Đang tải";
        *fg = C_BLUE;
        *bg = C_BLUE_D;
        break;
    case QEAF_PLYR_STATE_ENDED:
        *label = "Đã kết thúc";
        *fg = C_INK;
        *bg = C_SURFACE2;
        break;
    case QEAF_PLYR_STATE_ERROR:
        *label = "Lỗi";
        *fg = C_RED;
        *bg = C_RED_D;
        break;
    default:
        *label = "Chờ";
        *fg = C_MUTED;
        *bg = C_SURFACE2;
        break;
    }
}

static const char *speed_text(int32_t milli)
{
    if(milli == 500) return "0.5×";
    if(milli == 1500) return "1.5×";
    if(milli == 2000) return "2×";
    return "1×";
}

/* Human Vietnamese explanation for a qeaf_videoplayer note code. */
static void describe_vp_note(const char *note, char *dst, int cap)
{
    const char *text;
    if(str_eq(note, "NO VIDEO FILE") || str_eq(note, "FRAME READ FAILED") ||
       str_eq(note, "FRAME TABLE READ FAILED"))
        text = "Không đọc được tệp video trong gói ứng dụng.";
    else if(str_eq(note, "UNSUPPORTED FORMAT"))
        text = "Tệp không phải video QVF hợp lệ.";
    else if(str_eq(note, "UNSUPPORTED VERSION"))
        text = "Phiên bản QVF chưa được hỗ trợ.";
    else if(str_eq(note, "CODEC NOT SUPPORTED"))
        text = "QVF dùng codec mà trình phát không hỗ trợ.";
    else if(str_eq(note, "BAD QVF FLAGS"))
        text = "Cờ QVF không hợp lệ.";
    else if(str_eq(note, "VIDEO TOO LARGE"))
        text = "Video vượt quá kích thước cho phép.";
    else if(str_eq(note, "BAD FRAME ENTRY") || str_eq(note, "BAD FRAME TABLE"))
        text = "Bảng khung hình QVF bị hỏng.";
    else if(str_eq(note, "FRAME DECODE FAILED"))
        text = "Giải mã khung hình thất bại.";
    else
        text = "Không phát được video.";
    copy_cap(dst, text, cap);
}

static void log_line(const char *message)
{
    if(g.api != NULL && g.api->log_utf8 != NULL) g.api->log_utf8(message);
}

static const char *state_key(uint8_t state)
{
    switch(state) {
    case QEAF_PLYR_STATE_IDLE: return "IDLE";
    case QEAF_PLYR_STATE_LOADING: return "LOADING";
    case QEAF_PLYR_STATE_READY: return "READY";
    case QEAF_PLYR_STATE_PLAYING: return "PLAYING";
    case QEAF_PLYR_STATE_PAUSED: return "PAUSED";
    case QEAF_PLYR_STATE_ENDED: return "ENDED";
    case QEAF_PLYR_STATE_ERROR: return "ERROR";
    default: return "?";
    }
}

/* One ASCII line per user action so headless runs (qeaf-run-host with
 * QEAF_TEST_TOUCHES/QEAF_TEST_TICKS) can assert the library state machine. */
static void log_state(const char *what, int x, int y, int pressed)
{
    char buf[224];
    char *p = buf;
    p = put_str(p, "plyr-playlist: ");
    p = put_str(p, what);
    p = put_str(p, " ");
    p = put_int(p, x);
    p = put_str(p, ",");
    p = put_int(p, y);
    p = put_str(p, pressed ? " down state=" : " up state=");
    p = put_str(p, state_key(g.player.state));
    p = put_str(p, " clip=");
    p = put_int(p, g.index);
    p = put_str(p, " pos=");
    p = put_int(p, (int)g.player.position_ms);
    p = put_str(p, " dur=");
    p = put_int(p, (int)g.player.duration_ms);
    p = put_str(p, " speed=");
    p = put_int(p, (int)g.player.speed_milli);
    p = put_str(p, " loop=");
    p = put_int(p, g.player.looping ? 1 : 0);
    p = put_str(p, " cap=");
    p = put_int(p, g.caption_mode);
    p = put_str(p, " fs=");
    p = put_int(p, g.player.fullscreen ? 1 : 0);
    *p = '\0';
    log_line(buf);
}

/* ---- playback engine ----------------------------------------------------- */

static void record_event(uint8_t kind)
{
    if(g.ev_count < MAX_EVENT_LOG) {
        g.ev_kind[g.ev_count++] = kind;
    } else {
        for(int i = 1; i < MAX_EVENT_LOG; i++) g.ev_kind[i - 1] = g.ev_kind[i];
        g.ev_kind[MAX_EVENT_LOG - 1] = kind;
    }
}

/* Maps the plyr clock onto the decoded QVF frame. Decodes only when the
 * frame index moves (qeaf_videoplayer_seek -> show returns early when the
 * frame is already decoded). A decode failure becomes an honest ERROR state. */
static void sync_frame(void)
{
    int frame;
    if(!g.vp_ok || g.vp.frames <= 0 || g.vp.fps <= 0) return;
    frame = (int)((uint64_t)g.position_ms * (uint64_t)g.vp.fps / 1000u);
    if(frame >= g.vp.frames) frame = g.vp.frames - 1;
    if(frame < 0) frame = 0;
    if(g.vp.decoded == frame && g.vp.frame == frame) return;
    if(qeaf_videoplayer_seek(&g.vp, frame) != 0) {
        copy_cap(g.error_code, qeaf_videoplayer_note(&g.vp), (int)sizeof g.error_code);
        describe_vp_note(g.error_code, g.error_vn, (int)sizeof g.error_vn);
        qeaf_plyr_fail(&g.player, g.error_code);
        g.dirty = 1;
    }
}

/* Emits a GOT_TEXT caption event whenever the active cue text changes. */
static void update_caption(void)
{
    const char *want = "";
    if(g.caption_mode != 0 && g.player.state != QEAF_PLYR_STATE_ERROR &&
       g.index >= 0 && g.index < CLIP_COUNT) {
        const clip_t *c = &CLIPS[g.index];
        for(int i = 0; i < c->cue_count; i++) {
            uint32_t start = c->cues[i].at_ms;
            uint32_t end = (i + 1 < c->cue_count) ? c->cues[i + 1].at_ms
                                                  : g.player.duration_ms + 1u;
            if(g.position_ms >= start && g.position_ms < end) {
                want = g.caption_mode == 1 ? c->cues[i].vi : c->cues[i].en;
                break;
            }
        }
    }
    if(!str_eq(want, g.caption_sent)) {
        copy_cap(g.caption_sent, want, (int)sizeof g.caption_sent);
        qeaf_plyr_caption_text(&g.player, want);
    }
}

static void apply_captions(int emit)
{
    if(g.caption_mode == 0) {
        (void)qeaf_plyr_set_current_track(&g.player, 0);
        qeaf_plyr_set_captions_visible(&g.player, 0);
    } else {
        (void)qeaf_plyr_set_current_track(&g.player, g.caption_mode);
        qeaf_plyr_set_captions_visible(&g.player, 1);
    }
    if(emit) update_caption();
}

/* Drains the plyr event ring. COMPLETE advances the playlist; GOT_METADATA
 * refreshes the snapshot; GOT_TEXT updates the caption line; ERROR keeps the
 * raw library message for the error card. */
static void pump_events(void)
{
    qeaf_plyr_event_t ev;
    int guard = 0;
    while(guard++ < 64 && qeaf_plyr_next_event(&g.player, &ev)) {
        record_event(ev.kind);
        g.dirty = 1;
        if(ev.kind == QEAF_PLYR_EVENT_COMPLETE) {
            log_line("plyr-playlist: COMPLETE");
            if(g.index + 1 < CLIP_COUNT) {
                load_item(g.index + 1, 1);
            }
        } else if(ev.kind == QEAF_PLYR_EVENT_GOT_METADATA) {
            g.meta = ev;
            g.meta_valid = 1;
        } else if(ev.kind == QEAF_PLYR_EVENT_GOT_TEXT) {
            char dbg[192];
            char *dp = dbg;
            copy_cap(g.caption, ev.text.bytes, (int)sizeof g.caption);
            dp = put_str(dp, "plyr-playlist: caption ");
            dp = put_str(dp, g.caption);
            *dp = '\0';
            log_line(dbg);
        } else if(ev.kind == QEAF_PLYR_EVENT_ERROR) {
            copy_cap(g.error_code, ev.text.bytes, (int)sizeof g.error_code);
            if(g.error_vn[0] == '\0') describe_vp_note(g.error_code, g.error_vn,
                                                       (int)sizeof g.error_vn);
            log_line("plyr-playlist: ERROR event");
        }
    }
}

/* Loads a playlist item through the library: initialize -> add caption
 * tracks -> open QVF -> ready -> metadata snapshot -> play. */
static void load_item(int index, int play_now)
{
    const clip_t *c;
    if(index < 0) index = 0;
    if(index >= CLIP_COUNT) index = CLIP_COUNT - 1;
    g.index = index;
    c = &CLIPS[index];
    g.position_ms = 0;
    g.pos_frac = 0;
    g.ui_acc_ms = 0;
    g.caption[0] = '\0';
    g.caption_sent[0] = '\0';
    g.error_code[0] = '\0';
    g.error_vn[0] = '\0';
    g.meta_valid = 0;
    g.vp_ok = 0;

    qeaf_plyr_remove_subtitles(&g.player);
    (void)qeaf_plyr_initialize(&g.player, c->path, "", "", "", "video",
                               QEAF_PLYR_ALL_CONTROLS);
    (void)qeaf_plyr_add_subtitle(&g.player, c->sub_vi, "vi");
    (void)qeaf_plyr_add_subtitle(&g.player, c->sub_en, "en");

    if(qeaf_videoplayer_open(&g.vp, c->path) != 0 ||
       qeaf_videoplayer_seek(&g.vp, 0) != 0) {
        copy_cap(g.error_code, qeaf_videoplayer_note(&g.vp), (int)sizeof g.error_code);
        describe_vp_note(g.error_code, g.error_vn, (int)sizeof g.error_vn);
        qeaf_plyr_fail(&g.player, g.error_code);
        g.vp_ok = 0;
        g.clip_ok[index] = 0;
        g.thumb_ok[index] = 0;
        {
            char dbg[192];
            char *dp = dbg;
            dp = put_str(dp, "plyr-playlist: clip open failed: ");
            dp = put_str(dp, c->path);
            dp = put_str(dp, " [");
            dp = put_str(dp, g.error_code);
            dp = put_str(dp, "]");
            *dp = '\0';
            log_line(dbg);
        }
    } else {
        g.vp_ok = 1;
        qeaf_videoplayer_set_loop(&g.vp, 0);
        g.clip_ok[index] = 1;
        g.clip_frames[index] = g.vp.frames;
        g.clip_fps[index] = g.vp.fps;
        g.clip_w[index] = g.vp.w;
        g.clip_h[index] = g.vp.h;
        g.clip_ms[index] = (uint32_t)((uint64_t)g.vp.frames * 1000u /
                                      (uint64_t)(g.vp.fps > 0 ? g.vp.fps : 1));
        qeaf_plyr_set_duration(&g.player, g.clip_ms[index]);
        qeaf_plyr_ready(&g.player);
        qeaf_plyr_get_metadata(&g.player);
        if(play_now) qeaf_plyr_play(&g.player);
        {
            char dbg[224];
            char *dp = dbg;
            dp = put_str(dp, "plyr-playlist: load clip=");
            dp = put_int(dp, index);
            dp = put_str(dp, " ");
            dp = put_str(dp, c->path);
            dp = put_str(dp, " frames=");
            dp = put_int(dp, g.vp.frames);
            dp = put_str(dp, " fps=");
            dp = put_int(dp, g.vp.fps);
            dp = put_str(dp, " ms=");
            dp = put_int(dp, (int)g.clip_ms[index]);
            *dp = '\0';
            log_line(dbg);
        }
    }
    apply_captions(0);
    if(g.caption_mode != 0 && g.vp_ok) update_caption();
    g.dirty = 1;
}

static void do_seek_ms(uint32_t ms)
{
    qeaf_plyr_seek_to(&g.player, ms);
    g.position_ms = g.player.position_ms;
    g.pos_frac = 0;
    g.ui_acc_ms = 0;
    if(g.vp_ok) sync_frame();
    if(g.player.state != QEAF_PLYR_STATE_ERROR) update_caption();
    pump_events();
    g.dirty = 1;
}

static void toggle_play(void)
{
    uint8_t st = g.player.state;
    if(st == QEAF_PLYR_STATE_PLAYING) {
        qeaf_plyr_pause(&g.player);
    } else if(st == QEAF_PLYR_STATE_PAUSED || st == QEAF_PLYR_STATE_READY) {
        qeaf_plyr_play(&g.player);
        g.ui_acc_ms = 0;
    } else if(st == QEAF_PLYR_STATE_ENDED) {
        /* The playlist ran to its end: "play again" restarts from clip 1. */
        load_item(0, 1);
    } else if(st == QEAF_PLYR_STATE_ERROR || st == QEAF_PLYR_STATE_IDLE) {
        load_item(g.index, 1);
    }
    pump_events();
    g.dirty = 1;
}

static void step_time(int delta_ms)
{
    if(g.player.state == QEAF_PLYR_STATE_ERROR) return;
    if(delta_ms < 0)
        qeaf_plyr_rewind(&g.player, (uint32_t)(-delta_ms));
    else
        qeaf_plyr_forward(&g.player, (uint32_t)delta_ms);
    g.position_ms = g.player.position_ms;
    g.pos_frac = 0;
    g.ui_acc_ms = 0;
    if(g.vp_ok) sync_frame();
    if(g.player.state != QEAF_PLYR_STATE_ERROR) update_caption();
    pump_events();
    g.dirty = 1;
}

static void step_clip(int dir)
{
    int next = g.index + dir;
    if(next < 0) next = CLIP_COUNT - 1;
    if(next >= CLIP_COUNT) next = 0;
    load_item(next, 1);
    pump_events();
    g.dirty = 1;
}

static void toggle_fullscreen(void)
{
    qeaf_plyr_set_fullscreen(&g.player, !g.player.fullscreen);
    pump_events();
    g.dirty = 1;
}

static void chip_action(int i)
{
    if(i == 0) {
        qeaf_plyr_set_loop(&g.player, !g.player.looping);
    } else if(i == 1) {
        static const int32_t speeds[4] = { 500, 1000, 1500, 2000 };
        int next = 1000;
        for(int k = 0; k < 4; k++) {
            if(speeds[k] == g.player.speed_milli) {
                next = speeds[(k + 1) % 4];
                break;
            }
        }
        qeaf_plyr_set_speed_milli(&g.player, next);
    } else if(i == 2) {
        g.caption_mode = (g.caption_mode + 1) % 3;
        apply_captions(1);
    } else if(i == 3) {
        int qc = g.player.quality_count;
        if(qc > 0) {
            int cur = g.player.current_quality < 0 ? 0 : g.player.current_quality;
            (void)qeaf_plyr_set_quality(&g.player, (cur + 1) % qc + 1);
            qeaf_plyr_get_metadata(&g.player);
        }
    }
    pump_events();
    g.dirty = 1;
}

/* Advances the plyr clock by dt_ms at player.speed_milli, keeps the QVF frame
 * in sync, emits TIME_UPDATED every 250 ms and closes the clip at the end. */
static void tick_advance(uint32_t dt_ms)
{
    if(g.player.state == QEAF_PLYR_STATE_PLAYING && g.vp_ok) {
        int32_t speed = g.player.speed_milli > 0 ? g.player.speed_milli : 1000;
        uint64_t total = (uint64_t)g.pos_frac + (uint64_t)dt_ms * (uint64_t)speed;
        g.position_ms += (uint32_t)(total / 1000u);
        g.pos_frac = (uint32_t)(total % 1000u);

        if(g.position_ms >= g.player.duration_ms) {
            g.position_ms = g.player.duration_ms;
            g.pos_frac = 0;
            g.ui_acc_ms = 0;
            sync_frame();
            update_caption();
            qeaf_plyr_update_position(&g.player, g.position_ms);
            qeaf_plyr_ended(&g.player);
            pump_events();
            /* Loop or auto-advance restarted playback at position 0. */
            if(g.player.state == QEAF_PLYR_STATE_PLAYING &&
               g.position_ms > g.player.position_ms) {
                g.position_ms = g.player.position_ms;
                g.pos_frac = 0;
                sync_frame();
                update_caption();
                pump_events();
            }
            g.dirty = 1;
            return;
        }
        sync_frame();
        if(g.player.state == QEAF_PLYR_STATE_ERROR) {
            pump_events();
            g.dirty = 1;
            return;
        }
        update_caption();
        g.ui_acc_ms += dt_ms;
        if(g.ui_acc_ms >= 250u) {
            g.ui_acc_ms = 0;
            qeaf_plyr_update_position(&g.player, g.position_ms);
        }
        g.dirty = 1;
    }
    pump_events();
}

static void scale_thumb(const qeaf_videoplayer_t *vp, uint16_t *dst)
{
    for(int y = 0; y < THUMB_H; y++) {
        int sy = y * vp->h / THUMB_H;
        const uint16_t *src = vp->raw + (size_t)sy * (size_t)vp->w;
        uint16_t *row = dst + (size_t)y * THUMB_W;
        for(int x = 0; x < THUMB_W; x++) row[x] = src[x * vp->w / THUMB_W];
    }
}

/* Reads the header of every playlist clip once: duration, size, fps and the
 * frame-0 thumbnail shown in the list. Missing/corrupt clips stay marked so
 * the list can show an honest failure row and selecting them reports ERROR. */
static void read_clip_meta(void)
{
    for(int i = 0; i < CLIP_COUNT; i++) {
        g.clip_ok[i] = 0;
        g.thumb_ok[i] = 0;
        if(qeaf_videoplayer_open(&g.vp, CLIPS[i].path) != 0) continue;
        g.clip_ok[i] = 1;
        g.clip_frames[i] = g.vp.frames;
        g.clip_fps[i] = g.vp.fps;
        g.clip_w[i] = g.vp.w;
        g.clip_h[i] = g.vp.h;
        g.clip_ms[i] = (uint32_t)((uint64_t)g.vp.frames * 1000u /
                                  (uint64_t)(g.vp.fps > 0 ? g.vp.fps : 1));
        if(qeaf_videoplayer_seek(&g.vp, 0) == 0) {
            scale_thumb(&g.vp, g.thumbs[i]);
            g.thumb_ok[i] = 1;
        }
    }
    g.vp_ok = 0;
    g.vp.open = 0;
    g.vp.decoded = -1;
}

/* ---- UI drawing ---------------------------------------------------------- */

static void draw_pill_right(int x_end, int y, int h, const char *label,
                            uint16_t fg, uint16_t bg)
{
    int tw = text_width(label, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD);
    int w = tw + 52;
    int x = x_end - w;
    fill(x, y, w, h, h / 2, bg);
    circle(x + 14, y + (h - 12) / 2, 12, fg);
    text_draw(x + 32, y + (h - vq_font_height(VQ_FONT_FACE_BODY)) / 2, label,
              QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, fg, bg);
}

static void draw_chip(int x, int y, int w, int h, const char *label, int active)
{
    uint16_t bg = active ? C_ACCENT_D : C_SURFACE2;
    uint16_t fg = active ? C_ACCENT_T : C_MUTED;
    char fit[64];
    fill(x, y, w, h, h / 2, bg);
    fit_text(fit, (int)sizeof fit, label, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, w - 20);
    text_center(x, y, w, h, fit, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
                fg, bg);
}

static void chip_label(int i, char *out, int cap)
{
    char *p = out;
    (void)cap;
    if(i == 0) {
        p = put_str(p, "Lặp lại");
    } else if(i == 1) {
        p = put_str(p, "Tốc độ ");
        p = put_str(p, speed_text(g.player.speed_milli));
    } else if(i == 2) {
        p = put_str(p, "Phụ đề: ");
        if(g.caption_mode == 0)
            p = put_str(p, "Tắt");
        else if(g.caption_mode - 1 < g.player.track_count)
            p = put_str(p, g.player.tracks[g.caption_mode - 1].language.bytes);
        else
            p = put_str(p, "?");
    } else {
        p = put_str(p, "Chất lượng ");
        if(g.player.quality_count > 0 && g.player.current_quality >= 0)
            p = put_str(p, g.player.qualities[g.player.current_quality].bytes);
        else
            p = put_str(p, "—");
    }
    *p = '\0';
}

static int chip_active(int i)
{
    if(i == 0) return g.player.looping != 0;
    if(i == 1) return g.player.speed_milli != 1000;
    if(i == 2) return g.caption_mode != 0;
    return g.player.quality_count > 0 && g.player.current_quality >= 0 &&
           g.player.current_quality != 2;
}

static void draw_chips(int y)
{
    for(int i = 0; i < 4; i++) {
        char label[80];
        chip_label(i, label, (int)sizeof label);
        draw_chip(CHIP_X[i], y, CHIP_W[i], CHIP_H, label, chip_active(i));
    }
}

static void draw_progress(int bx, int by, int bw)
{
    uint32_t dur = g.player.duration_ms;
    uint32_t pos = g.position_ms;
    int fill_w = 0;
    int knob_cx, lo, hi, kd;
    if(dur > 0) {
        if(pos > dur) pos = dur;
        fill_w = (int)((uint64_t)pos * (uint64_t)bw / (uint64_t)dur);
    }
    fill(bx, by, bw, BAR_H, BAR_H / 2, C_OUTLINE);
    if(fill_w > 0) {
        int w = fill_w < BAR_H ? BAR_H : fill_w;
        fill(bx, by, w, BAR_H, BAR_H / 2, C_ACCENT);
    }
    knob_cx = bx + fill_w;
    lo = bx + BAR_H / 2;
    hi = bx + bw - BAR_H / 2;
    if(knob_cx < lo) knob_cx = lo;
    if(knob_cx > hi) knob_cx = hi;
    kd = 26;
    circle(knob_cx - kd / 2, by + BAR_H / 2 - kd / 2, kd, C_WHITE);
    circle(knob_cx - kd / 2 + 6, by + BAR_H / 2 - kd / 2 + 6, kd - 12, C_ACCENT);
    {
        qeaf_plyr_text_t cur = qeaf_plyr_format(pos);
        qeaf_plyr_text_t tot = qeaf_plyr_format(dur);
        int ly = by + BAR_H + 20;
        text_draw(bx, ly, cur.bytes, QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_BOLD, C_INK, C_BG);
        text_right(bx + bw, ly, tot.bytes, QEAF_TEXT_SIZE_BODY,
                   QEAF_TEXT_WEIGHT_REGULAR, C_MUTED, C_BG);
    }
}

static void draw_transport(int play_y)
{
    int cy = play_y + PLAY_D / 2;
    uint8_t st = g.player.state;
    circle(PREV_CX - SIDE_D / 2, cy - SIDE_D / 2, SIDE_D, C_SURFACE2);
    icon_skip(PREV_CX, cy, 28, -1, C_INK);
    circle(REW_CX - SIDE_D / 2, cy - SIDE_D / 2, SIDE_D, C_SURFACE2);
    icon_step10(REW_CX, cy, -1, C_INK, C_SURFACE2);
    circle(FWD_CX - SIDE_D / 2, cy - SIDE_D / 2, SIDE_D, C_SURFACE2);
    icon_step10(FWD_CX, cy, 1, C_INK, C_SURFACE2);
    circle(NEXT_CX - SIDE_D / 2, cy - SIDE_D / 2, SIDE_D, C_SURFACE2);
    icon_skip(NEXT_CX, cy, 28, 1, C_INK);

    circle(PLAY_CX - PLAY_D / 2 - 6, play_y - 6, PLAY_D + 12, C_ACCENT_D);
    circle(PLAY_CX - PLAY_D / 2, play_y, PLAY_D, C_ACCENT);
    if(st == QEAF_PLYR_STATE_PLAYING)
        icon_pause(PLAY_CX, cy, 40, C_WHITE);
    else
        icon_play(PLAY_CX, cy, 44, C_WHITE);
}

static void draw_center_badge(int cx, int cy, uint8_t st)
{
    int d = 96;
    int draw_badge = 0;
    if(st == QEAF_PLYR_STATE_PAUSED || st == QEAF_PLYR_STATE_READY) draw_badge = 1;
    if(st == QEAF_PLYR_STATE_ENDED) draw_badge = 1;
    if(!draw_badge) return;
    circle(cx - d / 2 - 3, cy - d / 2 - 3, d + 6, C_WHITE);
    circle(cx - d / 2, cy - d / 2, d, C_BG);
    icon_play(cx, cy, 42, st == QEAF_PLYR_STATE_ENDED ? C_ACCENT : C_WHITE);
}

static void draw_caption_overlay(int vx, int vy, int vw, int vh)
{
    char fit[QEAF_PLYR_MAX_TEXT];
    int tw, pw, ph, px, py;
    if(!g.player.captions_visible || g.player.current_track < 0) return;
    if(g.player.state == QEAF_PLYR_STATE_ERROR || g.caption[0] == '\0') return;
    fit_text(fit, (int)sizeof fit, g.caption, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, vw - 64);
    tw = text_width(fit, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR);
    pw = tw + 36;
    ph = 44;
    px = vx + (vw - pw) / 2;
    py = vy + vh - ph - 16;
    fill(px, py, pw, ph, 12, C_BG);
    text_draw(px + 18, py + (ph - vq_font_height(VQ_FONT_FACE_BODY)) / 2, fit,
              QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, C_INK, C_BG);
}

/* Video surface shared by normal and fullscreen layouts: decoded frame, the
 * paused/ended badge and the caption pill; an honest error card on failure. */
static void draw_video_core(int vx, int vy, int vw, int vh)
{
    uint8_t st = g.player.state;
    if(g.vp_ok && st != QEAF_PLYR_STATE_ERROR) {
        (void)qeaf_videoplayer_draw(&g.vp, vx, vy, vw, vh);
    } else {
        fill(vx, vy, vw, vh, 0, C_BLACK);
        if(st == QEAF_PLYR_STATE_ERROR) {
            int cy = vy + vh / 2;
            char buf[200];
            text_center(vx, cy - 66, vw, 30, "Không phát được video",
                        QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, C_RED,
                        C_BLACK);
            fit_text(buf, (int)sizeof buf,
                     g.error_vn[0] ? g.error_vn : "Không rõ nguyên nhân.",
                     QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, vw - 64);
            text_center(vx, cy - 28, vw, 30, buf, QEAF_TEXT_SIZE_BODY,
                        QEAF_TEXT_WEIGHT_REGULAR, C_MUTED, C_BLACK);
            if(g.error_code[0] != '\0') {
                char line[96];
                char *p = line;
                p = put_str(p, "[");
                p = put_str(p, g.error_code);
                p = put_str(p, "]");
                *p = '\0';
                text_center(vx, cy + 10, vw, 30, line, QEAF_TEXT_SIZE_BODY,
                            QEAF_TEXT_WEIGHT_REGULAR, C_FAINT, C_BLACK);
            }
        }
    }
    draw_center_badge(vx + vw / 2, vy + vh / 2, st);
    draw_caption_overlay(vx, vy, vw, vh);
}

static void compose_clip_info(int i, char *buf, int cap)
{
    char *p = buf;
    if(!g.clip_ok[i]) {
        p = put_str(p, "Không đọc được tệp QVF trong gói ứng dụng.");
        *p = '\0';
        return;
    }
    p = put_str(p, "QVF • ");
    p = put_int(p, g.clip_w[i]);
    p = put_str(p, "×");
    p = put_int(p, g.clip_h[i]);
    p = put_str(p, " • ");
    p = put_int(p, g.clip_fps[i]);
    p = put_str(p, " fps • ");
    p = put_int(p, g.clip_frames[i]);
    p = put_str(p, " khung • ");
    {
        qeaf_plyr_text_t t = qeaf_plyr_format(g.clip_ms[i]);
        p = put_str(p, t.bytes);
    }
    *p = '\0';
    (void)cap;
}

static void compose_event_chain(char *buf, int cap)
{
    char *p = buf;
    int eligible = 0, skip;
    for(int i = 0; i < g.ev_count; i++) {
        uint8_t k = g.ev_kind[i];
        if(k == QEAF_PLYR_EVENT_TIME_UPDATED || k == QEAF_PLYR_EVENT_LOADING_STATE)
            continue;
        eligible++;
    }
    skip = eligible > MAX_CHAIN_SHOWN ? eligible - MAX_CHAIN_SHOWN : 0;
    for(int i = 0; i < g.ev_count; i++) {
        uint8_t k = g.ev_kind[i];
        if(k == QEAF_PLYR_EVENT_TIME_UPDATED || k == QEAF_PLYR_EVENT_LOADING_STATE)
            continue;
        if(skip > 0) {
            skip--;
            continue;
        }
        if(p - buf > cap - 24) break;
        if(p != buf) p = put_str(p, " • ");
        p = put_str(p, ev_name(k));
    }
    if(p == buf) p = put_str(p, "—");
    *p = '\0';
}

static void compose_status(char *buf, int cap)
{
    uint8_t st = g.player.state;
    char *p = buf;
    if(st == QEAF_PLYR_STATE_ERROR) {
        p = put_str(p, "Lỗi phát: ");
        p = put_str(p, g.error_vn[0] ? g.error_vn : "Không rõ nguyên nhân");
    } else if(st == QEAF_PLYR_STATE_ENDED) {
        p = put_str(p, "Đã phát xong danh sách phát. Nhấn Phát để xem lại.");
    } else if(st == QEAF_PLYR_STATE_LOADING) {
        p = put_str(p, "Đang tải video…");
    } else if(st == QEAF_PLYR_STATE_PLAYING) {
        p = put_str(p, "Đang phát ");
        p = put_int(p, g.index + 1);
        p = put_str(p, "/");
        p = put_int(p, CLIP_COUNT);
        p = put_str(p, " • ");
        p = put_str(p, CLIPS[g.index].title);
    } else if(st == QEAF_PLYR_STATE_PAUSED) {
        qeaf_plyr_text_t t = qeaf_plyr_format(g.position_ms);
        p = put_str(p, "Tạm dừng tại ");
        p = put_str(p, t.bytes);
        p = put_str(p, " • nhấn Phát để tiếp tục.");
    } else if(st == QEAF_PLYR_STATE_READY) {
        p = put_str(p, "Sẵn sàng phát ");
        p = put_int(p, g.index + 1);
        p = put_str(p, "/");
        p = put_int(p, CLIP_COUNT);
        p = put_str(p, ".");
    } else {
        p = put_str(p, "Chưa có video. Chọn một mục trong danh sách.");
    }
    *p = '\0';
    (void)cap;
}

static void draw_app_bar(void)
{
    fill(0, 0, CANVAS_W, APP_BAR_H, 0, C_SURFACE);
    fill(0, APP_BAR_H - 2, CANVAS_W, 2, 0, C_OUTLINE);
    fill(24, 26, 56, 56, 16, C_ACCENT);
    icon_play(52, 54, 26, C_WHITE);
    text_draw(96, 22, "Playlist Player", QEAF_TEXT_SIZE_TITLE,
              QEAF_TEXT_WEIGHT_BOLD, C_INK, C_SURFACE);
    text_draw(96, 64, "vqeafengine-plyr 0.1.0 • danh sách phát",
              QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR, C_MUTED, C_SURFACE);
}

static void draw_footer_card(int y)
{
    char buf[256];
    char fit[256];
    uint16_t status_fg = g.player.state == QEAF_PLYR_STATE_ERROR ? C_RED : C_MUTED;
    fill(24, y, 672, 108, 20, C_SURFACE);
    text_draw(44, y + 12, "SỰ KIỆN PLYR (vqeafengine-plyr 0.1.0)",
              QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, C_MUTED, C_SURFACE);
    compose_event_chain(buf, (int)sizeof buf);
    fit_text(fit, (int)sizeof fit, buf, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 632);
    text_draw(44, y + 42, fit, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
              C_INK, C_SURFACE);
    compose_status(buf, (int)sizeof buf);
    fit_text(fit, (int)sizeof fit, buf, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 632);
    text_draw(44, y + 72, fit, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
              status_fg, C_SURFACE);
}

static void draw_row(int i, int y)
{
    int active = (i == g.index);
    uint16_t rbg = active ? C_ACCENT_D : C_SURFACE;
    uint16_t tfg = active ? C_ACCENT_T : C_INK;
    int tx = 44 + THUMB_W + 16;
    int tw = 330;
    char buf[200];
    fill(24, y, 672, ROW_H, 20, rbg);
    if(active) fill(24, y + 18, 6, ROW_H - 36, 3, C_ACCENT);
    if(g.thumb_ok[i]) {
        if(g.api != NULL && g.api->blit_pixels != NULL)
            (void)g.api->blit_pixels(44, y + 18, THUMB_W, THUMB_H, THUMB_W,
                                     (const uint16_t *)g.thumbs[i]);
    } else {
        fill(44, y + 18, THUMB_W, THUMB_H, 10, C_SURFACE2);
        text_center(44, y + 18, THUMB_W, THUMB_H, "LỖI", QEAF_TEXT_SIZE_BODY,
                    QEAF_TEXT_WEIGHT_BOLD, C_RED, C_SURFACE2);
    }
    fit_text(buf, (int)sizeof buf, CLIPS[i].title, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_BOLD, tw);
    text_draw(tx, y + 12, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, tfg,
              rbg);
    if(g.clip_ok[i]) {
        char meta[96];
        char *p = meta;
        qeaf_plyr_text_t ft = qeaf_plyr_format(g.clip_ms[i]);
        p = put_str(p, ft.bytes);
        p = put_str(p, " • ");
        p = put_int(p, g.clip_fps[i]);
        p = put_str(p, " fps • ");
        p = put_int(p, g.clip_frames[i]);
        p = put_str(p, " khung");
        *p = '\0';
        text_draw(tx, y + 42, meta, QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_REGULAR, active ? C_ACCENT_T : C_MUTED, rbg);
    } else {
        text_draw(tx, y + 42, "Không đọc được tệp QVF", QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_REGULAR, C_RED, rbg);
    }
    fit_text(buf, (int)sizeof buf, CLIPS[i].desc, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, tw);
    text_draw(tx, y + 72, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
              active ? C_ACCENT_T : C_FAINT, rbg);

    if(active) {
        const char *label;
        uint16_t fg, bg;
        state_style(g.player.state, &label, &fg, &bg);
        draw_pill_right(676, y + 36, 38, label, fg, bg);
    } else {
        int cx = 648;
        int cy = y + ROW_H / 2;
        circle(cx - 24, cy - 24, 48, C_SURFACE2);
        icon_play(cx, cy, 20, C_MUTED);
    }
}

static void draw_normal(void)
{
    const clip_t *c = &CLIPS[g.index];
    char buf[256];
    int total_ms = 0, videos = 0;
    draw_app_bar();

    text_draw(24, 117, "ĐANG PHÁT", QEAF_TEXT_SIZE_BODY,
              QEAF_TEXT_WEIGHT_BOLD, C_MUTED, C_BG);
    {
        const char *label;
        uint16_t fg, bg;
        state_style(g.player.state, &label, &fg, &bg);
        draw_pill_right(696, 112, 36, label, fg, bg);
    }

    /* Video card: rounded outline, black stage, decoded frames, info row. */
    fill(16, 150, 688, 446, 24, C_OUTLINE);
    fill(18, 152, 684, 442, 22, C_BLACK);
    draw_video_core(VIDEO_X, VIDEO_Y, VIDEO_W, VIDEO_H);
    fill(FS_X, FS_Y, FS_D, FS_D, 18, C_BG);
    icon_fullscreen(FS_X, FS_Y, FS_D, C_WHITE);
    if(g.clip_ok[g.index]) {
        compose_clip_info(g.index, buf, (int)sizeof buf);
        text_draw(32, 554, buf, QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_REGULAR, C_MUTED, C_BLACK);
        text_right(688, 554, "LZ4 RGB565", QEAF_TEXT_SIZE_BODY,
                   QEAF_TEXT_WEIGHT_REGULAR, C_FAINT, C_BLACK);
    } else {
        text_draw(32, 554, "Không đọc được tệp QVF", QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_REGULAR, C_RED, C_BLACK);
    }

    /* Now-playing title, index and description. */
    fit_text(buf, (int)sizeof buf, c->title, QEAF_TEXT_SIZE_TITLE,
             QEAF_TEXT_WEIGHT_BOLD, 560);
    text_draw(24, 606, buf, QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD, C_INK,
              C_BG);
    {
        char idx[16];
        char *p = idx;
        p = put_int(p, g.index + 1);
        p = put_str(p, "/");
        p = put_int(p, CLIP_COUNT);
        *p = '\0';
        text_right(696, 612, idx, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
                   C_MUTED, C_BG);
    }
    fit_text(buf, (int)sizeof buf, c->desc, QEAF_TEXT_SIZE_BODY,
             QEAF_TEXT_WEIGHT_REGULAR, 672);
    text_draw(24, 650, buf, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
              C_MUTED, C_BG);

    draw_progress(BAR_X, BAR_Y, BAR_W);
    draw_transport(PLAY_Y);
    draw_chips(CHIP_Y);

    /* Playlist header + rows. */
    text_draw(24, 984, "DANH SÁCH PHÁT", QEAF_TEXT_SIZE_BODY,
              QEAF_TEXT_WEIGHT_BOLD, C_MUTED, C_BG);
    for(int i = 0; i < CLIP_COUNT; i++)
        if(g.clip_ok[i]) {
            total_ms += (int)g.clip_ms[i];
            videos++;
        }
    {
        char cnt[64];
        char *p = cnt;
        p = put_int(p, videos);
        p = put_str(p, " video • tổng ");
        p = put_int(p, (total_ms + 500) / 1000);
        p = put_str(p, " giây");
        *p = '\0';
        text_right(696, 984, cnt, QEAF_TEXT_SIZE_BODY,
                   QEAF_TEXT_WEIGHT_REGULAR, C_MUTED, C_BG);
    }
    for(int i = 0; i < CLIP_COUNT; i++)
        draw_row(i, ROW_TOP + i * (ROW_H + ROW_GAP));

    draw_footer_card(FOOTER_Y);
    {
        const char *ver = "vqeafengine-plyr 0.1.0 • Roboto (OFL) • QEAPP ABI v7";
        int w = text_width(ver, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR);
        text_draw((CANVAS_W - w) / 2, 1506, ver, QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_REGULAR, C_FAINT, C_BG);
    }
}

static void draw_fullscreen(void)
{
    const clip_t *c = &CLIPS[g.index];
    char buf[200];
    fill(0, 0, CANVAS_W, CANVAS_H, 0, C_BG);
    draw_video_core(FSV_X, FSV_Y, FSV_W, FSV_H);

    fit_text(buf, (int)sizeof buf, c->title, QEAF_TEXT_SIZE_TITLE,
             QEAF_TEXT_WEIGHT_BOLD, 520);
    text_draw(32, 40, buf, QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD, C_INK,
              C_BG);
    {
        char idx[16];
        char *p = idx;
        p = put_int(p, g.index + 1);
        p = put_str(p, "/");
        p = put_int(p, CLIP_COUNT);
        *p = '\0';
        text_right(688, 46, idx, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD,
                   C_MUTED, C_BG);
    }
    {
        const char *label;
        uint16_t fg, bg;
        state_style(g.player.state, &label, &fg, &bg);
        draw_pill_right(688, 100, 38, label, fg, bg);
    }
    fill(FS_EXIT_X, FS_EXIT_Y, FS_EXIT_W, FS_EXIT_H, 26, C_SURFACE2);
    text_center(FS_EXIT_X, FS_EXIT_Y, FS_EXIT_W, FS_EXIT_H, "Thoát toàn màn hình",
                QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_BOLD, C_INK, C_SURFACE2);

    draw_progress(FS_BAR_X, FS_BAR_Y, FS_BAR_W);
    draw_transport(FS_PLAY_Y);
    draw_chips(FS_CHIP_Y);
    {
        const char *hint = "Chạm vào video để phát / tạm dừng";
        int w = text_width(hint, QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR);
        text_draw((CANVAS_W - w) / 2, 1478, hint, QEAF_TEXT_SIZE_BODY,
                  QEAF_TEXT_WEIGHT_REGULAR, C_FAINT, C_BG);
    }
}

static void draw(void)
{
    if(g.api == NULL) return;
    if(g.player.fullscreen)
        draw_fullscreen();
    else
        draw_normal();
}

/* ---- input --------------------------------------------------------------- */

static int hit_circle(int x, int y, int cx, int cy, int d)
{
    int r = d / 2 + 2;
    int dx = x - cx;
    int dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

static void seek_from_x(int x, int bx, int bw)
{
    uint32_t dur = g.player.duration_ms;
    uint32_t ms;
    if(dur == 0 || bw <= 0) {
        g.seeking = 0;
        return;
    }
    if(x < bx) x = bx;
    if(x > bx + bw) x = bx + bw;
    ms = (uint32_t)((uint64_t)(x - bx) * (uint64_t)dur / (uint64_t)bw);
    do_seek_ms(ms);
}

static void input_normal(int x, int y, int pressed)
{
    if(g.seeking) {
        if(pressed)
            seek_from_x(x, BAR_X, BAR_W);
        else
            g.seeking = 0;
        return;
    }
    if(!pressed) return;
    if(y >= CHIP_Y && y < CHIP_Y + CHIP_H) {
        for(int i = 0; i < 4; i++)
            if(x >= CHIP_X[i] && x < CHIP_X[i] + CHIP_W[i]) {
                chip_action(i);
                return;
            }
    }
    if(hit_circle(x, y, PLAY_CX, TRANSPORT_CY, PLAY_D)) {
        toggle_play();
        return;
    }
    if(hit_circle(x, y, PREV_CX, TRANSPORT_CY, SIDE_D)) {
        step_clip(-1);
        return;
    }
    if(hit_circle(x, y, REW_CX, TRANSPORT_CY, SIDE_D)) {
        step_time(-10000);
        return;
    }
    if(hit_circle(x, y, FWD_CX, TRANSPORT_CY, SIDE_D)) {
        step_time(10000);
        return;
    }
    if(hit_circle(x, y, NEXT_CX, TRANSPORT_CY, SIDE_D)) {
        step_clip(1);
        return;
    }
    if(y >= BAR_HIT_Y && y < BAR_HIT_Y + BAR_HIT_H &&
       x >= BAR_X - 16 && x <= BAR_X + BAR_W + 16) {
        g.seeking = 1;
        seek_from_x(x, BAR_X, BAR_W);
        return;
    }
    if(x >= VIDEO_X && x < VIDEO_X + VIDEO_W &&
       y >= VIDEO_Y && y < VIDEO_Y + VIDEO_H) {
        if(x >= FS_X && x < FS_X + FS_D && y >= FS_Y && y < FS_Y + FS_D) {
            toggle_fullscreen();
            return;
        }
        toggle_play();
        return;
    }
    for(int i = 0; i < CLIP_COUNT; i++) {
        int ry = ROW_TOP + i * (ROW_H + ROW_GAP);
        if(x >= 24 && x < 696 && y >= ry && y < ry + ROW_H) {
            if(i != g.index || g.player.state == QEAF_PLYR_STATE_ERROR ||
               g.player.state == QEAF_PLYR_STATE_ENDED)
                load_item(i, 1);
            else
                toggle_play();
            return;
        }
    }
}

static void input_fullscreen(int x, int y, int pressed)
{
    if(g.seeking) {
        if(pressed)
            seek_from_x(x, FS_BAR_X, FS_BAR_W);
        else
            g.seeking = 0;
        return;
    }
    if(!pressed) return;
    if(x >= FS_EXIT_X && x < FS_EXIT_X + FS_EXIT_W &&
       y >= FS_EXIT_Y && y < FS_EXIT_Y + FS_EXIT_H) {
        toggle_fullscreen();
        return;
    }
    if(y >= FS_CHIP_Y && y < FS_CHIP_Y + CHIP_H) {
        for(int i = 0; i < 4; i++)
            if(x >= CHIP_X[i] && x < CHIP_X[i] + CHIP_W[i]) {
                chip_action(i);
                return;
            }
    }
    if(hit_circle(x, y, PLAY_CX, FS_TRANSPORT_CY, PLAY_D)) {
        toggle_play();
        return;
    }
    if(hit_circle(x, y, PREV_CX, FS_TRANSPORT_CY, SIDE_D)) {
        step_clip(-1);
        return;
    }
    if(hit_circle(x, y, REW_CX, FS_TRANSPORT_CY, SIDE_D)) {
        step_time(-10000);
        return;
    }
    if(hit_circle(x, y, FWD_CX, FS_TRANSPORT_CY, SIDE_D)) {
        step_time(10000);
        return;
    }
    if(hit_circle(x, y, NEXT_CX, FS_TRANSPORT_CY, SIDE_D)) {
        step_clip(1);
        return;
    }
    if(y >= FS_BAR_HIT_Y && y < FS_BAR_HIT_Y + BAR_HIT_H &&
       x >= FS_BAR_X - 16 && x <= FS_BAR_X + FS_BAR_W + 16) {
        g.seeking = 1;
        seek_from_x(x, FS_BAR_X, FS_BAR_W);
        return;
    }
    if(x >= 0 && x < CANVAS_W && y >= FSV_Y && y < FSV_Y + FSV_H) {
        toggle_play();
        return;
    }
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g.api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;
    if(g.player.fullscreen)
        input_fullscreen(event->x, event->y, event->pressed != 0);
    else
        input_normal(event->x, event->y, event->pressed != 0);
    pump_events();
    log_state("touch", event->x, event->y, event->pressed != 0);
    g.dirty = 1;
    draw();
}

/* ---- lifecycle ----------------------------------------------------------- */

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)now_ms;
    tick_advance(dt_ms);
    if(g.dirty) {
        g.dirty = 0;
        draw();
    }
    return 0;
}

void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 7) return NULL;
    g.api = (const qeaf_app_api_v6 *)api;
    g.v7 = qeaf_api_v7(g.api);
    if(g.v7 == NULL) return NULL;
    g.started = 0;
    g.vp_ok = 0;
    g.dirty = 1;
    log_line("plyr-playlist: create (ABI v7, qeaf_plyr + qeaf_videoplayer)");
    return &g;
}

int start(void *handle)
{
    (void)handle;
    if(g.api == NULL || g.started) return 0;
    g.started = 1;
    g.vp_ok = 0;
    g.index = 0;
    g.position_ms = 0;
    g.pos_frac = 0;
    g.ui_acc_ms = 0;
    g.caption_mode = 0;
    g.caption[0] = '\0';
    g.caption_sent[0] = '\0';
    g.seeking = 0;
    g.error_vn[0] = '\0';
    g.error_code[0] = '\0';
    g.ev_count = 0;
    g.meta_valid = 0;

    if(qeaf_videoplayer_init(&g.vp, (const qeaf_app_api_v2 *)g.api) != 0) {
        log_line("plyr-playlist: qeaf_videoplayer_init failed");
        return -1;
    }
    qeaf_plyr_init(&g.player);
    qeaf_plyr_set_loop(&g.player, 0);
    (void)qeaf_plyr_add_quality(&g.player, "360p");
    (void)qeaf_plyr_add_quality(&g.player, "480p");
    (void)qeaf_plyr_add_quality(&g.player, "720p");
    (void)qeaf_plyr_set_quality(&g.player, 3);

    read_clip_meta();
    load_item(0, 1);
    pump_events();
    log_line("plyr-playlist: start (3 clips, qeaf_plyr model drives QVF frames)");
    g.dirty = 0;
    draw();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    if(g.started && g.player.state == QEAF_PLYR_STATE_PLAYING) {
        qeaf_plyr_pause(&g.player);
        pump_events();
        g.dirty = 0;
        draw();
    }
    log_line("plyr-playlist: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    log_line("plyr-playlist: resume");
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g.started = 0;
    g.seeking = 0;
    log_line("plyr-playlist: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g.api = NULL;
    g.v7 = NULL;
    g.started = 0;
    g.vp_ok = 0;
}
