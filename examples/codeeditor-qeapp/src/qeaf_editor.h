/* qeaf_editor.h - editor state for the CodeEditor QEAPP.
 *
 * One buffer is live at a time; the other files keep their text in `files[i]`
 * and are swapped in on tab change. Keeping a full undo stack per file would
 * cost five times the bss for a demo that has no storage to save to, so the
 * undo history belongs to the session, not to the file.
 *
 * All positions are byte offsets into the ASCII source. The app's faces cover
 * ASCII 32..126 and one byte is one glyph cell, so no UTF-8 bookkeeping is
 * needed.
 */
#ifndef QEAF_EDITOR_H
#define QEAF_EDITOR_H

#include <stdint.h>

#include "qeaf_code_buffer.h"
#include "qeaf_code_types.h"

#define ED_FILES 6

typedef struct {
    char name[12]; /* tab label, e.g. "main.py" */
    char ext[8];   /* short tag drawn on the tab, e.g. "py" */
    int lang;      /* QEAF_LANG_* */
    char text[QEAF_CODE_LEN];
} qeaf_ed_file_t;

typedef struct {
    qeaf_ed_file_t files[ED_FILES];
    int count;
    int active;
    qeaf_buffer_t buf;
    uint8_t roles[QEAF_CODE_LEN];
    int roles_dirty;
    int scroll_line;
    int scroll_col;
    /* Viewport metrics derived from the OS font scale by ed_set_layout().
     * Defaults in ed_init() match the 100% Material scale. */
    int cell_w;
    int line_h;
    int text_x;
    int gutter_w;
    int rows;
    int cols;
} qeaf_editor_t;

void ed_init(qeaf_editor_t *e);
/* Resize the code grid for a scaled glyph cell (8, 16, 24, 32, ...) and its
 * line-number gutter, with the old 8 px-cell leading (cell_w + 8). Keeps
 * scroll and caret valid. */
void ed_set_layout(qeaf_editor_t *e, int cell_w, int gutter_w);
/* Same, with an explicit line pitch: the embedded code face has a 12 px
 * advance but a 27 px line, so leading does not follow the cell width. */
void ed_set_metrics(qeaf_editor_t *e, int cell_w, int line_h, int gutter_w);

/* Copies the live buffer back into files[active]. Called before serialising a
 * project, because the buffer is the truth while a tab is open. */
void ed_sync(qeaf_editor_t *e);

/* Makes files[0] live after a decoder filled files[] and set count. */
void ed_load_active(qeaf_editor_t *e);

/* Turns the editor into a one-file project for `lang`, using the starter
 * template. This is what "new project" builds before it is first saved. */
void ed_single(qeaf_editor_t *e, int lang);

void ed_select(qeaf_editor_t *e, int index);
int ed_lang(const qeaf_editor_t *e);
const char *ed_name(const qeaf_editor_t *e);

void ed_insert(qeaf_editor_t *e, char ch);
/* Insert a NUL-terminated string at the caret (replacing a selection), e.g.
 * text returned by the OS keyboard or pasted from the shared clipboard. */
int ed_insert_text(qeaf_editor_t *e, const char *s);
int ed_delete_selection(qeaf_editor_t *e);
void ed_clear_selection(qeaf_editor_t *e);
/* Sets an ordered [a,b] selection; caret moves to b. */
void ed_set_selection(qeaf_editor_t *e, int a, int b);
/* Long-press selection: word under pos, one punctuation cell, or whole line.
 * Returns the selected byte count (0 when the line is empty). */
int ed_select_word(qeaf_editor_t *e, int pos);
/* Canvas coordinate -> byte offset (clamped to the document). */
int ed_offset_at(qeaf_editor_t *e, int x, int y);
/* Byte offset -> canvas position of its glyph cell (top-left of the line).
 * Returns 1 when the position is inside the visible viewport, else 0. */
int ed_pos_xy(qeaf_editor_t *e, int pos, int *x, int *y);
void ed_backspace(qeaf_editor_t *e);
void ed_enter(qeaf_editor_t *e);
void ed_tab(qeaf_editor_t *e);
void ed_undo(qeaf_editor_t *e);
void ed_move_h(qeaf_editor_t *e, int delta);
void ed_move_v(qeaf_editor_t *e, int delta);
void ed_home(qeaf_editor_t *e);
void ed_end(qeaf_editor_t *e);

int ed_line(const qeaf_editor_t *e);
int ed_col(const qeaf_editor_t *e);
int ed_line_count(const qeaf_editor_t *e);

/* Places the caret at a canvas coordinate inside the editor viewport. */
void ed_tap(qeaf_editor_t *e, int x, int y);
void ed_scroll(qeaf_editor_t *e, int lines);
void ed_ensure_visible(qeaf_editor_t *e);

/* Whole-buffer role map for the active file, tokenised on demand. */
const uint8_t *ed_roles(qeaf_editor_t *e);

/* Line helpers, shared with the renderer and the host tests. */
int ed_line_start(const char *text, int line);
int ed_line_length(const char *text, int start);

#endif /* QEAF_EDITOR_H */
