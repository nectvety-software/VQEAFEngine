/* VQG Forge Game Sample — 2D game art generated entirely by Rust vqg-forge.
 *
 * Everything visible comes from the ported codeart2d pipeline:
 *   specs/player.pixelspec.json  -> src/forge/player/atlas.h   (slime hero, 4 idle frames)
 *   specs/hero.anim.json + svg   -> src/forge/hero/rig.h,anim.h (companion, 4 idle frames)
 *   specs/meadow-layout.json     -> src/forge/meadow/map.h,tiles.h (40x25 tiles, 32px)
 *   specs/slash.fx.json          -> src/forge/fx/fx.h          (strike effect)
 *   specs/icon.pixelspec.json    -> assets/icon.rgba           (64x64 BGRA)
 *
 * .qen has no PNG decoder and no allocator: the RGB565 atlases are baked into
 * .rodata and driven through qeaf_game.h (ABI v6, 720x1560 canvas).
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"

#include "forge/player/atlas.h"
#include "forge/hero/rig.h"
#include "forge/hero/anim.h"
#include "forge/meadow/map.h"
#include "forge/meadow/tiles.h"
#include "forge/fx/fx.h"
#include "forge/icon/atlas.h"

#define STEP_MS     16
#define CANVAS_W    720
#define CANVAS_H    1560
#define HUD_H       140
#define SHELF_H     260
#define VIEW_H      (CANVAS_H - HUD_H - SHELF_H)

static qeaf_g_atlas_t g_tileset;
static qeaf_g_atlas_t g_player;
static qeaf_g_atlas_t g_companion;
static qeaf_g_atlas_t g_fx;
static qeaf_g_atlas_t g_badge;

static qeaf_g_tilemap_t g_map;
static qeaf_g_scene_t g_scene;
static qeaf_game_t g_game;
static qeaf_g_dpad_t g_dpad;
static qeaf_rect_t g_action;

static qeaf_g_clip_t g_clip_player = { 0, forge_player_FRAMES, 8, 1 };

static qeaf_g_entity_t *g_hero;
static qeaf_g_entity_t *g_comp;
static int32_t g_started;
static int32_t g_strikes;
static int32_t g_fx_left;
static int32_t g_fx_x;
static int32_t g_fx_y;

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

static void log_num(const char *prefix, int32_t value)
{
    char *p = put_str(g_line, prefix);
    p = put_int(p, value);
    *p = '\0';
    g_game.api->log_utf8(g_line);
}

static void add_entities(void)
{
    g_hero = qeaf_g_entity_add(g_scene.entities, &g_scene.entity_count,
                               QEAF_G_MAX_ENTITIES);
    if(g_hero != NULL) {
        g_hero->box = qeaf_g_rect(4 * forge_meadow_TILE_W,
                                  14 * forge_meadow_TILE_H, 52, 56);
        g_hero->atlas = &g_player;
        g_hero->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_GRAVITY |
                        QEAF_G_ENT_ANIMATED | QEAF_G_ENT_SOLID;
        qeaf_g_anim_play(&g_hero->anim, &g_player, &g_clip_player);
    }
    g_comp = qeaf_g_entity_add(g_scene.entities, &g_scene.entity_count,
                               QEAF_G_MAX_ENTITIES);
    if(g_comp != NULL) {
        g_comp->box = qeaf_g_rect(16 * forge_meadow_TILE_W,
                                  13 * forge_meadow_TILE_H, 52, 60);
        g_comp->atlas = &g_companion;
        g_comp->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_GRAVITY |
                        QEAF_G_ENT_ANIMATED;
        qeaf_g_anim_play(&g_comp->anim, &g_companion, &forge_hero_clips[0]);
    }
}

static void setup(void)
{
    qeaf_g_begin(&g_game, g_game.api, CANVAS_W, CANVAS_H);
    g_game.gravity = QEAF_G_FX(1700);
    g_game.terminal_vy = QEAF_G_FX(980);

    (void)qeaf_g_atlas_init(&g_tileset, forge_meadow_tileset_pixels,
                            forge_meadow_tileset_WIDTH,
                            forge_meadow_tileset_HEIGHT,
                            forge_meadow_tileset_FRAME_W,
                            forge_meadow_tileset_FRAME_H, 0);
    (void)qeaf_g_atlas_init(&g_player, forge_player_pixels,
                            forge_player_WIDTH, forge_player_HEIGHT,
                            forge_player_FRAME_W, forge_player_FRAME_H, 0);
    (void)qeaf_g_atlas_init(&g_companion, forge_hero_rig_pixels,
                            forge_hero_rig_WIDTH, forge_hero_rig_HEIGHT,
                            forge_hero_rig_FRAME_W, forge_hero_rig_FRAME_H, 0);
    (void)qeaf_g_atlas_init(&g_fx, forge_fx_pixels,
                            forge_fx_WIDTH, forge_fx_HEIGHT,
                            forge_fx_FRAME_W, forge_fx_FRAME_H, 0);
    (void)qeaf_g_atlas_init(&g_badge, forge_icon_pixels,
                            forge_icon_WIDTH, forge_icon_HEIGHT,
                            forge_icon_FRAME_W, forge_icon_FRAME_H, 0);

    g_map = (qeaf_g_tilemap_t){
        forge_meadow_COLS, forge_meadow_ROWS,
        forge_meadow_TILE_W, forge_meadow_TILE_H,
        forge_meadow_tiles, forge_meadow_SOLID_MAX
    };
    qeaf_g_scene_init(&g_scene, "forge-meadow", &g_map, &g_tileset,
                      QEAF_MD_RGB565(24, 32, 48), 0);
    g_game.scene = &g_scene;
    add_entities();

    /* Show one slash FX on start so the default frame proves FX rendering too. */
    g_fx_left = 4;
    g_fx_x = 96;
    g_fx_y = 400;
    qeaf_g_dpad_layout(&g_dpad, 150, 1430, 118);
    g_action = qeaf_g_rect(CANVAS_W - 236, 1356, 168, 148);
    qeaf_g_set_viewport(&g_game, qeaf_g_rect(0, HUD_H, CANVAS_W, VIEW_H));
    if(g_hero != NULL) {
        qeaf_g_camera_follow(&g_game.camera, g_hero->box, CANVAS_W, VIEW_H,
                             qeaf_g_tilemap_pixel_w(&g_map),
                             qeaf_g_tilemap_pixel_h(&g_map), 1, 1);
    }
}

#define FORGE_KEY 0xF81Fu
static void blit_keyed(const qeaf_app_api_v6 *api, const qeaf_g_atlas_t *atlas,
                       int32_t frame, int32_t x, int32_t y);

static void draw_hud(void)
{
    const qeaf_app_api_v6 *api = g_game.api;
    if(api == NULL) return;

    (void)api->fill_rounded_rect(0, 0, CANVAS_W, HUD_H, 0,
                                 QEAF_MD_RGB565(28, 36, 56));
    blit_keyed(api, &g_badge, 0, 24, 32);
    char *p = put_str(g_line, "VQG FORGE  STRIKES ");
    p = put_int(p, g_strikes);
    *p = '\0';
    qeaf_md_text(api, QEAF_MD_SPACE_4, 112, g_line, QEAF_TEXT_SIZE_CAPTION,
                 QEAF_TEXT_WEIGHT_BOLD, QEAF_MD_ON_PRIMARY, QEAF_MD_PRIMARY);

    (void)api->fill_rounded_rect(0, HUD_H + VIEW_H, CANVAS_W, SHELF_H, 0,
                                 QEAF_MD_RGB565(232, 238, 246));
    qeaf_g_dpad_draw(api, &g_dpad, &g_game.input);
    qeaf_g_button_draw(api, g_action, "STRIKE",
                       qeaf_g_input_held_in(&g_game.input, g_action));
}

/* QEAF's blit_pixels is a raw RGB565 row copy (no alpha). vqg-forge marks
 * transparent pixels with 0xF81F, so blit only contiguous opaque runs. */
static void blit_keyed(const qeaf_app_api_v6 *api, const qeaf_g_atlas_t *atlas,
                       int32_t frame, int32_t x, int32_t y)
{
    if(api == NULL || atlas == NULL || frame < 0 ||
       frame >= qeaf_g_atlas_frame_count(atlas)) return;
    int32_t fw = atlas->frame_w;
    int32_t fh = atlas->frame_h;
    int32_t stride = qeaf_g_atlas_stride(atlas);
    int32_t ox = (frame % atlas->cols) * fw;
    int32_t oy = (frame / atlas->cols) * fh;
    const uint16_t *pixels = atlas->pixels + oy * stride + ox;
    for(int32_t row = 0; row < fh; row++) {
        const uint16_t *src = pixels + row * stride;
        int32_t run = -1;
        for(int32_t col = 0; col <= fw; col++) {
            uint16_t px = (col < fw) ? src[col] : FORGE_KEY;
            int32_t end = (col == fw || px == FORGE_KEY);
            if(!end && run < 0) run = col;
            if(end && run >= 0) {
                int32_t dy = y + row;
                int32_t dx = x + run;
                int32_t len = col - run;
                const uint16_t *from = src + run;
                /* Clip before blit_pixels: it does not reject fully offscreen
                 * spans and would compute a negative memcpy length. */
                if(dx < 0) { from += -dx; len += dx; dx = 0; }
                if(dx + len > CANVAS_W) len = CANVAS_W - dx;
                if(len > 0 && dy >= 0 && dy < CANVAS_H) {
                    (void)api->blit_pixels(dx, dy, len, 1, stride, from);
                }
                run = -1;
            }
        }
    }
}

static void redraw(void)
{
    if(g_game.api == NULL) return;
    /* Let the engine paint the tilemap and plate, then draw our keyed sprites
     * ourselves (qeaf_g_draw_entities uses a raw blit with no chroma key). */
    int32_t saved = g_scene.entity_count;
    g_scene.entity_count = 0;
    qeaf_g_render(&g_game);
    g_scene.entity_count = saved;

    qeaf_rect_t vp = g_game.viewport;
    for(int32_t i = 0; i < g_scene.entity_count; i++) {
        const qeaf_g_entity_t *e = &g_scene.entities[i];
        if(!(e->flags & QEAF_G_ENT_ACTIVE) || (e->flags & QEAF_G_ENT_DEAD)) continue;
        int32_t frame = e->frame;
        const qeaf_g_atlas_t *atlas = e->atlas;
        if(e->flags & QEAF_G_ENT_ANIMATED) {
            int32_t live = qeaf_g_anim_frame(&e->anim);
            if(live >= 0) frame = live;
        }
        blit_keyed(g_game.api, atlas, frame,
                   vp.x + e->box.x - g_game.camera.x,
                   vp.y + e->box.y - g_game.camera.y);
    }
    if(g_fx_left > 0) {
        int32_t fx_frame = 4 - g_fx_left;
        blit_keyed(g_game.api, &g_fx, fx_frame,
                   vp.x + g_fx_x - g_game.camera.x,
                   vp.y + g_fx_y - g_game.camera.y);
    }
    draw_hud();
}

static void controls(void)
{
    int32_t dir = qeaf_g_dpad_read(&g_dpad, &g_game.input);
    if(g_hero != NULL) {
        int32_t speed = 190;
        g_hero->vx = (dir < 0) ? QEAF_G_FX(-speed) :
                     (dir > 0) ? QEAF_G_FX(speed) : 0;
        if(dir < 0) g_hero->flags |= QEAF_G_ENT_FACING_L;
        if(dir > 0) g_hero->flags &= ~QEAF_G_ENT_FACING_L;
    }
    if(qeaf_g_input_pressed_in(&g_game.input, g_action) && g_hero != NULL) {
        g_strikes++;
        g_fx_left = 4;
        g_fx_x = g_hero->box.x - 12;
        g_fx_y = g_hero->box.y - 8;
        log_num("forge strike #", g_strikes);
    }
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_game.api = api;
    g_started = 0;
    api->log_utf8("VQG Forge Game: create");
    return &g_game;
}

int start(void *handle)
{
    (void)handle;
    if(g_game.api == NULL) return -1;
    setup();
    g_started = 1;
    g_game.api->log_utf8("VQG Forge Game: start");
    log_num("world px ", qeaf_g_tilemap_pixel_w(&g_map));
    redraw();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_game.api == NULL || event == NULL || !g_started) return;
    qeaf_g_input_begin(&g_game.input);
    if(!qeaf_g_input_feed(&g_game.input, event)) return;

    controls();
    g_game.clock_ms += STEP_MS;
    g_game.steps++;
    if(!g_game.paused) qeaf_g_scene_update(&g_game, STEP_MS);
    if(g_fx_left > 0) g_fx_left--;
    if(g_hero != NULL) {
        qeaf_g_camera_follow(&g_game.camera, g_hero->box, CANVAS_W, VIEW_H,
                             qeaf_g_tilemap_pixel_w(&g_map),
                             qeaf_g_tilemap_pixel_h(&g_map), 1, 3);
    }
    redraw();
    if((g_game.steps % 40) == 0 && g_hero != NULL)
        log_num("forge tick px=", g_hero->box.x);
}

int pause(void *handle)
{
    (void)handle;
    if(g_game.api != NULL) g_game.api->log_utf8("VQG Forge Game: pause");
    g_game.paused = 1;
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    g_game.paused = 0;
    if(g_game.api != NULL) {
        g_game.api->log_utf8("VQG Forge Game: resume");
        redraw();
    }
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_started = 0;
    if(g_game.api != NULL) {
        g_game.api->log_utf8("VQG Forge Game: stop");
        log_num("final strikes ", g_strikes);
    }
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_game.api = NULL;
    g_started = 0;
}
