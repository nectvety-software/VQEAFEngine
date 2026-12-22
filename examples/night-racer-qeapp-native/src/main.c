/* Night Racer - 3D night city racing game on qeaf_game3d.h (ABI v8).
 *
 * One QEAPP, landscape 1560x720:
 *   - an internal 780x360 RGB565 + Q16.16 depth view, presented 2x full width;
 *   - a closed street circuit with a road, kerbs, dashes, towers with lit
 *     windows and street lamps;
 *   - three rival cars following the centreline, overtakable;
 *   - arcade car physics (throttle, brake, steering, off-track slowdown);
 *   - HUD: speedometer, lap time, best lap, lap number and position;
 *   - touch controls for steer left/right, throttle and brake, plus reset.
 *
 * Freestanding C: every buffer is .bss, no libc beyond src/libc.c. Text uses
 * qeaf_fonts.h (Inter) and the buttons use qeaf_visual_feedback.h.
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"
#include "qeaf_native_abi.h"
#include "qeaf_fonts.h"
#include "qeaf_visual_feedback.h"
#include "qeaf_fps.h"

#define CANVAS_W 1560
#define CANVAS_H 720

#define VIEW_W 520
#define VIEW_H 240
#define SCALE 3

#define TRACK_POINTS 48
#define MAX_STATIC_VERTS 8192
#define MAX_STATIC_TRIS 12288

#define ROAD_HALF QEAF_G_FX(7)
#define TRACK_RX QEAF_G_FX(55)
#define TRACK_RZ QEAF_G_FX(38)
#define MAX_SPEED QEAF_G_FX(48)

#define COL_SKY_TOP 0x1082u
#define COL_SKY_BOTTOM 0x3908u
#define COL_ASPHALT 0x28A6u
#define COL_KERB 0x5B2Cu
#define COL_BUILDING 0x20E9u
#define COL_WINDOW 0xFE60u
#define COL_PANEL 0x0861u
#define COL_INK 0x0861u
#define COL_TEXT 0xFFFFu
#define COL_SOFT 0x8410u
#define COL_ACCENT 0xFD20u
#define COL_GREEN 0x4D6Au
#define COL_RED 0xF800u
#define COL_BLUE 0x0A7Eu

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;

static uint16_t g_color[VIEW_W * VIEW_H];
static qeaf_g_fix g_depth[VIEW_W * VIEW_H];
static uint16_t g_row[VIEW_W * SCALE * SCALE];

static qeaf_g3_vertex_t g_static_verts[MAX_STATIC_VERTS];
static qeaf_g3_tri_t g_static_tris[MAX_STATIC_TRIS];
static int32_t g_static_vert_count;
static int32_t g_static_tri_count;
static qeaf_g3_mesh_t g_static_mesh;
static qeaf_g3_renderer_t g_renderer;

static qeaf_g_fix g_track_x[TRACK_POINTS];
static qeaf_g_fix g_track_z[TRACK_POINTS];
static qeaf_g_fix g_track_nx[TRACK_POINTS];
static qeaf_g_fix g_track_nz[TRACK_POINTS];

static qeaf_g_fix g_lamp_x[24];
static qeaf_g_fix g_lamp_z[24];
static int32_t g_lamp_count;

static qeaf_g_fix g_px, g_pz;
static int32_t g_yaw;
static qeaf_g_fix g_speed;
static int32_t g_steer;
static int32_t g_throttle;

static uint32_t g_now;
static uint32_t g_lap_start;
static uint32_t g_lap_time;
static uint32_t g_last_lap;
static uint32_t g_best_lap;
static int32_t g_lap;
static int32_t g_last_index;
static int32_t g_position;
static int32_t g_render_ms;
static int32_t g_frames;
static qeaf_fps_t g_fps;

typedef struct {
    qeaf_g_fix progress;   /* track points, Q16.16 0..TRACK_POINTS */
    qeaf_g_fix speed;      /* points per second */
    qeaf_g_fix lane;       /* offset from the centreline */
    uint32_t laps;
    uint16_t color;
} opponent_t;

static opponent_t g_opponents[3];

static uint16_t g_glow[16 * 16];
static uint16_t g_star[16 * 16];
static qeaf_g3_billboard_t g_billboards[48];
static int32_t g_billboard_count;

#define CTRL_LEFT 1
#define CTRL_RIGHT 2
#define CTRL_ACCEL 4
#define CTRL_BRAKE 8
static int32_t g_controls;
static qeaf_vf_touch_t g_touch;

#define JOY_CX 200
#define JOY_CY 600
#define JOY_R 120
#define JOY_KNOB 52
static int32_t g_joy_active;
static int32_t g_joy_pointer = -1;
static int32_t g_joy_x;
static int32_t g_joy_y;

/* ---- text helpers ------------------------------------------------------ */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    unsigned int u;
    if(v < 0) {
        *p++ = '-';
        u = (unsigned int)(-(v + 1)) + 1u;
    } else {
        u = (unsigned int)v;
    }
    if(u == 0u) {
        *p++ = '0';
        return p;
    }
    while(u > 0u && n < 12) {
        digits[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static int text_w(const char *s, uint32_t size, uint32_t weight)
{
    qeaf_fonts_style_t style = qeaf_fonts_style(
        QEAF_FONTS_FAMILY_INTER, weight != 0u ? QEAF_FONTS_SEMIBOLD
                                             : QEAF_FONTS_REGULAR,
        (int32_t)size, COL_TEXT, COL_PANEL);
    if(s == NULL) return 0;
    return qeaf_fonts_measure(&style, s);
}

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg, uint32_t weight)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        QEAF_FONTS_FAMILY_INTER, weight != 0u ? QEAF_FONTS_SEMIBOLD
                                             : QEAF_FONTS_REGULAR,
        (int32_t)size, fg, bg);
    style.fallback = QEAF_FONTS_FALLBACK_FAMILY;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_center(int cx, int y, const char *s, uint32_t size,
                        uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(cx - text_w(s, size, weight) / 2, y, s, size, fg, bg, weight);
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void rect(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g_api == NULL) return;
    (void)g_api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void log_text(const char *text)
{
    if(g_api != NULL) g_api->log_utf8(text);
}

/* ---- track ------------------------------------------------------------- */
static void track_init(void)
{
    for(int i = 0; i < TRACK_POINTS; i++) {
        int32_t turn = i * QEAF_G3_TURN / TRACK_POINTS;
        g_track_x[i] = qeaf_g_fx_mul(qeaf_g3_cos(turn), TRACK_RX);
        g_track_z[i] = qeaf_g_fx_mul(qeaf_g3_sin(turn), TRACK_RZ);
    }
    for(int i = 0; i < TRACK_POINTS; i++) {
        qeaf_g_fix len = qeaf_g3_vec_length(
            qeaf_g3_vec(g_track_x[i], 0, g_track_z[i]));
        if(len <= 0) len = QEAF_G_FX(1);
        g_track_nx[i] = qeaf_g_fx_div(g_track_x[i], len);
        g_track_nz[i] = qeaf_g_fx_div(g_track_z[i], len);
    }
}

static int32_t track_nearest(qeaf_g_fix x, qeaf_g_fix z, qeaf_g_fix *out_dist)
{
    int32_t best = 0;
    int64_t best_distance = -1;
    for(int i = 0; i < TRACK_POINTS; i++) {
        int64_t dx = (int64_t)x - g_track_x[i];
        int64_t dz = (int64_t)z - g_track_z[i];
        int64_t distance = dx * dx + dz * dz;
        if(best_distance < 0 || distance < best_distance) {
            best_distance = distance;
            best = i;
        }
    }
    if(out_dist != NULL)
        *out_dist = qeaf_g3_fx_sqrt((qeaf_g_fix)(best_distance >> QEAF_G_FX_SHIFT));
    return best;
}

/* Interpolated centreline sample at a fractional track point. */
static void track_sample(qeaf_g_fix progress, qeaf_g_fix *x, qeaf_g_fix *z,
                         qeaf_g_fix *nx, qeaf_g_fix *nz)
{
    int32_t i = (int32_t)(progress >> QEAF_G_FX_SHIFT);
    uint32_t frac = (uint32_t)progress & 0xFFFFu;
    i %= TRACK_POINTS;
    if(i < 0) i += TRACK_POINTS;
    int32_t j = (i + 1) % TRACK_POINTS;
    if(x != NULL) *x = g_track_x[i] + (qeaf_g_fix)(((int64_t)(g_track_x[j] - g_track_x[i]) * frac) >> 16);
    if(z != NULL) *z = g_track_z[i] + (qeaf_g_fix)(((int64_t)(g_track_z[j] - g_track_z[i]) * frac) >> 16);
    if(nx != NULL) *nx = g_track_nx[i];
    if(nz != NULL) *nz = g_track_nz[i];
}

/* ---- static mesh ------------------------------------------------------- */
static void mesh_reset(void)
{
    g_static_vert_count = 0;
    g_static_tri_count = 0;
    g_static_mesh.vertices = g_static_verts;
    g_static_mesh.triangles = g_static_tris;
    g_static_mesh.vertex_count = 0;
    g_static_mesh.triangle_count = 0;
}

static void mesh_commit(void)
{
    g_static_mesh.vertex_count = g_static_vert_count;
    g_static_mesh.triangle_count = g_static_tri_count;
}

static void mesh_quad(qeaf_g3_vec3 a, qeaf_g3_vec3 b, qeaf_g3_vec3 c,
                      qeaf_g3_vec3 d, uint16_t color)
{
    if(g_static_vert_count + 4 > MAX_STATIC_VERTS ||
       g_static_tri_count + 2 > MAX_STATIC_TRIS) return;
    int32_t base = g_static_vert_count;
    g_static_verts[g_static_vert_count++] = (qeaf_g3_vertex_t){ a, color };
    g_static_verts[g_static_vert_count++] = (qeaf_g3_vertex_t){ b, color };
    g_static_verts[g_static_vert_count++] = (qeaf_g3_vertex_t){ c, color };
    g_static_verts[g_static_vert_count++] = (qeaf_g3_vertex_t){ d, color };
    g_static_tris[g_static_tri_count++] = (qeaf_g3_tri_t){ base, base + 1, base + 2 };
    g_static_tris[g_static_tri_count++] = (qeaf_g3_tri_t){ base, base + 2, base + 3 };
}

static qeaf_g3_vec3 corner(qeaf_g3_vec3 center, qeaf_g3_vec3 half, int sx,
                           int sy, int sz)
{
    return qeaf_g3_vec(center.x + (sx ? half.x : -half.x),
                       center.y + (sy ? half.y : -half.y),
                       center.z + (sz ? half.z : -half.z));
}

static void mesh_box(qeaf_g3_vec3 center, qeaf_g3_vec3 half, uint16_t color)
{
    qeaf_g3_vec3 p000 = corner(center, half, 0, 0, 0);
    qeaf_g3_vec3 p001 = corner(center, half, 0, 0, 1);
    qeaf_g3_vec3 p010 = corner(center, half, 0, 1, 0);
    qeaf_g3_vec3 p011 = corner(center, half, 0, 1, 1);
    qeaf_g3_vec3 p100 = corner(center, half, 1, 0, 0);
    qeaf_g3_vec3 p101 = corner(center, half, 1, 0, 1);
    qeaf_g3_vec3 p110 = corner(center, half, 1, 1, 0);
    qeaf_g3_vec3 p111 = corner(center, half, 1, 1, 1);
    mesh_quad(p000, p001, p011, p010, color);
    mesh_quad(p100, p101, p111, p110, color);
    mesh_quad(p000, p010, p110, p100, color);
    mesh_quad(p001, p011, p111, p101, color);
    mesh_quad(p000, p001, p101, p100, color);
    mesh_quad(p010, p011, p111, p110, color);
}

static void build_scene(void)
{
    mesh_reset();
    g_lamp_count = 0;

    /* ground */
    mesh_quad(qeaf_g3_vec(-150, -1, -150), qeaf_g3_vec(150, -1, -150),
              qeaf_g3_vec(150, -1, 150), qeaf_g3_vec(-150, -1, 150), 0x0861u);

    for(int i = 0; i < TRACK_POINTS; i++) {
        int j = (i + 1) % TRACK_POINTS;
        qeaf_g_fix ax = g_track_x[i], az = g_track_z[i];
        qeaf_g_fix bx = g_track_x[j], bz = g_track_z[j];
        qeaf_g_fix anx = g_track_nx[i], anz = g_track_nz[i];
        qeaf_g_fix bnx = g_track_nx[j], bnz = g_track_nz[j];
        qeaf_g3_vec3 al = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, ROAD_HALF), 0,
                                      az + qeaf_g_fx_mul(anz, ROAD_HALF));
        qeaf_g3_vec3 ar = qeaf_g3_vec(ax - qeaf_g_fx_mul(anx, ROAD_HALF), 0,
                                      az - qeaf_g_fx_mul(anz, ROAD_HALF));
        qeaf_g3_vec3 bl = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, ROAD_HALF), 0,
                                      bz + qeaf_g_fx_mul(bnz, ROAD_HALF));
        qeaf_g3_vec3 br = qeaf_g3_vec(bx - qeaf_g_fx_mul(bnx, ROAD_HALF), 0,
                                      bz - qeaf_g_fx_mul(bnz, ROAD_HALF));
        mesh_quad(al, bl, br, ar, COL_ASPHALT);

        qeaf_g_fix kerb = ROAD_HALF + QEAF_G_FX(2);
        qeaf_g3_vec3 akl = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, kerb), 0,
                                       az + qeaf_g_fx_mul(anz, kerb));
        qeaf_g3_vec3 akl2 = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, kerb + QEAF_G_FX(3)), 0,
                                        az + qeaf_g_fx_mul(anz, kerb + QEAF_G_FX(3)));
        qeaf_g3_vec3 bkl2 = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, kerb + QEAF_G_FX(3)), 0,
                                        bz + qeaf_g_fx_mul(bnz, kerb + QEAF_G_FX(3)));
        qeaf_g3_vec3 bkl3 = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, kerb), 0,
                                        bz + qeaf_g_fx_mul(bnz, kerb));
        mesh_quad(akl, bkl3, bkl2, akl2, COL_KERB);

        if(i % 2 == 0) {
            qeaf_g3_vec3 d0 = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, QEAF_G_FX(1) / 2), 0,
                                          az + qeaf_g_fx_mul(anz, QEAF_G_FX(1) / 2));
            qeaf_g3_vec3 d1 = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, QEAF_G_FX(1) / 2), 0,
                                          bz + qeaf_g_fx_mul(bnz, QEAF_G_FX(1) / 2));
            qeaf_g3_vec3 d2 = qeaf_g3_vec(bx - qeaf_g_fx_mul(bnx, QEAF_G_FX(1) / 2), 0,
                                          bz - qeaf_g_fx_mul(bnz, QEAF_G_FX(1) / 2));
            qeaf_g3_vec3 d3 = qeaf_g3_vec(ax - qeaf_g_fx_mul(anx, QEAF_G_FX(1) / 2), 0,
                                          az - qeaf_g_fx_mul(anz, QEAF_G_FX(1) / 2));
            mesh_quad(d0, d1, d2, d3, 0xCE79u);
        }

        for(int side = -1; side <= 1; side += 2) {
            qeaf_g_fix inner = ROAD_HALF - QEAF_G_FX(1);
            qeaf_g_fix outer = inner + QEAF_G_FX(1) / 2;
            qeaf_g3_vec3 e0 = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, inner) * side, 0,
                                          az + qeaf_g_fx_mul(anz, inner) * side);
            qeaf_g3_vec3 e1 = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, inner) * side, 0,
                                          bz + qeaf_g_fx_mul(bnz, inner) * side);
            qeaf_g3_vec3 e2 = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, outer) * side, 0,
                                          bz + qeaf_g_fx_mul(bnz, outer) * side);
            qeaf_g3_vec3 e3 = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, outer) * side, 0,
                                          az + qeaf_g_fx_mul(anz, outer) * side);
            mesh_quad(e0, e1, e2, e3, 0xCE79u);

            qeaf_g_fix rail = ROAD_HALF + QEAF_G_FX(5);
            qeaf_g3_vec3 r0 = qeaf_g3_vec(ax + qeaf_g_fx_mul(anx, rail) * side, 0,
                                          az + qeaf_g_fx_mul(anz, rail) * side);
            qeaf_g3_vec3 r1 = qeaf_g3_vec(bx + qeaf_g_fx_mul(bnx, rail) * side, 0,
                                          bz + qeaf_g_fx_mul(bnz, rail) * side);
            qeaf_g3_vec3 r2 = qeaf_g3_vec(r1.x, QEAF_G_FX(1), r1.z);
            qeaf_g3_vec3 r3 = qeaf_g3_vec(r0.x, QEAF_G_FX(1), r0.z);
            mesh_quad(r0, r1, r2, r3, 0x5AEBu);
        }
    }

    /* checkered start/finish stripe */
    {
        qeaf_g_fix step = ROAD_HALF * 2 / 8;
        for(int k = 0; k < 8; k++) {
            qeaf_g_fix o0 = -ROAD_HALF + step * k;
            qeaf_g_fix o1 = o0 + step;
            qeaf_g3_vec3 a = qeaf_g3_vec(g_track_x[0] + qeaf_g_fx_mul(g_track_nx[0], o0),
                                         0, g_track_z[0] + qeaf_g_fx_mul(g_track_nz[0], o0));
            qeaf_g3_vec3 b = qeaf_g3_vec(g_track_x[0] + qeaf_g_fx_mul(g_track_nx[0], o1),
                                         0, g_track_z[0] + qeaf_g_fx_mul(g_track_nz[0], o1));
            qeaf_g3_vec3 c = qeaf_g3_vec(b.x, 0, b.z + QEAF_G_FX(2));
            qeaf_g3_vec3 d = qeaf_g3_vec(a.x, 0, a.z + QEAF_G_FX(2));
            mesh_quad(a, b, c, d, (k % 2) ? 0xFFFFu : 0x2104u);
        }
    }

    /* buildings, lit windows, neon, lamps and a distant skyline */
    for(int i = 0; i < TRACK_POINTS; i += 4) {
        for(int side = -1; side <= 1; side += 2) {
            qeaf_g_fix offset = ROAD_HALF + QEAF_G_FX(28) +
                                QEAF_G_FX((i * 7) % 16);
            qeaf_g_fix cx = g_track_x[i] + qeaf_g_fx_mul(g_track_nx[i],
                                                        offset * side);
            qeaf_g_fix cz = g_track_z[i] + qeaf_g_fx_mul(g_track_nz[i],
                                                        offset * side);
            qeaf_g_fix height = QEAF_G_FX(9 + (i * 13) % 16);
            qeaf_g_fix half = QEAF_G_FX(3 + (i * 5) % 4);
            mesh_box(qeaf_g3_vec(cx, height / 2, cz),
                     qeaf_g3_vec(half, height / 2, half), COL_BUILDING);
            qeaf_g_fix wx = cx - qeaf_g_fx_mul(g_track_nx[i], (half + 1) * side);
            qeaf_g_fix wz = cz - qeaf_g_fx_mul(g_track_nz[i], (half + 1) * side);
            for(int row = 0; row < 3; row++) {
                qeaf_g_fix wy = height * (2 * row + 2) / 8;
                uint16_t light = ((i + row) % 3 == 0) ? 0xAD7Fu : COL_WINDOW;
                mesh_box(qeaf_g3_vec(wx, wy, wz),
                         qeaf_g3_vec(QEAF_G_FX(1), QEAF_G_FX(1), QEAF_G_FX(1)),
                         light);
            }
            if((i / 4) % 3 == 0)
                mesh_box(qeaf_g3_vec(wx, height / 2, wz),
                         qeaf_g3_vec(QEAF_G_FX(1) / 2, height / 3,
                                     QEAF_G_FX(1) / 2),
                         ((i / 4) % 2) ? 0xF81Fu : 0x07FFu);
            mesh_box(qeaf_g3_vec(cx, height + QEAF_G_FX(1) / 2, cz),
                     qeaf_g3_vec(QEAF_G_FX(1) / 2, QEAF_G_FX(1) / 2,
                                 QEAF_G_FX(1) / 2), 0xFFE0u);
            if(i % 8 == 0 && g_lamp_count < 24) {
                qeaf_g_fix lx = g_track_x[i] +
                    qeaf_g_fx_mul(g_track_nx[i], (ROAD_HALF + QEAF_G_FX(4)) * side);
                qeaf_g_fix lz = g_track_z[i] +
                    qeaf_g_fx_mul(g_track_nz[i], (ROAD_HALF + QEAF_G_FX(4)) * side);
                mesh_box(qeaf_g3_vec(lx, QEAF_G_FX(4), lz),
                         qeaf_g3_vec(QEAF_G_FX(1) / 5, QEAF_G_FX(4),
                                     QEAF_G_FX(1) / 5), 0x4208u);
                g_lamp_x[g_lamp_count] = lx;
                g_lamp_z[g_lamp_count] = lz;
                g_lamp_count++;
            }
        }
    }

    mesh_commit();
}

/* Soft warm sprite for lamps and a white one for the moon and stars. */
static void build_glow(void)
{
    for(int y = 0; y < 16; y++) {
        for(int x = 0; x < 16; x++) {
            int32_t dx = x * 2 - 15;
            int32_t dy = y * 2 - 15;
            uint32_t d2 = (uint32_t)(dx * dx + dy * dy);
            if(d2 > 225u) {
                g_glow[y * 16 + x] = QEAF_G3_TRANSPARENT;
                g_star[y * 16 + x] = QEAF_G3_TRANSPARENT;
                continue;
            }
            int32_t dist = (int32_t)qeaf_g3_isqrt64(d2);
            int32_t intensity = 255 - dist * 17;
            if(intensity < 0) intensity = 0;
            int32_t r = 31;
            int32_t g = 40 + intensity * 23 / 255;
            int32_t b = intensity / 8;
            g_glow[y * 16 + x] = (uint16_t)((r << 11) | (g << 5) | b);
            uint32_t white = (uint32_t)intensity;
            int32_t wr = (int32_t)(31u * white / 255u);
            int32_t wg = (int32_t)(63u * white / 255u);
            int32_t wb = (int32_t)(31u * white / 255u);
            g_star[y * 16 + x] = (uint16_t)((wr << 11) | (wg << 5) | wb);
        }
    }
}

/* ---- race model -------------------------------------------------------- */
static void race_reset(void)
{
    g_px = g_track_x[0];
    g_pz = g_track_z[0];
    g_yaw = 0;                 /* the tangent at point 0 is +Z */
    g_speed = 0;
    g_steer = 0;
    g_throttle = 0;
    g_lap = 1;
    g_last_index = 0;
    g_lap_start = g_now;
    g_lap_time = 0;
    g_last_lap = 0;
    g_best_lap = 0;
    g_position = 1;
    for(int i = 0; i < 3; i++) {
        g_opponents[i].progress = (qeaf_g_fix)((int64_t)(i + 1) * 9 *
                                              QEAF_G_FX_ONE);
        g_opponents[i].speed = QEAF_G_FX(14 + i * 2);
        g_opponents[i].lane = (qeaf_g_fix)((i - 1) * QEAF_G_FX(3));
        g_opponents[i].laps = 0;
        g_opponents[i].color = i == 0 ? 0x07FFu : i == 1 ? 0xFFE0u : 0xF81Fu;
    }
    log_text("racer: reset");
}

static void update_race(uint32_t dt_ms)
{
    if(dt_ms > 100u) dt_ms = 100u;
    qeaf_g_fix dt = (qeaf_g_fix)((int64_t)dt_ms * QEAF_G_FX_ONE / 1000);
    int32_t joy_max = JOY_R - JOY_KNOB;
    if(g_joy_active || g_joy_x != 0 || g_joy_y != 0) {
        g_steer = g_joy_x * 100 / joy_max;
        g_throttle = -g_joy_y * 100 / joy_max;
    } else {
        g_throttle = (g_controls & CTRL_ACCEL) ? 100
                     : (g_controls & CTRL_BRAKE) ? -100 : 0;
        g_steer = ((g_controls & CTRL_RIGHT) ? 100 : 0) -
                  ((g_controls & CTRL_LEFT) ? 100 : 0);
    }

    if(g_throttle > 0) g_speed += qeaf_g_fx_mul(QEAF_G_FX(16), dt);
    else if(g_throttle < 0) g_speed -= qeaf_g_fx_mul(QEAF_G_FX(26), dt);
    else g_speed -= qeaf_g_fx_mul(QEAF_G_FX(3), dt);
    if(g_speed < 0) g_speed = 0;
    if(g_speed > MAX_SPEED) g_speed = MAX_SPEED;

    int32_t yaw_rate = g_steer * (g_speed >> QEAF_G_FX_SHIFT) * 4 / 100;
    g_yaw = (g_yaw + yaw_rate * (int32_t)dt_ms / 1000) & (QEAF_G3_TURN - 1);

    qeaf_g_fix move = (qeaf_g_fix)((int64_t)g_speed * dt_ms / 1000);
    g_px += qeaf_g_fx_mul(qeaf_g3_sin(g_yaw), move);
    g_pz += qeaf_g_fx_mul(qeaf_g3_cos(g_yaw), move);

    qeaf_g_fix distance = 0;
    int32_t index = track_nearest(g_px, g_pz, &distance);
    if(distance > ROAD_HALF) g_speed = g_speed * 9 / 10;
    if(distance > ROAD_HALF + QEAF_G_FX(6)) g_speed = g_speed * 7 / 8;

    if(g_last_index > TRACK_POINTS * 3 / 4 && index < TRACK_POINTS / 4) {
        g_last_lap = g_lap_time;
        if(g_best_lap == 0 || g_last_lap < g_best_lap) g_best_lap = g_last_lap;
        g_lap++;
        g_lap_start = g_now;
        log_text("racer: lap");
    }
    g_last_index = index;
    g_lap_time = g_now - g_lap_start;

    for(int i = 0; i < 3; i++) {
        g_opponents[i].progress += qeaf_g_fx_mul(g_opponents[i].speed, dt);
        while(g_opponents[i].progress >=
              (qeaf_g_fix)(TRACK_POINTS * QEAF_G_FX_ONE)) {
            g_opponents[i].progress -= (qeaf_g_fix)(TRACK_POINTS * QEAF_G_FX_ONE);
            g_opponents[i].laps++;
        }
    }

    qeaf_g_fix player_total =
        (qeaf_g_fix)((int64_t)(g_lap - 1) * TRACK_POINTS * QEAF_G_FX_ONE) +
        (qeaf_g_fix)((int64_t)index * QEAF_G_FX_ONE);
    int32_t ahead = 0;
    for(int i = 0; i < 3; i++) {
        qeaf_g_fix total =
            (qeaf_g_fix)((int64_t)g_opponents[i].laps * TRACK_POINTS *
                         QEAF_G_FX_ONE) + g_opponents[i].progress;
        if(total > player_total) ahead++;
    }
    int32_t position = 1 + ahead;
    if(position < g_position) log_text("racer: overtake");
    g_position = position;
}

static void format_time(char *out, uint32_t ms)
{
    uint32_t minutes = ms / 60000u;
    uint32_t seconds = (ms / 1000u) % 60u;
    uint32_t millis = ms % 1000u;
    char *p = put_int(out, (int)minutes);
    *p++ = ':';
    if(seconds < 10u) *p++ = '0';
    p = put_int(p, (int)seconds);
    *p++ = '.';
    *p++ = (char)('0' + millis / 100u);
    *p++ = (char)('0' + (millis / 10u) % 10u);
    *p++ = (char)('0' + millis % 10u);
    *p = '\0';
}

/* ---- rendering --------------------------------------------------------- */
static void local_box(qeaf_g3_vertex_t *verts, int32_t *vc, qeaf_g3_tri_t *tris,
                      int32_t *tc, qeaf_g3_vec3 center, qeaf_g3_vec3 half,
                      uint16_t color)
{
    static const uint8_t faces[6][4] = {
        { 0, 2, 6, 4 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 },
        { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 5, 7, 6 },
    };
    if(*vc + 8 > 96 || *tc + 12 > 144) return;
    int32_t base = *vc;
    for(int k = 0; k < 8; k++) {
        verts[*vc].pos = corner(center, half, k & 1, (k >> 1) & 1, (k >> 2) & 1);
        verts[*vc].color = color;
        (*vc)++;
    }
    for(int f = 0; f < 6; f++) {
        tris[(*tc)++] = (qeaf_g3_tri_t){ base + faces[f][0],
                                         base + faces[f][1],
                                         base + faces[f][2] };
        tris[(*tc)++] = (qeaf_g3_tri_t){ base + faces[f][0],
                                         base + faces[f][2],
                                         base + faces[f][3] };
    }
}

static void draw_car(qeaf_g_fix x, qeaf_g_fix z, int32_t yaw, uint16_t body,
                     uint16_t roof)
{
    qeaf_g3_vertex_t verts[96];
    qeaf_g3_tri_t tris[144];
    int32_t vc = 0, tc = 0;
    uint16_t glass = qeaf_g3_shade(roof, 150);
    uint16_t dark = 0x1082u;
    uint16_t light = 0xFFE0u;
    uint16_t shine = qeaf_g3_shade(body, 225);

    /* lower body, hood, cabin, spoiler */
    local_box(verts, &vc, tris, &tc, qeaf_g3_vec(0, QEAF_G_FX(45) / 100, 0),
              qeaf_g3_vec(QEAF_G_FX(105) / 100, QEAF_G_FX(35) / 100,
                          QEAF_G_FX(205) / 100), body);
    local_box(verts, &vc, tris, &tc,
              qeaf_g3_vec(0, QEAF_G_FX(75) / 100, QEAF_G_FX(100) / 100),
              qeaf_g3_vec(QEAF_G_FX(90) / 100, QEAF_G_FX(20) / 100,
                          QEAF_G_FX(95) / 100), shine);
    local_box(verts, &vc, tris, &tc,
              qeaf_g3_vec(0, QEAF_G_FX(105) / 100, -QEAF_G_FX(25) / 100),
              qeaf_g3_vec(QEAF_G_FX(72) / 100, QEAF_G_FX(35) / 100,
                          QEAF_G_FX(95) / 100), glass);
    local_box(verts, &vc, tris, &tc,
              qeaf_g3_vec(0, QEAF_G_FX(100) / 100, -QEAF_G_FX(195) / 100),
              qeaf_g3_vec(QEAF_G_FX(85) / 100, QEAF_G_FX(6) / 100,
                          QEAF_G_FX(22) / 100), roof);

    /* four wheels */
    for(int side = -1; side <= 1; side += 2) {
        for(int end = -1; end <= 1; end += 2) {
            local_box(verts, &vc, tris, &tc,
                      qeaf_g3_vec(side * QEAF_G_FX(95) / 100,
                                  QEAF_G_FX(25) / 100,
                                  end * QEAF_G_FX(125) / 100),
                      qeaf_g3_vec(QEAF_G_FX(22) / 100, QEAF_G_FX(25) / 100,
                                  QEAF_G_FX(38) / 100), dark);
        }
    }
    /* headlights */
    for(int side = -1; side <= 1; side += 2) {
        local_box(verts, &vc, tris, &tc,
                  qeaf_g3_vec(side * QEAF_G_FX(60) / 100,
                              QEAF_G_FX(55) / 100, QEAF_G_FX(202) / 100),
                  qeaf_g3_vec(QEAF_G_FX(18) / 100, QEAF_G_FX(10) / 100,
                              QEAF_G_FX(5) / 100), light);
    }
    qeaf_g3_mesh_t mesh;
    mesh.vertices = verts;
    mesh.triangles = tris;
    mesh.vertex_count = vc;
    mesh.triangle_count = tc;
    qeaf_g3_mat4 model = qeaf_g3_mat_mul(qeaf_g3_mat_rot_y(yaw),
                                         qeaf_g3_mat_translate(x, 0, z));
    qeaf_g3_draw_mesh(&g_renderer, &mesh, model);
}

static void present(void)
{
    if(g_api == NULL || g_api->blit_pixels == NULL) return;
    int32_t out_w = VIEW_W * SCALE;
    for(int y = 0; y < VIEW_H; y++) {
        const uint16_t *src = &g_color[y * VIEW_W];
        for(int x = 0; x < VIEW_W; x++) {
            uint16_t c = src[x];
            for(int k = 0; k < SCALE; k++) g_row[x * SCALE + k] = c;
        }
        for(int r = 1; r < SCALE; r++)
            for(int i = 0; i < out_w; i++) g_row[r * out_w + i] = g_row[i];
        (void)g_api->blit_pixels(0, y * SCALE, out_w, SCALE, out_w, g_row);
    }
}

static void render(void)
{
    uint32_t t0 = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    qeaf_g3_camera_t cam;
    qeaf_g_fix fx = qeaf_g3_sin(g_yaw);
    qeaf_g_fix fz = qeaf_g3_cos(g_yaw);
    cam.eye = qeaf_g3_vec(g_px - qeaf_g_fx_mul(fx, QEAF_G_FX(14)),
                          QEAF_G_FX(7),
                          g_pz - qeaf_g_fx_mul(fz, QEAF_G_FX(14)));
    cam.yaw = g_yaw;
    cam.pitch = -30;
    cam.fov = 144;
    cam.near_z = QEAF_G_FX(1);
    cam.far_z = QEAF_G_FX(240);
    if(qeaf_g3_begin(&g_renderer, g_color, g_depth, VIEW_W, VIEW_H, &cam) != 0)
        return;
    g_renderer.aa = 0;   /* 4x samples are too costly at 60 fps on the phone */
    g_renderer.ambient = 210;
    g_renderer.light = qeaf_g3_vec_normalise(
        qeaf_g3_vec(-QEAF_G_FX(1) / 2, QEAF_G_FX(1), QEAF_G_FX(1) / 3));
    g_renderer.fog = 0x1082u;
    g_renderer.fog_near = QEAF_G_FX(60);
    g_renderer.fog_far = QEAF_G_FX(170);
    qeaf_g3_clear(&g_renderer, COL_SKY_TOP, COL_SKY_BOTTOM);
    qeaf_g3_draw_mesh(&g_renderer, &g_static_mesh, qeaf_g3_mat_identity());
    draw_car(g_px, g_pz, g_yaw, 0xF800u, 0xFFFFu);
    for(int i = 0; i < 3; i++) {
        qeaf_g_fix cx = 0, cz = 0, nx = 0, nz = 0;
        track_sample(g_opponents[i].progress, &cx, &cz, &nx, &nz);
        cx += qeaf_g_fx_mul(nx, g_opponents[i].lane);
        cz += qeaf_g_fx_mul(nz, g_opponents[i].lane);
        int32_t point = (int32_t)(g_opponents[i].progress >> QEAF_G_FX_SHIFT);
        int32_t opp_yaw = (-point * QEAF_G3_TURN / TRACK_POINTS) &
                          (QEAF_G3_TURN - 1);
        draw_car(cx, cz, opp_yaw, g_opponents[i].color, 0xFFFFu);
    }

    g_billboard_count = 0;
    for(int i = 0; i < g_lamp_count; i++) {
        qeaf_g3_billboard_t *b = &g_billboards[g_billboard_count++];
        b->pos = qeaf_g3_vec(g_lamp_x[i], QEAF_G_FX(8), g_lamp_z[i]);
        b->pixels = g_glow;
        b->src_w = 16;
        b->src_h = 16;
        b->src_stride = 16;
        b->width = QEAF_G_FX(2);
        b->lift = 0;
        b->tint = 0;
        b->tint_amount = 0;
    }
    for(int i = 0; i < 12 && g_billboard_count < 48; i++) {
        int32_t sx = -180 + i * 31;
        int32_t sz = 130 + (i * 47) % 70;
        int32_t sy = 100 + (i * 29) % 100;
        qeaf_g3_billboard_t *b = &g_billboards[g_billboard_count++];
        b->pos = qeaf_g3_vec(sx, sy, sz);
        b->pixels = g_star;
        b->src_w = 16;
        b->src_h = 16;
        b->src_stride = 16;
        b->width = QEAF_G_FX(1);
        b->lift = 0;
        b->tint = 0;
        b->tint_amount = 0;
    }
    if(g_billboard_count < 48) {
        qeaf_g3_billboard_t *b = &g_billboards[g_billboard_count++];
        b->pos = qeaf_g3_vec(-QEAF_G_FX(60), QEAF_G_FX(140), QEAF_G_FX(160));
        b->pixels = g_star;
        b->src_w = 16;
        b->src_h = 16;
        b->src_stride = 16;
        b->width = QEAF_G_FX(22);
        b->lift = 0;
        b->tint = 0;
        b->tint_amount = 0;
    }
    qeaf_g3_draw_billboards(&g_renderer, g_billboards, g_billboard_count);
    present();
    if(g_v8 != NULL) {
        uint32_t frame_ms = (uint32_t)g_v8->now_ms() - t0;
        (void)qeaf_fps_sample(&g_fps, frame_ms);
        g_render_ms += (int32_t)frame_ms;
    }
    g_frames++;
}

/* ---- HUD --------------------------------------------------------------- */
static void log_int(const char *label, int value)
{
    char buf[64];
    char *p = put_str(buf, label);
    p = put_int(p, value);
    *p = '\0';
    log_text(buf);
}

static void draw_joystick(void)
{
    rect(JOY_CX - JOY_R, JOY_CY - JOY_R, JOY_R * 2, JOY_R * 2, JOY_R, 0x18E3u);
    rect(JOY_CX - JOY_R + 10, JOY_CY - JOY_R + 10, (JOY_R - 10) * 2,
         (JOY_R - 10) * 2, JOY_R - 10, 0x0861u);
    text_center(JOY_CX, JOY_CY - JOY_R + 26, "GAS", 12, COL_SOFT, 0x0861u, 0);
    text_center(JOY_CX, JOY_CY + JOY_R - 44, "BRAKE", 12, COL_SOFT, 0x0861u, 0);
    text_at(JOY_CX - JOY_R + 22, JOY_CY - 8, "<", 20, COL_SOFT, 0x0861u, 0);
    text_at(JOY_CX + JOY_R - 36, JOY_CY - 8, ">", 20, COL_SOFT, 0x0861u, 0);
    int kx = JOY_CX + g_joy_x;
    int ky = JOY_CY + g_joy_y;
    rect(kx - JOY_KNOB, ky - JOY_KNOB, JOY_KNOB * 2, JOY_KNOB * 2, JOY_KNOB,
         COL_ACCENT);
    rect(kx - 18, ky - 18, 36, 36, 18, COL_PANEL);
}

static void draw_minimap(void)
{
    int mx = 1320, my = 170, mw = 216, mh = 170;
    rect(mx, my, mw, mh, 20, COL_PANEL);
    for(int i = 0; i < TRACK_POINTS; i += 2) {
        int px = mx + mw / 2 +
                 (int)((int64_t)g_track_x[i] * (mw / 2 - 20) / TRACK_RX);
        int py = my + mh / 2 +
                 (int)((int64_t)g_track_z[i] * (mh / 2 - 20) / TRACK_RZ);
        rect(px - 1, py - 1, 3, 3, 1, COL_SOFT);
    }
    for(int i = 0; i < 3; i++) {
        qeaf_g_fix cx = 0, cz = 0;
        track_sample(g_opponents[i].progress, &cx, &cz, NULL, NULL);
        int px = mx + mw / 2 +
                 (int)((int64_t)cx * (mw / 2 - 20) / TRACK_RX);
        int py = my + mh / 2 +
                 (int)((int64_t)cz * (mh / 2 - 20) / TRACK_RZ);
        rect(px - 2, py - 2, 5, 5, 2, g_opponents[i].color);
    }
    int px = mx + mw / 2 + (int)((int64_t)g_px * (mw / 2 - 20) / TRACK_RX);
    int py = my + mh / 2 + (int)((int64_t)g_pz * (mh / 2 - 20) / TRACK_RZ);
    rect(px - 4, py - 4, 9, 9, 4, COL_ACCENT);
    text_at(mx + 14, my + 8, "MAP", 11, COL_SOFT, COL_PANEL, 0);
}

static void draw_hud(void)
{
    char line[48];
    char time[24];
    char *p;
    int kmh = (int)((g_speed >> QEAF_G_FX_SHIFT) * 4);

    rect(24, 20, 330, 120, 20, COL_PANEL);
    text_at(44, 28, "LAP", 13, COL_SOFT, COL_PANEL, 0);
    p = put_int(line, (int)g_lap);
    *p = '\0';
    text_at(44, 46, line, 40, COL_TEXT, COL_PANEL, 1);
    format_time(time, g_lap_time);
    text_at(120, 54, time, 28, COL_TEXT, COL_PANEL, 1);
    if(g_best_lap > 0) {
        p = put_str(line, "BEST ");
        format_time(time, g_best_lap);
        p = put_str(p, time);
        *p = '\0';
        text_at(44, 104, line, 13, COL_SOFT, COL_PANEL, 0);
    } else {
        text_at(44, 104, "BEST --:--.---", 13, COL_SOFT, COL_PANEL, 0);
    }

    rect(1340, 20, 196, 76, 20, COL_PANEL);
    p = put_str(line, "P");
    p = put_int(p, (int)g_position);
    p = put_str(p, "/4");
    *p = '\0';
    text_center(1438, 34, line, 30, COL_ACCENT, COL_PANEL, 1);

    rect(1340, 108, 196, 44, 22, COL_PANEL);
    text_center(1438, 116, "RESET", 14, COL_SOFT, COL_PANEL, 0);

    rect(1216, 510, 320, 180, 24, COL_PANEL);
    p = put_int(line, kmh);
    *p = '\0';
    text_at(1236, 526, line, 28, COL_TEXT, COL_PANEL, 1);
    text_at(1390, 534, "km/h", 18, COL_SOFT, COL_PANEL, 0);
    {
        char fps_text[32];
        char *q = put_int(fps_text, (int)(qeaf_fps_q16(&g_fps) >> 16));
        q = put_str(q, " fps - ");
        q = put_int(q, (int)qeaf_fps_avg_ms(&g_fps));
        q = put_str(q, " ms");
        *q = '\0';
        text_at(1236, 570, fps_text, 13, COL_SOFT, COL_PANEL, 0);
    }
    {
        int bar = (int)((int64_t)g_speed * 280 / MAX_SPEED);
        if(bar > 280) bar = 280;
        rect(1236, 600, 280, 10, 5, 0x2945u);
        if(bar > 0) rect(1236, 600, bar, 10, 5, COL_ACCENT);
        for(int i = 0; i <= 7; i++)
            rect(1236 + i * 40, 618, 2, 8, 1, COL_SOFT);
    }
    text_at(1236, 646, "Night circuit - rivals ahead", 12, COL_SOFT,
            COL_PANEL, 0);

    draw_joystick();
    draw_minimap();
    rect(390, 676, 620, 30, 15, COL_PANEL);
    text_center(700, 682,
                "Joystick: up = gas, down = brake, left/right = steer",
                13, COL_SOFT, COL_PANEL, 0);
    qeaf_vf_touch_paint(g_api, &g_touch);
}

/* ---- input ------------------------------------------------------------- */
static int circle_hit(int x, int y, int cx, int cy, int r)
{
    int dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

static void touch_press(int x, int y, int w, int h, int radius, uint16_t base)
{
    qeaf_vf_touch_begin(&g_touch, x, y, w, h, radius, base, g_now);
}

/* Moves the knob toward the finger, clamped to the base circle. */
static void joy_update(int x, int y)
{
    int32_t dx = x - JOY_CX;
    int32_t dy = y - JOY_CY;
    int32_t max = JOY_R - JOY_KNOB;
    int32_t distance = (int32_t)qeaf_g3_isqrt64((uint32_t)(dx * dx + dy * dy));
    if(distance > max && distance > 0) {
        dx = dx * max / distance;
        dy = dy * max / distance;
    }
    g_joy_x = dx;
    g_joy_y = dy;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : g_now;
    g_now = now;

    if(event->type == QEAF_INPUT_KEY) {
        int32_t bit = 0;
        if(event->code == 105) bit = CTRL_LEFT;
        else if(event->code == 106) bit = CTRL_RIGHT;
        else if(event->code == 103) bit = CTRL_ACCEL;
        else if(event->code == 108) bit = CTRL_BRAKE;
        if(bit != 0) {
            if(event->pressed) g_controls |= bit;
            else g_controls &= ~bit;
        }
        return;
    }
    if(event->type != QEAF_INPUT_TOUCH) return;
    int x = event->x;
    int y = event->y;
    int32_t pointer = (int32_t)(event->code & 7u);
    if(event->pressed) {
        if(inside(x, y, 1340, 108, 196, 44)) {
            race_reset();
            return;
        }
        if(g_joy_active && pointer == g_joy_pointer) {
            joy_update(x, y);
            return;
        }
        if(!g_joy_active && circle_hit(x, y, JOY_CX, JOY_CY, JOY_R)) {
            g_joy_active = 1;
            g_joy_pointer = pointer;
            joy_update(x, y);
            touch_press(JOY_CX - JOY_R, JOY_CY - JOY_R, JOY_R * 2, JOY_R * 2,
                        JOY_R, COL_PANEL);
        }
    } else if(g_joy_active && pointer == g_joy_pointer) {
        g_joy_active = 0;
        g_joy_pointer = -1;
        if(g_touch.active) qeaf_vf_touch_end(&g_touch, now);
    }
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    g_now = (uint32_t)now_ms;
    if(!g_joy_active) {
        g_joy_x = g_joy_x * 7 / 8;
        g_joy_y = g_joy_y * 7 / 8;
    }
    update_race(dt_ms);
    render();
    draw_hud();
    qeaf_vf_touch_update(&g_touch, g_now);
    return 0;
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_px;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    track_init();
    build_scene();
    build_glow();
    race_reset();
    g_joy_active = 0;
    g_joy_pointer = -1;
    g_joy_x = 0;
    g_joy_y = 0;
    g_controls = 0;
    g_frames = 0;
    g_render_ms = 0;
    g_fps = qeaf_fps(16);
    log_text("racer: start (ABI v8, night city)");
    render();
    draw_hud();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    g_controls = 0;
    g_joy_active = 0;
    g_joy_pointer = -1;
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    log_text("racer: stop");
    log_int("racer frames ", g_frames);
    log_int("racer render_ms ", g_render_ms);
    log_int("racer lap ", (int)g_lap);
    log_int("racer fps avg ", (int)qeaf_fps_avg_ms(&g_fps));
    log_int("racer fps p95 ", (int)qeaf_fps_percentile(&g_fps, 95));
    log_int("racer fps max ", (int)qeaf_fps_max_ms(&g_fps));
    log_int("racer fps jank ", (int)qeaf_fps_jank(&g_fps));
    log_int("racer fps pass ", qeaf_fps_pass(&g_fps, 8, 16));
    log_int("racer static verts ", g_static_mesh.vertex_count);
    log_int("racer static tris ", g_static_mesh.triangle_count);
    log_int("racer drawn tris ", g_renderer.triangles);
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}

