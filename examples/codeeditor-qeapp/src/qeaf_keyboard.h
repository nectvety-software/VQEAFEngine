/* qeaf_keyboard.h - on-screen keyboard geometry and hit testing.
 *
 * The device has no key path other than the physical buttons: `qeaf-run` only
 * forwards EV_KEY events, and a phone has none of those beyond power/volume.
 * A code editor therefore has to draw its own keyboard. The layout is pure
 * geometry, so the renderer and the hit test share one function and cannot
 * drift apart - the classic cause of a key that draws in one place and
 * responds in another.
 */
#ifndef QEAF_KEYBOARD_H
#define QEAF_KEYBOARD_H

#include <stdint.h>

#define QK_CHAR 0
#define QK_BACK 1
#define QK_ENTER 2
#define QK_SHIFT 3
#define QK_LAYER 4
#define QK_SPACE 5
#define QK_TAB 6
#define QK_LEFT 7
#define QK_RIGHT 8
#define QK_UP 9
#define QK_DOWN 10
#define QK_UNDO 11
#define QK_RUN 12

#define QK_MAX_KEYS 64
#define QK_BAR_KEYS 7

typedef struct {
    uint8_t kind;
    char ch; /* QK_CHAR only */
    char label[8];
    int x, y, w, h;
} qeaf_key_t;

/* Fills `out` with the keyboard for `layer` (0 letters, 1 symbols) and the
 * current shift state. Returns the number of keys written. */
int kb_layout(int layer, int shift, qeaf_key_t *out, int cap);

/* The row of editing keys above the keyboard. */
int kb_keybar_layout(qeaf_key_t *out, int cap);

/* Index of the key containing (x,y), or -1. Works for both layouts. */
int kb_hit(int x, int y, const qeaf_key_t *keys, int n);

#endif /* QEAF_KEYBOARD_H */
