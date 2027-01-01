/* player <clip.pfx> <ref.bin>  : compare every frame with the reference
 * player <clip.pfx>            : throw damaged copies at the decoder */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qeaf_pixelfx_player.h"

static uint8_t *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    if(!f) exit(2);
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    rewind(f);
    uint8_t *d = malloc(*n);
    if(fread(d, 1, *n, f) != *n) exit(2);
    fclose(f);
    return d;
}

int main(int argc, char **argv)
{
    size_t n, rn;
    uint8_t *d = slurp(argv[1], &n);
    qeaf_pfx_clip_t c;
    if(qeaf_pfx_open(&c, d, n)) return 3;
    size_t px = (size_t)c.w * c.h;
    uint16_t *fb = malloc(px * 2);
    if(argc > 2) {
        uint16_t *ref = (uint16_t *)slurp(argv[2], &rn);
        if(rn != px * 2 * c.frames) return 4;
        int worst = 0;
        double sum = 0;
        for(int f = 0; f < c.frames; f++) {
            for(size_t i = 0; i < px; i++) fb[i] = (uint16_t)((3 << 11) | (5 << 5) | 4);
            if(qeaf_pfx_draw(&c, f, fb, c.w, c.h, c.origin_x, c.origin_y, 0)) return 5;
            for(size_t i = 0; i < px; i++) {
                uint16_t a = fb[i], b = ref[(size_t)f * px + i];
                int e[3] = { abs((a >> 11) - (b >> 11)), abs(((a >> 5) & 63) - ((b >> 5) & 63)) / 2, abs((a & 31) - (b & 31)) };
                for(int k = 0; k < 3; k++) { if(e[k] > worst) worst = e[k]; sum += e[k]; }
            }
        }
        printf("frames=%d mean_err=%.4f worst=%d (5-bit steps)\n", c.frames, sum / ((double)px * c.frames * 3), worst);
        return 0;
    }
    unsigned s = 12345, rejected = 0;
    for(int t = 0; t < 3000; t++) {
        s = s * 1103515245u + 12345u;
        size_t len = t % 3 == 0 ? s % (n + 1) : n;
        uint8_t *m = malloc(len ? len : 1); /* exact size, so ASan sees overreads */
        memcpy(m, d, len);
        for(int k = 0; len && k < 1 + t % 7; k++) {
            s = s * 1103515245u + 12345u;
            size_t at = (t & 1) ? (s >> 4) % len : (s >> 4) % (len < 600 ? len : 600);
            m[at] ^= (uint8_t)(1u << (s & 7));
        }
        qeaf_pfx_clip_t b;
        uint16_t small[64 * 64];
        if(qeaf_pfx_open(&b, m, len)) rejected++;
        else
            for(int f = 0; f < b.frames && f < 40; f++)
                if(qeaf_pfx_draw(&b, f, small, 64, 64, 32, 40, f & 1)) { rejected++; break; }
        free(m);
    }
    printf("fuzz: 3000 damaged clips, %u rejected, no sanitizer error\n", rejected);
    return 0;
}
