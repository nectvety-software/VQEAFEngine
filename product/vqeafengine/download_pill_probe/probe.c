/* Host probe for qeaf_download_pill.h: queue, progress cadence, touch and the
 * rendering layer against a mock ABI table. ALL PASS only if CHECKs held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_download_pill.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static int g_fills;
static int g_texts;

static int QEAF_APP_CALL mock_fill(int x, int y, int w, int h, int radius,
                                  uint16_t color)
{
    (void)x; (void)y; (void)w; (void)h; (void)radius; (void)color;
    g_fills++;
    return 0;
}

static int QEAF_APP_CALL mock_text(int x, int y, const char *utf8,
                                  uint32_t size, uint32_t weight,
                                  uint16_t fg, uint16_t bg)
{
    (void)x; (void)y; (void)utf8; (void)size; (void)weight; (void)fg; (void)bg;
    g_texts++;
    return 0;
}

int main(void)
{
    qeaf_dp_pill_t pill;
    char buf[32];

    qeaf_dp_init(&pill, 80, 40, 560, 1);
    CHECK(pill.active == -1);
    CHECK(pill.shown_percent == -1);

    char b1[32], b2[32], b3[32];
    printf("bytes %s %s %s\n",
           qeaf_dp_format_bytes(b1, sizeof(b1), 512),
           qeaf_dp_format_bytes(b2, sizeof(b2), 1536),
           qeaf_dp_format_bytes(b3, sizeof(b3), 2621440));
    CHECK(strcmp(qeaf_dp_format_bytes(buf, sizeof(buf), 1536), "1.5 KB") == 0);
    CHECK(strcmp(qeaf_dp_format_eta(buf, sizeof(buf), 65000), "1:05") == 0);
    CHECK(strcmp(qeaf_dp_format_eta(buf, sizeof(buf), 3723000), "1:02:03") == 0);

    int32_t job = qeaf_dp_add_job(&pill, 1, "firmware.bin", 1000000);
    CHECK(job == 0);
    CHECK(pill.active == 0);
    CHECK(pill.visible == 1);
    qeaf_dp_update_job(&pill, 1, 250000, 125000);
    printf("update target=%d eta=%u\n", (int)pill.target_q8,
           (unsigned)qeaf_dp_eta_ms(&pill));
    CHECK(pill.target_q8 == 64);
    CHECK(qeaf_dp_overall_q8(&pill) == 64);
    CHECK(qeaf_dp_eta_ms(&pill) == 6000);

    int first = qeaf_dp_tick(&pill, 1000);
    int early = qeaf_dp_tick(&pill, 1010);
    int later = qeaf_dp_tick(&pill, 1020);
    printf("tick first=%d early=%d later=%d progress=%d percent=%d\n",
           first, early, later, (int)pill.progress_q8, (int)pill.shown_percent);
    CHECK(first == 1);
    CHECK(early == 0);
    CHECK(later == 1);
    CHECK(pill.progress_q8 > 16);

    /* expand on tap */
    CHECK(qeaf_dp_touch_down(&pill, 120, 70, 1100) == QEAF_DP_HIT_BODY);
    CHECK(qeaf_dp_touch_up(&pill, 120, 70, 1100) == QEAF_DP_HIT_BODY);
    printf("expand=%d\n", (int)pill.expanded);
    CHECK(pill.expanded == 1);

    /* cancel button in the expanded row */
    int cx = pill.x + pill.w - 120 + 10;
    int cy = pill.y + 84 + 10;
    CHECK(qeaf_dp_touch_down(&pill, cx, cy, 1200) == QEAF_DP_HIT_CANCEL);
    CHECK(qeaf_dp_touch_up(&pill, cx, cy, 1200) == QEAF_DP_HIT_CANCEL);
    printf("cancel state=%s\n", qeaf_dp_state_name(pill.jobs[0].state));
    CHECK(pill.jobs[0].state == QEAF_DP_CANCELLED);

    /* auto-hide then bring up the next queued job */
    (void)qeaf_dp_add_job(&pill, 2, "second.zip", 2000);
    (void)qeaf_dp_update_job(&pill, 2, 1000, 0);
    pill.active = 0;
    pill.done_ms = 0;
    (void)qeaf_dp_tick(&pill, 2000);
    (void)qeaf_dp_tick(&pill, 5000);
    printf("autohide active=%d visible=%d\n", (int)pill.active,
           (int)pill.visible);
    CHECK(pill.visible == 1);

    /* swipe dismiss */
    CHECK(qeaf_dp_touch_down(&pill, 120, 70, 6000) == QEAF_DP_HIT_BODY);
    CHECK(qeaf_dp_touch_move(&pill, 120, 130) == QEAF_DP_HIT_BODY);
    CHECK(qeaf_dp_touch_up(&pill, 120, 130, 6000) == QEAF_DP_HIT_DISMISS);
    CHECK(pill.visible == 0);

    /* indeterminate job and the rendering layer */
    qeaf_dp_init(&pill, 80, 40, 560, 1);
    (void)qeaf_dp_add_job(&pill, 7, "stream", 0);
    (void)qeaf_dp_update_job(&pill, 7, 123, 0);
    printf("indeterminate=%d\n", qeaf_dp_indeterminate(&pill));
    CHECK(qeaf_dp_indeterminate(&pill) == 1);

    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.fill_rounded_rect = mock_fill;
    api.draw_text_ex = mock_text;
    qeaf_dp_theme_t theme = qeaf_dp_theme_dark();
    g_fills = g_texts = 0;
    qeaf_dp_rect_t rect = qeaf_dp_draw(&api, &pill, &theme);
    printf("draw %d,%d %dx%d fills=%d texts=%d\n", (int)rect.x, (int)rect.y,
           (int)rect.w, (int)rect.h, g_fills, g_texts);
    CHECK(rect.x == 80 && rect.y == 40 && rect.w == 560 && rect.h == QEAF_DP_HEIGHT);
    CHECK(g_fills > 0 && g_fills < 40);
    CHECK(g_texts > 0 && g_texts < 20);

    pill.expanded = 1;
    g_fills = g_texts = 0;
    rect = qeaf_dp_draw(&api, &pill, &theme);
    printf("draw-expanded h=%d fills=%d texts=%d\n", (int)rect.h, g_fills, g_texts);
    CHECK(rect.h == QEAF_DP_EXPANDED_HEIGHT);
    CHECK(g_fills < 50);

    qeaf_dp_rect_t empty = qeaf_dp_draw(NULL, &pill, &theme);
    CHECK(empty.w == 0);
    empty = qeaf_dp_draw(&api, NULL, &theme);
    CHECK(empty.w == 0);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
