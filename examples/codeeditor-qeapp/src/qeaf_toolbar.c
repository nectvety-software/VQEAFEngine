/* qeaf_toolbar.c - geometry for the app-owned editing toolbar. */
#include "qeaf_toolbar.h"

#include "qeaf_code_util.h"
#include "qeaf_theme.h"

#define TB_GAP 8
#define TB_PAD 10

int tb_layout(qeaf_tb_key_t *out, int cap)
{
    static const char labels[TB_BAR_KEYS][8] = {
        "TAB", "<", ">", "^", "v", "UND", "DEL", "RET", "RUN"
    };
    static const uint8_t kinds[TB_BAR_KEYS] = {
        TB_TAB, TB_LEFT, TB_RIGHT, TB_UP, TB_DOWN,
        TB_UNDO, TB_DEL, TB_ENTER, TB_RUN
    };
    static const uint16_t weights[TB_BAR_KEYS] = {
        10, 9, 9, 9, 9, 11, 10, 10, 13
    };
    uint32_t total = 0;
    int avail, x, used = 0, i;
    int y = TH_KEYBAR_Y + 12;
    int h = TH_KEYBAR_H - 24;

    if(out == NULL || cap < TB_BAR_KEYS) return 0;
    for(i = 0; i < TB_BAR_KEYS; i++) total += weights[i];
    avail = TH_W - 2 * TB_PAD - (TB_BAR_KEYS - 1) * TB_GAP;
    x = TB_PAD;
    for(i = 0; i < TB_BAR_KEYS; i++) {
        int w = (int)((uint32_t)avail * weights[i] / total);
        out[i].kind = kinds[i];
        qeaf_copy_trunc(out[i].label, labels[i], (int)sizeof(out[i].label));
        out[i].x = x;
        out[i].y = y;
        out[i].w = w;
        out[i].h = h;
        x += w + TB_GAP;
        used += w;
    }
    out[TB_BAR_KEYS - 1].w += avail - used;
    return TB_BAR_KEYS;
}

int tb_hit(int x, int y, const qeaf_tb_key_t *keys, int n)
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
