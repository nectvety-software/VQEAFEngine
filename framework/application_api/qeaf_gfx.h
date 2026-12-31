/* qeaf_gfx.h — freestanding 2D/3D graphics runtime for QEAF .qen modules.
 *
 * A header-only C port of the core algorithms unified in crates/vqg3d:
 *   three.js / PlayCanvas : scene graph, TRS, camera, Mesh/Material
 *   Babylon.js            : PBR-lite shading + keyframe transforms
 *   LittleJS              : immediate 2D rect/line/circle/keyed sprite/particles
 *   q1k3                  : perspective-correct software triangle rasterizer + 1/w z-buffer
 *   WaveFunctionCollapse  : bounded on-device tiled constraint solver (<= 8 tiles)
 *
 * No libc, no heap, no GPU. The app supplies static RGB565 and 1/w z buffers;
 * qeaf_gfx_present() pushes the finished frame through blit_pixels().
 * 0xF81F (magenta) is the transparent key for keyed sprite blits.
 */
#ifndef QEAF_GFX_H
#define QEAF_GFX_H

#include <stdint.h>
#include <stddef.h>
#include "qeaf_api.h"

#define QEAF_GFX_KEY 0xF81Fu

typedef struct { float x, y, z; } qeaf_gfx_vec3;
typedef struct { float x, y, z, w; } qeaf_gfx_vec4;
typedef struct { float m[16]; } qeaf_gfx_mat4; /* column-major */
typedef struct { float x, y, z, w; } qeaf_gfx_quat;

static inline qeaf_gfx_vec3 qeaf_gfx_v3(float x, float y, float z) {
    qeaf_gfx_vec3 v = { x, y, z }; return v;
}
static inline qeaf_gfx_vec3 qeaf_gfx_add(qeaf_gfx_vec3 a, qeaf_gfx_vec3 b) {
    return qeaf_gfx_v3(a.x + b.x, a.y + b.y, a.z + b.z);
}
static inline qeaf_gfx_vec3 qeaf_gfx_sub(qeaf_gfx_vec3 a, qeaf_gfx_vec3 b) {
    return qeaf_gfx_v3(a.x - b.x, a.y - b.y, a.z - b.z);
}
static inline qeaf_gfx_vec3 qeaf_gfx_scale(qeaf_gfx_vec3 a, float s) {
    return qeaf_gfx_v3(a.x * s, a.y * s, a.z * s);
}
static inline float qeaf_gfx_dot(qeaf_gfx_vec3 a, qeaf_gfx_vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline qeaf_gfx_vec3 qeaf_gfx_cross(qeaf_gfx_vec3 a, qeaf_gfx_vec3 b) {
    return qeaf_gfx_v3(a.y * b.z - a.z * b.y,
                       a.z * b.x - a.x * b.z,
                       a.x * b.y - a.y * b.x);
}
/* Hardware sqrt on ARM64/x86_64; kept as a named helper so a future freestanding
 * toolchain with no sqrt can substitute an integer routine in one place. */
static inline float qeaf_gfx_sqrt_approx(float x) {
    return __builtin_sqrtf(x);
}
static inline qeaf_gfx_vec3 qeaf_gfx_norm(qeaf_gfx_vec3 a) {
    float l = qeaf_gfx_dot(a, a);
    if (l < 1e-8f) return qeaf_gfx_v3(0.f, 1.f, 0.f);
    float inv = 1.0f / qeaf_gfx_sqrt_approx(l);
    return qeaf_gfx_scale(a, inv);
}

static inline qeaf_gfx_mat4 qeaf_gfx_identity(void) {
    qeaf_gfx_mat4 m = {{ 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 }};
    return m;
}
static inline qeaf_gfx_mat4 qeaf_gfx_mul(qeaf_gfx_mat4 a, qeaf_gfx_mat4 b) {
    qeaf_gfx_mat4 o = {{0}};
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            float s = 0.f;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + r] * b.m[c * 4 + k];
            o.m[c * 4 + r] = s;
        }
    return o;
}
static inline qeaf_gfx_vec4 qeaf_gfx_xform(qeaf_gfx_mat4 m, qeaf_gfx_vec4 v) {
    qeaf_gfx_vec4 o;
    o.x = m.m[0]*v.x + m.m[4]*v.y + m.m[8]*v.z + m.m[12]*v.w;
    o.y = m.m[1]*v.x + m.m[5]*v.y + m.m[9]*v.z + m.m[13]*v.w;
    o.z = m.m[2]*v.x + m.m[6]*v.y + m.m[10]*v.z + m.m[14]*v.w;
    o.w = m.m[3]*v.x + m.m[7]*v.y + m.m[11]*v.z + m.m[15]*v.w;
    return o;
}
static inline qeaf_gfx_mat4 qeaf_gfx_trs(qeaf_gfx_vec3 pos, qeaf_gfx_quat q, qeaf_gfx_vec3 sc) {
    qeaf_gfx_mat4 m = qeaf_gfx_identity();
    float x = q.x, y = q.y, z = q.z, w = q.w;
    float x2 = x + x, y2 = y + y, z2 = z + z;
    float xx = x*x2, xy = x*y2, xz = x*z2, yy = y*y2, yz = y*z2, zz = z*z2;
    float wx = w*x2, wy = w*y2, wz = w*z2;
    m.m[0] = (1.f - (yy + zz)) * sc.x; m.m[1] = (xy + wz) * sc.x; m.m[2] = (xz - wy) * sc.x;
    m.m[4] = (xy - wz) * sc.y; m.m[5] = (1.f - (xx + zz)) * sc.y; m.m[6] = (yz + wx) * sc.y;
    m.m[8] = (xz + wy) * sc.z; m.m[9] = (yz - wx) * sc.z; m.m[10] = (1.f - (xx + yy)) * sc.z;
    m.m[12] = pos.x; m.m[13] = pos.y; m.m[14] = pos.z;
    return m;
}
static inline qeaf_gfx_mat4 qeaf_gfx_perspective(float fov_y, float aspect, float near_z, float far_z) {
    qeaf_gfx_mat4 m = {{0}};
    float f = 1.0f / __builtin_tanf(fov_y * 0.5f);
    float nf = 1.0f / (near_z - far_z);
    m.m[0] = f / aspect; m.m[5] = f;
    m.m[10] = (far_z + near_z) * nf; m.m[11] = -1.f;
    m.m[14] = 2.f * far_z * near_z * nf;
    return m;
}
static inline qeaf_gfx_mat4 qeaf_gfx_look_at(qeaf_gfx_vec3 eye, qeaf_gfx_vec3 target, qeaf_gfx_vec3 up) {
    qeaf_gfx_vec3 z = qeaf_gfx_norm(qeaf_gfx_sub(eye, target));
    qeaf_gfx_vec3 x = qeaf_gfx_norm(qeaf_gfx_cross(up, z));
    qeaf_gfx_vec3 y = qeaf_gfx_cross(z, x);
    qeaf_gfx_mat4 m = qeaf_gfx_identity();
    m.m[0] = x.x; m.m[1] = y.x; m.m[2] = z.x;
    m.m[4] = x.y; m.m[5] = y.y; m.m[6] = z.y;
    m.m[8] = x.z; m.m[9] = y.z; m.m[10] = z.z;
    m.m[12] = -qeaf_gfx_dot(x, eye);
    m.m[13] = -qeaf_gfx_dot(y, eye);
    m.m[14] = -qeaf_gfx_dot(z, eye);
    return m;
}

/* ---- framebuffer and q1k3-style rasterizer ------------------------------ */
typedef struct {
    uint16_t *rgb;   /* static uint16_t[w*h] RGB565 */
    float *inv_w;    /* static float[w*h] z-buffer, larger = closer */
    int32_t w, h;
    qeaf_gfx_vec3 light_dir; /* direction light travels along -dir */
    uint16_t fog_color;
    float fog_start, fog_end;
} qeaf_gfx_fb_t;

typedef struct {
    qeaf_gfx_vec4 clip;
    qeaf_gfx_vec3 normal;
    float u, v;
} qeaf_gfx_clipv_t;

typedef struct {
    const uint16_t *tex; /* RGB565 texture, w*h, or NULL for flat */
    int32_t tex_w, tex_h;
    uint16_t base;       /* flat base RGB565 */
    float roughness, metallic, emissive;
    int double_sided;
} qeaf_gfx_material_t;

static inline void qeaf_gfx_clear(qeaf_gfx_fb_t *fb, uint16_t sky_top, uint16_t sky_bottom) {
    for (int32_t y = 0; y < fb->h; y++) {
        float t = (float)y / (fb->h > 1 ? fb->h - 1 : 1);
        int r0 = (sky_top >> 11) & 31, g0 = (sky_top >> 5) & 63, b0 = sky_top & 31;
        int r1 = (sky_bottom >> 11) & 31, g1 = (sky_bottom >> 5) & 63, b1 = sky_bottom & 31;
        int r = (int)(r0 + (r1 - r0) * t), g = (int)(g0 + (g1 - g0) * t), b = (int)(b0 + (b1 - b0) * t);
        uint16_t c = (uint16_t)((r << 11) | (g << 5) | b);
        for (int32_t x = 0; x < fb->w; x++) {
            fb->rgb[y * fb->w + x] = c;
            fb->inv_w[y * fb->w + x] = 0.f;
        }
    }
}

static inline uint16_t qeaf_gfx_sample(const qeaf_gfx_material_t *m, float u, float v) {
    if (!m->tex || m->tex_w <= 0 || m->tex_h <= 0) return m->base;
    u -= __builtin_floorf(u); v -= __builtin_floorf(v);
    int x = (int)(u * m->tex_w) % m->tex_w;
    int y = (int)(v * m->tex_h) % m->tex_h;
    return m->tex[y * m->tex_w + x];
}

static inline uint16_t qeaf_gfx_shade(const qeaf_gfx_fb_t *fb, const qeaf_gfx_material_t *m,
                                      qeaf_gfx_vec3 n, float w, float u, float v) {
    uint16_t tex = qeaf_gfx_sample(m, u, v);
    float nr = ((tex >> 11) & 31) / 31.f, ng = ((tex >> 5) & 63) / 63.f, nb = (tex & 31) / 31.f;
    qeaf_gfx_vec3 L = qeaf_gfx_scale(fb->light_dir, -1.f);
    float diff = qeaf_gfx_dot(qeaf_gfx_norm(n), L);
    if (diff < 0.f) diff = 0.f;
    float amb = 0.32f;
    float spec_pow = 4.f + (1.f - m->roughness) * 48.f;
    float spec = __builtin_powf(qeaf_gfx_dot(qeaf_gfx_norm(n), L), spec_pow) * (0.25f + m->metallic * 0.75f);
    float fog = (w - fb->fog_start) / (fb->fog_end - fb->fog_start > 0.001f ? fb->fog_end - fb->fog_start : 1.f);
    if (fog < 0.f) fog = 0.f; if (fog > 0.85f) fog = 0.85f;
    float fr = ((fb->fog_color >> 11) & 31) / 31.f;
    float fg = ((fb->fog_color >> 5) & 63) / 63.f;
    float fb_ = (fb->fog_color & 31) / 31.f;
    float r = nr * (amb + diff + spec) + m->emissive;
    float g = ng * (amb + diff + spec) + m->emissive;
    float b = nb * (amb + diff + spec) + m->emissive;
    r = r * (1.f - fog) + fr * fog;
    g = g * (1.f - fog) + fg * fog;
    b = b * (1.f - fog) + fb_ * fog;
    int ri = (int)(r * 31.f), gi = (int)(g * 63.f), bi = (int)(b * 31.f);
    if (ri < 0) ri = 0; if (ri > 31) ri = 31;
    if (gi < 0) gi = 0; if (gi > 63) gi = 63;
    if (bi < 0) bi = 0; if (bi > 31) bi = 31;
    uint16_t c = (uint16_t)((ri << 11) | (gi << 5) | bi);
    return c == 0 ? 1 : c;
}

/* Perspective-correct triangle rasterization with 1/w z-buffer.
 * Near-plane rejected per triangle (caller may clip coarse geometry before). */
static inline void qeaf_gfx_draw_triangle(qeaf_gfx_fb_t *fb, const qeaf_gfx_clipv_t tri[3],
                                          const qeaf_gfx_material_t *m, float near_z) {
    float iw[3], sx[3], sy[3];
    for (int i = 0; i < 3; i++) {
        if (tri[i].clip.w <= near_z) return;
        iw[i] = 1.f / tri[i].clip.w;
        sx[i] = (tri[i].clip.x * iw[i] + 1.f) * 0.5f * fb->w;
        sy[i] = (1.f - (tri[i].clip.y * iw[i] + 1.f) * 0.5f) * fb->h;
    }
    float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]);
    if (area > -1e-5f && !m->double_sided) return;
    if (__builtin_fabsf(area) < 1e-5f) return;
    float aabs = __builtin_fabsf(area);
    int x0 = (int)(sx[0] < sx[1] ? (sx[0] < sx[2] ? sx[0] : sx[2]) : (sx[1] < sx[2] ? sx[1] : sx[2]));
    int x1 = (int)(sx[0] > sx[1] ? (sx[0] > sx[2] ? sx[0] : sx[2]) : (sx[1] > sx[2] ? sx[1] : sx[2]));
    int y0 = (int)(sy[0] < sy[1] ? (sy[0] < sy[2] ? sy[0] : sy[2]) : (sy[1] < sy[2] ? sy[1] : sy[2]));
    int y1 = (int)(sy[0] > sy[1] ? (sy[0] > sy[2] ? sy[0] : sy[2]) : (sy[1] > sy[2] ? sy[1] : sy[2]));
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0;
    if (x1 >= fb->w) x1 = fb->w - 1; if (y1 >= fb->h) y1 = fb->h - 1;
    float sign = area < 0.f ? -1.f : 1.f;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = sign * ((sx[1] - sx[0]) * (py - sy[0]) - (sy[1] - sy[0]) * (px - sx[0]));
            float w1 = sign * ((sx[2] - sx[1]) * (py - sy[1]) - (sy[2] - sy[1]) * (px - sx[1]));
            float w2 = sign * ((sx[0] - sx[2]) * (py - sy[2]) - (sy[0] - sy[2]) * (px - sx[2]));
            if (w0 < 0.f || w1 < 0.f || w2 < 0.f) continue;
            float b0 = w1 / aabs, b1 = w2 / aabs, b2 = w0 / aabs;
            float iz = b0 * iw[0] + b1 * iw[1] + b2 * iw[2];
            int idx = y * fb->w + x;
            if (iz <= fb->inv_w[idx]) continue;
            float k0 = b0 * iw[0] / iz, k1 = b1 * iw[1] / iz, k2 = b2 * iw[2] / iz;
            qeaf_gfx_vec3 n = qeaf_gfx_add(qeaf_gfx_add(qeaf_gfx_scale(tri[0].normal, k0),
                                                         qeaf_gfx_scale(tri[1].normal, k1)),
                                           qeaf_gfx_scale(tri[2].normal, k2));
            float u = tri[0].u * k0 + tri[1].u * k1 + tri[2].u * k2;
            float v = tri[0].v * k0 + tri[1].v * k1 + tri[2].v * k2;
            fb->inv_w[idx] = iz;
            fb->rgb[idx] = qeaf_gfx_shade(fb, m, n, 1.f / iz, u, v);
        }
    }
}

typedef struct { qeaf_gfx_vec3 pos, normal; float u, v; } qeaf_gfx_vertex_t;

/* Draw an indexed mesh in world space using view_proj = perspective * look_at. */
static inline void qeaf_gfx_draw_mesh(qeaf_gfx_fb_t *fb, qeaf_gfx_mat4 world, qeaf_gfx_mat4 vp,
                                      const qeaf_gfx_vertex_t *verts, const uint16_t *indices,
                                      int32_t index_count, const qeaf_gfx_material_t *mat, float near_z) {
    for (int32_t i = 0; i + 2 < index_count; i += 3) {
        qeaf_gfx_clipv_t tri[3];
        for (int k = 0; k < 3; k++) {
            const qeaf_gfx_vertex_t *v = &verts[indices[i + k]];
            qeaf_gfx_vec4 wp = qeaf_gfx_xform(world, (qeaf_gfx_vec4){ v->pos.x, v->pos.y, v->pos.z, 1.f });
            tri[k].clip = qeaf_gfx_xform(vp, wp);
            tri[k].normal = qeaf_gfx_norm(qeaf_gfx_v3(
                world.m[0]*v->normal.x + world.m[4]*v->normal.y + world.m[8]*v->normal.z,
                world.m[1]*v->normal.x + world.m[5]*v->normal.y + world.m[9]*v->normal.z,
                world.m[2]*v->normal.x + world.m[6]*v->normal.y + world.m[10]*v->normal.z));
            tri[k].u = v->u; tri[k].v = v->v;
        }
        qeaf_gfx_draw_triangle(fb, tri, mat, near_z);
    }
}

/* Present the finished RGB565 frame through blit_pixels (v6 table). */
static inline void qeaf_gfx_present(const qeaf_app_api_v6 *api, const qeaf_gfx_fb_t *fb,
                                    int32_t dst_x, int32_t dst_y) {
    if (!api || !api->blit_pixels) return;
    for (int32_t y = 0; y < fb->h; y++)
        (void)api->blit_pixels(dst_x, dst_y + y, fb->w, 1, fb->w, fb->rgb + y * fb->w);
}

/* ---- LittleJS-inspired immediate 2D ------------------------------------ */
static inline void qeaf_gfx_pixel(qeaf_gfx_fb_t *fb, int32_t x, int32_t y, uint16_t c) {
    if (x < 0 || y < 0 || x >= fb->w || y >= fb->h) return;
    fb->rgb[y * fb->w + x] = c;
}
static inline void qeaf_gfx_rect(qeaf_gfx_fb_t *fb, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
    for (int32_t yy = y; yy < y + h; yy++)
        for (int32_t xx = x; xx < x + w; xx++) qeaf_gfx_pixel(fb, xx, yy, c);
}
static inline void qeaf_gfx_line(qeaf_gfx_fb_t *fb, int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) {
    int32_t x = x0, y = y0;
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int32_t dy = y1 > y0 ? -(y1 - y0) : (y0 - y1);
    int32_t sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        qeaf_gfx_pixel(fb, x, y, c);
        if (x == x1 && y == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x += sx; }
        if (e2 <= dx) { err += dx; y += sy; }
    }
}
static inline void qeaf_gfx_circle(qeaf_gfx_fb_t *fb, int32_t cx, int32_t cy, int32_t r, uint16_t c) {
    for (int32_t y = cy - r; y <= cy + r; y++)
        for (int32_t x = cx - r; x <= cx + r; x++) {
            float dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= r * r) qeaf_gfx_pixel(fb, x, y, c);
        }
}
/* Keyed sprite blit (skips 0xF81F), like vqg-forge RGB565 atlases. */
static inline void qeaf_gfx_sprite(qeaf_gfx_fb_t *fb, const uint16_t *atlas,
                                   int32_t sheet_w, int32_t fw, int32_t fh, int32_t cols,
                                   int32_t frame, int32_t x, int32_t y) {
    if (!atlas || cols <= 0 || fw <= 0 || fh <= 0) return;
    int32_t ox = (frame % cols) * fw, oy = (frame / cols) * fh;
    for (int32_t r = 0; r < fh; r++) {
        for (int32_t c = 0; c < fw; c++) {
            uint16_t px = atlas[(oy + r) * sheet_w + ox + c];
            if (px != QEAF_GFX_KEY) qeaf_gfx_pixel(fb, x + c, y + r, px);
        }
    }
}

/* ---- WaveFunctionCollapse (<= 8 tile types, periodic, deterministic) --- */
typedef struct {
    uint8_t cols, rows, tiles;
    uint8_t rules[8][4]; /* bitmask of allowed neighbour tile ids per direction */
    uint32_t state;      /* xorshift seed state */
    uint8_t domain[64];  /* <= 8x8 grid */
} qeaf_gfx_wfc_t;

static inline uint32_t qeaf_gfx_wfc_rand(qeaf_gfx_wfc_t *w) {
    w->state ^= w->state << 13; w->state ^= w->state >> 17; w->state ^= w->state << 5;
    return w->state;
}
static inline int qeaf_gfx_wfc_pop(uint8_t x) {
    int n = 0; while (x) { x &= (uint8_t)(x - 1); n++; } return n;
}
/* Returns 0 on success, -1 on contradiction. Output `out` has cols*rows bytes. */
static inline int qeaf_gfx_wfc_solve(qeaf_gfx_wfc_t *w, uint8_t *out) {
    if (w->cols == 0 || w->rows == 0 || w->cols * w->rows > 64 || w->tiles == 0 || w->tiles > 8) return -1;
    int n = w->cols * w->rows;
    uint8_t all = (uint8_t)((1u << w->tiles) - 1u);
    for (int i = 0; i < n; i++) w->domain[i] = all;
    for (int iter = 0; iter < n * 8; iter++) {
        int best = -1, be = 99;
        for (int i = 0; i < n; i++) {
            int c = qeaf_gfx_wfc_pop(w->domain[i]);
            if (c <= 1) continue;
            int e = c * 2 + (int)(qeaf_gfx_wfc_rand(w) % 3u);
            if (e < be) { be = e; best = i; }
        }
        if (best < 0) break;
        uint8_t bits = w->domain[best];
        int count = qeaf_gfx_wfc_pop(bits);
        int pick = (int)(qeaf_gfx_wfc_rand(w) % (uint32_t)count);
        uint8_t chosen = 0;
        for (int t = 0; t < w->tiles; t++) {
            if (bits & (1u << t)) { if (pick == 0) { chosen = (uint8_t)(1u << t); break; } pick--; }
        }
        w->domain[best] = chosen;
        for (int pass = 0; pass < n; pass++) {
            int changed = 0;
            for (int i = 0; i < n; i++) {
                uint8_t d = w->domain[i];
                for (int t = 0; t < w->tiles; t++) {
                    if (!(d & (1u << t))) continue;
                    int cx = i % w->cols, cy = i / w->cols;
                    for (int dir = 0; dir < 4; dir++) {
                        int dx = dir == 1 ? 1 : dir == 3 ? -1 : 0;
                        int dy = dir == 2 ? 1 : dir == 0 ? -1 : 0;
                        int nx = (cx + dx + w->cols) % w->cols;
                        int ny = (cy + dy + w->rows) % w->rows;
                        int ni = ny * w->cols + nx;
                        uint8_t next = (uint8_t)(w->domain[ni] & w->rules[t][dir]);
                        if (!next) return -1;
                        if (next != w->domain[ni]) { w->domain[ni] = next; changed = 1; }
                    }
                }
            }
            if (!changed) break;
        }
    }
    for (int i = 0; i < n; i++) {
        uint8_t d = w->domain[i];
        if (!d || (d & (uint8_t)(d - 1))) return -1;
        for (int t = 0; t < w->tiles; t++) if (d & (1u << t)) { out[i] = (uint8_t)t; break; }
    }
    return 0;
}

#endif /* QEAF_GFX_H */
