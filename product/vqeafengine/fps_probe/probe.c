/* Host probe for qeaf_fps.h: rolling window, statistics, percentiles, jank,
 * pass/fail, ring wrap and the HUD formatter. ALL PASS only if CHECKs held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_fps.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

int main(void)
{
    qeaf_fps_t fps = qeaf_fps(16);
    uint32_t a = qeaf_fps_push(&fps, 1000);
    uint32_t b = qeaf_fps_push(&fps, 1010);
    uint32_t c = qeaf_fps_push(&fps, 1026);
    uint32_t d = qeaf_fps_push(&fps, 1050);
    uint32_t e = qeaf_fps_push(&fps, 1060);
    uint32_t f = qeaf_fps_push(&fps, 1066);
    printf("push 1000=%u 1010=%u 1026=%u 1050=%u 1060=%u 1066=%u\n", (unsigned)a,
           (unsigned)b, (unsigned)c, (unsigned)d, (unsigned)e, (unsigned)f);
    CHECK(a == 0);
    CHECK(b == 10);
    CHECK(d == 24);
    CHECK(f == 6);

    printf("stats count=%d min=%u avg=%u max=%u p50=%u p95=%u jank=%u worst=%u\n",
           (int)fps.count, (unsigned)qeaf_fps_min_ms(&fps),
           (unsigned)qeaf_fps_avg_ms(&fps), (unsigned)qeaf_fps_max_ms(&fps),
           (unsigned)qeaf_fps_percentile(&fps, 50),
           (unsigned)qeaf_fps_percentile(&fps, 95),
           (unsigned)qeaf_fps_jank(&fps), (unsigned)fps.worst_ms);
    CHECK(fps.count == 5);
    CHECK(qeaf_fps_min_ms(&fps) == 6);
    CHECK(qeaf_fps_avg_ms(&fps) == 13);
    CHECK(qeaf_fps_max_ms(&fps) == 24);
    CHECK(qeaf_fps_percentile(&fps, 50) == 10);
    CHECK(qeaf_fps_percentile(&fps, 95) == 24);
    CHECK(qeaf_fps_jank(&fps) == 1);
    CHECK(fps.worst_ms == 24);
    CHECK(qeaf_fps_lifetime_avg_ms(&fps) == 13);

    printf("fps q16=%u\n", (unsigned)qeaf_fps_q16(&fps));
    CHECK(qeaf_fps_q16(&fps) == 5041230u);

    printf("pass %d/%d/%d\n", qeaf_fps_pass(&fps, 20, 24),
           qeaf_fps_pass(&fps, 12, 24), qeaf_fps_pass(&fps, 20, 23));
    CHECK(qeaf_fps_pass(&fps, 20, 24) == 1);
    CHECK(qeaf_fps_pass(&fps, 12, 24) == 0);
    CHECK(qeaf_fps_pass(&fps, 20, 23) == 0);

    char text[96];
    printf("format %s\n", qeaf_fps_format(text, sizeof(text), &fps));
    CHECK(strcmp(text, "76.9fps 13ms p95=24 max=24 jank=1") == 0);

    uint32_t now = 1066;
    for(int i = 0; i < 130; i++) {
        now += 5;
        (void)qeaf_fps_push(&fps, now);
    }
    printf("wrap count=%d min=%u max=%u frames=%u\n", (int)fps.count,
           (unsigned)qeaf_fps_min_ms(&fps), (unsigned)qeaf_fps_max_ms(&fps),
           (unsigned)fps.frames);
    CHECK(fps.count == QEAF_FPS_WINDOW);
    CHECK(qeaf_fps_min_ms(&fps) == 5);
    CHECK(qeaf_fps_max_ms(&fps) == 5);
    CHECK(fps.frames == 135);

    qeaf_fps_reset(&fps, 33);
    CHECK(fps.count == 0);
    CHECK(fps.budget_ms == 33);
    CHECK(qeaf_fps_sample(&fps, 40) == 40);
    CHECK(qeaf_fps_jank(&fps) == 1);
    CHECK(qeaf_fps_pass(&fps, 100, 100) == 0);   /* one sample is not enough */
    CHECK(qeaf_fps(33).head == 0);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
