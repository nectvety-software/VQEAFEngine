/* Host probe for qeaf_visual_feedback.h: animation curves and ripple clipping.
 * Prints a deterministic trace; ALL PASS only when every CHECK held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_visual_feedback.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

#define FB_W 64
#define FB_H 48
static uint16_t g_fb[FB_W * FB_H];
static int g_fills;

static int QEAF_APP_CALL mock_fill(int x, int y, int w, int h, int radius,
                                  uint16_t color)
{
    (void)radius;
    g_fills++;
    for(int row = 0; row < h; row++) {
        int py = y + row;
        if(py < 0 || py >= FB_H) continue;
        for(int col = 0; col < w; col++) {
            int px = x + col;
            if(px < 0 || px >= FB_W) continue;
            g_fb[py * FB_W + px] = color;
        }
    }
    return 0;
}

static uint16_t pixel(int x, int y) { return g_fb[y * FB_W + x]; }

int main(void)
{
    qeaf_vf_state_t state;
    qeaf_vf_style_t style;
    qeaf_app_api_v6 mock;
    memset(&mock, 0, sizeof(mock));
    mock.fill_rounded_rect = mock_fill;

    /* scale down / bounce */
    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 20, 20, 1000);
    printf("scale press0=%u press40=%u press80=%u\n",
           (unsigned)qeaf_vf_scale_q8(&state, 1000),
           (unsigned)qeaf_vf_scale_q8(&state, 1040),
           (unsigned)qeaf_vf_scale_q8(&state, 1080));
    CHECK(qeaf_vf_scale_q8(&state, 1000) == 256);
    CHECK(qeaf_vf_scale_q8(&state, 1080) == QEAF_VF_PRESS_SCALE);
    qeaf_vf_up(&state, 1100);
    uint32_t at_release = qeaf_vf_scale_q8(&state, 1100);
    uint32_t mid = qeaf_vf_scale_q8(&state, 1100 + QEAF_VF_RELEASE_MS / 2);
    uint32_t settled = qeaf_vf_scale_q8(&state, 1100 + QEAF_VF_RELEASE_MS);
    printf("scale release=%u mid=%u settled=%u\n", (unsigned)at_release,
           (unsigned)mid, (unsigned)settled);
    CHECK(at_release == QEAF_VF_PRESS_SCALE);
    CHECK(mid > 256);          /* the spring overshoots */
    CHECK(settled == 256);

    /* highlight / overlay dim */
    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 0, 0, 0);
    printf("highlight 0=%u 30=%u 60=%u\n",
           (unsigned)qeaf_vf_highlight_alpha(&state, 0),
           (unsigned)qeaf_vf_highlight_alpha(&state, 30),
           (unsigned)qeaf_vf_highlight_alpha(&state, 60));
    CHECK(qeaf_vf_highlight_alpha(&state, 0) == 0);
    CHECK(qeaf_vf_highlight_alpha(&state, 30) == QEAF_VF_HIGHLIGHT_MAX / 2);
    CHECK(qeaf_vf_highlight_alpha(&state, 60) == QEAF_VF_HIGHLIGHT_MAX);
    qeaf_vf_up(&state, 100);
    printf("highlight out60=%u out120=%u\n",
           (unsigned)qeaf_vf_highlight_alpha(&state, 160),
           (unsigned)qeaf_vf_highlight_alpha(&state, 220));
    CHECK(qeaf_vf_highlight_alpha(&state, 220) == 0);

    /* ripple */
    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 0, 0, 0);
    printf("ripple 0=%d/%u mid=%d/%u end=%d/%u\n",
           (int)qeaf_vf_ripple_radius(&state, 0, 100),
           (unsigned)qeaf_vf_ripple_alpha(&state, 0),
           (int)qeaf_vf_ripple_radius(&state, 180, 100),
           (unsigned)qeaf_vf_ripple_alpha(&state, 180),
           (int)qeaf_vf_ripple_radius(&state, 360, 100),
           (unsigned)qeaf_vf_ripple_alpha(&state, 360));
    CHECK(qeaf_vf_ripple_radius(&state, 0, 100) == 0);
    CHECK(qeaf_vf_ripple_radius(&state, 180, 100) > 0);
    CHECK(qeaf_vf_ripple_radius(&state, 360, 100) == 100);
    CHECK(qeaf_vf_ripple_alpha(&state, 360) == 0);

    /* elevation / shadow shift */
    style = qeaf_vf_style(8, 8, 48, 32, 8, 0x0000, 0x07E0, 0xFFFF, 0x0000, 3);
    printf("elevation down=%u\n", (unsigned)qeaf_vf_elevation(&state, &style));
    CHECK(qeaf_vf_elevation(&state, &style) == 2);
    qeaf_vf_up(&state, 100);
    printf("elevation up=%u\n", (unsigned)qeaf_vf_elevation(&state, &style));
    CHECK(qeaf_vf_elevation(&state, &style) == 3);

    /* state morph */
    qeaf_vf_init(&state);
    qeaf_vf_toggle(&state, 500);
    printf("morph 0=%u 80=%u 160=%u\n",
           (unsigned)qeaf_vf_morph(&state, 500),
           (unsigned)qeaf_vf_morph(&state, 580),
           (unsigned)qeaf_vf_morph(&state, 660));
    CHECK(qeaf_vf_morph(&state, 500) == 0);
    CHECK(qeaf_vf_morph(&state, 580) == 128);
    CHECK(qeaf_vf_morph(&state, 660) == 256);
    CHECK(qeaf_vf_surface_color(&style, 0, 256) == style.base);
    CHECK(qeaf_vf_surface_color(&style, 1, 256) == style.active);
    CHECK(qeaf_vf_icon_turn(&state, 580) == 128);
    CHECK(qeaf_vf_icon_scale_q8(&state, 580) > 256);

    /* maths */
    printf("isqrt 0=%u 1=%u 100=%u 101=%u\n",
           (unsigned)qeaf_vf_isqrt(0), (unsigned)qeaf_vf_isqrt(1),
           (unsigned)qeaf_vf_isqrt(100), (unsigned)qeaf_vf_isqrt(101));
    CHECK(qeaf_vf_isqrt(100) == 10);
    CHECK(qeaf_vf_isqrt(101) == 10);
    CHECK(qeaf_vf_mix565(0xF800, 0x07E0, 0) == 0xF800);
    CHECK(qeaf_vf_mix565(0xF800, 0x07E0, 256) == 0x07E0);
    int32_t sx, sy, sw, sh;
    qeaf_vf_scaled_rect(10, 20, 100, 50, 128, &sx, &sy, &sw, &sh);
    printf("scaled %d,%d %dx%d\n", (int)sx, (int)sy, (int)sw, (int)sh);
    CHECK(sx == 35 && sy == 32 && sw == 50 && sh == 25);

    /* ripple clipping inside the rounded rect */
    memset(g_fb, 0, sizeof(g_fb));
    g_fills = 0;
    qeaf_vf_draw_ripple(&mock, 8, 8, 48, 32, 8, 32, 24, 1000, 0x0000, 0xFFFF, 255);
    printf("clip corner=%04x center=%04x row0=%04x fills=%d\n",
           pixel(8, 8), pixel(32, 24), pixel(16, 8), g_fills);
    CHECK(pixel(8, 8) == 0);
    CHECK(pixel(32, 24) == 0xFFFF);
    CHECK(pixel(16, 8) == 0xFFFF);
    CHECK(g_fills > 0);

    /* paint on a valid style does not fail and fully covers the centre */
    memset(g_fb, 0, sizeof(g_fb));
    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 32, 24, 0);
    CHECK(qeaf_vf_paint(&mock, &state, &style, 0x0000, 400) == 0);
    CHECK(pixel(32, 24) != 0);
    CHECK(qeaf_vf_paint(NULL, &state, &style, 0, 0) == -1);

    /* premium micro-interactions: tilt, magnetic icon, glow, sheen, rim */
    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 50, 50, 0);
    qeaf_vf_move(&state, 70, 58);
    printf("drag x=%d y=%d tilt=%d/%d icon=%d/%d\n", (int)state.drag_x,
           (int)state.drag_y, (int)qeaf_vf_tilt_x(&state, &style),
           (int)qeaf_vf_tilt_y(&state, &style),
           (int)qeaf_vf_icon_dx(&state, &style),
           (int)qeaf_vf_icon_dy(&state, &style));
    CHECK(state.drag_x == 20 && state.drag_y == 8);
    CHECK(qeaf_vf_tilt_x(&state, &style) == 4);
    CHECK(qeaf_vf_tilt_y(&state, &style) == 2);
    CHECK(qeaf_vf_icon_dx(&state, &style) == 3);
    CHECK(qeaf_vf_icon_dy(&state, &style) == 1);

    printf("glow alpha=%u/%u/%u center=%d/%d\n",
           (unsigned)qeaf_vf_glow_alpha(&state, 0),
           (unsigned)qeaf_vf_glow_alpha(&state, 90),
           (unsigned)qeaf_vf_glow_alpha(&state, 180),
           (int)qeaf_vf_glow_x(&state, &style),
           (int)qeaf_vf_glow_y(&state, &style));
    CHECK(qeaf_vf_glow_alpha(&state, 0) == 48);
    CHECK(qeaf_vf_glow_alpha(&state, 90) == 24);
    CHECK(qeaf_vf_glow_alpha(&state, 180) == 0);
    CHECK(qeaf_vf_glow_x(&state, &style) == 32);
    CHECK(qeaf_vf_glow_y(&state, &style) == 24);

    qeaf_vf_init(&state);
    qeaf_vf_toggle(&state, 0);
    printf("shimmer 0=%u/128=%u/256=%u x=%d\n",
           (unsigned)qeaf_vf_shimmer_progress(&state, 0),
           (unsigned)qeaf_vf_shimmer_progress(&state, 150),
           (unsigned)qeaf_vf_shimmer_progress(&state, 300),
           (int)qeaf_vf_shimmer_x(&style, 0));
    CHECK(qeaf_vf_shimmer_progress(&state, 0) == 0);
    CHECK(qeaf_vf_shimmer_progress(&state, 150) == 128);
    CHECK(qeaf_vf_shimmer_progress(&state, 300) == 256);
    CHECK(qeaf_vf_shimmer_x(&style, 0) == -4);

    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 0, 0, 0);
    uint8_t rim_a = qeaf_vf_rim_alpha(&state, 0);
    uint8_t rim_b = qeaf_vf_rim_alpha(&state, 60);
    uint8_t rim_c = qeaf_vf_rim_alpha(&state, 120);
    qeaf_vf_up(&state, 200);
    printf("rim %u/%u/%u then %u/%u\n", (unsigned)rim_a, (unsigned)rim_b,
           (unsigned)rim_c, (unsigned)qeaf_vf_rim_alpha(&state, 200),
           (unsigned)qeaf_vf_rim_alpha(&state, 320));
    CHECK(rim_a == 0 && rim_b == 56 && rim_c == 112);
    CHECK(qeaf_vf_rim_alpha(&state, 320) == 0);

    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 0, 0, 0);
    qeaf_vf_up(&state, 0);
    printf("jelly %u/%u %u/%u %u/%u\n",
           (unsigned)qeaf_vf_jelly_x_q8(&state, 0),
           (unsigned)qeaf_vf_jelly_y_q8(&state, 0),
           (unsigned)qeaf_vf_jelly_x_q8(&state, 130),
           (unsigned)qeaf_vf_jelly_y_q8(&state, 130),
           (unsigned)qeaf_vf_jelly_x_q8(&state, 260),
           (unsigned)qeaf_vf_jelly_y_q8(&state, 260));
    CHECK(qeaf_vf_jelly_x_q8(&state, 130) == 266);
    CHECK(qeaf_vf_jelly_y_q8(&state, 130) == 246);

    /* icon micro-animations and task morph */
    qeaf_vf_init(&state);
    qeaf_vf_icon_begin(&state, 0, QEAF_VF_ICON_WIFI);
    printf("icon wifi %d/%d/%d\n", (int)qeaf_vf_icon_wifi_bars(&state, 0),
           (int)qeaf_vf_icon_wifi_bars(&state, 110),
           (int)qeaf_vf_icon_wifi_bars(&state, 220));
    CHECK(qeaf_vf_icon_wifi_bars(&state, 0) == 1);
    CHECK(qeaf_vf_icon_wifi_bars(&state, 110) == 2);
    CHECK(qeaf_vf_icon_wifi_bars(&state, 220) == 3);
    qeaf_vf_icon_begin(&state, 0, QEAF_VF_ICON_SHAKE);
    printf("shake %d\n", (int)qeaf_vf_icon_shake_x(&state, 0));
    CHECK(qeaf_vf_icon_shake_x(&state, 0) == -5);
    qeaf_vf_icon_begin(&state, 0, QEAF_VF_ICON_HALO);
    printf("halo %u/%u\n", (unsigned)qeaf_vf_icon_halo_alpha(&state, 0),
           (unsigned)qeaf_vf_icon_halo_alpha(&state, 110));
    CHECK(qeaf_vf_icon_halo_alpha(&state, 0) == 70);
    CHECK(qeaf_vf_icon_halo_alpha(&state, 110) == 35);

    qeaf_vf_init(&state);
    qeaf_vf_task_begin(&state, 0);
    printf("task spinner=%u/%u\n", (unsigned)qeaf_vf_spinner_turn(&state, 0),
           (unsigned)qeaf_vf_spinner_turn(&state, 450));
    CHECK(qeaf_vf_spinner_turn(&state, 450) == 512);
    qeaf_vf_task_complete(&state, 450);
    printf("task check=%u/%u/%u\n",
           (unsigned)qeaf_vf_check_scale_q8(&state, 450),
           (unsigned)qeaf_vf_check_scale_q8(&state, 550),
           (unsigned)qeaf_vf_check_scale_q8(&state, 650));
    CHECK(qeaf_vf_check_scale_q8(&state, 550) == 296);
    CHECK(qeaf_vf_check_scale_q8(&state, 650) == 256);

    qeaf_vf_init(&state);
    qeaf_vf_down(&state, 0, 0, 1000);
    printf("hold %u/%u/%u\n", (unsigned)qeaf_vf_hold_progress(&state, 1000, 400),
           (unsigned)qeaf_vf_hold_progress(&state, 1200, 400),
           (unsigned)qeaf_vf_hold_progress(&state, 1400, 400));
    CHECK(qeaf_vf_hold_progress(&state, 1200, 400) == 128);
    CHECK(qeaf_vf_hold_progress(&state, 1400, 400) == 256);

    qeaf_vf_touch_t touch;
    qeaf_vf_touch_begin(&touch, 8, 8, 48, 32, 8, 0x0000, 0);
    int anim_down = qeaf_vf_touch_animating(&touch);
    qeaf_vf_touch_end(&touch, 0);
    qeaf_vf_touch_update(&touch, 1000);
    int anim_done = qeaf_vf_touch_animating(&touch);
    qeaf_vf_touch_cancel(&touch);
    printf("touch anim=%d/%d active=%u\n", anim_down, anim_done,
           (unsigned)touch.active);
    CHECK(anim_down == 1);
    CHECK(anim_done == 0);
    CHECK(touch.active == 0);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
