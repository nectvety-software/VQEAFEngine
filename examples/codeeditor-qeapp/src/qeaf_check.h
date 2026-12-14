/* qeaf_check.h - what "Run" can honestly do without an interpreter.
 *
 * The runtime has no exec, no libc and no interpreter, so a Python or C file
 * cannot be executed on the device. What *can* be done is everything the app
 * already has the machinery for: tokenise the file and report on it. That is a
 * real check - it catches the mistakes that actually happen on a phone
 * keyboard - and it never pretends to be a program run.
 *
 * The one exception is the shipped demo: its output was worked out by hand, so
 * the console shows it labelled DEMO, and only while the file is still
 * byte-identical to the demo. Edit one character and the label disappears
 * rather than showing output that no longer applies.
 */
#ifndef QEAF_CHECK_H
#define QEAF_CHECK_H

#include "qeaf_editor.h"

#define CHECK_ROWS 18
#define CHECK_COLS 44

typedef struct {
    char rows[CHECK_ROWS][CHECK_COLS];
    int count;
} check_report_t;

/* Fills `out` with wrapped console rows for the active file. */
void check_run(qeaf_editor_t *ed, check_report_t *out);

/* The rows as one newline-separated string, for logging and for the host
 * test. Truncated to `cap`; always NUL terminated. */
int check_flatten(const check_report_t *r, char *out, int cap);

#endif /* QEAF_CHECK_H */
