/**
 * @file vqe_smoke.c
 * @brief Consumer-side smoke test for the resolved .vqe bundle.
 *
 * Shipped as examples/smoke.c inside vqeafengine-libraries-*.vqe. Resolve the
 * bundle into a tree, then build this file with only the merged include
 * directory and the archives listed in <tree>/vqe-resolve.json:
 *
 *   zig cc -target x86_64-windows-gnu -std=c11 -O2 -I tree/include \
 *       smoke.c tree/lib/libvqeabi.a tree/lib/libamber.a tree/lib/libqeaf.a \
 *       tree/lib/libvqg.a tree/lib/libvqe.a -lm -o smoke.exe
 *
 * Exits 0 only when the VQGraphies layer version matches, AMBER paints amber
 * pixels, QEAF themes load, the VQEABI bridge drives a page through a mock
 * ABI v6 table and accepts an ABI v9 table, and the header-only framework
 * libraries (QEAF ABI, material, 2D/3D game, render backends, gamepad UI,
 * media, net, OS services) compile and answer a few fixed-point checks.
 */

#include "amber/amber.h"
#include "qeaf/qeaf.h"
#include "vqg/vqg.h"
#include "vqeabi/vqeabi.h"
#include "vqeabi/vqeabi_app.h"
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_design_materials.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"
#include "qeaf_render.h"
#include "backend_soft.h"
#include "backend_gpu.h"
#include "qeaf_permissions.h"
#include "qeaf_audiofy.h"
#include "qeaf_cellular.h"
#include "qeaf_visual_feedback.h"
#include "qeaf_haptic.h"
#include "qeaf_download_pill.h"
#include "qeaf_moments.h"
#include "qeaf_motion.h"
#include "qeaf_responsive.h"
#include "qeaf_aa.h"
#include "qeaf_date_picker.h"
#include "qeaf_time_picker.h"
#include "qeaf_menu.h"
#include "qeaf_shore.h"
#include "qeaf_fps.h"
#include "qeaf_sfx.h"
#include "qeaf_gamepad_ui.h"
#include "qeaf_videoplayer.h"
#include "qeaf_musicplayer.h"
#include "qeaf_net.h"
#include "qeaf_os_services.h"
#include "qeaf_storage.h"
#include "qeaf_time.h"

#include <stdio.h>
#include <string.h>

#define SW 220
#define SH 220

/* ---- minimal vqeabi host (the default lifecycle needs a descriptor) ----- */

static int g_blit_rows;

static void QEAF_APP_CALL smoke_log(const char *message)
{
    (void)message;
}

static int QEAF_APP_CALL smoke_read_file(const char *path, void **out, size_t *size)
{
    (void)path;
    if(out) *out = NULL;
    if(size) *size = 0;
    return -1;
}

static void QEAF_APP_CALL smoke_free(void *ptr)
{
    (void)ptr;
}

static int QEAF_APP_CALL smoke_blit(int x, int y, int w, int h,
                                    int stride, const uint16_t *rgb565)
{
    (void)x; (void)y; (void)w; (void)stride; (void)rgb565;
    g_blit_rows += h;
    return 0;
}

static int QEAF_APP_CALL smoke_permission(const char *permission)
{
    (void)permission;
    return 0;
}

const vqeabi_app_t *vqeabi_app_descriptor(void)
{
    static vqeabi_app_t app;
    static int ready;
    if(!ready) {
        app.name = "smoke";
        app.width = 32;
        app.height = 24;
        ready = 1;
    }
    return &app;
}

static int check_vqeabi(void)
{
    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.size = (uint32_t)sizeof(api);
    api.abi_version = VQEAF_APP_API_V6_VERSION;
    api.log_utf8 = smoke_log;
    api.read_file = smoke_read_file;
    api.free = smoke_free;
    api.blit_pixels = smoke_blit;
    api.request_permission = smoke_permission;

    vqeabi_bridge_t b;
    if(vqeabi_init(&b, &api, 32, 24) != 0) return 0;
    if(vqeabi_abi_version(&b) != 6u || vqeabi_has_v7(&b) || vqeabi_has_v8(&b) ||
       vqeabi_has_v9(&b))
        return 0;
    /* A v9 table is accepted and its net wrappers degrade to -1 when the
     * slots are empty. */
    qeaf_app_api_v9 api9;
    memset(&api9, 0, sizeof(api9));
    api9.size = (uint32_t)sizeof(api9);
    api9.abi_version = VQEAF_APP_API_V9_VERSION;
    api9.log_utf8 = smoke_log;
    api9.read_file = smoke_read_file;
    api9.free = smoke_free;
    api9.blit_pixels = smoke_blit;
    api9.request_permission = smoke_permission;
    vqeabi_bridge_t b9;
    if(vqeabi_init(&b9, &api9, 32, 24) != 0) return 0;
    if(vqeabi_abi_version(&b9) != 9u || !vqeabi_has_v7(&b9) ||
       !vqeabi_has_v8(&b9) || !vqeabi_has_v9(&b9))
        return 0;
    char resolved[32];
    if(vqeabi_net_resolve(&b9, "127.0.0.1", resolved, sizeof(resolved)) != -1)
        return 0;
    if(vqeabi_net_open(&b9, VQEABI_NET_TCP, "127.0.0.1", 80) != -1)
        return 0;
    vqeabi_shutdown(&b9);

    vqe_node_t * small = vqe_node_new(NULL);
    small->style.w = 32;
    small->style.h = 24;
    small->style.bg = vqe_hex(0x102030u);
    small->style.bg_opa = 255;

    g_blit_rows = 0;
    int ok = vqeabi_set_root(&b, small) == 0;
    vqeabi_refresh(&b);
    ok = ok && g_blit_rows == 24;
    vqeabi_shutdown(&b);
    vqe_node_delete(small);
    return ok;
}

/* Header-only framework packages: compile every header and check a few pure
 * inline helpers. No host call table is touched here. */
static int check_framework(void)
{
    /* game3d: RGB565 packing and the transparent billboard key */
    if(qeaf_g3_rgb(31, 0, 31) != QEAF_G3_TRANSPARENT) return 0;
    if(qeaf_g3_rgb(0, 0, 0) != 0) return 0;
    if(qeaf_g3_mix(0x0000, 0xF800, 256) != 0xF800) return 0;
    if(qeaf_g3_mix(0x0000, 0xF800, 0) != 0x0000) return 0;
    if(qeaf_g3_shade(0xFFFF, 256) != 0xFFFF) return 0;

    /* game2d: fixed point and rectangles */
    if(qeaf_g_fx_to_int(qeaf_g_fx_from_int(3)) != 3) return 0;
    if(qeaf_g_fx_to_int(qeaf_g_fx_mul(qeaf_g_fx_from_int(3),
                                      qeaf_g_fx_from_int(4))) != 12) return 0;
    qeaf_rect_t r = qeaf_g_rect(10, 20, 30, 40);
    if(qeaf_g_rect_area(r) != 1200) return 0;
    if(!qeaf_g_rect_contains(r, 10, 20)) return 0;
    if(qeaf_g_rect_contains(r, 40, 60)) return 0;

    /* render: the GPU adapter fails cleanly when the OS has no qeaf_gpu_api */
    qeaf_render_backend rb;
    qeaf_gpu_backend_make(&rb);
    qeaf_gpu_backend gpu;
    memset(&gpu, 0, sizeof(gpu));
    if(rb.init(&gpu, 64, 64) != QEAF_RENDER_UNSUPPORTED) return 0;
    if(rb.target(&gpu) != NULL) return 0;
    rb.shutdown(&gpu);

    /* permissions: ABI bits agree with the native table, future ones stay off */
    if(qeaf_perm_info("ui.display") == NULL) return 0;
    if(qeaf_perm_granted(QEAF_PERM_NET_INTERNET, "net.internet") != 1) return 0;
    if(qeaf_perm_granted(QEAF_PERM_NET_INTERNET, "camera") != 0) return 0;
    if(qeaf_perm_available("camera") != 0) return 0;
    if(qeaf_perm_is_one_time("camera") != 1) return 0;
    if(qeaf_perm_shows_indicator("record_audio") != 1) return 0;
    if(qeaf_perm_should_auto_reset(QEAF_PERM_AUTO_RESET_DAYS - 1) != 0) return 0;
    if(qeaf_perm_should_auto_reset(QEAF_PERM_AUTO_RESET_DAYS) != 1) return 0;

    /* audiofy: format catalogue and a bounded transport step */
    if(QEAF_AFY_HAS_AUDIO != 0) return 0;
    if(qeaf_afy_format_from_path("clip.mp3") != QEAF_AFY_FMT_MP3) return 0;
    if(qeaf_afy_kind_for_format(QEAF_AFY_FMT_VTT) != QEAF_AFY_KIND_SUBTITLE) return 0;
    if(qeaf_afy_content_type("live.m3u8") != QEAF_AFY_CONTENT_HLS) return 0;
    qeaf_afy_player_t afy;
    qeaf_afy_init(&afy);
    qeaf_afy_item_t clip;
    qeaf_afy_item_init(&clip, 1, "clip", "artist", "clip.mp3", 5000);
    if(qeaf_afy_enqueue(&afy, &clip) != 0) return 0;
    if(qeaf_afy_play(&afy) != 0) return 0;
    if(qeaf_afy_advance(&afy, 250) != 250) return 0;
    qeaf_afy_set_speed(&afy, 200);
    if(qeaf_afy_advance(&afy, 250) != 750) return 0;

    /* cellular: reserved test PLMN, ePDG FQDN and a home registration */
    qeaf_cell_plmn_t lab = qeaf_cell_plmn(1, 1, 2);
    if(!qeaf_cell_plmn_is_test(lab)) return 0;
    char fqdn[QEAF_CELL_FQDN];
    qeaf_cell_epdg_fqdn(lab, fqdn, sizeof(fqdn));
    if(strstr(fqdn, "mnc001.mcc001") == NULL) return 0;
    qeaf_cell_modem_t cell;
    qeaf_cell_init(&cell, 1, 1, 2);
    if(qeaf_cell_insert_sim(&cell, 0) != 0) return 0;
    if(qeaf_cell_scan(&cell) != 0) return 0;
    if(qeaf_cell_register(&cell, lab, QEAF_CELL_RAT_LTE) != QEAF_CELL_REG_HOME) return 0;
    if(qeaf_cell_attach_data(&cell, qeaf_cell_add_apn(&cell, "net", "internet", 1, 0)) != 0)
        return 0;

    /* visual feedback: press, spring return, elevation and integer sqrt */
    qeaf_vf_state_t vf;
    qeaf_vf_style_t vf_style = qeaf_vf_style(0, 0, 100, 48, 12, 0x18E3,
                                            0x0A7E, 0xFFFF, 0x0000, 2);
    qeaf_vf_init(&vf);
    qeaf_vf_down(&vf, 50, 24, 0);
    if(qeaf_vf_scale_q8(&vf, QEAF_VF_PRESS_MS) != QEAF_VF_PRESS_SCALE) return 0;
    qeaf_vf_up(&vf, QEAF_VF_PRESS_MS);
    if(qeaf_vf_scale_q8(&vf, QEAF_VF_PRESS_MS + QEAF_VF_RELEASE_MS / 2) <=
       QEAF_VF_ONE) return 0;
    if(qeaf_vf_scale_q8(&vf, QEAF_VF_PRESS_MS + QEAF_VF_RELEASE_MS) !=
       QEAF_VF_ONE) return 0;
    if(qeaf_vf_elevation(&vf, &vf_style) != 2) return 0;
    if(qeaf_vf_isqrt(144) != 12) return 0;

    /* haptic/audio: pattern, envelope, gating and long-press threshold */
    qeaf_feedback_t hfb;
    qeaf_feedback_init(&hfb, qeaf_feedback_default_settings());
    if(qeaf_haptic_pattern(QEAF_HAPTIC_TICK)->duration_ms != 8u) return 0;
    if(qeaf_haptic_envelope(qeaf_haptic_pattern(QEAF_HAPTIC_TICK), 2) != 90u) return 0;
    if(qeaf_feedback_press(&hfb, 0) != -1) return 0;   /* no emitter */
    if(qeaf_feedback_should_long_press(499) != 0) return 0;
    if(qeaf_feedback_should_long_press(500) != 1) return 0;

    /* download pill: queue, target progress and text formatting */
    qeaf_dp_pill_t dp;
    qeaf_dp_init(&dp, 0, 0, 320, 1);
    if(qeaf_dp_add_job(&dp, 1, "file.bin", 1000) != 0) return 0;
    if(qeaf_dp_update_job(&dp, 1, 500, 1000) != 0) return 0;
    if(dp.target_q8 != 128) return 0;
    char dpbuf[24];
    if(qeaf_dp_format_bytes(dpbuf, sizeof(dpbuf), 1536)[0] != '1') return 0;
    (void)qeaf_dp_tick(&dp, 100);

    /* moments: easing, spring and the 36-preset catalogue */
    if(qeaf_moment_count() != 36) return 0;
    if(qeaf_moment_ease(QEAF_EASE_LINEAR, 128) != 128) return 0;
    if(qeaf_moment_ease(QEAF_EASE_OUT_QUAD, 256) != 256) return 0;
    qeaf_moment_spring_t moments_spring;
    qeaf_moment_spring_init(&moments_spring, 0, 120, 20);
    qeaf_moment_spring_target(&moments_spring, 256);
    if(qeaf_moment_spring_step(&moments_spring, 16) == 0) return 0;
    qeaf_moment_tween_t moments_tween;
    qeaf_moment_tween_init(&moments_tween, 100, 0, QEAF_EASE_OUT_BACK, 1, 0);
    if(qeaf_moment_tween_step(&moments_tween, 50) == 0) return 0;

    /* motion: keyframe interpolation, Bezier and a transition parameter */
    qeaf_motion_track_t motion_track;
    qeaf_motion_track_init(&motion_track, 0);
    if(qeaf_motion_track_add(&motion_track, 0, 0, QEAF_MOTION_LINEAR) != 0) return 0;
    if(qeaf_motion_track_add(&motion_track, 100, QEAF_MOTION_ONE,
                             QEAF_MOTION_LINEAR) != 1) return 0;
    if(qeaf_motion_track_sample(&motion_track, 50) != QEAF_MOTION_ONE / 2) return 0;
    if(qeaf_motion_bezier(128, 102, 0, 154, 256) == 0) return 0;
    qeaf_motion_transition_t motion_transition;
    qeaf_motion_transition_sample(QEAF_MOTION_TR_ZOOM, 128, &motion_transition);
    if(motion_transition.scale <= QEAF_MOTION_ONE) return 0;

    /* responsive: one metrics from px/DPI/transform plus grid columns */
    qeaf_resp_config_t resp_config;
    for(size_t i = 0; i < sizeof(resp_config); i++)
        ((unsigned char *)&resp_config)[i] = 0;
    resp_config.output.width_px = 1080;
    resp_config.output.height_px = 2340;
    resp_config.output.physical_w_mm = 68;
    resp_config.output.physical_h_mm = 147;
    qeaf_resp_metrics_t resp_metrics = qeaf_resp_update(&resp_config);
    if(resp_metrics.width_dp != 429) return 0;
    if(resp_metrics.window_class != QEAF_RESP_COMPACT) return 0;
    if(qeaf_resp_columns(&resp_metrics, 160, 12) != 2) return 0;
    if(qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_TOUCH) != 48) return 0;

    /* anti-aliasing canvas: centre solid, edge partially covered */
    static uint16_t aa_pixels[24 * 24];
    qeaf_aa_canvas_t aa = qeaf_aa_canvas(aa_pixels, 24, 24, 24);
    qeaf_aa_clear(&aa, 0);
    qeaf_aa_disc(&aa, 12, 12, 6, 0xFFFF);
    if(aa_pixels[12 * 24 + 12] != 0xFFFF) return 0;
    if(aa_pixels[16 * 24 + 16] == 0xFFFF) return 0;
    if(aa_pixels[16 * 24 + 16] == 0) return 0;
    if(aa_pixels[18 * 24 + 18] != 0) return 0;

    /* date picker: leap year, weekday, month clamp and grid offset */
    if(qeaf_date_leap(2024) != 1) return 0;
    if(qeaf_date_days_in_month(2025, 2) != 28) return 0;
    if(qeaf_date_weekday(2026, 8, 17) != 1) return 0;
    qeaf_date_t picked = qeaf_date_make(2025, 1, 31);
    qeaf_date_add_months(&picked, 1);
    if(picked.month != 2 || picked.day != 28) return 0;
    qeaf_date_picker_t calendar;
    qeaf_cal_init(&calendar, 0, 0, 320, 460, qeaf_date_make(2026, 8, 17),
                  qeaf_date_make(2026, 12, 20), qeaf_cal_theme_light());
    if(qeaf_cal_day_at(&calendar, qeaf_date_weekday(2026, 8, 1)) != 1) return 0;

    /* time picker: normalise, 12-hour, circle point and hand index */
    int32_t th = 25, tm = 70;
    qeaf_time_normalize(&th, &tm);
    if(th != 2 || tm != 10) return 0;
    if(qeaf_time_hour12(0) != 12) return 0;
    int32_t tpx, tpy;
    qeaf_tp_unit(15, &tpx, &tpy);
    if(tpx != 100 || tpy != 0) return 0;
    qeaf_time_picker_t time_picker;
    qeaf_tp_init(&time_picker, 0, 0, 320, 460, 7, 0, qeaf_tp_theme_light());
    if(qeaf_tp_hand_index(&time_picker) != 35) return 0;

    /* menu: select field, item flags and panel layout */
    qeaf_select_t select_field = qeaf_select(0, 0, 200, 48, "Label", "Item 2");
    if(!qeaf_select_hit(&select_field, 10, 10)) return 0;
    qeaf_menu_t test_menu;
    qeaf_menu_init(&test_menu);
    if(qeaf_menu_add(&test_menu, "One", 0, QEAF_MENU_FLAG_ENABLED) != 0) return 0;
    if(qeaf_menu_add(&test_menu, "Two", 0,
                     QEAF_MENU_FLAG_ENABLED | QEAF_MENU_FLAG_CHECKED) != 1) return 0;
    test_menu.open = 1;
    qeaf_menu_layout(&test_menu, 0, 0, 200, 48, 200, 720, 1560);
    if(qeaf_menu_hit(&test_menu, 20, 80) != 0) return 0;

    /* shore-ui model: tide, timeline, feed, light, keypad, layout, palette */
    if(qeaf_shore_sin(256) != 256) return 0;
    qeaf_shore_tide_t shore_tide = qeaf_shore_tide(0, 0);
    if(shore_tide.level < 0 || shore_tide.level > 1000) return 0;
    static const uint16_t shore_samples[3] = { 10, 20, 30 };
    qeaf_shore_timeline_t shore_timeline;
    if(qeaf_shore_timeline_init(&shore_timeline, shore_samples, 3) != 0) return 0;
    if(qeaf_shore_timeline_value(&shore_timeline) != 1000) return 0;
    qeaf_shore_feed_t shore_feed;
    qeaf_shore_feed_init(&shore_feed);
    if(qeaf_shore_feed_push(&shore_feed, 1, 10, 1) != 1) return 0;
    if(qeaf_shore_feed_push(&shore_feed, 1, 10, 1) != 0) return 0;
    qeaf_shore_light_t shore_light = qeaf_shore_light_init();
    qeaf_shore_light_brightness(&shore_light, 100);
    qeaf_shore_light_temperature(&shore_light, 0);
    if(qeaf_shore_light_warm(&shore_light) != 1000) return 0;
    qeaf_shore_keypad_t shore_keypad;
    qeaf_shore_keypad_init(&shore_keypad, 0, 100, 5, 0, 50);
    int32_t shore_out = 0;
    if(qeaf_shore_keypad_commit(&shore_keypad, &shore_out) != 1) return 0;
    qeaf_shore_layout_t shore_layout = qeaf_shore_layout(480, 240,
                                                          QEAF_SHORE_SHAPE_RECT);
    if(shore_layout.columns != 2) return 0;
    if(qeaf_shore_theme(0).bg == qeaf_shore_theme(1).bg) return 0;

    /* fps: window stats, percentiles and budget */
    qeaf_fps_t fps = qeaf_fps(16);
    (void)qeaf_fps_push(&fps, 0);
    (void)qeaf_fps_push(&fps, 10);
    (void)qeaf_fps_push(&fps, 30);
    if(qeaf_fps_avg_ms(&fps) != 15) return 0;
    if(qeaf_fps_max_ms(&fps) != 20) return 0;
    if(qeaf_fps_jank(&fps) != 1) return 0;
    if(qeaf_fps_pass(&fps, 16, 20) != 1) return 0;

    /* sfx: oscillator, sine and a rendered preset */
    uint32_t sfx_rng = 1u;
    if(qeaf_sfx_osc(QEAF_SFX_OSC_SQUARE, 0, &sfx_rng) != 65536) return 0;
    if(qeaf_sfx_sine(16384) != 65536) return 0;
    static int16_t sfx_pcm[256];
    static int32_t sfx_mix[256];
    qeaf_sfx_spec_t sfx = qeaf_sfx_click();
    int32_t sfx_n = qeaf_sfx_render(&sfx, sfx_pcm, 256, sfx_mix);
    if(sfx_n != 256) return 0;
    if(sfx_pcm[0] == 0 && sfx_pcm[10] == 0) return 0;

    /* gamepad UI: an initialised pad is centred with no buttons down */
    qeaf_gamepad_t gp;
    qeaf_gamepad_init(&gp);
    if(qeaf_gamepad_axis_x(&gp) != 0) return 0;
    if(qeaf_gamepad_axis_y(&gp) != 0) return 0;
    if(qeaf_gamepad_pressed(&gp, 0)) return 0;
    if(qeaf_gamepad_held(&gp, 0)) return 0;

    /* storage / time helpers: naming rules and a primed clock */
    if(!qeaf_storage_name_ok("save.txt", 0)) return 0;
    if(qeaf_storage_name_ok("../escape", 0)) return 0;
    if(qeaf_storage_name_ok("/abs", 0)) return 0;
    if(qeaf_storage_name_ok("", 1) != 1) return 0;

    qeaf_time_clock_t clock;
    qeaf_time_begin(&clock);
    if(qeaf_time_dt(&clock, 1000, 100) != 0) return 0;
    if(qeaf_time_dt(&clock, 1016, 100) != 16) return 0;

    /* design materials: token scale, button/FAB/nav metrics and hit tests */
    qeaf_dm_theme_t dm = qeaf_dm_theme_light();
    qeaf_dm_type_t dm_type = qeaf_dm_type_scaled(150);
    if(dm.dark) return 0;
    if(dm_type.headline <= qeaf_dm_type_default().headline) return 0;
    if(qeaf_dm_button_metrics(QEAF_DM_BTN_MEDIUM).height != 88) return 0;
    if(qeaf_dm_fab_width(QEAF_DM_FAB_STANDARD, 0) != 112) return 0;
    if(qeaf_dm_navbar_height(1) != 144) return 0;
    {
        qeaf_rect_t seg = { 0, 0, 300, 72 };
        if(qeaf_dm_segmented_hit(seg, 3, 250, 36) != 2) return 0;
        if(qeaf_dm_segmented_hit(seg, 3, -1, 36) != -1) return 0;
    }
    if(!qeaf_dm_hit_target((qeaf_rect_t){ 100, 100, 104, 56 }, 100, 100, 88))
        return 0;

    /* design materials responsive policy: compact phone vs landscape expanded */
    {
        qeaf_dm_responsive_t dm_phone = qeaf_dm_responsive_from_canvas(720, 1560);
        qeaf_dm_responsive_t dm_land = qeaf_dm_responsive_from_canvas(1560, 720);
        if(dm_phone.window_class != QEAF_RESP_COMPACT) return 0;
        if(dm_phone.nav_mode != QEAF_DM_NAV_BOTTOM) return 0;
        if(dm_phone.content.w <= 0) return 0;
        if(qeaf_dm_responsive_columns(&dm_phone, 300, 16) < 1) return 0;
        if(dm_land.nav_mode != QEAF_DM_NAV_RAIL) return 0;
        if(dm_land.content.x <= dm_land.safe.x) return 0;
        if(qeaf_dm_responsive_dialog_rect(&dm_land, 400).w <= 0) return 0;
        if(qeaf_dm_responsive_nav_rect(&dm_land).w != QEAF_DM_NAV_RAIL_W) return 0;
        if(qeaf_dm_responsive_button_metrics(&dm_phone, QEAF_DM_BTN_MEDIUM).height != 96)
            return 0;
    }
    return 1;
}

int main(void)
{
    static uint32_t fb[SW * SH];

    if(strcmp(vqg_version(), VQG_VERSION_STRING) != 0) {
        fprintf(stderr, "smoke: version mismatch\n");
        return 1;
    }

    amber_theme_t light = amber_theme_light();
    amber_theme_use(&light);

    vqe_node_t * page = vqe_node_new(NULL);
    page->style.w = SW;
    page->style.h = SH;
    page->style.bg = light.canvas;
    page->style.bg_opa = 255;
    page->style.pad_top = page->style.pad_left = 20;
    vqe_node_set_flow(page, VQE_FLOW_COLUMN, VQE_ALIGN_START,
                      VQE_ALIGN_START, 12);

    amber_pill_t pill = amber_pill(page, "OK", AMBER_PILL_FILL, 120, 44);
    amber_ring_t ring = amber_ring(page, 88, 12, 60);
    qeaf_theme_t qt = qeaf_theme_dark();

    vqe_display_t * d = vqe_display_create(SW, SH, fb);
    vqe_display_set_root(d, page);
    vqe_display_refresh(d);

    int amber_px = 0;
    for(int i = 0; i < SW * SH; i++) {
        uint32_t c = fb[i];
        int r = (int)((c >> 16) & 255), g = (int)((c >> 8) & 255),
            b = (int)(c & 255);
        if(r > 200 && g > 120 && b < 140) amber_px++;
    }

    int abi_ok = check_vqeabi();
    int fw_ok = check_framework();

    int ok = pill.root != NULL && ring.root != NULL && qt.dark
             && amber_px > 300 && abi_ok && fw_ok;
    printf("smoke: vqg %s, %d amber pixels, vqeabi %s, framework %s\n",
           vqg_version(), amber_px,
           abi_ok ? "v6/v9 bands ok" : "FAILED",
           fw_ok ? "headers ok" : "FAILED");

    vqe_display_free(d);
    vqe_node_delete(page);
    return ok ? 0 : 1;
}
