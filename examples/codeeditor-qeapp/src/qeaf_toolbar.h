/* qeaf_toolbar.h - app-owned editing toolbar above the system keyboard.
 *
 * The Code Editor does NOT draw an input keyboard: characters and Telex come
 * from the OS keyboard through qeaf_ime_*. This bar only holds editing
 * actions (Tab, caret arrows, Undo, Delete, Return, Run) that are part of the
 * editor itself. Geometry is pure arithmetic so the renderer and the hit test
 * share one source and cannot drift apart.
 */
#ifndef QEAF_TOOLBAR_H
#define QEAF_TOOLBAR_H

#include <stdint.h>

#define TB_TAB   0
#define TB_LEFT  1
#define TB_RIGHT 2
#define TB_UP    3
#define TB_DOWN  4
#define TB_UNDO  5
#define TB_DEL   6
#define TB_ENTER 7
#define TB_RUN   8

#define TB_BAR_KEYS 9

typedef struct {
    uint8_t kind;
    char label[8];
    int x, y, w, h;
} qeaf_tb_key_t;

/* Fills `out` with the editing toolbar. Returns TB_BAR_KEYS, or 0 when the
 * buffer is too small or NULL. */
int tb_layout(qeaf_tb_key_t *out, int cap);

/* Index of the toolbar button containing (x,y), or -1. */
int tb_hit(int x, int y, const qeaf_tb_key_t *keys, int n);

#endif /* QEAF_TOOLBAR_H */
