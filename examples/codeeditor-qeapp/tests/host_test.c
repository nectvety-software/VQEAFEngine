/* host_test.c - host-side proofs for the CodeEditor QEAPP core.
 *
 * Everything tested here is freestanding code that ships in the module: the
 * buffer, the tokeniser, the editor state, selection/caret geometry, the
 * app-owned editing toolbar and the Linux key map. main.c itself is not linked,
 * because it needs a real API table; qeaf-run covers that path end to end.
 *
 * Build and run (the Python wrapper does this, with the same zig the module
 * build uses):
 *
 *   zig cc -std=c11 -Wall -Wextra -Werror -I <api> -I src \
 *          -o build/host_test.exe tests/host_test.c \
 *          src/qeaf_editor.c src/qeaf_toolbar.c src/qeaf_keymap.c \
 *          src/qeaf_samples.c src/qeaf_code_buffer.c src/qeaf_code_hl.c
 *
 * qeaf_code_libc.c is deliberately absent: it defines memset/memcpy/strlen,
 * which the host C library already provides.
 */
#include <stdio.h>
#include <string.h>

#include "qeaf_check.h"
#include "qeaf_code_buffer.h"
#include "qeaf_code_hl.h"
#include "qeaf_code_types.h"
#include "qeaf_editor.h"
#include "qeaf_keymap.h"
#include "qeaf_samples.h"
#include "qeaf_theme.h"
#include "qeaf_toolbar.h"

static int g_pass;
static int g_fail;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if(cond) {                                                           \
            g_pass++;                                                        \
        } else {                                                             \
            g_fail++;                                                        \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                    \
    } while(0)

#define CHECK_EQ(got, want)                                                  \
    do {                                                                     \
        long a_ = (long)(got);                                               \
        long b_ = (long)(want);                                              \
        if(a_ == b_) {                                                       \
            g_pass++;                                                        \
        } else {                                                             \
            g_fail++;                                                        \
            printf("FAIL %s:%d  %s == %s  (%ld != %ld)\n",                   \
                   __FILE__, __LINE__, #got, #want, a_, b_);                 \
        }                                                                    \
    } while(0)

/* One editor, reused: the struct is ~22 KB and does not belong on the stack. */
static qeaf_editor_t g_ed;

static int find_off(const char *text, const char *needle)
{
    size_t n = strlen(needle);
    int i;
    if(text == NULL || needle == NULL || n == 0) return -1;
    for(i = 0; text[i] != '\0'; i++)
        if(strncmp(text + i, needle, n) == 0) return i;
    return -1;
}

/* Role of the first byte of `needle`, or -1 when it is not in the text. */
static int role_of(const char *text, int lang, const char *needle)
{
    static uint8_t roles[QEAF_CODE_LEN];
    int off = find_off(text, needle);
    if(off < 0) return -1;
    qeaf_hl_tokenize(text, lang, roles, QEAF_CODE_LEN);
    return (int)roles[off];
}

/* 40 numbered lines, i.e. more than the rows the viewport shows, so the
 * scrolling tests exercise a real scroll range instead of the clamped-to-zero
 * case the five starter files are too short to reach. */
static const char *long_buffer(void)
{
    static char text[512];
    int i, n = 0;

    if(text[0] != '\0') return text;
    for(i = 0; i < 40; i++) {
        text[n++] = 'l';
        text[n++] = 'i';
        text[n++] = 'n';
        text[n++] = 'e';
        text[n++] = (char)('0' + (i / 10) % 10);
        text[n++] = (char)('0' + i % 10);
        text[n++] = '\n';
    }
    text[n] = '\0';
    return text;
}

/* ---- editor state ------------------------------------------------------- */

static void test_init(void)
{
    static const char *const names[ED_FILES] = {
        "main.py", "main.c", "index.html", "style.css", "app.js", "main.rs"
    };
    static const char *const exts[ED_FILES] = {
        "py", "c", "html", "css", "js", "rs"
    };
    static const int langs[ED_FILES] = {
        QEAF_LANG_PY, QEAF_LANG_C, QEAF_LANG_HTML, QEAF_LANG_CSS,
        QEAF_LANG_JS, QEAF_LANG_RS
    };
    int i;

    ed_init(&g_ed);

    CHECK_EQ(g_ed.count, ED_FILES);
    CHECK_EQ(g_ed.active, 0);
    CHECK_EQ(g_ed.scroll_line, 0);
    CHECK_EQ(g_ed.scroll_col, 0);
    CHECK_EQ(ed_line(&g_ed), 0);
    CHECK_EQ(ed_col(&g_ed), 0);
    CHECK_EQ(strcmp(ed_name(&g_ed), "main.py"), 0);
    CHECK_EQ(ed_lang(&g_ed), QEAF_LANG_PY);

    for(i = 0; i < ED_FILES; i++) {
        CHECK_EQ(strcmp(g_ed.files[i].name, names[i]), 0);
        CHECK_EQ(strcmp(g_ed.files[i].ext, exts[i]), 0);
        CHECK_EQ(g_ed.files[i].lang, langs[i]);
        CHECK(strlen(g_ed.files[i].text) > 0);
        /* A sample longer than the buffer would be silently truncated and the
         * tab would look empty at the end, so pin that they all fit. */
        CHECK(strlen(g_ed.files[i].text) < QEAF_CODE_LEN);
    }

    /* The live buffer must start as a copy of the active file, not empty. */
    CHECK_EQ(strcmp(qeaf_buffer_text(&g_ed.buf), qeaf_sample_python), 0);
    /* 23 source lines plus the empty line after the trailing newline. */
    CHECK_EQ(ed_line_count(&g_ed), 24);
}

static void test_samples_are_ascii(void)
{
    int i, k;

    for(i = 0; i < ED_FILES; i++) {
        const char *s = qeaf_sample_at(i);
        CHECK(strlen(s) > 0);
        for(k = 0; s[k] != '\0'; k++) {
            unsigned char c = (unsigned char)s[k];
            /* The runtime raster is an 8x8 ASCII face: any byte >= 128 draws
             * as '?', so a sample must never contain one. */
            if(c != '\n' && (c < 32 || c > 126)) {
                printf("FAIL sample %d has byte 0x%02x at %d\n", i, c, k);
                g_fail++;
            }
        }
    }
    CHECK_EQ(strcmp(qeaf_sample_at(-1), ""), 0);
    CHECK_EQ(strcmp(qeaf_sample_at(ED_FILES), ""), 0);
    CHECK_EQ(strcmp(qeaf_sample_at(99), ""), 0);
}

static void test_select_keeps_edits(void)
{
    ed_init(&g_ed);

    ed_insert(&g_ed, 'Z');
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], 'Z');

    ed_select(&g_ed, 1);
    CHECK_EQ(ed_lang(&g_ed), QEAF_LANG_C);
    CHECK_EQ(strcmp(ed_name(&g_ed), "main.c"), 0);
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], '/');

    /* Back to the first tab: the edit must have survived the round trip. */
    ed_select(&g_ed, 0);
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], 'Z');

    /* Out of range and same-index selects are no-ops, not corruption. */
    ed_select(&g_ed, -1);
    ed_select(&g_ed, ED_FILES);
    ed_select(&g_ed, 0);
    CHECK_EQ(g_ed.active, 0);
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], 'Z');
}

/* ---- editing ------------------------------------------------------------ */

static void test_insert_backspace_undo(void)
{
    ed_init(&g_ed);

    ed_insert(&g_ed, 'h');
    ed_insert(&g_ed, 'i');
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], 'h');
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[1], 'i');
    CHECK_EQ(ed_col(&g_ed), 2);

    ed_backspace(&g_ed);
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], 'h');
    CHECK_EQ(ed_col(&g_ed), 1);

    ed_undo(&g_ed);
    CHECK_EQ(ed_col(&g_ed), 2);

    /* Backspace at offset 0 is a no-op rather than an underflow. */
    ed_home(&g_ed);
    ed_backspace(&g_ed);
    CHECK_EQ(ed_col(&g_ed), 0);
}

static void test_enter_autoindent(void)
{
    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, "if (x) {\n    y();\n}\n");
    g_ed.roles_dirty = 1;

    /* Caret right after the `{` (offset 8): auto-indent adds one level on top
     * of the current line's own indent, which is the behaviour the samples
     * rely on. The old line's text is pushed down, so the new line is four
     * spaces and nothing else. */
    g_ed.buf.cur = 8;
    ed_enter(&g_ed);
    CHECK_EQ(ed_line(&g_ed), 1);
    CHECK_EQ(ed_col(&g_ed), 4);
    CHECK_EQ(ed_line_count(&g_ed), 5);
    CHECK_EQ(ed_line_length(qeaf_buffer_text(&g_ed.buf),
                            ed_line_start(qeaf_buffer_text(&g_ed.buf), 1)), 4);
}

static void test_tab_indents_line(void)
{
    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, "x = 1\n");
    g_ed.buf.cur = 0;

    ed_tab(&g_ed);
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[0], ' ');
    CHECK_EQ(ed_col(&g_ed), 4);
    CHECK_EQ(ed_line_length(qeaf_buffer_text(&g_ed.buf), 0), 9);
}

static void test_caret_movement(void)
{
    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, "abc\nde\nfghi\n");

    g_ed.buf.cur = 0;
    ed_move_h(&g_ed, 2);
    CHECK_EQ(ed_col(&g_ed), 2);

    /* Down keeps the preferred column, so passing a short line does not
     * permanently lose the column on the next move. */
    ed_move_v(&g_ed, 1);
    CHECK_EQ(ed_line(&g_ed), 1);
    CHECK_EQ(ed_col(&g_ed), 2);

    ed_move_v(&g_ed, 1);
    CHECK_EQ(ed_line(&g_ed), 2);
    CHECK_EQ(ed_col(&g_ed), 2);

    ed_end(&g_ed);
    CHECK_EQ(ed_col(&g_ed), 4);

    ed_home(&g_ed);
    CHECK_EQ(ed_col(&g_ed), 0);

    /* The empty line after the trailing newline is a real line, so moving
     * down past `fghi` lands on it and then stays put instead of running off
     * the end of the buffer. */
    ed_move_v(&g_ed, 9);
    CHECK_EQ(ed_line(&g_ed), 3);
    ed_move_v(&g_ed, 1);
    CHECK_EQ(ed_line(&g_ed), 3);
}

static void test_line_helpers(void)
{
    const char *text = "ab\ncde\n\nf";

    CHECK_EQ(ed_line_start(text, 0), 0);
    CHECK_EQ(ed_line_start(text, 1), 3);
    CHECK_EQ(ed_line_start(text, 2), 7);
    CHECK_EQ(ed_line_start(text, 3), 8);
    CHECK_EQ(ed_line_start(NULL, 2), 0);

    CHECK_EQ(ed_line_length(text, 0), 2);
    CHECK_EQ(ed_line_length(text, 3), 3);
    CHECK_EQ(ed_line_length(text, 7), 0);
    CHECK_EQ(ed_line_length(text, 8), 1);
    CHECK_EQ(ed_line_length(NULL, 0), 0);
}

/* ---- tap and scroll ----------------------------------------------------- */

static void tap_line_col(qeaf_editor_t *e, int line, int col)
{
    ed_tap(e, TH_TEXT_X + col * TH_ADV + 1, TH_EDIT_Y + line * TH_LINE_H + 1);
}

static void test_tap_maps_to_offset(void)
{
    ed_init(&g_ed);

    /* Python sample line 4 is `from dataclasses import dataclass`; column 5
     * lands on the `d` of dataclasses. */
    tap_line_col(&g_ed, 4, 5);
    CHECK_EQ(ed_line(&g_ed), 4);
    CHECK_EQ(ed_col(&g_ed), 5);

    tap_line_col(&g_ed, 0, 0);
    CHECK_EQ(ed_line(&g_ed), 0);
    CHECK_EQ(ed_col(&g_ed), 0);

    /* Far right on a short line clamps to the line end, never past it. */
    tap_line_col(&g_ed, 2, 60);
    CHECK_EQ(ed_line(&g_ed), 2);
    CHECK_EQ(ed_col(&g_ed), 3);

    /* A tap above the viewport clamps to the first line rather than going
     * negative: C division truncates toward zero, so this is the case that
     * would silently produce row 0 by luck on one compiler and -1 on another. */
    ed_tap(&g_ed, TH_TEXT_X + 1, TH_EDIT_Y - 40);
    CHECK_EQ(ed_line(&g_ed), 0);

    /* A tap past the last line clamps to it. */
    ed_tap(&g_ed, TH_TEXT_X + 1, TH_EDIT_Y + TH_EDIT_H - 2);
    CHECK_EQ(ed_line(&g_ed), ed_line_count(&g_ed) - 1);
}

static void test_tap_uses_scroll(void)
{
    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, long_buffer());
    ed_scroll(&g_ed, 3);
    CHECK_EQ(g_ed.scroll_line, 3);

    /* Row 0 of the viewport is line 3 once the view has scrolled. */
    tap_line_col(&g_ed, 0, 0);
    CHECK_EQ(ed_line(&g_ed), 3);
    CHECK_EQ(ed_col(&g_ed), 0);
}

static void test_scroll_clamps(void)
{
    ed_init(&g_ed);

    ed_scroll(&g_ed, -10);
    CHECK_EQ(g_ed.scroll_line, 0);

    /* The Python sample is shorter than the viewport, so the maximum scroll is
     * negative: it has to clamp to 0 rather than invert the view. */
    CHECK(ed_line_count(&g_ed) <= TH_EDIT_ROWS);
    ed_scroll(&g_ed, 5);
    CHECK_EQ(g_ed.scroll_line, 0);

    qeaf_buffer_set(&g_ed.buf, long_buffer());
    ed_scroll(&g_ed, 1000);
    CHECK_EQ(g_ed.scroll_line, ed_line_count(&g_ed) - TH_EDIT_ROWS);
    ed_scroll(&g_ed, 1);
    CHECK_EQ(g_ed.scroll_line, ed_line_count(&g_ed) - TH_EDIT_ROWS);
}

static void test_ensure_visible_follows_caret(void)
{
    char many[512];
    int i, n = 0;

    for(i = 0; i < 40; i++) {
        many[n++] = 'x';
        many[n++] = '\n';
    }
    many[n] = '\0';

    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, many);
    g_ed.scroll_line = 0;

    g_ed.buf.cur = ed_line_start(many, 39);
    ed_ensure_visible(&g_ed);
    CHECK_EQ(g_ed.scroll_line, 39 - TH_EDIT_ROWS + 1);

    g_ed.buf.cur = 0;
    ed_ensure_visible(&g_ed);
    CHECK_EQ(g_ed.scroll_line, 0);
}

/* ---- tokeniser ---------------------------------------------------------- */

static void test_roles_python(void)
{
    const char *t = qeaf_sample_python;
    int lang = QEAF_LANG_PY;

    CHECK_EQ(role_of(t, lang, "\"\"\"Editor"), QEAF_HL_STR);
    CHECK_EQ(role_of(t, lang, "from"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "def tokenize"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "return"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "@dataclass"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "# split"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "64"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "print("), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "Token("), QEAF_HL_PROP);
    /* A macro-like constant is plain: Python has no preprocessor and the
     * tokeniser must not invent one. */
    CHECK_EQ(role_of(t, lang, "LIMIT ="), QEAF_HL_PLAIN);
}

static void test_roles_c(void)
{
    const char *t = qeaf_sample_c;
    int lang = QEAF_LANG_C;

    CHECK_EQ(role_of(t, lang, "/* Editor"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "#include"), QEAF_HL_PRE);
    /* The whole directive line is one role, including the header name. */
    CHECK_EQ(role_of(t, lang, "stdint"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "#define"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "64"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "struct"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "return"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "42"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "\"%d"), QEAF_HL_STR);
    /* Function calls are plain in C: only keywords are coloured, so a call is
     * not mistaken for a builtin the way it is in JS/Python. */
    CHECK_EQ(role_of(t, lang, "printf("), QEAF_HL_PLAIN);
}

static void test_roles_html(void)
{
    const char *t = qeaf_sample_html;
    int lang = QEAF_LANG_HTML;

    CHECK_EQ(role_of(t, lang, "<!DOCTYPE"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "<html"), QEAF_HL_TAG);
    CHECK_EQ(role_of(t, lang, "html lang"), QEAF_HL_TAG);
    CHECK_EQ(role_of(t, lang, "lang="), QEAF_HL_ATTR);
    CHECK_EQ(role_of(t, lang, "\"en\""), QEAF_HL_STR);
    CHECK_EQ(role_of(t, lang, "<!-- a card"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "section"), QEAF_HL_TAG);
    /* `64` inside a quoted attribute is part of the string, not a number. */
    CHECK_EQ(role_of(t, lang, "64"), QEAF_HL_STR);
}

static void test_roles_css(void)
{
    const char *t = qeaf_sample_css;
    int lang = QEAF_LANG_CSS;

    CHECK_EQ(role_of(t, lang, "/* Editor"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "--bg"), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "#0b0f14"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "margin"), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "0;"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "0.4"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "@media"), QEAF_HL_PRE);
    /* A selector is a tag role, including the leading dot of a class. */
    CHECK_EQ(role_of(t, lang, "body"), QEAF_HL_TAG);
}

static void test_roles_js(void)
{
    const char *t = qeaf_sample_js;
    int lang = QEAF_LANG_JS;

    CHECK_EQ(role_of(t, lang, "// Editor"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "const"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "class"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "this"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "64"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "console"), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "add("), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "\"limit reached\""), QEAF_HL_STR);
    CHECK_EQ(role_of(t, lang, "LIMIT ="), QEAF_HL_PLAIN);
}

/* Rust is the language where "just reuse the C rules" quietly breaks, so each
 * of these pins one construct that a C-shaped lexer gets wrong. */
static void test_roles_rust(void)
{
    const char *t = qeaf_sample_rs;
    int lang = QEAF_LANG_RS;

    CHECK_EQ(role_of(t, lang, "// Editor"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "pub"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "fn add"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "return"), QEAF_HL_KEY);
    CHECK_EQ(role_of(t, lang, "match"), QEAF_HL_KEY);

    /* Types get the "preprocessor" role so they read apart from own names. */
    CHECK_EQ(role_of(t, lang, "i32"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "usize"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "Some("), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "None =>"), QEAF_HL_PRE);

    /* An attribute is one run, including the identifier inside it. */
    CHECK_EQ(role_of(t, lang, "#[derive"), QEAF_HL_PRE);
    CHECK_EQ(role_of(t, lang, "Debug"), QEAF_HL_PRE);

    /* The nested block comment: the inner star-slash must not end it, so a
     * word after the nest is still comment-coloured. */
    CHECK_EQ(role_of(t, lang, "/* Block"), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "inner "), QEAF_HL_CMT);
    CHECK_EQ(role_of(t, lang, "stays commented"), QEAF_HL_CMT);

    /* `'a` is a lifetime, `'x'` is a char. The tokeniser tells them apart by
     * looking for the closing quote, so both must land on the right role. */
    CHECK_EQ(role_of(t, lang, "'a>"), QEAF_HL_ATTR);
    CHECK_EQ(role_of(t, lang, "'x'"), QEAF_HL_STR);
    CHECK_EQ(role_of(t, lang, "' '"), QEAF_HL_STR);

    /* A raw string is delimited by hashes; it must not be left half-open. */
    CHECK_EQ(role_of(t, lang, "r#\""), QEAF_HL_STR);
    CHECK_EQ(role_of(t, lang, "none\"#"), QEAF_HL_STR);

    CHECK_EQ(role_of(t, lang, "64"), QEAF_HL_NUM);
    CHECK_EQ(role_of(t, lang, "42"), QEAF_HL_NUM);

    /* Calls, definitions and macro invocations are properties. A generic
     * definition must not lose its colour just because `<` follows the name,
     * and the `!` of a macro is not the `!=` operator. */
    CHECK_EQ(role_of(t, lang, "add(p"), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "first_word"), QEAF_HL_PROP);
    CHECK_EQ(role_of(t, lang, "println!"), QEAF_HL_PROP);
}

static void test_rust_edges(void)
{
    static uint8_t roles[QEAF_CODE_LEN];
    int lang = QEAF_LANG_RS;

    /* An unterminated block comment must consume the rest of the file, not
     * reopen as code after the first newline. */
    {
        const char *s = "/* open\nstill comment\n";
        int i, all_comment = 1;
        qeaf_hl_tokenize(s, lang, roles, QEAF_CODE_LEN);
        for(i = 0; s[i] != '\0'; i++)
            if(s[i] != '\n' && roles[i] != QEAF_HL_CMT) all_comment = 0;
        CHECK(all_comment);
    }

    /* `a != b` : the `!` is an operator, so `a` must not become a call. */
    CHECK_EQ(role_of("let x = a != b;\n", lang, "a "), QEAF_HL_PLAIN);

    /* A keyword inside a string or a comment is not a keyword. */
    CHECK_EQ(role_of("// fn main\n", lang, "fn"), QEAF_HL_CMT);
    CHECK_EQ(role_of("let s = \"fn main\";\n", lang, "fn"), QEAF_HL_STR);

    /* A raw string with no hashes, and one with two. */
    CHECK_EQ(role_of("let a = r\"plain\";\n", lang, "plain"), QEAF_HL_STR);
    CHECK_EQ(role_of("let a = r##\"x\"y\"##;\n", lang, "x"), QEAF_HL_STR);

    /* A lifetime that is not followed by an identifier is just punctuation;
     * it must be consumed without colouring the rest of the line. */
    qeaf_hl_tokenize("let c = ';\n", lang, roles, QEAF_CODE_LEN);
    CHECK_EQ(roles[0], QEAF_HL_KEY);
}

/* The Run report must not report a Rust raw string as unterminated, and must
 * still catch a genuinely broken one. This drives check_run through the
 * editor instead of calling the static helpers. */
static void test_check_rust(void)
{
    static check_report_t r;
    char flat[CHECK_ROWS * CHECK_COLS];

    ed_init(&g_ed);
    ed_select(&g_ed, ED_FILES - 1);
    CHECK_EQ(ed_lang(&g_ed), QEAF_LANG_RS);

    check_run(&g_ed, &r);
    check_flatten(&r, flat, (int)sizeof(flat));
    CHECK(strstr(flat, "strings: closed") != NULL);
    CHECK(strstr(flat, "brackets: balanced") != NULL);
    CHECK(strstr(flat, "rust: main() found") != NULL);

    /* Drop the closing quote of the raw string: the report must now name the
     * line instead of claiming the file is fine. */
    {
        int off = find_off(qeaf_buffer_text(&g_ed.buf), "none\"#");
        CHECK(off > 0);
        g_ed.buf.text[off + 4] = '\0';
        g_ed.buf.len = off + 4;
        g_ed.roles_dirty = 1;
        g_ed.buf.cur = off;
        check_run(&g_ed, &r);
        check_flatten(&r, flat, (int)sizeof(flat));
        CHECK(strstr(flat, "strings: open at line") != NULL);
    }
}

static void test_tokenizer_edges(void)
{
    static uint8_t roles[QEAF_CODE_LEN];

    /* No language: everything stays plain instead of being guessed at. */
    qeaf_hl_tokenize("if (x) return 1;\n", QEAF_LANG_NONE, roles, QEAF_CODE_LEN);
    CHECK_EQ(roles[0], QEAF_HL_PLAIN);

    /* Degenerate inputs must not write past the cap or crash. */
    memset(roles, 0x7f, sizeof(roles));
    qeaf_hl_tokenize("int x;\n", QEAF_LANG_C, roles, 0);
    CHECK_EQ(roles[0], 0x7f);
    qeaf_hl_tokenize(NULL, QEAF_LANG_C, roles, QEAF_CODE_LEN);
    qeaf_hl_tokenize("int x;\n", QEAF_LANG_C, NULL, QEAF_CODE_LEN);

    /* A cap smaller than the text leaves the tail untouched. */
    memset(roles, 0x7f, sizeof(roles));
    qeaf_hl_tokenize("int x;\n", QEAF_LANG_C, roles, 4);
    CHECK_EQ(roles[0], QEAF_HL_KEY);
    CHECK_EQ(roles[3], 0x7f);
}

static void test_roles_cache_invalidates(void)
{
    ed_init(&g_ed);

    /* ed_roles tokenises lazily; an edit has to invalidate the map or the
     * caret would move through stale colouring. Line 0 starts as a Python
     * docstring, so a `#` at the same offset must re-colour it as a comment. */
    CHECK_EQ(ed_roles(&g_ed)[0], QEAF_HL_STR);
    CHECK_EQ(g_ed.roles_dirty, 0);

    ed_home(&g_ed);
    ed_insert(&g_ed, '#');
    CHECK_EQ(g_ed.roles_dirty, 1);
    CHECK_EQ(ed_roles(&g_ed)[0], QEAF_HL_CMT);
    CHECK_EQ(g_ed.roles_dirty, 0);

    /* Switching tabs re-tokenises too, in the new file's language. */
    ed_select(&g_ed, 1);
    CHECK_EQ(g_ed.roles_dirty, 1);
    CHECK_EQ(ed_roles(&g_ed)[0], QEAF_HL_CMT);
}

/* ---- selection / caret geometry ---------------------------------------- */

static void test_select_and_insert_text(void)
{
    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, "alpha beta\ngamma\n");
    g_ed.roles_dirty = 1;

    CHECK_EQ(ed_select_word(&g_ed, 7), 4); /* "beta" */
    CHECK_EQ(g_ed.buf.sel_a, 6);
    CHECK_EQ(g_ed.buf.sel_b, 10);
    CHECK_EQ(qeaf_buffer_text(&g_ed.buf)[6], 'b');

    /* Inserting text replaces the selected word and invalidates roles. */
    CHECK_EQ(ed_insert_text(&g_ed, "two words"), 9);
    CHECK_EQ(strcmp(qeaf_buffer_text(&g_ed.buf), "alpha two words\ngamma\n"), 0);
    CHECK_EQ(g_ed.roles_dirty, 1);
    CHECK(!qeaf_buffer_has_sel(&g_ed.buf));

    /* Selecting a range and deleting removes exactly that range. */
    ed_set_selection(&g_ed, 0, 5);
    CHECK_EQ(ed_delete_selection(&g_ed), 1);
    CHECK_EQ(strcmp(qeaf_buffer_text(&g_ed.buf), " two words\ngamma\n"), 0);

    /* Selecting an empty line selects nothing rather than crashing. */
    qeaf_buffer_set(&g_ed.buf, "x\n\ny\n");
    CHECK_EQ(ed_select_word(&g_ed, 2), 0);
}

static void test_editor_metrics_and_offsets(void)
{
    int x = 0, y = 0;
    ed_init(&g_ed);
    qeaf_buffer_set(&g_ed.buf, "0123456789\nabcdef\n");

    CHECK_EQ(g_ed.cell_w, TH_ADV);
    CHECK_EQ(g_ed.text_x, TH_TEXT_X);
    CHECK_EQ(g_ed.line_h, TH_LINE_H);
    CHECK_EQ(ed_offset_at(&g_ed, TH_TEXT_X + 3 * TH_ADV + 1,
                          TH_EDIT_Y + TH_LINE_H + 1), 14);
    CHECK_EQ(ed_pos_xy(&g_ed, 14, &x, &y), 1);
    CHECK_EQ(x, TH_TEXT_X + 3 * TH_ADV);
    CHECK_EQ(y, TH_EDIT_Y + TH_LINE_H);

    /* Scaled layout: a 24 px cell makes rows taller and fewer fit, and the
     * same tap hits the scaled cell. */
    ed_set_layout(&g_ed, 24, 96);
    CHECK_EQ(g_ed.cell_w, 24);
    CHECK_EQ(g_ed.line_h, 32);
    CHECK_EQ(g_ed.text_x, 104);
    CHECK_EQ(ed_offset_at(&g_ed, 104 + 4 * 24 + 1, TH_EDIT_Y + 32 + 1), 15);
    CHECK_EQ(ed_pos_xy(&g_ed, 15, &x, &y), 1);
    CHECK_EQ(x, 104 + 4 * 24);
    CHECK_EQ(y, TH_EDIT_Y + 32);
    CHECK(TH_EDIT_ROWS >= g_ed.rows);
}

/* ---- editing toolbar ---------------------------------------------------- */

static void check_toolbar_bounds(const qeaf_tb_key_t *keys, int n)
{
    int i, j;

    for(i = 0; i < n; i++) {
        CHECK(keys[i].w > 0);
        CHECK(keys[i].h > 0);
        CHECK(keys[i].x >= 0);
        CHECK(keys[i].x + keys[i].w <= TH_W);
        CHECK(keys[i].y >= TH_KEYBAR_Y);
        CHECK(keys[i].y + keys[i].h <= TH_KB_Y);
        CHECK(keys[i].label[0] != '\0');
        CHECK_EQ(tb_hit(keys[i].x + keys[i].w / 2,
                        keys[i].y + keys[i].h / 2, keys, n), i);
        for(j = i + 1; j < n; j++) {
            int overlap = keys[i].x < keys[j].x + keys[j].w &&
                          keys[j].x < keys[i].x + keys[i].w &&
                          keys[i].y < keys[j].y + keys[j].h &&
                          keys[j].y < keys[i].y + keys[i].h;
            CHECK(!overlap);
        }
    }
}

static void test_toolbar(void)
{
    static qeaf_tb_key_t bar[TB_BAR_KEYS];
    static const uint8_t kinds[TB_BAR_KEYS] = {
        TB_TAB, TB_LEFT, TB_RIGHT, TB_UP, TB_DOWN,
        TB_UNDO, TB_DEL, TB_ENTER, TB_RUN
    };
    int i;

    CHECK_EQ(tb_layout(bar, TB_BAR_KEYS), TB_BAR_KEYS);
    CHECK_EQ(tb_layout(bar, TB_BAR_KEYS - 1), 0);
    CHECK_EQ(tb_layout(NULL, TB_BAR_KEYS), 0);

    check_toolbar_bounds(bar, TB_BAR_KEYS);
    for(i = 0; i < TB_BAR_KEYS; i++) CHECK_EQ(bar[i].kind, kinds[i]);
    /* The toolbar must stay above the system keyboard band. */
    CHECK_EQ(bar[TB_BAR_KEYS - 1].y + bar[TB_BAR_KEYS - 1].h, TH_KB_Y - 12);
    CHECK_EQ(tb_hit(0, 0, bar, TB_BAR_KEYS), -1);
    CHECK_EQ(tb_hit(0, TH_H, bar, TB_BAR_KEYS), -1);
}

/* ---- key map ------------------------------------------------------------ */

static void test_keymap_letters(void)
{
    CHECK_EQ(qk_hw_char(QK_KEY_A, 0), 'a');
    CHECK_EQ(qk_hw_char(QK_KEY_A, 1), 'A');
    CHECK_EQ(qk_hw_char(16, 0), 'q');
    CHECK_EQ(qk_hw_char(16, 1), 'Q');
    CHECK_EQ(qk_hw_char(44, 0), 'z');
    CHECK_EQ(qk_hw_char(44, 1), 'Z');
}

static void test_keymap_digits_and_punctuation(void)
{
    /* KEY_2 = 3, and shift+2 is '@' — the single most-used symbol in Python
     * decorators, so a wrong column here is visible immediately. */
    CHECK_EQ(qk_hw_char(3, 0), '2');
    CHECK_EQ(qk_hw_char(3, 1), '@');
    CHECK_EQ(qk_hw_char(11, 0), '0');
    CHECK_EQ(qk_hw_char(11, 1), ')');
    CHECK_EQ(qk_hw_char(26, 1), '{');
    CHECK_EQ(qk_hw_char(27, 1), '}');
    CHECK_EQ(qk_hw_char(40, 1), '"');
    CHECK_EQ(qk_hw_char(43, 1), '|');
    CHECK_EQ(qk_hw_char(53, 1), '?');
    CHECK_EQ(qk_hw_char(57, 0), ' ');
}

static void test_keymap_actions_are_not_characters(void)
{
    /* These codes are actions. Returning a character for them would type
     * control bytes into the buffer instead of moving the caret. */
    CHECK_EQ(qk_hw_char(QK_KEY_ENTER, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_BACKSPACE, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_TAB, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_DELETE, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_UP, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_DOWN, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_LEFT, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_RIGHT, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_HOME, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_END, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_LEFTSHIFT, 0), 0);
    CHECK_EQ(qk_hw_char(QK_KEY_LEFTCTRL, 0), 0);
    CHECK_EQ(qk_hw_char(0, 0), 0);
    CHECK_EQ(qk_hw_char(255, 0), 0);
}

static void test_keymap_table_shape(void)
{
    char plain[256];
    int code, k;

    /* Every reachable code maps to printable ASCII, so nothing can insert a
     * byte the 8x8 raster cannot draw. */
    memset(plain, 0, sizeof(plain));
    for(code = 0; code < 256; code++) {
        char c = qk_hw_char((uint32_t)code, 0);
        if(c == 0) continue;
        CHECK(c >= 32 && c <= 126);
        if(plain[(unsigned char)c] != 0) {
            printf("FAIL code %d duplicates '%c' (also code %d)\n", code, c,
                   plain[(unsigned char)c]);
            g_fail++;
        }
        plain[(unsigned char)c] = (char)code;
    }

    /* 26 letters + 10 digits + 11 punctuation + space = 48 distinct keys.
     * The shifted symbols (!@#$...) are deliberately not counted: they share a
     * key with a digit, which is why the plain column is what identifies one. */
    k = 0;
    for(code = 32; code <= 126; code++) if(plain[code] != 0) k++;
    CHECK_EQ(k, 48);

    /* The device's own numbering, pinned: these are Linux KEY_* values, not
     * ASCII. If someone "simplifies" the table back to ASCII, these fail. */
    CHECK_EQ(QK_KEY_A, 30);
    CHECK_EQ(QK_KEY_ENTER, 28);
    CHECK_EQ(QK_KEY_BACKSPACE, 14);
    CHECK_EQ(QK_KEY_UP, 103);
}

/* ---- main --------------------------------------------------------------- */

int main(void)
{
    test_init();
    test_samples_are_ascii();
    test_select_keeps_edits();
    test_insert_backspace_undo();
    test_enter_autoindent();
    test_tab_indents_line();
    test_caret_movement();
    test_line_helpers();
    test_tap_maps_to_offset();
    test_tap_uses_scroll();
    test_scroll_clamps();
    test_ensure_visible_follows_caret();
    test_roles_python();
    test_roles_c();
    test_roles_html();
    test_roles_css();
    test_roles_js();
    test_roles_rust();
    test_rust_edges();
    test_check_rust();
    test_tokenizer_edges();
    test_roles_cache_invalidates();
    test_select_and_insert_text();
    test_editor_metrics_and_offsets();
    test_toolbar();
    test_keymap_letters();
    test_keymap_digits_and_punctuation();
    test_keymap_actions_are_not_characters();
    test_keymap_table_shape();

    printf("host_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
