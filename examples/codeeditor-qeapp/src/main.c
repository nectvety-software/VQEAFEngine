/* main.c - CodeEditor QEAPP for VQEAF OS (native ABI v6, v7 when present).
 *
 * A touch-first source editor for Python, C/C++, HTML, CSS and JavaScript,
 * with a project list in front of it and a Run button in it.
 *
 * Three screens:
 *   LIST  the projects on this device, a "new project" action, and a badge
 *         saying whether they actually persist (DISK) or only last the
 *         session (RAM).
 *   NEW   a name field typed on the same on-screen keyboard and a language
 *         picker.
 *   EDIT  tabs, gutter, syntax runs, caret, key toolbar and keyboard.
 * plus a console sheet over the editor for Run.
 *
 * Storage is the one place this app cares which ABI revision it got. v6 has
 * no write call, so the store falls back to RAM and the UI says so instead of
 * pretending to save. A v7 host (write_file/list_dir/remove_file) turns the
 * same code into real files. See qeaf_store.h.
 *
 * Input arrives two ways, because the device only has one of them:
 *   - touch, which drives the on-screen keyboard (the only way to type on the
 *     phone: `qeaf-run` forwards EV_KEY, and a phone has no letter keys);
 *   - QEAF_INPUT_KEY, whose `code` is a Linux input-event code (KEY_A = 30,
 *     KEY_UP = 103), not an ASCII byte.
 *
 * Run does not execute anything: the runtime has no interpreter. It reports
 * what the tokeniser can prove about the file, and shows the shipped demo's
 * expected output labelled DEMO while the file is still unmodified. See
 * qeaf_check.h.
 */
#include <stdint.h>
#include <string.h>

#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"

#include "qeaf_check.h"
#include "qeaf_code_util.h"
#include "qeaf_editor.h"
#include "qeaf_keyboard.h"
#include "qeaf_keymap.h"
#include "qeaf_store.h"
#include "qeaf_theme.h"

typedef enum {
    SC_LIST = 0,
    SC_NEW,
    SC_EDIT
} screen_t;

typedef struct {
    const qeaf_app_api_v6 *api;
    qeaf_editor_t ed;
    store_t store;
    screen_t screen;
    int started;

    /* editor */
    int layer; /* 0 letters, 1 symbols */
    int shift;
    qeaf_key_t keys[QK_MAX_KEYS];
    int key_count;
    qeaf_key_t bar[QK_BAR_KEYS];
    int bar_count;
    int touching;
    int dragging;
    int last_y;

    /* list */
    int confirm_del; /* index armed for a second tap, or -1 */

    /* new project */
    char new_name[STORE_NAME_MAX];
    int new_lang;

    /* run */
    int console;
    check_report_t report;

    /* transient failure message, cleared on the next tap */
    char error[32];

    char open_name[STORE_NAME_MAX];
} app_t;

static app_t g_app;

/* ---- text ------------------------------------------------------------- */

static int text_w(const char *s, uint32_t size)
{
    int n = 0;
    if(s == NULL) return 0;
    while(s[n] != '\0') n++;
    return n * (int)size;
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

static int append_langs(char *buf, int cap, int p, unsigned int langs)
{
    int lang;
    for(lang = 1; lang <= QEAF_LANG_RS; lang++) {
        if(!(langs & (1u << (unsigned)lang))) continue;
        if(p > 0) p = qeaf_append_str(buf, cap, p, " ");
        p = qeaf_append_str(buf, cap, p, lang_tag(lang));
    }
    return p;
}

/* ---- chrome ----------------------------------------------------------- */

/* Same geometry as the OS launcher's status_bar(): clock at the 48 px margin,
 * signal / Wi-Fi / battery / percentage right-aligned to the bar's right edge.
 * The values are the OS sample's, because the ABI exposes neither a clock nor
 * a battery reading; this is chrome, not a measurement. */
static void draw_status_bar(const qeaf_app_api_v6 *api)
{
    uint16_t bg = TH_C_BG, fg = TH_C_FG;

    /* Paint the band first. Each text call fills only its own cell rectangle,
     * so without this the top 48 px stay at the framebuffer's initial black
     * and the bar reads as a separate strip above the #101820 app bar. */
    (void)api->fill_rounded_rect(0, 0, TH_W, TH_STATUS_H, 0, bg);

    qeaf_md_text(api, 32, 8, "05:00", 32, QEAF_TEXT_WEIGHT_BOLD, fg, bg);

    /* signal: four bars, right-aligned */
    (void)api->fill_rounded_rect(484, 30, 5, 9, 1, fg);
    (void)api->fill_rounded_rect(493, 23, 5, 16, 1, fg);
    (void)api->fill_rounded_rect(502, 16, 5, 23, 1, fg);
    (void)api->fill_rounded_rect(511, 10, 5, 29, 1, fg);

    /* wi-fi wedge */
    (void)api->fill_rounded_rect(531, 7, 43, 5, 0, fg);
    (void)api->fill_rounded_rect(538, 16, 29, 5, 0, fg);
    (void)api->fill_rounded_rect(544, 26, 17, 5, 0, fg);
    (void)api->fill_rounded_rect(550, 35, 5, 5, 0, fg);

    /* The percentage is an 8 px glyph cell in the OS bar, right-aligned to
     * x=624 and centred in the 48 px band. Passing y=0 here drew it over the
     * Wi-Fi wedge, because draw_text_ex takes the cell top, not a baseline. */
    qeaf_md_text(api, 600, 20, "78%", 8, QEAF_TEXT_WEIGHT_REGULAR, fg, bg);

    /* battery frame, inset and nub */
    (void)api->fill_rounded_rect(630, 10, 53, 28, 4, fg);
    (void)api->fill_rounded_rect(632, 12, 49, 24, 2, bg);
    (void)api->fill_rounded_rect(635, 15, 33, 18, 2, fg);
    (void)api->fill_rounded_rect(684, 18, 4, 12, 1, fg);
}

/* A left-pointing arrow icon drawn inside the standard 56x56 app-bar button.
 * Coordinates are relative to the button top-left (bx, by). */
static void draw_back_icon(const qeaf_app_api_v6 *api, int bx, int by,
                           uint16_t fg, uint16_t bg)
{
    int cy = by + 28; /* vertical centre of 56 px button */

    (void)api->fill_rounded_rect(bx, by, 56, 56, 16, bg);

    /* shaft */
    (void)api->fill_rounded_rect(bx + 18, cy - 3, 22, 6, 2, fg);
    /* arrow head: stacked horizontal strips forming a left-pointing triangle */
    (void)api->fill_rounded_rect(bx + 18, cy - 9, 14, 4, 2, fg);
    (void)api->fill_rounded_rect(bx + 14, cy - 6, 10, 4, 2, fg);
    (void)api->fill_rounded_rect(bx + 10, cy - 3, 10, 6, 2, fg);
    (void)api->fill_rounded_rect(bx + 14, cy + 2, 10, 4, 2, fg);
    (void)api->fill_rounded_rect(bx + 18, cy + 5, 14, 4, 2, fg);
}

static void draw_app_bar(const qeaf_app_api_v6 *api, const char *title,
                         const char *subtitle, int title_x)
{
    (void)api->fill_rounded_rect(0, TH_APPBAR_Y, TH_W, TH_APPBAR_H, 0,
                                 TH_C_PANEL);
    qeaf_md_text(api, title_x, TH_APPBAR_Y + 18, title, 24,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_PANEL);
    qeaf_md_text(api, title_x, TH_APPBAR_Y + 64, subtitle, 16,
                 QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_PANEL);
}

/* A pill button with a centred label; the caller owns the rect so the hit
 * test and the drawing cannot disagree about where it is. */
static void draw_pill(const qeaf_app_api_v6 *api, int x, int y, int w, int h,
                      const char *label, uint32_t size, uint16_t fg,
                      uint16_t bg)
{
    (void)api->fill_rounded_rect(x, y, w, h, h / 2, bg);
    qeaf_md_text_centered(api, x, y, w, h, label, size,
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
    char langs[48];
    int p = 0;
    int armed = (g_app.confirm_del == index);
    uint16_t del_bg = armed ? TH_C_KEY_ACT : TH_C_KEY;
    uint16_t del_fg = armed ? TH_C_KEYWORD : TH_C_DIM;

    (void)api->draw_elevation(TH_CARD_X, y, TH_CARD_W, TH_CARD_H, 20,
                              QEAF_ELEVATION_LOW);
    (void)api->fill_rounded_rect(TH_CARD_X, y, TH_CARD_W, TH_CARD_H, 20,
                                 TH_C_PANEL);

    qeaf_md_text(api, TH_CARD_X + 24, y + 26, e->name, 28,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_PANEL);

    p = qeaf_append_int(meta, (int)sizeof(meta), p, e->files);
    p = qeaf_append_str(meta, (int)sizeof(meta), p, " files  -  ");
    (void)append_size(meta, (int)sizeof(meta), p, e->bytes);
    qeaf_md_text(api, TH_CARD_X + 24, y + 76, meta, 16,
                 QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_PANEL);

    langs[0] = '\0';
    (void)append_langs(langs, (int)sizeof(langs), 0, e->langs);
    qeaf_md_text(api, TH_CARD_X + 24, y + 110, langs, 16,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_ACCENT, TH_C_PANEL);

    /* The delete button is a second tap away from acting: the first tap arms
     * it and the button says SURE?, because there is no dialog to fall back
     * on and no undo once the file is gone. */
    (void)api->fill_rounded_rect(delete_x(), delete_y(index), TH_DELETE_W,
                                 TH_DELETE_H, 16, del_bg);
    qeaf_md_text_centered(api, delete_x(), delete_y(index), TH_DELETE_W,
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

    draw_status_bar(api);

    p = qeaf_append_int(sub, (int)sizeof(sub), p, g_app.store.count);
    p = qeaf_append_str(sub, (int)sizeof(sub), p,
                        g_app.store.disk ? " projects  -  saved to device"
                                         : " projects  -  session only");
    draw_app_bar(api, "Projects", sub, 32);

    draw_pill(api, badge_x(), TH_APPBAR_Y + 34, BADGE_W, BADGE_H,
              store_mode(&g_app.store), 16,
              g_app.store.disk ? TH_C_ACCENT : TH_C_WARN, TH_C_KEY_ACT);

    for(i = 0; i < g_app.store.count; i++) draw_card(api, i);

    by = new_button_y();
    (void)api->draw_elevation(TH_CARD_X, by, TH_CARD_W, TH_NEW_BTN_H, 24,
                              QEAF_ELEVATION_MEDIUM);
    draw_pill(api, TH_CARD_X, by, TH_CARD_W, TH_NEW_BTN_H, "NEW PROJECT", 20,
              TH_C_BG, TH_C_ACCENT);

    /* The storage note is the honest part of this screen: on a v6 host there
     * is no write call, so saying "saved" would be a lie the user only
     * discovers after closing the app. */
    qeaf_md_text(api, TH_CARD_X, by + TH_NEW_BTN_H + 24,
                 g_app.store.disk ? "each project is one .qep file under"
                                  : "no write call in ABI v6: edits last until",
                 16, QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_BG);
    qeaf_md_text(api, TH_CARD_X, by + TH_NEW_BTN_H + 48,
                 g_app.store.disk ? "apps/codeeditor/projects"
                                  : "the app closes (ABI v7 adds write_file)",
                 16, QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_BG);

    if(g_app.error[0] != '\0')
        qeaf_md_text(api, TH_CARD_X, by + TH_NEW_BTN_H + 84, g_app.error, 16,
                     QEAF_TEXT_WEIGHT_BOLD, TH_C_KEYWORD, TH_C_BG);
}

/* ---- screen: new project ---------------------------------------------- */

static int chip_x(int i)
{
    return TH_FIELD_X + i * (TH_CHIP_W + TH_CHIP_GAP);
}

/* One table for both the draw loop and the hit test. They used to be two
 * identical literals, which meant a chip could be drawn in a slot the touch
 * handler did not know about; keeping a single copy makes that impossible.
 * Plain ints, so no .rodata pointer relocations for qenlink to choke on. */
static const int k_chip_langs[TH_CHIP_N] = {
    QEAF_LANG_PY, QEAF_LANG_C, QEAF_LANG_HTML,
    QEAF_LANG_CSS, QEAF_LANG_JS, QEAF_LANG_RS
};

static void draw_new(const qeaf_app_api_v6 *api)
{
    int i, n;

    draw_status_bar(api);
    draw_back_icon(api, 16, TH_APPBAR_Y + 28, TH_C_FG, TH_C_KEY);
    draw_app_bar(api, "New project", "name it, pick a language", 88);

    qeaf_md_text(api, TH_FIELD_X, TH_FIELD_Y - 36, "NAME", 16,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_FAINT, TH_C_BG);

    (void)api->fill_rounded_rect(TH_FIELD_X, TH_FIELD_Y, TH_FIELD_W,
                                 TH_FIELD_H, 16, TH_C_PANEL);
    if(g_app.new_name[0] == '\0') {
        qeaf_md_text(api, TH_FIELD_X + 24, TH_FIELD_Y + 26, "untitled", 24,
                     QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_PANEL);
    } else {
        qeaf_md_text(api, TH_FIELD_X + 24, TH_FIELD_Y + 26, g_app.new_name, 24,
                     QEAF_TEXT_WEIGHT_REGULAR, TH_C_FG, TH_C_PANEL);
        n = text_w(g_app.new_name, 24);
        (void)api->fill_rounded_rect(TH_FIELD_X + 24 + n + 2,
                                     TH_FIELD_Y + 24, 2, TH_FIELD_H - 48, 0,
                                     TH_C_CARET);
    }

    qeaf_md_text(api, TH_FIELD_X, TH_CHIP_Y - 36, "LANGUAGE", 16,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_FAINT, TH_C_BG);

    for(i = 0; i < TH_CHIP_N; i++) {
        int sel = (k_chip_langs[i] == g_app.new_lang);
        uint16_t bg = sel ? TH_C_ACCENT : TH_C_KEY;
        uint16_t fg = sel ? TH_C_BG : TH_C_DIM;
        (void)api->fill_rounded_rect(chip_x(i), TH_CHIP_Y, TH_CHIP_W,
                                     TH_CHIP_H, 16, bg);
        qeaf_md_text_centered(api, chip_x(i), TH_CHIP_Y, TH_CHIP_W, TH_CHIP_H,
                              lang_tag(k_chip_langs[i]), 20,
                              QEAF_TEXT_WEIGHT_BOLD, fg, bg);
    }

    draw_pill(api, TH_FIELD_X, TH_CREATE_Y, TH_FIELD_W, TH_CREATE_H, "CREATE",
              20, TH_C_BG, TH_C_ACCENT);

    if(g_app.error[0] != '\0')
        qeaf_md_text(api, TH_FIELD_X, TH_CREATE_Y - 28, g_app.error, 16,
                     QEAF_TEXT_WEIGHT_BOLD, TH_C_KEYWORD, TH_C_BG);
}

/* ---- screen: editor --------------------------------------------------- */

static int tab_width(const qeaf_editor_t *ed)
{
    int w = (TH_W - 32 - (ed->count - 1) * 8) / ed->count;
    /* One file would otherwise become a single 688 px tab. */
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
        uint16_t bg = active ? TH_C_KEY_ACT : TH_C_PANEL;
        uint16_t fg = active ? TH_C_ACCENT : TH_C_DIM;
        (void)api->fill_rounded_rect(tab_x(&g_app.ed, i), y, w, h, 12, bg);
        if(active)
            (void)api->fill_rounded_rect(tab_x(&g_app.ed, i), y + h - 4, w, 4,
                                         2, TH_C_ACCENT);
        qeaf_md_text_centered(api, tab_x(&g_app.ed, i), y, w, h,
                              g_app.ed.files[i].ext, 16, QEAF_TEXT_WEIGHT_BOLD,
                              fg, bg);
    }
}

static void draw_runs(const qeaf_app_api_v6 *api, const char *text,
                      const uint8_t *roles, int start, int len, int y,
                      int skip, uint16_t bg)
{
    char run[64];
    int limit, i;

    if(skip < 0) skip = 0;
    limit = skip + TH_EDIT_COLS;
    if(limit > len) limit = len;

    i = skip;
    while(i < limit) {
        uint8_t role = roles[start + i];
        int n = 0, j = i;
        while(j < limit && roles[start + j] == role &&
              n < (int)sizeof(run) - 1) {
            run[n++] = text[start + j];
            j++;
        }
        run[n] = '\0';
        if(n == 0) break;
        qeaf_md_text(api, TH_TEXT_X + (i - skip) * TH_ADV, y, run, 16,
                     QEAF_TEXT_WEIGHT_REGULAR, role_colour(role), bg);
        i = j;
    }
}

static void draw_editor_text(const qeaf_app_api_v6 *api)
{
    const char *text = qeaf_buffer_text(&g_app.ed.buf);
    const uint8_t *roles = ed_roles(&g_app.ed);
    int cur_line = ed_line(&g_app.ed);
    int cur_col = ed_col(&g_app.ed);
    int lines = ed_line_count(&g_app.ed);
    int i;

    (void)api->fill_rounded_rect(0, TH_EDIT_Y, TH_W, TH_EDIT_H, 0, TH_C_BG);
    (void)api->fill_rounded_rect(0, TH_EDIT_Y, TH_GUTTER_W, TH_EDIT_H, 0,
                                 TH_C_GUTTER);

    for(i = 0; i < TH_EDIT_ROWS; i++) {
        int line = g_app.ed.scroll_line + i;
        int y = TH_EDIT_Y + i * TH_LINE_H;
        int start, len;
        uint16_t line_bg;
        char num[8];

        if(line >= lines) break;
        start = ed_line_start(text, line);
        len = ed_line_length(text, start);
        line_bg = (line == cur_line) ? TH_C_LINEHL : TH_C_BG;

        if(line == cur_line)
            (void)api->fill_rounded_rect(0, y, TH_W, TH_LINE_H, 0, line_bg);

        (void)qeaf_int_str(line + 1, num);
        qeaf_md_text(api, TH_GUTTER_W - 10 - text_w(num, 16), y + 4, num, 16,
                     QEAF_TEXT_WEIGHT_REGULAR,
                     (line == cur_line) ? TH_C_DIM : TH_C_FAINT,
                     (line == cur_line) ? line_bg : TH_C_GUTTER);

        draw_runs(api, text, roles, start, len, y + 4, g_app.ed.scroll_col,
                  line_bg);

        if(line == cur_line) {
            int cx = TH_TEXT_X + (cur_col - g_app.ed.scroll_col) * TH_ADV;
            if(cur_col >= g_app.ed.scroll_col &&
               cur_col <= g_app.ed.scroll_col + TH_EDIT_COLS)
                (void)api->fill_rounded_rect(cx, y + 3, 2, TH_LINE_H - 6, 0,
                                             TH_C_CARET);
        }
    }
}

static void draw_keys(const qeaf_app_api_v6 *api, const qeaf_key_t *keys, int n)
{
    int i;
    for(i = 0; i < n; i++) {
        uint32_t size = (keys[i].kind == QK_CHAR) ? 24u : 16u;
        int lit = (keys[i].kind == QK_SHIFT && g_app.shift);
        int run_key = (keys[i].kind == QK_RUN);
        uint16_t bg = run_key ? TH_C_ACCENT : (lit ? TH_C_KEY_ACT : TH_C_KEY);
        uint16_t fg = run_key ? TH_C_BG
                              : (lit ? TH_C_ACCENT
                                     : ((keys[i].kind == QK_CHAR) ? TH_C_FG
                                                                  : TH_C_DIM));

        (void)api->fill_rounded_rect(keys[i].x, keys[i].y, keys[i].w,
                                     keys[i].h, 12, bg);
        qeaf_md_text_centered(api, keys[i].x, keys[i].y, keys[i].w,
                              keys[i].h, keys[i].label, size,
                              (keys[i].kind == QK_CHAR)
                                  ? QEAF_TEXT_WEIGHT_REGULAR
                                  : QEAF_TEXT_WEIGHT_BOLD,
                              fg, bg);
    }
}

static void draw_edit(const qeaf_app_api_v6 *api)
{
    char sub[64];
    int p = 0;

    draw_status_bar(api);

    p = qeaf_append_str(sub, (int)sizeof(sub), p, ed_name(&g_app.ed));
    p = qeaf_append_str(sub, (int)sizeof(sub), p, "  -  Ln ");
    p = qeaf_append_int(sub, (int)sizeof(sub), p, ed_line(&g_app.ed) + 1);
    p = qeaf_append_str(sub, (int)sizeof(sub), p, ", Col ");
    (void)qeaf_append_int(sub, (int)sizeof(sub), p, ed_col(&g_app.ed) + 1);

    (void)api->fill_rounded_rect(0, TH_APPBAR_Y, TH_W, TH_APPBAR_H, 0,
                                 TH_C_PANEL);
    /* back to the project list */
    draw_back_icon(api, 16, TH_APPBAR_Y + 28, TH_C_FG, TH_C_KEY);

    qeaf_md_text(api, 88, TH_APPBAR_Y + 18, "Code Editor", 24,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_FG, TH_C_PANEL);
    qeaf_md_text(api, 88, TH_APPBAR_Y + 64, sub, 16, QEAF_TEXT_WEIGHT_REGULAR,
                 TH_C_DIM, TH_C_PANEL);

    draw_pill(api, TH_W - 32 - 150, TH_APPBAR_Y + 30, 150, 52,
              lang_name(ed_lang(&g_app.ed)), 16, TH_C_ACCENT, TH_C_KEY_ACT);

    draw_tabs(api);
    draw_editor_text(api);

    (void)api->fill_rounded_rect(0, TH_KEYBAR_Y, TH_W, TH_KEYBAR_H, 0, TH_C_BG);
    draw_keys(api, g_app.bar, g_app.bar_count);

    (void)api->fill_rounded_rect(0, TH_KB_Y, TH_W, TH_KB_H, 0, TH_C_PANEL);
    draw_keys(api, g_app.keys, g_app.key_count);
}

/* ---- run console ------------------------------------------------------ */

static uint16_t row_colour(const char *row)
{
    if(strncmp(row, "run ", 4) == 0) return TH_C_ACCENT;
    if(strncmp(row, "DEMO", 4) == 0) return TH_C_WARN;
    if(strncmp(row, "brackets: balanced", 18) == 0) return TH_C_DIM;
    if(strncmp(row, "strings: closed", 15) == 0) return TH_C_DIM;
    if(strncmp(row, "brackets:", 9) == 0) return TH_C_KEYWORD;
    if(strncmp(row, "strings:", 8) == 0) return TH_C_KEYWORD;
    if(strncmp(row, "demo output skipped", 19) == 0) return TH_C_FAINT;
    return TH_C_FG;
}

static void draw_console(const qeaf_app_api_v6 *api)
{
    int i, y;

    (void)api->draw_elevation(16, TH_CON_Y, TH_W - 32, TH_CON_H, 24,
                              QEAF_ELEVATION_HIGH);
    (void)api->fill_rounded_rect(16, TH_CON_Y, TH_W - 32, TH_CON_H, 24,
                                 TH_C_PANEL);

    qeaf_md_text(api, 48, TH_CON_Y + 28, "RUN", 24, QEAF_TEXT_WEIGHT_BOLD,
                 TH_C_ACCENT, TH_C_PANEL);
    qeaf_md_text(api, 48 + 4 * 24 + 16, TH_CON_Y + 34, ed_name(&g_app.ed), 16,
                 QEAF_TEXT_WEIGHT_REGULAR, TH_C_DIM, TH_C_PANEL);
    qeaf_md_text(api, TH_W - 48 - 5 * 16, TH_CON_Y + 34, "CLOSE", 16,
                 QEAF_TEXT_WEIGHT_BOLD, TH_C_ACCENT, TH_C_PANEL);

    y = TH_CON_TEXT_Y;
    for(i = 0; i < g_app.report.count; i++) {
        qeaf_md_text(api, 48, y, g_app.report.rows[i], 16,
                     QEAF_TEXT_WEIGHT_REGULAR, row_colour(g_app.report.rows[i]),
                     TH_C_PANEL);
        y += TH_CON_ROW_H;
    }

    qeaf_md_text(api, 48, TH_CON_Y + TH_CON_H - 40,
                 "no interpreter on this runtime: checks only", 16,
                 QEAF_TEXT_WEIGHT_REGULAR, TH_C_FAINT, TH_C_PANEL);
}

/* ---- render ----------------------------------------------------------- */

static void render(const qeaf_app_api_v6 *api)
{
    if(api == NULL) return;

    (void)api->fill_rounded_rect(0, 0, TH_W, TH_H, 0, TH_C_BG);

    if(g_app.screen == SC_LIST) {
        draw_list(api);
        return;
    }
    if(g_app.screen == SC_NEW) {
        /* The name field and the keyboard share the layout, so the keyboard
         * geometry is rebuilt here exactly as it is for the editor. */
        g_app.key_count = kb_layout(g_app.layer, g_app.shift, g_app.keys,
                                    QK_MAX_KEYS);
        draw_new(api);
        (void)api->fill_rounded_rect(0, TH_KB_Y, TH_W, TH_KB_H, 0, TH_C_PANEL);
        draw_keys(api, g_app.keys, g_app.key_count);
        return;
    }

    /* Rebuild the geometry every frame: it is pure arithmetic over 40 keys, and
     * sharing one source with the hit test is what keeps a key from drawing in
     * one place and responding in another. */
    g_app.key_count = kb_layout(g_app.layer, g_app.shift, g_app.keys,
                                QK_MAX_KEYS);
    g_app.bar_count = kb_keybar_layout(g_app.bar, QK_BAR_KEYS);
    draw_edit(api);
    if(g_app.console) draw_console(api);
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
    if(store_load(&g_app.store, name, &g_app.ed) != 0) {
        qeaf_copy_trunc(g_app.error, "could not open", (int)sizeof(g_app.error));
        return;
    }
    ed_load_active(&g_app.ed);
    qeaf_copy_trunc(g_app.open_name, name, STORE_NAME_MAX);
    g_app.screen = SC_EDIT;
    g_app.console = 0;
    g_app.layer = 0;
    g_app.shift = 0;
}

static void back_to_list(void)
{
    save_current();
    g_app.console = 0;
    g_app.screen = SC_LIST;
    g_app.confirm_del = -1;
    (void)store_refresh(&g_app.store);
}

static void create_project(void)
{
    char name[STORE_NAME_MAX];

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
    if(store_save(&g_app.store, name, &g_app.ed) != 0) {
        qeaf_copy_trunc(g_app.error,
                        g_app.store.disk ? "could not write" : "RAM slots full",
                        (int)sizeof(g_app.error));
        return;
    }
    g_app.new_name[0] = '\0';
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
    check_run(&g_app.ed, &g_app.report);
    g_app.console = 1;
}

/* ---- input ------------------------------------------------------------ */

static void name_type(char c)
{
    int n = qeaf_strlen(g_app.new_name);
    int ok;

    if(n >= STORE_NAME_MAX - 2) return;
    ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9') || c == '-' || c == '_' || c == ' ';
    if(!ok) return;
    g_app.new_name[n] = c;
    g_app.new_name[n + 1] = '\0';
}

static void name_backspace(void)
{
    int n = qeaf_strlen(g_app.new_name);
    if(n > 0) g_app.new_name[n - 1] = '\0';
}

static void apply_key(const qeaf_key_t *key)
{
    switch(key->kind) {
    case QK_CHAR: {
        char c = key->ch;
        if(g_app.shift && c >= 'a' && c <= 'z') c = (char)(c - 32);
        if(g_app.screen == SC_NEW) name_type(c);
        else ed_insert(&g_app.ed, c);
        if(g_app.shift) g_app.shift = 0;
        break;
    }
    case QK_SPACE:
        if(g_app.screen == SC_NEW) name_type(' ');
        else ed_insert(&g_app.ed, ' ');
        break;
    case QK_BACK:
        if(g_app.screen == SC_NEW) name_backspace();
        else ed_backspace(&g_app.ed);
        break;
    case QK_ENTER:
        if(g_app.screen == SC_NEW) create_project();
        else ed_enter(&g_app.ed);
        break;
    case QK_TAB: ed_tab(&g_app.ed); break;
    case QK_UNDO: ed_undo(&g_app.ed); break;
    case QK_RUN: run_check(); break;
    case QK_LEFT: ed_move_h(&g_app.ed, -1); break;
    case QK_RIGHT: ed_move_h(&g_app.ed, 1); break;
    case QK_UP: ed_move_v(&g_app.ed, -1); break;
    case QK_DOWN: ed_move_v(&g_app.ed, 1); break;
    case QK_SHIFT: g_app.shift = !g_app.shift; break;
    case QK_LAYER:
        g_app.layer = g_app.layer ? 0 : 1;
        g_app.shift = 0;
        break;
    default: break;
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

    c = qk_hw_char(code, g_app.shift);
    if(c != 0) {
        if(g_app.screen == SC_NEW) name_type(c);
        else if(g_app.screen == SC_EDIT) ed_insert(&g_app.ed, c);
        if(g_app.shift) g_app.shift = 0;
        return;
    }

    if(g_app.screen != SC_EDIT) {
        if(code == QK_KEY_ENTER && g_app.screen == SC_NEW) create_project();
        return;
    }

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
        g_app.new_lang = QEAF_LANG_PY;
        g_app.layer = 0;
        g_app.shift = 0;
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
    int i, k;

    if(y >= TH_APPBAR_Y && y < TH_APPBAR_Y + TH_APPBAR_H && x >= 16 && x < 72) {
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

    if(y >= TH_KB_Y) {
        k = kb_hit(x, y, g_app.keys, g_app.key_count);
        if(k >= 0) apply_key(&g_app.keys[k]);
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
        /* language pill: cycles the tab, so it is not a dead end */
        if(x >= TH_W - 32 - 150 && x < TH_W - 32) {
            ed_select(&g_app.ed, (g_app.ed.active + 1) % g_app.ed.count);
            return;
        }
    }

    if(y >= TH_TABS_Y && y < TH_TABS_Y + TH_TABS_H) {
        int w = tab_width(&g_app.ed);
        for(i = 0; i < g_app.ed.count; i++) {
            int tx = tab_x(&g_app.ed, i);
            if(x >= tx && x < tx + w) {
                ed_select(&g_app.ed, i);
                return;
            }
        }
        return;
    }

    if(y >= TH_KEYBAR_Y && y < TH_KEYBAR_Y + TH_KEYBAR_H) {
        k = kb_hit(x, y, g_app.bar, g_app.bar_count);
        if(k >= 0) apply_key(&g_app.bar[k]);
        return;
    }

    if(y >= TH_KB_Y) {
        k = kb_hit(x, y, g_app.keys, g_app.key_count);
        if(k >= 0) apply_key(&g_app.keys[k]);
    }
}

static void on_press(int x, int y)
{
    g_app.error[0] = '\0';

    /* The console is modal in the simplest possible way: any tap dismisses it.
     * A dismiss region that missed would trap the user behind a sheet. */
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

static int in_editor(int y)
{
    return y >= TH_EDIT_Y && y < TH_EDIT_Y + TH_EDIT_H;
}

static void on_touch(const qeaf_input_event_t *event)
{
    if(event->pressed) {
        if(g_app.touching) {
            /* Repeated press events are moves. Past a small threshold the
             * gesture is a scroll, not a caret placement, so a drag never
             * moves the cursor by accident. */
            int dy = event->y - g_app.last_y;
            if(g_app.screen != SC_EDIT || g_app.console) return;
            if(!g_app.dragging && (dy > 16 || dy < -16)) g_app.dragging = 1;
            if(g_app.dragging && dy != 0) {
                int lines = dy / TH_LINE_H;
                if(lines != 0) {
                    ed_scroll(&g_app.ed, -lines);
                    g_app.last_y += lines * TH_LINE_H;
                }
            }
            return;
        }
        g_app.touching = 1;
        g_app.dragging = 0;
        g_app.last_y = event->y;
        on_press(event->x, event->y);
        return;
    }

    if(!g_app.touching) return;
    g_app.touching = 0;
    if(!g_app.dragging && g_app.screen == SC_EDIT && !g_app.console &&
       in_editor(event->y))
        ed_tap(&g_app.ed, event->x, event->y);
    g_app.dragging = 0;
}

/* ---- lifecycle -------------------------------------------------------- */

static void seed_if_empty(void)
{
    if(g_app.store.count > 0) return;
    /* First launch: keep the five-language demo reachable instead of opening
     * on an empty list. It is an ordinary project from then on. */
    ed_init(&g_app.ed);
    (void)store_save(&g_app.store, "demo", &g_app.ed);
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version < VQEAF_APP_API_V6_VERSION) return NULL;
    if(api->draw_text_ex == NULL || api->fill_rounded_rect == NULL ||
       api->measure_text == NULL)
        return NULL;

    memset(&g_app, 0, sizeof(g_app));
    g_app.api = api;
    g_app.screen = SC_LIST;
    g_app.confirm_del = -1;
    g_app.new_lang = QEAF_LANG_PY;

    ed_init(&g_app.ed);
    (void)store_init(&g_app.store, api);
    seed_if_empty();

    api->log_utf8(g_app.store.disk ? "CodeEditor: storage DISK"
                                   : "CodeEditor: storage RAM (no ABI v7)");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    if(g_app.api == NULL) return -1;
    g_app.started = 1;
    g_app.api->log_utf8("CodeEditor QEAPP v6: start");
    render(g_app.api);
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    if(g_app.api == NULL) return -1;
    /* Save on the way out: the runtime can pause an app without warning and
     * losing the buffer would be silent. */
    save_current();
    g_app.api->log_utf8("CodeEditor QEAPP v6: pause");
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
    save_current();
    g_app.started = 0;
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    save_current();
    g_app.started = 0;
    g_app.api = NULL;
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
