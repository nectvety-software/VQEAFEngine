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
    load_file(e, 0);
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

    if(line < e->scroll_line) e->scroll_line = line;
    if(line >= e->scroll_line + TH_EDIT_ROWS)
        e->scroll_line = line - TH_EDIT_ROWS + 1;
    if(col < e->scroll_col) e->scroll_col = col;
    if(col >= e->scroll_col + TH_EDIT_COLS - 1)
        e->scroll_col = col - TH_EDIT_COLS + 2;
    if(e->scroll_line < 0) e->scroll_line = 0;
    if(e->scroll_col < 0) e->scroll_col = 0;
}

void ed_scroll(qeaf_editor_t *e, int lines)
{
    int max = ed_line_count(e) - TH_EDIT_ROWS;
    if(max < 0) max = 0;
    e->scroll_line += lines;
    if(e->scroll_line > max) e->scroll_line = max;
    if(e->scroll_line < 0) e->scroll_line = 0;
}

void ed_tap(qeaf_editor_t *e, int x, int y)
{
    const char *text = qeaf_buffer_text(&e->buf);
    int row = (y - TH_EDIT_Y) / TH_LINE_H;
    int col = (x - TH_TEXT_X) / TH_ADV;
    int line, start, len, target;

    if(col < 0) col = 0;
    if(row < 0) row = 0;

    line = e->scroll_line + row;
    if(line > ed_line_count(e) - 1) line = ed_line_count(e) - 1;
    if(line < 0) line = 0;

    start = ed_line_start(text, line);
    len = ed_line_length(text, start);
    target = e->scroll_col + col;
    if(target > len) target = len;
    if(target < 0) target = 0;

    e->buf.cur = start + target;
    e->buf.pref_col = -1;
    qeaf_buffer_clear_sel(&e->buf);
    ed_ensure_visible(e);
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
