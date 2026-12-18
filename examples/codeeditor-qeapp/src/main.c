/* main.c - CodeEditor QEAPP for VQEAF OS (native ABI v8).
 *
 * A touch-first source editor for Python, C/C++, HTML, CSS, JavaScript and
 * Rust, with a project list in front of it and a Run check in it.
 *
 * Three screens:
 *   LIST  the projects on this device, a "new project" action, and a badge
 *         saying whether they actually persist (DISK) or only last the
 *         session (RAM).
 *   NEW   a name field edited with the system OS keyboard and a language
 *         picker.
 *   EDIT  tabs, gutter, syntax runs, caret, an app-owned editing toolbar and
 *         long-press selection handles with a Copy/Paste menu.
 *
 * OS integration (ABI v8, qeaf_os_services.h):
 *   - text entry uses the OS keyboard via qeaf_ime_request/qeaf_ime_poll;
 *     this app never draws or defines an input keyboard. On a runtime without
 *     the system keyboard (host preview) the request fails and the app
 *     degrades without faking keys.
 *   - copy/cut/paste uses the shared OS clipboard history via qeaf_clip_*.
 *   - text is drawn with the app's embedded faces (qeaf_font.c: Roboto for
 *     chrome, Roboto Mono for code) because the runtime only has its fixed
 *     8x8 raster; base sizes follow qeaf_font_scale_percent() read once at
 *     start.
 *
 * Input arrives two ways:
 *   - touch, which drives carets, selection handles, toolbar actions and the
 *     system keyboard request (qeaf-run forwards touches above the overlay to
 *     the app and keys inside it to the OS keyboard);
 *   - QEAF_INPUT_KEY, whose `code` is a Linux input-event code.
 */
#include <stdint.h>
#include <string.h>

#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_os_services.h"

#include "qeaf_check.h"
#include "qeaf_code_util.h"
#include "qeaf_editor.h"
#include "qeaf_font.h"
#include "qeaf_keymap.h"
#include "qeaf_store.h"
#include "qeaf_theme.h"
#include "qeaf_toolbar.h"

typedef enum {
    SC_LIST = 0,
    SC_NEW,
    SC_EDIT
} screen_t;

enum { SEL_NONE = 0, SEL_EDITOR = 1, SEL_NAME = 2 };
enum { CTX_NONE = 0, CTX_EDITOR = 1, CTX_NAME = 2 };
enum { DRAG_NONE = 0, DRAG_LO = 1, DRAG_HI = 2 };
enum { TARGET_NONE = 0, TARGET_NAME = 1, TARGET_EDITOR = 2 };

#define NAME_LEN_MAX 12
#define LONG_PRESS_MS 450
#define HANDLE_HIT_R 34
#define CTX_BTN_W 128
#define CTX_BTN_H 52
#define CTX_BTN_GAP 8
#define CTX_BUTTONS 4

typedef struct {
    const qeaf_app_api_v6 *api;
    qeaf_editor_t ed;
    store_t store;
    screen_t screen;
    int started;
    int font_pct;
    uint64_t now_ms;
    int dirty;

    /* app-owned editing toolbar */
    qeaf_tb_key_t bar[TB_BAR_KEYS];
    int bar_count;
    int shift; /* hardware shift modifier (QEAF_INPUT_KEY) */

    /* touch / long press */
    int touching;
    int press_pending;
    int moved;
    int dragging;
    int long_fired;
    int down_x, down_y;
    int last_x, last_y;
    uint64_t down_ms;

    /* selection + context menu */
    int sel_field;
    int sel_drag;
    int ctx_show;
    int ctx_x, ctx_y;
    int name_sel_a, name_sel_b;
    int name_cur;

    /* system IME request */
    int ime_open;
    int ime_target;

    /* list */
    int confirm_del;

    /* new project */
    char new_name[STORE_NAME_MAX];
    int new_lang;

    /* run */
    int console;
    check_report_t report;

    /* transient messages (ASCII only: the embedded faces cover 32..126) */
    char error[32];
    char toast[40];
    uint64_t toast_until;

    char open_name[STORE_NAME_MAX];
} app_t;

static app_t g_app;
static char g_clip_buf[QEAF_CODE_LEN + 1];

/* ---- forward declarations --------------------------------------------- */

static void render(const qeaf_app_api_v6 *api);
static void ime_blur(void);
static void back_to_list(void);
static void create_project(void);
static void run_check(void);
static void toast_set(const char *msg);
static void clear_field_selection(void);
static void ctx_act(int action);
static int ctx_hit(int x, int y);
static void on_press(int x, int y);

/* ---- fonts + text helpers --------------------------------------------- */

/* Material base size -> pixel size of an embedded face, following the OS
 * font scale. At 100% every base maps to itself (16 -> 16 ... 28 -> 28);
 * other scales snap to the nearest face we ship. */
static int ui_px(uint32_t base)
{
    return qf_ui_size((int)base, g_app.font_pct > 0 ? g_app.font_pct : 100);
}

static int code_size(void)
{
    return qf_mono_size(QF_CODE_SIZE,
                        g_app.font_pct > 0 ? g_app.font_pct : 100);
}

static int name_size(void)
{
    return qf_mono_size(QF_NAME_SIZE,
                        g_app.font_pct > 0 ? g_app.font_pct : 100);
}

/* The name field is monospace, so one advance serves caret, selection and
 * touch mapping alike. */
static int name_adv(void)
{
    return qf_mono_adv(name_size());
}

static int text_w(const char *s, uint32_t base, uint32_t weight)
{
    if(s == NULL) return 0;
    return qf_text_w(ui_px(base), weight == QEAF_TEXT_WEIGHT_BOLD, s);
}

static void ui_text(const qeaf_app_api_v6 *api, int x, int y, const char *s,
                    uint32_t base, uint32_t weight, uint16_t fg, uint16_t bg)
{
    qf_text(api, x, y, ui_px(base), weight == QEAF_TEXT_WEIGHT_BOLD, s,
            fg, bg);
}

static void ui_text_centered(const qeaf_app_api_v6 *api, int x, int y, int w,
                             int h, const char *s, uint32_t base,
                             uint32_t weight, uint16_t fg, uint16_t bg)
{
    qf_text_centered(api, x, y, w, h, ui_px(base),
                     weight == QEAF_TEXT_WEIGHT_BOLD, s, fg, bg);
}

/* Draw `s` cut to fit `max_w` canvas pixels at the scaled size. Keeps large
 * system font scales from spilling headers/hints into neighbouring controls
 * without shrinking the selected type scale. */
static void ui_text_fit(const qeaf_app_api_v6 *api, int x, int y,
                        const char *s, uint32_t base, uint32_t weight,
                        uint16_t fg, uint16_t bg, int max_w)
{
    char tmp[72];
    int size, bold, n = 0;
    if(s == NULL || max_w <= 0) return;
    size = ui_px(base);
    bold = weight == QEAF_TEXT_WEIGHT_BOLD;
    while(s[n] != '\0' && n < (int)sizeof(tmp) - 1) {
        tmp[n] = s[n];
        tmp[n + 1] = '\0';
        if(qf_text_w(size, bold, tmp) > max_w) break;
        n++;
    }
    tmp[n] = '\0';
    if(n > 0) qf_text(api, x, y, size, bold, tmp, fg, bg);
}

/* Fits the code grid to the embedded monospace face at the current OS font
 * scale: cell width and line pitch come from the face, not from 8 px cells. */
static void editor_layout(void)
{
    int size = code_size();
    int cell = qf_mono_adv(size);
    int line_h = qf_mono_line_h(size) + 2;
    int gutter = (TH_GUTTER_W * size + QF_CODE_SIZE / 2) / QF_CODE_SIZE;
    if(gutter < 40) gutter = 40;
    ed_set_metrics(&g_app.ed, cell, line_h, gutter);
}

static uint64_t app_now_ms(void)
{
    const qeaf_app_api_v7 *v7;
    if(g_app.api == NULL) return g_app.now_ms;
    v7 = qeaf_api_v7(g_app.api);
    if(v7 != NULL && v7->now_ms != NULL) return (uint64_t)v7->now_ms();
    return g_app.now_ms;
}

static void toast_set(const char *msg)
{
    qeaf_copy_trunc(g_app.toast, msg, (int)sizeof(g_app.toast));
    g_app.toast_until = app_now_ms() + 1800u;
}

static const char *lang_name(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY: return "PYTHON";
    case QEAF_LANG_C: return "C/C++";
    case QEAF_LANG_HTML: return "HTML";
    case QEAF_LANG_CSS: return "CSS";
    case QEAF_LANG_JS: return "JS";
    case QEAF_LANG_RS: return "RUST";
    default: return "TEXT";
    }
}

static const char *lang_tag(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY: return "PY";
    case QEAF_LANG_C: return "C";
    case QEAF_LANG_HTML: return "HTML";
    case QEAF_LANG_CSS: return "CSS";
    case QEAF_LANG_JS: return "JS";
    case QEAF_LANG_RS: return "RS";
    default: return "TXT";
    }
}

static uint16_t role_colour(uint8_t role)
{
    switch(role) {
    case QEAF_HL_KEY: return TH_C_KEYWORD;
    case QEAF_HL_STR: return TH_C_STRING;
    case QEAF_HL_CMT: return TH_C_COMMENT;
    case QEAF_HL_NUM: return TH_C_NUMBER;
    case QEAF_HL_PRE: return TH_C_PRE;
    case QEAF_HL_TAG: return TH_C_TAG;
    case QEAF_HL_ATTR: return TH_C_ATTR;
    case QEAF_HL_PROP: return TH_C_PROP;
    default: return TH_C_FG;
    }
}

/* 2612 -> "2.5 KB". Integer maths only: the module has no float and the
 * printf that would do it is not linked. */
static int append_size(char *buf, int cap, int p, int bytes)
{
    int tenths;

    if(bytes < 1024) {
        p = qeaf_append_int(buf, cap, p, bytes);
        return qeaf_append_str(buf, cap, p, " B");
    }
    tenths = (bytes * 10) / 1024;
    p = qeaf_append_int(buf, cap, p, tenths / 10);
    p = qeaf_append_str(buf, cap, p, ".");
    p = qeaf_append_int(buf, cap, p, tenths % 10);
    return qeaf_append_str(buf, cap, p, " KB");
}

/* ---- chrome ----------------------------------------------------------- */

/* One tonal chip per language in a project card. Six chips always fit left
 * of the delete button, so they never need wrapping. */
static void draw_lang_chips(const qeaf_app_api_v6 *api, int x, int y,
                            unsigned int langs)
{
    int lang;
    int h = qf_ui_line_h(ui_px(16), 1) + 17;
    for(lang = 1; lang <= QEAF_LANG_RS; lang++) {
        const char *tag;
        int w;
        if(!(langs & (1u << (unsigned)lang))) continue;
        tag = lang_tag(lang);
        w = text_w(tag, 16, QEAF_TEXT_WEIGHT_BOLD) + 28;
        (void)api->fill_rounded_rect(x, y, w, h, h / 2, TH_C_SOFT);
        ui_text_centered(api, x, y, w, h, tag, 16,
                         QEAF_TEXT_WEIGHT_BOLD, TH_C_ACCENT_INK, TH_C_SOFT);
        x += w + 10;
    }
}

static void draw_back_icon(const qeaf_app_api_v6 *api, int bx, int by,
                           uint16_t fg, uint16_t bg)
{
    int cy = by + 28;

    (void)api->fill_rounded_rect(bx, by, 56, 56, 28, bg);
    (void)api->fill_rounded_rect(bx + 18, cy - 3, 22, 6, 3, fg);
    (void)api->fill_rounded_rect(bx + 18, cy - 9, 14, 4, 2, fg);
    (void)api->fill_rounded_rect(bx + 14, cy - 6, 10, 4, 2, fg);
    (void)api->fill_rounded_rect(bx + 10, cy - 3, 10, 6, 3, fg);
    (void)api->fill_rounded_rect(bx + 14, cy + 2, 10, 4, 2, fg);
    (void)api->fill_rounded_rect(bx + 18, cy + 5, 14, 4, 2, fg);
}

static void draw_app_bar(const qeaf_app_api_v6 *api, const char *title,
                         const char *subtitle, int title_x, int max_w)
{
    (void)api->fill_rounded_rect(0, TH_APPBAR_Y, TH_W, TH_APPBAR_H, 0,
                                 TH_C_PANEL);
    (void)api->fill_rounded_rect(0, TH_APPBAR_Y + TH_APPBAR_H - 1, TH_W, 1, 0,
                                 TH_C_BORDER);
    ui_text_fit(api, title_x, TH_APPBAR_Y + 10, title, 24,
                QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_PANEL, max_w);
    ui_text_fit(api, title_x, TH_APPBAR_Y + 61, subtitle, 16,
                QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_PANEL, max_w);
}

static void draw_pill(const qeaf_app_api_v6 *api, int x, int y, int w, int h,
                      const char *label, uint32_t size, uint16_t fg,
                      uint16_t bg)
{
    (void)api->fill_rounded_rect(x, y, w, h, h / 2, bg);
    ui_text_centered(api, x, y, w, h, label, size,
                     QEAF_TEXT_WEIGHT_BOLD, fg, bg);
}

/* ---- screen: project list --------------------------------------------- */

#define BADGE_W 120
#define BADGE_H 44

static int badge_x(void)
{
    return TH_W - 32 - BADGE_W;
}

static int delete_x(void)
{
    return TH_CARD_X + TH_CARD_W - TH_DELETE_W - 24;
}

static int delete_y(int index)
{
    return TH_CARD_Y(index) + TH_CARD_H - TH_DELETE_H - 24;
}

static void draw_card(const qeaf_app_api_v6 *api, int index)
{
    const store_entry_t *e = &g_app.store.entries[index];
    int y = TH_CARD_Y(index);
    char meta[64];
    int p = 0;
    int armed = (g_app.confirm_del == index);
    uint16_t del_bg = armed ? TH_C_ERROR : TH_C_ERROR_SOFT;
    uint16_t del_fg = armed ? TH_C_ON_ACCENT : TH_C_ERROR;

    (void)api->draw_elevation(TH_CARD_X, y, TH_CARD_W, TH_CARD_H, 24,
                              QEAF_ELEVATION_LOW);
    /* 1 px outline drawn as a border-coloured rounded rect with the white
     * surface inset by one: the API has fills, not strokes. */
    (void)api->fill_rounded_rect(TH_CARD_X, y, TH_CARD_W, TH_CARD_H, 24,
                                 TH_C_BORDER);
    (void)api->fill_rounded_rect(TH_CARD_X + 1, y + 1, TH_CARD_W - 2,
                                 TH_CARD_H - 2, 23, TH_C_PANEL);

    ui_text_fit(api, TH_CARD_X + 28, y + 20, e->name, 28,
                QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_PANEL,
                TH_CARD_W - 28 - TH_DELETE_W - 24 - 8);

    p = qeaf_append_int(meta, (int)sizeof(meta), p, e->files);
    p = qeaf_append_str(meta, (int)sizeof(meta), p, " files  -  ");
    (void)append_size(meta, (int)sizeof(meta), p, e->bytes);
    ui_text(api, TH_CARD_X + 28, y + 73, meta, 16,
            QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_PANEL);

    draw_lang_chips(api, TH_CARD_X + 28, y + 116, e->langs);

    (void)api->fill_rounded_rect(delete_x(), delete_y(index), TH_DELETE_W,
                                 TH_DELETE_H, 18, del_bg);
    ui_text_centered(api, delete_x(), delete_y(index), TH_DELETE_W,
                     TH_DELETE_H, armed ? "SURE?" : "DEL", 16,
                     QEAF_TEXT_WEIGHT_BOLD, del_fg, del_bg);
}

static int new_button_y(void)
{
    return TH_CARD_Y(g_app.store.count) + 8;
}

static void draw_list(const qeaf_app_api_v6 *api)
{
    char sub[64];
    int p = 0, i, by;

    p = qeaf_append_int(sub, (int)sizeof(sub), p, g_app.store.count);
    p = qeaf_append_str(sub, (int)sizeof(sub), p,
                        g_app.store.disk ? " projects  -  saved to device"
                                         : " projects  -  session only");
    draw_app_bar(api, "Projects", sub, 32, badge_x() - 8 - 32);

    draw_pill(api, badge_x(), TH_APPBAR_Y + 34, BADGE_W, BADGE_H,
              store_mode(&g_app.store), 16,
              g_app.store.disk ? TH_C_ACCENT_INK : TH_C_WARN,
              g_app.store.disk ? TH_C_ACCENT_SOFT : TH_C_WARN_SOFT);

    for(i = 0; i < g_app.store.count; i++) draw_card(api, i);

    by = new_button_y();
    (void)api->draw_elevation(TH_CARD_X, by, TH_CARD_W, TH_NEW_BTN_H, 26,
                              QEAF_ELEVATION_MEDIUM);
    (void)api->fill_rounded_rect(TH_CARD_X, by, TH_CARD_W, TH_NEW_BTN_H, 26,
                                 TH_C_ACCENT);
    {
        int size = ui_px(20);
        int tw = text_w("NEW PROJECT", 20, QEAF_TEXT_WEIGHT_BOLD);
        int lh = qf_ui_line_h(size, 1);
        int gx = TH_CARD_X + (TH_CARD_W - (24 + 12 + tw)) / 2;
        int ty = by + (TH_NEW_BTN_H - lh) / 2;
        int cy = by + TH_NEW_BTN_H / 2;
        (void)api->fill_rounded_rect(gx, cy - 3, 24, 6, 3, TH_C_ON_ACCENT);
        (void)api->fill_rounded_rect(gx + 9, cy - 12, 6, 24, 3,
                                     TH_C_ON_ACCENT);
        qf_text(api, gx + 36, ty, size, 1, "NEW PROJECT", TH_C_ON_ACCENT,
                TH_C_ACCENT);
    }

    ui_text(api, TH_CARD_X, by + TH_NEW_BTN_H + 24,
            g_app.store.disk ? "each project is one .qep file under"
                             : "disk storage needs ABI v7/v8 permissions:",
            16, QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_BG);
    ui_text(api, TH_CARD_X, by + TH_NEW_BTN_H + 48,
            g_app.store.disk ? "apps/codeeditor/projects"
                             : "edits last until the app closes",
            16, QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_BG);

    if(g_app.error[0] != '\0')
        ui_text(api, TH_CARD_X, by + TH_NEW_BTN_H + 84, g_app.error, 16,
                QEAF_TEXT_WEIGHT_BOLD, TH_C_ERROR, TH_C_BG);
}

/* ---- screen: new project ---------------------------------------------- */

static int chip_x(int i)
{
    return TH_FIELD_X + i * (TH_CHIP_W + TH_CHIP_GAP);
}

static const int k_chip_langs[TH_CHIP_N] = {
    QEAF_LANG_PY, QEAF_LANG_C, QEAF_LANG_HTML,
    QEAF_LANG_CSS, QEAF_LANG_JS, QEAF_LANG_RS
};

static int name_sel_range(int *lo, int *hi)
{
    int a, b, len = qeaf_strlen(g_app.new_name);
    if(g_app.sel_field != SEL_NAME) return 0;
    a = g_app.name_sel_a;
    b = g_app.name_sel_b;
    if(a < 0 || b < 0 || a == b) return 0;
    if(a > b) {
        int t = a;
        a = b;
        b = t;
    }
    if(a < 0) a = 0;
    if(b > len) b = len;
    if(b <= a) return 0;
    *lo = a;
    *hi = b;
    return 1;
}

static void draw_name_part(const qeaf_app_api_v6 *api, int start, int end,
                           int ty, int size, int adv, uint16_t fg, uint16_t bg)
{
    char tmp[STORE_NAME_MAX];
    int n = 0, i;
    if(start < 0) start = 0;
    if(end < start) return;
    for(i = start; i < end && n < (int)sizeof(tmp) - 1; i++)
        tmp[n++] = g_app.new_name[i];
    tmp[n] = '\0';
    if(n == 0) return;
    qf_mono_text(api, TH_FIELD_X + 24 + start * adv, ty, size, tmp, fg, bg);
}

static void draw_name_field(const qeaf_app_api_v6 *api)
{
    int size = name_size();
    int adv = name_adv();
    int lh = qf_mono_line_h(size);
    int ty = TH_FIELD_Y + (TH_FIELD_H - lh) / 2;
    int len = qeaf_strlen(g_app.new_name);
    int lo, hi;
    int focused = g_app.ime_open && g_app.ime_target == TARGET_NAME;
    uint16_t edge = focused ? TH_C_ACCENT : TH_C_BORDER;

    (void)api->fill_rounded_rect(TH_FIELD_X, TH_FIELD_Y, TH_FIELD_W,
                                 TH_FIELD_H, 20, edge);
    (void)api->fill_rounded_rect(TH_FIELD_X + 2, TH_FIELD_Y + 2,
                                 TH_FIELD_W - 4, TH_FIELD_H - 4, 18,
                                 TH_C_PANEL);
    if(len == 0) {
        qf_mono_text(api, TH_FIELD_X + 24, ty, size, "untitled",
                     TH_C_FAINT, TH_C_PANEL);
        return;
    }
    if(name_sel_range(&lo, &hi)) {
        draw_name_part(api, 0, lo, ty, size, adv, TH_C_FG, TH_C_PANEL);
        draw_name_part(api, lo, hi, ty, size, adv, TH_C_ACCENT_INK, TH_C_SEL);
        draw_name_part(api, hi, len, ty, size, adv, TH_C_FG, TH_C_PANEL);
    } else {
        int cur = g_app.name_cur;
        draw_name_part(api, 0, len, ty, size, adv, TH_C_FG, TH_C_PANEL);
        if(cur < 0) cur = 0;
        if(cur > len) cur = len;
        (void)api->fill_rounded_rect(TH_FIELD_X + 24 + cur * adv + 1,
                                     ty + 5, 3, lh - 10, 1, TH_C_CARET);
    }
}

static void draw_new(const qeaf_app_api_v6 *api)
{
    int i;

    draw_app_bar(api, "New project", "name it, pick a language", 88,
                 TH_W - 88 - 32);
    draw_back_icon(api, 16, TH_APPBAR_Y + 28, TH_C_FG, TH_C_KEY);

    ui_text(api, TH_FIELD_X, TH_FIELD_Y - 36, "NAME", 16,
            QEAF_TEXT_WEIGHT_BOLD, TH_C_DIM, TH_C_BG);
    draw_name_field(api);

    ui_text(api, TH_FIELD_X, TH_CHIP_Y - 36, "LANGUAGE", 16,
            QEAF_TEXT_WEIGHT_BOLD, TH_C_DIM, TH_C_BG);

    for(i = 0; i < TH_CHIP_N; i++) {
        int sel = (k_chip_langs[i] == g_app.new_lang);
        uint16_t bg = sel ? TH_C_ACCENT : TH_C_SOFT;
        uint16_t fg = sel ? TH_C_ON_ACCENT : TH_C_DIM;
        (void)api->fill_rounded_rect(chip_x(i), TH_CHIP_Y, TH_CHIP_W,
                                     TH_CHIP_H, 20, bg);
        ui_text_centered(api, chip_x(i), TH_CHIP_Y, TH_CHIP_W, TH_CHIP_H,
                         lang_tag(k_chip_langs[i]), 20,
                         QEAF_TEXT_WEIGHT_BOLD, fg, bg);
    }

    (void)api->draw_elevation(TH_FIELD_X, TH_CREATE_Y, TH_FIELD_W,
                              TH_CREATE_H, 26, QEAF_ELEVATION_MEDIUM);
    draw_pill(api, TH_FIELD_X, TH_CREATE_Y, TH_FIELD_W, TH_CREATE_H, "CREATE",
              20, TH_C_ON_ACCENT, TH_C_ACCENT);

    if(g_app.error[0] != '\0')
        ui_text(api, TH_FIELD_X, TH_CREATE_Y - 36, g_app.error, 16,
                QEAF_TEXT_WEIGHT_BOLD, TH_C_ERROR, TH_C_BG);

    ui_text_fit(api, TH_FIELD_X, TH_CREATE_Y + TH_CREATE_H + 28,
                "Tap NAME to type, Enter OK",
                16, QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_BG,
                TH_W - 2 * TH_FIELD_X);
}

/* ---- screen: editor --------------------------------------------------- */

static int tab_width(const qeaf_editor_t *ed)
{
    int w = (TH_W - 32 - (ed->count - 1) * 8) / ed->count;
    if(w > 200) w = 200;
    return w;
}

static int tab_x(const qeaf_editor_t *ed, int index)
{
    return 16 + index * (tab_width(ed) + 8);
}

static void draw_tabs(const qeaf_app_api_v6 *api)
{
    int i, w = tab_width(&g_app.ed);
    int y = TH_TABS_Y + 10;
    int h = TH_TABS_H - 20;

    for(i = 0; i < g_app.ed.count; i++) {
        int active = (i == g_app.ed.active);
        uint16_t bg = active ? TH_C_ACCENT_SOFT : TH_C_SOFT;
        uint16_t fg = active ? TH_C_ACCENT_INK : TH_C_DIM;
        (void)api->fill_rounded_rect(tab_x(&g_app.ed, i), y, w, h, 16, bg);
        if(active)
            (void)api->fill_rounded_rect(tab_x(&g_app.ed, i) + 16, y + h - 4,
                                         w - 32, 4, 2, TH_C_ACCENT);
        ui_text_centered(api, tab_x(&g_app.ed, i), y, w, h,
                         g_app.ed.files[i].ext, 16, QEAF_TEXT_WEIGHT_BOLD,
                         fg, bg);
    }
}

static int editor_sel_range(int *lo, int *hi)
{
    if(g_app.sel_field != SEL_EDITOR) return 0;
    if(!qeaf_buffer_has_sel(&g_app.ed.buf)) return 0;
    qeaf_buffer_sel_range(&g_app.ed.buf, lo, hi);
    return *hi > *lo;
}

static void draw_runs(const qeaf_app_api_v6 *api, const char *text,
                      const uint8_t *roles, int start, int len, int y,
                      int skip, uint16_t bg, int sel_lo, int sel_hi)
{
    char run[64];
    qeaf_editor_t *ed = &g_app.ed;
    int limit, i, cell;

    if(skip < 0) skip = 0;
    limit = skip + ed->cols;
    if(limit > len) limit = len;
    cell = ed->cell_w;

    i = skip;
    while(i < limit) {
        int abs = start + i;
        uint8_t role = roles[abs];
        int selected = sel_lo >= 0 && abs >= sel_lo && abs < sel_hi;
        uint16_t cbg = selected ? TH_C_SEL : bg;
        int n = 0, j = i;
        while(j < limit && roles[start + j] == role &&
              n < (int)sizeof(run) - 1 &&
              (sel_lo >= 0 && start + j >= sel_lo && start + j < sel_hi) ==
                  selected) {
            run[n++] = text[start + j];
            j++;
        }
        run[n] = '\0';
        if(n == 0) break;
        qf_mono_text(api, ed->text_x + (i - skip) * cell, y, code_size(), run,
                     role_colour(role), cbg);
        i = j;
    }
}

static void draw_editor_text(const qeaf_app_api_v6 *api)
{
    const char *text = qeaf_buffer_text(&g_app.ed.buf);
    const uint8_t *roles = ed_roles(&g_app.ed);
    qeaf_editor_t *ed = &g_app.ed;
    int cur_line = ed_line(ed);
    int cur_col = ed_col(ed);
    int lines = ed_line_count(ed);
    int sel_lo = -1, sel_hi = -1;
    int has_sel = editor_sel_range(&sel_lo, &sel_hi);
    int text_off = (ed->line_h - qf_mono_line_h(code_size())) / 2;
    int gnum_off = (ed->line_h - qf_ui_line_h(ui_px(16), 0)) / 2;
    int i;

    (void)api->fill_rounded_rect(0, TH_EDIT_Y, TH_W, TH_EDIT_H, 0, TH_C_PANEL);
    (void)api->fill_rounded_rect(0, TH_EDIT_Y, ed->gutter_w, TH_EDIT_H, 0,
                                 TH_C_GUTTER);
    (void)api->fill_rounded_rect(ed->gutter_w - 1, TH_EDIT_Y, 1, TH_EDIT_H, 0,
                                 TH_C_BORDER);

    for(i = 0; i < ed->rows; i++) {
        int line = ed->scroll_line + i;
        int y = TH_EDIT_Y + i * ed->line_h;
        int start, len;
        uint16_t line_bg;
        char num[8];

        if(line >= lines) break;
        start = ed_line_start(text, line);
        len = ed_line_length(text, start);
        line_bg = (line == cur_line) ? TH_C_LINEHL : TH_C_PANEL;

        if(line == cur_line)
            (void)api->fill_rounded_rect(0, y, TH_W, ed->line_h, 0, line_bg);

        (void)qeaf_int_str(line + 1, num);
        ui_text(api, ed->gutter_w - 10 - text_w(num, 16, 0), y + gnum_off,
                num, 16, QEAF_TEXT_WEIGHT_REGULAR,
                (line == cur_line) ? TH_C_DIM : TH_C_FAINT,
                (line == cur_line) ? line_bg : TH_C_GUTTER);

        draw_runs(api, text, roles, start, len, y + text_off, ed->scroll_col,
                  line_bg, has_sel ? sel_lo : -1, has_sel ? sel_hi : -1);

        if(line == cur_line && !has_sel) {
            int cx = ed->text_x + (cur_col - ed->scroll_col) * ed->cell_w;
            if(cur_col >= ed->scroll_col &&
               cur_col <= ed->scroll_col + ed->cols)
                (void)api->fill_rounded_rect(cx, y + 3, 3, ed->line_h - 6, 1,
                                             TH_C_CARET);
        }
    }
}

static int ui_step_down(int size)
{
    if(size > 24) return 24;
    if(size > 20) return 20;
    if(size > 16) return 16;
    return 12;
}

static void draw_toolbar(const qeaf_app_api_v6 *api)
{
    int i;
    g_app.bar_count = tb_layout(g_app.bar, TB_BAR_KEYS);
    for(i = 0; i < g_app.bar_count; i++) {
        int run_key = (g_app.bar[i].kind == TB_RUN);
        uint16_t bg = run_key ? TH_C_ACCENT : TH_C_KEY;
        uint16_t fg = run_key ? TH_C_ON_ACCENT : TH_C_FG;
        int size = ui_px(16);
        int w = g_app.bar[i].w;
        while(size > 12 &&
              qf_text_w(size, 1, g_app.bar[i].label) > w - 8)
            size = ui_step_down(size);
        (void)api->fill_rounded_rect(g_app.bar[i].x, g_app.bar[i].y,
                                     w, g_app.bar[i].h, 14, bg);
        qf_text_centered(api, g_app.bar[i].x, g_app.bar[i].y,
                         w, g_app.bar[i].h, size, 1, g_app.bar[i].label,
                         fg, bg);
    }
}

static void draw_handle(const qeaf_app_api_v6 *api, int x, int y)
{
    (void)api->fill_rounded_rect(x - 10, y - 10, 20, 20, 10, TH_C_ACCENT);
    (void)api->fill_rounded_rect(x - 4, y - 4, 8, 8, 4, TH_C_ON_ACCENT);
}

static int handle_pos(int which, int *hx, int *hy)
{
    int lo, hi;
    if(g_app.sel_field == SEL_EDITOR && editor_sel_range(&lo, &hi)) {
        int x, y;
        int pos = (which == DRAG_LO) ? lo : hi;
        if(!ed_pos_xy(&g_app.ed, pos, &x, &y)) return 0;
        *hx = x;
        *hy = y + g_app.ed.line_h;
        return 1;
    }
    if(g_app.sel_field == SEL_NAME && name_sel_range(&lo, &hi)) {
        int adv = name_adv();
        int pos = (which == DRAG_LO) ? lo : hi;
        *hx = TH_FIELD_X + 24 + pos * adv;
        *hy = TH_FIELD_Y + TH_FIELD_H;
        return 1;
    }
    return 0;
}

static void draw_selection_handles(const qeaf_app_api_v6 *api)
{
    int x, y;
    if(handle_pos(DRAG_LO, &x, &y)) draw_handle(api, x, y);
    if(handle_pos(DRAG_HI, &x, &y)) draw_handle(api, x, y);
}

static void ctx_rect(int *x, int *y, int *w, int *h)
{
    int tw = CTX_BUTTONS * CTX_BTN_W + (CTX_BUTTONS - 1) * CTX_BTN_GAP;
    int th = CTX_BTN_H;
    int px = g_app.ctx_x - tw / 2;
    int py = g_app.ctx_y - th - 28;
    if(px < 16) px = 16;
    if(px + tw > TH_W - 16) px = TH_W - 16 - tw;
    if(py < 56) py = g_app.ctx_y + 60;
    if(py + th > TH_KEYBAR_Y - 4) py = TH_KEYBAR_Y - 4 - th;
    if(py < 56) py = 56;
    *x = px;
    *y = py;
    *w = tw;
    *h = th;
}

static int ctx_hit(int x, int y)
{
    int rx, ry, rw, rh, i;
    if(!g_app.ctx_show) return -1;
    ctx_rect(&rx, &ry, &rw, &rh);
    if(y < ry || y >= ry + rh) return -1;
    for(i = 0; i < CTX_BUTTONS; i++) {
        int bx = rx + i * (CTX_BTN_W + CTX_BTN_GAP);
        if(x >= bx && x < bx + CTX_BTN_W) return i;
    }
    return -1;
}

static void draw_context(const qeaf_app_api_v6 *api)
{
    static const char labels[CTX_BUTTONS][8] = {
        "CUT", "COPY", "PASTE", "ALL"
    };
    int rx, ry, rw, rh, i;

    if(!g_app.ctx_show || g_app.sel_field == SEL_NONE) return;
    ctx_rect(&rx, &ry, &rw, &rh);
    (void)api->draw_elevation(rx, ry, rw, rh, 18, QEAF_ELEVATION_MEDIUM);
    (void)api->fill_rounded_rect(rx, ry, rw, rh, 18, TH_C_BORDER);
    (void)api->fill_rounded_rect(rx + 1, ry + 1, rw - 2, rh - 2, 17,
                                 TH_C_PANEL);
    for(i = 0; i < CTX_BUTTONS; i++) {
        int bx = rx + i * (CTX_BTN_W + CTX_BTN_GAP);
        int bw = CTX_BTN_W;
        if(i == CTX_BUTTONS - 1) bw = rx + rw - bx;
        (void)api->fill_rounded_rect(bx + 4, ry + 4, bw - 8, rh - 8, 12,
                                     TH_C_SOFT);
        ui_text_centered(api, bx, ry, bw, rh, labels[i], 16,
                         QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_SOFT);
    }
}

static void draw_console(const qeaf_app_api_v6 *api)
{
    int i, y, row_h = qf_ui_line_h(ui_px(16), 0) + 5;
    int bottom = TH_CON_Y + TH_CON_H - 40;
    int cw = text_w("CLOSE", 16, QEAF_TEXT_WEIGHT_BOLD) + 32;
    int cx = TH_W - 48 - cw;
    int ch = qf_ui_line_h(ui_px(16), 1) + 17;

    (void)api->draw_elevation(16, TH_CON_Y, TH_W - 32, TH_CON_H, 28,
                              QEAF_ELEVATION_HIGH);
    (void)api->fill_rounded_rect(16, TH_CON_Y, TH_W - 32, TH_CON_H, 28,
                                 TH_C_PANEL);

    (void)api->fill_rounded_rect(48, TH_CON_Y + 30, 12, 12, 6, TH_C_ACCENT);
    ui_text(api, 70, TH_CON_Y + 21, "RUN", 24, QEAF_TEXT_WEIGHT_BOLD,
            TH_C_ACCENT_INK, TH_C_PANEL);
    ui_text(api, 70 + text_w("RUN", 24, QEAF_TEXT_WEIGHT_BOLD) + 16,
            TH_CON_Y + 28, ed_name(&g_app.ed), 16, QEAF_TEXT_WEIGHT_REGULAR,
            TH_C_DIM, TH_C_PANEL);

    (void)api->fill_rounded_rect(cx, TH_CON_Y + 18, cw, ch, 16,
                                 TH_C_ACCENT_SOFT);
    ui_text_centered(api, cx, TH_CON_Y + 18, cw, ch, "CLOSE", 16,
                     QEAF_TEXT_WEIGHT_BOLD, TH_C_ACCENT_INK, TH_C_ACCENT_SOFT);

    (void)api->fill_rounded_rect(48, TH_CON_Y + 84, TH_W - 96, 1, 0,
                                 TH_C_BORDER);

    y = TH_CON_TEXT_Y;
    for(i = 0; i < g_app.report.count; i++) {
        const char *row = g_app.report.rows[i];
        uint16_t col = TH_C_FG;
        if(strncmp(row, "run ", 4) == 0) col = TH_C_ACCENT;
        else if(strncmp(row, "DEMO", 4) == 0) col = TH_C_WARN;
        else if(strncmp(row, "brackets: balanced", 18) == 0) col = TH_C_DIM;
        else if(strncmp(row, "strings: closed", 15) == 0) col = TH_C_DIM;
        else if(strncmp(row, "brackets:", 9) == 0) col = TH_C_ERROR;
        else if(strncmp(row, "strings:", 8) == 0) col = TH_C_ERROR;
        else if(strncmp(row, "demo output skipped", 19) == 0) col = TH_C_FAINT;
        if(y + row_h > bottom) break;
        ui_text(api, 48, y, row, 16, QEAF_TEXT_WEIGHT_REGULAR, col,
                TH_C_PANEL);
        y += row_h;
    }

    ui_text(api, 48, TH_CON_Y + TH_CON_H - 36,
            "no interpreter on this runtime: checks only", 16,
            QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_PANEL);
}

static void draw_toast(const qeaf_app_api_v6 *api)
{
    int tw, x, y, th;
    if(g_app.toast[0] == '\0') return;
    tw = text_w(g_app.toast, 16, QEAF_TEXT_WEIGHT_BOLD) + 40;
    th = qf_ui_line_h(ui_px(16), 1) + 21;
    x = (TH_W - tw) / 2;
    if(g_app.screen == SC_LIST) y = TH_H - 120;
    else y = TH_KEYBAR_Y - 72;
    (void)api->draw_elevation(x, y, tw, th, 14, QEAF_ELEVATION_LOW);
    (void)api->fill_rounded_rect(x, y, tw, th, 14, TH_C_SNACK);
    ui_text_centered(api, x, y, tw, th, g_app.toast, 16,
                     QEAF_TEXT_WEIGHT_BOLD, TH_C_ON_ACCENT, TH_C_SNACK);
}

static void draw_edit(const qeaf_app_api_v6 *api)
{
    char sub[64];
    int p = 0;

    p = qeaf_append_str(sub, (int)sizeof(sub), p, ed_name(&g_app.ed));
    p = qeaf_append_str(sub, (int)sizeof(sub), p, "  -  Ln ");
    p = qeaf_append_int(sub, (int)sizeof(sub), p, ed_line(&g_app.ed) + 1);
    p = qeaf_append_str(sub, (int)sizeof(sub), p, ", Col ");
    (void)qeaf_append_int(sub, (int)sizeof(sub), p, ed_col(&g_app.ed) + 1);

    (void)api->fill_rounded_rect(0, TH_APPBAR_Y, TH_W, TH_APPBAR_H, 0,
                                 TH_C_PANEL);
    (void)api->fill_rounded_rect(0, TH_APPBAR_Y + TH_APPBAR_H - 1, TH_W, 1, 0,
                                 TH_C_BORDER);
    draw_back_icon(api, 16, TH_APPBAR_Y + 28, TH_C_FG, TH_C_KEY);

    ui_text(api, 88, TH_APPBAR_Y + 10, "Code Editor", 24,
            QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_PANEL);
    ui_text_fit(api, 88, TH_APPBAR_Y + 61, sub, 16, QEAF_TEXT_WEIGHT_REGULAR,
                TH_C_DIM, TH_C_PANEL, TH_W - 32 - 150 - 8 - 88);

    draw_pill(api, TH_W - 32 - 150, TH_APPBAR_Y + 30, 150, 52,
              lang_name(ed_lang(&g_app.ed)), 16, TH_C_ACCENT_INK,
              TH_C_ACCENT_SOFT);

    (void)api->fill_rounded_rect(0, TH_TABS_Y, TH_W, TH_TABS_H, 0, TH_C_PANEL);
    draw_tabs(api);
    draw_editor_text(api);

    (void)api->fill_rounded_rect(0, TH_KEYBAR_Y, TH_W, TH_KEYBAR_H, 0,
                                 TH_C_PANEL);
    (void)api->fill_rounded_rect(0, TH_KEYBAR_Y, TH_W, 1, 0, TH_C_BORDER);
    draw_toolbar(api);
    (void)api->fill_rounded_rect(0, TH_KB_Y, TH_W, TH_H - TH_KB_Y, 0, TH_C_BG);
    ui_text_fit(api, TH_FIELD_X, TH_KB_Y + 18,
                "Tap code for OS keyboard",
                16, QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_BG,
                TH_W - 2 * TH_FIELD_X);
}

/* ---- render ----------------------------------------------------------- */

static void render(const qeaf_app_api_v6 *api)
{
    if(api == NULL) return;

    (void)api->fill_rounded_rect(0, 0, TH_W, TH_H, 0, TH_C_BG);

    if(g_app.screen == SC_LIST) {
        draw_list(api);
        draw_toast(api);
        return;
    }
    if(g_app.screen == SC_NEW) {
        draw_new(api);
        draw_selection_handles(api);
        draw_context(api);
        draw_toast(api);
        return;
    }

    g_app.bar_count = tb_layout(g_app.bar, TB_BAR_KEYS);
    draw_edit(api);
    draw_selection_handles(api);
    draw_context(api);
    if(g_app.console) draw_console(api);
    draw_toast(api);
}

/* ---- clipboard, selection and context actions ------------------------- */

static int name_char_ok(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ';
}

static int app_copy_range(const char *text, int lo, int hi)
{
    int n = hi - lo;
    if(n <= 0) return 0;
    if(n > QEAF_CODE_LEN) n = QEAF_CODE_LEN;
    memcpy(g_clip_buf, text + lo, (size_t)n);
    g_clip_buf[n] = '\0';
    return qeaf_clip_set_text(g_app.api, g_clip_buf) == 0;
}

static int app_clip_read(void)
{
    int kind = qeaf_clip_peek(g_app.api, QEAF_CLIP_TEXT, g_clip_buf,
                              sizeof(g_clip_buf));
    if(kind <= 0)
        kind = qeaf_clip_peek(g_app.api, QEAF_CLIP_URI, g_clip_buf,
                              sizeof(g_clip_buf));
    if(kind <= 0)
        kind = qeaf_clip_peek(g_app.api, 0, g_clip_buf, sizeof(g_clip_buf));
    return kind > 0 && g_clip_buf[0] != '\0';
}

static void name_delete_range(int lo, int hi)
{
    int len = qeaf_strlen(g_app.new_name);
    if(lo < 0) lo = 0;
    if(hi > len) hi = len;
    if(hi <= lo) return;
    memmove(g_app.new_name + lo, g_app.new_name + hi,
            (size_t)(len - hi + 1));
    g_app.name_cur = lo;
}

static int name_insert_filtered(const char *s)
{
    char tmp[STORE_NAME_MAX];
    int n = 0, i, len = qeaf_strlen(g_app.new_name), cur;
    int lo, hi;

    if(s == NULL) return 0;
    if(name_sel_range(&lo, &hi)) {
        name_delete_range(lo, hi);
        len = qeaf_strlen(g_app.new_name);
    }
    cur = g_app.name_cur;
    if(cur < 0) cur = 0;
    if(cur > len) cur = len;
    for(i = 0; s[i] != '\0' && n < NAME_LEN_MAX; i++) {
        if(name_char_ok(s[i])) tmp[n++] = s[i];
    }
    tmp[n] = '\0';
    if(n == 0) return 0;
    if(len + n > NAME_LEN_MAX) n = NAME_LEN_MAX - len;
    if(n <= 0) return 0;
    memmove(g_app.new_name + cur + n, g_app.new_name + cur,
            (size_t)(len - cur + 1));
    memcpy(g_app.new_name + cur, tmp, (size_t)n);
    g_app.name_cur = cur + n;
    return n;
}

static void name_set_from_text(const char *s)
{
    char tmp[STORE_NAME_MAX];
    int n = 0, i;
    for(i = 0; s != NULL && s[i] != '\0' && n < NAME_LEN_MAX; i++) {
        if(name_char_ok(s[i])) tmp[n++] = s[i];
    }
    tmp[n] = '\0';
    qeaf_copy_trunc(g_app.new_name, tmp, STORE_NAME_MAX);
    g_app.name_cur = n;
    g_app.name_sel_a = -1;
    g_app.name_sel_b = -1;
    g_app.sel_field = SEL_NONE;
    g_app.ctx_show = CTX_NONE;
}

static void clear_field_selection(void)
{
    if(g_app.sel_field == SEL_EDITOR) ed_clear_selection(&g_app.ed);
    g_app.name_sel_a = -1;
    g_app.name_sel_b = -1;
    g_app.sel_field = SEL_NONE;
    g_app.sel_drag = DRAG_NONE;
    g_app.ctx_show = CTX_NONE;
}

static void ctx_act(int action)
{
    int field = g_app.sel_field;
    int lo, hi, has;

    if(field == SEL_EDITOR) {
        const char *text = qeaf_buffer_text(&g_app.ed.buf);
        has = editor_sel_range(&lo, &hi);
        if(action == 0) { /* CUT */
            if(has && app_copy_range(text, lo, hi)) {
                (void)ed_delete_selection(&g_app.ed);
                toast_set("Cut");
                clear_field_selection();
            } else if(has) {
                toast_set("Clipboard unavailable");
            } else {
                toast_set("Nothing selected");
            }
        } else if(action == 1) { /* COPY */
            if(has && app_copy_range(text, lo, hi)) {
                toast_set("Copied");
                clear_field_selection();
            } else if(has) {
                toast_set("Clipboard unavailable");
            } else {
                toast_set("Nothing selected");
            }
        } else if(action == 2) { /* PASTE */
            if(app_clip_read()) {
                (void)ed_insert_text(&g_app.ed, g_clip_buf);
                toast_set("Pasted");
                clear_field_selection();
            } else {
                toast_set("Clipboard empty");
            }
        } else if(action == 3) { /* SELECT ALL */
            int len = qeaf_buffer_len(&g_app.ed.buf);
            if(len > 0) {
                ed_set_selection(&g_app.ed, 0, len);
                g_app.sel_field = SEL_EDITOR;
                g_app.ctx_show = CTX_EDITOR;
                g_app.ctx_x = TH_W / 2;
                g_app.ctx_y = TH_EDIT_Y + 180;
                toast_set("Selected all");
            } else {
                toast_set("Nothing to select");
            }
        }
        return;
    }

    if(field == SEL_NAME) {
        has = name_sel_range(&lo, &hi);
        if(action == 0) { /* CUT */
            if(has && app_copy_range(g_app.new_name, lo, hi)) {
                name_delete_range(lo, hi);
                toast_set("Cut");
                clear_field_selection();
            } else if(has) {
                toast_set("Clipboard unavailable");
            } else {
                toast_set("Nothing selected");
            }
        } else if(action == 1) { /* COPY */
            if(has && app_copy_range(g_app.new_name, lo, hi)) {
                toast_set("Copied");
                clear_field_selection();
            } else if(has) {
                toast_set("Clipboard unavailable");
            } else {
                toast_set("Nothing selected");
            }
        } else if(action == 2) { /* PASTE */
            if(app_clip_read()) {
                if(name_insert_filtered(g_clip_buf))
                    toast_set("Pasted");
                else
                    toast_set("No valid name text");
                clear_field_selection();
            } else {
                toast_set("Clipboard empty");
            }
        } else if(action == 3) { /* SELECT ALL */
            int len = qeaf_strlen(g_app.new_name);
            if(len > 0) {
                g_app.name_sel_a = 0;
                g_app.name_sel_b = len;
                g_app.name_cur = len;
                g_app.sel_field = SEL_NAME;
                g_app.ctx_show = CTX_NAME;
                g_app.ctx_x = TH_FIELD_X + TH_FIELD_W / 2;
                g_app.ctx_y = TH_FIELD_Y;
                toast_set("Selected all");
            } else {
                toast_set("Nothing to select");
            }
        }
        return;
    }
}

/* ---- system IME (OS keyboard) ----------------------------------------- */

static void ime_blur(void)
{
    if(g_app.ime_open) {
        qeaf_ime_cancel(g_app.api);
        g_app.ime_open = 0;
    }
    g_app.ime_target = TARGET_NONE;
}

static int ime_begin(int target)
{
    const char *initial = "";
    int id;

    if(g_app.ime_open) {
        if(g_app.ime_target == target) return 1;
        ime_blur();
    }
    if(target == TARGET_NAME) initial = g_app.new_name;
    id = qeaf_ime_request(g_app.api, QEAF_IME_TEXT, initial);
    if(id <= 0) {
        toast_set("System keyboard unavailable");
        return 0;
    }
    g_app.ime_open = 1;
    g_app.ime_target = target;
    return 1;
}

/* Returns 1 when the request completed/cancelled and a redraw is needed. */
static int ime_poll_once(void)
{
    char out[160];
    int r, target;

    if(!g_app.ime_open) return 0;
    out[0] = '\0';
    r = qeaf_ime_poll(g_app.api, out, sizeof(out));
    if(r == 0) return 0;
    target = g_app.ime_target;
    g_app.ime_open = 0;
    g_app.ime_target = TARGET_NONE;
    if(r == 1) {
        if(target == TARGET_NAME) {
            name_set_from_text(out);
        } else if(target == TARGET_EDITOR) {
            if(out[0] != '\0') {
                (void)ed_insert_text(&g_app.ed, out);
                toast_set("Inserted");
            }
            clear_field_selection();
        }
    }
    g_app.dirty = 1;
    return 1;
}

/* ---- project actions -------------------------------------------------- */

static void save_current(void)
{
    if(g_app.screen != SC_EDIT) return;
    if(g_app.open_name[0] == '\0') return;
    ed_sync(&g_app.ed);
    if(store_save(&g_app.store, g_app.open_name, &g_app.ed) != 0)
        qeaf_copy_trunc(g_app.error, "could not save", (int)sizeof(g_app.error));
}

static void open_project(const char *name)
{
    ime_blur();
    clear_field_selection();
    if(store_load(&g_app.store, name, &g_app.ed) != 0) {
        qeaf_copy_trunc(g_app.error, "could not open", (int)sizeof(g_app.error));
        return;
    }
    ed_load_active(&g_app.ed);
    qeaf_copy_trunc(g_app.open_name, name, STORE_NAME_MAX);
    g_app.screen = SC_EDIT;
    g_app.console = 0;
}

static void back_to_list(void)
{
    ime_blur();
    clear_field_selection();
    save_current();
    g_app.console = 0;
    g_app.screen = SC_LIST;
    g_app.confirm_del = -1;
    (void)store_refresh(&g_app.store);
}

static void create_project(void)
{
    char name[STORE_NAME_MAX];

    ime_blur();
    if(g_app.new_name[0] != '\0') {
        if(!store_name_valid(g_app.new_name)) {
            qeaf_copy_trunc(g_app.error, "name: letters, digits, - _",
                            (int)sizeof(g_app.error));
            return;
        }
        qeaf_copy_trunc(name, g_app.new_name, STORE_NAME_MAX);
    } else {
        store_next_name(&g_app.store, name);
    }

    ed_single(&g_app.ed, g_app.new_lang);
    editor_layout();
    if(store_save(&g_app.store, name, &g_app.ed) != 0) {
        qeaf_copy_trunc(g_app.error,
                        g_app.store.disk ? "could not write" : "RAM slots full",
                        (int)sizeof(g_app.error));
        return;
    }
    g_app.new_name[0] = '\0';
    g_app.name_cur = 0;
    g_app.name_sel_a = -1;
    g_app.name_sel_b = -1;
    clear_field_selection();
    qeaf_copy_trunc(g_app.open_name, name, STORE_NAME_MAX);
    g_app.screen = SC_EDIT;
    g_app.console = 0;
}

static void delete_project(int index)
{
    if(index < 0 || index >= g_app.store.count) return;
    if(store_remove(&g_app.store, g_app.store.entries[index].name) != 0)
        qeaf_copy_trunc(g_app.error, "could not delete",
                        (int)sizeof(g_app.error));
    g_app.confirm_del = -1;
}

static void run_check(void)
{
    ime_blur();
    clear_field_selection();
    check_run(&g_app.ed, &g_app.report);
    g_app.console = 1;
}

/* ---- input ------------------------------------------------------------ */

static int in_editor(int x, int y)
{
    (void)x;
    return y >= TH_EDIT_Y && y < TH_EDIT_Y + TH_EDIT_H;
}

static int in_name_field(int x, int y)
{
    return x >= TH_FIELD_X && x < TH_FIELD_X + TH_FIELD_W &&
           y >= TH_FIELD_Y && y < TH_FIELD_Y + TH_FIELD_H;
}

static int in_toolbar_area(int y)
{
    return y >= TH_KEYBAR_Y && y < TH_KEYBAR_Y + TH_KEYBAR_H;
}

static void name_type(char c)
{
    int n = qeaf_strlen(g_app.new_name);
    if(!name_char_ok(c) || n >= NAME_LEN_MAX) return;
    g_app.new_name[n] = c;
    g_app.new_name[n + 1] = '\0';
    g_app.name_cur = n + 1;
}

static void name_backspace(void)
{
    int n = qeaf_strlen(g_app.new_name);
    if(n > 0) {
        g_app.new_name[n - 1] = '\0';
        g_app.name_cur = n - 1;
    }
}

static void name_tap(int x)
{
    int adv = name_adv();
    int col = (x - (TH_FIELD_X + 24)) / adv;
    int len = qeaf_strlen(g_app.new_name);
    if(col < 0) col = 0;
    if(col > len) col = len;
    g_app.name_cur = col;
    clear_field_selection();
}

static void editor_drag_to(int which, int x, int y)
{
    qeaf_editor_t *ed = &g_app.ed;
    int lo, hi, off;

    if(!qeaf_buffer_has_sel(&ed->buf)) return;
    qeaf_buffer_sel_range(&ed->buf, &lo, &hi);
    off = ed_offset_at(ed, x, y);
    if(which == DRAG_LO) {
        lo = off;
        if(lo > hi) {
            int t = lo;
            lo = hi;
            hi = t;
            g_app.sel_drag = DRAG_HI;
        }
    } else {
        hi = off;
        if(hi < lo) {
            int t = hi;
            hi = lo;
            lo = t;
            g_app.sel_drag = DRAG_LO;
        }
    }
    ed_set_selection(ed, lo, hi);
}

static void name_drag_to(int which, int x)
{
    int adv = name_adv();
    int len = qeaf_strlen(g_app.new_name);
    int col = (x - (TH_FIELD_X + 24)) / adv;
    int lo, hi;

    if(col < 0) col = 0;
    if(col > len) col = len;
    if(!name_sel_range(&lo, &hi)) return;
    if(which == DRAG_LO) {
        lo = col;
        if(lo > hi) {
            int t = lo;
            lo = hi;
            hi = t;
            g_app.sel_drag = DRAG_HI;
        }
    } else {
        hi = col;
        if(hi < lo) {
            int t = hi;
            hi = lo;
            lo = t;
            g_app.sel_drag = DRAG_LO;
        }
    }
    g_app.name_sel_a = lo;
    g_app.name_sel_b = hi;
    g_app.sel_field = SEL_NAME;
    g_app.name_cur = hi;
}

static void apply_key(const qeaf_tb_key_t *key)
{
    qeaf_editor_t *ed = &g_app.ed;
    ime_blur();
    clear_field_selection();
    switch(key->kind) {
    case TB_TAB: ed_tab(ed); break;
    case TB_LEFT: ed_move_h(ed, -1); break;
    case TB_RIGHT: ed_move_h(ed, 1); break;
    case TB_UP: ed_move_v(ed, -1); break;
    case TB_DOWN: ed_move_v(ed, 1); break;
    case TB_UNDO: ed_undo(ed); break;
    case TB_DEL: ed_backspace(ed); break;
    case TB_ENTER: ed_enter(ed); break;
    case TB_RUN: run_check(); break;
    default: break;
    }
}

static void long_press_fire(void)
{
    if(g_app.screen == SC_EDIT && in_editor(g_app.down_x, g_app.down_y) &&
       !g_app.console) {
        int off;
        ime_blur();
        off = ed_offset_at(&g_app.ed, g_app.down_x, g_app.down_y);
        (void)ed_select_word(&g_app.ed, off);
        g_app.sel_field = SEL_EDITOR;
        g_app.ctx_show = CTX_EDITOR;
        g_app.ctx_x = g_app.down_x;
        g_app.ctx_y = g_app.down_y;
        g_app.long_fired = 1;
        g_app.press_pending = 0;
        g_app.dirty = 1;
    } else if(g_app.screen == SC_NEW &&
              in_name_field(g_app.down_x, g_app.down_y)) {
        int len = qeaf_strlen(g_app.new_name);
        ime_blur();
        g_app.name_sel_a = 0;
        g_app.name_sel_b = len;
        g_app.name_cur = len;
        g_app.sel_field = SEL_NAME;
        g_app.ctx_show = CTX_NAME;
        g_app.ctx_x = g_app.down_x;
        g_app.ctx_y = g_app.down_y;
        g_app.long_fired = 1;
        g_app.press_pending = 0;
        g_app.dirty = 1;
    }
}

/* The code -> character table lives in qeaf_keymap.c so the host test can pin
 * the Linux numbering; this function only adds the actions. */
static void hw_key(uint32_t code, uint32_t pressed)
{
    char c;

    if(code == QK_KEY_LEFTSHIFT || code == QK_KEY_RIGHTSHIFT) {
        g_app.shift = pressed ? 1 : 0;
        return;
    }
    if(!pressed) return;

    if(code == QK_KEY_BACK || code == QK_KEY_ESC) {
        if(g_app.console) {
            g_app.console = 0;
        } else if(g_app.ctx_show || g_app.sel_field != SEL_NONE) {
            clear_field_selection();
        } else if(g_app.ime_open) {
            ime_blur();
        } else if(g_app.screen == SC_EDIT) {
            back_to_list();
        } else if(g_app.screen == SC_NEW) {
            g_app.screen = SC_LIST;
            g_app.error[0] = '\0';
        }
        return;
    }

    if(g_app.ime_open) ime_blur();

    c = qk_hw_char(code, g_app.shift);
    if(c != 0) {
        if(g_app.screen == SC_NEW) {
            clear_field_selection();
            name_type(c);
        } else if(g_app.screen == SC_EDIT) {
            clear_field_selection();
            ed_insert(&g_app.ed, c);
        }
        if(g_app.shift) g_app.shift = 0;
        return;
    }

    if(g_app.screen != SC_EDIT) {
        if(code == QK_KEY_ENTER && g_app.screen == SC_NEW) create_project();
        else if(code == QK_KEY_BACKSPACE && g_app.screen == SC_NEW) {
            clear_field_selection();
            name_backspace();
        }
        return;
    }

    clear_field_selection();
    switch(code) {
    case QK_KEY_ENTER: ed_enter(&g_app.ed); break;
    case QK_KEY_BACKSPACE: ed_backspace(&g_app.ed); break;
    case QK_KEY_DELETE: ed_backspace(&g_app.ed); break;
    case QK_KEY_TAB: ed_tab(&g_app.ed); break;
    case QK_KEY_LEFT: ed_move_h(&g_app.ed, -1); break;
    case QK_KEY_RIGHT: ed_move_h(&g_app.ed, 1); break;
    case QK_KEY_UP: ed_move_v(&g_app.ed, -1); break;
    case QK_KEY_DOWN: ed_move_v(&g_app.ed, 1); break;
    case QK_KEY_HOME: ed_home(&g_app.ed); break;
    case QK_KEY_END: ed_end(&g_app.ed); break;
    case QK_KEY_LEFTCTRL: ed_undo(&g_app.ed); break;
    default: break;
    }
}

static void list_press(int x, int y)
{
    int i;

    if(y >= new_button_y() && y < new_button_y() + TH_NEW_BTN_H &&
       x >= TH_CARD_X && x < TH_CARD_X + TH_CARD_W) {
        g_app.screen = SC_NEW;
        g_app.new_name[0] = '\0';
        g_app.name_cur = 0;
        g_app.name_sel_a = -1;
        g_app.name_sel_b = -1;
        g_app.new_lang = QEAF_LANG_PY;
        g_app.confirm_del = -1;
        return;
    }

    for(i = 0; i < g_app.store.count; i++) {
        int cy = TH_CARD_Y(i);

        if(x < TH_CARD_X || x >= TH_CARD_X + TH_CARD_W) continue;
        if(y < cy || y >= cy + TH_CARD_H) continue;

        if(x >= delete_x() && x < delete_x() + TH_DELETE_W &&
           y >= delete_y(i) && y < delete_y(i) + TH_DELETE_H) {
            if(g_app.confirm_del == i) delete_project(i);
            else g_app.confirm_del = i;
            return;
        }
        g_app.confirm_del = -1;
        open_project(g_app.store.entries[i].name);
        return;
    }
    g_app.confirm_del = -1;
}

static void new_press(int x, int y)
{
    int i;

    if(y >= TH_APPBAR_Y && y < TH_APPBAR_Y + TH_APPBAR_H && x >= 16 && x < 72) {
        ime_blur();
        clear_field_selection();
        g_app.screen = SC_LIST;
        g_app.error[0] = '\0';
        return;
    }

    if(y >= TH_CHIP_Y && y < TH_CHIP_Y + TH_CHIP_H) {
        for(i = 0; i < TH_CHIP_N; i++) {
            if(x >= chip_x(i) && x < chip_x(i) + TH_CHIP_W) {
                g_app.new_lang = k_chip_langs[i];
                return;
            }
        }
        return;
    }

    if(y >= TH_CREATE_Y && y < TH_CREATE_Y + TH_CREATE_H) {
        create_project();
        return;
    }
}

static void edit_press(int x, int y)
{
    int i, k;

    if(y >= TH_APPBAR_Y && y < TH_APPBAR_Y + TH_APPBAR_H) {
        if(x >= 16 && x < 72) {
            back_to_list();
            return;
        }
        if(x >= TH_W - 32 - 150 && x < TH_W - 32) {
            ime_blur();
            clear_field_selection();
            ed_select(&g_app.ed, (g_app.ed.active + 1) % g_app.ed.count);
            return;
        }
    }

    if(y >= TH_TABS_Y && y < TH_TABS_Y + TH_TABS_H) {
        int w = tab_width(&g_app.ed);
        for(i = 0; i < g_app.ed.count; i++) {
            int tx = tab_x(&g_app.ed, i);
            if(x >= tx && x < tx + w) {
                ime_blur();
                clear_field_selection();
                ed_select(&g_app.ed, i);
                return;
            }
        }
        return;
    }

    if(in_toolbar_area(y)) {
        k = tb_hit(x, y, g_app.bar, g_app.bar_count);
        if(k >= 0) apply_key(&g_app.bar[k]);
        return;
    }
}

static void on_press(int x, int y)
{
    if(g_app.console) {
        g_app.console = 0;
        return;
    }

    switch(g_app.screen) {
    case SC_LIST: list_press(x, y); break;
    case SC_NEW: new_press(x, y); break;
    default: edit_press(x, y); break;
    }
}

static void on_touch(const qeaf_input_event_t *event)
{
    int x = event->x, y = event->y;

    if(event->pressed) {
        if(g_app.touching) {
            /* Pointer move while held. */
            if(g_app.sel_drag != DRAG_NONE) {
                if(g_app.sel_field == SEL_EDITOR)
                    editor_drag_to(g_app.sel_drag, x, y);
                else if(g_app.sel_field == SEL_NAME)
                    name_drag_to(g_app.sel_drag, x);
                return;
            }
            if(g_app.long_fired && g_app.sel_field == SEL_EDITOR) {
                int lo, hi;
                if(editor_sel_range(&lo, &hi)) {
                    ed_set_selection(&g_app.ed, lo,
                                     ed_offset_at(&g_app.ed, x, y));
                }
                return;
            }
            if(g_app.long_fired && g_app.sel_field == SEL_NAME) {
                int adv = name_adv();
                int len = qeaf_strlen(g_app.new_name);
                int col = (x - (TH_FIELD_X + 24)) / adv;
                if(col < 0) col = 0;
                if(col > len) col = len;
                g_app.name_sel_b = col;
                if(g_app.name_sel_b < g_app.name_sel_a) {
                    int t = g_app.name_sel_a;
                    g_app.name_sel_a = g_app.name_sel_b;
                    g_app.name_sel_b = t;
                }
                g_app.name_cur = g_app.name_sel_b;
                return;
            }
            if(!g_app.moved) {
                int dx = x - g_app.down_x;
                int dy = y - g_app.down_y;
                if(dx < 0) dx = -dx;
                if(dy < 0) dy = -dy;
                if(dx > 16 || dy > 16) {
                    g_app.moved = 1;
                    g_app.press_pending = 0;
                    if(g_app.screen == SC_EDIT &&
                       in_editor(g_app.down_x, g_app.down_y))
                        g_app.dragging = 1;
                    g_app.last_y = y;
                }
            }
            if(g_app.dragging && g_app.screen == SC_EDIT) {
                int dy = y - g_app.last_y;
                int lines = dy / g_app.ed.line_h;
                if(lines != 0) {
                    ed_scroll(&g_app.ed, -lines);
                    g_app.last_y += lines * g_app.ed.line_h;
                }
            }
            return;
        }

        g_app.touching = 1;
        g_app.press_pending = 0;
        g_app.moved = 0;
        g_app.dragging = 0;
        g_app.long_fired = 0;
        g_app.down_x = x;
        g_app.down_y = y;
        g_app.last_x = x;
        g_app.last_y = y;
        g_app.now_ms = app_now_ms();
        g_app.down_ms = g_app.now_ms;
        g_app.sel_drag = DRAG_NONE;

        /* Context menu owns the tap when it is open. */
        if(g_app.ctx_show) {
            int b = ctx_hit(x, y);
            if(b >= 0) ctx_act(b);
            else clear_field_selection();
            return;
        }

        /* Selection handles are dragged, not tapped through. */
        if(g_app.sel_field != SEL_NONE) {
            int hx, hy;
            if(handle_pos(DRAG_LO, &hx, &hy)) {
                int dx = x - hx, dy = y - hy;
                if(dx * dx + dy * dy <= HANDLE_HIT_R * HANDLE_HIT_R) {
                    g_app.sel_drag = DRAG_LO;
                    g_app.ctx_show = CTX_NONE;
                    return;
                }
            }
            if(handle_pos(DRAG_HI, &hx, &hy)) {
                int dx = x - hx, dy = y - hy;
                if(dx * dx + dy * dy <= HANDLE_HIT_R * HANDLE_HIT_R) {
                    g_app.sel_drag = DRAG_HI;
                    g_app.ctx_show = CTX_NONE;
                    return;
                }
            }
            clear_field_selection();
        }

        if(g_app.console) {
            g_app.console = 0;
            return;
        }

        if(g_app.screen == SC_EDIT && in_editor(x, y)) {
            g_app.press_pending = 1;
            return;
        }
        if(g_app.screen == SC_NEW && in_name_field(x, y)) {
            g_app.press_pending = 1;
            return;
        }
        on_press(x, y);
        return;
    }

    if(!g_app.touching) return;
    g_app.touching = 0;

    if(g_app.sel_drag != DRAG_NONE) {
        g_app.sel_drag = DRAG_NONE;
        g_app.ctx_show = CTX_NONE;
        return;
    }
    if(g_app.long_fired) {
        g_app.long_fired = 0;
        g_app.press_pending = 0;
        return;
    }
    if(g_app.moved || g_app.dragging) {
        g_app.moved = 0;
        g_app.dragging = 0;
        g_app.press_pending = 0;
        return;
    }
    if(g_app.press_pending) {
        g_app.press_pending = 0;
        if(g_app.screen == SC_EDIT && in_editor(g_app.down_x, g_app.down_y)) {
            clear_field_selection();
            ed_tap(&g_app.ed, x, y);
            (void)ime_begin(TARGET_EDITOR);
        } else if(g_app.screen == SC_NEW &&
                  in_name_field(g_app.down_x, g_app.down_y)) {
            name_tap(x);
            (void)ime_begin(TARGET_NAME);
        }
    }
}

/* ---- lifecycle -------------------------------------------------------- */

static void seed_if_empty(void)
{
    if(g_app.store.count > 0) return;
    ed_init(&g_app.ed);
    editor_layout();
    (void)store_save(&g_app.store, "demo", &g_app.ed);
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || qeaf_api_v8(api) == NULL) return NULL;
    if(api->draw_text_ex == NULL || api->fill_rounded_rect == NULL ||
       api->measure_text == NULL)
        return NULL;

    memset(&g_app, 0, sizeof(g_app));
    g_app.api = api;
    g_app.screen = SC_LIST;
    g_app.confirm_del = -1;
    g_app.new_lang = QEAF_LANG_PY;
    g_app.name_sel_a = -1;
    g_app.name_sel_b = -1;
    g_app.font_pct = qeaf_font_scale_percent(api);

    ed_init(&g_app.ed);
    editor_layout();
    g_app.bar_count = tb_layout(g_app.bar, TB_BAR_KEYS);
    (void)store_init(&g_app.store, api);
    seed_if_empty();

    api->log_utf8(g_app.store.disk ? "CodeEditor ABI v8: storage DISK"
                                   : "CodeEditor ABI v8: storage RAM");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    if(g_app.api == NULL) return -1;
    g_app.started = 1;
    g_app.now_ms = app_now_ms();
    g_app.api->log_utf8("CodeEditor QEAPP v8: start");
    render(g_app.api);
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    if(g_app.api == NULL) return -1;
    ime_blur();
    save_current();
    g_app.api->log_utf8("CodeEditor QEAPP v8: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_app.api == NULL) return -1;
    render(g_app.api);
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    ime_blur();
    save_current();
    g_app.started = 0;
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    ime_blur();
    save_current();
    g_app.started = 0;
    g_app.api = NULL;
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    int changed = 0;
    (void)handle;
    (void)dt_ms;
    if(g_app.api == NULL) return 0;
    g_app.now_ms = now_ms;
    if(g_app.press_pending && g_app.touching && !g_app.long_fired &&
       !g_app.moved && g_app.sel_drag == DRAG_NONE &&
       now_ms >= g_app.down_ms &&
       now_ms - g_app.down_ms >= LONG_PRESS_MS) {
        long_press_fire();
        changed = 1;
    }
    if(ime_poll_once()) changed = 1;
    if(g_app.toast[0] != '\0' && now_ms >= g_app.toast_until) {
        g_app.toast[0] = '\0';
        changed = 1;
    }
    if(changed || g_app.dirty) {
        g_app.dirty = 0;
        render(g_app.api);
    }
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_app.api == NULL || event == NULL || !g_app.started) return;

    if(event->type == QEAF_INPUT_KEY) {
        hw_key(event->code, event->pressed);
    } else if(event->type == QEAF_INPUT_TOUCH) {
        on_touch(event);
    } else {
        return;
    }
    render(g_app.api);
}
