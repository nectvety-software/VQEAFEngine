/* FPS Shooter - native QEAPP built on the qeaf_game3d.h engine layer (ABI v8).
 *
 * A small first-person shooter that exercises the parts a real 3D game needs:
 *
 *   - a 640x360 (16:9) RGB565 target with a u16 depth buffer (1/z, larger =
 *     nearer), upscaled 2x and centred as 1280x720 in the 1560x720 landscape
 *     canvas;
 *   - textured walls, floor and ceiling, plus depth-tested enemy sprites;
 *   - geometry streamed from assets/map.bin with read_file_part(): the index
 *     is read once at startup, each sector on demand into a 3-slot LRU pool;
 *   - a virtual joystick (move), drag-to-look, FIRE / RELOAD / GRENADE /
 *     CROUCH buttons, hitscan shooting with line-of-sight, simple enemy AI;
 *   - a HUD with health, ammo, kills, timer and minimap;
 *   - a frame counter and render-time total (via the ABI v8 now_ms) that the
 *     project test reads to check the 60 fps budget.
 *
 * Freestanding position-independent C: no libc, no malloc. Every buffer is a
 * file-scope array. The tick is the clock: the manifest declares ABI v8 and
 * the host calls on_tick at QEAF_TICK_MS, so movement, enemy AI and the weapon
 * all advance by dt instead of by input events.
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"
#include "qeaf_native_abi.h"
#include "qeaf_render.h"
#include "backend_soft.h"

#define CANVAS_W 1560
#define CANVAS_H 720

/* Strict 16:9 view centred in the 1560x720 landscape canvas: 640x360
 * internally, presented 2x as 1280x720 with 140 px side margins. */
#define VIEW_W 640
#define VIEW_H 360
#define VIEW_X 140
#define SCALE 2
#define HORIZON (VIEW_H / 2)
#define FOCAL 320
#define NEAR_Z QEAF_G_FX(1)
#define MAX_Z QEAF_G_FX(64)
#define EYE_STAND (QEAF_G_FX(16) / 10)
#define EYE_CROUCH (QEAF_G_FX(10) / 10)
#define WALL_H QEAF_G_FX(3)
#define MOVE_STEP (QEAF_G_FX(10) / 100)

#define TEX 32
#define TEX_COUNT 4
#define ENEMY_W 20
#define ENEMY_H 32
#define TRANSPARENT 0xF81Fu

#define MAP_PATH "assets/map.bin"
#define MAP_MAGIC "QMAP"
#define MAP_SLOTS 3
#define MAP_MAX_SECTORS 8
#define MAP_MAX_WALLS 24
#define MAP_MAX_ENEMIES 8
#define MAP_ENTRY_BYTES 24
#define SECTOR_BUF 2048

/* Landscape HUD, 1560x720 canvas. */
#define JOY_CX 180
#define JOY_CY 560
#define JOY_R 110
#define FIRE_CX 1400
#define FIRE_CY 560
#define FIRE_R 105
#define RELOAD_CX 1190
#define RELOAD_CY 470
#define GRENADE_CX 1190
#define GRENADE_CY 640
#define CROUCH_CX 1030
#define CROUCH_CY 640
#define SMALL_R 55

/* ---- types ------------------------------------------------------------- */
typedef struct {
    qeaf_g_fix x0, z0, x1, z1;
    int16_t tex;
} wall_t;

typedef struct {
    qeaf_g_fix x, z;
    int16_t hp;
    int16_t type;
    int16_t attack_cd;
    int16_t hurt;
} enemy_t;

typedef struct {
    int32_t loaded;
    int32_t id;
    int32_t wall_count;
    int32_t enemy_count;
    qeaf_g_fix min_x, max_x, min_z, max_z;
    uint16_t floor_c, ceil_c;
    uint32_t last_use;
    wall_t walls[MAP_MAX_WALLS];
    enemy_t enemies[MAP_MAX_ENEMIES];
} sector_t;

typedef struct {
    uint32_t offset;
    uint32_t size;
    int32_t min_x, max_x, min_z, max_z;
} map_entry_t;

/* ---- storage ----------------------------------------------------------- */
static uint16_t g_color[VIEW_W * VIEW_H];
static uint16_t g_depth[VIEW_W * VIEW_H];
static uint16_t g_row[SCALE * VIEW_W * SCALE];
static uint16_t g_tex[TEX_COUNT][TEX * TEX];
static uint16_t g_enemy_sprite[ENEMY_W * ENEMY_H];
static sector_t g_sectors[MAP_SLOTS];
static map_entry_t g_index[MAP_MAX_SECTORS];
static uint8_t g_sector_buf[SECTOR_BUF];

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static qeaf_soft_backend g_soft;
static qeaf_render_backend g_backend;

/* ---- player ------------------------------------------------------------ */
static qeaf_g_fix g_px, g_pz;
static int32_t g_yaw;
static int32_t g_eye;
static int32_t g_crouch;
static int32_t g_health;
static int32_t g_ammo, g_reserve, g_grenades;
static int32_t g_reload;
static int32_t g_fire_cd;
static int32_t g_flash;
static int32_t g_hurt;
static int32_t g_kills;
static int32_t g_ticks;
static int32_t g_frames;
static int32_t g_render_ms;
static int32_t g_over;
static int32_t g_pitch;
static int32_t g_sector_id;

/* ---- input ------------------------------------------------------------- */
static int32_t g_joy_x, g_joy_y;
static int32_t g_fire_down;
static int32_t g_look_active;
static int32_t g_look_x;

/* ---- map --------------------------------------------------------------- */
static int32_t g_map_sectors;
static uint32_t g_map_index_offset;
static uint32_t g_use_clock;
static int32_t g_stream_loads;
static int32_t g_stream_evicts;

/* ---- tiny text output (no libc sprintf) --------------------------------- */
static char g_text[96];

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

static const char *fmt(const char *label, int32_t value)
{
    char *p = g_text;
    p = put_str(p, label);
    p = put_int(p, value);
    *p = '\0';
    return g_text;
}

static void log2(const char *label, int32_t value)
{
    if(g_api != NULL) g_api->log_utf8(fmt(label, value));
}

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static int32_t rd32(const uint8_t *p)
{
    return (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                     ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

/* ---- procedural art ---------------------------------------------------- */
static void build_textures(void)
{
    for(int32_t t = 0; t < TEX_COUNT; t++) {
        for(int32_t y = 0; y < TEX; y++) {
            for(int32_t x = 0; x < TEX; x++) {
                uint16_t c;
                if(t == 0) {
                    int32_t row = y / 8;
                    int32_t bx = (x + (row & 1) * 8) % 16;
                    c = (y % 8 == 0 || bx == 0) ? 0x2104
                                                : ((y % 8 == 1) ? 0xB186 : 0xA145);
                } else if(t == 1) {
                    int32_t seam = (x % 16 == 0 || y % 16 == 0);
                    c = seam ? 0x2945 : ((x % 16 == 1 || y % 16 == 1) ? 0x8C71 : 0x6B6D);
                } else if(t == 2) {
                    uint16_t n = (uint16_t)((x * 7 + y * 13) & 3);
                    c = (uint16_t)(0x632C + n * 0x0421);
                } else {
                    c = (x % 8 == 0 || y % 10 == 0) ? 0x18E3 : 0x4A69;
                }
                g_tex[t][y * TEX + x] = c;
            }
        }
    }
    for(int32_t y = 0; y < ENEMY_H; y++) {
        for(int32_t x = 0; x < ENEMY_W; x++) {
            uint16_t c = TRANSPARENT;
            int32_t cx = ENEMY_W / 2;
            if(y < 6 && x >= cx - 3 && x < cx + 3) c = 0x31A6;              /* helmet */
            else if(y >= 6 && y < 10 && x >= cx - 2 && x < cx + 2) c = 0xE3A6; /* face */
            else if(y >= 10 && y < 22 && x >= cx - 4 && x < cx + 4) c = 0x2A49; /* vest */
            else if(y >= 10 && y < 20 && ((x >= cx - 6 && x < cx - 4) ||
                                         (x >= cx + 4 && x < cx + 6))) c = 0x2A49;
            else if(y >= 20 && y < 23 && x >= cx - 6 && x < cx + 6) c = 0x18E3; /* belt */
            else if(y >= 22 && y < 31 && ((x >= cx - 4 && x < cx - 1) ||
                                         (x >= cx + 1 && x < cx + 4))) c = 0x2124;
            else if(y >= 31 && x >= cx - 5 && x < cx + 5) c = 0x1082;      /* boots */
            if(y >= 14 && y < 18 && x >= cx + 2 && x < cx + 9) c = 0x0861; /* rifle */
            if(y >= 16 && y < 18 && x >= cx + 9 && x < ENEMY_W) c = 0x4A69;
            g_enemy_sprite[y * ENEMY_W + x] = c;
        }
    }
}

/* ---- camera / projection ----------------------------------------------- */
static void view_point(qeaf_g_fix wx, qeaf_g_fix wz, int32_t *vx, int32_t *vz)
{
    qeaf_g_fix dx = wx - g_px;
    qeaf_g_fix dz = wz - g_pz;
    qeaf_g_fix s = qeaf_g3_sin(g_yaw);
    qeaf_g_fix c = qeaf_g3_cos(g_yaw);
    *vz = (int32_t)(((int64_t)dx * s + (int64_t)dz * c) >> 16);
    *vx = (int32_t)(((int64_t)dx * c - (int64_t)dz * s) >> 16);
}

static int32_t project_x(int32_t vx, int32_t vz)
{
    int32_t ratio = (int32_t)(((int64_t)vx << 16) / vz);
    return VIEW_W / 2 + (int32_t)(((int64_t)ratio * FOCAL) >> 16);
}

static int32_t project_span(int32_t height, int32_t vz)
{
    int32_t ratio = (int32_t)(((int64_t)height << 16) / vz);
    return (int32_t)(((int64_t)ratio * FOCAL) >> 16);
}

static int32_t inv_z(int32_t z)
{
    if(z < NEAR_Z) z = NEAR_Z;
    if(z > MAX_Z) z = MAX_Z;
    return (int32_t)(((int64_t)1 << 32) / z);
}

static uint16_t depth16(int32_t inv)
{
    uint32_t v = ((uint32_t)inv * 65535u) >> 16;
    return (uint16_t)(v > 65535u ? 65535u : v);
}

/* ---- map streaming ----------------------------------------------------- */
static sector_t *sector_for(int32_t id)
{
    for(int32_t i = 0; i < MAP_SLOTS; i++)
        if(g_sectors[i].loaded && g_sectors[i].id == id) return &g_sectors[i];
    return NULL;
}

static int map_open(void)
{
    uint8_t header[16];
    if(g_api == NULL || g_api->read_file_part == NULL) return 0;
    if(g_api->read_file_part(MAP_PATH, 0, sizeof(header), header) != 0) return 0;
    if(header[0] != 'Q' || header[1] != 'M' || header[2] != 'A' || header[3] != 'P')
        return 0;
    int32_t count = rd16(header + 6);
    g_map_index_offset = (uint32_t)rd32(header + 8);
    if(count <= 0 || count > MAP_MAX_SECTORS) return 0;
    g_map_sectors = count;
    for(int32_t i = 0; i < count; i++) {
        uint8_t raw[MAP_ENTRY_BYTES];
        if(g_api->read_file_part(MAP_PATH, g_map_index_offset + (uint32_t)i * MAP_ENTRY_BYTES,
                                 MAP_ENTRY_BYTES, raw) != 0) return 0;
        g_index[i].offset = (uint32_t)rd32(raw);
        g_index[i].size = (uint32_t)rd32(raw + 4);
        g_index[i].min_x = rd32(raw + 8);
        g_index[i].max_x = rd32(raw + 12);
        g_index[i].min_z = rd32(raw + 16);
        g_index[i].max_z = rd32(raw + 20);
    }
    return 1;
}

static int sector_parse(sector_t *slot, const uint8_t *b, uint32_t size)
{
    if(size < 32u) return 0;
    if(b[0] != 'Q' || b[1] != 'S' || b[2] != 'E' || b[3] != 'C') return 0;
    slot->id = (int32_t)rd16(b + 4);
    slot->wall_count = (int32_t)rd16(b + 6);
    slot->enemy_count = (int32_t)rd16(b + 8);
    slot->floor_c = rd16(b + 10);
    slot->ceil_c = rd16(b + 12);
    slot->min_x = rd32(b + 16);
    slot->max_x = rd32(b + 20);
    slot->min_z = rd32(b + 24);
    slot->max_z = rd32(b + 28);
    if(slot->wall_count < 0 || slot->wall_count > MAP_MAX_WALLS) return 0;
    if(slot->enemy_count < 0 || slot->enemy_count > MAP_MAX_ENEMIES) return 0;
    uint32_t need = 32u + (uint32_t)slot->wall_count * 20u
                    + (uint32_t)slot->enemy_count * 12u;
    if(need > size) return 0;
    const uint8_t *w = b + 32;
    for(int32_t i = 0; i < slot->wall_count; i++, w += 20) {
        slot->walls[i].x0 = rd32(w);
        slot->walls[i].z0 = rd32(w + 4);
        slot->walls[i].x1 = rd32(w + 8);
        slot->walls[i].z1 = rd32(w + 12);
        slot->walls[i].tex = (int16_t)rd16(w + 18);
    }
    const uint8_t *e = w;
    for(int32_t i = 0; i < slot->enemy_count; i++, e += 12) {
        slot->enemies[i].x = rd32(e);
        slot->enemies[i].z = rd32(e + 4);
        slot->enemies[i].hp = (int16_t)rd16(e + 8);
        slot->enemies[i].type = (int16_t)rd16(e + 10);
        slot->enemies[i].attack_cd = 0;
        slot->enemies[i].hurt = 0;
    }
    return 1;
}

static void sector_stream(void)
{
    for(int32_t id = 0; id < g_map_sectors; id++) {
        map_entry_t *ent = &g_index[id];
        if(g_px < ent->min_x || g_px >= ent->max_x ||
           g_pz < ent->min_z || g_pz >= ent->max_z) continue;
        g_sector_id = id;
        sector_t *have = sector_for(id);
        if(have != NULL) { have->last_use = ++g_use_clock; continue; }
        if(ent->size == 0 || ent->size > SECTOR_BUF) continue;
        if(g_api->read_file_part(MAP_PATH, ent->offset, ent->size, g_sector_buf) != 0) {
            log2("stream fail ", id);
            continue;
        }
        sector_t *slot = NULL;
        for(int32_t i = 0; i < MAP_SLOTS; i++) {
            if(!g_sectors[i].loaded) { slot = &g_sectors[i]; break; }
        }
        if(slot == NULL) {
            slot = &g_sectors[0];
            for(int32_t i = 1; i < MAP_SLOTS; i++)
                if(g_sectors[i].last_use < slot->last_use) slot = &g_sectors[i];
        }
        if(slot->loaded) {
            g_stream_evicts++;
            log2("stream evict ", slot->id);
        }
        if(sector_parse(slot, g_sector_buf, ent->size)) {
            slot->loaded = 1;
            slot->last_use = ++g_use_clock;
            g_stream_loads++;
            log2("stream load ", id);
        } else {
            slot->loaded = 0;
        }
    }
}

/* ---- collision / line of sight ----------------------------------------- */
static int32_t point_segment_dist2(qeaf_g_fix px, qeaf_g_fix pz,
                                   qeaf_g_fix ax, qeaf_g_fix az,
                                   qeaf_g_fix bx, qeaf_g_fix bz)
{
    int64_t abx = (int64_t)bx - ax;
    int64_t abz = (int64_t)bz - az;
    int64_t apx = (int64_t)px - ax;
    int64_t apz = (int64_t)pz - az;
    int64_t len2 = abx * abx + abz * abz;
    int64_t t = len2 > 0 ? (apx * abx + apz * abz) : 0;
    if(t < 0) t = 0;
    if(t > len2) t = len2;
    int64_t cx = (int64_t)ax * len2 + abx * t;
    int64_t cz = (int64_t)az * len2 + abz * t;
    int64_t dx = ((int64_t)px * len2 - cx) / len2;
    int64_t dz = ((int64_t)pz * len2 - cz) / len2;
    return (int32_t)((dx * dx + dz * dz) >> 16);
}

static void collide(qeaf_g_fix *x, qeaf_g_fix *z)
{
    const int32_t radius = QEAF_G_FX(1) / 3;
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].wall_count; i++) {
            wall_t *w = &g_sectors[s].walls[i];
            int32_t push = 0;
            while(push < 4 &&
                  point_segment_dist2(*x, *z, w->x0, w->z0, w->x1, w->z1)
                  < (radius * radius) >> 16) {
                qeaf_g_fix dx = *x - w->x0;
                qeaf_g_fix dz = *z - w->z0;
                if(dx == 0 && dz == 0) { *x += radius; break; }
                int64_t len = qeaf_g3_vec_length(qeaf_g3_vec(dx, 0, dz));
                if(len <= 0) break;
                *x += (qeaf_g_fix)(((int64_t)dx * radius) / len);
                *z += (qeaf_g_fix)(((int64_t)dz * radius) / len);
                push++;
            }
        }
    }
    if(*x < QEAF_G_FX(-7)) *x = QEAF_G_FX(-7);
    if(*x > QEAF_G_FX(7)) *x = QEAF_G_FX(7);
    if(*z < QEAF_G_FX(-7)) *z = QEAF_G_FX(-7);
    if(*z > QEAF_G_FX(43)) *z = QEAF_G_FX(43);
}

/* Proper 2D segment intersection, used for hitscan line of sight. */
static int segments_cross(qeaf_g_fix ax, qeaf_g_fix az, qeaf_g_fix bx, qeaf_g_fix bz,
                          qeaf_g_fix cx, qeaf_g_fix cz, qeaf_g_fix dx, qeaf_g_fix dz)
{
    int64_t d1 = ((int64_t)dx - cx) * (az - cz) - ((int64_t)dz - cz) * (ax - cx);
    int64_t d2 = ((int64_t)dx - cx) * (bz - cz) - ((int64_t)dz - cz) * (bx - cx);
    int64_t d3 = ((int64_t)bx - ax) * (cz - az) - ((int64_t)bz - az) * (cx - ax);
    int64_t d4 = ((int64_t)bx - ax) * (dz - az) - ((int64_t)bz - az) * (dx - ax);
    return ((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0));
}

static int line_of_sight(qeaf_g_fix tx, qeaf_g_fix tz)
{
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].wall_count; i++) {
            wall_t *w = &g_sectors[s].walls[i];
            if(segments_cross(g_px, g_pz, tx, tz, w->x0, w->z0, w->x1, w->z1))
                return 0;
        }
    }
    return 1;
}

/* ---- gameplay ---------------------------------------------------------- */
static void reset_game(void)
{
    g_px = 0;
    g_pz = 0;
    g_yaw = 0;
    g_crouch = 0;
    g_eye = EYE_STAND;
    g_health = 100;
    g_ammo = 30;
    g_reserve = 120;
    g_grenades = 3;
    g_reload = 0;
    g_fire_cd = 0;
    g_flash = 0;
    g_hurt = 0;
    g_kills = 0;
    g_ticks = 0;
    g_frames = 0;
    g_render_ms = 0;
    g_over = 0;
    g_pitch = 0;
    g_sector_id = 0;
    g_joy_x = g_joy_y = 0;
    g_fire_down = 0;
    g_look_active = 0;
    for(int32_t i = 0; i < MAP_SLOTS; i++) g_sectors[i].loaded = 0;
    g_use_clock = 0;
    g_stream_loads = 0;
    g_stream_evicts = 0;
}

static void player_move(void)
{
    qeaf_g_fix s = qeaf_g3_sin(g_yaw);
    qeaf_g_fix c = qeaf_g3_cos(g_yaw);
    int32_t speed = g_crouch ? MOVE_STEP / 2 : MOVE_STEP;
    int32_t fx = (g_joy_x * speed) / 100;
    int32_t fy = (g_joy_y * speed) / 100;
    g_px += qeaf_g_fx_mul(s, fy) + qeaf_g_fx_mul(c, fx);
    g_pz += qeaf_g_fx_mul(c, fy) - qeaf_g_fx_mul(s, fx);
    collide(&g_px, &g_pz);
}

static void shoot(void)
{
    if(g_reload > 0 || g_fire_cd > 0 || g_over) return;
    if(g_ammo <= 0) { return; }
    g_ammo--;
    g_fire_cd = 6;
    g_flash = 3;
    g_pitch += 7;
    if(g_pitch > 36) g_pitch = 36;
    int32_t best = -1;
    int32_t best_z = 0x7FFFFFFF;
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].enemy_count; i++) {
            enemy_t *e = &g_sectors[s].enemies[i];
            if(e->hp <= 0) continue;
            int32_t vx, vz;
            view_point(e->x, e->z, &vx, &vz);
            if(vz <= NEAR_Z) continue;
            int32_t span = (vz / 24) + 1;          /* forgiving aim cone */
            if(vx < -span || vx > span) continue;
            if(!line_of_sight(e->x, e->z)) continue;
            if(vz < best_z) { best_z = vz; best = s * 100 + i; }
        }
    }
    if(best >= 0) {
        enemy_t *e = &g_sectors[best / 100].enemies[best % 100];
        e->hp -= 12;
        e->hurt = 4;
        if(e->hp <= 0) g_kills++;
    }
}

static void grenade(void)
{
    if(g_grenades <= 0 || g_over) return;
    g_grenades--;
    g_flash = 6;
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].enemy_count; i++) {
            enemy_t *e = &g_sectors[s].enemies[i];
            if(e->hp <= 0) continue;
            int32_t dx = e->x - g_px, dz = e->z - g_pz;
            if((int64_t)dx * dx + (int64_t)dz * dz < (int64_t)QEAF_G_FX(5) * QEAF_G_FX(5)) {
                e->hp -= 50;
                e->hurt = 6;
                if(e->hp <= 0) g_kills++;
            }
        }
    }
}

static void reload(void)
{
    if(g_reload == 0 && g_ammo < 30 && g_reserve > 0) g_reload = 60;
}

static void weapon_update(void)
{
    if(g_fire_cd > 0) g_fire_cd--;
    if(g_flash > 0) g_flash--;
    if(g_hurt > 0) g_hurt--;
    if(g_pitch > 0) g_pitch--;
    if(g_reload > 0) {
        g_reload--;
        if(g_reload == 0) {
            int32_t need = 30 - g_ammo;
            if(need > g_reserve) need = g_reserve;
            g_ammo += need;
            g_reserve -= need;
        }
    }
    if(g_fire_down) shoot();
}

static void enemies_update(void)
{
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        sector_t *sec = &g_sectors[s];
        /* Enemies guard their sector; they do not follow the player out. */
        if(g_px < sec->min_x || g_px >= sec->max_x ||
           g_pz < sec->min_z || g_pz >= sec->max_z) continue;
        for(int32_t i = 0; i < g_sectors[s].enemy_count; i++) {
            enemy_t *e = &g_sectors[s].enemies[i];
            if(e->hp <= 0) continue;
            if(e->hurt > 0) e->hurt--;
            int32_t dx = g_px - e->x;
            int32_t dz = g_pz - e->z;
            int64_t dist2 = (int64_t)dx * dx + (int64_t)dz * dz;
            int64_t reach = (int64_t)QEAF_G_FX(1) * QEAF_G_FX(1);
            if(dist2 > reach) {
                int64_t len = qeaf_g3_vec_length(qeaf_g3_vec(dx, 0, dz));
                if(len > 0) {
                    e->x += (qeaf_g_fix)(((int64_t)dx * (QEAF_G_FX(2) / 100)) / len);
                    e->z += (qeaf_g_fix)(((int64_t)dz * (QEAF_G_FX(2) / 100)) / len);
                }
            } else if(e->attack_cd == 0) {
                g_health -= 2;
                g_hurt = 6;
                e->attack_cd = 90;
                if(g_health <= 0) {
                    g_health = 0;
                    g_over = 1;
                }
            }
            if(e->attack_cd > 0) e->attack_cd--;
        }
    }
}

/* ---- renderer ---------------------------------------------------------- */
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

static void draw_plane(uint16_t *restrict color, uint16_t *restrict depth)
{
    sector_t *cur = sector_for(g_sector_id);
    uint16_t floor_c = cur ? cur->floor_c : (uint16_t)0x7BEF;
    int32_t horizon = HORIZON + g_pitch;
    static const uint16_t sky[6] = {
        0x7D9F, 0x6D5F, 0x551F, 0x44BF, 0x345F, 0x2C1F
    };
    qeaf_g_fix s = qeaf_g3_sin(g_yaw);
    qeaf_g_fix c = qeaf_g3_cos(g_yaw);

    if(horizon < 1) horizon = 1;
    if(horizon > VIEW_H - 1) horizon = VIEW_H - 1;
    for(int32_t y = 0; y < VIEW_H; y++) {
        int32_t dy = y - horizon;
        uint16_t *row = &color[y * VIEW_W];
        uint16_t *dep = &depth[y * VIEW_W];
        if(dy < 0) {
            /* Sky gradient with a sun, depth at the far plane so walls win. */
            int32_t t = (-dy) * 6 / horizon;
            if(t > 5) t = 5;
            uint16_t sc = sky[t];
            uint16_t d = depth16(inv_z(MAX_Z));
            int32_t sun_x = VIEW_W * 3 / 4, sun_y = horizon / 3;
            for(int32_t x = 0; x < VIEW_W; x++) {
                int32_t sx = x - sun_x, sy = y - sun_y;
                row[x] = (sx * sx + sy * sy < 900) ? (uint16_t)0xFFE0 : sc;
                dep[x] = d;
            }
            continue;
        }
        int32_t ady = dy == 0 ? 1 : dy;
        int32_t z = (int32_t)(((int64_t)g_eye * FOCAL) / ady);
        if(z < NEAR_Z) z = NEAR_Z;
        if(z > MAX_Z) z = MAX_Z;
        uint16_t d = depth16(inv_z(z));
        int32_t shade = z < QEAF_G_FX(4) ? 256
                        : z < QEAF_G_FX(8) ? 224
                        : z < QEAF_G_FX(16) ? 176 : 128;
        /* World-space walk across the row: the floor is textured by where a
         * pixel lands in the world, not by screen position, so it slides and
         * rotates correctly with the camera. */
        int32_t lat = (int32_t)(((int64_t)(-VIEW_W / 2) * z) / FOCAL);
        int32_t step = (int32_t)((int64_t)z / FOCAL);
        qeaf_g_fix wx = g_px + qeaf_g_fx_mul(s, z) + qeaf_g_fx_mul(c, lat);
        qeaf_g_fix wz = g_pz + qeaf_g_fx_mul(c, z) - qeaf_g_fx_mul(s, lat);
        qeaf_g_fix dwx = qeaf_g_fx_mul(c, step);
        qeaf_g_fix dwz = -qeaf_g_fx_mul(s, step);
        for(int32_t x = 0; x < VIEW_W; x++) {
            int32_t ix = wx >> 16;
            int32_t iz = wz >> 16;
            int32_t h = (ix * 7 + iz * 13) & 7;
            int32_t sh = (shade * (h < 3 ? 256 : (h < 6 ? 224 : 176))) >> 8;
            uint16_t px = ((ix ^ iz) & 7) == 0 ? fps_dim(floor_c, sh / 2, 256)
                                              : fps_dim(floor_c, sh, 256);
            row[x] = px;
            dep[x] = d;
            wx += dwx;
            wz += dwz;
        }
    }
}

static void draw_wall(const wall_t *wall, uint16_t *restrict color,
                      uint16_t *restrict depth)
{
    int32_t vx0, vz0, vx1, vz1;
    int32_t u0 = 0;
    int32_t u1 = TEX << 16;
    int32_t tex = wall->tex;

    if(tex < 0 || tex >= TEX_COUNT) tex = 0;
    view_point(wall->x0, wall->z0, &vx0, &vz0);
    view_point(wall->x1, wall->z1, &vx1, &vz1);
    if(vz0 < NEAR_Z && vz1 < NEAR_Z) return;
    if(vz0 < NEAR_Z) {
        int32_t t = (int32_t)(((int64_t)(NEAR_Z - vz0) << 16) / (vz1 - vz0));
        vx0 += (int32_t)(((int64_t)(vx1 - vx0) * t) >> 16);
        u0 += (int32_t)(((int64_t)(u1 - u0) * t) >> 16);
        vz0 = NEAR_Z;
    } else if(vz1 < NEAR_Z) {
        int32_t t = (int32_t)(((int64_t)(NEAR_Z - vz0) << 16) / (vz1 - vz0));
        vx1 = vx0 + (int32_t)(((int64_t)(vx1 - vx0) * t) >> 16);
        u1 = u0 + (int32_t)(((int64_t)(u1 - u0) * t) >> 16);
        vz1 = NEAR_Z;
    }
    int32_t sx0 = project_x(vx0, vz0);
    int32_t sx1 = project_x(vx1, vz1);
    int32_t inv0 = inv_z(vz0);
    int32_t inv1 = inv_z(vz1);
    if(sx0 > sx1) {
        int32_t tmp = sx0; sx0 = sx1; sx1 = tmp;
        tmp = inv0; inv0 = inv1; inv1 = tmp;
        tmp = u0; u0 = u1; u1 = tmp;
    }
    if(sx1 <= 0 || sx0 >= VIEW_W) return;
    int32_t xa = sx0 < 0 ? 0 : sx0;
    int32_t xb = sx1 >= VIEW_W ? VIEW_W - 1 : sx1;
    int32_t span = sx1 - sx0;
    if(span <= 0) span = 1;
    int64_t n0 = (int64_t)u0 * inv0;
    int64_t n1 = (int64_t)u1 * inv1;

    for(int32_t x = xa; x <= xb; x++) {
        int32_t t = (int32_t)(((int64_t)(x - sx0) << 16) / span);
        int32_t inv = inv0 + (int32_t)(((int64_t)(inv1 - inv0) * t) >> 16);
        if(inv <= 0) continue;
        int32_t u = (int32_t)((n0 + (((n1 - n0) * t) >> 16)) / inv);
        int32_t tex_x = u >> 16;
        if(tex_x < 0) tex_x = 0;
        if(tex_x >= TEX) tex_x = TEX - 1;
        int32_t z = (int32_t)(((int64_t)1 << 32) / inv);
        uint16_t d = depth16(inv);
        int32_t fog = z < QEAF_G_FX(6) ? 256
                      : z < QEAF_G_FX(12) ? 224
                      : z < QEAF_G_FX(24) ? 176 : 128;
        int32_t top = HORIZON + g_pitch - project_span(WALL_H - g_eye, z);
        int32_t bot = HORIZON + g_pitch + project_span(g_eye, z);
        int32_t vspan = bot - top;
        if(vspan <= 0) continue;
        int32_t ya = top < 0 ? 0 : top;
        int32_t yb = bot >= VIEW_H ? VIEW_H - 1 : bot;
        int32_t dv = (TEX << 16) / vspan;
        int32_t tv = (ya - top) * dv;
        for(int32_t y = ya; y <= yb; y++) {
            int32_t idx = y * VIEW_W + x;
            if(d > depth[idx]) {
                int32_t tex_y = tv >> 16;
                if(tex_y < 0) tex_y = 0;
                if(tex_y >= TEX) tex_y = TEX - 1;
                depth[idx] = d;
                color[idx] = fps_dim(g_tex[tex][tex_y * TEX + tex_x], fog, 256);
            }
            tv += dv;
        }
    }
}

static void draw_enemy(const enemy_t *e, uint16_t *restrict color,
                       uint16_t *restrict depth)
{
    int32_t vx, vz;
    if(e->hp <= 0) return;
    view_point(e->x, e->z, &vx, &vz);
    if(vz <= NEAR_Z) return;
    int32_t cx = project_x(vx, vz);
    int32_t h = project_span(QEAF_G_FX(18) / 10, vz);
    if(h <= 0 || h > 400) return;
    int32_t w = h * ENEMY_W / ENEMY_H;
    if(w <= 0) w = 1;
    int32_t top = HORIZON + g_pitch + project_span(g_eye, vz) - h;
    int32_t left = cx - w / 2;
    uint16_t d = depth16(inv_z(vz));
    for(int32_t dx = 0; dx < w; dx++) {
        int32_t x = left + dx;
        if(x < 0 || x >= VIEW_W) continue;
        int32_t sxp = dx * ENEMY_W / w;
        for(int32_t dy = 0; dy < h; dy++) {
            int32_t y = top + dy;
            if(y < 0 || y >= VIEW_H) continue;
            int32_t syp = dy * ENEMY_H / h;
            uint16_t c = g_enemy_sprite[syp * ENEMY_W + sxp];
            if(c == TRANSPARENT) continue;
            int32_t idx = y * VIEW_W + x;
            if(d <= depth[idx]) continue;
            depth[idx] = d;
            if(e->hurt > 0) c = (uint16_t)((c & 0xF800u) | 0x001Fu);
            color[idx] = c;
        }
    }
}

static void crosshair(uint16_t *color)
{
    int32_t cx = VIEW_W / 2;
    int32_t cy = HORIZON + g_pitch;
    for(int32_t i = -5; i <= 5; i++) {
        if(i > -2 && i < 2) continue;
        color[cy * VIEW_W + cx + i] = 0x07E0;
        color[(cy + i) * VIEW_W + cx] = 0x07E0;
    }
}

static void draw_3d(void)
{
    const qeaf_render_target *target = g_backend.target(&g_soft);
    if(target == NULL || target->color == NULL) return;
    uint16_t *color = target->color;
    uint16_t *depth = qeaf_render_depth_u16(target);
    if(depth == NULL) return;
    sector_stream();
    draw_plane(color, depth);
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].wall_count; i++)
            draw_wall(&g_sectors[s].walls[i], color, depth);
    }
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].enemy_count; i++)
            draw_enemy(&g_sectors[s].enemies[i], color, depth);
    }
    crosshair(color);
}

static void present(void)
{
    if(g_api == NULL) return;
    /* The 16:9 view does not cover the whole 1560x720 canvas, and the canvas
     * is not cleared between frames: repaint the side margins first. */
    g_api->fill_rounded_rect(0, 0, VIEW_X, CANVAS_H, 0, 0x0861);
    g_api->fill_rounded_rect(VIEW_X + VIEW_W * SCALE, 0,
                             CANVAS_W - VIEW_X - VIEW_W * SCALE, CANVAS_H, 0, 0x0861);
    (void)g_backend.end_frame(&g_soft, VIEW_X, 0);
}

/* ---- HUD ---------------------------------------------------------------- */
static void draw_button(int32_t cx, int32_t cy, int32_t r, const char *label,
                        uint16_t color, int32_t active)
{
    int32_t len = 0;
    while(label[len] != '\0') len++;
    if(g_api == NULL) return;
    if(active)
        g_api->fill_rounded_rect(cx - r - 5, cy - r - 5, (r + 5) * 2, (r + 5) * 2,
                                 r + 5, 0xFFFF);
    g_api->fill_rounded_rect(cx - r, cy - r, r * 2, r * 2, r, color);
    g_api->draw_text_ex(cx - len * 7, cy - 12, label, 24, 1, 0xFFFF, color);
}

static int32_t mm_x(qeaf_g_fix v)
{
    return 24 + 75 + (int32_t)(((int64_t)v * 150) / QEAF_G_FX(56));
}

static int32_t mm_z(qeaf_g_fix v)
{
    return 24 + (int32_t)(((int64_t)(v + QEAF_G_FX(8)) * 150) / QEAF_G_FX(56));
}

static void draw_minimap(void)
{
    if(g_api == NULL) return;
    const int32_t x0 = 24, y0 = 24, box = 150;
    g_api->fill_rounded_rect(x0, y0, box, box, box / 2, 0x18E3);
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].wall_count; i++) {
            wall_t *w = &g_sectors[s].walls[i];
            int32_t ax = mm_x(w->x0), ay = mm_z(w->z0);
            int32_t bx = mm_x(w->x1), bz = mm_z(w->z1);
            int32_t steps = 6;
            for(int32_t k = 0; k <= steps; k++) {
                int32_t px = ax + (bx - ax) * k / steps;
                int32_t py = ay + (bz - ay) * k / steps;
                if(px >= x0 && px < x0 + box && py >= y0 && py < y0 + box)
                    g_api->fill_rounded_rect(px, py, 2, 2, 0, 0xFFFF);
            }
        }
        for(int32_t i = 0; i < g_sectors[s].enemy_count; i++) {
            enemy_t *e = &g_sectors[s].enemies[i];
            if(e->hp <= 0) continue;
            int32_t ex = mm_x(e->x), ez = mm_z(e->z);
            if(ex >= x0 && ex < x0 + box && ez >= y0 && ez < y0 + box)
                g_api->fill_rounded_rect(ex - 2, ez - 2, 5, 5, 2, 0xF800);
        }
    }
    {
        int32_t px = mm_x(g_px), pz = mm_z(g_pz);
        g_api->fill_rounded_rect(px - 2, pz - 2, 5, 5, 2, 0x07FF);
    }
}

static void draw_joystick(void)
{
    if(g_api == NULL) return;
    const int32_t cx = JOY_CX, cy = JOY_CY, r = JOY_R;
    int32_t kx = cx + g_joy_x * (r - 30) / 100;
    int32_t ky = cy - g_joy_y * (r - 30) / 100;
    g_api->fill_rounded_rect(cx - r, cy - r, r * 2, r * 2, r, 0x2945);
    g_api->fill_rounded_rect(cx - r + 6, cy - r + 6, r * 2 - 12, r * 2 - 12, r - 6,
                             0x1082);
    g_api->fill_rounded_rect(kx - 30, ky - 30, 60, 60, 30, 0x6B6D);
}

static void draw_weapon(void)
{
    if(g_api == NULL) return;
    int32_t bx = 610, by = 560;
    g_api->fill_rounded_rect(bx, by, 260, 160, 20, 0x2104);
    g_api->fill_rounded_rect(bx + 24, by - 40, 90, 70, 12, 0x3186);
    g_api->fill_rounded_rect(bx + 110, by + 20, 140, 40, 8, 0x39E7);
    g_api->fill_rounded_rect(bx + 175, by - 22, 26, 60, 8, 0x18E3);
    if(g_flash > 0) {
        g_api->fill_rounded_rect(bx + 150, by - 60, 90, 44, 10, 0xFE60);
        g_api->fill_rounded_rect(bx + 175, by - 50, 50, 24, 6, 0xFFE0);
    }
}

static int32_t enemies_alive(void)
{
    int32_t n = 0;
    for(int32_t s = 0; s < MAP_SLOTS; s++) {
        if(!g_sectors[s].loaded) continue;
        for(int32_t i = 0; i < g_sectors[s].enemy_count; i++)
            if(g_sectors[s].enemies[i].hp > 0) n++;
    }
    return n;
}

static void draw_hud(void)
{
    if(g_api == NULL) return;

    /* Health: cross icon + bar, left. */
    g_api->fill_rounded_rect(30, 190, 40, 40, 8, 0x18E3);
    g_api->fill_rounded_rect(46, 196, 8, 28, 4, 0xFFFF);
    g_api->fill_rounded_rect(36, 206, 28, 8, 4, 0xFFFF);
    g_api->fill_rounded_rect(80, 190, 200, 44, 12, 0x18E3);
    g_api->fill_rounded_rect(85, 195, 190, 34, 9, 0x2104);
    {
        int32_t w = 190 * g_health / 100;
        if(w > 0) g_api->fill_rounded_rect(85, 195, w, 34, 9,
                                          g_health > 50 ? 0x07E0
                                                       : (g_health > 20 ? 0xFE60 : 0xF800));
    }
    g_api->draw_text_ex(292, 196, fmt("HP ", g_health), 24, 1, 0xFFFF, 0x1082);

    /* Score strip: kills (blue) / timer (dark) / enemies left (red). */
    {
        int32_t seconds = g_ticks * 16 / 1000;
        char tbuf[16];
        char *p = tbuf;
        p = put_int(p, seconds / 60);
        p = put_str(p, ":");
        if(seconds % 60 < 10) p = put_str(p, "0");
        p = put_int(p, seconds % 60);
        *p = '\0';
        g_api->fill_rounded_rect(600, 12, 140, 64, 12, 0x0A7E);
        g_api->fill_rounded_rect(744, 12, 216, 64, 12, 0x18E3);
        g_api->fill_rounded_rect(964, 12, 140, 64, 12, 0xA000);
        g_api->draw_text_ex(648, 26, fmt("", g_kills), 32, 1, 0xFFFF, 0x0A7E);
        g_api->draw_text_ex(800, 22, tbuf, 40, 1, 0xFFFF, 0x18E3);
        g_api->draw_text_ex(1012, 26, fmt("", enemies_alive()), 32, 1, 0xFFFF, 0xA000);
    }

    /* Ammo, top right. */
    {
        char *p = g_text;
        p = put_int(p, g_ammo);
        p = put_str(p, " / ");
        p = put_int(p, g_reserve);
        *p = '\0';
        g_api->fill_rounded_rect(1290, 20, 246, 72, 16, 0x18E3);
        g_api->draw_text_ex(1306, 42, g_text, 28, 1, 0xFFFF, 0x18E3);
        if(g_reload > 0)
            g_api->draw_text_ex(1306, 96, "RELOADING", 20, 0, 0xFE60, 0x1082);
    }

    draw_minimap();
    draw_joystick();
    draw_button(FIRE_CX, FIRE_CY, FIRE_R, "FIRE", 0xB000, g_fire_down);
    draw_button(RELOAD_CX, RELOAD_CY, SMALL_R, "RELOAD", 0x2965, g_reload > 0);
    draw_button(GRENADE_CX, GRENADE_CY, SMALL_R, "GRENADE", 0x4B40, 0);
    draw_button(CROUCH_CX, CROUCH_CY, SMALL_R, g_crouch ? "STAND" : "CROUCH",
                0x2965, g_crouch);
    draw_weapon();

    if(g_over) {
        g_api->fill_rounded_rect(480, 240, 600, 220, 24, 0x1082);
        g_api->draw_text_ex(600, 290, "GAME OVER", 48, 1, 0xF800, 0x1082);
        g_api->draw_text_ex(620, 380, "TAP TO RESTART", 28, 0, 0xFFFF, 0x1082);
    }
}

/* ---- lifecycle ---------------------------------------------------------- */
static void render(void)
{
    int64_t t0 = g_v8 != NULL ? (int64_t)g_v8->now_ms() : 0;
    qeaf_render_camera camera;
    camera.eye.x = g_px;
    camera.eye.y = g_eye;
    camera.eye.z = g_pz;
    camera.yaw = g_yaw;
    camera.pitch = g_pitch;
    camera.fov = 192;
    camera.near_z = NEAR_Z;
    camera.far_z = MAX_Z;
    if(g_backend.begin_frame(&g_soft, &camera) == QEAF_RENDER_OK) {
        draw_3d();
        present();
    }
    draw_hud();
    if(g_v8 != NULL) g_render_ms += (int32_t)((int64_t)g_v8->now_ms() - t0);
    g_frames++;
}

void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 6) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    g_api->log_utf8("fps-shooter: create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    build_textures();
    reset_game();
    g_soft.api = g_api;
    g_soft.color = g_color;
    g_soft.depth = g_depth;
    g_soft.depth_format = QEAF_RENDER_DEPTH_U16;
    g_soft.present_row = g_row;
    g_soft.scale = SCALE;
    qeaf_soft_backend_make(&g_backend);
    if(g_backend.init(&g_soft, VIEW_W, VIEW_H) != QEAF_RENDER_OK)
        g_api->log_utf8("fps-shooter: render backend init failed");
    if(!map_open()) g_api->log_utf8("fps-shooter: map open failed");
    g_api->log_utf8("fps-shooter: start");
    render();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    if(event->type == QEAF_INPUT_KEY && event->pressed) {
        if(event->code == 108 || event->code == 82) g_joy_y = 100;
        return;
    }
    if(event->type != QEAF_INPUT_TOUCH) return;
    int32_t x = event->x;
    int32_t y = event->y;

    if(g_over) {
        if(event->pressed) { reset_game(); render(); }
        return;
    }
    if(!event->pressed) {
        g_joy_x = g_joy_y = 0;
        g_fire_down = 0;
        g_look_active = 0;
        return;
    }

    /* Joystick. */
    if(x < 340 && y > 400) {
        g_joy_x = clamp32((x - JOY_CX) * 100 / JOY_R, -100, 100);
        g_joy_y = clamp32((JOY_CY - y) * 100 / JOY_R, -100, 100);
        return;
    }
    if(x > 1130 && x < 1250 && y > 410 && y < 530) { reload(); return; }
    if(x > 1130 && x < 1250 && y > 580 && y < 700) { grenade(); return; }
    if(x > 970 && x < 1090 && y > 580 && y < 700) {
        g_crouch = !g_crouch;
        g_eye = g_crouch ? EYE_CROUCH : EYE_STAND;
        return;
    }
    /* Fire. */
    if(x > 1290 && y > 450) {
        g_fire_down = 1;
        shoot();
        return;
    }
    /* Anywhere else: drag to look. */
    if(!g_look_active) {
        g_look_active = 1;
        g_look_x = x;
    } else {
        g_yaw = (g_yaw + (x - g_look_x) * 4) & (QEAF_G3_TURN - 1);
        g_look_x = x;
    }
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)now_ms;
    (void)dt_ms;
    if(g_api == NULL) return -1;
    if(!g_over) {
        g_ticks++;
        player_move();
        enemies_update();
        weapon_update();
    }
    render();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    if(g_api != NULL) g_api->log_utf8("fps-shooter: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_api != NULL) g_api->log_utf8("fps-shooter: resume");
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    if(g_api != NULL) {
        g_api->log_utf8("fps-shooter: stop");
        log2("fps frames ", g_frames);
        log2("fps render_ms ", g_render_ms);
        log2("stream loads ", g_stream_loads);
        log2("stream evicts ", g_stream_evicts);
        log2("kills ", g_kills);
        log2("health ", g_health);
        log2("player x ", g_px >> 16);
        log2("player z ", g_pz >> 16);
    }
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    if(g_backend.shutdown != NULL) g_backend.shutdown(&g_soft);
    g_api = NULL;
    g_v8 = NULL;
}
