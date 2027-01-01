/* pixelfx demo (ABI v7): baked pixelfx clips plus a live effect drawn with the
 * C core. Touch anywhere to set off the next effect there. */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_pixelfx.h"
#include "pfx_impacts_hit_spark.h"
#include "pfx_pickups_coin_spin.h"
#include "pfx_explosions_small_explosion.h"

#define FB_W 360 /* drawn at half size, shown 2x on the 720-wide canvas */
#define FB_H 780
#define ORB 64

typedef struct {
    const qeaf_app_api_v7 *api;
    qeaf_pfx_clip_t spark, coin, boom;
    const qeaf_pfx_clip_t *shot;
    uint32_t ms, shot_ms;
    int x, y, taps;
} demo_t;

static demo_t demo;
static uint16_t fb[FB_W * FB_H];
static uint16_t row[FB_W * 2];
static uint32_t orb_color[ORB * ORB], orb_light[ORB * ORB];

/* a pulsing orb with orbiting motes, computed every frame */
static void draw_orb(uint32_t ms)
{
    qeaf_pfx_canvas_t p;
    double t = ms / 1000.0, beat = qeaf_pfx_sin(t * 4);
    qeaf_pfx_init(&p, orb_color, orb_light, ORB, ORB);
    qeaf_pfx_clear(&p);
    qeaf_pfx_place(&p, ORB / 2, ORB / 2, 0, 0);
    qeaf_pfx_circle(&p, 0, 0, 9 + beat, qeaf_pfx_ramp(QEAF_PFX_PAL_ARCANE, 0.45), 1);
    qeaf_pfx_circle(&p, -1, -1, 6 + beat, qeaf_pfx_ramp(QEAF_PFX_PAL_ARCANE, 0.65), 1);
    qeaf_pfx_circle(&p, -2, -2, 2.5, qeaf_pfx_ramp(QEAF_PFX_PAL_ARCANE, 0.95), 1);
    for(int i = 0; i < 6; i++) {
        double a = t * 2 + i * QEAF_PFX_TAU / 6;
        double x = qeaf_pfx_cos(a) * 20, y = qeaf_pfx_sin(a) * 8;
        qeaf_pfx_px(&p, x, y, qeaf_pfx_ramp(QEAF_PFX_PAL_ARCANE, 0.9));
        qeaf_pfx_glow(&p, x, y, 5, qeaf_pfx_ramp(QEAF_PFX_PAL_ARCANE, 0.6), 0.6);
    }
    qeaf_pfx_glow(&p, 0, 0, 30, qeaf_pfx_ramp(QEAF_PFX_PAL_ARCANE, 0.55), 0.45 + 0.1 * beat);
    qeaf_pfx_composite(&p, fb, FB_W, FB_H, FB_W / 2 - ORB, 40, 2);
}

static void redraw(demo_t *d)
{
    for(int i = 0; i < FB_W * FB_H; i++) fb[i] = 0x18a4; /* dark blue-grey */
    draw_orb(d->ms);
    (void)qeaf_pfx_draw(&d->coin, qeaf_pfx_frame_at(&d->coin, d->ms), fb, FB_W, FB_H, FB_W / 2, 560, 0);
    if(d->shot) {
        int32_t f = qeaf_pfx_frame_at(d->shot, d->ms - d->shot_ms);
        if(f < 0) d->shot = 0;
        else (void)qeaf_pfx_draw(d->shot, f, fb, FB_W, FB_H, d->x, d->y, 0);
    }
    for(int y = 0; y < FB_H; y++) {
        for(int x = 0; x < FB_W; x++) row[2 * x] = row[2 * x + 1] = fb[y * FB_W + x];
        (void)d->api->blit_pixels(0, 2 * y, FB_W * 2, 1, FB_W * 2, row);
        (void)d->api->blit_pixels(0, 2 * y + 1, FB_W * 2, 1, FB_W * 2, row);
    }
}

void *create(const qeaf_app_api_v7 *api)
{
    if(!api || !api->blit_pixels) return 0;
    demo.api = api;
    demo.shot = 0;
    demo.ms = 0;
    demo.taps = 0;
    if(qeaf_pfx_open(&demo.spark, pfx_impacts_hit_spark, sizeof pfx_impacts_hit_spark) ||
       qeaf_pfx_open(&demo.coin, pfx_pickups_coin_spin, sizeof pfx_pickups_coin_spin) ||
       qeaf_pfx_open(&demo.boom, pfx_explosions_small_explosion, sizeof pfx_explosions_small_explosion))
        return 0;
    return &demo;
}

int start(void *handle) { redraw((demo_t *)handle); return 0; }

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    demo_t *d = (demo_t *)handle;
    (void)now_ms;
    if(!d) return -1;
    d->ms += dt_ms > 100 ? 100 : dt_ms;
    redraw(d);
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    demo_t *d = (demo_t *)handle;
    if(!d || !event || event->type != QEAF_INPUT_TOUCH || !event->pressed) return;
    d->shot = (d->taps++ & 1) ? &d->spark : &d->boom;
    d->shot_ms = d->ms;
    d->x = event->x / 2;
    d->y = event->y / 2;
}

int stop(void *handle) { (void)handle; return 0; }
void destroy(void *handle) { (void)handle; }
