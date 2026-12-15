/* VQEAF Flappy Bird — native QEAPP v6 sample.
 *
 * The whole game is freestanding: no libc, no heap, no clock and no texture
 * decoder. The bird, pipes, clouds and ground are painted with the v6
 * rounded-rectangle/blit entries every frame, which keeps the art simple and
 * avoids alpha or PNG support that the ABI does not have.
 *
 * ABI v6 has no timer. The runtime calls on_input() for touch events, so the
 * game treats every event as a 32 ms step (two 16 ms physics steps). A tap
 * flaps; release events keep the world moving. This is the same event-clock
 * model used by the other native game samples.
 */
#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"

#define CANVAS_W 720
#define CANVAS_H 1560
#define GROUND_Y 1420

#define STEP_MS 16
#define STEPS_PER_EVENT 3

#define BIRD_X 160
#define BIRD_H 64
#define BIRD_HIT_X (BIRD_X + 16)
#define BIRD_HIT_W 58
#define BIRD_HIT_Y 12
#define BIRD_HIT_H 40

#define GRAVITY QEAF_G_FX(1500)
#define FLAP_VY QEAF_G_FX(-540)
#define MAX_FALL QEAF_G_FX(900)

#define PIPE_W 140
#define PIPE_CAP_H 38
#define PIPE_GAP 360
#define PIPE_SPEED QEAF_G_FX(300)
#define PIPE_SPACING 450
#define PIPE_COUNT 3

enum {
    STATE_READY = 0,
    STATE_PLAYING = 1,
    STATE_OVER = 2
};

typedef struct {
    int active;
    int scored;
    qeaf_g_fix x;
    int32_t gap_y;
} flappy_pipe_t;

static qeaf_game_t g_game;
static qeaf_g_particles_t g_fx;
static flappy_pipe_t g_pipes[PIPE_COUNT];

static qeaf_g_fix g_bird_y;
static qeaf_g_fix g_bird_vy;
static qeaf_g_fix g_cloud_x[4];

static int32_t g_state;
static int32_t g_score;
static int32_t g_best;
static int32_t g_flaps;
static int32_t g_attempts;
static int32_t g_wing_frame;
static int32_t g_wing_ms;
static int32_t g_clock_ms;
static int32_t g_ground_offset;

static char g_line[128];

/* ---- colours ------------------------------------------------------------- */
#define C_SKY_0  QEAF_MD_RGB565(80, 166, 235)
#define C_SKY_1  QEAF_MD_RGB565(104, 187, 241)
#define C_SKY_2  QEAF_MD_RGB565(131, 204, 245)
#define C_SKY_3  QEAF_MD_RGB565(158, 218, 248)
#define C_SKY_4  QEAF_MD_RGB565(184, 229, 250)
#define C_SKY_5  QEAF_MD_RGB565(206, 238, 251)
#define C_CLOUD  QEAF_MD_RGB565(248, 252, 255)
#define C_SUN    QEAF_MD_RGB565(255, 235, 145)

#define C_PIPE_OUTER QEAF_MD_RGB565(38, 116, 53)
#define C_PIPE       QEAF_MD_RGB565(74, 173, 80)
#define C_PIPE_HI    QEAF_MD_RGB565(151, 219, 113)

#define C_GRASS      QEAF_MD_RGB565(83, 176, 70)
#define C_GRASS_HI   QEAF_MD_RGB565(137, 211, 91)
#define C_DIRT       QEAF_MD_RGB565(177, 133, 82)
#define C_DIRT_DARK  QEAF_MD_RGB565(139, 101, 62)

#define C_BIRD       QEAF_MD_RGB565(255, 205, 45)
#define C_BIRD_HI    QEAF_MD_RGB565(255, 231, 117)
#define C_BIRD_DARK  QEAF_MD_RGB565(130, 78, 23)
#define C_WING       QEAF_MD_RGB565(248, 145, 35)
#define C_WING_HI    QEAF_MD_RGB565(255, 184, 74)
#define C_BEAK       QEAF_MD_RGB565(242, 105, 45)
#define C_BELLY      QEAF_MD_RGB565(255, 246, 194)
#define C_WHITE      QEAF_MD_RGB565(255, 255, 255)
#define C_INK        QEAF_MD_RGB565(35, 38, 42)
#define C_CARD       QEAF_MD_RGB565(250, 250, 252)
#define C_CARD_DARK  QEAF_MD_RGB565(20, 51, 74)
#define C_GOLD       QEAF_MD_RGB565(255, 218, 76)

/* ---- tiny string builder (no libc sprintf) ------------------------------- */
static char *put_str(char *p, const char *text)
{
    while(*text != '\0') *p++ = *text++;
    return p;
}

static char *put_int(char *p, int32_t value)
{
    char digits[12];
    int32_t n = 0;
    if(value < 0) {
        *p++ = '-';
        value = -value;
    }
    if(value == 0) {
        *p++ = '0';
        return p;
    }
    while(value > 0 && n < 12) {
        digits[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static void log_text(const char *text)
{
    if(g_game.api != NULL) g_game.api->log_utf8(text);
}

static void log_int(const char *label, int32_t value)
{
    char *p = g_line;
    p = put_str(p, label);
    p = put_int(p, value);
    *p = '\0';
    log_text(g_line);
}

static void log_pair(const char *label, int32_t a, const char *sep, int32_t b)
{
    char *p = g_line;
    p = put_str(p, label);
    p = put_int(p, a);
    p = put_str(p, sep);
    p = put_int(p, b);
    *p = '\0';
    log_text(g_line);
}

/* ---- drawing helpers ----------------------------------------------------- */
static void fill(const qeaf_app_api_v6 *api, int x, int y, int w, int h,
                 int radius, uint16_t colour)
{
    if(api == NULL || api->fill_rounded_rect == NULL) return;
    if(w <= 0 || h <= 0) return;
    (void)api->fill_rounded_rect(x, y, w, h, radius, colour);
}

static void text_center(const qeaf_app_api_v6 *api, int x, int y, int w, int h,
                        const char *text, uint32_t size, uint32_t weight,
                        uint16_t fg, uint16_t bg)
{
    qeaf_md_text_centered(api, x, y, w, h, text, size, weight, fg, bg);
}

static void draw_sky(const qeaf_app_api_v6 *api)
{
    static const uint16_t bands[6] = {
        C_SKY_0, C_SKY_1, C_SKY_2, C_SKY_3, C_SKY_4, C_SKY_5
    };
    int32_t band_h = GROUND_Y / 6;
    for(int32_t i = 0; i < 6; i++) {
        int32_t y = i * band_h;
        int32_t h = (i == 5) ? GROUND_Y - y : band_h + 1;
        fill(api, 0, y, CANVAS_W, h, 0, bands[i]);
    }

    fill(api, 545, 95, 110, 110, 55, C_SUN);
    fill(api, 565, 115, 70, 70, 35, QEAF_MD_RGB565(255, 245, 177));
}

static void draw_cloud(const qeaf_app_api_v6 *api, int x, int y)
{
    fill(api, x, y, 118, 54, 27, C_CLOUD);
    fill(api, x + 40, y - 27, 86, 86, 43, C_CLOUD);
    fill(api, x + 94, y + 5, 96, 52, 26, C_CLOUD);
}

static void draw_pipe(const qeaf_app_api_v6 *api, const flappy_pipe_t *pipe)
{
    if(!pipe->active) return;

    int32_t x = qeaf_g_fx_round(pipe->x);
    if(x > CANVAS_W || x + PIPE_W < 0) return;

    int32_t gap_top = pipe->gap_y - PIPE_GAP / 2;
    int32_t gap_bottom = pipe->gap_y + PIPE_GAP / 2;
    if(gap_top < PIPE_CAP_H + 8) gap_top = PIPE_CAP_H + 8;
    if(gap_bottom > GROUND_Y - PIPE_CAP_H - 8)
        gap_bottom = GROUND_Y - PIPE_CAP_H - 8;

    /* Top pipe body and its wider cap. */
    fill(api, x, -24, PIPE_W, gap_top - PIPE_CAP_H + 24, 14, C_PIPE_OUTER);
    fill(api, x + 10, -24, PIPE_W - 20, gap_top - PIPE_CAP_H + 24, 10, C_PIPE);
    fill(api, x + 22, -24, 22, gap_top - PIPE_CAP_H + 24, 10, C_PIPE_HI);
    fill(api, x - 14, gap_top - PIPE_CAP_H, PIPE_W + 28, PIPE_CAP_H, 9,
         C_PIPE_OUTER);
    fill(api, x - 7, gap_top - PIPE_CAP_H + 6, PIPE_W + 14,
         PIPE_CAP_H - 12, 6, C_PIPE);
    fill(api, x + 3, gap_top - PIPE_CAP_H + 10, 22, PIPE_CAP_H - 20, 6,
         C_PIPE_HI);

    /* Bottom pipe body and cap. */
    fill(api, x, gap_bottom + PIPE_CAP_H, PIPE_W,
         GROUND_Y - (gap_bottom + PIPE_CAP_H), 14, C_PIPE_OUTER);
    fill(api, x + 10, gap_bottom + PIPE_CAP_H, PIPE_W - 20,
         GROUND_Y - (gap_bottom + PIPE_CAP_H), 10, C_PIPE);
    fill(api, x + 22, gap_bottom + PIPE_CAP_H, 22,
         GROUND_Y - (gap_bottom + PIPE_CAP_H), 10, C_PIPE_HI);
    fill(api, x - 14, gap_bottom, PIPE_W + 28, PIPE_CAP_H, 9, C_PIPE_OUTER);
    fill(api, x - 7, gap_bottom + 6, PIPE_W + 14, PIPE_CAP_H - 12, 6, C_PIPE);
    fill(api, x + 3, gap_bottom + 10, 22, PIPE_CAP_H - 20, 6, C_PIPE_HI);
}

static void draw_ground(const qeaf_app_api_v6 *api)
{
    fill(api, 0, GROUND_Y, CANVAS_W, CANVAS_H - GROUND_Y, 0, C_DIRT);
    fill(api, 0, GROUND_Y, CANVAS_W, 30, 0, C_GRASS);
    fill(api, 0, GROUND_Y + 30, CANVAS_W, 7, 0, C_GRASS_HI);
    fill(api, 0, GROUND_Y + 37, CANVAS_W, 5, 0, C_DIRT_DARK);

    int32_t off = g_ground_offset % 84;
    for(int32_t x = -off; x < CANVAS_W; x += 84) {
        fill(api, x, GROUND_Y + 44, 46, 22, 0, C_DIRT_DARK);
        fill(api, x + 62, GROUND_Y + 90, 30, 16, 0, C_DIRT_DARK);
        fill(api, x + 18, GROUND_Y + 126, 52, 12, 0, C_DIRT_DARK);
    }
    for(int32_t x = -off; x < CANVAS_W; x += 84) {
        fill(api, x + 8, GROUND_Y + 8, 10, 12, 5, C_GRASS_HI);
        fill(api, x + 30, GROUND_Y + 4, 8, 16, 4, C_GRASS_HI);
        fill(api, x + 52, GROUND_Y + 10, 10, 10, 5, C_GRASS_HI);
    }
}

static void draw_bird(const qeaf_app_api_v6 *api)
{
    static const int32_t wing_dy[3] = { -8, 0, 8 };
    int32_t x = BIRD_X;
    int32_t y = qeaf_g_fx_round(g_bird_y);
    int32_t wing = wing_dy[g_wing_frame];

    /* Tail, body and head have a dark offset outline so the yellow bird
     * remains readable over both the sky and the green pipes. */
    fill(api, x - 8, y + 30, 30, 22, 10, C_BIRD_DARK);
    fill(api, x - 4, y + 33, 24, 16, 8, C_WING);
    fill(api, x + 2, y + 6, 78, 54, 27, C_BIRD_DARK);
    fill(api, x + 6, y + 10, 70, 46, 23, C_BIRD);
    fill(api, x + 38, y - 3, 52, 52, 26, C_BIRD_DARK);
    fill(api, x + 41, y, 46, 46, 23, C_BIRD);
    fill(api, x + 15, y + 36, 42, 15, 7, C_BELLY);

    /* Wing: three positions driven by the event clock. */
    fill(api, x - 5, y + 24 + wing, 48, 28, 14, C_BIRD_DARK);
    fill(api, x - 1, y + 27 + wing, 41, 22, 11, C_WING);
    fill(api, x + 6, y + 30 + wing, 24, 10, 5, C_WING_HI);

    /* Beak and eye. */
    fill(api, x + 74, y + 24, 34, 19, 9, C_BIRD_DARK);
    fill(api, x + 77, y + 27, 28, 13, 6, C_BEAK);
    fill(api, x + 62, y + 8, 22, 22, 11, C_BIRD_DARK);
    fill(api, x + 65, y + 11, 16, 16, 8, C_WHITE);
    fill(api, x + 71, y + 15, 8, 8, 4, C_INK);

    /* A highlight makes the head read as a round shape at 720 px. */
    fill(api, x + 48, y + 3, 16, 8, 4, C_BIRD_HI);
}

static void draw_hud(const qeaf_app_api_v6 *api)
{
    int32_t w = 190, h = 90, x = (CANVAS_W - w) / 2, y = 42;
    char score[12];
    char *p = put_int(score, g_score);
    *p = '\0';

    fill(api, x, y, w, h, 28, C_CARD_DARK);
    text_center(api, x, y, w, h, score, 64, QEAF_TEXT_WEIGHT_BOLD,
                C_WHITE, C_CARD_DARK);
}

static void draw_ready_overlay(const qeaf_app_api_v6 *api)
{
    fill(api, 48, 176, 624, 104, 32, C_CARD_DARK);
    text_center(api, 48, 176, 624, 104, "FLAPPY BIRD", 56,
                QEAF_TEXT_WEIGHT_BOLD, C_WHITE, C_CARD_DARK);

    fill(api, 126, 1016, 468, 96, 28, C_CARD);
    text_center(api, 126, 1016, 468, 96, "TAP TO FLAP", 40,
                QEAF_TEXT_WEIGHT_BOLD, C_INK, C_CARD);

    char best[24];
    char *p = put_str(best, "BEST ");
    p = put_int(p, g_best);
    *p = '\0';
    fill(api, 218, 1128, 284, 66, 22, C_CARD);
    text_center(api, 218, 1128, 284, 66, best, 32,
                QEAF_TEXT_WEIGHT_REGULAR, C_INK, C_CARD);
}

static void draw_over_overlay(const qeaf_app_api_v6 *api)
{
    const int32_t x = 58, y = 430, w = 604, h = 566;
    if(api->draw_elevation != NULL)
        (void)api->draw_elevation(x, y, w, h, 34, QEAF_ELEVATION_HIGH);
    fill(api, x, y, w, h, 34, C_CARD);

    text_center(api, x, y + 34, w, 76, "GAME OVER", 48,
                QEAF_TEXT_WEIGHT_BOLD, C_INK, C_CARD);
    text_center(api, x, y + 124, w, 34, "SCORE", 24,
                QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, C_CARD);

    char score[12];
    char *p = put_int(score, g_score);
    *p = '\0';
    text_center(api, x, y + 158, w, 92, score, 64,
                QEAF_TEXT_WEIGHT_BOLD, C_INK, C_CARD);

    text_center(api, x, y + 268, w, 34, "BEST", 24,
                QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, C_CARD);

    char best[12];
    p = put_int(best, g_best);
    *p = '\0';
    text_center(api, x, y + 300, w, 60, best, 40,
                QEAF_TEXT_WEIGHT_BOLD, C_INK, C_CARD);

    fill(api, x + 132, y + 414, w - 264, 76, 24, C_CARD_DARK);
    text_center(api, x + 132, y + 414, w - 264, 76, "TAP TO RETRY", 30,
                QEAF_TEXT_WEIGHT_BOLD, C_WHITE, C_CARD_DARK);
}

static void draw_scene(void)
{
    const qeaf_app_api_v6 *api = g_game.api;
    if(api == NULL) return;

    draw_sky(api);
    for(int32_t i = 0; i < 4; i++)
        draw_cloud(api, qeaf_g_fx_round(g_cloud_x[i]), 210 + i * 135);
    for(int32_t i = 0; i < PIPE_COUNT; i++) draw_pipe(api, &g_pipes[i]);
    draw_ground(api);
    draw_bird(api);
    qeaf_g_particles_draw(api, &g_fx);

    if(g_state == STATE_PLAYING) {
        draw_hud(api);
    } else if(g_state == STATE_READY) {
        draw_ready_overlay(api);
    } else {
        draw_over_overlay(api);
    }
}

/* ---- game state ---------------------------------------------------------- */
static qeaf_rect_t bird_hitbox(void)
{
    return qeaf_g_rect(BIRD_HIT_X, qeaf_g_fx_round(g_bird_y) + BIRD_HIT_Y,
                       BIRD_HIT_W, BIRD_HIT_H);
}

static int32_t random_gap(void)
{
    return qeaf_g_rand_range(&g_game, 320, 1000);
}

static void clear_pipes(void)
{
    for(int32_t i = 0; i < PIPE_COUNT; i++) {
        g_pipes[i].active = 0;
        g_pipes[i].scored = 0;
        g_pipes[i].x = 0;
        g_pipes[i].gap_y = 620;
    }
}

static void spawn_pipe_at_gap(qeaf_g_fix x, int32_t gap_y)
{
    for(int32_t i = 0; i < PIPE_COUNT; i++) {
        if(g_pipes[i].active) continue;
        g_pipes[i].active = 1;
        g_pipes[i].scored = 0;
        g_pipes[i].x = x;
        g_pipes[i].gap_y = gap_y;
        return;
    }
}

static void spawn_pipe_at(qeaf_g_fix x)
{
    spawn_pipe_at_gap(x, random_gap());
}

static void reset_world(void)
{
    g_bird_y = QEAF_G_FX(600);
    g_bird_vy = 0;
    g_state = STATE_READY;
    g_score = 0;
    g_flaps = 0;
    g_wing_frame = 1;
    g_wing_ms = 0;
    g_clock_ms = 0;
    g_ground_offset = 0;

    for(int32_t i = 0; i < 4; i++)
        g_cloud_x[i] = QEAF_G_FX(40 + i * 235);
    clear_pipes();
    qeaf_g_particles_init(&g_fx, 0xC0FFEEu);
}

static void start_playing(void)
{
    g_state = STATE_PLAYING;
    g_attempts++;
    g_game.rng = 0x9E3779B9u + (uint32_t)g_attempts * 0x85EBCA6Bu;
    g_bird_vy = 0;
    spawn_pipe_at_gap(QEAF_G_FX(CANVAS_W + 80), 600);
    spawn_pipe_at(QEAF_G_FX(CANVAS_W + 80 + PIPE_SPACING));
    spawn_pipe_at(QEAF_G_FX(CANVAS_W + 80 + PIPE_SPACING * 2));
    g_flaps++;
    g_bird_vy = FLAP_VY;
    g_wing_frame = 0;
    g_wing_ms = 0;
    (void)qeaf_g_particles_burst(&g_fx, BIRD_X + 12,
                                 qeaf_g_fx_round(g_bird_y) + 38,
                                 C_BIRD_HI, 5, QEAF_G_FX(90), 260, 5);
    log_pair("start pipes=", PIPE_COUNT, " score=", 0);
    log_int("flap y=", qeaf_g_fx_round(g_bird_y));
}

static void end_game(const char *cause)
{
    if(g_state != STATE_PLAYING) return;
    g_state = STATE_OVER;
    g_bird_vy = 0;
    if(g_score > g_best) g_best = g_score;

    int32_t bx = BIRD_X + 40;
    int32_t by = qeaf_g_fx_round(g_bird_y) + 30;
    (void)qeaf_g_particles_burst(&g_fx, bx, by, C_BEAK, 10,
                                 QEAF_G_FX(190), 520, 7);
    (void)qeaf_g_particles_burst(&g_fx, bx, by, C_GOLD, 6,
                                 QEAF_G_FX(120), 420, 5);
    log_int("game over score=", g_score);
    log_text(cause);
}

static void maintain_pipes(void)
{
    for(;;) {
        int32_t active = 0;
        qeaf_g_fix max_x = QEAF_G_FX(0);
        for(int32_t i = 0; i < PIPE_COUNT; i++) {
            if(!g_pipes[i].active) continue;
            active++;
            if(g_pipes[i].x > max_x) max_x = g_pipes[i].x;
        }
        if(active >= PIPE_COUNT) return;
        if(active == 0)
            spawn_pipe_at(QEAF_G_FX(CANVAS_W + 80));
        else
            spawn_pipe_at(max_x + QEAF_G_FX(PIPE_SPACING));
    }
}

static void step_world(int32_t dt_ms)
{
    if(g_state != STATE_PLAYING || g_game.paused) return;

    g_game.steps++;
    g_game.clock_ms += dt_ms;
    g_clock_ms += dt_ms;

    g_wing_ms += dt_ms;
    if(g_wing_ms >= 110) {
        g_wing_ms -= 110;
        g_wing_frame = (g_wing_frame + 1) % 3;
    }

    /* Parallax clouds. They move at a fraction of the pipe speed. */
    qeaf_g_fix cloud_dx = (qeaf_g_fix)(((int64_t)QEAF_G_FX(28) * dt_ms) / 1000);
    for(int32_t i = 0; i < 4; i++) {
        g_cloud_x[i] -= cloud_dx;
        if(g_cloud_x[i] < QEAF_G_FX(-240))
            g_cloud_x[i] += QEAF_G_FX(CANVAS_W + 360);
    }

    /* Bird physics. */
    g_bird_vy += (qeaf_g_fix)(((int64_t)GRAVITY * dt_ms) / 1000);
    if(g_bird_vy > MAX_FALL) g_bird_vy = MAX_FALL;
    g_bird_y += (qeaf_g_fix)(((int64_t)g_bird_vy * dt_ms) / 1000);
    if(g_bird_y < 0) {
        g_bird_y = 0;
        if(g_bird_vy < 0) g_bird_vy = 0;
    }

    /* Pipe motion, scoring and respawn. */
    qeaf_g_fix pipe_dx = (qeaf_g_fix)(((int64_t)PIPE_SPEED * dt_ms) / 1000);
    for(int32_t i = 0; i < PIPE_COUNT; i++) {
        flappy_pipe_t *pipe = &g_pipes[i];
        if(!pipe->active) continue;
        pipe->x -= pipe_dx;

        int32_t px = qeaf_g_fx_round(pipe->x);
        if(px + PIPE_W < -24) {
            pipe->active = 0;
            continue;
        }
        if(!pipe->scored && px + PIPE_W < BIRD_X) {
            pipe->scored = 1;
            g_score++;
            (void)qeaf_g_particles_burst(&g_fx, BIRD_X - 20, pipe->gap_y, C_GOLD,
                                         8, QEAF_G_FX(130), 420, 6);
            log_int("score=", g_score);
        }
    }
    maintain_pipes();
    g_ground_offset = (g_ground_offset + 8) % 84;

    /* Collision: ground first, then every live pipe. */
    qeaf_rect_t bird = bird_hitbox();
    if(qeaf_g_fx_round(g_bird_y) + BIRD_H >= GROUND_Y) {
        g_bird_y = QEAF_G_FX(GROUND_Y - BIRD_H);
        end_game("cause=ground");
        return;
    }

    for(int32_t i = 0; i < PIPE_COUNT; i++) {
        flappy_pipe_t *pipe = &g_pipes[i];
        if(!pipe->active) continue;
        int32_t px = qeaf_g_fx_round(pipe->x);
        if(px > CANVAS_W || px + PIPE_W < 0) continue;
        int32_t gap_top = pipe->gap_y - PIPE_GAP / 2;
        int32_t gap_bottom = pipe->gap_y + PIPE_GAP / 2;
        qeaf_rect_t top = qeaf_g_rect(px, 0, PIPE_W, gap_top);
        qeaf_rect_t bottom = qeaf_g_rect(px, gap_bottom, PIPE_W,
                                         GROUND_Y - gap_bottom);
        if(qeaf_g_rect_overlaps(bird, top) || qeaf_g_rect_overlaps(bird, bottom)) {
            end_game("cause=pipe");
            return;
        }
    }

    qeaf_g_particles_step(&g_fx, dt_ms);
}

static void redraw(void)
{
    draw_scene();
}

/* ---- lifecycle ----------------------------------------------------------- */
void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_game.api = api;
    g_state = STATE_READY;
    log_text("Flappy Bird v6: create");
    return &g_game;
}

int start(void *handle)
{
    (void)handle;
    if(g_game.api == NULL) return -1;
    qeaf_g_begin(&g_game, g_game.api, CANVAS_W, CANVAS_H);
    reset_world();
    log_text("Flappy Bird v6: start");
    redraw();
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_game.api == NULL || event == NULL) return;

    qeaf_g_input_begin(&g_game.input);
    if(!qeaf_g_input_feed(&g_game.input, event)) return;

    int32_t pressed = g_game.input.pressed_edge;

    if(g_state == STATE_READY) {
        if(!pressed) return;
        start_playing();
        for(int32_t i = 0; i < STEPS_PER_EVENT; i++) step_world(STEP_MS);
        redraw();
        return;
    }

    if(g_state == STATE_OVER) {
        if(pressed) {
            reset_world();
            start_playing();
            log_int("retry attempt=", g_attempts);
            for(int32_t i = 0; i < STEPS_PER_EVENT; i++) step_world(STEP_MS);
        } else {
            qeaf_g_particles_step(&g_fx, STEP_MS * STEPS_PER_EVENT);
        }
        redraw();
        return;
    }

    if(pressed) {
        g_bird_vy = FLAP_VY;
        g_wing_frame = 0;
        g_wing_ms = 0;
        g_flaps++;
        (void)qeaf_g_particles_burst(&g_fx, BIRD_X + 6,
                                     qeaf_g_fx_round(g_bird_y) + 42,
                                     C_BIRD_HI, 5, QEAF_G_FX(100), 260, 5);
        log_pair("flap y=", qeaf_g_fx_round(g_bird_y), " vy=",
                 qeaf_g_fx_to_int(g_bird_vy));
    }

    for(int32_t i = 0; i < STEPS_PER_EVENT; i++) step_world(STEP_MS);
    redraw();
}

int pause(void *handle)
{
    (void)handle;
    g_game.paused = 1;
    log_text("Flappy Bird v6: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    g_game.paused = 0;
    log_text("Flappy Bird v6: resume");
    redraw();
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    log_pair("final score=", g_score, " best=", g_best);
    log_pair("flaps=", g_flaps, " steps=", g_game.steps);
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_game.api = NULL;
}
