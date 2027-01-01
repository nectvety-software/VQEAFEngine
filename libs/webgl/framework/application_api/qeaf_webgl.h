/* QEAF WebGL-like raster core (C11 mirror of the screen-space part of
 * libs/webgl/rust/webgl.rs). Integers only, no libc, no allocation. */
#ifndef QEAF_WEBGL_H
#define QEAF_WEBGL_H
#include <stdint.h>

typedef struct { int32_t x, y, q; } qeaf_webgl_vert; /* x,y: 1/16 px, within +-100000; q: 1/w */
typedef struct { uint16_t *color; int32_t *depth; int width, height; } qeaf_webgl_ctx;

static inline void qeaf_webgl_clear(qeaf_webgl_ctx *g, uint16_t color)
{
    for (int i = 0; i < g->width * g->height; i++) { g->color[i] = color; g->depth[i] = 0; }
}

static inline int64_t qeaf_webgl_edge(qeaf_webgl_vert p, qeaf_webgl_vert q, int32_t x, int32_t y)
{
    return (int64_t)(q.x - p.x) * (y - p.y) - (int64_t)(q.y - p.y) * (x - p.x);
}

/* Front face: counter-clockwise on screen. */
static inline void qeaf_webgl_triangle(qeaf_webgl_ctx *g, qeaf_webgl_vert a,
    qeaf_webgl_vert c, qeaf_webgl_vert b, uint16_t color)
{
    int64_t area = qeaf_webgl_edge(a, b, c.x, c.y);
    if (area <= 0) return;
    for (int y = 0; y < g->height; y++) {
        for (int x = 0; x < g->width; x++) {
            int32_t px = x * 16 + 8, py = y * 16 + 8;
            int64_t u = qeaf_webgl_edge(b, c, px, py), v = qeaf_webgl_edge(c, a, px, py);
            int64_t w = qeaf_webgl_edge(a, b, px, py);
            if (u < 0 || v < 0 || w < 0) continue;
            int32_t z = (int32_t)((u * a.q + v * b.q + w * c.q) / area);
            int i = y * g->width + x;
            if (z > g->depth[i]) { g->depth[i] = z; g->color[i] = color; }
        }
    }
}
#endif
