/* qeaf_keyboard.c - keyboard layout.
 *
 * Weights, not pixel widths: each row divides the available span by the sum of
 * its key weights, so the wide keys (shift, backspace, space, return) stay
 * proportional at any canvas width and the last key absorbs the rounding
 * remainder. Nothing here allocates.
 */
#include "qeaf_keyboard.h"

#include "qeaf_code_util.h"
#include "qeaf_theme.h"

typedef struct {
    uint8_t kind;
    char ch;
    uint16_t weight;
    const char *label;
} rowdef_t;

#define W_CHAR 10
#define W_WIDE 15
#define W_SPACE 40

static void set_label(qeaf_key_t *key, const char *text, int shift)
{
    qeaf_copy_trunc(key->label, text, (int)sizeof(key->label));
    if(shift && text[0] >= 'a' && text[0] <= 'z' && text[1] == '\0') {
        key->label[0] = (char)(text[0] - 32);
    }
}

static int place_row(qeaf_key_t *out, int n, int y, const rowdef_t *defs,
                     int count, int shift, int height)
{
    uint32_t total = 0;
    int i, x, avail, used = 0;

    if(count <= 0) return n;
    for(i = 0; i < count; i++) total += defs[i].weight;
    if(total == 0) return n;

    avail = TH_W - 2 * TH_KB_PAD - (count - 1) * TH_KEY_GAP;
    x = TH_KB_PAD;
    for(i = 0; i < count; i++) {
        int w = (int)((uint32_t)avail * defs[i].weight / total);
        qeaf_key_t *key = &out[n];
        key->kind = defs[i].kind;
        key->ch = defs[i].ch;
        key->x = x;
        key->y = y;
        key->w = w;
        key->h = height;
        if(defs[i].kind == QK_CHAR) {
            char one[2];
            one[0] = defs[i].ch;
            one[1] = '\0';
            set_label(key, one, shift);
        } else {
            set_label(key, defs[i].label != NULL ? defs[i].label : "", shift);
        }
        x += w + TH_KEY_GAP;
        used += w;
        n++;
    }
    /* Flush the last key to the right padding edge. */
    out[n - 1].w += avail - used;
    return n;
}

static int place_chars(qeaf_key_t *out, int n, int y, const char *chars,
                       int shift)
{
    rowdef_t defs[12];
    int count = 0;

    while(chars[count] != '\0' && count < 12) {
        defs[count].kind = QK_CHAR;
        defs[count].ch = chars[count];
        defs[count].weight = W_CHAR;
        defs[count].label = NULL;
        count++;
    }
    return place_row(out, n, y, defs, count, shift, TH_KEY_H);
}

int kb_layout(int layer, int shift, qeaf_key_t *out, int cap)
{
    rowdef_t defs[12];
    int n = 0, i, y;

    if(out == NULL || cap < QK_MAX_KEYS) return 0;

    if(layer == 0) {
        y = TH_KB_Y + TH_KB_PAD;
        n = place_chars(out, n, y, "qwertyuiop", shift);
        y += TH_KEY_H + TH_KEY_GAP;
        n = place_chars(out, n, y, "asdfghjkl", shift);
        y += TH_KEY_H + TH_KEY_GAP;

        defs[0].kind = QK_SHIFT;
        defs[0].ch = 0;
        defs[0].weight = W_WIDE;
        defs[0].label = "SHIFT";
        for(i = 0; i < 7; i++) {
            defs[i + 1].kind = QK_CHAR;
            defs[i + 1].ch = "zxcvbnm"[i];
            defs[i + 1].weight = W_CHAR;
            defs[i + 1].label = NULL;
        }
        defs[8].kind = QK_BACK;
        defs[8].ch = 0;
        defs[8].weight = W_WIDE;
        defs[8].label = "DEL";
        n = place_row(out, n, y, defs, 9, shift, TH_KEY_H);
        y += TH_KEY_H + TH_KEY_GAP;

        defs[0].kind = QK_LAYER;
        defs[0].ch = 0;
        defs[0].weight = W_WIDE;
        defs[0].label = "123";
        defs[1].kind = QK_CHAR;
        defs[1].ch = ',';
        defs[1].weight = W_CHAR;
        defs[1].label = NULL;
        defs[2].kind = QK_SPACE;
        defs[2].ch = ' ';
        defs[2].weight = W_SPACE;
        defs[2].label = "SPACE";
        defs[3].kind = QK_CHAR;
        defs[3].ch = '.';
        defs[3].weight = W_CHAR;
        defs[3].label = NULL;
        defs[4].kind = QK_ENTER;
        defs[4].ch = 0;
        defs[4].weight = W_WIDE;
        defs[4].label = "RET";
        n = place_row(out, n, y, defs, 5, shift, TH_KEY_H);
        return n;
    }

    y = TH_KB_Y + TH_KB_PAD;
    n = place_chars(out, n, y, "1234567890", shift);
    y += TH_KEY_H + TH_KEY_GAP;
    n = place_chars(out, n, y, "{}[]()<>", shift);
    y += TH_KEY_H + TH_KEY_GAP;
    n = place_chars(out, n, y, "+-*/=;:'\"", shift);
    y += TH_KEY_H + TH_KEY_GAP;

    defs[0].kind = QK_LAYER;
    defs[0].ch = 0;
    defs[0].weight = W_WIDE;
    defs[0].label = "ABC";
    defs[1].kind = QK_CHAR;
    defs[1].ch = '\\';
    defs[1].weight = W_CHAR;
    defs[1].label = NULL;
    defs[2].kind = QK_SPACE;
    defs[2].ch = ' ';
    defs[2].weight = W_SPACE;
    defs[2].label = "SPACE";
    defs[3].kind = QK_CHAR;
    defs[3].ch = '_';
    defs[3].weight = W_CHAR;
    defs[3].label = NULL;
    defs[4].kind = QK_ENTER;
    defs[4].ch = 0;
    defs[4].weight = W_WIDE;
    defs[4].label = "RET";
    return place_row(out, n, y, defs, 5, shift, TH_KEY_H);
}

int kb_keybar_layout(qeaf_key_t *out, int cap)
{
    static const char *const labels[QK_BAR_KEYS] = {
        "TAB", "<", ">", "^", "v", "UNDO", "RUN"
    };
    static const uint8_t kinds[QK_BAR_KEYS] = {
        QK_TAB, QK_LEFT, QK_RIGHT, QK_UP, QK_DOWN, QK_UNDO, QK_RUN
    };
    static const uint16_t weights[QK_BAR_KEYS] = {
        W_WIDE, W_CHAR, W_CHAR, W_CHAR, W_CHAR, W_WIDE, W_WIDE + 4
    };
    rowdef_t defs[QK_BAR_KEYS];
    int i;

    if(out == NULL || cap < QK_BAR_KEYS) return 0;
    for(i = 0; i < QK_BAR_KEYS; i++) {
        defs[i].kind = kinds[i];
        defs[i].ch = 0;
        defs[i].weight = weights[i];
        defs[i].label = labels[i];
    }
    return place_row(out, 0, TH_KEYBAR_Y + 12, defs, QK_BAR_KEYS, 0,
                     TH_KEYBAR_H - 24);
}

int kb_hit(int x, int y, const qeaf_key_t *keys, int n)
{
    int i;
    if(keys == NULL) return -1;
    for(i = 0; i < n; i++) {
        if(x < keys[i].x || x >= keys[i].x + keys[i].w) continue;
        if(y < keys[i].y || y >= keys[i].y + keys[i].h) continue;
        return i;
    }
    return -1;
}
