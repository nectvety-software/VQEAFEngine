/* Terminal QEAPP - interactive text command line on QEAPP native ABI v6.
 *
 * A terminal *style* application, not a host shell. ABI v6 has no exec,
 * process-spawn or shell API; every command below is implemented in this
 * module and every runtime fact is read from the qeaf_app_api_v6 table.
 *
 * Input:
 *   - host simulator: qeaf-sim --keys <evdev-code,...> (one event per code)
 *   - touch/device:   the on-screen 5-row keyboard
 *
 * All state is file-static; no libc, no allocator, no syscall.
 */
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_visual_feedback.h"

#define TERM_W 720
#define TERM_H 1560

#define COLOR_BG          0x0841
#define COLOR_PANEL       0x10A2
#define COLOR_HIST        0x0861
#define COLOR_TEXT        0xEF7D
#define COLOR_MUTED       0x8410
#define COLOR_ACCENT      0x07E0
#define COLOR_KEY         0x2125
#define COLOR_KEY_SPECIAL 0x18E3
#define COLOR_ENTER       0x2D92
#define COLOR_HINT        0x630C
#define COLOR_ERROR       0xF800

#define CMD_MAX       64
#define LINE_MAX      96
#define HIST_COLS     42
#define HIST_MAX      40
#define HIST_VISIBLE  29
#define HIST_LINE_H   28

#define HIST_X        16
#define HIST_Y        140
#define HIST_W        688
#define PROMPT_X      24
#define PROMPT_Y      994

/* QEAF OS keyboard geometry (tools/ui-kit/nova-kb.c, ui_unit = 720/360 = 2):
 * 10/9/9/6 keys, 2-half letters, 3-half shift/backspace/enter, 8-half space. */
#define KB_U          2
#define KB_PAD        (4 * KB_U)
#define KB_GAP        (3 * KB_U)
#define KB_KEY_H      (50 * KB_U)
#define KB_ROW_GAP    (4 * KB_U)
#define KB_H          (4 * KB_U + 4 * KB_KEY_H + 3 * KB_ROW_GAP + 6 * KB_U)
#define KB_Y          (TERM_H - KB_H)
#define KB_ROW_Y0     (KB_Y + 4 * KB_U)
#define KB_HALF       ((TERM_W - 2 * KB_PAD + KB_GAP) / 20)

#define COLOR_KEY_ACTIVE 0x11A5

enum {
    TK_CHAR,
    TK_SHIFT,
    TK_BACK,
    TK_PAGE,
    TK_LANG,
    TK_SPACE,
    TK_ENTER
};

typedef struct {
    uint8_t kind;
    char ch;
    uint8_t halves;
    char label[8];
    char hint[4];
    int x, y, w, h;
} term_key_t;

struct telex {
    int active;
    int start;
    char raw[48];
};

static struct {
    const qeaf_app_api_v6 *api;
    char cmd[CMD_MAX];
    int cmd_len;
    char lines[HIST_MAX][LINE_MAX];
    int line_count;
    char last_cmd[CMD_MAX];
    int has_last;
    int shift;
    int page;
    int vi;
    term_key_t keys[64];
    int key_count;
    struct telex telex;
} g;

/* ---- small string helpers (no libc) ------------------------------------ */

static int s_len(const char *s)
{
    int n = 0;
    if(s == NULL) return 0;
    while(s[n] != '\0') n++;
    return n;
}

static void s_copy(char *dst, int cap, const char *src)
{
    int i = 0;
    if(dst == NULL || cap <= 0) return;
    if(src == NULL) { dst[0] = '\0'; return; }
    while(i < cap - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int s_eq(const char *a, const char *b)
{
    if(a == NULL || b == NULL) return 0;
    while(*a != '\0' && *b != '\0') {
        if(*a != *b) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

/* True when `line` starts with `word` followed by end-of-line or a space. */
static int s_word(const char *line, const char *word)
{
    if(line == NULL || word == NULL) return 0;
    while(*word != '\0') {
        if(*line != *word) return 0;
        line++;
        word++;
    }
    return *line == '\0' || *line == ' ';
}

static const char *s_arg(const char *line)
{
    if(line == NULL) return "";
    while(*line != '\0' && *line != ' ') line++;
    while(*line == ' ') line++;
    return line;
}

static void b_ch(char *buf, int *len, int cap, char c)
{
    if(buf == NULL || len == NULL || *len >= cap - 1) return;
    buf[*len] = c;
    (*len)++;
    buf[*len] = '\0';
}

static void b_str(char *buf, int *len, int cap, const char *s)
{
    if(s == NULL) return;
    while(*s != '\0') b_ch(buf, len, cap, *s++);
}

static void b_u32(char *buf, int *len, int cap, unsigned int value)
{
    char tmp[12];
    int n = 0;
    if(value == 0u) { b_ch(buf, len, cap, '0'); return; }
    while(value > 0u && n < (int)sizeof(tmp)) {
        tmp[n++] = (char)('0' + (int)(value % 10u));
        value /= 10u;
    }
    while(n > 0) b_ch(buf, len, cap, tmp[--n]);
}

/* ---- Vietnamese Telex (ported from LinuxViolet tools/ui-kit/nova-kb.c).
 * The engine keeps the raw keystrokes of the current word and re-renders it,
 * so backspace can undo a composition without touching UTF-8 mid-character. */

static void backspace_utf8(void)
{
    if(g.cmd_len <= 0) return;
    g.cmd_len--;
    while(g.cmd_len > 0 && ((unsigned char)g.cmd[g.cmd_len] & 0xC0) == 0x80)
        g.cmd_len--;
    g.cmd[g.cmd_len] = '\0';
}

enum { TL_ACUTE = 1, TL_GRAVE, TL_HOOK, TL_TILDE, TL_DOT };
enum { VM_NONE, VM_BREVE, VM_CIRC, VM_HORN, VM_STROKE };

struct tl_letter { unsigned char base, mod, tone, upper; };

static const uint16_t vn_lower[12][6] = {
    {0x0061,0x00E1,0x00E0,0x1EA3,0x00E3,0x1EA1},
    {0x0103,0x1EAF,0x1EB1,0x1EB3,0x1EB5,0x1EB7},
    {0x00E2,0x1EA5,0x1EA7,0x1EA9,0x1EAB,0x1EAD},
    {0x0065,0x00E9,0x00E8,0x1EBB,0x1EBD,0x1EB9},
    {0x00EA,0x1EBF,0x1EC1,0x1EC3,0x1EC5,0x1EC7},
    {0x0069,0x00ED,0x00EC,0x1EC9,0x0129,0x1ECB},
    {0x006F,0x00F3,0x00F2,0x1ECF,0x00F5,0x1ECD},
    {0x00F4,0x1ED1,0x1ED3,0x1ED5,0x1ED7,0x1ED9},
    {0x01A1,0x1EDB,0x1EDD,0x1EDF,0x1EE1,0x1EE3},
    {0x0075,0x00FA,0x00F9,0x1EE7,0x0169,0x1EE5},
    {0x01B0,0x1EE9,0x1EEB,0x1EED,0x1EEF,0x1EF1},
    {0x0079,0x00FD,0x1EF3,0x1EF5,0x1EF7,0x1EF9},
};
static const uint16_t vn_upper[12][6] = {
    {0x0041,0x00C1,0x00C0,0x1EA2,0x00C3,0x1EA0},
    {0x0102,0x1EAE,0x1EB0,0x1EB2,0x1EB4,0x1EB6},
    {0x00C2,0x1EA4,0x1EA6,0x1EA8,0x1EAA,0x1EAC},
    {0x0045,0x00C9,0x00C8,0x1EBA,0x1EBC,0x1EB8},
    {0x00CA,0x1EBE,0x1EC0,0x1EC2,0x1EC4,0x1EC6},
    {0x0049,0x00CD,0x00CC,0x1EC8,0x0128,0x1ECA},
    {0x004F,0x00D3,0x00D2,0x1ECE,0x00D5,0x1ECC},
    {0x00D4,0x1ED0,0x1ED2,0x1ED4,0x1ED6,0x1ED8},
    {0x01A0,0x1EDA,0x1EDC,0x1EDE,0x1EE0,0x1EE2},
    {0x0055,0x00DA,0x00D9,0x1EE6,0x0168,0x1EE4},
    {0x01AF,0x1EE8,0x1EEA,0x1EEC,0x1EEE,0x1EF0},
    {0x0059,0x00DD,0x1EF2,0x1EF4,0x1EF6,0x1EF8},
};

static int tl_vowel(char c)
{
    return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u' || c == 'y';
}

static int vn_row(int base, int mod)
{
    switch(base) {
    case 'a': return mod == VM_BREVE ? 1 : mod == VM_CIRC ? 2 : 0;
    case 'e': return mod == VM_CIRC ? 4 : 3;
    case 'i': return 5;
    case 'o': return mod == VM_CIRC ? 7 : mod == VM_HORN ? 8 : 6;
    case 'u': return mod == VM_HORN ? 10 : 9;
    case 'y': return 11;
    default: return -1;
    }
}

static int utf8_put(unsigned int cp, char *o)
{
    if(cp < 0x80u) {
        o[0] = (char)cp;
        return 1;
    }
    if(cp < 0x800u) {
        o[0] = (char)(0xC0u | (cp >> 6));
        o[1] = (char)(0x80u | (cp & 0x3Fu));
        return 2;
    }
    o[0] = (char)(0xE0u | (cp >> 12));
    o[1] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
    o[2] = (char)(0x80u | (cp & 0x3Fu));
    return 3;
}

static int tl_tone_target(const struct tl_letter *L, int n)
{
    int start = 0;
    int last = -1;
    int rs;
    int len;
    int i;

    if(n >= 3 && L[0].base == 'q' && L[0].mod == VM_NONE &&
       L[1].base == 'u' && L[1].mod == VM_NONE && tl_vowel((char)L[2].base))
        start = 2;
    else if(n >= 3 && L[0].base == 'g' && L[0].mod == VM_NONE &&
            L[1].base == 'i' && L[1].mod == VM_NONE &&
            tl_vowel((char)L[2].base))
        start = 2;

    for(i = start; i < n; i++)
        if(tl_vowel((char)L[i].base)) last = i;
    if(last < 0) return -1;

    rs = last;
    while(rs > start && tl_vowel((char)L[rs - 1].base)) rs--;
    for(i = last; i >= rs; i--)
        if(L[i].mod == VM_BREVE || L[i].mod == VM_CIRC ||
           L[i].mod == VM_HORN)
            return i;

    len = last - rs + 1;
    if(len >= 3) return rs + len / 2;
    if(len == 2) return (last < n - 1) ? last : rs;
    return rs;
}

static void tl_append(struct tl_letter *L, int *np, char base, int upper)
{
    L[*np].base = (unsigned char)base;
    L[*np].mod = VM_NONE;
    L[*np].tone = 0;
    L[*np].upper = (unsigned char)upper;
    (*np)++;
}

static void tl_step(struct tl_letter *L, int *np, char rawc, char prev)
{
    int key = (rawc >= 'A' && rawc <= 'Z') ? rawc + 32 : rawc;
    int upper = rawc >= 'A' && rawc <= 'Z';
    int n = *np;

    if(key == 's' || key == 'f' || key == 'r' || key == 'x' || key == 'j') {
        int want = key == 's' ? TL_ACUTE : key == 'f' ? TL_GRAVE :
                   key == 'r' ? TL_HOOK : key == 'x' ? TL_TILDE : TL_DOT;
        if(prev == key) {
            int i;
            for(i = 0; i < n; i++) L[i].tone = 0;
            tl_append(L, &n, (char)key, upper);
            *np = n;
            return;
        }
        {
            int has = 0;
            int i;
            for(i = 0; i < n; i++)
                if(tl_vowel((char)L[i].base)) has = 1;
            if(!has) {
                tl_append(L, &n, (char)key, upper);
                *np = n;
                return;
            }
        }
        {
            int t = tl_tone_target(L, n);
            if(t >= 0) L[t].tone = (unsigned char)want;
            *np = n;
            return;
        }
    }
    if(key == 'z') {
        int had = 0;
        int i;
        for(i = 0; i < n; i++)
            if(L[i].tone) {
                L[i].tone = 0;
                had = 1;
            }
        if(!had) tl_append(L, &n, 'z', upper);
        *np = n;
        return;
    }
    if(key == 'w') {
        if(n > 0) {
            struct tl_letter *l = &L[n - 1];
            if(l->base == 'a' && l->mod == VM_NONE) { l->mod = VM_BREVE; return; }
            if(l->base == 'a' && l->mod == VM_BREVE) {
                tl_append(L, &n, 'w', upper);
                *np = n;
                return;
            }
            if(l->base == 'o' && l->mod == VM_NONE) {
                l->mod = VM_HORN;
                if(n > 1 && L[n - 2].base == 'u' && L[n - 2].mod == VM_NONE)
                    L[n - 2].mod = VM_HORN;
                return;
            }
            if(l->base == 'o' && l->mod == VM_HORN) {
                tl_append(L, &n, 'w', upper);
                *np = n;
                return;
            }
            if(l->base == 'u' && l->mod == VM_NONE) { l->mod = VM_HORN; return; }
            if(l->base == 'u' && l->mod == VM_HORN) {
                tl_append(L, &n, 'w', upper);
                *np = n;
                return;
            }
        }
        tl_append(L, &n, 'u', upper);
        L[n - 1].mod = VM_HORN;
        *np = n;
        return;
    }
    if((key == 'a' || key == 'e' || key == 'o') && n > 0) {
        struct tl_letter *l = &L[n - 1];
        if(l->base == key && l->tone == 0 && l->mod == VM_NONE) {
            l->mod = VM_CIRC;
            return;
        }
    }
    if(key == 'd' && n > 0) {
        struct tl_letter *l = &L[n - 1];
        if(l->base == 'd' && l->mod == VM_NONE) {
            l->mod = VM_STROKE;
            return;
        }
    }
    tl_append(L, &n, (char)key, upper);
    *np = n;
}

static void tl_eval(const char *raw, struct tl_letter *L, int *np)
{
    int n = 0;
    char prev = 0;
    const char *p;
    for(p = raw; *p != '\0'; p++) {
        tl_step(L, &n, *p, prev);
        prev = (*p >= 'A' && *p <= 'Z') ? (char)(*p + 32) : *p;
    }
    *np = n;
}

static void tl_render(const struct tl_letter *L, int n, char *out, int cap)
{
    int o = 0;
    int i;
    for(i = 0; i < n && o + 4 < cap; i++) {
        unsigned int cp;
        int r = L[i].base == 'd' && L[i].mod == VM_STROKE ? -2 :
                vn_row(L[i].base, L[i].mod);
        if(r == -2) {
            cp = L[i].upper ? 0x0110u : 0x0111u;
        } else if(r >= 0) {
            cp = (L[i].upper ? vn_upper : vn_lower)[r][L[i].tone];
        } else {
            out[o++] = (char)(L[i].upper ? L[i].base - 32 : L[i].base);
            continue;
        }
        o += utf8_put(cp, out + o);
    }
    out[o] = '\0';
}

static void tl_apply(void)
{
    struct tl_letter L[48];
    char buf[192];
    int n;
    int bl;
    int i;

    tl_eval(g.telex.raw, L, &n);
    tl_render(L, n, buf, (int)sizeof(buf));
    bl = s_len(buf);
    g.cmd_len = g.telex.start;
    if(bl > CMD_MAX - 1 - g.cmd_len) bl = CMD_MAX - 1 - g.cmd_len;
    for(i = 0; i < bl; i++) g.cmd[g.cmd_len + i] = buf[i];
    g.cmd_len += bl;
    g.cmd[g.cmd_len] = '\0';
}

static void telex_end(void)
{
    g.telex.active = 0;
    g.telex.raw[0] = '\0';
}

static void telex_key(char c)
{
    int rl;
    if(!g.telex.active) {
        int s = g.cmd_len;
        g.telex.active = 1;
        g.telex.start = g.cmd_len;
        g.telex.raw[0] = '\0';
        while(s > 0 && g.cmd_len - s < 31) {
            unsigned char pc = (unsigned char)g.cmd[s - 1] | 32u;
            if(pc < 'a' || pc > 'z') break;
            s--;
        }
        if(s < g.cmd_len) {
            s_copy(g.telex.raw, (int)sizeof(g.telex.raw), g.cmd + s);
            g.telex.start = s;
        }
    }
    rl = s_len(g.telex.raw);
    if(rl >= (int)sizeof(g.telex.raw) - 1) return;
    g.telex.raw[rl] = c;
    g.telex.raw[rl + 1] = '\0';
    tl_apply();
}

static void telex_backspace(void)
{
    if(g.telex.active) {
        int rl = s_len(g.telex.raw);
        if(rl > 0) {
            g.telex.raw[rl - 1] = '\0';
            if(g.telex.raw[0] != '\0') {
                tl_apply();
            } else {
                g.cmd_len = g.telex.start;
                g.cmd[g.cmd_len] = '\0';
                g.telex.active = 0;
            }
        }
        return;
    }
    backspace_utf8();
}

/* ---- history ----------------------------------------------------------- */

static void hist_clear(void)
{
    g.line_count = 0;
}

static void hist_add(const char *text)
{
    int i;
    if(g.line_count >= HIST_MAX) {
        for(i = 1; i < HIST_MAX; i++) s_copy(g.lines[i - 1], LINE_MAX, g.lines[i]);
        g.line_count = HIST_MAX - 1;
    }
    s_copy(g.lines[g.line_count], LINE_MAX, text);
    /* The 8x8 face is scaled to 16 px per cell; 42 cells fit the 688 px panel. */
    {
        int n = s_len(g.lines[g.line_count]);
        if(n > HIST_COLS) {
            int cut = HIST_COLS;
            while(cut > 0 && ((unsigned char)g.lines[g.line_count][cut] & 0xC0) == 0x80)
                cut--;
            g.lines[g.line_count][cut] = '\0';
        }
    }
    g.line_count++;
}

static void hist_kv(const char *label, unsigned int value)
{
    char b[LINE_MAX];
    int n = 0;
    b[0] = '\0';
    b_str(b, &n, LINE_MAX, label);
    b_str(b, &n, LINE_MAX, ": ");
    b_u32(b, &n, LINE_MAX, value);
    hist_add(b);
}

static void hist_perm(const char *name)
{
    char b[LINE_MAX];
    int n = 0;
    int granted = -1;
    if(g.api != NULL && g.api->request_permission != NULL)
        granted = g.api->request_permission(name);
    b[0] = '\0';
    b_str(b, &n, LINE_MAX, name);
    b_str(b, &n, LINE_MAX, ": ");
    b_str(b, &n, LINE_MAX, granted == 1 ? "granted" : "denied");
    hist_add(b);
}

/* ---- commands ---------------------------------------------------------- */

static void cmd_help(void)
{
    hist_add("help            command list");
    hist_add("ver             runtime and ABI info");
    hist_add("about           what this app is");
    hist_add("clear           clear history");
    hist_add("echo <text>     print text");
    hist_add("api             API table facts");
    hist_add("perms           permission probes");
    hist_add("cat <path>      read_file probe");
    hist_add("pwd             sandbox path");
    hist_add("whoami          current identity");
    hist_add("date            clock capability");
    hist_add("uname           OS and ABI facts");
    hist_add("run <cmd>       process spawning");
    hist_add("keys            how to type");
    hist_add("sandbox         why no host shell");
    hist_add("exit            leave the app");
    hist_add("tip: --keys 35,18,38,25,28 = help");
}

static void cmd_about(void)
{
    hist_add("A terminal-style QEAPP with a text");
    hist_add("command line drawn with ABI v6.");
    hist_add("Commands run in-app; no host shell");
    hist_add("or process spawn.");
}

static void cmd_ver(void)
{
    hist_add("QEAF Terminal 1.0");
    hist_add("QEAPP native ABI v6 - canvas 720x1560");
    hist_add("runtime: qeaf-sim on host");
    hist_add("device: QEAF OS + on_input");
}

static void cmd_api(void)
{
    if(g.api == NULL) { hist_add("api: not available"); return; }
    hist_kv("api table size", (unsigned int)g.api->size);
    hist_kv("api abi_version", (unsigned int)g.api->abi_version);
    hist_add("v6 adds measure_text, draw_text_ex,");
    hist_add("fill_rounded_rect and draw_elevation");
    hist_add("exec/process/clock calls: not present");
}

static void cmd_perms(void)
{
    hist_add("permission probes");
    hist_perm("ui.display");
    hist_perm("input.receive");
    hist_perm("storage.read");
    hist_perm("storage.write.app");
    hist_perm("media.read");
}

static void cmd_cat(const char *path)
{
    void *buf = NULL;
    size_t size = 0;
    int rc;
    char b[LINE_MAX];
    int n = 0;

    if(path == NULL || *path == '\0') {
        hist_add("usage: cat <path>");
        return;
    }
    if(g.api == NULL || g.api->read_file == NULL) {
        hist_add("read_file: not present in this table");
        return;
    }
    rc = g.api->read_file(path, &buf, &size);
    b[0] = '\0';
    b_str(b, &n, LINE_MAX, "read_file: ");
    if(rc == 0) {
        b_str(b, &n, LINE_MAX, "ok, ");
        b_u32(b, &n, LINE_MAX, (unsigned int)size);
        b_str(b, &n, LINE_MAX, " bytes");
    } else {
        b_str(b, &n, LINE_MAX, "refused or missing");
    }
    hist_add(b);
    if(rc == 0 && buf != NULL) {
        unsigned int limit = (unsigned int)size;
        unsigned int i;
        int tn = 0;
        char t[LINE_MAX];
        t[0] = '\0';
        if(limit > 48u) limit = 48u;
        for(i = 0; i < limit; i++) {
            char c = ((const char *)buf)[i];
            if(c < 32 || c > 126) c = '.';
            b_ch(t, &tn, LINE_MAX, c);
        }
        if(tn > 0) hist_add(t);
        if(g.api->free != NULL) g.api->free(buf);
    }
}

static void cmd_sandbox(void)
{
    hist_add("ABI v6 is a drawing and input sandbox.");
    hist_add("Apps cannot launch host processes or");
    hist_add("read the Windows shell, or call exec().");
    hist_add("Built-in commands only.");
}

static void cmd_keys(void)
{
    hist_add("host: qeaf-sim --keys 35,18,38,25,28");
    hist_add("device: tap the on-screen keyboard");
    hist_add("up/down arrows recall or clear the line");
}

static void cmd_run(const char *arg)
{
    if(arg != NULL && *arg != '\0') hist_add("run: no process spawn in ABI v6");
    hist_add("exec: unavailable in ABI v6");
    hist_add("there is no shell, fork, exec or syscall");
}

static void run_command(const char *line)
{
    char b[LINE_MAX];
    int n = 0;

    if(s_word(line, "help")) { cmd_help(); return; }
    if(s_word(line, "ver")) { cmd_ver(); return; }
    if(s_word(line, "about")) { cmd_about(); return; }
    if(s_word(line, "echo")) { hist_add(s_arg(line)); return; }
    if(s_word(line, "api")) { cmd_api(); return; }
    if(s_word(line, "perms")) { cmd_perms(); return; }
    if(s_word(line, "cat")) { cmd_cat(s_arg(line)); return; }
    if(s_word(line, "pwd")) { hist_add("/apps/org.vqeaf.terminal-native (sandbox)"); return; }
    if(s_word(line, "whoami")) { hist_add("vqeaf"); return; }
    if(s_word(line, "date")) { hist_add("no clock: ABI v6 has no now_ms()"); return; }
    if(s_word(line, "uname")) { hist_add("QEAF OS / native QEAPP / ABI v6"); return; }
    if(s_word(line, "run")) { cmd_run(s_arg(line)); return; }
    if(s_word(line, "host")) { cmd_run(s_arg(line)); return; }
    if(s_word(line, "keys")) { cmd_keys(); return; }
    if(s_word(line, "sandbox")) { cmd_sandbox(); return; }
    if(s_word(line, "exit")) {
        hist_add("this app cannot self-exit");
        hist_add("use the VM Stop button");
        return;
    }

    b[0] = '\0';
    b_str(b, &n, LINE_MAX, "command not found:");
    hist_add(b);
    hist_add(line);
    hist_add("type help");
}

/* ---- command line ------------------------------------------------------ */

static void append_char(char c)
{
    if(g.cmd_len >= CMD_MAX - 1) return;
    g.cmd[g.cmd_len++] = c;
    g.cmd[g.cmd_len] = '\0';
}

static void type_char(char c)
{
    if(g.shift && c >= 'a' && c <= 'z') c = (char)(c - 32);
    if(g.vi && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) {
        telex_key(c);
    } else {
        telex_end();
        append_char(c);
    }
    if(g.shift) g.shift = 0;
}

static void backspace(void)
{
    if(g.vi) telex_backspace();
    else backspace_utf8();
}

static void submit(void)
{
    char echo[LINE_MAX];
    char log[LINE_MAX];
    int n = 0;

    if(g.cmd_len <= 0) return;
    telex_end();

    echo[0] = '\0';
    b_str(echo, &n, LINE_MAX, "vqeaf@violet:~$ ");
    b_str(echo, &n, LINE_MAX, g.cmd);

    log[0] = '\0';
    n = 0;
    b_str(log, &n, LINE_MAX, "terminal: cmd ");
    b_str(log, &n, LINE_MAX, g.cmd);
    if(g.api != NULL && g.api->log_utf8 != NULL) g.api->log_utf8(log);

    if(s_eq(g.cmd, "clear")) {
        hist_clear();
        g.cmd_len = 0;
        g.cmd[0] = '\0';
        return;
    }

    hist_add(echo);
    s_copy(g.last_cmd, CMD_MAX, g.cmd);
    g.has_last = 1;
    run_command(g.cmd);
    g.cmd_len = 0;
    g.cmd[0] = '\0';
}

/* ---- hardware key map (LinuxViolet qeaf_keymap.c) ---------------------- */

static const struct {
    uint32_t code;
    char plain;
    char shifted;
} HW_MAP[] = {
    {30, 'a', 'A'}, {48, 'b', 'B'}, {46, 'c', 'C'}, {32, 'd', 'D'},
    {18, 'e', 'E'}, {33, 'f', 'F'}, {34, 'g', 'G'}, {35, 'h', 'H'},
    {23, 'i', 'I'}, {36, 'j', 'J'}, {37, 'k', 'K'}, {38, 'l', 'L'},
    {50, 'm', 'M'}, {49, 'n', 'N'}, {24, 'o', 'O'}, {25, 'p', 'P'},
    {16, 'q', 'Q'}, {19, 'r', 'R'}, {31, 's', 'S'}, {20, 't', 'T'},
    {22, 'u', 'U'}, {47, 'v', 'V'}, {17, 'w', 'W'}, {45, 'x', 'X'},
    {21, 'y', 'Y'}, {44, 'z', 'Z'},
    {2, '1', '!'}, {3, '2', '@'}, {4, '3', '#'}, {5, '4', '$'},
    {6, '5', '%'}, {7, '6', '^'}, {8, '7', '&'}, {9, '8', '*'},
    {10, '9', '('}, {11, '0', ')'},
    {12, '-', '_'}, {13, '=', '+'}, {26, '[', '{'}, {27, ']', '}'},
    {43, '\\', '|'}, {39, ';', ':'}, {40, '\'', '"'}, {41, '`', '~'},
    {51, ',', '<'}, {52, '.', '>'}, {53, '/', '?'}, {57, ' ', ' '},
    {0, 0, 0}
};

static char evdev_char(uint32_t code, int shift)
{
    int i;
    if(code == 0u) return 0;
    for(i = 0; HW_MAP[i].code != 0u; i++)
        if(HW_MAP[i].code == code)
            return shift ? HW_MAP[i].shifted : HW_MAP[i].plain;
    return 0;
}

static void key_input(uint32_t code)
{
    char c;
    if(code == 28u) { submit(); return; }
    if(code == 14u) { backspace(); return; }
    if(code == 103u) {
        telex_end();
        if(g.has_last) {
            s_copy(g.cmd, CMD_MAX, g.last_cmd);
            g.cmd_len = s_len(g.cmd);
        }
        return;
    }
    if(code == 108u) {
        telex_end();
        g.cmd_len = 0;
        g.cmd[0] = '\0';
        return;
    }
    if(code == 15u) {
        telex_end();
        append_char(' ');
        append_char(' ');
        return;
    }
    c = evdev_char(code, g.shift);
    if(c != 0) type_char(c);
}

/* ---- on-screen keyboard (LinuxViolet nova-kb.c layout) ------------------ */

static void key_add(int kind, char ch, const char *label, const char *hint,
                    int halves, int *x, int y)
{
    term_key_t *k;
    if(g.key_count >= (int)(sizeof(g.keys) / sizeof(g.keys[0]))) return;
    k = &g.keys[g.key_count++];
    k->kind = (uint8_t)kind;
    k->ch = ch;
    k->halves = (uint8_t)halves;
    s_copy(k->label, (int)sizeof(k->label), label != NULL ? label : "");
    s_copy(k->hint, (int)sizeof(k->hint), hint != NULL ? hint : "");
    k->x = *x;
    k->y = y;
    k->w = halves * KB_HALF - KB_GAP;
    k->h = KB_KEY_H;
    *x += halves * KB_HALF;
}

static void key_add_chars(int *x, int y, const char *chars, const char *hints)
{
    int i;
    int n = s_len(chars);
    int hn = s_len(hints);
    for(i = 0; i < n; i++) {
        char label[2];
        char hint[2];
        label[0] = chars[i];
        label[1] = '\0';
        if(g.shift && label[0] >= 'a' && label[0] <= 'z')
            label[0] = (char)(label[0] - 32);
        hint[0] = i < hn ? hints[i] : '\0';
        hint[1] = '\0';
        key_add(TK_CHAR, chars[i], label, hint, 2, x, y);
    }
}

static void layout_keyboard(void)
{
    int x, y;
    g.key_count = 0;

    if(g.page == 0) {
        y = KB_ROW_Y0;
        x = KB_PAD;
        key_add_chars(&x, y, "qwertyuiop", "1234567890");

        y += KB_KEY_H + KB_ROW_GAP;
        x = KB_PAD + KB_HALF;
        key_add_chars(&x, y, "asdfghjkl", "-/:;()$&\"");

        y += KB_KEY_H + KB_ROW_GAP;
        x = KB_PAD;
        key_add(TK_SHIFT, 0, "SHIFT", "", 3, &x, y);
        key_add_chars(&x, y, "zxcvbnm", "@.#~?!+");
        key_add(TK_BACK, 0, "DEL", "", 3, &x, y);

        y += KB_KEY_H + KB_ROW_GAP;
        x = KB_PAD;
        key_add(TK_PAGE, 0, "123", "", 3, &x, y);
        key_add(TK_LANG, 0, g.vi ? "VI" : "EN", "", 2, &x, y);
        key_add(TK_CHAR, ',', ",", "", 2, &x, y);
        key_add(TK_SPACE, 0, "", "", 8, &x, y);
        key_add(TK_CHAR, '.', ".", "", 2, &x, y);
        key_add(TK_ENTER, 0, "RET", "", 3, &x, y);
        return;
    }

    y = KB_ROW_Y0;
    x = KB_PAD;
    key_add_chars(&x, y, "1234567890", "");

    y += KB_KEY_H + KB_ROW_GAP;
    x = KB_PAD + KB_HALF;
    key_add_chars(&x, y, "-/:;()$&@", "");

    y += KB_KEY_H + KB_ROW_GAP;
    x = KB_PAD;
    key_add(TK_PAGE, 0, "ABC", "", 3, &x, y);
    key_add_chars(&x, y, ".,?!'\"%", "");
    key_add(TK_BACK, 0, "DEL", "", 3, &x, y);

    y += KB_KEY_H + KB_ROW_GAP;
    x = KB_PAD;
    key_add(TK_PAGE, 0, "ABC", "", 3, &x, y);
    key_add(TK_LANG, 0, g.vi ? "VI" : "EN", "", 2, &x, y);
    key_add(TK_CHAR, ',', ",", "", 2, &x, y);
    key_add(TK_SPACE, 0, "", "", 8, &x, y);
    key_add(TK_CHAR, '.', ".", "", 2, &x, y);
    key_add(TK_ENTER, 0, "RET", "", 3, &x, y);
}

static int kb_hit(int x, int y)
{
    int i;
    for(i = 0; i < g.key_count; i++) {
        term_key_t *k = &g.keys[i];
        if(x >= k->x && x < k->x + k->w && y >= k->y && y < k->y + k->h)
            return i;
    }
    return -1;
}

static void touch_key(const term_key_t *k)
{
    char log[LINE_MAX];
    int n = 0;

    log[0] = '\0';
    b_str(log, &n, LINE_MAX, "terminal: tap ");
    b_u32(log, &n, LINE_MAX, (unsigned int)k->kind);
    b_ch(log, &n, LINE_MAX, ' ');
    b_u32(log, &n, LINE_MAX, (unsigned int)(unsigned char)k->ch);
    if(g.api != NULL && g.api->log_utf8 != NULL) g.api->log_utf8(log);

    switch(k->kind) {
    case TK_CHAR:
        type_char(k->ch);
        break;
    case TK_SHIFT:
        g.shift = !g.shift;
        break;
    case TK_BACK:
        backspace();
        break;
    case TK_PAGE:
        g.page = !g.page;
        telex_end();
        break;
    case TK_LANG:
        g.vi = !g.vi;
        telex_end();
        hist_add(g.vi ? "Telex: Vietnamese on" : "Telex: Vietnamese off");
        break;
    case TK_SPACE:
        telex_end();
        append_char(' ');
        break;
    case TK_ENTER:
        submit();
        break;
    default:
        break;
    }
}

/* ---- drawing ----------------------------------------------------------- */

static void key_text(const term_key_t *k, const char *text, uint32_t size,
                     uint16_t fg, uint16_t bg, int dy)
{
    qeaf_text_metrics_t m = {0, 0, 0};
    int tx = k->x + 8;
    int ty = k->y + dy;

    if(text == NULL || *text == '\0') return;
    if(g.api->measure_text != NULL &&
       g.api->measure_text(text, size, &m) == 0 && m.height > 0) {
        tx = k->x + (k->w - m.width) / 2;
        ty = k->y + dy;
    }
    if(tx < k->x + 4) tx = k->x + 4;
    if(ty < k->y + 4) ty = k->y + 4;
    qeaf_md_text(g.api, tx, ty, text, size, QEAF_TEXT_WEIGHT_BOLD, fg, bg);
}

static void draw_key(const term_key_t *k)
{
    uint16_t bg = k->kind == TK_CHAR ? COLOR_KEY : COLOR_KEY_SPECIAL;
    uint16_t fg = COLOR_TEXT;

    if(k->kind == TK_ENTER) {
        bg = COLOR_ENTER;
        fg = COLOR_BG;
    } else if((k->kind == TK_SHIFT && g.shift) ||
              (k->kind == TK_PAGE && g.page) ||
              (k->kind == TK_LANG && g.vi)) {
        bg = COLOR_KEY_ACTIVE;
        fg = COLOR_ACCENT;
    }

    (void)g.api->fill_rounded_rect(k->x, k->y, k->w, k->h, 8, bg);
    if(k->kind == TK_CHAR) {
        if(k->hint[0] != '\0')
            key_text(k, k->hint, 8u, COLOR_HINT, bg, 10);
        key_text(k, k->label, QEAF_TEXT_SIZE_LABEL, fg, bg,
                 k->hint[0] != '\0' ? 38 : 38);
        return;
    }
    if(k->kind == TK_SPACE) {
        (void)g.api->fill_rounded_rect(k->x + 40, k->y + k->h / 2 - 2,
                                       k->w - 80, 4, 2, COLOR_MUTED);
        return;
    }
    key_text(k, k->label, QEAF_TEXT_SIZE_CAPTION, fg, bg,
             (k->h - 16) / 2);
}

static void draw_keyboard(void)
{
    int i;
    layout_keyboard();
    (void)g.api->fill_rounded_rect(0, KB_Y, TERM_W, KB_H, 0, COLOR_BG);
    (void)g.api->fill_rounded_rect(0, KB_Y, TERM_W, 2, 0, COLOR_PANEL);
    for(i = 0; i < g.key_count; i++) draw_key(&g.keys[i]);
}

/* ABI v6 has no timer: the press overlay is static for one frame. */
static qeaf_vf_touch_t g_touch;

static void draw_screen(void)
{
    const char *prefix = "vqeaf@violet:~$ ";
    const char *shown = g.cmd;
    qeaf_text_metrics_t pm = {0, 0, 0};
    qeaf_text_metrics_t cm = {0, 0, 0};
    int i, start, px, cx, shown_start = 0;

    if(g.api == NULL) return;

    (void)g.api->fill_rounded_rect(0, 0, TERM_W, TERM_H, 0, COLOR_BG);

    (void)g.api->fill_rounded_rect(0, 0, TERM_W, 120, 0, COLOR_PANEL);
    qeaf_md_text(g.api, 24, 24, "Terminal", QEAF_TEXT_SIZE_TITLE,
                 QEAF_TEXT_WEIGHT_BOLD, COLOR_TEXT, COLOR_PANEL);
    qeaf_md_text(g.api, 24, 72, "QEAF OS - QEAPP native ABI v6",
                 QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_REGULAR,
                 COLOR_MUTED, COLOR_PANEL);
    qeaf_md_text(g.api, 576, 32, "SANDBOX", QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_BOLD, COLOR_ACCENT, COLOR_PANEL);

    (void)g.api->fill_rounded_rect(HIST_X - 4, 128, HIST_W + 8,
                                   HIST_VISIBLE * HIST_LINE_H + 24,
                                   12, COLOR_HIST);
    start = g.line_count > HIST_VISIBLE ? g.line_count - HIST_VISIBLE : 0;
    for(i = start; i < g.line_count; i++) {
        int row = i - start;
        qeaf_md_text(g.api, PROMPT_X, HIST_Y + row * HIST_LINE_H,
                     g.lines[i], QEAF_TEXT_SIZE_LABEL,
                     QEAF_TEXT_WEIGHT_REGULAR, COLOR_TEXT, COLOR_HIST);
    }

    (void)g.api->fill_rounded_rect(12, 980, 696, 64, 12, COLOR_PANEL);
    qeaf_md_text(g.api, PROMPT_X, PROMPT_Y, prefix, QEAF_TEXT_SIZE_LABEL,
                 QEAF_TEXT_WEIGHT_BOLD, COLOR_ACCENT, COLOR_PANEL);
    px = PROMPT_X;
    if(g.api->measure_text != NULL &&
       g.api->measure_text(prefix, QEAF_TEXT_SIZE_LABEL, &pm) == 0)
        px += pm.width;
    else
        px += 256;

    /* Keep the tail of a long command visible; the prompt keeps its prefix. */
    if(g.cmd_len > 25) {
        shown_start = g.cmd_len - 25;
        while(shown_start < g.cmd_len &&
              ((unsigned char)g.cmd[shown_start] & 0xC0) == 0x80)
            shown_start++;
        shown = g.cmd + shown_start;
    }

    if(*shown != '\0') {
        qeaf_md_text(g.api, px, PROMPT_Y, shown, QEAF_TEXT_SIZE_LABEL,
                     QEAF_TEXT_WEIGHT_REGULAR, COLOR_TEXT, COLOR_PANEL);
        cx = px;
        if(g.api->measure_text != NULL &&
           g.api->measure_text(shown, QEAF_TEXT_SIZE_LABEL, &cm) == 0)
            cx += cm.width;
    } else {
        cx = px;
    }
    qeaf_md_text(g.api, cx, PROMPT_Y, "_", QEAF_TEXT_SIZE_LABEL,
                 QEAF_TEXT_WEIGHT_BOLD, COLOR_ACCENT, COLOR_PANEL);

    qeaf_md_text(g.api, 24, 1064, "QEAF OS keyboard - 123 / EN-VI",
                 QEAF_TEXT_SIZE_CAPTION, QEAF_TEXT_WEIGHT_REGULAR,
                 COLOR_MUTED, COLOR_BG);
    draw_keyboard();
    qeaf_vf_touch_paint_static(g.api, &g_touch);
}

/* ---- lifecycle --------------------------------------------------------- */

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g.api = api;
    g.cmd_len = 0;
    g.cmd[0] = '\0';
    g.line_count = 0;
    g.has_last = 0;
    g.last_cmd[0] = '\0';
    g.shift = 0;
    g.page = 0;
    g.vi = 0;
    telex_end();
    api->log_utf8("Terminal: create");
    return &g;
}

int start(void *handle)
{
    (void)handle;
    if(g.api == NULL) return -1;
    if(g.line_count == 0) {
        hist_add("QEAF Terminal 1.0");
        hist_add("vqeaf@violet - native QEAPP ABI v6");
        hist_add("sandbox: no host shell/exec");
        hist_add("commands run inside this app");
        hist_add("keyboard: QEAF OS 10/9/9/6 layout");
        hist_add("123 = symbols, EN/VI = Telex");
        hist_add("type help for the command list");
        hist_add("host: qeaf-sim --keys 35,18,38,25,28");
    }
    draw_screen();
    g.api->log_utf8("Terminal: start");
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    return g.api != NULL ? 0 : -1;
}

int resume(void *handle)
{
    (void)handle;
    if(g.api == NULL) return -1;
    draw_screen();
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    return g.api != NULL ? 0 : -1;
}

void destroy(void *handle)
{
    (void)handle;
    g.api = NULL;
    telex_end();
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g.api == NULL || event == NULL) return;

    if(event->type == QEAF_INPUT_KEY) {
        if(event->pressed != 0u) key_input(event->code);
    } else if(event->type == QEAF_INPUT_TOUCH) {
        if(event->pressed != 0u) {
            int index;
            layout_keyboard();
            index = kb_hit(event->x, event->y);
            if(index >= 0) {
                qeaf_vf_touch_begin(&g_touch, g.keys[index].x, g.keys[index].y,
                                    g.keys[index].w, g.keys[index].h, 8,
                                    COLOR_PANEL, 0);
                touch_key(&g.keys[index]);
            }
        } else {
            qeaf_vf_touch_cancel(&g_touch);
        }
    }
    draw_screen();
}
