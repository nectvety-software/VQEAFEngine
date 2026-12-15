/* Furry Guardian: Siege Camp — native vertical slice.
 *
 * Ported from the Android WebView/Three.js game as a QEAPP native app.  The
 * original uses WebGL, DOM/CSS, WebAudio and Start.io ads; ABI v6 has none of
 * those.  This slice keeps the playable core: a guardian, three camp lanes,
 * waves of enemies, an attack, gate/core HP, coins/meat and visual SFX.
 *
 * Rendering is the software 3D path in qeaf_game3d.h:
 *   - perspective camera and 1/z depth buffer;
 *   - a box mesh for the gate;
 *   - RGB565 billboards for the guardian and enemies;
 *   - procedural sprites (no PNG/GLB decoder in ABI v6).
 *
 * This is a reimplementation, not an automatic APK conversion.  The original
 * GLB is not loaded at runtime; the flat-shaded gate and billboards are the
 * native stand-ins.
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"

#define STEP_MS 16
#define CANVAS_W 720
#define CANVAS_H 1560

#define VIEW_X 0
#define VIEW_Y 160
#define VIEW_W 720
#define VIEW_H 760

#define HUD_Y 920
#define JOY_CX 160
#define JOY_CY 1390
#define JOY_R 100
#define ATTACK_X 500
#define ATTACK_Y 1320
#define ATTACK_W 180
#define ATTACK_H 150

#define MAX_ENEMIES 8
#define MAX_BBS 10

static uint16_t g_color[VIEW_W * VIEW_H];
static qeaf_g_fix g_depth[VIEW_W * VIEW_H];

static qeaf_g3_renderer_t g_renderer;
static qeaf_g3_camera_t g_camera;
static qeaf_g3_particles_t g_particles;
static qeaf_g3_billboard_t g_bbs[MAX_BBS];

static qeaf_g3_vertex_t g_gate_v[8];
static qeaf_g3_tri_t g_gate_t[12];
static qeaf_g3_mesh_t g_gate_mesh;

#define SPR_W 16
#define SPR_H 24
static uint16_t g_guardian_px[SPR_W * SPR_H];
static uint16_t g_enemy_px[SPR_W * SPR_H];

static const qeaf_app_api_v6 *g_api;
static qeaf_g_input_t g_input;
static qeaf_g_joystick_t g_joy;
static qeaf_rect_t g_attack_rect;

typedef struct {
    qeaf_g3_vec3 pos;
    int32_t hp;
    int32_t alive;
    int32_t attack_cd;
} enemy_t;

static enemy_t g_enemies[MAX_ENEMIES];

static qeaf_g3_vec3 g_player;
static int32_t g_started;
static int32_t g_over;
static int32_t g_ticks;
static int32_t g_wave;
static int32_t g_spawn_left;
static int32_t g_wave_delay;
static int32_t g_coins;
static int32_t g_meat;
static int32_t g_kills;
static int32_t g_core_hp;
static int32_t g_guardian_hp;
static int32_t g_attacks;

static char g_line[96];

/* ---- tiny strings -------------------------------------------------------- */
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
    if(value == 0) { *p++ = '0'; return p; }
    while(value > 0 && n < 12) {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static void log1(const char *a, int32_t v)
{
    char *p = g_line;
    p = put_str(p, a);
    p = put_int(p, v);
    *p = '\0';
    if(g_api != NULL) g_api->log_utf8(g_line);
}

static void log2(const char *a, int32_t v, const char *b, int32_t v2)
{
    char *p = g_line;
    p = put_str(p, a);
    p = put_int(p, v);
    p = put_str(p, b);
    p = put_int(p, v2);
    *p = '\0';
    if(g_api != NULL) g_api->log_utf8(g_line);
}

/* ---- vectors ------------------------------------------------------------- */
static qeaf_g3_vec3 vec3(qeaf_g_fix x, qeaf_g_fix y, qeaf_g_fix z)
{
    return qeaf_g3_vec(x, y, z);
}

static void set_pos(qeaf_g3_vec3 *v, qeaf_g_fix x, qeaf_g_fix y, qeaf_g_fix z)
{
    v->x = x;
    v->y = y;
    v->z = z;
}

static qeaf_g_fix fx_clamp(qeaf_g_fix v, qeaf_g_fix lo, qeaf_g_fix hi)
{
    if(v < lo) return lo;
    if(v > hi) return hi;
    return v;
}

/* ---- procedural sprites -------------------------------------------------- */
static void make_sprite(uint16_t *sheet, uint16_t body, uint16_t accent)
{
    for(int32_t y = 0; y < SPR_H; y++) {
        for(int32_t x = 0; x < SPR_W; x++) {
            uint16_t color = QEAF_G3_TRANSPARENT;
            int32_t hx = x - SPR_W / 2;
            int32_t hy = y - 4;
            if(hx * hx + hy * hy <= 8) color = accent;
            else if(y >= 9 && y < 19 && x >= 4 && x < 12) color = body;
            else if(y >= 19 && (x == 6 || x == 9)) color = body;
            sheet[y * SPR_W + x] = color;
        }
    }
}

/* ---- gate mesh ----------------------------------------------------------- */
static void build_gate(void)
{
    const uint16_t face = QEAF_MD_RGB565(116, 84, 58);
    const uint16_t rim = QEAF_MD_RGB565(188, 160, 116);
    const qeaf_g_fix x0 = QEAF_G_FX(-4), x1 = QEAF_G_FX(4);
    const qeaf_g_fix z0 = QEAF_G_FX(-9), z1 = QEAF_G_FX(-5);
    const qeaf_g_fix y0 = 0, y1 = QEAF_G_FX(8);

    set_pos(&g_gate_v[0].pos, x0, y0, z0); g_gate_v[0].color = face;
    set_pos(&g_gate_v[1].pos, x1, y0, z0); g_gate_v[1].color = face;
    set_pos(&g_gate_v[2].pos, x1, y0, z1); g_gate_v[2].color = face;
    set_pos(&g_gate_v[3].pos, x0, y0, z1); g_gate_v[3].color = face;
    set_pos(&g_gate_v[4].pos, x0, y1, z0); g_gate_v[4].color = rim;
    set_pos(&g_gate_v[5].pos, x1, y1, z0); g_gate_v[5].color = rim;
    set_pos(&g_gate_v[6].pos, x1, y1, z1); g_gate_v[6].color = rim;
    set_pos(&g_gate_v[7].pos, x0, y1, z1); g_gate_v[7].color = rim;

    static const int32_t tri[12][3] = {
        {0,1,5}, {0,5,4}, {1,2,6}, {1,6,5},
        {2,3,7}, {2,7,6}, {3,0,4}, {3,4,7},
        {4,5,6}, {4,6,7}, {0,2,1}, {0,3,2},
    };
    for(int32_t i = 0; i < 12; i++) {
        g_gate_t[i].a = tri[i][0];
        g_gate_t[i].b = tri[i][1];
        g_gate_t[i].c = tri[i][2];
    }
    g_gate_mesh.vertices = g_gate_v;
    g_gate_mesh.vertex_count = 8;
    g_gate_mesh.triangles = g_gate_t;
    g_gate_mesh.triangle_count = 12;
}

/* ---- camera / ground ----------------------------------------------------- */
static void setup_camera(void)
{
    g_camera.eye.x = 0;
    g_camera.eye.y = QEAF_G_FX(15);
    g_camera.eye.z = QEAF_G_FX(-40);
    g_camera.yaw = 0;
    g_camera.pitch = QEAF_G3_DEG(-12);
    g_camera.fov = 192;
    g_camera.near_z = QEAF_G_FX(1);
    g_camera.far_z = QEAF_G_FX(300);
}

static int32_t horizon_row(const qeaf_g3_renderer_t *r)
{
    qeaf_g3_vec3 fwd = vec3(r->view.m[8], 0, r->view.m[10]);
    qeaf_g_fix len = qeaf_g3_vec_length(fwd);
    if(len == 0) return r->h / 2;
    fwd = qeaf_g3_vec_scale(fwd, qeaf_g_fx_div(QEAF_G_FX_ONE, len));
    qeaf_g3_vec3 far = vec3(r->cam.eye.x + qeaf_g_fx_mul(fwd.x,
                                                         QEAF_G_FX(4000)),
                            0,
                            r->cam.eye.z + qeaf_g_fx_mul(fwd.z,
                                                         QEAF_G_FX(4000)));
    qeaf_g3_vec3 view = qeaf_g3_mat_point(r->view, far);
    if(view.z < r->cam.near_z) return 0;
    int32_t sx = 0, sy = 0;
    qeaf_g_fix inv_z = 0;
    if(qeaf_g3_project_view(r, view, &sx, &sy, &inv_z) != 0) return r->h / 2;
    if(sy < 0) sy = 0;
    if(sy > r->h) sy = r->h;
    return sy;
}

static void paint_ground(qeaf_g3_renderer_t *r, uint16_t color,
                         qeaf_g_fix far_distance)
{
    qeaf_g_fix inv = qeaf_g_fx_div(QEAF_G_FX_ONE, far_distance);
    int32_t horizon = horizon_row(r);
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

static void plot_depth(qeaf_g3_renderer_t *r, int32_t x, int32_t y,
                       qeaf_g_fix inv_z, uint16_t color)
{
    if(x < 0 || y < 0 || x >= r->w || y >= r->h) return;
    int32_t index = y * r->w + x;
    if(inv_z <= r->depth[index]) return;
    r->depth[index] = inv_z;
    r->color[index] = color;
}

static void ground_line(qeaf_g3_renderer_t *r, qeaf_g_fix x0, qeaf_g_fix z0,
                        qeaf_g_fix x1, qeaf_g_fix z1, uint16_t color)
{
    const int32_t steps = 24;
    for(int32_t i = 0; i <= steps; i++) {
        qeaf_g_fix t = (qeaf_g_fix)(((int64_t)i * QEAF_G_FX_ONE) / steps);
        qeaf_g3_vec3 world = vec3(x0 + qeaf_g_fx_mul(x1 - x0, t), 0,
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

/* ---- game state ---------------------------------------------------------- */
static int32_t alive_count(void)
{
    int32_t n = 0;
    for(int32_t i = 0; i < MAX_ENEMIES; i++)
        if(g_enemies[i].alive) n++;
    return n;
}

static void spawn_enemy(void)
{
    for(int32_t i = 0; i < MAX_ENEMIES; i++) {
        if(g_enemies[i].alive) continue;
        g_enemies[i].alive = 1;
        g_enemies[i].hp = 70;
        g_enemies[i].attack_cd = 12;
        set_pos(&g_enemies[i].pos,
                (qeaf_g_fix)(((i % 3) - 1) * QEAF_G_FX(4)),
                0, QEAF_G_FX(18));
        return;
    }
}

static void begin_wave(void)
{
    g_spawn_left = 2 + g_wave;
    g_wave_delay = 0;
    log2("furry: wave=", g_wave, " enemies=", g_spawn_left);
}

static void attack(void)
{
    int32_t hits = 0;
    g_attacks++;
    for(int32_t i = 0; i < MAX_ENEMIES; i++) {
        if(!g_enemies[i].alive) continue;
        qeaf_g3_vec3 d = qeaf_g3_vec_sub(g_enemies[i].pos, g_player);
        qeaf_g_fix dist = qeaf_g3_vec_length(d);
        if(dist > QEAF_G_FX(9)) continue;
        hits++;
        g_enemies[i].hp -= 40;
        (void)qeaf_g3_particles_burst(&g_particles,
                                      g_enemies[i].pos, 8,
                                      QEAF_G_FX(8),
                                      QEAF_MD_RGB565(255, 196, 64),
                                      260, QEAF_G_FX_FRAC(1, 4));
        if(g_enemies[i].hp <= 0) {
            g_enemies[i].alive = 0;
            g_coins++;
            g_meat++;
            g_kills++;
            log2("furry: kill=", g_kills, " coins=", g_coins);
        }
    }
    if(hits == 0) log1("furry: attack miss", 0);
    else log1("furry: attack hits=", hits);
}

static void tick_game(void)
{
    if(g_over) return;
    g_ticks++;

    int32_t ax = qeaf_g_joystick_axis_x(&g_joy);
    int32_t ay = qeaf_g_joystick_axis_y(&g_joy);
    if(ax < -1000) ax = -1000;
    if(ax > 1000) ax = 1000;
    if(ay < -1000) ay = -1000;
    if(ay > 1000) ay = 1000;
    qeaf_g_fix step = QEAF_G_FX_FRAC(1, 8);
    g_player.x = fx_clamp(g_player.x + (qeaf_g_fix)(((int64_t)step * ax) / 1000),
                          QEAF_G_FX(-12), QEAF_G_FX(12));
    g_player.z = fx_clamp(g_player.z + (qeaf_g_fix)(((int64_t)step * ay) / 1000),
                          QEAF_G_FX(-2), QEAF_G_FX(18));

    if(g_spawn_left > 0 && (g_ticks % 24) == 0) {
        spawn_enemy();
        g_spawn_left--;
    }

    for(int32_t i = 0; i < MAX_ENEMIES; i++) {
        enemy_t *e = &g_enemies[i];
        if(!e->alive) continue;
        qeaf_g3_vec3 to_core = qeaf_g3_vec_sub(vec3(0, 0, QEAF_G_FX(-6)), e->pos);
        qeaf_g_fix dist = qeaf_g3_vec_length(to_core);
        if(dist > QEAF_G_FX(3)) {
            qeaf_g3_vec3 dir = qeaf_g3_vec_normalise(to_core);
            qeaf_g_fix speed = QEAF_G_FX_FRAC(1, 24);
            e->pos.x += qeaf_g_fx_mul(dir.x, speed);
            e->pos.z += qeaf_g_fx_mul(dir.z, speed);
        } else {
            e->attack_cd--;
            if(e->attack_cd <= 0) {
                e->attack_cd = 20;
                g_core_hp--;
                g_guardian_hp--;
                log1("furry: core hp=", g_core_hp);
            }
        }
    }

    if(alive_count() == 0 && g_spawn_left == 0) {
        if(g_wave_delay == 0) g_wave_delay = 30;
        else if(--g_wave_delay == 0) {
            g_wave++;
            begin_wave();
        }
    }

    qeaf_g3_particles_step(&g_particles, STEP_MS);
    if(g_core_hp <= 0 || g_guardian_hp <= 0) {
        g_over = 1;
        log1("furry: camp lost wave=", g_wave);
    }
}

/* ---- drawing ------------------------------------------------------------- */
static void draw_bar(const qeaf_app_api_v6 *api, int32_t x, int32_t y,
                     int32_t w, int32_t h, int32_t value, int32_t max,
                     uint16_t color)
{
    if(max <= 0) max = 1;
    if(value < 0) value = 0;
    if(value > max) value = max;
    (void)api->fill_rounded_rect(x, y, w, h, h / 2, QEAF_MD_OUTLINE);
    int32_t fill = w * value / max;
    if(fill < h) fill = h;
    (void)api->fill_rounded_rect(x, y, fill, h, h / 2, color);
}

static void draw_scene(void)
{
    if(g_api == NULL) return;
    if(qeaf_g3_begin(&g_renderer, g_color, g_depth, VIEW_W, VIEW_H,
                     &g_camera) != 0) return;

    qeaf_g3_clear(&g_renderer, 0x0000, QEAF_MD_RGB565(34, 72, 54));
    paint_ground(&g_renderer, QEAF_MD_RGB565(44, 108, 72),
                 QEAF_G_FX(260));
    g_renderer.fog = QEAF_MD_RGB565(44, 108, 72);
    g_renderer.fog_near = QEAF_G_FX(28);
    g_renderer.fog_far = QEAF_G_FX(90);
    g_renderer.light = qeaf_g3_vec_normalise(
        vec3(QEAF_G_FX_FRAC(2, 5), QEAF_G_FX_ONE, QEAF_G_FX_FRAC(1, 3)));

    const uint16_t grid = QEAF_MD_RGB565(58, 130, 86);
    for(int32_t i = -3; i <= 3; i++) {
        qeaf_g_fix v = QEAF_G_FX(i * 8);
        ground_line(&g_renderer, v, QEAF_G_FX(-20), v, QEAF_G_FX(30), grid);
        ground_line(&g_renderer, QEAF_G_FX(-18), v, QEAF_G_FX(18), v, grid);
    }

    qeaf_g3_draw_mesh(&g_renderer, &g_gate_mesh, qeaf_g3_mat_identity());

    int32_t n = 0;
    qeaf_g3_billboard_t *b = &g_bbs[n++];
    set_pos(&b->pos, g_player.x, 0, g_player.z);
    b->pixels = g_guardian_px;
    b->src_w = SPR_W;
    b->src_h = SPR_H;
    b->src_stride = 0;
    b->width = QEAF_G_FX(5);
    b->lift = 0;
    b->tint = 0;
    b->tint_amount = 0;

    for(int32_t i = 0; i < MAX_ENEMIES && n < MAX_BBS; i++) {
        if(!g_enemies[i].alive) continue;
        b = &g_bbs[n++];
        set_pos(&b->pos, g_enemies[i].pos.x, 0, g_enemies[i].pos.z);
        b->pixels = g_enemy_px;
        b->src_w = SPR_W;
        b->src_h = SPR_H;
        b->src_stride = 0;
        b->width = QEAF_G_FX(4);
        b->lift = 0;
        b->tint = 0;
        b->tint_amount = 0;
    }
    qeaf_g3_draw_billboards(&g_renderer, g_bbs, n);
    qeaf_g3_particles_draw(&g_renderer, &g_particles);
    (void)qeaf_g3_present(g_api, &g_renderer, VIEW_X, VIEW_Y);
}

static void draw_hud(void)
{
    const qeaf_app_api_v6 *api = g_api;
    if(api == NULL) return;

    qeaf_md_app_bar(api, VIEW_Y, "FURRY GUARDIAN", "SIEGE CAMP / NATIVE SLICE");

    (void)api->fill_rounded_rect(0, HUD_Y, CANVAS_W, CANVAS_H - HUD_Y, 0,
                                 QEAF_MD_BACKGROUND);

    char line[64];
    char *p = put_str(line, "WAVE ");
    p = put_int(p, g_wave);
    p = put_str(p, "   COINS ");
    p = put_int(p, g_coins);
    p = put_str(p, "   MEAT ");
    p = put_int(p, g_meat);
    *p = '\0';
    qeaf_md_text(api, 24, HUD_Y + 16, line, QEAF_TEXT_SIZE_LABEL,
                 QEAF_TEXT_WEIGHT_BOLD, QEAF_MD_ON_SURFACE,
                 QEAF_MD_BACKGROUND);

    qeaf_md_text(api, 24, HUD_Y + 58, "GUARDIAN", QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT,
                 QEAF_MD_BACKGROUND);
    draw_bar(api, 150, HUD_Y + 58, 330, 24, g_guardian_hp, 100,
             QEAF_MD_SUCCESS);
    qeaf_md_text(api, 496, HUD_Y + 58, "CORE", QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT,
                 QEAF_MD_BACKGROUND);
    draw_bar(api, 560, HUD_Y + 58, 136, 24, g_core_hp, 100,
             QEAF_MD_ERROR);

    p = put_str(line, "KILLS ");
    p = put_int(p, g_kills);
    p = put_str(p, "   ATTACKS ");
    p = put_int(p, g_attacks);
    if(g_over) p = put_str(p, "   CAMP LOST");
    *p = '\0';
    qeaf_md_text(api, 24, HUD_Y + 98, line, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT,
                 QEAF_MD_BACKGROUND);

    qeaf_g_joystick_draw(api, &g_joy, &g_input);
    qeaf_g_button_draw(api, g_attack_rect, "ATTACK",
                       qeaf_g_input_held_in(&g_input, g_attack_rect));
}

static void draw_all(void)
{
    if(g_api == NULL) return;
    (void)g_api->fill_rounded_rect(0, 0, CANVAS_W, CANVAS_H, 0,
                                   QEAF_MD_BACKGROUND);
    draw_scene();
    draw_hud();
}

/* ---- lifecycle ----------------------------------------------------------- */
static void reset_game(void)
{
    for(int32_t i = 0; i < MAX_ENEMIES; i++) {
        g_enemies[i].alive = 0;
        g_enemies[i].hp = 0;
        g_enemies[i].attack_cd = 0;
        set_pos(&g_enemies[i].pos, 0, 0, 0);
    }
    set_pos(&g_player, 0, 0, QEAF_G_FX(8));
    g_started = 1;
    g_over = 0;
    g_ticks = 0;
    g_wave = 1;
    g_spawn_left = 0;
    g_wave_delay = 0;
    g_coins = 0;
    g_meat = 0;
    g_kills = 0;
    g_core_hp = 100;
    g_guardian_hp = 100;
    g_attacks = 0;
    begin_wave();
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_api = api;
    g_started = 0;
    api->log_utf8("furry: create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;

    make_sprite(g_guardian_px, QEAF_MD_RGB565(240, 144, 48),
                QEAF_MD_RGB565(255, 220, 160));
    make_sprite(g_enemy_px, QEAF_MD_RGB565(150, 52, 48),
                QEAF_MD_RGB565(230, 150, 130));
    build_gate();
    setup_camera();
    qeaf_g3_particles_init(&g_particles, 0xF00Du);
    qeaf_g_joystick_layout(&g_joy, JOY_CX, JOY_CY, JOY_R);
    g_attack_rect = qeaf_g_rect(ATTACK_X, ATTACK_Y, ATTACK_W, ATTACK_H);
    reset_game();
    log2("furry: start wave=", g_wave, " core=", g_core_hp);
    draw_all();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL || event->type != QEAF_INPUT_TOUCH) return;

    qeaf_g_input_begin(&g_input);
    if(!qeaf_g_input_feed(&g_input, event)) return;

    qeaf_g_joystick_update(&g_joy, &g_input);
    if(qeaf_g_input_pressed_in(&g_input, g_attack_rect)) attack();
    tick_game();
    draw_all();
}

int pause(void *handle)
{
    (void)handle;
    if(g_api) g_api->log_utf8("furry: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_api) g_api->log_utf8("furry: resume");
    draw_all();
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    if(g_api) {
        g_api->log_utf8("furry: stop");
        log2("furry: final wave=", g_wave, " coins=", g_coins);
        log1("furry: final core=", g_core_hp);
    }
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_started = 0;
}
