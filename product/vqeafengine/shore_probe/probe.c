/* Host probe for qeaf_shore.h: tide, timeline, feed, light, keypad, layout and
 * palette. ALL PASS only if CHECKs held. Shared lines are mirrored by
 * harness.rs. */
#include <stdio.h>

#include "qeaf_shore.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

int main(void)
{
    printf("sin 0=%d 256=%d 512=%d 768=%d\n", (int)qeaf_shore_sin(0),
           (int)qeaf_shore_sin(256), (int)qeaf_shore_sin(512),
           (int)qeaf_shore_sin(768));
    CHECK(qeaf_shore_sin(0) == 0);
    CHECK(qeaf_shore_sin(256) == 256);
    CHECK(qeaf_shore_sin(512) == 0);
    CHECK(qeaf_shore_sin(768) == -256);

    for(int bay = 0; bay < QEAF_SHORE_BAYS; bay++) {
        printf("tide %d", bay);
        static const int minutes[] = { 0, 180, 360, 540, 720, 1080, 1439 };
        for(int i = 0; i < 7; i++)
            printf(" %d:%d", minutes[i],
                   (int)qeaf_shore_tide_level(bay, minutes[i]));
        printf("\n");
    }
    qeaf_shore_tide_t tide = qeaf_shore_tide(1, 400);
    printf("next level=%d high=%d minute=%d\n", (int)tide.level,
           (int)tide.next_high, (int)tide.next_minute);
    CHECK(tide.level >= 0 && tide.level <= 1000);
    CHECK(tide.next_minute > 0 && tide.next_minute < 720);

    static const uint16_t samples[7] = { 170, 320, 810, 630, 430, 860, 550 };
    qeaf_shore_timeline_t timeline;
    CHECK(qeaf_shore_timeline_init(&timeline, samples, 7) == 0);
    printf("timeline count=%d min=%d max=%d\n", (int)timeline.count,
           (int)timeline.raw_min, (int)timeline.raw_max);
    CHECK(qeaf_shore_timeline_init(&timeline, samples, 1) == -1);
    static const int positions[] = { 0, 250, 500, 750, 1000 };
    for(int i = 0; i < 5; i++) {
        int32_t index = qeaf_shore_timeline_seek(&timeline, positions[i]);
        printf("seek %d=%d/%d\n", positions[i], (int)index,
               (int)qeaf_shore_timeline_value(&timeline));
        CHECK(timeline.cursor == positions[i]);
    }

    qeaf_shore_feed_t feed;
    qeaf_shore_feed_init(&feed);
    static const int seqs[] = { 1, 2, 4, 4, 3, 6 };
    static const int values[] = { 410, 415, 430, 430, 420, 445 };
    for(int i = 0; i < 6; i++)
        printf("feed %d=%d\n", seqs[i],
               qeaf_shore_feed_push(&feed, (uint32_t)seqs[i], values[i], 1));
    printf("feed count=%d last=%d missing=%d duplicates=%d order=%d,%d,%d\n",
           (int)feed.count, (int)feed.last_seq, (int)feed.missing,
           (int)feed.duplicates, (int)feed.samples[0].seq,
           (int)feed.samples[1].seq, (int)feed.samples[2].seq);
    CHECK(feed.count == 5);
    CHECK(feed.duplicates == 1);
    CHECK(feed.missing == 1);
    CHECK(feed.samples[2].seq == 3);

    qeaf_shore_light_t light = qeaf_shore_light_init();
    qeaf_shore_light_brightness(&light, 80);
    qeaf_shore_light_temperature(&light, 30);
    printf("light warm=%d cool=%d on=%d\n",
           (int)qeaf_shore_light_warm(&light),
           (int)qeaf_shore_light_cool(&light), (int)light.on);
    CHECK(qeaf_shore_light_warm(&light) == 560);
    CHECK(qeaf_shore_light_cool(&light) == 240);
    qeaf_shore_light_toggle(&light);
    CHECK(qeaf_shore_light_warm(&light) == 0);

    qeaf_shore_keypad_t keypad;
    qeaf_shore_keypad_init(&keypad, -2000, 0, 5, 2, -1230);
    printf("keypad init=%s value=%d valid=%d\n", keypad.text,
           (int)qeaf_shore_keypad_value(&keypad),
           qeaf_shore_keypad_valid(&keypad));
    (void)qeaf_shore_keypad_backspace(&keypad);
    (void)qeaf_shore_keypad_backspace(&keypad);
    (void)qeaf_shore_keypad_digit(&keypad, 5);
    (void)qeaf_shore_keypad_digit(&keypad, 0);
    (void)qeaf_shore_keypad_digit(&keypad, 0);
    int32_t committed = 0;
    printf("keypad edit=%s value=%d valid=%d commit=%d out=%d\n", keypad.text,
           (int)qeaf_shore_keypad_value(&keypad),
           qeaf_shore_keypad_valid(&keypad),
           qeaf_shore_keypad_commit(&keypad, &committed), (int)committed);
    CHECK(qeaf_shore_keypad_value(&keypad) == -1250);
    CHECK(qeaf_shore_keypad_valid(&keypad) == 1);

    qeaf_shore_layout_t layout = qeaf_shore_layout(480, 320, QEAF_SHORE_SHAPE_RECT);
    printf("layout 480x320 columns=%d pad=%d target=%d flags=%u\n",
           (int)layout.columns, (int)layout.pad, (int)layout.touch_target,
           (unsigned)layout.flags);
    CHECK(layout.columns == 1);
    qeaf_shore_layout_t wide = qeaf_shore_layout(480, 240, QEAF_SHORE_SHAPE_RECT);
    printf("layout 480x240 columns=%d flags=%u\n", (int)wide.columns,
           (unsigned)wide.flags);
    CHECK(wide.columns == 2);
    CHECK((wide.flags & QEAF_SHORE_LAYOUT_SPLIT) != 0u);
    qeaf_shore_layout_t round = qeaf_shore_layout(160, 160, QEAF_SHORE_SHAPE_ROUND);
    printf("layout 160 round columns=%d pad=%d target=%d flags=%u\n",
           (int)round.columns, (int)round.pad, (int)round.touch_target,
           (unsigned)round.flags);
    CHECK((round.flags & QEAF_SHORE_LAYOUT_COMPACT) != 0u);
    CHECK((round.flags & QEAF_SHORE_LAYOUT_CLOCK_CENTER) != 0u);

    qeaf_shore_theme_t sand = qeaf_shore_theme(0);
    qeaf_shore_theme_t deep = qeaf_shore_theme(1);
    printf("theme sand=%04X/%04X deep=%04X textluma=%d contrast=%d\n",
           sand.bg, sand.accent, deep.bg, (int)qeaf_shore_luma(sand.text),
           (int)qeaf_shore_contrast(sand.text, sand.bg));
    CHECK(qeaf_shore_rgb565(255, 255, 255) == 0xFFFF);
    CHECK(qeaf_shore_rgb565(0, 0, 0) == 0x0000);
    CHECK(qeaf_shore_contrast(sand.text, sand.bg) > 500);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
