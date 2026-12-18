/* C probe for the Google Fonts library (qeaf_fonts.h).
 *
 * Drives 90 draws (15 families x 3 weights x sizes 24/48) plus Cuneiform,
 * fallback, coverage, clamping and clipping checks. The trace matches
 * fonts_probe/harness.rs line for line. Build with -Wall -Wextra -Werror. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "qeaf_fonts.h"

static int g_blits;
static int g_nonzero;
static uint16_t g_canvas[720 * 1560];
static int g_minx, g_miny, g_maxx, g_maxy;

static int QEAF_APP_CALL cap_blit(int x, int y, int w, int h, int stride, const uint16_t *px)
{
    g_blits++;
    for(int r = 0; r < h; r++) {
        for(int c = 0; c < w; c++) {
            int dx = x + c, dy = y + r;
            uint16_t v = px[r * stride + c];
            int inside = dx >= 0 && dx < 720 && dy >= 0 && dy < 1560;
            if(inside) g_canvas[dy * 720 + dx] = v;
            if(inside && v != 0) {
                g_nonzero++;
                if(dx < g_minx) g_minx = dx;
                if(dy < g_miny) g_miny = dy;
                if(dx > g_maxx) g_maxx = dx;
                if(dy > g_maxy) g_maxy = dy;
            }
        }
    }
    return 0;
}

static void reset_stats(void)
{
    g_blits = 0;
    g_nonzero = 0;
    g_minx = 99999; g_miny = 99999; g_maxx = -1; g_maxy = -1;
    memset(g_canvas, 0, sizeof(g_canvas));
}

static unsigned long long fnv1a_canvas(void)
{
    unsigned long long h = 1469598103934665603ULL;
    for(int i = 0; i < 720 * 1560; i++) {
        h ^= g_canvas[i];
        h *= 1099511628211ULL;
    }
    return h;
}

int main(void)
{
    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.size = (uint32_t)sizeof(api);
    api.abi_version = 6;
    api.blit_pixels = cap_blit;

    printf("api count=%d/%d default=%d line24=%d base24=%d cap24=%d\n",
           qeaf_fonts_family_count(), qeaf_fonts_weight_count(),
           qeaf_fonts_default_family(), qeaf_fonts_line_height(24),
           qeaf_fonts_baseline(24), qeaf_fonts_cap_height(24));
    printf("api find=%d/%d/%d label=%s/%s scaled=%d/%d\n",
           qeaf_fonts_find_family("roboto"), qeaf_fonts_find_family("bitcount-single"),
           qeaf_fonts_find_family("nope"), qeaf_fonts_family_label(0),
           qeaf_fonts_family_label(5), qeaf_fonts_scaled_size(24, 100),
           qeaf_fonts_scaled_size(24, 150));

    const char *sample = "Xin ch\u00e0o, QEAF! Ti\u1ebfng Vi\u1ec7t \u0110\u1eb7ng \u01af\u01a1 \u20ab \u2014 0123";
    for(int fam = 0; fam < QEAF_FONTS_FAMILY_COUNT; fam++) {
        for(int w = 0; w < 3; w++) {
            for(int si = 0; si < 2; si++) {
                int size = si == 0 ? 24 : 48;
                qeaf_fonts_style_t st = qeaf_fonts_style(fam, w, size, 0xFFFF, 0x0000);
                reset_stats();
                int m = qeaf_fonts_measure(&st, sample);
                int d = qeaf_fonts_draw_text(&api, 16, 20, &st, sample);
                unsigned long long h = fnv1a_canvas();
                printf("draw fam=%d w=%d size=%d measure=%d ret=%d blits=%d nz=%d box=%d,%d..%d,%d canvas=%016llx\n",
                       fam, w, size, m, d, g_blits, g_nonzero, g_minx, g_miny, g_maxx, g_maxy, h);
            }
        }
    }

    reset_stats();
    qeaf_fonts_style_t cun = qeaf_fonts_style(QEAF_FONTS_FAMILY_NOTO_SANS_CUNEIFORM, QEAF_FONTS_REGULAR, 32, 0xFFFF, 0x0000);
    const char *cuneiform = "\xF0\x92\x80\x80" "\xF0\x92\x80\xB1" "\xF0\x92\x90\x80";
    int cm = qeaf_fonts_measure(&cun, cuneiform);
    int cd = qeaf_fonts_draw_text(&api, 20, 200, &cun, cuneiform);
    unsigned long long ch = fnv1a_canvas();
    printf("cuneiform measure=%d ret=%d blits=%d nz=%d box=%d,%d..%d,%d canvas=%016llx\n",
           cm, cd, g_blits, g_nonzero, g_minx, g_miny, g_maxx, g_maxy, ch);

    reset_stats();
    qeaf_fonts_style_t st = qeaf_fonts_style(QEAF_FONTS_FAMILY_UBUNTU, QEAF_FONTS_BOLD, 32, 0xFFFF, 0x0000);
    st.fallback = -1;
    int m1 = qeaf_fonts_measure(&st, "\u0102\u1ec6\u1ef8");
    st.fallback = QEAF_FONTS_FAMILY_ROBOTO;
    reset_stats();
    int m2 = qeaf_fonts_measure(&st, "\u0102\u1ec6\u1ef8");
    int d2 = qeaf_fonts_draw_text(&api, 10, 10, &st, "\u0102\u1ec6\u1ef8");
    printf("fallback none=%d roboto=%d draw=%d nz=%d\n", m1, m2, d2, g_nonzero);
    printf("supports ubuntu A=%d bitcount A=%d bitcount viet=%d\n",
           qeaf_fonts_supports(2, 0, 'A'), qeaf_fonts_supports(5, 0, 'A'),
           qeaf_fonts_supports(5, 0, 0x1EC7));
    printf("supports cuneiform noto=%d ubuntu=%d noto_latin=%d viet_ubuntu=%d be_vietnam=%d\n",
           qeaf_fonts_supports(QEAF_FONTS_FAMILY_NOTO_SANS_CUNEIFORM, 0, 0x12000),
           qeaf_fonts_supports(QEAF_FONTS_FAMILY_UBUNTU, 0, 0x12000),
           qeaf_fonts_supports(QEAF_FONTS_FAMILY_NOTO_SANS_CUNEIFORM, 0, 'A'),
           qeaf_fonts_supports(QEAF_FONTS_FAMILY_UBUNTU, 0, 0x1EC7),
           qeaf_fonts_supports(QEAF_FONTS_FAMILY_BE_VIETNAM_PRO, 0, 0x1EC7));

    reset_stats();
    st = qeaf_fonts_style(QEAF_FONTS_FAMILY_KANIT, QEAF_FONTS_REGULAR, 1, 0xFFFF, 0x0000);
    int tiny = qeaf_fonts_draw_text(&api, 0, 0, &st, "Ag");
    st = qeaf_fonts_style(QEAF_FONTS_FAMILY_KANIT, QEAF_FONTS_REGULAR, 300, 0xFFFF, 0x0000);
    int big = qeaf_fonts_measure(&st, "Ag");
    printf("clamp tiny=%d big=%d\n", tiny, big);

    reset_stats();
    st = qeaf_fonts_style(1, 0, 32, 0xFFFF, 0x0000);
    int clip = qeaf_fonts_draw_text(&api, -20, -10, &st, "Clip");
    printf("clip ret=%d nz=%d blits=%d\n", clip, g_nonzero, g_blits);

    int mc = qeaf_fonts_missing_count(5, 0, "A\u1ebc\u1ec1\u1ef5");
    int mc2 = qeaf_fonts_glyph_advance(1, 0, 24, 'A');
    printf("extra missing=%d advA=%d\n", mc, mc2);
    return 0;
}
