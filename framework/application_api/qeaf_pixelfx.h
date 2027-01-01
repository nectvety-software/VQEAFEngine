/* qeaf_pixelfx.h - pixelfx's drawing core, ported to freestanding C.
 *
 * Ported from https://github.com/patch-gg/pixelfx (src/core/math.js, color.js,
 * painter.js, particles.js, shapes.js, fx.js), MIT License,
 * Copyright (c) 2026 Patch, Copyright (c) 2026 Hugo Duprez.
 * Full licence text: docs/PIXELFX.md.
 *
 * Header-only, no libc, no libm, no heap. The app supplies two static w*h
 * uint32 buffers: `color` (0xAABBGGRR, 0 = empty) and `light` (additive glow).
 * Draw into them, then qeaf_pfx_composite() puts both onto an RGB565 frame.
 * Shape colors and alphas are constants here; the JS version also accepts
 * functions, which you get in C by calling dot() in your own loop.
 */
#ifndef VQEAF_QEAF_PIXELFX_H
#define VQEAF_QEAF_PIXELFX_H

#include <stdint.h>
#include <stddef.h>
#include "qeaf_pixelfx_player.h"

#define QEAF_PFX_PI  3.14159265358979323846
#define QEAF_PFX_TAU 6.28318530717958647692

/* ---- maths (libm replacements; inputs are expected to be finite) -------- */
static inline double qeaf_pfx_clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
static inline double qeaf_pfx_abs(double x) { return x < 0 ? -x : x; }
static inline double qeaf_pfx_min(double a, double b) { return a < b ? a : b; }
static inline double qeaf_pfx_max(double a, double b) { return a > b ? a : b; }
static inline int32_t qeaf_pfx_floor(double x)
{
    x = qeaf_pfx_clamp(x, -1000000000.0, 1000000000.0);
    int32_t i = (int32_t)x;
    return i - (x < i);
}
static inline int32_t qeaf_pfx_ceil(double x) { return -qeaf_pfx_floor(-x); }
static inline int32_t qeaf_pfx_round(double x) { return qeaf_pfx_floor(x + 0.5); }
static inline double qeaf_pfx_sqrt(double x)
{
    if(!(x > 0)) return 0;
    union { double d; uint64_t u; } g;
    g.d = x;
    g.u = (g.u >> 1) + 0x1ff8000000000000ull;
    for(int i = 0; i < 5; i++) g.d = 0.5 * (g.d + x / g.d);
    return g.d;
}
static inline double qeaf_pfx_sin(double x)
{
    x -= QEAF_PFX_TAU * qeaf_pfx_floor(x / QEAF_PFX_TAU + 0.5);
    if(x > QEAF_PFX_PI / 2) x = QEAF_PFX_PI - x;
    if(x < -QEAF_PFX_PI / 2) x = -QEAF_PFX_PI - x;
    double x2 = x * x;
    return x * (1 + x2 * (-1.0 / 6 + x2 * (1.0 / 120 + x2 * (-1.0 / 5040 +
           x2 * (1.0 / 362880 + x2 * (-1.0 / 39916800 + x2 / 6227020800.0))))));
}
static inline double qeaf_pfx_cos(double x) { return qeaf_pfx_sin(x + QEAF_PFX_PI / 2); }
static inline double qeaf_pfx_atan2(double y, double x)
{
    double ax = qeaf_pfx_abs(x), ay = qeaf_pfx_abs(y), hi = qeaf_pfx_max(ax, ay);
    if(hi == 0) return 0;
    double z = qeaf_pfx_min(ax, ay) / hi;
    z = z / (1 + qeaf_pfx_sqrt(1 + z * z)); /* halve the angle twice */
    z = z / (1 + qeaf_pfx_sqrt(1 + z * z));
    double s = z * z, a = 4 * z * (1 + s * (-1.0 / 3 + s * (1.0 / 5 + s * (-1.0 / 7 +
               s * (1.0 / 9 + s * (-1.0 / 11 + s / 13))))));
    if(ay > ax) a = QEAF_PFX_PI / 2 - a;
    if(x < 0) a = QEAF_PFX_PI - a;
    return y < 0 ? -a : a;
}

/* progress of t through [t0, t1], and the usual curves */
static inline double qeaf_pfx_seg(double t, double t0, double t1) { return qeaf_pfx_clamp((t - t0) / (t1 - t0), 0, 1); }
static inline double qeaf_pfx_smooth(double e0, double e1, double x)
{
    double t = qeaf_pfx_seg(x, e0, e1);
    return t * t * (3 - 2 * t);
}
static inline double qeaf_pfx_out_cubic(double t) { double u = 1 - t; return 1 - u * u * u; }
static inline double qeaf_pfx_out_back(double t)
{
    if(t <= 0) return 0;
    if(t >= 1) return 1;
    double u = t - 1;
    return 1 + 2.70158 * u * u * u + 1.70158 * u * u;
}

/* ---- deterministic randomness: same numbers as the JS version ---------- */
static inline uint32_t qeaf_pfx_hash_step(uint32_t h, int32_t n)
{
    h = (h ^ (uint32_t)n) * 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    return h ^ (h >> 16);
}
#define QEAF_PFX_HASH_SEED 0x9e3779b9u
static inline uint32_t qeaf_pfx_hash3(int32_t a, int32_t b, int32_t c)
{
    return qeaf_pfx_hash_step(qeaf_pfx_hash_step(qeaf_pfx_hash_step(QEAF_PFX_HASH_SEED, a), b), c);
}
/* JS rand(a, b, c) */
static inline double qeaf_pfx_rand3(int32_t a, int32_t b, int32_t c) { return qeaf_pfx_hash3(a, b, c) / 4294967296.0; }

typedef struct { uint32_t s; } qeaf_pfx_rng_t;
static inline qeaf_pfx_rng_t qeaf_pfx_rng(uint32_t seed)
{
    qeaf_pfx_rng_t r;
    r.s = seed ? seed : 1u;
    return r;
}
static inline double qeaf_pfx_next(qeaf_pfx_rng_t *r) /* mulberry32, 0..1 */
{
    uint32_t t = (r->s += 0x6d2b79f5u);
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return (t ^ (t >> 14)) / 4294967296.0;
}
static inline double qeaf_pfx_range(qeaf_pfx_rng_t *r, double a, double b) { return a + (b - a) * qeaf_pfx_next(r); }

static inline double qeaf_pfx_noise2(double x, double y, int32_t seed) /* -1..1 */
{
    int32_t ix = qeaf_pfx_floor(x), iy = qeaf_pfx_floor(y);
    double fx = x - ix, fy = y - iy;
    double ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    double a = qeaf_pfx_rand3(ix, iy, seed), b = qeaf_pfx_rand3(ix + 1, iy, seed);
    double c = qeaf_pfx_rand3(ix, iy + 1, seed), d = qeaf_pfx_rand3(ix + 1, iy + 1, seed);
    double top = a + (b - a) * ux, bot = c + (d - c) * ux;
    return (top + (bot - top) * uy) * 2 - 1;
}
static inline double qeaf_pfx_fbm(double x, double y, int32_t seed, int octaves)
{
    double s = 0, a = 0.5, n = 0;
    for(int o = 0; o < octaves; o++) {
        s += qeaf_pfx_noise2(x, y, seed + o * 101) * a;
        n += a;
        x *= 2.03;
        y *= 2.03;
        a *= 0.5;
    }
    return n > 0 ? s / n : 0;
}

/* ---- colors: 0xAABBGGRR, like the JS version ---------------------------- */
static inline uint32_t qeaf_pfx_rgb(uint32_t r, uint32_t g, uint32_t b)
{
    return 0xff000000u | ((b & 255u) << 16) | ((g & 255u) << 8) | (r & 255u);
}
static inline uint32_t qeaf_pfx_mix(uint32_t a, uint32_t b, double t)
{
    t = qeaf_pfx_clamp(t, 0, 1);
    uint32_t c[3];
    for(int i = 0; i < 3; i++) {
        int x = (a >> (8 * i)) & 255, y = (b >> (8 * i)) & 255;
        c[i] = (uint32_t)(x + (y - x) * t);
    }
    return qeaf_pfx_rgb(c[0], c[1], c[2]);
}

typedef enum {
    QEAF_PFX_PAL_FIRE,
    QEAF_PFX_PAL_EMBER,
    QEAF_PFX_PAL_LAVA,
    QEAF_PFX_PAL_SMOKE,
    QEAF_PFX_PAL_DUST,
    QEAF_PFX_PAL_ICE,
    QEAF_PFX_PAL_WATER,
    QEAF_PFX_PAL_ELECTRIC,
    QEAF_PFX_PAL_VOLT,
    QEAF_PFX_PAL_POISON,
    QEAF_PFX_PAL_HOLY,
    QEAF_PFX_PAL_HEAL,
    QEAF_PFX_PAL_ARCANE,
    QEAF_PFX_PAL_SHADOW,
    QEAF_PFX_PAL_BLOOD,
    QEAF_PFX_PAL_EARTH,
    QEAF_PFX_PAL_STONE,
    QEAF_PFX_PAL_GOLD,
    QEAF_PFX_PAL_LEAF,
    QEAF_PFX_PAL_WOOD,
    QEAF_PFX_PAL_METAL,
    QEAF_PFX_PAL_BONE,
    QEAF_PFX_PAL_NEON,
    QEAF_PFX_PAL_CYBER,
    QEAF_PFX_PAL_MATRIX,
    QEAF_PFX_PAL_CANDY,
    QEAF_PFX_PAL_NIGHT,
    QEAF_PFX_PAL_COUNT
} qeaf_pfx_pal_t;

/* Ramp `id`, dark to bright, sampled at t in 0..1 (no blending). */
static inline uint32_t qeaf_pfx_ramp(qeaf_pfx_pal_t id, double t)
{
    /* plain values, no pointers: a .qen module cannot carry relocations */
    static const uint32_t v[QEAF_PFX_PAL_COUNT][8] = {
        { 0xff100b1f, 0xff18114a, 0xff1c1d8c, 0xff1a3acc, 0xff1f70f2, 0xff35aeff, 0xff7ae2ff, 0xffd6f8ff },
        { 0xff0e0a1a, 0xff12103d, 0xff141a70, 0xff1a30a8, 0xff1e56e0, 0xff2a8aff, 0xff6ac4ff },
        { 0xff0a0614, 0xff100a38, 0xff10126e, 0xff1024ac, 0xff1a50e8, 0xff2a8cff, 0xff5ad2ff },
        { 0xff120c0e, 0xff221a1d, 0xff352a2e, 0xff4b3e43, 0xff64565c, 0xff84747b, 0xffab9ca3 },
        { 0xff10161c, 0xff1c2833, 0xff2c3f4f, 0xff405a6e, 0xff587a92, 0xff789fb8, 0xffa2c8dc },
        { 0xff30140c, 0xff5c2c16, 0xff944f1f, 0xffcc7f2f, 0xffecb458, 0xffffdc9b, 0xfffff4d8, 0xffffffff },
        { 0xff301808, 0xff5a2e0e, 0xff8c5014, 0xffbc761c, 0xffe0a236, 0xfff4cc78, 0xffffecc4, 0xffffffff },
        { 0xff2e0f0a, 0xff782a17, 0xffd05025, 0xffff8c3f, 0xffffc87c, 0xfffff0c8, 0xffffffff },
        { 0xff0a1624, 0xff0c3a5e, 0xff0f68a8, 0xff18a2e8, 0xff3cd2ff, 0xff8af0ff, 0xffffffff },
        { 0xff0c1a0d, 0xff143a17, 0xff185e26, 0xff1e8a3f, 0xff2ab86c, 0xff4ae0a8, 0xff8affe0 },
        { 0xff081c2a, 0xff103e5a, 0xff186c9a, 0xff28a4d8, 0xff4ad8ff, 0xff9af0ff, 0xffe6fbff, 0xffffffff },
        { 0xff1a2008, 0xff2c3f0f, 0xff3e6617, 0xff4e9224, 0xff66c43e, 0xff8ae87e, 0xffc4ffc8, 0xffffffff },
        { 0xff260a14, 0xff52122b, 0xff881c48, 0xffc02c6b, 0xffec489a, 0xffff84c6, 0xffffc8ec, 0xffffffff },
        { 0xff080305, 0xff180a0f, 0xff30121c, 0xff4a1a2c, 0xff682443, 0xff90325e, 0xffb84880, 0xffe070a9 },
        { 0xff0a0414, 0xff140a3a, 0xff1c106a, 0xff2418a0, 0xff302ad4, 0xff505aff, 0xff8a9aff },
        { 0xff0a0e14, 0xff141e2a, 0xff1e3247, 0xff2a4969, 0xff38668e, 0xff528ab8, 0xff7cb4dc },
        { 0xff120e0e, 0xff241c1c, 0xff382c2c, 0xff4f4242, 0xff6b5c5c, 0xff8c7d7d, 0xffb2a4a4, 0xffdad0d0 },
        { 0xff06121e, 0xff082c4a, 0xff0c5286, 0xff1284c4, 0xff24b4f0, 0xff66e0ff, 0xffc4f6ff, 0xffffffff },
        { 0xff0e1a0c, 0xff183416, 0xff245222, 0xff307535, 0xff3a9a4f, 0xff48c07c, 0xff70e0b4, 0xffb0ffe4 },
        { 0xff060c16, 0xff0c1a2e, 0xff142c4a, 0xff1e426a, 0xff2c5c8e, 0xff407cb4, 0xff64a4d8 },
        { 0xff140e0c, 0xff30221c, 0xff48362e, 0xff68544a, 0xff907a6e, 0xffbaa69a, 0xffe6d8d0, 0xffffffff },
        { 0xff14181a, 0xff2c353a, 0xff48565e, 0xff6c808a, 0xff96adb8, 0xffc8dce4, 0xfff0faff },
        { 0xff16051a, 0xff330a3d, 0xff601570, 0xff8f22b0, 0xffd13cf5, 0xffe686ff, 0xfff6d2ff, 0xffffffff },
        { 0xff181404, 0xff3a3008, 0xff60520c, 0xff888010, 0xffb0b418, 0xffd8e84c, 0xfff0ffb4, 0xffffffff },
        { 0xff040a02, 0xff0c2005, 0xff163c0a, 0xff246610, 0xff349a1a, 0xff50d63c, 0xffa8ffa4, 0xffe8ffe8 },
        { 0xff5a4aff, 0xff2a9aff, 0xff3ce0ff, 0xff4ad85a, 0xffffc83c, 0xffff6c7a, 0xffd13cf5 },
        { 0xff0d0607, 0xff180a0c, 0xff261013, 0xff34171b, 0xff441f24, 0xff56292f },
    };
    static const uint8_t len[QEAF_PFX_PAL_COUNT] = { 8, 7, 7, 7, 7, 8, 8, 7, 7, 7, 8, 8, 8, 8, 7, 7, 8, 8, 8, 7, 8, 7, 8, 8, 8, 7, 6 };
    if((unsigned)id >= QEAF_PFX_PAL_COUNT) return 0;
    int i = (int)(qeaf_pfx_clamp(t, 0.0, 1.0) * len[id]);
    return v[id][i >= len[id] ? len[id] - 1 : i];
}

/* ---- canvas and painter ------------------------------------------------- */
typedef struct {
    uint32_t *color, *light; /* w*h each, caller owned */
    int32_t w, h, ox, oy;    /* (ox, oy): world position of the top-left */
    double tx, ty, flip, cs, sn; /* set by qeaf_pfx_place() */
    double fade, light_k;
} qeaf_pfx_canvas_t;

static inline void qeaf_pfx_place(qeaf_pfx_canvas_t *p, double x, double y, int flip, double angle)
{
    p->tx = x;
    p->ty = y;
    p->flip = flip ? -1 : 1;
    p->cs = qeaf_pfx_cos(angle);
    p->sn = qeaf_pfx_sin(angle);
    if(angle == 0) { p->cs = 1; p->sn = 0; }
}
static inline void qeaf_pfx_init(qeaf_pfx_canvas_t *p, uint32_t *color, uint32_t *light, int32_t w, int32_t h)
{
    p->color = color;
    p->light = light;
    p->w = w;
    p->h = h;
    p->ox = p->oy = 0;
    p->fade = p->light_k = 1;
    qeaf_pfx_place(p, 0, 0, 0, 0);
}
static inline void qeaf_pfx_clear(qeaf_pfx_canvas_t *p)
{
    for(size_t i = 0, n = (size_t)p->w * (size_t)p->h; i < n; i++) p->color[i] = p->light[i] = 0;
}

static inline double qeaf_pfx_to_x(const qeaf_pfx_canvas_t *p, double x, double y) { return p->tx + x * p->flip * p->cs - y * p->sn; }
static inline double qeaf_pfx_to_y(const qeaf_pfx_canvas_t *p, double x, double y) { return p->ty + x * p->flip * p->sn + y * p->cs; }
static inline int32_t qeaf_pfx_cell_x(const qeaf_pfx_canvas_t *p, double x, double y)
{
    return qeaf_pfx_floor(qeaf_pfx_to_x(p, qeaf_pfx_floor(x) + 0.5, qeaf_pfx_floor(y) + 0.5));
}
static inline int32_t qeaf_pfx_cell_y(const qeaf_pfx_canvas_t *p, double x, double y)
{
    return qeaf_pfx_floor(qeaf_pfx_to_y(p, qeaf_pfx_floor(x) + 0.5, qeaf_pfx_floor(y) + 0.5));
}

/* opaque pixel in screen space; alpha fades by 4x4 ordered dither */
static inline void qeaf_pfx_put(qeaf_pfx_canvas_t *p, int32_t sx, int32_t sy, uint32_t c, double a)
{
    static const uint8_t bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
    if(!c) return;
    a *= p->fade;
    if(a < 1 && a <= (bayer[((sy & 3) << 2) | (sx & 3)] + 0.5) / 16) return;
    int32_t x = sx - p->ox, y = sy - p->oy;
    if(x < 0 || y < 0 || x >= p->w || y >= p->h) return;
    p->color[(size_t)y * p->w + x] = c;
}
static inline void qeaf_pfx_add(qeaf_pfx_canvas_t *p, int32_t sx, int32_t sy, uint32_t c, double k)
{
    k *= p->fade * p->light_k;
    if(k <= 0.004) return;
    int32_t x = sx - p->ox, y = sy - p->oy;
    if(x < 0 || y < 0 || x >= p->w || y >= p->h) return;
    size_t i = (size_t)y * p->w + x;
    uint32_t d = p->light[i], v[3];
    for(int n = 0; n < 3; n++) v[n] = (uint32_t)qeaf_pfx_min(255, ((d >> (8 * n)) & 255u) + ((c >> (8 * n)) & 255u) * k);
    p->light[i] = qeaf_pfx_rgb(v[0], v[1], v[2]);
}
/* translucent color over what is there (smoke, mist) */
static inline void qeaf_pfx_blend(qeaf_pfx_canvas_t *p, double lx, double ly, uint32_t c, double a)
{
    a *= p->fade;
    if(!c || a <= 0.004) return;
    a = qeaf_pfx_min(a, 1);
    int32_t x = qeaf_pfx_cell_x(p, lx, ly) - p->ox, y = qeaf_pfx_cell_y(p, lx, ly) - p->oy;
    if(x < 0 || y < 0 || x >= p->w || y >= p->h) return;
    size_t i = (size_t)y * p->w + x;
    uint32_t d = p->color[i], v[3];
    double da = (d >> 24) / 255.0, oa = a + da * (1 - a), k = a / oa;
    for(int n = 0; n < 3; n++) v[n] = (uint32_t)(((c >> (8 * n)) & 255u) * k + ((d >> (8 * n)) & 255u) * (1 - k)) & 255u;
    p->color[i] = ((uint32_t)(oa * 255) << 24) | (v[2] << 16) | (v[1] << 8) | v[0];
}

static inline void qeaf_pfx_dot(qeaf_pfx_canvas_t *p, double x, double y, uint32_t c, double a)
{
    if(a > 0) qeaf_pfx_put(p, qeaf_pfx_cell_x(p, x, y), qeaf_pfx_cell_y(p, x, y), c, a);
}
static inline void qeaf_pfx_px(qeaf_pfx_canvas_t *p, double x, double y, uint32_t c) { qeaf_pfx_dot(p, x, y, c, 1); }
static inline void qeaf_pfx_light(qeaf_pfx_canvas_t *p, double x, double y, uint32_t c, double k)
{
    qeaf_pfx_add(p, qeaf_pfx_cell_x(p, x, y), qeaf_pfx_cell_y(p, x, y), c, k);
}

static inline void qeaf_pfx_line(qeaf_pfx_canvas_t *p, double x0, double y0, double x1, double y1, uint32_t c, double a)
{
    int32_t sx = qeaf_pfx_cell_x(p, x0, y0), sy = qeaf_pfx_cell_y(p, x0, y0);
    int32_t ex = qeaf_pfx_cell_x(p, x1, y1), ey = qeaf_pfx_cell_y(p, x1, y1);
    int32_t dx = ex > sx ? ex - sx : sx - ex, dy = ey > sy ? sy - ey : ey - sy;
    int32_t stepx = sx < ex ? 1 : -1, stepy = sy < ey ? 1 : -1, err = dx + dy;
    if(dx > 16384 || dy < -16384) return; /* runaway coordinates */
    for(;;) {
        qeaf_pfx_put(p, sx, sy, c, a);
        if(sx == ex && sy == ey) break;
        int32_t e2 = 2 * err;
        if(e2 >= dy) { err += dy; sx += stepx; }
        if(e2 <= dx) { err += dx; sy += stepy; }
    }
}

/* screen-pixel bounds of a local box, clipped to the canvas */
static inline void qeaf_pfx_bounds(const qeaf_pfx_canvas_t *p, double x0, double y0, double x1, double y1, int32_t out[4])
{
    double ax = 1e9, bx = -1e9, ay = 1e9, by = -1e9;
    for(int k = 0; k < 4; k++) {
        double x = k & 1 ? x1 : x0, y = k & 2 ? y1 : y0;
        double sx = qeaf_pfx_to_x(p, x, y), sy = qeaf_pfx_to_y(p, x, y);
        ax = qeaf_pfx_min(ax, sx); bx = qeaf_pfx_max(bx, sx);
        ay = qeaf_pfx_min(ay, sy); by = qeaf_pfx_max(by, sy);
    }
    out[0] = qeaf_pfx_floor(ax); out[1] = qeaf_pfx_ceil(bx);
    out[2] = qeaf_pfx_floor(ay); out[3] = qeaf_pfx_ceil(by);
    if(out[0] < p->ox) out[0] = p->ox;
    if(out[1] > p->ox + p->w - 1) out[1] = p->ox + p->w - 1;
    if(out[2] < p->oy) out[2] = p->oy;
    if(out[3] > p->oy + p->h - 1) out[3] = p->oy + p->h - 1;
}
/* local-space centre of screen pixel (sx, sy) */
static inline void qeaf_pfx_local(const qeaf_pfx_canvas_t *p, int32_t sx, int32_t sy, double *x, double *y)
{
    double dx = sx + 0.5 - p->tx, dy = sy + 0.5 - p->ty;
    *x = (dx * p->cs + dy * p->sn) * p->flip;
    *y = -dx * p->sn + dy * p->cs;
}
#define QEAF_PFX_EACH(p, x0, y0, x1, y1, lx, ly, sx, sy)                          \
    int32_t box_[4];                                                              \
    qeaf_pfx_bounds((p), (x0), (y0), (x1), (y1), box_);                           \
    for(int32_t sy = box_[2]; sy <= box_[3]; sy++)                                \
        for(int32_t sx = box_[0]; sx <= box_[1]; sx++)                            \
            for(double lx, ly, once_ = (qeaf_pfx_local((p), sx, sy, &lx, &ly), 1); \
                once_ != 0; once_ = 0)

static inline void qeaf_pfx_ellipse(qeaf_pfx_canvas_t *p, double cx, double cy, double rx, double ry, uint32_t c, double a)
{
    if(rx <= 0 || ry <= 0) return;
    QEAF_PFX_EACH(p, cx - rx, cy - ry, cx + rx, cy + ry, x, y, sx, sy) {
        double dx = (x - cx) / rx, dy = (y - cy) / ry;
        if(dx * dx + dy * dy <= 1) qeaf_pfx_put(p, sx, sy, c, a);
    }
}
static inline void qeaf_pfx_circle(qeaf_pfx_canvas_t *p, double cx, double cy, double r, uint32_t c, double a)
{
    if(r < 0.6) { qeaf_pfx_dot(p, cx, cy, c, a); return; }
    QEAF_PFX_EACH(p, cx - r, cy - r, cx + r, cy + r, x, y, sx, sy) {
        double dx = x - cx, dy = y - cy;
        if(dx * dx + dy * dy <= r * r) qeaf_pfx_put(p, sx, sy, c, a);
    }
}
/* ring from radius r - w to r */
static inline void qeaf_pfx_ring(qeaf_pfx_canvas_t *p, double cx, double cy, double r, double w, uint32_t c, double a)
{
    double r0 = qeaf_pfx_max(0, r - w);
    QEAF_PFX_EACH(p, cx - r, cy - r, cx + r, cy + r, x, y, sx, sy) {
        double dx = x - cx, dy = y - cy, d2 = dx * dx + dy * dy;
        if(d2 <= r * r && d2 >= r0 * r0) qeaf_pfx_put(p, sx, sy, c, a);
    }
}
/* band of a ring from angle a0 to a1: the slash/smear shape */
static inline void qeaf_pfx_arc(qeaf_pfx_canvas_t *p, double cx, double cy, double r, double w,
                                double a0, double a1, uint32_t c, double a)
{
    double span = a1 - a0;
    QEAF_PFX_EACH(p, cx - r, cy - r, cx + r, cy + r, x, y, sx, sy) {
        double dx = x - cx, dy = y - cy, d = qeaf_pfx_sqrt(dx * dx + dy * dy);
        if(d > r || d < r - w) continue;
        double ang = qeaf_pfx_atan2(dy, dx) - a0;
        ang -= qeaf_pfx_floor(ang / QEAF_PFX_TAU) * QEAF_PFX_TAU;
        if(ang <= span) qeaf_pfx_put(p, sx, sy, c, a);
    }
}
static inline void qeaf_pfx_rect(qeaf_pfx_canvas_t *p, double x, double y, double w, double h, uint32_t c, double a)
{
    if(p->sn == 0) {
        int32_t x0 = qeaf_pfx_round(x), y0 = qeaf_pfx_round(y), x1 = qeaf_pfx_round(x + w), y1 = qeaf_pfx_round(y + h);
        for(int32_t yy = y0; yy < y1; yy++)
            for(int32_t xx = x0; xx < x1; xx++) qeaf_pfx_dot(p, xx, yy, c, a);
        return;
    }
    QEAF_PFX_EACH(p, x, y, x + w, y + h, lx, ly, sx, sy) {
        if(lx >= x && ly >= y && lx < x + w && ly < y + h) qeaf_pfx_put(p, sx, sy, c, a);
    }
}

/* radial glow into the light buffer: k at the centre, 0 at radius r */
static inline void qeaf_pfx_glow(qeaf_pfx_canvas_t *p, double x, double y, double r, uint32_t c, double k)
{
    if(r < 1 || k <= 0.004) return;
    double cx = qeaf_pfx_to_x(p, x, y), cy = qeaf_pfx_to_y(p, x, y);
    QEAF_PFX_EACH(p, x - r * 1.5, y - r * 1.5, x + r * 1.5, y + r * 1.5, lx, ly, sx, sy) {
        (void)lx; (void)ly;
        double dx = (sx + 0.5 - cx) / r, dy = (sy + 0.5 - cy) / r, d = dx * dx + dy * dy;
        if(d >= 1) continue;
        double f = 1 - qeaf_pfx_sqrt(d);
        qeaf_pfx_add(p, sx, sy, c, f * f * k);
    }
}
/* glow hugging a circle of radius R (shockwave light), falling off over r */
static inline void qeaf_pfx_glow_ring(qeaf_pfx_canvas_t *p, double x, double y, double R, double r, uint32_t c, double k)
{
    if(r < 1 || k <= 0.004) return;
    double cx = qeaf_pfx_to_x(p, x, y), cy = qeaf_pfx_to_y(p, x, y), e = (R + r) * 1.5;
    QEAF_PFX_EACH(p, x - e, y - e, x + e, y + e, lx, ly, sx, sy) {
        (void)lx; (void)ly;
        double dx = sx + 0.5 - cx, dy = sy + 0.5 - cy;
        double d = qeaf_pfx_abs(qeaf_pfx_sqrt(dx * dx + dy * dy) - R) / r;
        if(d < 1) qeaf_pfx_add(p, sx, sy, c, (1 - d) * (1 - d) * k);
    }
}

/* string-art sprite: "key" lists the characters, pal[i] is the color of key[i] */
static inline void qeaf_pfx_sprite(qeaf_pfx_canvas_t *p, const char *rows, int w, int h,
                                   const char *key, const uint32_t *pal, double x, double y, int flip)
{
    for(int r = 0; r < h; r++)
        for(int q = 0; q < w; q++) {
            char ch = rows[r * w + q];
            for(int i = 0; key[i]; i++)
                if(key[i] == ch) { qeaf_pfx_px(p, x + (flip ? w - 1 - q : q), y + r, pal[i]); break; }
        }
}

/* ---- closed-form particles and lightning -------------------------------- */
/* position after t s from (x, y) at (vx, vy), gravity g, linear drag (1/s) */
static inline void qeaf_pfx_fly(double x, double y, double vx, double vy, double t,
                                double g, double drag, double *ox, double *oy)
{
    if(drag <= 0) {
        *ox = x + vx * t;
        *oy = y + vy * t + 0.5 * g * t * t;
        return;
    }
    /* e^-u by range reduction and series */
    double u = qeaf_pfx_min(drag * t, 40);
    int n = qeaf_pfx_ceil(u);
    double z = n > 0 ? -u / n : 0, e = 1 + z * (1 + z / 2 * (1 + z / 3 * (1 + z / 4 * (1 + z / 5 * (1 + z / 6 * (1 + z / 7 * (1 + z / 8)))))));
    double ex = 1;
    while(n-- > 0) ex *= e;
    double f = (1 - ex) / drag, vt = g / drag;
    *ox = x + vx * f;
    *oy = y + vt * t + (vy - vt) * f;
}

/* jagged path by midpoint displacement; pts needs (1 << depth) + 1 pairs,
 * depth 0..8. Returns the point count. */
static inline int qeaf_pfx_bolt(qeaf_pfx_rng_t *r, double x0, double y0, double x1, double y1,
                                double jag, int depth, double (*pts)[2])
{
    if(depth < 0) depth = 0;
    if(depth > 8) depth = 8;
    int n = 1 << depth;
    pts[0][0] = x0; pts[0][1] = y0;
    pts[n][0] = x1; pts[n][1] = y1;
    for(int step = n; step > 1; step /= 2)
        for(int i = 0; i + step <= n; i += step) {
            double ax = pts[i][0], ay = pts[i][1];
            double dx = pts[i + step][0] - ax, dy = pts[i + step][1] - ay;
            /* off * (-dy, dx) / L collapses, so no length is needed */
            double off = (qeaf_pfx_next(r) * 2 - 1) * jag;
            pts[i + step / 2][0] = ax + dx / 2 - dy * off;
            pts[i + step / 2][1] = ay + dy / 2 + dx * off;
        }
    return n + 1;
}

/* ---- output -------------------------------------------------------------- */
/* Composite color (alpha) then light (additive) onto an RGB565 buffer. (x, y)
 * is where the canvas top-left lands; scale is an integer pixel zoom. */
static inline void qeaf_pfx_composite(const qeaf_pfx_canvas_t *p, uint16_t *dst,
                                      int32_t dw, int32_t dh, int32_t x, int32_t y, int32_t scale)
{
    if(!dst || scale < 1) return;
    for(int32_t cy = 0; cy < p->h; cy++)
        for(int32_t cx = 0; cx < p->w; cx++) {
            size_t i = (size_t)cy * p->w + cx;
            uint32_t c = p->color[i], l = p->light[i] & 0xffffffu, a = c >> 24;
            if(!a && !l) continue;
            uint16_t c565 = (uint16_t)(((c & 0xf8u) << 8) | ((c >> 5) & 0x7e0u) | ((c >> 19) & 31u));
            uint16_t l565 = (uint16_t)(((l & 0xf8u) << 8) | ((l >> 5) & 0x7e0u) | ((l >> 19) & 31u));
            for(int32_t j = 0; j < scale; j++)
                for(int32_t k = 0; k < scale; k++) {
                    int32_t px = x + cx * scale + k, py = y + cy * scale + j;
                    if(px < 0 || py < 0 || px >= dw || py >= dh) continue;
                    uint16_t *o = dst + (size_t)py * dw + px;
                    if(a == 255u) *o = c565;
                    else if(a) *o = qeaf_pfx_mix565(*o, c565, a);
                    if(l565) *o = qeaf_pfx_add565(*o, l565);
                }
        }
}

#endif /* VQEAF_QEAF_PIXELFX_H */
