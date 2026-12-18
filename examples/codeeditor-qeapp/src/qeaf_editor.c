/* qeaf_editor.c - editor state, caret and scrolling.
 *
 * The heavy lifting (text mutation, undo, selection, find) stays in
 * qeaf_code_buffer.c and the tokeniser in qeaf_code_hl.c: both are the ported
 * MRE core and are covered by the host tests. This module only adds what the
 * touch UI needs - which file is live, where the viewport sits, and how a tap
 * maps back to a byte offset.
 */
#include "qeaf_editor.h"

#include <string.h>

#include "qeaf_code_hl.h"
#include "qeaf_code_util.h"
#include "qeaf_samples.h"
#include "qeaf_theme.h"

static void load_file(qeaf_editor_t *e, int index)
{
    qeaf_buffer_set(&e->buf, e->files[index].text);
    e->active = index;
    e->scroll_line = 0;
    e->scroll_col = 0;
    e->roles_dirty = 1;
}

void ed_init(qeaf_editor_t *e)
{
    /* Plain char arrays, not `const char *const[]`. On aarch64 clang materialises
     * a table of string pointers as 32-bit PC-relative offsets in .rodata, and
     * qenlink rejects that relocation (type 261): the device loader applies no
     * relocations, so a module that needs one cannot ship. Copying from a 2-D
     * char array keeps the names in rodata with no relocations at all.
     */
    static const char names[ED_FILES][12] = {
        "main.py", "main.c", "index.html", "style.css", "app.js", "main.rs"
    };
    static const char exts[ED_FILES][8] = {
        "py", "c", "html", "css", "js", "rs"
    };
    static const int langs[ED_FILES] = {
        QEAF_LANG_PY, QEAF_LANG_C, QEAF_LANG_HTML, QEAF_LANG_CSS,
        QEAF_LANG_JS, QEAF_LANG_RS
    };
    int i;

    memset(e, 0, sizeof(*e));
    e->count = ED_FILES;
    for(i = 0; i < ED_FILES; i++) {
        qeaf_copy_trunc(e->files[i].name, names[i],
                        (int)sizeof(e->files[i].name));
        qeaf_copy_trunc(e->files[i].ext, exts[i], (int)sizeof(e->files[i].ext));
        e->files[i].lang = langs[i];
        qeaf_copy_trunc(e->files[i].text, qeaf_sample_at(i), QEAF_CODE_LEN);
    }
    qeaf_buffer_init(&e->buf, 4, 1);
    e->cell_w = TH_ADV;
    e->line_h = TH_LINE_H;
    e->text_x = TH_TEXT_X;
    e->gutter_w = TH_GUTTER_W;
    e->rows = TH_EDIT_ROWS;
    e->cols = TH_EDIT_COLS;
    load_file(e, 0);
}

void ed_set_metrics(qeaf_editor_t *e, int cell_w, int line_h, int gutter_w)
{
    int max;
    if(e == NULL) return;
    if(cell_w < 8) cell_w = 8;
    if(line_h < 8) line_h = 8;
    if(gutter_w < 0) gutter_w = 0;
    e->cell_w = cell_w;
    e->line_h = line_h;
    e->text_x = gutter_w + 8;
    e->gutter_w = gutter_w;
    e->rows = TH_EDIT_H / e->line_h;
    if(e->rows < 1) e->rows = 1;
    e->cols = (TH_W - e->text_x - 8) / e->cell_w;
    if(e->cols < 1) e->cols = 1;
    max = ed_line_count(e) - e->rows;
    if(max < 0) max = 0;
    if(e->scroll_line > max) e->scroll_line = max;
    if(e->scroll_line < 0) e->scroll_line = 0;
    ed_ensure_visible(e);
}

void ed_set_layout(qeaf_editor_t *e, int cell_w, int gutter_w)
{
    if(e == NULL) return;
    ed_set_metrics(e, cell_w, cell_w + 8, gutter_w);
}

void ed_sync(qeaf_editor_t *e)
{
    if(e == NULL || e->count <= 0) return;
    if(e->active < 0 || e->active >= e->count) return;
    qeaf_copy_trunc(e->files[e->active].text, qeaf_buffer_text(&e->buf),
                    QEAF_CODE_LEN);
}

void ed_load_active(qeaf_editor_t *e)
{
    if(e == NULL) return;
    if(e->count <= 0) e->count = 1;
    load_file(e, 0);
}

void ed_single(qeaf_editor_t *e, int lang)
{
    if(e == NULL) return;
    e->count = 1;
    e->active = 0;
    qeaf_copy_trunc(e->files[0].name, qeaf_template_name(lang),
                    (int)sizeof(e->files[0].name));
    qeaf_copy_trunc(e->files[0].ext, qeaf_template_ext(lang),
                    (int)sizeof(e->files[0].ext));
    e->files[0].lang = lang;
    qeaf_copy_trunc(e->files[0].text, qeaf_sample_template(lang),
                    QEAF_CODE_LEN);
    load_file(e, 0);
}

void ed_select(qeaf_editor_t *e, int index)
{
    if(index < 0 || index >= e->count || index == e->active) return;
    qeaf_copy_trunc(e->files[e->active].text, qeaf_buffer_text(&e->buf),
                    QEAF_CODE_LEN);
    load_file(e, index);
}

int ed_lang(const qeaf_editor_t *e)
{
    return e->files[e->active].lang;
}

const char *ed_name(const qeaf_editor_t *e)
{
    return e->files[e->active].name;
}

int ed_line_start(const char *text, int line)
{
    int i = 0, seen = 0;
    if(text == NULL) return 0;
    while(seen < line && text[i] != '\0') {
        if(text[i] == '\n') seen++;
        i++;
    }
    return i;
}

int ed_line_length(const char *text, int start)
{
    int i = 0;
    if(text == NULL) return 0;
    while(text[start + i] != '\0' && text[start + i] != '\n') i++;
    return i;
}

int ed_line_count(const qeaf_editor_t *e)
{
    const char *text = qeaf_buffer_text(&e->buf);
    int i = 0, lines = 1;
    while(text[i] != '\0') {
        if(text[i] == '\n') lines++;
        i++;
    }
    return lines;
}

int ed_line(const qeaf_editor_t *e)
{
    return qeaf_buffer_line_of(&e->buf, qeaf_buffer_cursor(&e->buf)) - 1;
}

int ed_col(const qeaf_editor_t *e)
{
    return qeaf_buffer_column_of(&e->buf, qeaf_buffer_cursor(&e->buf)) - 1;
}

void ed_ensure_visible(qeaf_editor_t *e)
{
    int line = ed_line(e);
    int col = ed_col(e);
    int rows = e->rows > 0 ? e->rows : TH_EDIT_ROWS;
    int cols = e->cols > 0 ? e->cols : TH_EDIT_COLS;

    if(line < e->scroll_line) e->scroll_line = line;
    if(line >= e->scroll_line + rows)
        e->scroll_line = line - rows + 1;
    if(col < e->scroll_col) e->scroll_col = col;
    if(col >= e->scroll_col + cols - 1)
        e->scroll_col = col - cols + 2;
    if(e->scroll_line < 0) e->scroll_line = 0;
    if(e->scroll_col < 0) e->scroll_col = 0;
}

void ed_scroll(qeaf_editor_t *e, int lines)
{
    int rows = e->rows > 0 ? e->rows : TH_EDIT_ROWS;
    int max = ed_line_count(e) - rows;
    if(max < 0) max = 0;
    e->scroll_line += lines;
    if(e->scroll_line > max) e->scroll_line = max;
    if(e->scroll_line < 0) e->scroll_line = 0;
}

int ed_offset_at(qeaf_editor_t *e, int x, int y)
{
    const char *text = qeaf_buffer_text(&e->buf);
    int rows = e->rows > 0 ? e->rows : TH_EDIT_ROWS;
    int cell_w = e->cell_w > 0 ? e->cell_w : TH_ADV;
    int line_h = e->line_h > 0 ? e->line_h : TH_LINE_H;
    int text_x = e->text_x > 0 ? e->text_x : TH_TEXT_X;
    int row = (y - TH_EDIT_Y) / line_h;
    int col = (x - text_x) / cell_w;
    int line, start, len, target, lines = ed_line_count(e);

    if(row < 0) row = 0;
    if(row >= rows) row = rows - 1;
    if(col < 0) col = 0;

    line = e->scroll_line + row;
    if(line > lines - 1) line = lines - 1;
    if(line < 0) line = 0;

    start = ed_line_start(text, line);
    len = ed_line_length(text, start);
    target = e->scroll_col + col;
    if(target > len) target = len;
    if(target < 0) target = 0;
    return start + target;
}

int ed_pos_xy(qeaf_editor_t *e, int pos, int *x, int *y)
{
    int len = qeaf_buffer_len(&e->buf);
    int line, col;
    if(pos < 0) pos = 0;
    if(pos > len) pos = len;
    line = qeaf_buffer_line_of(&e->buf, pos) - 1;
    col = qeaf_buffer_column_of(&e->buf, pos) - 1;
    if(line < e->scroll_line || line >= e->scroll_line + e->rows) return 0;
    if(col < e->scroll_col) return 0;
    if(x != NULL) *x = e->text_x + (col - e->scroll_col) * e->cell_w;
    if(y != NULL) *y = TH_EDIT_Y + (line - e->scroll_line) * e->line_h;
    return 1;
}

void ed_tap(qeaf_editor_t *e, int x, int y)
{
    e->buf.cur = ed_offset_at(e, x, y);
    e->buf.pref_col = -1;
    qeaf_buffer_clear_sel(&e->buf);
    ed_ensure_visible(e);
}

void ed_clear_selection(qeaf_editor_t *e)
{
    if(e == NULL) return;
    qeaf_buffer_clear_sel(&e->buf);
    e->buf.pref_col = -1;
}

void ed_set_selection(qeaf_editor_t *e, int a, int b)
{
    int len;
    if(e == NULL) return;
    len = qeaf_buffer_len(&e->buf);
    if(a < 0) a = 0;
    if(b < 0) b = 0;
    if(a > len) a = len;
    if(b > len) b = len;
    if(a > b) {
        int t = a;
        a = b;
        b = t;
    }
    e->buf.sel_a = a;
    e->buf.sel_b = b;
    e->buf.cur = b;
    e->buf.pref_col = -1;
}

int ed_select_word(qeaf_editor_t *e, int pos)
{
    const char *text = qeaf_buffer_text(&e->buf);
    int len = qeaf_buffer_len(&e->buf);
    int lo, hi, start, line, ls, ll;

    if(e == NULL || len <= 0) return 0;
    if(pos < 0) pos = 0;
    if(pos >= len) pos = len - 1;

    start = pos;
    if(!qeaf_is_ident_char(text[start]) && start > 0 &&
       qeaf_is_ident_char(text[start - 1]))
        start--;
    if(qeaf_is_ident_char(text[start])) {
        lo = start;
        hi = start;
        while(lo > 0 && qeaf_is_ident_char(text[lo - 1])) lo--;
        while(hi < len && qeaf_is_ident_char(text[hi])) hi++;
    } else if(text[start] != '\n') {
        lo = start;
        hi = start + 1;
    } else {
        line = qeaf_buffer_line_of(&e->buf, start) - 1;
        ls = ed_line_start(text, line);
        ll = ed_line_length(text, ls);
        lo = ls;
        hi = ls + ll;
    }
    if(hi <= lo) return 0;
    ed_set_selection(e, lo, hi);
    return hi - lo;
}

static void touched(qeaf_editor_t *e)
{
    e->roles_dirty = 1;
    ed_ensure_visible(e);
}

void ed_insert(qeaf_editor_t *e, char ch)
{
    if(ch == '\n') {
        ed_enter(e);
        return;
    }
    if(ch == '\t') {
        ed_tab(e);
        return;
    }
    (void)qeaf_buffer_insert_char(&e->buf, ch);
    touched(e);
}

int ed_insert_text(qeaf_editor_t *e, const char *s)
{
    int n;
    if(e == NULL || s == NULL || s[0] == '\0') return 0;
    n = qeaf_buffer_insert_str(&e->buf, s);
    if(n > 0) touched(e);
    return n;
}

int ed_delete_selection(qeaf_editor_t *e)
{
    int changed;
    if(e == NULL) return 0;
    changed = qeaf_buffer_delete_selection(&e->buf);
    if(changed) touched(e);
    return changed;
}

void ed_backspace(qeaf_editor_t *e)
{
    (void)qeaf_buffer_backspace(&e->buf);
    touched(e);
}

void ed_enter(qeaf_editor_t *e)
{
    (void)qeaf_buffer_newline(&e->buf);
    touched(e);
}

void ed_tab(qeaf_editor_t *e)
{
    (void)qeaf_buffer_indent(&e->buf);
    touched(e);
}

void ed_undo(qeaf_editor_t *e)
{
    (void)qeaf_buffer_undo(&e->buf);
    touched(e);
}

void ed_move_h(qeaf_editor_t *e, int delta)
{
    (void)qeaf_buffer_move(&e->buf, delta);
    ed_ensure_visible(e);
}

void ed_move_v(qeaf_editor_t *e, int delta)
{
    (void)qeaf_buffer_line_move(&e->buf, delta);
    ed_ensure_visible(e);
}

void ed_home(qeaf_editor_t *e)
{
    (void)qeaf_buffer_home(&e->buf);
    ed_ensure_visible(e);
}

void ed_end(qeaf_editor_t *e)
{
    (void)qeaf_buffer_end(&e->buf);
    ed_ensure_visible(e);
}

const uint8_t *ed_roles(qeaf_editor_t *e)
{
    if(e->roles_dirty) {
        qeaf_hl_tokenize(qeaf_buffer_text(&e->buf), ed_lang(e), e->roles,
                         QEAF_CODE_LEN);
        e->roles_dirty = 0;
    }
    return e->roles;
}
