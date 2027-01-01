/* The scene of parity.mjs, drawn by the C port. */
#include <stdio.h>
#include "qeaf_pixelfx.h"
static uint32_t color[96 * 96], light[96 * 96];
#define C(i) qeaf_pfx_ramp(QEAF_PFX_PAL_FIRE, ((i) + 0.5) / 8)
#define I(i) qeaf_pfx_ramp(QEAF_PFX_PAL_ICE, ((i) + 0.5) / 8)
int main(int argc, char **argv)
{
    qeaf_pfx_canvas_t p;
    qeaf_pfx_init(&p, color, light, 96, 96);
    for(int pass = 0; pass < 2; pass++) {
        qeaf_pfx_place(&p, 48, 48, pass, pass ? 0.6 : 0);
        qeaf_pfx_circle(&p, -20, -18, 11.5, C(4), 1);
        qeaf_pfx_ellipse(&p, 18, -20, 14, 7, C(3), 0.6);
        qeaf_pfx_ring(&p, 0, 0, 30, 4, I(5), 0.8);
        qeaf_pfx_arc(&p, 0, 0, 40, 7, -1.2, 1.9, C(6), 1);
        qeaf_pfx_line(&p, -40, 30, 35, 12, I(6), 1);
        qeaf_pfx_rect(&p, -30, 12, 17, 9, C(2), 0.4);
        qeaf_pfx_glow(&p, 10, 10, 26, C(5), 0.6);
        qeaf_pfx_glow_ring(&p, 0, 0, 30, 8, I(4), 0.4);
        for(int i = 0; i < 40; i++) {
            double x, y;
            qeaf_pfx_fly(0, 0, qeaf_pfx_rand3(i, 1, 2) * 80 - 40, qeaf_pfx_rand3(i, 3, 4) * -60, 0.7, 90, 2, &x, &y);
            qeaf_pfx_px(&p, x, y, qeaf_pfx_ramp(QEAF_PFX_PAL_FIRE, qeaf_pfx_rand3(i, 5, 6)));
            qeaf_pfx_light(&p, x, y, C(5), 0.5);
            qeaf_pfx_blend(&p, x + 3, y + 3, I(3), 0.5);
            qeaf_pfx_dot(&p, qeaf_pfx_noise2(i * 0.37, 2.1, 7) * 30, qeaf_pfx_fbm(i * 0.21, 0.4, 3, 3) * 30 + 30, I(7), 0.7);
        }
        qeaf_pfx_rng_t r = qeaf_pfx_rng(9);
        double pts[17][2];
        int n = qeaf_pfx_bolt(&r, -40, -40, 40, 35, 0.22, 4, pts);
        for(int i = 0; i < n; i++) qeaf_pfx_px(&p, pts[i][0], pts[i][1], C(7));
    }
    FILE *f = argc > 1 ? fopen(argv[1], "wb") : 0;
    if(!f) return 1;
    fwrite(color, 4, 96 * 96, f);
    fwrite(light, 4, 96 * 96, f);
    return fclose(f) != 0;
}
