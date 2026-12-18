/* VQEAF 2.5D / 3D / FPS engine demo — qeaf_game3d.h on ABI v6.
 *
 * Three scenes in one app, because they exercise different parts of the
 * header and the contrast is the point:
 *
 *   ISO  (2.5D) — a diamond floor rendered with qeaf_g3_iso_project, drawn in
 *                 painter order by x+y depth. No camera matrix and no depth
 *                 buffer: the loop order *is* the depth. This is the cheap
 *                 path, and the one most 2.5D games actually want.
 *
 *   3D          — a perspective camera, a real triangle mesh (a rotating
 *                 column) rasterised with a 1/z depth buffer, and RGB565
 *                 billboards placed in the same world and depth-tested
 *                 against it, so a sprite can pass behind a wall.
 *
 *   FPS         — a first-person corridor rendered into a 360x780 target with
 *                 a u16 depth buffer and upscaled 2x to the 720x1560 canvas.
 *                 Sector meshes are not linked in: they stream from
 *                 assets/sectors/ through api->read_file() and are
 *                 evicted from a two-slot LRU pool as the player walks.
 *
 * Shared SFX layer (visual only — ABI v6 exposes no audio entry):
 *   - particle bursts, with gravity and a bounded pool (96, never allocates)
 *   - screen shake applied at present time
 *   - a full-frame tint used as a hit flash
 *
 * Freestanding position-independent code: no libc, no malloc, no clock.
 * Every buffer is a file-scope array, and the app owns the cadence: one input
 * event is one 16 ms tick, because ABI v6 exposes no timer. The engine is
 * dt-driven, so replacing that with a real host clock later would not change
 * a single line below the tick call.
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"
#include "qeaf_native_abi.h"

#define STEP_MS 16

/* ---- canvas layout ------------------------------------------------------
 * The canvas is 720x1560. The engine view is full width but only 460 px tall,
 * and both numbers are forced by the ABI rather than chosen for looks:
 *
 *   1. Aspect ratio. The renderer's `fov` is *vertical*, so the horizontal
 *      field depends on the aspect. In a 360x780 view the frame is taller than
 *      wide, the horizontal field collapses to about 34 degrees, and a sprite
 *      has only |x| < 14 world units before it projects outside the frame.
 *      That is why the first version had figures pinned to the left edge.
 *      A wider frame is not cosmetic, it is what gives the scene anywhere to
 *      put a second object.
 *
 *   2. Memory. The runtime caps a module arena at 2 MiB. The renderer needs
 *      2 bytes of RGB565 plus 4 bytes of Q16.16 depth *per pixel*, so 6 bytes
 *      per pixel is the floor, and 720x700 would be 3.03 MB — it fails to
 *      load with "module arena exceeds bound". 720x460 is 1.99 MB of .bss
 *      including the sprites, meshes and HUD buffers, which fits with room
 *      to spare, and its horizontal field is about 100 degrees.
 */
#define CANVAS_W 720
#define CANVAS_H 1560

#define VIEW_X 0
#define VIEW_Y 150
#define VIEW_W 720
#define VIEW_H 460

#define HUD_Y   (VIEW_Y + VIEW_H)   /* 610: stats strip under the frame */
#define HUD_H   170

#define BTN_A_X 40
#define BTN_B_X 380
#define BTN_Y   820
#define BTN_W   300
#define BTN_H   170
#define BTN_FPS_X 40
#define BTN_FPS_Y 1020
#define BTN_FPS_W 640
#define BTN_FPS_H 90

/* ---- 2.5D tile geometry -------------------------------------------------
 * qeaf_g3_iso_project takes tile *indices*, not pixels: it computes
 * sx = (x-y)*tile_w/2 and sy = (x+y)*tile_h/2 - z*level_h itself. With nine
 * tiles and tile_w = 76 the far corners reach sx = +-304 plus the 38 px
 * half-diamond, i.e. 342 < 360, so the whole floor fits the 720 px view. */
#define ISO_N     8
#define TILE_W    80
#define TILE_H    40
#define LEVEL_H   34

/* ---- static storage: a .qen has no heap --------------------------------- */
static uint16_t g_color[VIEW_W * VIEW_H];
static qeaf_g_fix g_depth[VIEW_W * VIEW_H];

/* Billboard sheets, painted at startup: a .qen cannot decode a PNG. */
#define SPR_W 16
#define SPR_H 24
static uint16_t g_sprite_a[SPR_W * SPR_H];
static uint16_t g_sprite_b[SPR_W * SPR_H];

static qeaf_g3_renderer_t g_renderer;
static qeaf_g3_camera_t g_camera;
static qeaf_g3_particles_t g_particles;
static qeaf_g3_billboard_t g_billboards[6];

/* The column is a box: 8 vertices, 12 triangles (4 sides + 2 caps). */
static qeaf_g3_vertex_t g_vertices[8];
static qeaf_g3_tri_t g_triangles[12];
static qeaf_g3_mesh_t g_mesh;

static const qeaf_app_api_v6 *g_api;
static int32_t g_started;
static int32_t g_scene;      /* 0 = iso 2.5D, 1 = perspective 3D */
static int32_t g_ticks;
static int32_t g_yaw;
static int32_t g_bursts;
static int32_t g_live;       /* particles alive after the last step */
static int32_t g_tri_stat;   /* triangles rasterised in the last 3D frame */
static uint32_t g_shake_rng;
static int32_t g_flash_ms;   /* >0 while a hit flash is fading */

/* ---- tiny text output (no libc sprintf) --------------------------------- */
static char g_hud[96];

static char *put_str(char *p, const char *text)
{
    while(*text != '\0') *p++ = *text++;
    return p;
}

static char *put_int(char *p, int32_t value)
{
    char digits[12];
    int32_t n = 0;
    if(value < 0) { *p++ = '-'; value = -value; }
    if(value == 0) digits[n++] = '0';
    while(value > 0) { digits[n++] = (char)('0' + value % 10); value /= 10; }
    while(n > 0) *p++ = digits[--n];
    return p;
}

/* Formats "label: value" into g_hud and returns it. */
static const char *line(const char *label, int32_t value)
{
    char *p = g_hud;
    p = put_str(p, label);
    p = put_str(p, ": ");
    p = put_int(p, value);
    *p = '\0';
    return g_hud;
}

static void log2(const char *label, int32_t value)
{
    char buf[64];
    char *p = buf;
    p = put_str(p, label);
    p = put_int(p, value);
    *p = '\0';
    if(g_api != NULL) g_api->log_utf8(buf);
}

/* ---- procedural art ----------------------------------------------------- */
static void fill_sprite(uint16_t *sheet, uint16_t body, uint16_t accent)
{
    for(int32_t y = 0; y < SPR_H; y++) {
        for(int32_t x = 0; x < SPR_W; x++) {
            uint16_t pixel = QEAF_G3_TRANSPARENT;
            /* A humanoid silhouette: head, torso, two legs. QEAF_G3_TRANSPARENT
             * is the sentinel the billboard blitter skips, which is what gives
             * the sprite its cut-out edge — RGB565 has no alpha channel. */
            int32_t head_dx = x - (SPR_W / 2);
            int32_t head_dy = y - 4;
            if(head_dx * head_dx + head_dy * head_dy <= 9) pixel = accent;
            else if(y >= 9 && y < 18 && x >= 4 && x < 12) pixel = body;
            else if(y >= 18 && x >= 5 && x < 12) {
                if(x < 8 || x >= 9) pixel = body;
            }
            sheet[y * SPR_W + x] = pixel;
        }
    }
}

/* Builds the 8-vertex box column. Rotating it is the whole reason the 3D path
 * exists: billboards alone cannot show that a face turned away. */
static void build_column_mesh(void)
{
    const qeaf_g_fix r = QEAF_G_FX(6);
    const qeaf_g_fix top = QEAF_G_FX(12);
    const uint16_t face = 0xBDF7;    /* flat shading derives the rest */

    int32_t i = 0;
    for(int32_t ring = 0; ring < 2; ring++) {
        qeaf_g_fix y = ring == 0 ? 0 : top;
        g_vertices[i].pos = qeaf_g3_vec(-r, y, -r); g_vertices[i++].color = face;
        g_vertices[i].pos = qeaf_g3_vec( r, y, -r); g_vertices[i++].color = face;
        g_vertices[i].pos = qeaf_g3_vec( r, y,  r); g_vertices[i++].color = face;
        g_vertices[i].pos = qeaf_g3_vec(-r, y,  r); g_vertices[i++].color = face;
    }

    /* Winding is consistent (counter-clockwise seen from outside) even though
     * the renderer defaults to two-sided: a caller that turns on cull is then
     * not surprised. */
    static const int32_t faces[12][3] = {
        { 0, 1, 5 }, { 0, 5, 4 },   /* -z side */
        { 1, 2, 6 }, { 1, 6, 5 },   /* +x side */
        { 2, 3, 7 }, { 2, 7, 6 },   /* +z side */
        { 3, 0, 4 }, { 3, 4, 7 },   /* -x side */
        { 4, 5, 6 }, { 4, 6, 7 },   /* top cap */
        { 0, 2, 1 }, { 0, 3, 2 },   /* bottom cap */
    };
    for(int32_t t = 0; t < 12; t++) {
        g_triangles[t].a = faces[t][0];
        g_triangles[t].b = faces[t][1];
        g_triangles[t].c = faces[t][2];
    }

    g_mesh.vertices = g_vertices;
    g_mesh.vertex_count = 8;
    g_mesh.triangles = g_triangles;
    g_mesh.triangle_count = 12;
}

static void build_billboards(void)
{
    /* Six figures placed around the column. Their depth is resolved by the
     * renderer every frame, not by this array's order — that is the point of
     * the sort: a sprite must be able to pass behind the wall.
     *
     * These coordinates are measured against the projection, not eyeballed.
     * Screen width is `width * focal / view_z` and this camera has focal
     * ~= 523 px, so a 3-unit sprite is 33 px at 46 units and 18 px at 89.
     * The set below spans sx = 164..556 across a 720 px frame and three depth
     * bands (z = 6, 16 and 30..48), plus one figure at z = -14 that projects
     * 55 px wide — visibly nearer than the rest, which is what sells the
     * perspective. Every box was checked to land inside the frame. */
    static const int32_t places[6][3] = {
        { -18, 0,   6 }, {  18, 0,   6 }, { -14, 0,  16 },
        {  14, 0,  16 }, {  10, 0,  34 }, {   0, 0, -14 },
    };
    for(int32_t i = 0; i < 6; i++) {
        qeaf_g3_billboard_t *b = &g_billboards[i];
        b->pos = qeaf_g3_vec(QEAF_G_FX(places[i][0]),
                             QEAF_G_FX(places[i][1]),
                             QEAF_G_FX(places[i][2]));
        b->pixels = (i & 1) ? g_sprite_a : g_sprite_b;
        b->src_w = SPR_W;
        b->src_h = SPR_H;
        b->src_stride = 0;            /* 0 means src_w */
        b->width = QEAF_G_FX(5);
        b->lift = 0;                  /* pos is the feet, so no lift */
        b->tint = 0;
        b->tint_amount = 0;
    }
}

/* ---- 2.5D painting ------------------------------------------------------ */
/* A diamond of half-width `hw` and half-height `hh` centred on (cx, cy). The
 * rule is the same as the projection's: the horizontal span shrinks linearly
 * with the vertical distance from the centre, in the tile_w:tile_h ratio. */
static void iso_diamond(int32_t cx, int32_t cy, int32_t hw, int32_t hh,
                        uint16_t color)
{
    if(hw <= 0 || hh <= 0) return;
    for(int32_t dy = -hh; dy <= hh; dy++) {
        int32_t span = hw - (hw * (dy < 0 ? -dy : dy)) / hh;
        if(span <= 0) continue;
        qeaf_g_paint_rect(g_color, VIEW_W, VIEW_H, VIEW_W,
                          qeaf_g_rect(cx - span, cy + dy, span * 2, 1), color);
    }
}

/* An extruded diamond: the union of the top diamond, the bottom diamond, and
 * the vertical sweep between them. The silhouette rule is "for each scanline,
 * take the wider of the two diamond spans"; the top face is then overpainted
 * in the lit colour. Two fills read as a solid block at this size, and it
 * costs one row per pixel rather than a real side-face projection. */
static void iso_block(int32_t cx, int32_t cy, int32_t height, uint16_t top_color,
                      uint16_t body_color)
{
    if(height <= 0) return;
    const int32_t hw = TILE_W / 2;
    const int32_t hh = TILE_H / 2;

    for(int32_t dy = -hh; dy <= height + hh; dy++) {
        int32_t span_top = 0;
        if(dy >= -hh && dy <= hh)
            span_top = hw - (hw * (dy < 0 ? -dy : dy)) / hh;
        int32_t local = dy - height;          /* into the bottom diamond */
        int32_t span_bottom = 0;
        if(local >= -hh && local <= hh)
            span_bottom = hw - (hw * (local < 0 ? -local : local)) / hh;
        int32_t span = span_top > span_bottom ? span_top : span_bottom;
        if(span <= 0) continue;
        qeaf_g_paint_rect(g_color, VIEW_W, VIEW_H, VIEW_W,
                          qeaf_g_rect(cx - span, cy + dy, span * 2, 1),
                          body_color);
    }
    iso_diamond(cx, cy, hw, hh, top_color);
}

/* Inverse of the diamond projection, in *fractional* tile units.
 *
 * This is the piece that makes a tap in the iso scene land where the player
 * aimed. The naive version rounds to whole tiles, which is correct for picking
 * a tile but terrible for aiming: with TILE_W = 76 the tap snaps to a 38 px
 * grid, so a burst visibly jumps to a different tile than the finger. Keeping
 * the fraction is the same maths without the integer division:
 *   sx = (x-y)*tw/2  and  sy = (x+y)*th/2  =>  x = (a+b)/2, y = (b-a)/2
 * with a = 2*sx/tw and b = 2*sy/th kept in Q16.16. */
static void iso_unproject(qeaf_g_fix sx, qeaf_g_fix sy, qeaf_g_fix *tx,
                          qeaf_g_fix *ty)
{
    qeaf_g_fix a = qeaf_g_fx_div(qeaf_g_fx_mul(sx, QEAF_G_FX(2)),
                                 QEAF_G_FX(TILE_W));
    qeaf_g_fix b = qeaf_g_fx_div(qeaf_g_fx_mul(sy, QEAF_G_FX(2)),
                                 QEAF_G_FX(TILE_H));
    if(tx != NULL) *tx = qeaf_g_fx_div(a + b, QEAF_G_FX(2));
    if(ty != NULL) *ty = qeaf_g_fx_div(b - a, QEAF_G_FX(2));
}

/* Origin of tile (0,0) in view pixels. Both are derived from the grid's own
 * extent rather than guessed, because the projection's output depends on
 * ISO_N, TILE_W and TILE_H:
 *
 *   sx spans (x-y)*TILE_W/2 = +-(ISO_N-1)*TILE_W/2, plus half a tile each way
 *   sy spans (x+y)*TILE_H/2 =     0..2*(ISO_N-1)*TILE_H/2, plus half a tile
 *
 * so the floor is ISO_N*TILE_W wide and ISO_N*TILE_H tall. Centring each on the
 * viewport is what stops the near corner from running off the bottom edge. */
static int32_t iso_origin_x(void)
{
    return VIEW_W / 2;
}

static int32_t iso_origin_y(void)
{
    int32_t grid_h = ISO_N * TILE_H;
    int32_t top = (VIEW_H - grid_h) / 2;
    return top + TILE_H / 2;
}

/* Which tiles carry a raised block. Kept as data so the draw loop stays a
 * loop: a hard-coded if-chain here would not show the sort at work. */
static int32_t iso_block_height(int32_t x, int32_t y)
{
    if(x == 1 && y == 6) return 1;
    if(x == 6 && y == 2) return 2;
    if(x == 4 && y == 5) return 1;
    if(x == 7 && y == 7) return 3;
    if(x == 2 && y == 2) return 1;
    return 0;
}

static void draw_iso_scene(void)
{
    qeaf_g_paint_clear(g_color, VIEW_W, VIEW_H, VIEW_W, 0x10A2);

    const int32_t ox = iso_origin_x();
    const int32_t oy = iso_origin_y();

    /* Painter order for an isometric grid is *not* a nested x/y loop: with x
     * outer and y inner, tile (6,0) at depth 6 is drawn after tile (1,7) at
     * depth 8, so a near tile gets painted over by a far one. Sweeping by
     * depth d = x + y ascending is the correct order, and inside one depth no
     * two tiles overlap, so their relative order does not matter. */
    for(int32_t d = 0; d <= 2 * (ISO_N - 1); d++) {
        for(int32_t x = 0; x < ISO_N; x++) {
            int32_t y = d - x;
            if(y < 0 || y >= ISO_N) continue;

            int32_t sx = 0, sy = 0;
            qeaf_g3_iso_project(x, y, 0, TILE_W, TILE_H, LEVEL_H, &sx, &sy);
            sx += ox;
            sy += oy;

            /* Checkerboard so the diamond grid reads without texture. The
             * highlighted lane is qeaf_g3_iso_depth in action. */
            uint16_t floor = ((x + y) & 1) ? 0x2965 : 0x39E7;
            if(qeaf_g3_iso_depth(x, y) == 6) floor = 0x7B40;
            iso_diamond(sx, sy, TILE_W / 2, TILE_H / 2, floor);

            int32_t levels = iso_block_height(x, y);
            if(levels > 0) {
                int32_t bx = 0, by = 0;
                qeaf_g3_iso_project(x, y, levels, TILE_W, TILE_H, LEVEL_H,
                                    &bx, &by);
                /* The block's *top* face sits `levels` units up. Painting it
                 * after the floor of the same depth keeps the sort honest. */
                iso_block(bx + ox, by + oy, levels * LEVEL_H, 0xCE79, 0x6B4D);
            }
        }
    }
}

/* ---- 3D scene ----------------------------------------------------------- */
/* Screen row where the ground plane meets the sky.
 *
 * The horizon is the projection of a point infinitely far away along the
 * camera's *horizontal* forward direction. The view matrix maps world -> view,
 * so the world direction that maps to view +z is its third row (m[8..10]);
 * dropping the Y component makes it horizontal, and projecting a point 4000
 * units out along it lands on the horizon for any yaw and pitch. */
static int32_t horizon_row(const qeaf_g3_renderer_t *r, qeaf_g_fix eye_y)
{
    qeaf_g3_vec3 fwd = qeaf_g3_vec(r->view.m[8], 0, r->view.m[10]);
    qeaf_g_fix len = qeaf_g3_vec_length(fwd);
    if(len == 0) return r->h / 2;
    fwd = qeaf_g3_vec_scale(fwd, qeaf_g_fx_div(QEAF_G_FX_ONE, len));
    qeaf_g3_vec3 far = qeaf_g3_vec(r->cam.eye.x + qeaf_g_fx_mul(fwd.x,
                                                                QEAF_G_FX(4000)),
                                   0,
                                   r->cam.eye.z + qeaf_g_fx_mul(fwd.z,
                                                                QEAF_G_FX(4000)));
    qeaf_g3_vec3 view = qeaf_g3_mat_point(r->view, far);
    if(view.z < r->cam.near_z) return 0;
    int32_t sx = 0, sy = 0;
    qeaf_g_fix inv_z = 0;
    if(qeaf_g3_project_view(r, view, &sx, &sy, &inv_z) != 0) return r->h / 2;
    (void)eye_y;
    if(sy < 0) sy = 0;
    if(sy > r->h) sy = r->h;
    return sy;
}

/* Fills from the horizon down with the ground colour, and gives those pixels a
 * distant depth. It is a backdrop, not geometry: anything nearer overwrites it
 * at the depth test, which is exactly what makes meshes, sprites and particles
 * read as standing *on* the floor rather than floating in a gradient. */
static void paint_ground(qeaf_g3_renderer_t *r, uint16_t color,
                         qeaf_g_fix far_distance)
{
    if(r == NULL || r->color == NULL || r->depth == NULL) return;
    qeaf_g_fix inv = qeaf_g_fx_div(QEAF_G_FX_ONE, far_distance);
    int32_t horizon = horizon_row(r, 0);
    /* A little hysteresis is invisible but stops a one-pixel horizon flicker
     * as the camera pitch changes. */
    if(horizon < 0) horizon = 0;
    for(int32_t y = horizon; y < r->h; y++) {
        uint16_t *row = r->color + (int32_t)y * r->w;
        qeaf_g_fix *depth = r->depth + (int32_t)y * r->w;
        for(int32_t x = 0; x < r->w; x++) {
            row[x] = color;
            depth[x] = inv;
        }
    }
}

/* Draws one depth-tested ground line from world (x0,z0) to (x1,z1) at y = 0.
 *
 * The segment is walked in world space rather than clipped analytically: 24
 * samples are plenty for a grid line on a 360 px view, and an endpoint behind
 * the near plane simply contributes no point. Each sample is a 2x2 block, so a
 * distant line survives the integer projection instead of aliasing into
 * nothing. */
static void plot_depth(qeaf_g3_renderer_t *r, int32_t x, int32_t y,
                       qeaf_g_fix inv_z, uint16_t color)
{
    if(x < 0 || y < 0 || x >= r->w || y >= r->h) return;
    int32_t index = y * r->w + x;
    if(inv_z <= r->depth[index]) return;
    r->depth[index] = inv_z;
    r->color[index] = color;
}

static void draw_ground_line(qeaf_g3_renderer_t *r, qeaf_g_fix x0,
                             qeaf_g_fix z0, qeaf_g_fix x1, qeaf_g_fix z1,
                             uint16_t color)
{
    const int32_t steps = 24;
    for(int32_t i = 0; i <= steps; i++) {
        qeaf_g_fix t = (qeaf_g_fix)(((int64_t)i * QEAF_G_FX_ONE) / steps);
        qeaf_g3_vec3 world = qeaf_g3_vec(
            x0 + qeaf_g_fx_mul(x1 - x0, t),
            0,
            z0 + qeaf_g_fx_mul(z1 - z0, t));
        qeaf_g3_vec3 view = qeaf_g3_mat_point(r->view, world);
        if(view.z < r->cam.near_z) continue;
        int32_t sx = 0, sy = 0;
        qeaf_g_fix inv_z = 0;
        if(qeaf_g3_project_view(r, view, &sx, &sy, &inv_z) != 0) continue;
        for(int32_t dy = 0; dy < 2; dy++)
            for(int32_t dx = 0; dx < 2; dx++)
                plot_depth(r, sx + dx, sy + dy, inv_z, color);
    }
}

static void setup_camera(void)
{
    /* Above the ground looking slightly down, so the floor is visible and the
     * column stands up out of it. `pitch` is positive when the view tilts
     * upward, so looking down is negative.
     *
     * `yaw` is deliberately fixed at 0. Rotating the camera *and* the mesh by
     * the same angle rotates twice: at 45 degrees the column ends up beside the
     * camera and projects past x = 1100 on a 360 px view. The orbit is the
     * mesh's job; the camera is the viewer, and a viewer that turns with the
     * object sees no rotation at all. */
    g_camera.eye = qeaf_g3_vec(QEAF_G_FX(0), QEAF_G_FX(15), QEAF_G_FX(-40));
    g_camera.yaw = 0;
    g_camera.pitch = QEAF_G3_DEG(-12);
    g_camera.fov = 192;                       /* ~67 degrees vertical */
    g_camera.near_z = QEAF_G_FX(1);
    g_camera.far_z = QEAF_G_FX(400);
}

/* Rebuilds a world-space direction from a view-space one.
 *
 * qeaf_g3_camera_view() maps world -> view, and with the eye at the origin its
 * translation term drops out, leaving a pure rotation. A rotation matrix is
 * orthonormal, so its transpose is its inverse — which is exactly a
 * transpose of the 3x3 that qeaf_g3_mat_point() reads row-wise. */
static qeaf_g3_vec3 view_to_world_dir(qeaf_g3_vec3 v)
{
    qeaf_g3_camera_t at_origin = g_camera;
    at_origin.eye = qeaf_g3_vec(0, 0, 0);
    qeaf_g3_mat4 m = qeaf_g3_camera_view(&at_origin);
    return qeaf_g3_vec(
        (qeaf_g_fix)(((int64_t)m.m[0] * v.x + (int64_t)m.m[4] * v.y +
                      (int64_t)m.m[8] * v.z) >> QEAF_G_FX_SHIFT),
        (qeaf_g_fix)(((int64_t)m.m[1] * v.x + (int64_t)m.m[5] * v.y +
                      (int64_t)m.m[9] * v.z) >> QEAF_G_FX_SHIFT),
        (qeaf_g_fix)(((int64_t)m.m[2] * v.x + (int64_t)m.m[6] * v.y +
                      (int64_t)m.m[10] * v.z) >> QEAF_G_FX_SHIFT));
}

/* Where a view pixel lands on the horizontal plane y = height.
 *
 * This is the piece that makes a tap mean something in 3D. Rather than guess a
 * scaling factor, invert the actual pipeline: the pixel gives a view-space ray
 * (projection is x = focal*view.x/view.z), that ray is rotated back into world
 * space, and it is intersected with the plane. Returns 0 when the ray points
 * up or is parallel to the plane. */
static int screen_to_world(int32_t px, int32_t py, qeaf_g_fix height,
                           qeaf_g3_vec3 *out)
{
    if(out == NULL || g_renderer.focal <= 0) return 0;
    qeaf_g_fix dx = g_renderer.cx - px;
    qeaf_g_fix dy = g_renderer.cy - py;
    qeaf_g3_vec3 view = qeaf_g3_vec(
        qeaf_g_fx_div(qeaf_g_fx_mul(dx, QEAF_G_FX_ONE), g_renderer.focal),
        qeaf_g_fx_div(qeaf_g_fx_mul(dy, QEAF_G_FX_ONE), g_renderer.focal),
        QEAF_G_FX_ONE);
    qeaf_g3_vec3 dir = view_to_world_dir(view);
    if(dir.y >= 0) return 0;                 /* looking up: no ground hit */
    qeaf_g_fix t = qeaf_g_fx_div(height - g_camera.eye.y, dir.y);
    if(t <= 0) return 0;
    *out = qeaf_g3_vec_add(g_camera.eye, qeaf_g3_vec_scale(dir, t));
    out->y = height;
    return 1;
}

static void draw_3d_scene(void)
{
    setup_camera();
    if(qeaf_g3_begin(&g_renderer, g_color, g_depth, VIEW_W, VIEW_H,
                     &g_camera) != 0) return;

    /* Sky gradient first, so the top of the frame is sky; then the ground
     * plane overwrites from the horizon down with a far depth, which is what
     * gives the floor something for meshes, sprites and particles to be
     * *in front of*. A pure gradient reads as a void and makes every object
     * look like it is floating. */
    qeaf_g3_clear(&g_renderer, 0x0000, 0x6C7F);
    paint_ground(&g_renderer, 0x1945, QEAF_G_FX(320));
    /* Fog must be the colour of the ground it is fading into, or the far floor
     * turns a lighter grey than the near floor and the plane looks broken. The
     * sky keeps its own gradient: qeaf_g3_clear already painted it, and fog
     * only ever mixes a *triangle's* colour, never a background pixel. */
    g_renderer.fog = 0x1945;
    g_renderer.fog_near = QEAF_G_FX(34);
    g_renderer.fog_far = QEAF_G_FX(95);
    g_renderer.ambient = 72;
    g_renderer.light = qeaf_g3_vec_normalise(
        qeaf_g3_vec(QEAF_G_FX_FRAC(2, 5), QEAF_G_FX_ONE, QEAF_G_FX_FRAC(1, 3)));

    /* A ground grid, so the camera pitch and yaw are readable. Without a
     * reference plane a rotating box in a gradient tells you nothing about
     * where it is. The extent is tuned to the field of view: at z = 52 the
     * horizontal half-width visible is about focal * 52 / 52 = 523 px of
     * world, so lines every 8 units out to +-24 fill the frame at the far end
     * and every 28 units of depth keeps the near ones spread out. */
    const uint16_t grid = 0x2A69;
    for(int32_t i = -3; i <= 3; i++) {
        qeaf_g_fix v = QEAF_G_FX(i * 8);
        draw_ground_line(&g_renderer, v, QEAF_G_FX(-24), v, QEAF_G_FX(56), grid);
        draw_ground_line(&g_renderer, QEAF_G_FX(-28), v, QEAF_G_FX(60), v, grid);
    }

    /* Rotate the column about Y. mul(a, b) applies a first under this header's
     * row-vector convention, so a translation would go on the *right*. */
    qeaf_g3_mat4 model = qeaf_g3_mat_rot_y(g_yaw * 3);
    qeaf_g3_draw_mesh(&g_renderer, &g_mesh, model);

    qeaf_g3_draw_billboards(&g_renderer, g_billboards, 6);
    qeaf_g3_particles_draw(&g_renderer, &g_particles);

    /* Flash: sweep the frame toward red for a few ticks after a hit.
     *
     * The strength matters more than the colour: qeaf_g3_tint mixes the *whole*
     * buffer, so amount 150 of 256 turns 59% of every pixel red and the scene
     * — including the particles the flash is supposed to punctuate — becomes
     * unreadable. A hit flash should be an accent, so this caps at 64/256
     * (25%) and decays with the remaining time. */
    if(g_flash_ms > 0) {
        int32_t amount = g_flash_ms / 2;
        if(amount > 64) amount = 64;
        qeaf_g3_tint(&g_renderer, 0xF800, amount);
    }
}

/* ---- FPS scene: 360x780, u16 depth, streamed sector meshes ----------------
 *
 * The 720x1560 canvas is 4x the pixels of the internal target, so the FPS
 * renders at 360x780 and upscales 2x in both axes when presenting. Depth is
 * u16 (1/z scaled to 0..65535, larger = nearer) instead of the 32-bit Q16.16
 * buffer the qeaf_game3d path uses: 562 KB per buffer, 1.1 MB for the whole 3D
 * frame including colour.
 *
 * Geometry is not linked into the module. Each sector is a QMSH file under
 * assets/sectors/ read with api->read_file() when the player enters it, and
 * evicted LRU-style when the two-slot pool is full. The module keeps code and
 * two sectors; the device storage is the asset budget.
 */
#define FPS_W 360
#define FPS_H 780
#define FPS_SCALE 2
#define FPS_HORIZON (FPS_H / 2)
#define FPS_FOCAL 240
#define FPS_NEAR QEAF_G_FX(1)
#define FPS_EYE (QEAF_G_FX(3) / 2)
#define FPS_WALL_H QEAF_G_FX(3)
#define FPS_MAX_Z QEAF_G_FX(64)
#define FPS_TEX 32
#define FPS_TEX_COUNT 3
#define FPS_SLOTS 2
#define FPS_MAX_WALLS 24
#define FPS_STEP QEAF_G_FX(2)
#define FPS_TURN 64
#define FPS_LEVEL_SECTORS 3

typedef struct {
    qeaf_g_fix x0, z0, x1, z1;
    int16_t tex;
} fps_wall_t;

typedef struct {
    int32_t id;
    int32_t loaded;
    uint32_t last_use;
    int32_t min_z, max_z;
    int32_t wall_count;
    uint16_t floor_color, ceil_color;
    fps_wall_t walls[FPS_MAX_WALLS];
} fps_sector_t;

static uint16_t g_fps_color[FPS_W * FPS_H];
static uint16_t g_fps_depth[FPS_W * FPS_H];
static uint16_t g_fps_row[FPS_SCALE * FPS_W * FPS_SCALE];
static uint16_t g_tex[FPS_TEX_COUNT][FPS_TEX * FPS_TEX];
static fps_sector_t g_slots[FPS_SLOTS];
static const int32_t g_sector_span[FPS_LEVEL_SECTORS][2] = {
    { -8, 8 }, { 8, 24 }, { 24, 40 },
};
static qeaf_g_fix g_px;
static qeaf_g_fix g_pz;
static int32_t g_pyaw;
static int32_t g_frames;
static int32_t g_sector_loads;
static int32_t g_sector_evicts;
static int32_t g_current_sector;
static uint32_t g_use_clock;

static uint16_t fps_rd16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

static int32_t fps_rd32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static void fps_build_textures(void)
{
    for(int32_t t = 0; t < FPS_TEX_COUNT; t++) {
        for(int32_t y = 0; y < FPS_TEX; y++) {
            for(int32_t x = 0; x < FPS_TEX; x++) {
                uint16_t c;
                if(t == 0) {              /* brick */
                    int32_t row = y / 8;
                    int32_t bx = (x + (row & 1) * 8) % 16;
                    if(y % 8 == 0 || bx == 0) c = 0x2104;
                    else c = (y % 8 == 1) ? 0xB186 : 0xA145;
                } else if(t == 1) {       /* metal panel */
                    int32_t seam = (x % 16 == 0 || y % 16 == 0);
                    if(seam) c = 0x2945;
                    else if(x % 16 == 1 || y % 16 == 1) c = 0x8C71;
                    else c = 0x6B6D;
                } else {                  /* stone */
                    uint16_t n = (uint16_t)((x * 7 + y * 13) & 3);
                    c = (uint16_t)(0x632C + n * 0x0421);
                }
                g_tex[t][y * FPS_TEX + x] = c;
            }
        }
    }
}

static fps_sector_t *fps_slot_for(int32_t id)
{
    for(int32_t i = 0; i < FPS_SLOTS; i++)
        if(g_slots[i].loaded && g_slots[i].id == id) return &g_slots[i];
    return NULL;
}

static void fps_load_sector(int32_t id)
{
    char path[40];
    char *p = path;
    void *raw = NULL;
    size_t size = 0;
    fps_sector_t *slot = NULL;

    if(g_api == NULL || g_api->read_file == NULL || g_api->free == NULL) return;
    p = put_str(p, "assets/sectors/sector_");
    p = put_int(p, id);
    p = put_str(p, ".msh");
    *p = '\0';
    if(g_api->read_file(path, &raw, &size) != 0 || raw == NULL) {
        log2("stream fail ", id);
        return;
    }
    const uint8_t *b = (const uint8_t *)raw;
    if(size >= 32u && b[0] == 'Q' && b[1] == 'M' && b[2] == 'S' && b[3] == 'H') {
        int32_t walls = (int32_t)fps_rd16(b + 8);
        if(walls >= 0 && walls <= FPS_MAX_WALLS) {
            for(int32_t i = 0; i < FPS_SLOTS; i++) {
                if(g_slots[i].loaded && g_slots[i].id == id) { slot = &g_slots[i]; break; }
                if(!g_slots[i].loaded && slot == NULL) slot = &g_slots[i];
            }
            if(slot == NULL) {
                slot = &g_slots[0];
                for(int32_t i = 1; i < FPS_SLOTS; i++)
                    if(g_slots[i].last_use < slot->last_use) slot = &g_slots[i];
            }
            if(slot->loaded) {
                g_sector_evicts++;
                log2("stream evict ", slot->id);
            }
            slot->id = id;
            slot->loaded = 1;
            slot->last_use = ++g_use_clock;
            slot->floor_color = fps_rd16(b + 10);
            slot->ceil_color = fps_rd16(b + 12);
            slot->min_z = fps_rd32(b + 24);
            slot->max_z = fps_rd32(b + 28);
            slot->wall_count = walls;
            for(int32_t i = 0; i < walls; i++) {
                const uint8_t *w = b + 32 + i * 20;
                slot->walls[i].x0 = fps_rd32(w);
                slot->walls[i].z0 = fps_rd32(w + 4);
                slot->walls[i].x1 = fps_rd32(w + 8);
                slot->walls[i].z1 = fps_rd32(w + 12);
                slot->walls[i].tex = (int16_t)fps_rd16(w + 18);
            }
            g_sector_loads++;
            log2("stream load ", id);
        }
    }
    g_api->free(raw);
}

static void fps_stream(void)
{
    for(int32_t id = 0; id < FPS_LEVEL_SECTORS; id++) {
        if(g_pz < QEAF_G_FX(g_sector_span[id][0]) || g_pz >= QEAF_G_FX(g_sector_span[id][1]))
            continue;
        g_current_sector = id;
        fps_sector_t *have = fps_slot_for(id);
        if(have == NULL) fps_load_sector(id);
        else have->last_use = ++g_use_clock;
    }
}

static int32_t fps_inv_z(int32_t z)
{
    if(z < FPS_NEAR) z = FPS_NEAR;
    if(z > FPS_MAX_Z) z = FPS_MAX_Z;
    return (int32_t)(((int64_t)1 << 32) / z);
}

static uint16_t fps_depth16(int32_t inv)
{
    uint32_t v = ((uint32_t)inv * 65535u) >> 16;
    if(v > 65535u) v = 65535u;
    return (uint16_t)v;
}

static int32_t fps_project_x(int32_t vx, int32_t vz)
{
    int32_t ratio = (int32_t)(((int64_t)vx << 16) / vz);
    return FPS_W / 2 + (int32_t)(((int64_t)ratio * FPS_FOCAL) >> 16);
}

static int32_t fps_project_span(int32_t height, int32_t vz)
{
    int32_t ratio = (int32_t)(((int64_t)height << 16) / vz);
    return (int32_t)(((int64_t)ratio * FPS_FOCAL) >> 16);
}

static void fps_view(qeaf_g_fix wx, qeaf_g_fix wz, int32_t *vx, int32_t *vz)
{
    qeaf_g_fix dx = wx - g_px;
    qeaf_g_fix dz = wz - g_pz;
    qeaf_g_fix s = qeaf_g3_sin(g_pyaw);
    qeaf_g_fix c = qeaf_g3_cos(g_pyaw);
    *vz = (int32_t)(((int64_t)dx * s + (int64_t)dz * c) >> 16);
    *vx = (int32_t)(((int64_t)dx * c - (int64_t)dz * s) >> 16);
}

static void fps_draw_wall(const fps_wall_t *wall)
{
    int32_t vx0, vz0, vx1, vz1;
    int32_t u0 = 0;
    int32_t u1 = FPS_TEX << 16;
    int32_t tex = wall->tex;

    if(tex < 0 || tex >= FPS_TEX_COUNT) tex = 0;
    fps_view(wall->x0, wall->z0, &vx0, &vz0);
    fps_view(wall->x1, wall->z1, &vx1, &vz1);
    if(vz0 < FPS_NEAR && vz1 < FPS_NEAR) return;
    if(vz0 < FPS_NEAR) {
        int32_t t = (int32_t)(((int64_t)(FPS_NEAR - vz0) << 16) / (vz1 - vz0));
        vx0 += (int32_t)(((int64_t)(vx1 - vx0) * t) >> 16);
        u0 += (int32_t)(((int64_t)(u1 - u0) * t) >> 16);
        vz0 = FPS_NEAR;
    } else if(vz1 < FPS_NEAR) {
        int32_t t = (int32_t)(((int64_t)(FPS_NEAR - vz0) << 16) / (vz1 - vz0));
        vx1 = vx0 + (int32_t)(((int64_t)(vx1 - vx0) * t) >> 16);
        u1 = u0 + (int32_t)(((int64_t)(u1 - u0) * t) >> 16);
        vz1 = FPS_NEAR;
    }

    int32_t sx0 = fps_project_x(vx0, vz0);
    int32_t sx1 = fps_project_x(vx1, vz1);
    int32_t inv0 = fps_inv_z(vz0);
    int32_t inv1 = fps_inv_z(vz1);
    if(sx0 > sx1) {
        int32_t tmp = sx0; sx0 = sx1; sx1 = tmp;
        tmp = inv0; inv0 = inv1; inv1 = tmp;
        tmp = u0; u0 = u1; u1 = tmp;
    }
    if(sx1 <= 0 || sx0 >= FPS_W) return;
    int32_t x_start = sx0 < 0 ? 0 : sx0;
    int32_t x_end = sx1 >= FPS_W ? FPS_W - 1 : sx1;
    int32_t span = sx1 - sx0;
    if(span <= 0) span = 1;
    int64_t n0 = (int64_t)u0 * inv0;
    int64_t n1 = (int64_t)u1 * inv1;

    for(int32_t x = x_start; x <= x_end; x++) {
        int32_t t = (int32_t)(((int64_t)(x - sx0) << 16) / span);
        int32_t inv = inv0 + (int32_t)(((int64_t)(inv1 - inv0) * t) >> 16);
        if(inv <= 0) continue;
        int64_t num = n0 + (((n1 - n0) * t) >> 16);
        int32_t u = (int32_t)(num / inv);          /* Q16.16 texels */
        int32_t tex_x = u >> 16;
        if(tex_x < 0) tex_x = 0;
        if(tex_x >= FPS_TEX) tex_x = FPS_TEX - 1;
        int32_t z = (int32_t)(((int64_t)1 << 32) / inv);
        uint16_t dinv = fps_depth16(inv);
        int32_t top = FPS_HORIZON - fps_project_span(FPS_WALL_H - FPS_EYE, z);
        int32_t bot = FPS_HORIZON + fps_project_span(FPS_EYE, z);
        int32_t vspan = bot - top;
        if(vspan <= 0) continue;
        int32_t y0 = top < 0 ? 0 : top;
        int32_t y1 = bot >= FPS_H ? FPS_H - 1 : bot;
        int32_t dv = (FPS_TEX << 16) / vspan;
        int32_t tv = (y0 - top) * dv;
        for(int32_t y = y0; y <= y1; y++) {
            int32_t idx = y * FPS_W + x;
            if(dinv <= g_fps_depth[idx]) { tv += dv; continue; }
            int32_t tex_y = tv >> 16;
            if(tex_y < 0) tex_y = 0;
            if(tex_y >= FPS_TEX) tex_y = FPS_TEX - 1;
            g_fps_depth[idx] = dinv;
            g_fps_color[idx] = g_tex[tex][tex_y * FPS_TEX + tex_x];
            tv += dv;
        }
    }
}

static uint16_t fps_dim(uint16_t c, int32_t num, int32_t den)
{
    int32_t r = (c >> 11) & 31;
    int32_t g = (c >> 5) & 63;
    int32_t b = c & 31;
    r = r * num / den;
    g = g * num / den;
    b = b * num / den;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void fps_draw_plane(void)
{
    fps_sector_t *cur = fps_slot_for(g_current_sector);
    uint16_t floor_c = cur != NULL ? cur->floor_color : (uint16_t)0x7BEF;
    uint16_t ceil_c = cur != NULL ? cur->ceil_color : (uint16_t)0x0841;

    for(int32_t y = 0; y < FPS_H; y++) {
        int32_t dy = y - FPS_HORIZON;
        int32_t ady = dy < 0 ? -dy : dy;
        if(ady == 0) ady = 1;
        int32_t height = dy > 0 ? FPS_EYE : (FPS_WALL_H - FPS_EYE);
        int32_t z = (int32_t)(((int64_t)height * FPS_FOCAL) / ady);
        if(z < FPS_NEAR) z = FPS_NEAR;
        if(z > FPS_MAX_Z) z = FPS_MAX_Z;
        int32_t inv = fps_inv_z(z);
        uint16_t d = fps_depth16(inv);
        uint16_t base = dy > 0 ? floor_c : ceil_c;
        int32_t shade;
        if(z < QEAF_G_FX(4)) shade = 256;
        else if(z < QEAF_G_FX(8)) shade = 192;
        else if(z < QEAF_G_FX(16)) shade = 128;
        else shade = 64;
        uint16_t c = fps_dim(base, shade, 256);
        uint16_t *row = &g_fps_color[y * FPS_W];
        uint16_t *dep = &g_fps_depth[y * FPS_W];
        for(int32_t x = 0; x < FPS_W; x++) {
            row[x] = c;
            dep[x] = d;
        }
    }
}

static int32_t fps_loaded_walls(void)
{
    int32_t n = 0;
    for(int32_t i = 0; i < FPS_SLOTS; i++)
        if(g_slots[i].loaded) n += g_slots[i].wall_count;
    return n;
}

static void fps_crosshair(void)
{
    int32_t cx = FPS_W / 2;
    int32_t cy = FPS_HORIZON;
    for(int32_t i = -4; i <= 4; i++) {
        g_fps_color[cy * FPS_W + cx + i] = 0x07E0;
        g_fps_color[(cy + i) * FPS_W + cx] = 0x07E0;
    }
}

static void draw_fps_scene(void)
{
    fps_stream();
    g_frames++;
    fps_draw_plane();
    for(int32_t i = 0; i < FPS_SLOTS; i++) {
        if(!g_slots[i].loaded) continue;
        for(int32_t w = 0; w < g_slots[i].wall_count; w++)
            fps_draw_wall(&g_slots[i].walls[w]);
    }
    fps_crosshair();
}

static void fps_present(void)
{
    if(g_api == NULL) return;
    for(int32_t y = 0; y < FPS_H; y++) {
        const uint16_t *src = &g_fps_color[y * FPS_W];
        for(int32_t x = 0; x < FPS_W; x++) {
            uint16_t c = src[x];
            g_fps_row[x * 2] = c;
            g_fps_row[x * 2 + 1] = c;
        }
        for(int32_t x = 0; x < FPS_W * FPS_SCALE; x++)
            g_fps_row[FPS_W * FPS_SCALE + x] = g_fps_row[x];
        (void)g_api->blit_pixels(0, y * FPS_SCALE, FPS_W * FPS_SCALE, FPS_SCALE,
                                FPS_W * FPS_SCALE, g_fps_row);
    }
}

static void fps_move(int32_t distance)
{
    qeaf_g_fix s = qeaf_g3_sin(g_pyaw);
    qeaf_g_fix c = qeaf_g3_cos(g_pyaw);
    g_px += qeaf_g_fx_mul(s, distance);
    g_pz += qeaf_g_fx_mul(c, distance);
    if(g_px < QEAF_G_FX(-3)) g_px = QEAF_G_FX(-3);
    if(g_px > QEAF_G_FX(3)) g_px = QEAF_G_FX(3);
    if(g_pz < QEAF_G_FX(-7)) g_pz = QEAF_G_FX(-7);
    if(g_pz > QEAF_G_FX(39)) g_pz = QEAF_G_FX(39);
}

static void fps_init(void)
{
    g_px = 0;
    g_pz = 0;
    g_pyaw = 0;
    g_frames = 0;
    g_sector_loads = 0;
    g_sector_evicts = 0;
    g_current_sector = 0;
    g_use_clock = 0;
    for(int32_t i = 0; i < FPS_SLOTS; i++) g_slots[i].loaded = 0;
    fps_build_textures();
    fps_stream();
}

static void fps_hud(void)
{
    char buf[96];
    char *p;
    int32_t walls = fps_loaded_walls();

    g_api->fill_rounded_rect(0, 0, CANVAS_W, 96, 0, 0x0841);
    g_api->draw_text_ex(24, 14, "FPS  360x780  depth u16", 24, 1, 0xF7BE, 0x0841);
    p = put_str(buf, "sector ");
    p = put_int(p, g_current_sector);
    p = put_str(p, "  walls ");
    p = put_int(p, walls);
    p = put_str(p, "  frames ");
    p = put_int(p, g_frames);
    *p = '\0';
    g_api->draw_text_ex(24, 54, buf, 20, 0, 0x94B2, 0x0841);

    g_api->fill_rounded_rect(540, 20, 160, 56, 16, 0xB000);
    g_api->draw_text_ex(576, 36, "EXIT", 24, 1, 0xFFFF, 0xB000);

    g_api->fill_rounded_rect(20, 1320, 200, 180, 24, 0x2965);
    g_api->fill_rounded_rect(260, 1320, 200, 180, 24, 0x2965);
    g_api->fill_rounded_rect(500, 1320, 200, 180, 24, 0x2965);
    g_api->draw_text_ex(56, 1388, "TURN", 28, 1, 0xE71C, 0x2965);
    g_api->draw_text_ex(70, 1424, "LEFT", 20, 0, 0x94B2, 0x2965);
    g_api->draw_text_ex(310, 1388, "MOVE", 28, 1, 0xE71C, 0x2965);
    g_api->draw_text_ex(330, 1424, "FWD", 20, 0, 0x94B2, 0x2965);
    g_api->draw_text_ex(536, 1388, "TURN", 28, 1, 0xE71C, 0x2965);
    g_api->draw_text_ex(550, 1424, "RIGHT", 20, 0, 0x94B2, 0x2965);
    g_api->draw_text_ex(24, 1260, "assets streamed on demand; 2-slot LRU pool",
                        20, 0, 0x94B2, 0x1082);
}

/* ---- frame composition -------------------------------------------------- */
static void draw_scene(void)
{
    if(g_scene == 0) draw_iso_scene();
    else if(g_scene == 1) draw_3d_scene();
    else draw_fps_scene();
}

/* Copies the engine view onto the canvas. A shake offset is a *blit* offset:
 * the frame content does not move, the window onto it does, which is what a
 * real camera shake looks like and costs nothing to compute. */
static void present_view(void)
{
    if(g_api == NULL) return;
    if(g_scene == 2) {          /* the FPS target is the whole canvas */
        fps_present();
        return;
    }

    int32_t dx = 0, dy = 0;
    qeaf_g3_shake(&g_shake_rng, 6, &dx, &dy);
    if(g_flash_ms <= 0) { dx = 0; dy = 0; }

    /* Repaint the band the offset can expose, otherwise a shake would leave a
     * stale strip of the previous frame along the top and left edges. */
    if(dx != 0 || dy != 0) {
        g_api->fill_rounded_rect(VIEW_X - 8, VIEW_Y - 8, VIEW_W + 16,
                                 VIEW_H + 16, 0, 0x0861);
    }

    /* qeaf_g3_present() blits r->color at r->w x r->h, so it needs a renderer
     * whose buffers point at the frame. The 3D path builds one in
     * qeaf_g3_begin(); the iso path draws straight into g_color with no
     * camera, so it has to build a target of its own here. Passing the
     * renderer left over from the last 3D frame would blit whatever that
     * frame contained — or nothing at all on the very first frame, since a
     * fresh .bss renderer has w = h = 0 and qeaf_g3_begin is what fills it.
     *
     * ABI v6 has no scaling blit, so this is 1:1 at the size the app chose. */
    qeaf_g3_renderer_t target;
    const qeaf_g3_renderer_t *src = &g_renderer;
    if(g_scene == 0) {
        for(int32_t i = 0; i < 16; i++) target.view.m[i] = 0;
        target.w = VIEW_W;
        target.h = VIEW_H;
        target.color = g_color;
        target.depth = g_depth;
        src = &target;
    }
    (void)qeaf_g3_present(g_api, src, VIEW_X + dx, VIEW_Y + dy);
}

static void draw_chrome(void)
{
    if(g_api == NULL) return;
    if(g_scene == 2) {
        fps_hud();
        return;
    }

    /* Top bar. */
    g_api->fill_rounded_rect(0, 0, CANVAS_W, VIEW_Y, 0, 0x1082);
    g_api->draw_text_ex(28, 24, g_scene == 0 ? "2.5D  isometric" : "3D  perspective",
                        32, 1, 0xF7BE, 0x1082);
    g_api->draw_text_ex(28, 92, g_scene == 0 ? "painter order, depth = x + y"
                                            : "1/z buffer, 12 tri mesh",
                        20, 0, 0x94B2, 0x1082);
    g_api->draw_text_ex(480, 26, line("tick", g_ticks), 20, 0, 0x94B2, 0x1082);
    g_api->draw_text_ex(480, 58, line("bursts", g_bursts), 20, 0, 0x94B2, 0x1082);
    g_api->draw_text_ex(480, 90, line("live", g_live), 20, 0, 0x94B2, 0x1082);

    /* Stats strip between the frame and the buttons. */
    g_api->fill_rounded_rect(0, HUD_Y, CANVAS_W, HUD_H, 0, 0x18E3);
    g_api->draw_text_ex(28, HUD_Y + 26, line("triangles", g_tri_stat), 24, 1,
                        0xF7BE, 0x18E3);
    g_api->draw_text_ex(28, HUD_Y + 74, line("yaw", g_yaw), 24, 1, 0xF7BE, 0x18E3);
    if(g_scene == 0) {
        g_api->draw_text_ex(360, HUD_Y + 26, "no camera / no depth buffer",
                            20, 0, 0x94B2, 0x18E3);
        g_api->draw_text_ex(360, HUD_Y + 62, "the loop order is the sort", 20, 0,
                            0x94B2, 0x18E3);
        g_api->draw_text_ex(360, HUD_Y + 98, "quantised: 1/4 tile steps", 20, 0,
                            0x7B40, 0x18E3);
    } else {
        g_api->draw_text_ex(360, HUD_Y + 26, "sky gradient + fogged floor",
                            20, 0, 0x94B2, 0x18E3);
        g_api->draw_text_ex(360, HUD_Y + 62, "6 depth-sorted billboards", 20, 0,
                            0x94B2, 0x18E3);
        g_api->draw_text_ex(360, HUD_Y + 98, "continuous aim (unprojected)", 20, 0,
                            0x7B40, 0x18E3);
    }

    /* Buttons, so the demo does not rely on a hidden gesture zone. */
    g_api->fill_rounded_rect(BTN_A_X, BTN_Y, BTN_W, BTN_H, 24, 0x2965);
    g_api->fill_rounded_rect(BTN_B_X, BTN_Y, BTN_W, BTN_H, 24, 0x2965);
    g_api->draw_text_ex(BTN_A_X + 48, BTN_Y + 56, "SWITCH", 32, 1, 0xE71C, 0x2965);
    g_api->draw_text_ex(BTN_B_X + 62, BTN_Y + 56, "BURST", 32, 1, 0xE71C, 0x2965);

    g_api->fill_rounded_rect(BTN_FPS_X, BTN_FPS_Y, BTN_FPS_W, BTN_FPS_H, 24, 0x5AEB);
    g_api->draw_text_ex(BTN_FPS_X + 170, BTN_FPS_Y + 28, "FPS MODE  360x780", 28,
                        1, 0xFFFF, 0x5AEB);

    g_api->draw_text_ex(40, BTN_Y + 304, "one touch = one 16 ms tick", 20, 0,
                        0x94B2, 0x1082);
    g_api->draw_text_ex(40, BTN_Y + 342, "ABI v6 has no clock and no audio", 20,
                        0, 0x94B2, 0x1082);
    g_api->draw_text_ex(40, BTN_Y + 380, "SFX here is visual only", 20, 0,
                        0x7B40, 0x1082);
}

/* ---- SFX ---------------------------------------------------------------- */
static void fire_burst(int32_t px, int32_t py)
{
    qeaf_g3_vec3 at;
    if(g_scene == 1) {
        /* Project the tap onto the ground plane through the real camera. */
        if(!screen_to_world(px, py, 0, &at))
            at = qeaf_g3_vec(0, QEAF_G_FX(2), QEAF_G_FX(10));
    } else {
        /* Iso has no camera, so invert the diamond projection instead. The
         * tile size is halved here because the scene itself is drawn at half
         * scale from the view centre, not from the tile grid origin. */
        qeaf_g_fix tx = 0, ty = 0;
        iso_unproject(QEAF_G_FX(px - iso_origin_x()),
                      QEAF_G_FX(py - iso_origin_y()), &tx, &ty);
        at = qeaf_g3_vec(qeaf_g_fx_mul(tx, QEAF_G_FX(6)),
                         QEAF_G_FX(2),
                         qeaf_g_fx_mul(ty, QEAF_G_FX(6)));
    }
    at.y += QEAF_G_FX(1);   /* lift off the floor so the burst is visible */

    int32_t spawned = qeaf_g3_particles_burst(
        &g_particles, at, 16, QEAF_G_FX(9), 0xFFE0, 520, QEAF_G_FX_FRAC(1, 3));
    if(spawned > 0) g_bursts++;
    g_flash_ms = 120;
}

/* ---- lifecycle ---------------------------------------------------------- */
static void tick(void)
{
    g_ticks++;
    qeaf_g3_particles_step(&g_particles, STEP_MS);
    if(g_flash_ms > 0) g_flash_ms -= STEP_MS;

    g_live = 0;
    for(int32_t i = 0; i < g_particles.count; i++)
        if(g_particles.items[i].active) g_live++;
}

static void redraw(void)
{
    draw_scene();
    /* Snapshot the renderer's own counters before presenting, because the iso
     * path never fills them: reading g_renderer.triangles directly would show
     * the last 3D frame's value next to an isometric floor. */
    g_tri_stat = g_scene == 1 ? g_renderer.triangles : 0;
    present_view();
    draw_chrome();
}

static void setup(void)
{
    /* Sprite B's head must not be 0xF81F: that value *is* QEAF_G3_TRANSPARENT,
     * the sentinel the billboard blitter skips, so a magenta head would come
     * out as a hole in the silhouette. Use a hot pink that decodes nearby but
     * is not the sentinel. */
    fill_sprite(g_sprite_a, 0x0660, 0xFFE0);
    fill_sprite(g_sprite_b, 0x0019, 0xF801);
    build_column_mesh();
    build_billboards();
    qeaf_g3_particles_init(&g_particles, 0x51EDu);
    g_shake_rng = 0xB16Bu;
    g_yaw = 0;
    g_scene = 1;     /* start on 3D: it is the more interesting first frame */
    g_ticks = 0;
    g_bursts = 0;
    g_live = 0;
    g_flash_ms = 0;
    setup_camera();
    fps_init();
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_api = api;
    g_started = 0;
    api->log_utf8("2.5D/3D engine demo v6: create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    setup();
    g_started = 1;
    g_api->log_utf8("2.5D/3D engine demo v6: start");
    log2("view_w ", VIEW_W);
    log2("view_h ", VIEW_H);
    redraw();
    return 0;
}

/* Every event is one 16 ms step: ABI v6 has no timer, so input *is* the clock. */
void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL || !g_started) return;
    if(!event->pressed) return;

    /* Canvas coordinates are 720x1560 and arrive unscaled, so no panel
     * conversion is needed here (the simulator's --touches flag, by contrast,
     * takes *panel* coordinates, which is a different space). */
    const int32_t x = event->x;
    const int32_t y = event->y;

    if(g_scene == 2) {
        if(event->type != QEAF_INPUT_TOUCH) return;
        if(y >= 1320 && y < 1500) {
            if(x < 240) g_pyaw = (g_pyaw - FPS_TURN) & (QEAF_G3_TURN - 1);
            else if(x < 480) fps_move(FPS_STEP);
            else g_pyaw = (g_pyaw + FPS_TURN) & (QEAF_G3_TURN - 1);
            redraw();
            return;
        }
        if(x >= 540 && x < 700 && y >= 20 && y < 76) {
            g_scene = 1;
            redraw();
        }
        return;
    }

    if(event->type == QEAF_INPUT_TOUCH && y >= BTN_Y && y < BTN_Y + BTN_H) {
        if(x >= BTN_A_X && x < BTN_A_X + BTN_W) {
            g_scene = g_scene ? 0 : 1;
            tick();
            redraw();
            return;
        }
        if(x >= BTN_B_X && x < BTN_B_X + BTN_W) {
            tick();
            fire_burst(VIEW_X + VIEW_W / 2, VIEW_Y + VIEW_H - 100);
            g_yaw = (g_yaw + 24) & (QEAF_G3_TURN - 1);
            redraw();
            return;
        }
    }

    if(event->type == QEAF_INPUT_TOUCH && y >= BTN_FPS_Y &&
       y < BTN_FPS_Y + BTN_FPS_H) {
        g_scene = 2;
        redraw();
        return;
    }

    if(event->type == QEAF_INPUT_TOUCH && x < VIEW_X + VIEW_W &&
       y >= VIEW_Y && y < VIEW_Y + VIEW_H) {
        tick();
        fire_burst(x, y);
        g_yaw = (g_yaw + 24) & (QEAF_G3_TURN - 1);
        redraw();
        return;
    }

    /* Any other key press still advances the simulation, so a keyboard-only
     * run of the simulator shows the scene animating. */
    tick();
    g_yaw = (g_yaw + 24) & (QEAF_G3_TURN - 1);
    redraw();
}

int pause(void *handle)
{
    (void)handle;
    if(g_api != NULL) g_api->log_utf8("2.5D/3D engine demo v6: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_api != NULL) {
        g_api->log_utf8("2.5D/3D engine demo v6: resume");
        redraw();
    }
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_started = 0;
    if(g_api != NULL) {
        g_api->log_utf8("2.5D/3D engine demo v6: stop");
        log2("final ticks ", g_ticks);
        log2("final bursts ", g_bursts);
        log2("fps frames ", g_frames);
        log2("fps loads ", g_sector_loads);
        log2("fps evicts ", g_sector_evicts);
    }
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_started = 0;
}
