/* Host probe for qeaf_motion.h: easing/Bezier, keyframes, clip sampling,
 * transforms, transition parameters, text, time, tracking, shake and Ken Burns.
 * ALL PASS only when every CHECK held. */
#include <stdio.h>

#include "qeaf_motion.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

int main(void)
{
    for(uint8_t easing = 0; easing <= QEAF_MOTION_BEZIER; easing++) {
        printf("ease %u %s %u/%u/%u\n", (unsigned)easing,
               qeaf_motion_easing_name(easing),
               (unsigned)qeaf_motion_ease(easing, 0),
               (unsigned)qeaf_motion_ease(easing, 128),
               (unsigned)qeaf_motion_ease(easing, 256));
    }
    CHECK(qeaf_motion_ease(QEAF_MOTION_LINEAR, 128) == 128);
    CHECK(qeaf_motion_ease(QEAF_MOTION_EASE_IN, 256) == 256);
    CHECK(qeaf_motion_ease(QEAF_MOTION_EASE_OUT, 0) == 0);

    printf("bezier %u/%u/%u\n",
           (unsigned)qeaf_motion_bezier(64, 102, 0, 154, 256),
           (unsigned)qeaf_motion_bezier(128, 102, 0, 154, 256),
           (unsigned)qeaf_motion_bezier(192, 102, 0, 154, 256));
    CHECK(qeaf_motion_bezier(0, 102, 0, 154, 256) == 0);
    CHECK(qeaf_motion_bezier(256, 102, 0, 154, 256) == 256);
    CHECK(qeaf_motion_bezier(128, 102, 0, 154, 256) > 100);

    qeaf_motion_track_t track;
    qeaf_motion_track_init(&track, 0);
    CHECK(qeaf_motion_track_add(&track, 0, 0, QEAF_MOTION_LINEAR) == 0);
    CHECK(qeaf_motion_track_add(&track, 1000, QEAF_MOTION_ONE,
                                QEAF_MOTION_EASE_OUT) == 1);
    CHECK(qeaf_motion_track_add(&track, 2000, 0, QEAF_MOTION_EASE_IN) == 2);
    printf("track %d/%d/%d/%d/%d/%d\n",
           (int)qeaf_motion_track_sample(&track, 0),
           (int)qeaf_motion_track_sample(&track, 500),
           (int)qeaf_motion_track_sample(&track, 1000),
           (int)qeaf_motion_track_sample(&track, 1500),
           (int)qeaf_motion_track_sample(&track, 2000),
           (int)qeaf_motion_track_sample(&track, 2500));
    CHECK(qeaf_motion_track_sample(&track, 0) == 0);
    CHECK(qeaf_motion_track_sample(&track, 1000) == QEAF_MOTION_ONE);
    CHECK(qeaf_motion_track_sample(&track, 500) > 0);
    CHECK(qeaf_motion_track_sample(&track, 500) < QEAF_MOTION_ONE);
    CHECK(qeaf_motion_track_sample(&track, 2000) == 0);
    CHECK(qeaf_motion_track_sample(&track, 2500) == 0);

    qeaf_motion_clip_t clip;
    qeaf_motion_clip_init(&clip, 1000, 1);
    (void)qeaf_motion_track_add(&clip.x, 0, 0, QEAF_MOTION_LINEAR);
    (void)qeaf_motion_track_add(&clip.x, 1000, 100, QEAF_MOTION_LINEAR);
    (void)qeaf_motion_track_add(&clip.scale, 0, QEAF_MOTION_ONE, QEAF_MOTION_LINEAR);
    (void)qeaf_motion_track_add(&clip.scale, 1000, QEAF_MOTION_ONE * 2,
                                QEAF_MOTION_LINEAR);
    qeaf_motion_transform_t at500 = qeaf_motion_clip_sample(&clip, 500);
    qeaf_motion_transform_t at1500 = qeaf_motion_clip_sample(&clip, 1500);
    printf("clip 500=%d/%d 1500=%d/%d\n", (int)at500.x, (int)at500.scale_x,
           (int)at1500.x, (int)at1500.scale_x);
    CHECK(at500.x == 50);
    CHECK(at500.scale_x == QEAF_MOTION_ONE + QEAF_MOTION_ONE / 2);
    CHECK(at1500.x == at500.x);

    qeaf_motion_transform_t a = qeaf_motion_identity();
    qeaf_motion_transform_t b = qeaf_motion_identity();
    b.x = 100;
    b.scale_x = QEAF_MOTION_ONE * 2;
    b.flip_x = 1;
    qeaf_motion_transform_t mid = qeaf_motion_transform_lerp(a, b, 128);
    printf("transform x=%d scale=%d flip=%u\n", (int)mid.x, (int)mid.scale_x,
           (unsigned)mid.flip_x);
    CHECK(mid.x == 50);
    CHECK(mid.scale_x == QEAF_MOTION_ONE + QEAF_MOTION_ONE / 2);

    b.flip_x = 0;
    qeaf_motion_rect_t rect = { 10, 20, 100, 50 };
    qeaf_motion_rect_t moved = qeaf_motion_apply_rect(rect, &b);
    printf("rect %d,%d %dx%d\n", (int)moved.x, (int)moved.y, (int)moved.w,
           (int)moved.h);
    CHECK(moved.x == 120);
    CHECK(moved.w == 200);

    printf("effects count=%d first=%s group=%s\n", (int)QEAF_MOTION_EFFECT_COUNT,
           qeaf_motion_effect(0)->name,
           qeaf_motion_group_name(qeaf_motion_effect(0)->group));
    CHECK(QEAF_MOTION_EFFECT_COUNT >= 20);
    CHECK(qeaf_motion_effect(QEAF_MOTION_EFFECT_COUNT) == NULL);

    qeaf_motion_transition_t transition;
    for(uint8_t kind = 0; kind < QEAF_MOTION_TR_COUNT; kind++) {
        qeaf_motion_transition_sample(kind, 128, &transition);
        printf("tr %u %s offset=%d scale=%d opacity=%u blur=%u glitch=%u\n",
               (unsigned)kind, qeaf_motion_transition_name(kind),
               (int)transition.offset_x, (int)transition.scale,
               (unsigned)transition.opacity, (unsigned)transition.blur,
               (unsigned)transition.glitch);
    }
    qeaf_motion_transition_sample(QEAF_MOTION_TR_DISSOLVE, 128, &transition);
    CHECK(transition.opacity > 120 && transition.opacity < 136);
    qeaf_motion_transition_sample(QEAF_MOTION_TR_PUSH, 128, &transition);
    CHECK(transition.offset_x > 0);
    qeaf_motion_transition_sample(QEAF_MOTION_TR_ZOOM, 128, &transition);
    CHECK(transition.scale > QEAF_MOTION_ONE);
    CHECK(transition.blur > 0);

    uint32_t word_progress = 0;
    uint32_t word = qeaf_motion_karaoke_word(100, 4, &word_progress);
    printf("text type=%u char0=%u char1=%u karaoke=%u/%u\n",
           (unsigned)qeaf_motion_typewriter(10, 128),
           (unsigned)qeaf_motion_char_phase(0, 128, 64),
           (unsigned)qeaf_motion_char_phase(1, 128, 64),
           (unsigned)word, (unsigned)word_progress);
    CHECK(qeaf_motion_typewriter(10, 128) == 5);
    CHECK(qeaf_motion_typewriter(10, 0) == 0);
    CHECK(qeaf_motion_typewriter(10, 256) == 10);
    CHECK(qeaf_motion_char_phase(0, 128, 64) == 256);
    CHECK(qeaf_motion_char_phase(1, 128, 64) == 128);
    CHECK(word == 1);
    CHECK(word_progress == 144);

    qeaf_motion_time_t time;
    qeaf_motion_time_init(&time, 256, 512, 1000, 0);
    int64_t first = qeaf_motion_time_step(&time, 500);
    int64_t second = qeaf_motion_time_step(&time, 500);
    printf("time first=%d second=%d speed=%u\n", (int)first, (int)second,
           (unsigned)qeaf_motion_speed_at(&time, 500));
    CHECK(first == 750);
    CHECK(second == 1750);
    CHECK(qeaf_motion_speed_at(&time, 500) == 384);
    time.reverse = 1;
    int64_t back = qeaf_motion_time_step(&time, 500);
    printf("time reverse=%d\n", (int)back);
    CHECK(back == 750);
    time.reverse = 0;
    time.freeze = 1;
    int64_t frozen = qeaf_motion_time_step(&time, 500);
    printf("time frozen=%d elapsed=%u\n", (int)frozen, (unsigned)time.elapsed_ms);
    CHECK(frozen == 750);

    qeaf_motion_path_t path;
    qeaf_motion_path_init(&path);
    CHECK(qeaf_motion_path_add(&path, 0, 0, 0) == 0);
    CHECK(qeaf_motion_path_add(&path, 1000, 100, 50) == 1);
    CHECK(qeaf_motion_path_add(&path, 2000, 200, 100) == 2);
    int32_t px = 0, py = 0;
    CHECK(qeaf_motion_path_sample(&path, 500, &px, &py) == 0);
    printf("path 500=%d,%d\n", (int)px, (int)py);
    CHECK(px == 50 && py == 25);
    qeaf_motion_path_smooth(&path, 1);
    CHECK(qeaf_motion_path_sample(&path, 1000, &px, &py) == 0);
    printf("path smooth=%d,%d\n", (int)px, (int)py);
    CHECK(px == 100 && py == 50);

    int32_t sx = 0, sy = 0, sx2 = 0, sy2 = 0, zx = 99, zy = 99;
    qeaf_motion_shake(1234, 7, 12, &sx, &sy);
    qeaf_motion_shake(1234, 7, 12, &sx2, &sy2);
    qeaf_motion_shake(0, 0, 0, &zx, &zy);
    printf("shake %d,%d repeat=%d,%d zero=%d,%d\n", (int)sx, (int)sy,
           (int)sx2, (int)sy2, (int)zx, (int)zy);
    CHECK(sx == sx2 && sy == sy2);
    CHECK(sx >= -12 && sx <= 12);
    CHECK(sy >= -12 && sy <= 12);
    CHECK(zx == 0 && zy == 0);

    int32_t scale = 0, kx = 0, ky = 0;
    qeaf_motion_ken_burns(0, &scale, &kx, &ky);
    printf("ken 0=%d/%d/%d", (int)scale, (int)kx, (int)ky);
    qeaf_motion_ken_burns(256, &scale, &kx, &ky);
    printf(" 256=%d/%d/%d\n", (int)scale, (int)kx, (int)ky);
    CHECK(scale == QEAF_MOTION_ONE + QEAF_MOTION_ONE / 4);
    CHECK(kx == -40 && ky == -40);

    printf("blend %d/%d/%d\n",
           (int)qeaf_motion_frame_blend(QEAF_MOTION_BLEND_NONE, 128),
           (int)qeaf_motion_frame_blend(QEAF_MOTION_BLEND_FRAMES, 128),
           (int)qeaf_motion_frame_blend(QEAF_MOTION_BLEND_OPTICAL, 128));
    CHECK(qeaf_motion_frame_blend(QEAF_MOTION_BLEND_NONE, 128) == 0);
    CHECK(qeaf_motion_frame_blend(QEAF_MOTION_BLEND_FRAMES, 128) == 128);
    CHECK(qeaf_motion_frame_blend(QEAF_MOTION_BLEND_OPTICAL, 128) == -1);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
