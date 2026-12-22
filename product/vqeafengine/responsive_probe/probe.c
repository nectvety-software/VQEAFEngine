/* Host probe for qeaf_responsive.h: DPI/transform, insets, breakpoints, grid,
 * reflow diff, frame pacing and the issue catalogue. ALL PASS only if CHECKs
 * held. */
#include <stdio.h>

#include "qeaf_responsive.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

int main(void)
{
    printf("dpi 1080/68mm=%d scale=%d\n", (int)qeaf_resp_dpi(1080, 68),
           (int)(qeaf_resp_dpi(1080, 68) * 256 / QEAF_RESP_DPI_BASE));
    CHECK(qeaf_resp_dpi(1080, 68) == 403);
    CHECK(qeaf_resp_dpi(0, 0) == QEAF_RESP_DPI_BASE);

    qeaf_resp_config_t config;
    for(size_t i = 0; i < sizeof(config); i++) ((unsigned char *)&config)[i] = 0;
    config.output.width_px = 1080;
    config.output.height_px = 2340;
    config.output.physical_w_mm = 68;
    config.output.physical_h_mm = 147;
    config.output.transform = 0;
    config.output.input = QEAF_RESP_INPUT_TOUCH;
    config.status.top = 64;
    config.cutout.top = 48;
    config.ime.bottom = 900;
    config.gesture.bottom = 48;

    qeaf_resp_metrics_t portrait = qeaf_resp_update(&config);
    printf("portrait %dx%d dpi=%d scale=%d %s %s %s insets=%d,%d,%d,%d safe=%d,%d %dx%d\n",
           (int)portrait.width_dp, (int)portrait.height_dp, (int)portrait.dpi,
           (int)portrait.scale_q8,
           qeaf_resp_orientation_name(portrait.orientation),
           qeaf_resp_window_class_name(portrait.window_class),
           qeaf_resp_input_name(portrait.input),
           (int)portrait.insets.left, (int)portrait.insets.top,
           (int)portrait.insets.right, (int)portrait.insets.bottom,
           (int)portrait.safe_x, (int)portrait.safe_y,
           (int)portrait.safe_w, (int)portrait.safe_h);
    CHECK(portrait.orientation == QEAF_RESP_PORTRAIT);
    CHECK(portrait.window_class == QEAF_RESP_COMPACT);
    CHECK(portrait.size_class == QEAF_RESP_TALL);
    CHECK(portrait.insets.top == 25);
    CHECK(portrait.insets.bottom == 357);
    CHECK(portrait.safe_w == 429);
    CHECK(portrait.safe_h == 548);

    qeaf_resp_metrics_t canvas_metrics = qeaf_resp_canvas_metrics(
        720, 1560, 68, 147, QEAF_RESP_INPUT_TOUCH);
    qeaf_resp_metrics_t panel_metrics = qeaf_resp_canvas_metrics(
        1080, 2340, 68, 147, QEAF_RESP_INPUT_TOUCH);
    printf("canvas scale=%d dp24=%d panel scale=%d dp24=%d\n",
           (int)canvas_metrics.scale_q8,
           (int)qeaf_resp_dp_to_px(24, canvas_metrics.scale_q8),
           (int)panel_metrics.scale_q8,
           (int)qeaf_resp_dp_to_px(24, panel_metrics.scale_q8));
    CHECK(canvas_metrics.scale_q8 == 430);
    CHECK(qeaf_resp_dp_to_px(24, canvas_metrics.scale_q8) == 40);
    CHECK(panel_metrics.scale_q8 == 644);
    CHECK(qeaf_resp_dp_to_px(24, panel_metrics.scale_q8) == 60);

    qeaf_resp_rect_t full_rect = qeaf_resp_full_rect(&portrait);
    qeaf_resp_rect_t edge = qeaf_resp_edge_to_edge_rect(&portrait);
    printf("native full=%d,%d %dx%d edge=%d,%d %dx%d\n", (int)full_rect.x,
           (int)full_rect.y, (int)full_rect.w, (int)full_rect.h, (int)edge.x,
           (int)edge.y, (int)edge.w, (int)edge.h);
    CHECK(full_rect.x == 0 && full_rect.y == 0);
    CHECK(full_rect.w == portrait.width_dp && full_rect.h == portrait.height_dp);
    CHECK(edge.h == portrait.height_dp - portrait.ime_dp);

    config.output.transform = 1;   /* 90 degrees */
    qeaf_resp_metrics_t landscape = qeaf_resp_update(&config);
    printf("landscape %dx%d dpi=%d %s %s\n", (int)landscape.width_dp,
           (int)landscape.height_dp, (int)landscape.dpi,
           qeaf_resp_orientation_name(landscape.orientation),
           qeaf_resp_window_class_name(landscape.window_class));
    CHECK(landscape.orientation == QEAF_RESP_LANDSCAPE);
    CHECK(landscape.window_class == QEAF_RESP_EXPANDED);
    CHECK(landscape.width_dp > landscape.height_dp);

    printf("class 599=%s 600=%s 839=%s 840=%s\n",
           qeaf_resp_window_class_name(qeaf_resp_window_class(599)),
           qeaf_resp_window_class_name(qeaf_resp_window_class(600)),
           qeaf_resp_window_class_name(qeaf_resp_window_class(839)),
           qeaf_resp_window_class_name(qeaf_resp_window_class(840)));
    CHECK(qeaf_resp_window_class(599) == QEAF_RESP_COMPACT);
    CHECK(qeaf_resp_window_class(600) == QEAF_RESP_MEDIUM);
    CHECK(qeaf_resp_window_class(840) == QEAF_RESP_EXPANDED);
    CHECK(qeaf_resp_orientation(500, 500) == QEAF_RESP_SQUARE);
    CHECK(qeaf_resp_orientation(400, 800) == QEAF_RESP_PORTRAIT);
    CHECK(qeaf_resp_orientation(800, 400) == QEAF_RESP_LANDSCAPE);

    printf("target touch=%d mouse=%d key=%d pad=%d slop touch=%d mouse=%d\n",
           (int)qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_TOUCH),
           (int)qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_MOUSE),
           (int)qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_KEYBOARD),
           (int)qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_GAMEPAD),
           (int)qeaf_resp_hit_slop_dp(QEAF_RESP_INPUT_TOUCH),
           (int)qeaf_resp_hit_slop_dp(QEAF_RESP_INPUT_MOUSE));
    CHECK(qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_TOUCH) == QEAF_RESP_TOUCH_DP);
    CHECK(qeaf_resp_touch_target_dp(QEAF_RESP_INPUT_KEYBOARD) == QEAF_RESP_KEY_DP);
    CHECK(qeaf_resp_hit_slop_dp(QEAF_RESP_INPUT_TOUCH) == 8);

    int32_t columns = qeaf_resp_columns(&portrait, 160, 12);
    int32_t cell = qeaf_resp_cell_w(&portrait, columns, 12);
    qeaf_resp_grid_t grid = qeaf_resp_grid(&portrait, 5, 160, 12, 100, 20);
    printf("grid columns=%d cell=%d rows=%d rect=%d,%d %dx%d\n", (int)columns,
           (int)cell, (int)grid.rows, (int)grid.x, (int)grid.y, (int)grid.w,
           (int)grid.h);
    CHECK(columns == 2);
    CHECK(cell == 208);
    CHECK(grid.rows == 3);
    CHECK(grid.h == 324);
    CHECK(grid.y == portrait.safe_y + 20);

    qeaf_resp_rect_t safe_rect = qeaf_resp_safe_rect(&portrait);
    qeaf_resp_rect_t content = qeaf_resp_content_rect(&portrait, 300);
    qeaf_resp_rect_t content_full = qeaf_resp_content_rect(&portrait, 840);
    qeaf_resp_rect_t cell2 = qeaf_resp_grid_cell(&portrait, 2, 5, 160, 12, 100, 20);
    qeaf_resp_rect_t dialog = qeaf_resp_dialog_rect(&portrait, 300);
    printf("layout safe=%d,%d %dx%d gutter=%d,%d,%d content=%d,%d %dx%d full=%d,%d %dx%d cell2=%d,%d %dx%d dialog=%d,%d %dx%d modal=%d\n",
           (int)safe_rect.x, (int)safe_rect.y, (int)safe_rect.w, (int)safe_rect.h,
           (int)qeaf_resp_gutter_dp(QEAF_RESP_COMPACT),
           (int)qeaf_resp_gutter_dp(QEAF_RESP_MEDIUM),
           (int)qeaf_resp_gutter_dp(QEAF_RESP_EXPANDED),
           (int)content.x, (int)content.y, (int)content.w, (int)content.h,
           (int)content_full.x, (int)content_full.y, (int)content_full.w, (int)content_full.h,
           (int)cell2.x, (int)cell2.y, (int)cell2.w, (int)cell2.h,
           (int)dialog.x, (int)dialog.y, (int)dialog.w, (int)dialog.h,
           (int)qeaf_resp_modal_width_dp(&portrait));
    CHECK(safe_rect.x == 0 && safe_rect.y == 25 && safe_rect.w == 429 && safe_rect.h == 548);
    CHECK(qeaf_resp_gutter_dp(QEAF_RESP_COMPACT) == 16);
    CHECK(qeaf_resp_gutter_dp(QEAF_RESP_MEDIUM) == 24);
    CHECK(qeaf_resp_gutter_dp(QEAF_RESP_EXPANDED) == 32);
    CHECK(content.x == 64 && content.w == 300 && content.h == 548);
    CHECK(content_full.x == 0 && content_full.w == 429);
    CHECK(cell2.x == 0 && cell2.y == 157 && cell2.w == 208 && cell2.h == 100);
    CHECK(dialog.x == 16 && dialog.y == 149 && dialog.w == 397 && dialog.h == 300);
    CHECK(qeaf_resp_nav_mode(&portrait) == QEAF_RESP_NAV_BOTTOM);
    CHECK(qeaf_resp_nav_mode(&landscape) == QEAF_RESP_NAV_RAIL);
    printf("nav portrait=%s landscape=%s bar=%d rail=%d\n",
           qeaf_resp_nav_mode_name(qeaf_resp_nav_mode(&portrait)),
           qeaf_resp_nav_mode_name(qeaf_resp_nav_mode(&landscape)),
           (int)qeaf_resp_nav_bar_height_dp(), (int)qeaf_resp_nav_rail_width_dp());
    CHECK(qeaf_resp_nav_bar_height_dp() == 56);
    CHECK(qeaf_resp_nav_rail_width_dp() == 80);
    printf("ime dp=%d visible=%d\n", (int)qeaf_resp_ime_inset_dp(&portrait),
           qeaf_resp_ime_visible(&portrait));
    CHECK(qeaf_resp_ime_inset_dp(&portrait) == 357);
    CHECK(qeaf_resp_ime_visible(&portrait) == 1);
    {
        qeaf_resp_metrics_t none;
        for(size_t i = 0; i < sizeof(none); i++) ((unsigned char *)&none)[i] = 0;
        CHECK(qeaf_resp_ime_visible(&none) == 0);
        CHECK(qeaf_resp_safe_rect(NULL).w == 0);
        CHECK(qeaf_resp_content_rect(NULL, 0).w == 0);
        CHECK(qeaf_resp_dialog_rect(NULL, 100).h == 0);
        CHECK(qeaf_resp_grid_cell(NULL, 0, 1, 10, 10, 10, 0).w == 0);
    }

    qeaf_resp_state_t state;
    state.page = 2;
    state.scroll = 340;
    state.focused = 4;
    uint32_t changed = qeaf_resp_reflow(&portrait, &landscape, &state);
    printf("reflow bits=%u page=%d scroll=%d focus=%d\n", (unsigned)changed,
           (int)state.page, (int)state.scroll, (int)state.focused);
    CHECK((changed & QEAF_RESP_CHANGED_SIZE) != 0u);
    CHECK((changed & QEAF_RESP_CHANGED_ORIENTATION) != 0u);
    CHECK((changed & QEAF_RESP_CHANGED_CLASS) != 0u);
    CHECK(state.page == 2 && state.scroll == 340 && state.focused == 4);

    qeaf_resp_frame_t frame;
    qeaf_resp_frame_init(&frame, 16, QEAF_RESP_PRIO_UI);
    qeaf_resp_frame_begin(&frame, 1000);
    qeaf_resp_frame_input(&frame, 1002);
    uint32_t latency = qeaf_resp_frame_latency(&frame, 1010);
    frame.overlay_pending = 3;
    printf("frame latency=%u overdue=%d throttle=%d deadline=%u prio=%s\n",
           (unsigned)latency,
           qeaf_resp_frame_overdue(&frame, 1030),
           qeaf_resp_should_throttle(&frame),
           (unsigned)qeaf_resp_next_deadline(&frame),
           qeaf_resp_priority_name(frame.ui_priority));
    CHECK(latency == 8);
    CHECK(qeaf_resp_frame_overdue(&frame, 1016) == 0);
    CHECK(qeaf_resp_frame_overdue(&frame, 1017) == 1);
    CHECK(qeaf_resp_should_throttle(&frame) == 1);
    CHECK(qeaf_resp_next_deadline(&frame) == 1016);
    qeaf_resp_frame_begin(&frame, 1030);
    printf("frame dropped=%u\n", (unsigned)frame.dropped);
    CHECK(frame.dropped == 1);

    printf("issue 1=%s\n", qeaf_resp_issue(QEAF_RESP_ISSUE_HARD_PX)->symptom);
    CHECK(qeaf_resp_issue(QEAF_RESP_ISSUE_NONE) == NULL);
    CHECK(qeaf_resp_issue(QEAF_RESP_ISSUE_HARD_PX) != NULL);
    CHECK(qeaf_resp_issue(QEAF_RESP_ISSUE_OVERLAY_STALL) != NULL);

    qeaf_resp_presentation_t full = qeaf_resp_present(
        1080, 2340, 720, 1560, QEAF_RESP_PRESENT_FIT);
    printf("present full %d,%d %dx%d scale=%d bars=%d/%d screen=%d\n",
           (int)full.view_x, (int)full.view_y, (int)full.view_w, (int)full.view_h,
           (int)full.scale_x_q16, (int)full.bar_x, (int)full.bar_y,
           (int)full.fullscreen);
    CHECK(full.fullscreen == 1);
    CHECK(full.scale_x_q16 == 98304);
    CHECK(full.view_w == 1080 && full.view_h == 2340);

    qeaf_resp_insets_t system = { 0, 90, 0, 48 };
    qeaf_resp_presentation_t inset = qeaf_resp_present_inset(
        1080, 2340, system, 720, 1560, QEAF_RESP_PRESENT_FIT);
    printf("present inset %d,%d %dx%d bars=%d/%d screen=%d\n", (int)inset.view_x,
           (int)inset.view_y, (int)inset.view_w, (int)inset.view_h,
           (int)inset.bar_x, (int)inset.bar_y, (int)inset.fullscreen);
    CHECK(inset.fullscreen == 0);
    CHECK(inset.bar_x > 0);
    CHECK(inset.view_w == 1016 && inset.view_h == 2201);

    qeaf_resp_presentation_t cover = qeaf_resp_present_inset(
        1080, 2340, system, 720, 1560, QEAF_RESP_PRESENT_FILL);
    printf("present fill %d,%d %dx%d crop=%d/%d\n", (int)cover.view_x,
           (int)cover.view_y, (int)cover.view_w, (int)cover.view_h,
           (int)cover.cropped_x, (int)cover.cropped_y);
    CHECK(cover.view_w >= 1080);
    CHECK(cover.view_h >= 2340);
    CHECK(cover.cropped_y == 138);

    int32_t canvas_w = 0, canvas_h = 0;
    qeaf_resp_fullscreen_canvas(1080, 2340, 720, 1560, &canvas_w, &canvas_h);
    printf("fullscreen-canvas %dx%d\n", (int)canvas_w, (int)canvas_h);
    CHECK(canvas_w == 720 && canvas_h == 1560);

    qeaf_resp_dynamic_resolution_t dynamic =
        qeaf_resp_dynamic_resolution(16, 50, 100);
    int32_t scale = 100;
    for(int i = 0; i < 3; i++) scale = qeaf_resp_resolution_step(&dynamic, 24);
    printf("dynamic slow=%d changes=%d\n", (int)scale, (int)dynamic.changes);
    CHECK(scale == 90);
    for(int i = 0; i < 30; i++) scale = qeaf_resp_resolution_step(&dynamic, 4);
    printf("dynamic fast=%d changes=%d\n", (int)scale, (int)dynamic.changes);
    CHECK(scale == 100);
    dynamic.scale_percent = 60;
    for(int i = 0; i < 3; i++) scale = qeaf_resp_resolution_step(&dynamic, 40);
    printf("dynamic min=%d\n", (int)scale);
    CHECK(scale == 50);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
