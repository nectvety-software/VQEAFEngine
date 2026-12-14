/* VQEAF Gamepad landscape demo — a full-screen side-scrolling platformer.
 *
 * The OS reads `"orientation": "landscape"` from the manifest, rotates the
 * display and gives the module a 1560x720 logical canvas. The ABI v6 table is
 * unchanged; only the canvas dimensions differ.
 *
 * What it demonstrates:
 *   - no app bar, no title bar and no control shelf: the world uses the whole
 *     landscape canvas, with a floating analog joystick and jump button on top
 *   - a procedural tileset and sprite sheets painted at startup, because a
 *     .qen can neither decode a PNG nor allocate
 *   - a 48x12 tile world scrolled by a camera with a 1560 px window
 *   - gravity, tile collision and a jump that only fires when grounded
 *   - a six-frame spinning coin, four-frame walk cycle, and mirrored art
 *   - visual SFX (dust on jump, sparkle on coin) because ABI v6 has no audio
 *   - a simulated clock: there is no now_ms() in ABI v6, so every input event
 *     is one 16 ms tick
 *
 * Freestanding position-independent code: no libc, no syscall, no hardware.
 * All OS access goes through the qeaf_app_api_v6 table passed to create().
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"

/* Fixed simulation step. A real engine would read this from the host; ABI v6
 * has no clock, so the app defines the cadence and advances one step per input
 * event. 16 ms matches the 60 Hz the panel is driven at. */
#define STEP_MS 16

#define WORLD_COLS 48
#define WORLD_ROWS 12
#define TILE_PX    64
#define CANVAS_W   1560
#define CANVAS_H   720

/* Full-screen game: no HUD strip and no control shelf. The viewport is the
 * whole canvas; the joystick/button/FX are overlays drawn after the world. */
#define VIEW_H     CANVAS_H

#define TILE_GROUND 1
#define TILE_BLOCK  2
#define TILE_CRATE  3
#define TILE_DECOR  4

/* ---- static storage ------------------------------------------------------
 * A .qen has no heap. Every buffer is a file-scope array, so the linker turns
 * it into .bss (zero-filled by the loader) and the module stays small. */
static uint8_t g_tiles[WORLD_COLS * WORLD_ROWS];

static uint16_t g_tile_px[256 * 64];      /* 4 frames of 64x64 */
static uint16_t g_player_px[192 * 64];    /* 4 frames of 48x64 */
static uint16_t g_player_flip[192 * 64];  /* mirrored copy of the same sheet */
static uint16_t g_coin_px[192 * 32];      /* 6 frames of 32x32 */

static qeaf_g_atlas_t g_tileset;
static qeaf_g_atlas_t g_player;
static qeaf_g_atlas_t g_player_mirror;
static qeaf_g_atlas_t g_coin;

static qeaf_g_tilemap_t g_map;
static qeaf_g_scene_t g_scene;
static qeaf_game_t g_game;

/* Analog stick comes from qeaf_game.h; no game-local copy. */
static qeaf_g_joystick_t g_joy;
static qeaf_rect_t g_jump_button;

/* Visual-only SFX. ABI v6 has no audio entry; the shared header supplies the
 * fixed particle pool for jumps and coin pickups. */
static qeaf_g_particles_t g_fx;
static int32_t g_sfx_dust;
static int32_t g_sfx_coin;

static qeaf_g_entity_t *g_player_ent;
static qeaf_g_clip_t g_clip_idle;
static qeaf_g_clip_t g_clip_walk;
static qeaf_g_clip_t g_clip_jump;
static qeaf_g_clip_t g_clip_coin;

static int32_t g_coins;
static int32_t g_coins_total;
static int32_t g_jumps;
static int32_t g_started;

/* ---- tiny string builder (no libc sprintf) ------------------------------- */
static char g_line[112];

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

/* Emits one line through the runtime log. The simulator echoes these to stdout,
 * which is how a headless run proves what the game did. */
static void log2(const char *a, int32_t b)
{
    char *p = g_line;
    p = put_str(p, a);
    p = put_int(p, b);
    *p = '\0';
    g_game.api->log_utf8(g_line);
}

static void log3(const char *a, int32_t b, const char *c, int32_t d)
{
    char *p = g_line;
    p = put_str(p, a);
    p = put_int(p, b);
    p = put_str(p, c);
    p = put_int(p, d);
    *p = '\0';
    g_game.api->log_utf8(g_line);
}

/* ---- procedural art ------------------------------------------------------
 * Every sprite below is rasterised once at startup. Doing it here rather than
 * in .rodata keeps this file readable and proves that a game with no art
 * pipeline at all can still show something. */
static void paint_tiles(void)
{
    qeaf_g_paint_clear(g_tile_px, 256, 64, 256, 0);

    /* Frame 0 — grass-topped earth. */
    uint16_t grass_dark = QEAF_MD_RGB565(46, 125, 50);
    uint16_t grass = QEAF_MD_RGB565(102, 187, 106);
    uint16_t dirt = QEAF_MD_RGB565(109, 76, 65);
    uint16_t dirt_lo = QEAF_MD_RGB565(78, 52, 46);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(0, 0, 64, 64), dirt);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(0, 0, 64, 14), grass);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(0, 14, 64, 5), grass_dark);
    for(int32_t i = 0; i < 5; i++) {
        int32_t bx = 8 + i * 12;
        int32_t by = 24 + (i % 2) * 14;
        qeaf_g_paint_rect(g_tile_px, 256, 64, 256,
                          qeaf_g_rect(bx, by, 7, 5), dirt_lo);
    }

    /* Frame 1 — cut stone block. */
    uint16_t stone = QEAF_MD_RGB565(144, 164, 174);
    uint16_t stone_hi = QEAF_MD_RGB565(207, 216, 220);
    uint16_t stone_lo = QEAF_MD_RGB565(96, 125, 139);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(64, 0, 64, 64), stone);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(64, 0, 64, 4), stone_hi);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(64, 60, 64, 4), stone_lo);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(64, 28, 64, 4), stone_lo);

    /* Frame 2 — crate. */
    uint16_t wood = QEAF_MD_RGB565(161, 107, 58);
    uint16_t wood_hi = QEAF_MD_RGB565(201, 148, 96);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(128, 0, 64, 64), wood);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(128, 0, 64, 6), wood_hi);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(128, 0, 6, 64), wood_hi);
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(128, 58, 64, 6), wood_hi);

    /* Frame 3 — background decoration tile (non-solid). */
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(192, 0, 64, 64),
                      QEAF_MD_RGB565(207, 216, 220));
    qeaf_g_paint_rect(g_tile_px, 256, 64, 256, qeaf_g_rect(196, 4, 56, 56),
                      QEAF_MD_RGB565(176, 190, 197));
}

static void paint_player(void)
{
    qeaf_g_paint_clear(g_player_px, 192, 64, 192, 0);
    uint16_t body = QEAF_MD_RGB565(25, 118, 210);
    uint16_t body_hi = QEAF_MD_RGB565(66, 165, 245);
    uint16_t skin = QEAF_MD_RGB565(255, 204, 128);
    uint16_t shade = QEAF_MD_RGB565(13, 71, 161);

    for(int32_t frame = 0; frame < 4; frame++) {
        int32_t ox = frame * 48;
        /* Head and torso stay still across the cycle. */
        qeaf_g_paint_disc(g_player_px, 192, 64, 192, ox + 24, 16, 12, skin);
        qeaf_g_paint_rect(g_player_px, 192, 64, 192,
                          qeaf_g_rect(ox + 12, 26, 24, 24), body);
        qeaf_g_paint_rect(g_player_px, 192, 64, 192,
                          qeaf_g_rect(ox + 12, 26, 24, 5), body_hi);
        /* Legs swing: frame 0 idle, 1 both down, 2 left forward, 3 right forward. */
        int32_t lx = 14, rx = 26;
        if(frame == 2) { lx = 9; rx = 29; }
        if(frame == 3) { lx = 19; rx = 22; }
        qeaf_g_paint_rect(g_player_px, 192, 64, 192,
                          qeaf_g_rect(ox + lx, 50, 8, 12), shade);
        qeaf_g_paint_rect(g_player_px, 192, 64, 192,
                          qeaf_g_rect(ox + rx, 50, 8, 12), shade);
    }
}

static void paint_coin(void)
{
    qeaf_g_paint_clear(g_coin_px, 192, 32, 192, 0);
    uint16_t gold = QEAF_MD_RGB565(255, 193, 7);
    uint16_t gold_hi = QEAF_MD_RGB565(255, 224, 130);
    uint16_t gold_lo = QEAF_MD_RGB565(245, 127, 23);
    /* Six frames of a spin: a disc, then progressively narrower ellipses. */
    static const int32_t half[6] = { 14, 11, 7, 3, 7, 11 };
    for(int32_t frame = 0; frame < 6; frame++) {
        int32_t ox = frame * 32;
        int32_t hw = half[frame];
        for(int32_t y = 0; y < 32; y++) {
            int64_t dy = (int64_t)y - 16;
            int64_t rest = 256 - dy * dy;   /* r = 16 */
            if(rest < 0) continue;
            int32_t span = 0;
            while((int64_t)(span + 1) * (span + 1) <= rest) span++;
            int32_t w = hw * span / 14;
            if(w <= 0) continue;
            qeaf_g_paint_rect(g_coin_px, 192, 32, 192,
                              qeaf_g_rect(ox + 16 - w, y, w * 2, 1), gold);
            if(w > 2)
                qeaf_g_paint_rect(g_coin_px, 192, 32, 192,
                                  qeaf_g_rect(ox + 16 - w, y, 2, 1), gold_hi);
        }
        qeaf_g_paint_ring(g_coin_px, 192, 32, 192, ox + 16, 16, 15, 2, gold_lo);
    }
}

/* ---- level ---------------------------------------------------------------
 * Rows run 0 (top) to WORLD_ROWS-1 (bottom) and the map is 12 rows tall, so
 * the floor is 9..11 and anything higher must use a row < 9. Every write goes
 * through qeaf_g_tile_run/qeaf_g_tile_set, which clip instead of writing past
 * the buffer: the first version of this function used row 38 and corrupted the
 * .bss the rest of the module lives in. */
#define FLOOR_ROW   9
#define GROUND_ROW  7   /* crates resting on the floor */
#define PLAT_ROW    4   /* jumpable platform band */
#define HIGH_ROW    2

static void build_level(void)
{
    qeaf_g_tile_fill(&g_map, 0);

    /* Solid floor across the whole world. */
    for(int32_t row = FLOOR_ROW; row < WORLD_ROWS; row++)
        qeaf_g_tile_run(&g_map, 0, row, WORLD_COLS, TILE_GROUND);

    /* Platforms the player can land on: low band, mid band, high band. */
    static const int32_t rows[3] = { PLAT_ROW, GROUND_ROW - 3, HIGH_ROW };
    for(int32_t band = 0; band < 3; band++) {
        int32_t row = rows[band];
        int32_t start = 5 + band * 3;
        for(int32_t run = 0; run < 6; run++) {
            int32_t col = start + run * 7;
            qeaf_g_tile_run(&g_map, col, row, 3, TILE_BLOCK);
        }
    }

    /* A few crates sitting on the floor, as step-up obstacles. */
    for(int32_t i = 0; i < 5; i++)
        qeaf_g_tile_set(&g_map, 9 + i * 8, GROUND_ROW, TILE_CRATE);

    /* Decoration tiles behind the playfield: non-solid (id > solid_max), so the
     * engine paints them and nothing collides with them. Used to check that the
     * solid band really is a separate concept from "non-empty". */
    for(int32_t row = 4; row < 10; row += 2)
        for(int32_t col = 2; col < WORLD_COLS; col += 6)
            qeaf_g_tile_set(&g_map, col, row, TILE_DECOR);
}

static qeaf_g_entity_t *spawn_entity(void)
{
    return qeaf_g_entity_add(g_scene.entities, &g_scene.entity_count,
                             QEAF_G_MAX_ENTITIES);
}

static void spawn_world(void)
{
    g_scene.entity_count = 0;

    /* Player starts standing on the floor, not floating: box height 64 above
     * the top floor row. */
    g_player_ent = spawn_entity();
    if(g_player_ent != NULL) {
        g_player_ent->box = qeaf_g_rect(2 * TILE_PX,
                                        FLOOR_ROW * TILE_PX - 64, 48, 64);
        g_player_ent->atlas = &g_player;
        g_player_ent->atlas_flip = &g_player_mirror;
        g_player_ent->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_GRAVITY |
                              QEAF_G_ENT_ANIMATED;
        g_player_ent->id = 1;
        qeaf_g_anim_play(&g_player_ent->anim, &g_player, &g_clip_idle);
    }

    /* Coins sit one tile above each platform band, so reaching them requires
     * both walking and jumping. */
    g_coins_total = 0;
    for(int32_t i = 0; i < 8; i++) {
        qeaf_g_entity_t *coin = spawn_entity();
        if(coin == NULL) break;
        int32_t col = 6 + (i % 4) * 7;         /* above a platform run */
        int32_t row = (i < 4) ? PLAT_ROW - 1 : HIGH_ROW - 1;
        coin->box = qeaf_g_rect(col * TILE_PX + 16, row * TILE_PX + 8, 32, 32);
        coin->atlas = &g_coin;
        coin->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_ANIMATED;
        coin->id = 2;
        /* Each coin starts at a different phase so they do not spin in lockstep. */
        qeaf_g_anim_play(&coin->anim, &g_coin, &g_clip_coin);
        coin->anim.elapsed_ms = i * 40;
        g_coins_total++;
    }

    g_coins = 0;
}

/* ---- input policy -------------------------------------------------------- */
static void apply_controls(void)
{
    if(g_player_ent == NULL) return;
    qeaf_g_entity_t *p = g_player_ent;
    if(p->flags & QEAF_G_ENT_DEAD) return;

    int32_t axis = qeaf_g_joystick_axis_x(&g_joy);
    if(axis < -1000) axis = -1000;
    if(axis > 1000) axis = 1000;

    if(axis < -80) {
        p->vx = (qeaf_g_fix)((int64_t)QEAF_G_FX(320) * axis / 1000);
        p->flags |= QEAF_G_ENT_FACING_L;
        qeaf_g_anim_switch(&p->anim, &g_player, &g_clip_walk);
    } else if(axis > 80) {
        p->vx = (qeaf_g_fix)((int64_t)QEAF_G_FX(320) * axis / 1000);
        p->flags &= ~QEAF_G_ENT_FACING_L;
        qeaf_g_anim_switch(&p->anim, &g_player, &g_clip_walk);
    } else {
        p->vx = 0;
        qeaf_g_anim_switch(&p->anim, &g_player, &g_clip_idle);
    }
    if(axis != 0)
        log3("joystick ", axis, " px=", p->box.x);

    /* Jump only from the ground, and only on the tick the finger lands, so
     * holding the button does not produce a rocket. */
    if(qeaf_g_input_pressed_in(&g_game.input, g_jump_button)) {
        if(qeaf_g_entity_grounded(&g_game, p)) {
            p->vy = -QEAF_G_FX(760);
            p->flags &= ~QEAF_G_ENT_ON_GROUND;
            g_jumps++;
            (void)qeaf_g_particles_burst(&g_fx, p->box.x + 24,
                                         p->box.y + 62,
                                         QEAF_MD_RGB565(188, 170, 164),
                                         8, QEAF_G_FX(90), 300, 5);
            g_sfx_dust++;
            log2("sfx dust ", g_sfx_dust);
            log2("jump at x=", p->box.x);
        }
    }

    if(!qeaf_g_entity_grounded(&g_game, p))
        qeaf_g_anim_switch(&p->anim, &g_player, &g_clip_jump);
}

static void collect_coins(void)
{
    if(g_player_ent == NULL) return;
    if(g_player_ent->flags & QEAF_G_ENT_DEAD) return;
    for(int32_t i = 0; i < g_scene.entity_count; i++) {
        qeaf_g_entity_t *e = &g_scene.entities[i];
        if(e->id != 2 || !(e->flags & QEAF_G_ENT_ACTIVE)) continue;
        if(!qeaf_g_rect_overlaps(g_player_ent->box, e->box)) continue;
        e->flags |= QEAF_G_ENT_DEAD;
        g_coins++;
        (void)qeaf_g_particles_burst(&g_fx, e->box.x + 16,
                                     e->box.y + 16,
                                     QEAF_MD_RGB565(255, 224, 130),
                                     10, QEAF_G_FX(120), 360, 6);
        g_sfx_coin++;
        log2("sfx coin ", g_sfx_coin);
        log3("coin ", g_coins, "/", g_coins_total);
    }
}

/* ---- rendering ----------------------------------------------------------- */
static void draw_overlay(void)
{
    const qeaf_app_api_v6 *api = g_game.api;
    if(api == NULL || api->fill_rounded_rect == NULL) return;

    /* No app bar, no title bar, no control shelf: only the controls and the
     * visual SFX sit above the world. */
    qeaf_g_joystick_draw(api, &g_joy, &g_game.input);
    qeaf_g_button_draw(api, g_jump_button, "JUMP",
                       qeaf_g_input_held_in(&g_game.input, g_jump_button));
    qeaf_g_particles_draw(api, &g_fx);
}

static void redraw(void)
{
    if(g_game.api == NULL) return;
    qeaf_g_render(&g_game);
    draw_overlay();
}

/* ---- lifecycle ----------------------------------------------------------- */
static void setup(void)
{
    qeaf_g_begin(&g_game, g_game.api, CANVAS_W, CANVAS_H);
    g_game.gravity = QEAF_G_FX(1700);
    g_game.terminal_vy = QEAF_G_FX(980);

    paint_tiles();
    paint_player();
    paint_coin();

    (void)qeaf_g_atlas_init(&g_tileset, g_tile_px, 256, 64, 64, 64, 256);
    (void)qeaf_g_atlas_init(&g_player, g_player_px, 192, 64, 48, 64, 192);
    (void)qeaf_g_atlas_init(&g_player_mirror, g_player_flip, 192, 64, 48, 64, 192);
    (void)qeaf_g_atlas_init(&g_coin, g_coin_px, 192, 32, 32, 32, 192);

    /* The map descriptor must exist before build_level(), because every tile
     * write is bounds-checked against cols/rows. */
    g_map.cols = WORLD_COLS;
    g_map.rows = WORLD_ROWS;
    g_map.tile_w = TILE_PX;
    g_map.tile_h = TILE_PX;
    g_map.tiles = g_tiles;
    g_map.solid_max = TILE_CRATE;  /* 1..3 block; TILE_DECOR does not */

    /* Build the mirrored sheet once: a .qen cannot flip during a blit, so
     * "face left" has to become real pixels before the first frame. */
    for(int32_t f = 0; f < 4; f++) {
        qeaf_rect_t src;
        if(qeaf_g_atlas_frame_rect(&g_player, f, &src) != 0) continue;
        const uint16_t *row = g_player_px + (int32_t)src.y * 192 + src.x;
        for(int32_t y = 0; y < 64; y++) {
            uint16_t *out = g_player_flip + ((int32_t)f * 48 +
                                             (int32_t)y * 192);
            for(int32_t x = 0; x < 48; x++) out[x] = row[47 - x];
            row += 192;
        }
    }

    build_level();

    qeaf_g_scene_init(&g_scene, "Level 1", &g_map, &g_tileset,
                      QEAF_MD_RGB565(144, 202, 249),
                      QEAF_MD_RGB565(227, 242, 253));
    g_game.scene = &g_scene;

    /* Animation clips: [first frame, count, fps, loop]. */
    g_clip_idle = (qeaf_g_clip_t){ 0, 1, 8, 1 };
    g_clip_walk = (qeaf_g_clip_t){ 1, 3, 10, 1 };
    g_clip_jump = (qeaf_g_clip_t){ 1, 1, 8, 0 };
    g_clip_coin = (qeaf_g_clip_t){ 0, 6, 10, 1 };

    spawn_world();

    qeaf_g_particles_init(&g_fx, 0xC0FFEEu);
    qeaf_g_joystick_layout(&g_joy, 190, 590, 90);
    g_jump_button = qeaf_g_rect(CANVAS_W - 220, 520, 160, 140);

    /* Full-screen world: the controls are overlays, not a reserved shelf. */
    qeaf_g_set_viewport(&g_game, qeaf_g_rect(0, 0, CANVAS_W, VIEW_H));

    qeaf_g_camera_follow(&g_game.camera, g_player_ent->box, CANVAS_W, VIEW_H,
                         qeaf_g_tilemap_pixel_w(&g_map),
                         qeaf_g_tilemap_pixel_h(&g_map), 1, 1);
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_game.api = api;
    g_started = 0;
    api->log_utf8("Gamepad landscape v6: create");
    return &g_game;
}

int start(void *handle)
{
    (void)handle;
    if(g_game.api == NULL) return -1;
    setup();
    g_started = 1;
    g_game.api->log_utf8("Gamepad landscape v6: start");
    log3("world ", qeaf_g_tilemap_pixel_w(&g_map), "x",
         qeaf_g_tilemap_pixel_h(&g_map));
    redraw();
    return 0;
}

/* Every event is one 16 ms step: ABI v6 has no timer, so input *is* the clock.
 * The engine is dt-driven, so swapping this for a real host clock later would
 * not change a single line below the tick call. */
void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_game.api == NULL || event == NULL || !g_started) return;

    qeaf_g_input_begin(&g_game.input);
    if(!qeaf_g_input_feed(&g_game.input, event)) return;

    qeaf_g_joystick_update(&g_joy, &g_game.input);
    apply_controls();
    /* qeaf_g_advance already repaints at the end of the batch; redrawing again
     * here would double the per-event cost for no visible difference. */
    qeaf_g_advance(&g_game, 1, STEP_MS);
    qeaf_g_particles_step(&g_fx, STEP_MS);
    collect_coins();
    qeaf_g_camera_follow(&g_game.camera, g_player_ent->box, CANVAS_W, VIEW_H,
                         qeaf_g_tilemap_pixel_w(&g_map),
                         qeaf_g_tilemap_pixel_h(&g_map), 1, 3);
    draw_overlay();

    if((g_game.steps % 10) == 0) {
        log3("anim ", qeaf_g_anim_frame(&g_player_ent->anim), " px=",
             g_player_ent->box.x);
    }
    if((g_game.steps % 40) == 0)
        log3("tick ", g_game.steps, " px=", g_player_ent->box.x);
}

int pause(void *handle)
{
    (void)handle;
    if(g_game.api != NULL) g_game.api->log_utf8("Gamepad landscape v6: pause");
    g_game.paused = 1;
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    g_game.paused = 0;
    if(g_game.api != NULL) {
        g_game.api->log_utf8("Gamepad landscape v6: resume");
        redraw();
    }
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_started = 0;
    if(g_game.api != NULL) {
        g_game.api->log_utf8("Gamepad landscape v6: stop");
        log3("final coins ", g_coins, " steps ", g_game.steps);
        log3("final jumps ", g_jumps, " sfx ", g_sfx_dust + g_sfx_coin);
    }
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_game.api = NULL;
    g_started = 0;
}
