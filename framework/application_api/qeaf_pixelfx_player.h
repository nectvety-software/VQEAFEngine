/* qeaf_pixelfx_player.h - plays .pfx clips baked from pixelfx into an RGB565 buffer.
 *
 * Part of the VQEAFEngine port of pixelfx (MIT, (c) 2026 Patch, Hugo Duprez),
 * see docs/PIXELFX.md. Header-only, freestanding: no libc, no heap, no float.
 * Clip bytes may come from a const array or from a file; every read is bounds
 * checked, so a truncated or damaged file is rejected rather than overrun.
 *
 * .pfx (little-endian): "PFX1", u16 w, h, i16 origin_x, origin_y, u16 fps,
 * frames, u8 flags(1 = loop), 0, u16 ncolor, nlight; ncolor x {u16 rgb565,
 * u8 alpha}; nlight x u16 rgb565; (frames+1) x u32 offsets; per frame a color
 * plane then a light plane: u16 x, y, w, h + runs of {u8 index, LEB128 count}.
 */
#ifndef VQEAF_QEAF_PIXELFX_PLAYER_H
#define VQEAF_QEAF_PIXELFX_PLAYER_H

#include <stdint.h>
#include <stddef.h>

typedef struct {
    const uint8_t *data;
    uint32_t size;
    uint16_t w, h;
    int16_t origin_x, origin_y;
    uint16_t fps, frames, ncolor, nlight;
    uint8_t loop;
    uint32_t color_at, light_at, offs_at;
} qeaf_pfx_clip_t;

static inline uint32_t qeaf_pfx_u16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static inline uint32_t qeaf_pfx_u32(const uint8_t *p) { return qeaf_pfx_u16(p) | (qeaf_pfx_u16(p + 2) << 16); }

/* 0 on success, -1 if the bytes are not a usable clip. */
static inline int qeaf_pfx_open(qeaf_pfx_clip_t *c, const void *data, size_t size)
{
    const uint8_t *d = (const uint8_t *)data;
    if(!c || !d || size < 22 || size > 0x7fffffffu) return -1;
    if(d[0] != 'P' || d[1] != 'F' || d[2] != 'X' || d[3] != '1') return -1;
    c->data = d;
    c->size = (uint32_t)size;
    c->w = (uint16_t)qeaf_pfx_u16(d + 4);
    c->h = (uint16_t)qeaf_pfx_u16(d + 6);
    c->origin_x = (int16_t)qeaf_pfx_u16(d + 8);
    c->origin_y = (int16_t)qeaf_pfx_u16(d + 10);
    c->fps = (uint16_t)qeaf_pfx_u16(d + 12);
    c->frames = (uint16_t)qeaf_pfx_u16(d + 14);
    c->loop = d[16] & 1u;
    c->ncolor = (uint16_t)qeaf_pfx_u16(d + 18);
    c->nlight = (uint16_t)qeaf_pfx_u16(d + 20);
    if(!c->w || !c->h || c->w > 4096 || c->h > 4096 || !c->fps || !c->frames) return -1;
    if(c->ncolor > 255 || c->nlight > 255) return -1;
    c->color_at = 22;
    c->light_at = c->color_at + 3u * c->ncolor;
    c->offs_at = c->light_at + 2u * c->nlight;
    if((uint64_t)c->offs_at + 4u * ((uint64_t)c->frames + 1u) > size) return -1;
    return 0;
}

/* Frame to show `ms` after the effect started, or -1 once a one-shot is over. */
static inline int32_t qeaf_pfx_frame_at(const qeaf_pfx_clip_t *c, uint32_t ms)
{
    uint64_t f = (uint64_t)ms * c->fps / 1000u;
    if(c->loop) return (int32_t)(f % c->frames);
    return f < c->frames ? (int32_t)f : -1;
}

static inline uint16_t qeaf_pfx_mix565(uint16_t d, uint16_t s, uint32_t a)
{
    uint32_t r = (((s >> 11) & 31u) * a + ((d >> 11) & 31u) * (255u - a) + 127u) / 255u;
    uint32_t g = (((s >> 5) & 63u) * a + ((d >> 5) & 63u) * (255u - a) + 127u) / 255u;
    uint32_t b = ((s & 31u) * a + (d & 31u) * (255u - a) + 127u) / 255u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static inline uint16_t qeaf_pfx_add565(uint16_t d, uint16_t s)
{
    uint32_t r = ((d >> 11) & 31u) + ((s >> 11) & 31u);
    uint32_t g = ((d >> 5) & 63u) + ((s >> 5) & 63u);
    uint32_t b = (d & 31u) + (s & 31u);
    if(r > 31u) r = 31u;
    if(g > 63u) g = 63u;
    if(b > 31u) b = 31u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

/* Returns the bytes consumed, or 0 on malformed input. (ax, ay) is where the
 * clip's top-left lands in dst. */
static inline uint32_t qeaf_pfx_plane(const qeaf_pfx_clip_t *c, const uint8_t *p, uint32_t len,
                                      int light, uint16_t *dst, int32_t dw, int32_t dh,
                                      int32_t ax, int32_t ay, int flip)
{
    if(len < 8) return 0;
    uint32_t bx = qeaf_pfx_u16(p), by = qeaf_pfx_u16(p + 2);
    uint32_t bw = qeaf_pfx_u16(p + 4), bh = qeaf_pfx_u16(p + 6);
    if(bx + bw > c->w || by + bh > c->h) return 0;
    uint32_t total = bw * bh, done = 0, at = 8;
    while(done < total) {
        if(at >= len) return 0;
        uint32_t idx = p[at++], run = 0, shift = 0;
        for(;;) {
            if(at >= len || shift > 28) return 0;
            uint8_t b = p[at++];
            run |= (uint32_t)(b & 127u) << shift;
            if(!(b & 128u)) break;
            shift += 7;
        }
        if(run == 0 || run > total - done || idx > (light ? c->nlight : c->ncolor)) return 0;
        if(idx) {
            const uint8_t *e = c->data + (light ? c->light_at + 2u * (idx - 1u)
                                                : c->color_at + 3u * (idx - 1u));
            uint16_t s = (uint16_t)qeaf_pfx_u16(e);
            uint32_t a = light ? 255u : e[2];
            for(uint32_t i = done; i < done + run; i++) {
                int32_t cx = (int32_t)(bx + i % bw), cy = (int32_t)(by + i / bw);
                int32_t x = ax + (flip ? (int32_t)c->w - 1 - cx : cx), y = ay + cy;
                if(x < 0 || y < 0 || x >= dw || y >= dh) continue;
                uint16_t *o = dst + (size_t)y * (size_t)dw + x;
                if(light) *o = qeaf_pfx_add565(*o, s);
                else if(a >= 255u) *o = s;
                else *o = qeaf_pfx_mix565(*o, s, a);
            }
        }
        done += run;
    }
    return at;
}

/* Composite one frame over dst (dw x dh, RGB565), with the effect's origin at
 * (x, y). Redraw your background first: the frame is blended onto it.
 * 0 on success, -1 on a bad frame number or damaged data. */
static inline int qeaf_pfx_draw(const qeaf_pfx_clip_t *c, int32_t frame, uint16_t *dst,
                                int32_t dw, int32_t dh, int32_t x, int32_t y, int flip)
{
    if(!c || !c->data || !dst || frame < 0 || frame >= c->frames || dw <= 0 || dh <= 0) return -1;
    uint32_t from = qeaf_pfx_u32(c->data + c->offs_at + 4u * (uint32_t)frame);
    uint32_t to = qeaf_pfx_u32(c->data + c->offs_at + 4u * (uint32_t)frame + 4u);
    if(from > to || to > c->size) return -1;
    if(x < -65536 || x > 65536 || y < -65536 || y > 65536) return 0;
    /* a mirrored clip keeps its origin on the same point */
    int32_t ax = x - (flip ? (int32_t)c->w - c->origin_x : c->origin_x), ay = y - c->origin_y;
    uint32_t used = qeaf_pfx_plane(c, c->data + from, to - from, 0, dst, dw, dh, ax, ay, flip);
    if(!used) return -1;
    return qeaf_pfx_plane(c, c->data + from + used, to - from - used, 1,
                          dst, dw, dh, ax, ay, flip) ? 0 : -1;
}

#endif /* VQEAF_QEAF_PIXELFX_PLAYER_H */
