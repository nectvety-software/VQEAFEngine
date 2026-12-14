/* qeaf_check.c - the static check behind the Run button. */
#include "qeaf_check.h"

#include <string.h>

#include "qeaf_code_types.h"
#include "qeaf_code_util.h"
#include "qeaf_samples.h"
#include "qeaf_theme.h"

/* ---- report building ---------------------------------------------------- */

static void row_raw(check_report_t *r, const char *text)
{
    if(r->count >= CHECK_ROWS) return;
    qeaf_copy_trunc(r->rows[r->count], text, CHECK_COLS);
    r->count++;
}

/* Wraps on spaces when it can, hard-cuts when a single token is longer than
 * the console. Without this the Python demo's repr - one 140-character token
 * list - would be clipped to a useless 43 characters. */
static void row_add(check_report_t *r, const char *text)
{
    int n, i = 0;

    if(text == NULL) return;
    n = qeaf_strlen(text);
    if(n == 0) {
        row_raw(r, "");
        return;
    }

    while(i < n && r->count < CHECK_ROWS) {
        int take = n - i;
        int k;

        if(take > CHECK_COLS - 1) {
            take = CHECK_COLS - 1;
            for(k = take; k > 0; k--) {
                if(text[i + k] == ' ') {
                    take = k;
                    break;
                }
            }
            if(take <= 0) take = CHECK_COLS - 1;
        }
        if(r->count >= CHECK_ROWS) return;
        for(k = 0; k < take; k++) r->rows[r->count][k] = text[i + k];
        r->rows[r->count][take] = '\0';
        r->count++;

        i += take;
        while(i < n && text[i] == ' ') i++;
    }
}

int check_flatten(const check_report_t *r, char *out, int cap)
{
    int i, p = 0;

    if(r == NULL || out == NULL || cap <= 0) return 0;
    out[0] = '\0';
    for(i = 0; i < r->count; i++) {
        if(i > 0) p = qeaf_append_str(out, cap, p, "\n");
        p = qeaf_append_str(out, cap, p, r->rows[i]);
    }
    return p;
}

/* ---- checks ------------------------------------------------------------- */

static int count_runs(const uint8_t *roles, int len, uint8_t role)
{
    int i, n = 0;

    for(i = 0; i < len; i++) {
        if(roles[i] != role) continue;
        if(i == 0 || roles[i - 1] != role) n++;
    }
    return n;
}

/* Counts whole words that the tokeniser marked as code. Used for the Rust
 * summary row: `fn` inside a string or a comment must not be counted, which is
 * exactly the bug a plain strstr would introduce on a file full of `r"..."`. */
static int count_word(const char *text, const uint8_t *roles, int len,
                      const char *word)
{
    int w = qeaf_strlen(word);
    int i, n = 0;

    if(w <= 0) return 0;
    for(i = 0; i + w <= len; i++) {
        int k = 0;
        if(i > 0 && qeaf_is_ident_char(text[i - 1])) continue;
        if(i + w < len && qeaf_is_ident_char(text[i + w])) continue;
        while(k < w && (roles[i + k] == QEAF_HL_KEY ||
                        roles[i + k] == QEAF_HL_PROP) &&
              text[i + k] == word[k]) k++;
        if(k == w) n++;
    }
    return n;
}

/* `fn main` in code, where main is the item's own name rather than `main_loop`
 * or the `main` inside a comment. Returns 1 when found. */
static int has_main_fn(const char *text, const uint8_t *roles, int len)
{
    int i;

    for(i = 0; i < len; i++) {
        int j;
        if(roles[i] != QEAF_HL_KEY) continue;
        if(i > 0 && qeaf_is_ident_char(text[i - 1])) continue;
        if(!(text[i] == 'f' && i + 1 < len && text[i + 1] == 'n')) continue;
        if(i + 2 < len && qeaf_is_ident_char(text[i + 2])) continue;
        j = i + 2;
        while(j < len && (text[j] == ' ' || text[j] == '\t')) j++;
        if(j + 4 > len) continue;
        if(text[j] != 'm' || text[j + 1] != 'a' || text[j + 2] != 'i' ||
           text[j + 3] != 'n') continue;
        if(j + 4 < len && qeaf_is_ident_char(text[j + 4])) continue;
        return 1;
    }
    return 0;
}

/* Brackets are only counted where the tokeniser says the byte is plain code,
 * so a bracket inside a string or a comment does not unbalance the file. This
 * is the difference between a check that helps and one that cries wolf. */
static void check_brackets(qeaf_editor_t *ed, check_report_t *r)
{
    const char *text = qeaf_buffer_text(&ed->buf);
    const uint8_t *roles = ed_roles(ed);
    char stack[16];
    int depth = 0, i = 0, line = 1, bad_line = 0, unclosed = 0;
    char msg[64];
    int p = 0;

    while(text[i] != '\0') {
        char c = text[i];

        if(c == '\n') {
            line++;
        } else if(roles[i] == QEAF_HL_PLAIN) {
            if(c == '(' || c == '[' || c == '{') {
                if(depth < (int)sizeof(stack)) stack[depth++] = c;
            } else if(c == ')' || c == ']' || c == '}') {
                char want = (c == ')') ? '(' : ((c == ']') ? '[' : '{');
                if(depth == 0 || stack[depth - 1] != want) {
                    bad_line = line;
                    break;
                }
                depth--;
            }
        }
        i++;
    }

    if(bad_line > 0) {
        p = qeaf_append_str(msg, (int)sizeof(msg), p, "brackets: mismatch at line ");
        p = qeaf_append_int(msg, (int)sizeof(msg), p, bad_line);
        row_add(r, msg);
        return;
    }
    if(depth > 0) {
        unclosed = depth;
        p = qeaf_append_str(msg, (int)sizeof(msg), p, "brackets: ");
        p = qeaf_append_int(msg, (int)sizeof(msg), p, unclosed);
        p = qeaf_append_str(msg, (int)sizeof(msg), p, " left open");
        row_add(r, msg);
        return;
    }
    row_add(r, "brackets: balanced");
}

/* A string run that stops at a newline or at the end of the file without
 * closing on its opening quote is unterminated. Triple-quoted Python and
 * escaped quotes both survive this test because the tokeniser keeps them in
 * one run.
 *
 * Rust raw strings need their own rule: `r#"..."#` starts with `r`, not with a
 * quote, so "closes on the byte it opened with" would report every raw string
 * as unterminated. For those the terminator is the quote plus the same number
 * of hashes, so the run has to end on `#`. */
static int raw_string_hashes(const char *text, int i)
{
    int k = i, n = 0;

    while(text[k] == 'r' || text[k] == 'b') k++;
    while(text[k] == '#') { n++; k++; }
    if(text[k] != '"') return -1;
    return n;
}

static void check_strings(qeaf_editor_t *ed, check_report_t *r)
{
    const char *text = qeaf_buffer_text(&ed->buf);
    const uint8_t *roles = ed_roles(ed);
    int i = 0, line = 1, bad_line = 0;
    char msg[64];
    int p = 0;

    while(text[i] != '\0') {
        if(roles[i] == QEAF_HL_STR) {
            char first = text[i];
            int j = i;
            int hashes = -1;

            if(first == 'r' || first == 'b') hashes = raw_string_hashes(text, i);

            while(text[j] != '\0' && roles[j] == QEAF_HL_STR) {
                if(text[j] == '\n') line++;
                j++;
            }
            if(j > i && (text[j] == '\0' || text[j] == '\n')) {
                char last = text[j - 1];
                int closed;
                if(hashes >= 0)
                    closed = (hashes == 0) ? (last == '"') : (last == '#');
                else
                    closed = (last == first);
                if(!closed) {
                    bad_line = line;
                    break;
                }
            }
            i = j;
            continue;
        }
        if(text[i] == '\n') line++;
        i++;
    }

    if(bad_line > 0) {
        p = qeaf_append_str(msg, (int)sizeof(msg), p, "strings: open at line ");
        p = qeaf_append_int(msg, (int)sizeof(msg), p, bad_line);
        row_add(r, msg);
        return;
    }
    row_add(r, "strings: closed");
}

static void check_structure(qeaf_editor_t *ed, check_report_t *r)
{
    const char *text = qeaf_buffer_text(&ed->buf);
    const uint8_t *roles = ed_roles(ed);
    int len = qeaf_strlen(text);
    int lines = ed_line_count(ed);
    int i, longest = 0;
    char msg[96];
    int p = 0;

    for(i = 0; i < lines; i++) {
        int w = ed_line_length(text, ed_line_start(text, i));
        if(w > longest) longest = w;
    }

    p = qeaf_append_str(msg, (int)sizeof(msg), p, "lines ");
    p = qeaf_append_int(msg, (int)sizeof(msg), p, lines);
    p = qeaf_append_str(msg, (int)sizeof(msg), p, "  longest ");
    p = qeaf_append_int(msg, (int)sizeof(msg), p, longest);
    p = qeaf_append_str(msg, (int)sizeof(msg), p, "  cols ");
    (void)qeaf_append_int(msg, (int)sizeof(msg), p, TH_EDIT_COLS);
    row_add(r, msg);

    p = 0;
    p = qeaf_append_str(msg, (int)sizeof(msg), p, "tokens kw ");
    p = qeaf_append_int(msg, (int)sizeof(msg), p,
                        count_runs(roles, len, QEAF_HL_KEY));
    p = qeaf_append_str(msg, (int)sizeof(msg), p, " str ");
    p = qeaf_append_int(msg, (int)sizeof(msg), p,
                        count_runs(roles, len, QEAF_HL_STR));
    p = qeaf_append_str(msg, (int)sizeof(msg), p, " cmt ");
    p = qeaf_append_int(msg, (int)sizeof(msg), p,
                        count_runs(roles, len, QEAF_HL_CMT));
    p = qeaf_append_str(msg, (int)sizeof(msg), p, " num ");
    (void)qeaf_append_int(msg, (int)sizeof(msg), p,
                          count_runs(roles, len, QEAF_HL_NUM));
    row_add(r, msg);

    /* Markup and stylesheets have no console output, so report what the
     * tokeniser actually found instead of inventing a result. */
    if(ed_lang(ed) == QEAF_LANG_HTML) {
        p = 0;
        p = qeaf_append_str(msg, (int)sizeof(msg), p, "markup tags ");
        p = qeaf_append_int(msg, (int)sizeof(msg), p,
                            count_runs(roles, len, QEAF_HL_TAG));
        p = qeaf_append_str(msg, (int)sizeof(msg), p, " attrs ");
        (void)qeaf_append_int(msg, (int)sizeof(msg), p,
                              count_runs(roles, len, QEAF_HL_ATTR));
        row_add(r, msg);
    } else if(ed_lang(ed) == QEAF_LANG_CSS) {
        p = 0;
        p = qeaf_append_str(msg, (int)sizeof(msg), p, "style props ");
        p = qeaf_append_int(msg, (int)sizeof(msg), p,
                            count_runs(roles, len, QEAF_HL_PROP));
        p = qeaf_append_str(msg, (int)sizeof(msg), p, " values ");
        (void)qeaf_append_int(msg, (int)sizeof(msg), p,
                              count_runs(roles, len, QEAF_HL_NUM));
        row_add(r, msg);
    } else if(ed_lang(ed) == QEAF_LANG_RS) {
        /* Rust has no build step on this device, so the honest thing to report
         * is what a reader can verify by eye: how many items the crate has,
         * and whether main() is among them. */
        int fns = count_word(text, roles, len, "fn");
        int main_fn = has_main_fn(text, roles, len);

        p = 0;
        p = qeaf_append_str(msg, (int)sizeof(msg), p, "rust items: fn ");
        p = qeaf_append_int(msg, (int)sizeof(msg), p, fns);
        p = qeaf_append_str(msg, (int)sizeof(msg), p, " types ");
        (void)qeaf_append_int(msg, (int)sizeof(msg), p,
                              count_runs(roles, len, QEAF_HL_PRE));
        row_add(r, msg);

        row_add(r, main_fn ? "rust: main() found" : "rust: no main()");
    }
}

static void check_demo(qeaf_editor_t *ed, check_report_t *r)
{
    const char *text = qeaf_buffer_text(&ed->buf);
    const char *demo = qeaf_sample_for_lang(ed_lang(ed));
    const char *output = qeaf_sample_output(ed_lang(ed));
    char msg[96];
    int p = 0;

    if(demo == NULL || demo[0] == '\0') {
        row_add(r, "demo: this language has no console output");
        return;
    }
    if(strcmp(text, demo) != 0) {
        row_add(r, "demo output skipped: file edited");
        return;
    }
    if(output == NULL || output[0] == '\0') {
        row_add(r, "demo: nothing printed to a console");
        return;
    }

    p = qeaf_append_str(msg, (int)sizeof(msg), p, "DEMO output (not executed)");
    row_add(r, msg);
    row_add(r, output);
}

/* ---- entry -------------------------------------------------------------- */

void check_run(qeaf_editor_t *ed, check_report_t *out)
{
    char msg[64];
    int p = 0;

    if(out == NULL) return;
    out->count = 0;
    if(ed == NULL) {
        row_add(out, "no editor");
        return;
    }

    p = qeaf_append_str(msg, (int)sizeof(msg), p, "run ");
    (void)qeaf_append_str(msg, (int)sizeof(msg), p, ed_name(ed));
    row_add(out, msg);

    check_structure(ed, out);
    check_brackets(ed, out);
    check_strings(ed, out);
    check_demo(ed, out);
}
