/* qeaf_keymap.h - Linux input-event code -> character.
 *
 * QEAF_INPUT_KEY carries a Linux input-event `code`, not an ASCII byte:
 * KEY_A is 30 and KEY_UP is 103, so a table indexed by ASCII 32..126 types
 * garbage. Keeping the mapping in its own unit (instead of a static table
 * inside main.c) is what lets the host test pin the numbers: a regression to
 * "treat the code as ASCII" would otherwise only show up on the device.
 *
 * Only character keys are here. Modifiers and the keys that move the caret or
 * change the text are reported as 0 and handled by the caller, because they
 * are actions, not characters.
 */
#ifndef QEAF_KEYMAP_H
#define QEAF_KEYMAP_H

#include <stdint.h>

/* The codes this app reacts to by name, so the call sites read as keys rather
 * than as magic numbers. Values are Linux KEY_* constants. */
#define QK_KEY_ENTER      28
#define QK_KEY_LEFTSHIFT  42
#define QK_KEY_RIGHTSHIFT 54
#define QK_KEY_LEFTCTRL   29
#define QK_KEY_BACKSPACE  14
#define QK_KEY_TAB        15
#define QK_KEY_DELETE     111
#define QK_KEY_HOME       102
#define QK_KEY_END        107
#define QK_KEY_LEFT       105
#define QK_KEY_RIGHT      106
#define QK_KEY_UP         103
#define QK_KEY_DOWN       108
#define QK_KEY_A          30
/* Android-style back (sent by qeaf-run's edge-back gesture) and Escape. */
#define QK_KEY_ESC        1
#define QK_KEY_BACK       158

/* The character `code` types, or 0 when the code is not a character key.
 * `shift` selects the upper symbol of the key (KEY_2 -> '@'). */
char qk_hw_char(uint32_t code, int shift);

#endif /* QEAF_KEYMAP_H */
