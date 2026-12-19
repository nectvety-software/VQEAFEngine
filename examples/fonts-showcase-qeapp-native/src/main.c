/* Fonts Showcase - native QEAPP demonstrating vqeafengine-fonts.
 *
 * Shows the 15 Google Fonts families at one cap-height-normalized logical
 * size, six per page, lets touch pick family / weight / size, renders
 * Vietnamese (and Cuneiform for Noto Sans Cuneiform) samples with the default
 * Roboto fallback and applies the ABI v8 system font scale through
 * qeaf_fonts_scaled_size(). ABI v8, freestanding C: no libc.
 *
 * Startup is splash-first: start() paints a cheap splash and returns, and the
 * UI is drawn in bounded steps from on_tick(). The font library decodes a
 * multi-megabyte base64 blob per glyph, so drawing everything inside start()
 * kept the OS surface blank for seconds on the phone. */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_os_services.h"
#include "qeaf_fonts.h"
#include "qeaf_visual_feedback.h"

#define SCREEN_W 720
#define SCREEN_H 1560

#define HEADER_H 112
#define CARD_X 24
#define CARD_W 672
#define CARD_H 116
#define CARD_Y0 126
#define CARD_STRIDE 126
#define PAGE_SIZE 6
#define PAGE_COUNT ((QEAF_FONTS_FAMILY_COUNT + PAGE_SIZE - 1) / PAGE_SIZE)
#define PAGE_ROW_Y 888
#define PAGE_CHIP_W 150
#define PAGE_CHIP_H 36

#define PANEL_X 24
#define PANEL_Y 926
#define PANEL_W 672
#define PANEL_H 610
#define PANEL_LEFT 48
#define PANEL_RIGHT (PANEL_X + PANEL_W - 24)
#define PANEL_TEXT_W 624

#define PREVIEW_Y 970
#define PREVIEW_H 200

#define WEIGHT_CHIP_Y 1186
#define WEIGHT_CHIP_W 192
#define WEIGHT_CHIP_H 48
#define WEIGHT_CHIP_GAP 16

#define SIZE_CHIP_Y 1246
#define SIZE_CHIP_W 112
#define SIZE_CHIP_H 48
#define SIZE_CHIP_GAP 14

/* RGB565 palette */
#define COL_BG 0xF7BEu
#define COL_PRIMARY 0x0ABAu /* Google blue #0B57D0 */
#define COL_ON_PRIMARY 0xFFFFu
#define COL_HEADER_SUB 0xD71Fu
#define COL_SURFACE 0xFFFFu
#define COL_CARD_BORDER 0xE73Du
#define COL_SELECTED_BG 0xEF9Fu
#define COL_TEXT 0x18E3u
#define COL_TEXT_SOFT 0x5B0Du
#define COL_CHIP_BG 0xE75Du

static const int32_t SIZE_OPTIONS[5] = {16, 24, 32, 48, 64};

/* Splash-first loading: start() returns after a cheap frame, then on_tick
 * draws the UI in bounded steps. */
#define PHASE_SPLASH  0
#define PHASE_LOADING 1
#define PHASE_READY   2
#define LOAD_STEPS    11
#define LOAD_BUDGET_MS 8

static struct {
    const qeaf_app_api_v6 *api;
    const qeaf_app_api_v8 *v8;
    int started;
    int32_t family;
    int32_t weight;
    int32_t size;
    int32_t scale_percent;
    int32_t page;
    int phase;
    int step;
    int dirty;
    uint32_t load_t0;
    uint32_t first_frame_ms;
    uint32_t ui_ready_ms;
} g;

/* Touch feedback overlay for the control under the finger. */
static qeaf_vf_touch_t g_touch;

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

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void draw_text_family(int32_t x, int32_t y, int32_t family, int32_t weight,
                             int32_t size, uint16_t color, uint16_t bg,
                             const char *text)
{
    qeaf_fonts_style_t st = qeaf_fonts_style(family, weight, size, color, bg);
    (void)qeaf_fonts_draw_text(g.api, x, y, &st, text);
}

static void draw_text_right(int32_t right, int32_t y, int32_t family,
                            int32_t weight, int32_t size, uint16_t color,
                            uint16_t bg, const char *text)
{
    qeaf_fonts_style_t st = qeaf_fonts_style(family, weight, size, color, bg);
    int32_t w = qeaf_fonts_measure(&st, text);
    (void)qeaf_fonts_draw_text(g.api, right - w, y, &st, text);
}

static const char *pick_preview_line(const qeaf_fonts_style_t *st, int32_t max_w)
{
    static const char *const candidates[] = {
        "Xin chào QEAF ₫",
        "Xin chào QEAF",
        "Xin chào",
        "Chào"
    };
    int i;
    for(i = 0; i < 4; i++) {
        if(qeaf_fonts_measure(st, candidates[i]) <= max_w) return candidates[i];
    }
    return "A";
}

static void draw_family_card(int family, int slot)
{
    int y = CARD_Y0 + slot * CARD_STRIDE;
    int selected = (family == g.family);
    uint16_t border = selected ? COL_PRIMARY : COL_CARD_BORDER;
    uint16_t fill = selected ? COL_SELECTED_BG : COL_SURFACE;
    int32_t sample_size = qeaf_fonts_scaled_size(30, g.scale_percent);
    int32_t label_size = qeaf_fonts_scaled_size(20, g.scale_percent);
    int32_t meta_size = qeaf_fonts_scaled_size(16, g.scale_percent);
    const char *sample = family == QEAF_FONTS_FAMILY_NOTO_SANS_CUNEIFORM
                             ? "𒀀𒁀𒂍 𒈬"
                             : "Xin chào QEAF ₫";
    char meta[48];
    char *p = meta;

    p = put_str(p, "line ");
    p = put_int(p, qeaf_fonts_line_height(sample_size));
    p = put_str(p, " · cap ");
    p = put_int(p, qeaf_fonts_cap_height(sample_size));
    *p = '\0';

    (void)g.api->fill_rounded_rect(CARD_X, y, CARD_W, CARD_H, 22, border);
    (void)g.api->fill_rounded_rect(CARD_X + 2, y + 2, CARD_W - 4, CARD_H - 4, 20, fill);
    draw_text_family(CARD_X + 24, y + 6, family, QEAF_FONTS_SEMIBOLD, label_size,
                     selected ? COL_PRIMARY : COL_TEXT, fill,
                     qeaf_fonts_family_label(family));
    draw_text_right(CARD_X + CARD_W - 24, y + 6, family, QEAF_FONTS_REGULAR, meta_size,
                    selected ? COL_PRIMARY : COL_TEXT_SOFT, fill, meta);
    draw_text_family(CARD_X + 24, y + 44, family, g.weight, sample_size, COL_TEXT, fill,
                     sample);
}

static void draw_chip(int x, int y, int w, int h, const char *text, int selected)
{
    uint16_t bg = selected ? COL_PRIMARY : COL_CHIP_BG;
    uint16_t fg = selected ? COL_ON_PRIMARY : COL_TEXT;
    int32_t size = qeaf_fonts_scaled_size(16, g.scale_percent);
    qeaf_fonts_style_t st = qeaf_fonts_style(QEAF_FONTS_FAMILY_ROBOTO,
                                             selected ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
                                             size, fg, bg);
    int32_t tw = qeaf_fonts_measure(&st, text);
    int32_t lh = qeaf_fonts_line_height(size);

    (void)g.api->fill_rounded_rect(x, y, w, h, h / 2, bg);
    (void)qeaf_fonts_draw_text(g.api, x + (w - tw) / 2, y + (h - lh) / 2, &st, text);
}

static void draw_page_row(void)
{
    char buf[48];
    char *p = buf;
    int32_t size = qeaf_fonts_scaled_size(16, g.scale_percent);
    qeaf_fonts_style_t st;

    draw_chip(PANEL_LEFT, PAGE_ROW_Y, PAGE_CHIP_W, PAGE_CHIP_H, "‹ Trang trước",
              g.page > 0);
    draw_chip(PANEL_X + PANEL_W - 24 - PAGE_CHIP_W, PAGE_ROW_Y, PAGE_CHIP_W,
              PAGE_CHIP_H, "Trang sau ›", g.page + 1 < PAGE_COUNT);
    p = put_str(p, "Trang ");
    p = put_int(p, g.page + 1);
    p = put_str(p, "/");
    p = put_int(p, PAGE_COUNT);
    *p = '\0';
    st = qeaf_fonts_style(QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR, size,
                         COL_TEXT_SOFT, COL_BG);
    {
        int32_t w = qeaf_fonts_measure(&st, buf);
        (void)qeaf_fonts_draw_text(
            g.api, (SCREEN_W - w) / 2,
            PAGE_ROW_Y + (PAGE_CHIP_H - qeaf_fonts_line_height(size)) / 2, &st, buf);
    }
}

static void draw_panel_header(void)
{
    int32_t effective = qeaf_fonts_scaled_size(g.size, g.scale_percent);
    qeaf_fonts_style_t preview = qeaf_fonts_style(g.family, g.weight, effective,
                                                  COL_TEXT, COL_SURFACE);
    char scale_buf[48];
    char *p;
    const char *line1;
    const char *line2 = NULL;
    int32_t lh, total_h, y;

    (void)g.api->fill_rounded_rect(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, 24, COL_SURFACE);

    draw_text_family(PANEL_LEFT, 940, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_SEMIBOLD,
                     16, COL_TEXT_SOFT, COL_SURFACE, "Bản xem trước");
    p = put_str(scale_buf, "Font scale ");
    p = put_int(p, g.scale_percent);
    p = put_str(p, "%");
    *p = '\0';
    draw_text_right(PANEL_RIGHT, 940, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
                    16, COL_TEXT_SOFT, COL_SURFACE, scale_buf);

    line1 = pick_preview_line(&preview, PANEL_TEXT_W);
    lh = qeaf_fonts_line_height(effective);
    if(lh * 2 <= PREVIEW_H &&
       qeaf_fonts_measure(&preview, "Ăn cơm chưa? 0123 ₫") <= PANEL_TEXT_W)
        line2 = "Ăn cơm chưa? 0123 ₫";
    total_h = lh * (line2 != NULL ? 2 : 1);
    if(total_h > PREVIEW_H) total_h = PREVIEW_H;
    y = PREVIEW_Y + (PREVIEW_H - total_h) / 2;
    (void)qeaf_fonts_draw_text(g.api, PANEL_LEFT, y, &preview, line1);
    if(line2 != NULL)
        (void)qeaf_fonts_draw_text(g.api, PANEL_LEFT, y + lh, &preview, line2);
}

static void draw_panel_chips(void)
{
    int i;
    for(i = 0; i < QEAF_FONTS_WEIGHT_COUNT; i++) {
        draw_chip(PANEL_LEFT + i * (WEIGHT_CHIP_W + WEIGHT_CHIP_GAP), WEIGHT_CHIP_Y,
                  WEIGHT_CHIP_W, WEIGHT_CHIP_H, qeaf_fonts_weight_name(i),
                  i == g.weight);
    }
    for(i = 0; i < 5; i++) {
        char label[8];
        char *q = put_int(label, SIZE_OPTIONS[i]);
        *q = '\0';
        draw_chip(PANEL_LEFT + i * (SIZE_CHIP_W + SIZE_CHIP_GAP), SIZE_CHIP_Y,
                  SIZE_CHIP_W, SIZE_CHIP_H, label, SIZE_OPTIONS[i] == g.size);
    }
}

static void draw_panel_meta(void)
{
    int32_t effective = qeaf_fonts_scaled_size(g.size, g.scale_percent);
    qeaf_fonts_style_t preview = qeaf_fonts_style(g.family, g.weight, effective,
                                                  COL_TEXT, COL_SURFACE);
    const char *line1 = pick_preview_line(&preview, PANEL_TEXT_W);
    const char *line2 = NULL;
    char buf[128];
    char *p;
    int32_t missing;

    if(qeaf_fonts_line_height(effective) * 2 <= PREVIEW_H &&
       qeaf_fonts_measure(&preview, "Ăn cơm chưa? 0123 ₫") <= PANEL_TEXT_W)
        line2 = "Ăn cơm chưa? 0123 ₫";

    p = put_str(buf, qeaf_fonts_family_label(g.family));
    p = put_str(p, " · ");
    p = put_str(p, qeaf_fonts_weight_name(g.weight));
    p = put_str(p, " · logical ");
    p = put_int(p, g.size);
    p = put_str(p, " -> ");
    p = put_int(p, effective);
    p = put_str(p, " px");
    *p = '\0';
    draw_text_family(PANEL_LEFT, 1304, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_SEMIBOLD,
                     20, COL_TEXT, COL_SURFACE, buf);

    p = put_str(buf, "line ");
    p = put_int(p, qeaf_fonts_line_height(effective));
    p = put_str(p, " · baseline ");
    p = put_int(p, qeaf_fonts_baseline(effective));
    p = put_str(p, " · cap ");
    p = put_int(p, qeaf_fonts_cap_height(effective));
    p = put_str(p, " px");
    *p = '\0';
    draw_text_family(PANEL_LEFT, 1336, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
                     16, COL_TEXT_SOFT, COL_SURFACE, buf);

    missing = qeaf_fonts_missing_count(g.family, g.weight, line1);
    if(line2 != NULL)
        missing += qeaf_fonts_missing_count(g.family, g.weight, line2);
    if(missing <= 0) {
        p = put_str(buf, "Mẫu đủ glyph trong 1669 code point của thư viện.");
    } else {
        p = put_str(buf, "Mẫu thiếu ");
        p = put_int(p, (int)missing);
        p = put_str(p, " glyph -> fallback Roboto");
    }
    *p = '\0';
    draw_text_family(PANEL_LEFT, 1362, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
                     16, COL_TEXT_SOFT, COL_SURFACE, buf);

    (void)g.api->fill_rounded_rect(PANEL_LEFT, 1404, PANEL_TEXT_W, 2, 1, COL_CHIP_BG);

    draw_text_family(PANEL_LEFT, 1420, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
                     16, COL_TEXT_SOFT, COL_SURFACE,
                     "Chạm thẻ family để chọn. Chạm chip Weight / Size để đổi.");
    draw_text_family(PANEL_LEFT, 1448, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
                     16, COL_TEXT_SOFT, COL_SURFACE,
                     "Mọi family cùng thang: cap 70% · line 150% · baseline 119%.");
    draw_text_family(PANEL_LEFT, 1476, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR,
                     16, COL_TEXT_SOFT, COL_SURFACE,
                     "RGB565 không có alpha: màu nền chữ phải khớp màu thẻ.");
}

static void draw_panel(void)
{
    draw_panel_header();
    draw_panel_chips();
    draw_panel_meta();
}

static void draw(void)
{
    int i;
    (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, HEADER_H, 0, COL_PRIMARY);
    draw_text_family(28, 12, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_SEMIBOLD, 32,
                     COL_ON_PRIMARY, COL_PRIMARY, "Fonts · Google Fonts");
    draw_text_family(28, 66, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR, 16,
                     COL_HEADER_SUB, COL_PRIMARY,
                     "15 family × 3 weight · 1669 code point · mặc định Ubuntu");
    for(i = 0; i < PAGE_SIZE; i++) {
        int family = g.page * PAGE_SIZE + i;
        if(family >= QEAF_FONTS_FAMILY_COUNT) break;
        draw_family_card(family, i);
    }
    draw_page_row();
    draw_panel();
    qeaf_vf_touch_paint(g.api, &g_touch);
}

/* ---- splash-first loading ---------------------------------------------- */
static void log_metric(const char *label, uint32_t value)
{
    char msg[64];
    char *p = put_str(msg, label);
    p = put_int(p, (int)value);
    *p = '\0';
    g.api->log_utf8(msg);
}

static void draw_progress(int done, int total)
{
    int32_t w = SCREEN_W - 120;
    int32_t fill = total > 0 ? w * done / total : 0;
    if(fill < 0) fill = 0;
    if(fill > w) fill = w;
    /* Below the panel (ends at 1536), so the bar never overwrites UI that a
     * later load step would not repaint. */
    (void)g.api->fill_rounded_rect(60, 1544, w, 8, 4, COL_CHIP_BG);
    if(fill > 0)
        (void)g.api->fill_rounded_rect(60, 1544, fill, 8, 4, COL_PRIMARY);
}

static void clear_progress(void)
{
    (void)g.api->fill_rounded_rect(60, 1544, SCREEN_W - 120, 8, 0, COL_BG);
}

/* Cheap first frame: ABI 8x8 text and two rectangles, never the font blob. */
static void draw_splash(void)
{
    (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, HEADER_H, 0, COL_PRIMARY);
    (void)g.api->draw_text_ex(28, 24, "Fonts Showcase", 32, 1, COL_ON_PRIMARY,
                              COL_PRIMARY);
    (void)g.api->draw_text_ex(28, 70, "Dang tai thu vien font...", 16, 0,
                              COL_HEADER_SUB, COL_PRIMARY);
    draw_progress(0, LOAD_STEPS);
}

/* One bounded unit of UI drawing. Returns 1 when the UI is complete. */
static int load_step(void)
{
    int i;
    switch(g.step) {
    case 0:
        (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
        (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, HEADER_H, 0, COL_PRIMARY);
        draw_text_family(28, 12, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_SEMIBOLD, 32,
                         COL_ON_PRIMARY, COL_PRIMARY, "Fonts · Google Fonts");
        draw_text_family(28, 66, QEAF_FONTS_FAMILY_ROBOTO, QEAF_FONTS_REGULAR, 16,
                         COL_HEADER_SUB, COL_PRIMARY,
                         "15 family × 3 weight · 1669 code point · mặc định Ubuntu");
        break;
    case 1: case 2: case 3: case 4: case 5: case 6:
        i = g.step - 1;
        {
            int family = g.page * PAGE_SIZE + i;
            if(family < QEAF_FONTS_FAMILY_COUNT) draw_family_card(family, i);
        }
        break;
    case 7:
        draw_page_row();
        break;
    case 8:
        draw_panel_header();
        break;
    case 9:
        draw_panel_chips();
        break;
    case 10:
        draw_panel_meta();
        break;
    default:
        break;
    }
    g.step++;
    return g.step >= LOAD_STEPS;
}

/* Input during loading only updates the selection; the end-of-load redraw
 * paints it, so a touch never blocks the tick that is still drawing. */
static void redraw(void)
{
    if(g.phase == PHASE_READY) draw();
    else g.dirty = 1;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    int x, y, i;
    (void)handle;
    if(event == NULL || event->type != QEAF_INPUT_TOUCH) return;
    uint32_t now = g.v8 != NULL ? (uint32_t)g.v8->now_ms() : 0;
    x = event->x;
    y = event->y;
    if(!event->pressed) {
        qeaf_vf_touch_end(&g_touch, now);
        redraw();
        return;
    }

    if(inside(x, y, CARD_X, CARD_Y0, CARD_W, PAGE_SIZE * CARD_STRIDE)) {
        int row = (y - CARD_Y0) / CARD_STRIDE;
        int offset = (y - CARD_Y0) % CARD_STRIDE;
        int family = g.page * PAGE_SIZE + row;
        if(row >= 0 && row < PAGE_SIZE && offset < CARD_H &&
           family < QEAF_FONTS_FAMILY_COUNT) {
            g.family = family;
            qeaf_vf_touch_begin(&g_touch, CARD_X, y - offset, CARD_W, CARD_H, 22,
                                COL_SELECTED_BG, now);
            g.api->log_utf8("fonts-showcase: family selected");
            redraw();
            return;
        }
    }

    if(y >= PAGE_ROW_Y && y < PAGE_ROW_Y + PAGE_CHIP_H) {
        if(inside(x, y, PANEL_LEFT, PAGE_ROW_Y, PAGE_CHIP_W, PAGE_CHIP_H)) {
            if(g.page > 0) g.page--;
            qeaf_vf_touch_begin(&g_touch, PANEL_LEFT, PAGE_ROW_Y, PAGE_CHIP_W,
                                PAGE_CHIP_H, PAGE_CHIP_H / 2, COL_CHIP_BG, now);
            redraw();
            return;
        }
        if(inside(x, y, PANEL_X + PANEL_W - 24 - PAGE_CHIP_W, PAGE_ROW_Y,
                  PAGE_CHIP_W, PAGE_CHIP_H)) {
            if(g.page + 1 < PAGE_COUNT) g.page++;
            qeaf_vf_touch_begin(&g_touch, PANEL_X + PANEL_W - 24 - PAGE_CHIP_W,
                                PAGE_ROW_Y, PAGE_CHIP_W, PAGE_CHIP_H,
                                PAGE_CHIP_H / 2, COL_CHIP_BG, now);
            redraw();
            return;
        }
    }

    if(y >= WEIGHT_CHIP_Y && y < WEIGHT_CHIP_Y + WEIGHT_CHIP_H) {
        for(i = 0; i < QEAF_FONTS_WEIGHT_COUNT; i++) {
            if(inside(x, y, PANEL_LEFT + i * (WEIGHT_CHIP_W + WEIGHT_CHIP_GAP),
                      WEIGHT_CHIP_Y, WEIGHT_CHIP_W, WEIGHT_CHIP_H)) {
                g.weight = i;
                qeaf_vf_touch_begin(&g_touch,
                                    PANEL_LEFT + i * (WEIGHT_CHIP_W + WEIGHT_CHIP_GAP),
                                    WEIGHT_CHIP_Y, WEIGHT_CHIP_W, WEIGHT_CHIP_H,
                                    WEIGHT_CHIP_H / 2, COL_PRIMARY, now);
                redraw();
                return;
            }
        }
    }

    if(y >= SIZE_CHIP_Y && y < SIZE_CHIP_Y + SIZE_CHIP_H) {
        for(i = 0; i < 5; i++) {
            if(inside(x, y, PANEL_LEFT + i * (SIZE_CHIP_W + SIZE_CHIP_GAP),
                      SIZE_CHIP_Y, SIZE_CHIP_W, SIZE_CHIP_H)) {
                g.size = SIZE_OPTIONS[i];
                qeaf_vf_touch_begin(&g_touch,
                                    PANEL_LEFT + i * (SIZE_CHIP_W + SIZE_CHIP_GAP),
                                    SIZE_CHIP_Y, SIZE_CHIP_W, SIZE_CHIP_H,
                                    SIZE_CHIP_H / 2, COL_PRIMARY, now);
                redraw();
                return;
            }
        }
    }
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)now_ms;
    (void)dt_ms;
    if(g.phase != PHASE_LOADING) return 0;

    uint32_t t0 = g.v8 != NULL ? g.v8->now_ms() : 0;
    int steps = 0;
    while(g.phase == PHASE_LOADING && steps < 4) {
        if(load_step()) {
            g.phase = PHASE_READY;
            clear_progress();
            g.ui_ready_ms = (g.v8 != NULL ? g.v8->now_ms() : 0) - g.load_t0;
            log_metric("fonts-showcase: ui_ready_ms ", g.ui_ready_ms);
            if(g.dirty) {
                g.dirty = 0;
                draw();
            }
            break;
        }
        steps++;
        if(g.v8 != NULL && g.v8->now_ms() - t0 >= LOAD_BUDGET_MS) break;
    }
    if(g.phase == PHASE_LOADING) draw_progress(g.step, LOAD_STEPS);
    if(g.phase == PHASE_READY) {
        qeaf_vf_touch_update(&g_touch, (uint32_t)now_ms);
        if(qeaf_vf_touch_animating(&g_touch)) draw();
    }
    return 0;
}

void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g.api = (const qeaf_app_api_v6 *)api;
    g.v8 = qeaf_api_v8(g.api);
    g.started = 0;
    g.family = QEAF_FONTS_DEFAULT_FAMILY;
    g.weight = QEAF_FONTS_SEMIBOLD;
    g.size = QEAF_FONTS_SIZE_TITLE;
    g.scale_percent = 100;
    g.page = g.family / PAGE_SIZE;
    g.phase = PHASE_SPLASH;
    g.step = 0;
    g.dirty = 0;
    g.load_t0 = 0;
    g.first_frame_ms = 0;
    g.ui_ready_ms = 0;
    return &g;
}

int start(void *handle)
{
    (void)handle;
    if(g.api == NULL || g.started) return 0;
    g.started = 1;
    g.scale_percent = qeaf_font_scale_percent(g.api);
    g.api->log_utf8("fonts-showcase: start (ABI v8)");
    g.phase = PHASE_LOADING;
    g.step = 0;
    g.dirty = 0;
    g.load_t0 = g.v8 != NULL ? g.v8->now_ms() : 0;
    draw_splash();
    g.first_frame_ms = (g.v8 != NULL ? g.v8->now_ms() : 0) - g.load_t0;
    log_metric("fonts-showcase: first_frame_ms ", g.first_frame_ms);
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
    g.started = 0;
    g.phase = PHASE_SPLASH;
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g.api = NULL;
    g.v8 = NULL;
    g.started = 0;
    g.phase = PHASE_SPLASH;
}
