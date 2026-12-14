/* qeaf_samples.c - the five starter files.
 *
 * They live in rodata, not bss: the package carries them, and swapping a tab
 * copies one of these into the single live buffer. Each sample is written to
 * exercise the roles the tokeniser actually distinguishes (keywords, strings,
 * comments, numbers, preprocessor, tags, attributes, properties) so the
 * highlighting is visible on first launch instead of needing to be typed in.
 *
 * ASCII only: the runtime's raster maps every byte >= 128 to its placeholder
 * glyph, so accented text would render as '?'.
 */
#include "qeaf_samples.h"

#include "qeaf_code_types.h"

const char qeaf_sample_python[] =
    "\"\"\"Editor demo: Python.\n"
    "Tabs switch language; the keyboard edits the live buffer.\n"
    "\"\"\"\n"
    "\n"
    "from dataclasses import dataclass\n"
    "\n"
    "LIMIT = 64\n"
    "\n"
    "\n"
    "@dataclass\n"
    "class Token:\n"
    "    kind: str\n"
    "    text: str\n"
    "\n"
    "\n"
    "def tokenize(source: str) -> list:\n"
    "    # split on whitespace, keep it simple\n"
    "    words = source.split()\n"
    "    return [Token(\"word\", w) for w in words if len(w) <= LIMIT]\n"
    "\n"
    "\n"
    "if __name__ == \"__main__\":\n"
    "    print(tokenize(\"def f(): return 42\"))\n";

const char qeaf_sample_c[] =
    "/* Editor demo: C.\n"
    " * Freestanding: no libc, no float, no division helper.\n"
    " */\n"
    "#include <stdint.h>\n"
    "#include <stdio.h>\n"
    "\n"
    "#define LIMIT 64\n"
    "\n"
    "struct point {\n"
    "    int x;\n"
    "    int y;\n"
    "};\n"
    "\n"
    "static int add(struct point p, int n)\n"
    "{\n"
    "    if (n < 0) {\n"
    "        return p.x - n;\n"
    "    }\n"
    "    return p.x + n * LIMIT;\n"
    "}\n"
    "\n"
    "int main(void)\n"
    "{\n"
    "    struct point p = {1, 2};\n"
    "    printf(\"%d\\n\", add(p, 42));\n"
    "    return 0;\n"
    "}\n";

const char qeaf_sample_html[] =
    "<!DOCTYPE html>\n"
    "<html lang=\"en\">\n"
    "  <head>\n"
    "    <meta charset=\"utf-8\">\n"
    "    <title>Editor demo</title>\n"
    "    <link rel=\"stylesheet\" href=\"style.css\">\n"
    "  </head>\n"
    "  <body>\n"
    "    <!-- a card: tag, attribute and comment roles -->\n"
    "    <section class=\"card\">\n"
    "      <h1>Hello</h1>\n"
    "      <p>Rendered by <strong>VQEAF</strong>.</p>\n"
    "      <img src=\"logo.png\" alt=\"logo\" width=\"64\">\n"
    "    </section>\n"
    "    <script src=\"app.js\"></script>\n"
    "  </body>\n"
    "</html>\n";

const char qeaf_sample_css[] =
    "/* Editor demo: CSS */\n"
    ":root {\n"
    "  --bg: #0b0f14;\n"
    "  --fg: #e8eef4;\n"
    "  --accent: #00c853;\n"
    "}\n"
    "\n"
    "body {\n"
    "  margin: 0;\n"
    "  padding: 16px;\n"
    "  background: var(--bg);\n"
    "  color: var(--fg);\n"
    "  font-family: monospace;\n"
    "}\n"
    "\n"
    ".card {\n"
    "  border: 1px solid #2a3a49;\n"
    "  border-radius: 12px;\n"
    "  box-shadow: 0 2px 8px rgba(0, 0, 0, 0.4);\n"
    "}\n"
    "\n"
    "@media (max-width: 480px) {\n"
    "  .card {\n"
    "    padding: 8px;\n"
    "  }\n"
    "}\n";

const char qeaf_sample_js[] =
    "// Editor demo: JavaScript\n"
    "const LIMIT = 64;\n"
    "\n"
    "class Counter {\n"
    "  constructor(start = 0) {\n"
    "    this.value = start;\n"
    "  }\n"
    "\n"
    "  add(n) {\n"
    "    this.value += n;\n"
    "    return this.value > LIMIT;\n"
    "  }\n"
    "}\n"
    "\n"
    "const counter = new Counter(40);\n"
    "const over = counter.add(30);\n"
    "\n"
    "if (over) {\n"
    "  console.log(\"limit reached\", counter.value);\n"
    "} else {\n"
    "  console.log(\"still under\", counter.value);\n"
    "}\n";

/* The Rust demo deliberately exercises the constructs that make Rust lexing
 * different from C: a lifetime, a nested block comment, an attribute, a raw
 * string, a char literal beside a lifetime, and a macro invocation. If the
 * tokeniser regresses on any of them it shows up on the first frame. */
const char qeaf_sample_rs[] =
    "// Editor demo: Rust\n"
    "// Freestanding: no std, no allocator, no panic unwinding.\n"
    "\n"
    "const LIMIT: usize = 64;\n"
    "\n"
    "#[derive(Debug, Clone, Copy)]\n"
    "pub struct Point {\n"
    "    x: i32,\n"
    "    y: i32,\n"
    "}\n"
    "\n"
    "/* Block comments nest in Rust, so this /* inner */ stays commented. */\n"
    "pub fn add(p: Point, n: i32) -> i32 {\n"
    "    if n < 0 {\n"
    "        return p.x - n;\n"
    "    }\n"
    "    p.x + n * LIMIT as i32\n"
    "}\n"
    "\n"
    "pub fn first_word<'a>(text: &'a str) -> &'a str {\n"
    "    match text.find(' ') {\n"
    "        Some(i) => &text[..i],\n"
    "        None => text,\n"
    "    }\n"
    "}\n"
    "\n"
    "pub fn banner() {\n"
    "    let raw = r#\"say \"hi\" \\ none\"#;\n"
    "    let c = 'x';\n"
    "    log(raw, c);\n"
    "}\n"
    "\n"
    "pub fn main() {\n"
    "    let p = Point { x: 1, y: 2 };\n"
    "    println!(\"{}\", add(p, 42));\n"
    "    banner();\n"
    "}\n";

const char *qeaf_sample_at(int index)
{
    switch(index) {
    case 0: return qeaf_sample_python;
    case 1: return qeaf_sample_c;
    case 2: return qeaf_sample_html;
    case 3: return qeaf_sample_css;
    case 4: return qeaf_sample_js;
    case 5: return qeaf_sample_rs;
    default: return "";
    }
}

/* A switch, not a `const char *const[]`: on aarch64 clang materialises a
 * pointer table as PC-relative offsets in .rodata, and qenlink rejects that
 * relocation. See the note in qeaf_editor.c. */
const char *qeaf_sample_for_lang(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY: return qeaf_sample_python;
    case QEAF_LANG_C: return qeaf_sample_c;
    case QEAF_LANG_HTML: return qeaf_sample_html;
    case QEAF_LANG_CSS: return qeaf_sample_css;
    case QEAF_LANG_JS: return qeaf_sample_js;
    case QEAF_LANG_RS: return qeaf_sample_rs;
    default: return "";
    }
}

/* ---- new-project starters ---------------------------------------------- */

static const char tpl_python[] =
    "# main.py\n"
    "\n"
    "\n"
    "def main():\n"
    "    print(\"hello\")\n"
    "\n"
    "\n"
    "main()\n";

static const char tpl_c[] =
    "/* main.c */\n"
    "#include <stdio.h>\n"
    "\n"
    "int main(void)\n"
    "{\n"
    "    printf(\"hello\\n\");\n"
    "    return 0;\n"
    "}\n";

static const char tpl_html[] =
    "<!DOCTYPE html>\n"
    "<html>\n"
    "  <head>\n"
    "    <title>Hello</title>\n"
    "  </head>\n"
    "  <body>\n"
    "    <h1>Hello</h1>\n"
    "  </body>\n"
    "</html>\n";

static const char tpl_css[] =
    "body {\n"
    "  margin: 0;\n"
    "  color: #e8eef4;\n"
    "}\n";

static const char tpl_js[] =
    "// main.js\n"
    "function main() {\n"
    "  console.log(\"hello\");\n"
    "}\n"
    "\n"
    "main();\n";

static const char tpl_rs[] =
    "// main.rs\n"
    "\n"
    "fn main() {\n"
    "    println!(\"hello\");\n"
    "}\n";

const char *qeaf_sample_template(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY: return tpl_python;
    case QEAF_LANG_C: return tpl_c;
    case QEAF_LANG_HTML: return tpl_html;
    case QEAF_LANG_CSS: return tpl_css;
    case QEAF_LANG_JS: return tpl_js;
    case QEAF_LANG_RS: return tpl_rs;
    default: return "";
    }
}

const char *qeaf_template_name(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY: return "main.py";
    case QEAF_LANG_C: return "main.c";
    case QEAF_LANG_HTML: return "index.html";
    case QEAF_LANG_CSS: return "style.css";
    case QEAF_LANG_JS: return "main.js";
    case QEAF_LANG_RS: return "main.rs";
    default: return "main.txt";
    }
}

const char *qeaf_template_ext(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY: return "py";
    case QEAF_LANG_C: return "c";
    case QEAF_LANG_HTML: return "html";
    case QEAF_LANG_CSS: return "css";
    case QEAF_LANG_JS: return "js";
    case QEAF_LANG_RS: return "rs";
    default: return "txt";
    }
}

/* Worked out by hand from the demo source, not captured from a run:
 *   C    add({1,2}, 42) returns 1 + 42 * 64 = 2689, printed with "%d\n"
 *   JS   Counter(40).add(30) leaves 70, which is > LIMIT (64), so the first
 *        branch logs "limit reached" and 70
 *   PY   repr of the four dataclass instances the demo tokenises
 *   RS   add({1,2}, 42) returns 1 + 42 * 64 = 2689, printed with "{}"
 * The other two print nothing to a console. */
const char *qeaf_sample_output(int lang)
{
    switch(lang) {
    case QEAF_LANG_PY:
        return "[Token(kind='word', text='def'), "
               "Token(kind='word', text='f():'), "
               "Token(kind='word', text='return'), "
               "Token(kind='word', text='42')]";
    case QEAF_LANG_C:
        return "2689";
    case QEAF_LANG_JS:
        return "limit reached 70";
    case QEAF_LANG_RS:
        return "2689";
    default:
        return "";
    }
}
