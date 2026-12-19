/* Host probe for qeaf_moments.h. Shared lines are mirrored by harness.rs;
 * ALL PASS only when the CHECKs held. */
#include <stdio.h>

#include "qeaf_moments.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

int main(void)
{
    CHECK(qeaf_moment_count() == QEAF_MOMENT_PRESET_COUNT);
    CHECK(qeaf_moment_preset(QEAF_MOMENT_PRESET_COUNT) == NULL);

    for(uint8_t easing = 0; easing < QEAF_EASE_COUNT; easing++) {
        printf("easing %u %s", (unsigned)easing,
               qeaf_moment_easing_name(easing));
        for(uint32_t t = 0; t <= 256; t += 64)
            printf(" %u=%u", (unsigned)t,
                   (unsigned)qeaf_moment_ease(easing, t));
        printf("\n");
    }
    CHECK(qeaf_moment_ease(QEAF_EASE_LINEAR, 128) == 128);
    CHECK(qeaf_moment_ease(QEAF_EASE_OUT_QUAD, 256) == 256);
    CHECK(qeaf_moment_ease(QEAF_EASE_IN_OUT_CUBIC, 0) == 0);
    CHECK(qeaf_moment_ease(QEAF_EASE_OUT_BACK, 256) == 256);

    qeaf_moment_spring_t spring;
    qeaf_moment_spring_init(&spring, 0, 120, 20);
    qeaf_moment_spring_target(&spring, 256);
    printf("spring");
    for(int i = 0; i < 8; i++)
        printf(" %d=%d", i, (int)qeaf_moment_spring_step(&spring, 16));
    printf("\n");
    CHECK(spring.value > 0);

    qeaf_moment_tween_t tween;
    qeaf_moment_tween_init(&tween, 400, 100, QEAF_EASE_OUT_CUBIC, 0, 0);
    printf("tween");
    for(int i = 0; i < 6; i++) {
        uint32_t value = qeaf_moment_tween_step(&tween, 100);
        uint32_t phase = qeaf_moment_tween_phase(&tween);
        printf(" %d=%u/%u", i, (unsigned)value, (unsigned)phase);
    }
    printf(" done=%u\n", (unsigned)tween.done);
    CHECK(tween.done == 1);

    for(uint8_t i = 0; i < QEAF_MOMENT_PRESET_COUNT; i++) {
        const qeaf_moment_preset_t *preset = qeaf_moment_preset(i);
        printf("preset %u %s %u %u %u %s %s\n", (unsigned)i, preset->name,
               (unsigned)preset->duration_ms, (unsigned)preset->loop,
               (unsigned)preset->ping_pong,
               qeaf_moment_kind_name(preset->kind),
               qeaf_moment_easing_name(preset->easing));
    }

    const uint8_t samples[] = { 0, 1, 13, 29 };
    for(size_t s = 0; s < sizeof(samples); s++) {
        uint8_t index = samples[s];
        printf("phase %u", (unsigned)index);
        const uint32_t times[] = { 0, 500, 1000, 2000, 3000 };
        for(size_t t = 0; t < sizeof(times) / sizeof(times[0]); t++)
            printf(" %u=%u", (unsigned)times[t],
                   (unsigned)qeaf_moment_phase(index, times[t]));
        printf("\n");
        CHECK(qeaf_moment_phase(index, 500) <= 256);
        CHECK(qeaf_moment_phase_value(index, 500) <= 256);
    }
    printf("misc one=%d stagger=%u phase_value=%u\n", (int)QEAF_MOMENT_ONE,
           (unsigned)qeaf_moment_stagger(3, 40),
           (unsigned)qeaf_moment_phase_value(0, 500));

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
