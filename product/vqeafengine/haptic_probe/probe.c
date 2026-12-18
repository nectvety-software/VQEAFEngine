/* Host probe for qeaf_haptic.h: pattern catalog, gating, cooldown and the
 * amplitude envelope. ALL PASS only when every CHECK held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_haptic.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static qeaf_haptic_pattern_t g_haptic;
static qeaf_audio_click_t g_audio;
static int g_haptic_count;
static int g_audio_count;

static void on_haptic(void *user, const qeaf_haptic_pattern_t *pattern)
{
    (void)user;
    g_haptic = *pattern;
    g_haptic_count++;
}

static void on_audio(void *user, const qeaf_audio_click_t *click)
{
    (void)user;
    g_audio = *click;
    g_audio_count++;
}

int main(void)
{
    const qeaf_haptic_pattern_t *tick = qeaf_haptic_pattern(QEAF_HAPTIC_TICK);
    CHECK(tick != NULL);
    CHECK(tick->duration_ms == 8);
    CHECK(tick->amplitude == 90);
    CHECK(tick->pulses == 1);
    printf("pattern tick dur=%u amp=%u pulses=%u\n",
           (unsigned)tick->duration_ms, (unsigned)tick->amplitude,
           (unsigned)tick->pulses);
    const qeaf_haptic_pattern_t *double_tap = qeaf_haptic_pattern(QEAF_HAPTIC_DOUBLE);
    printf("pattern double pulses=%u gap=%u\n", (unsigned)double_tap->pulses,
           (unsigned)double_tap->gap_ms);
    CHECK(double_tap->pulses == 2 && double_tap->gap_ms == 20);

    qeaf_feedback_t fb;
    qeaf_feedback_settings_t settings = qeaf_feedback_default_settings();
    qeaf_feedback_init(&fb, settings);
    qeaf_feedback_set_emitters(&fb, NULL, on_haptic, on_audio);

    int rc = qeaf_feedback_press(&fb, 1000);
    printf("press rc=%d haptic=%d dur=%u amp=%u audio=%d\n", rc, g_haptic_count,
           (unsigned)g_haptic.duration_ms, (unsigned)g_haptic.amplitude,
           g_audio_count);
    CHECK(rc == 0);
    CHECK(g_haptic_count == 1);
    CHECK(g_audio_count == 0);   /* touch sounds are opt-in */

    rc = qeaf_feedback_press(&fb, 1010);
    printf("cooldown rc=%d haptic=%d suppressed=%u\n", rc, g_haptic_count,
           (unsigned)fb.suppressed);
    CHECK(rc == -1);
    CHECK(g_haptic_count == 1);
    CHECK(fb.suppressed == 1);

    rc = qeaf_feedback_press(&fb, 1030);
    CHECK(rc == 0);
    CHECK(g_haptic_count == 2);

    settings.haptics = 0;
    settings.touch_sounds = 1;
    settings.sound_gain = 255;
    qeaf_feedback_set_settings(&fb, settings);
    rc = qeaf_feedback_press(&fb, 2000);
    printf("audio-only rc=%d audio=%d gain=%u\n", rc, g_audio_count,
           (unsigned)g_audio.gain);
    CHECK(rc == 0);
    CHECK(g_audio_count == 1);
    CHECK(g_audio.gain == 64);

    settings.sound_gain = 128;
    qeaf_feedback_set_settings(&fb, settings);
    (void)qeaf_feedback_press(&fb, 2100);
    printf("audio-half gain=%u\n", (unsigned)g_audio.gain);
    CHECK(g_audio.gain == 32);

    settings.haptics = 1;
    settings.reduced = 1;
    qeaf_feedback_set_settings(&fb, settings);
    int audio_before = g_audio_count;
    rc = qeaf_feedback_press(&fb, 2200);
    printf("reduced rc=%d amp=%u audio=%d\n", rc, (unsigned)g_haptic.amplitude,
           g_audio_count - audio_before);
    CHECK(rc == 0);
    CHECK(g_haptic.amplitude == 45);
    CHECK(g_audio_count == audio_before);

    settings = qeaf_feedback_default_settings();
    settings.touch_sounds = 1;
    settings.sound_gain = 255;
    qeaf_feedback_set_settings(&fb, settings);
    rc = qeaf_feedback_toggle(&fb, 3000);
    printf("toggle rc=%d haptic=%s dur=%u audio=%s\n", rc,
           qeaf_haptic_name(QEAF_HAPTIC_TOGGLE), (unsigned)g_haptic.duration_ms,
           qeaf_audio_click_name(QEAF_AUDIO_TOGGLE));
    CHECK(rc == 0);
    CHECK(g_haptic.duration_ms == 10);
    CHECK(g_audio.sample == 2);

    rc = qeaf_feedback_long_press(&fb, 4000);
    CHECK(rc == 0);
    printf("long-press dur=%u threshold=%d/%d\n", (unsigned)g_haptic.duration_ms,
           qeaf_feedback_should_long_press(499),
           qeaf_feedback_should_long_press(500));
    CHECK(qeaf_feedback_should_long_press(499) == 0);
    CHECK(qeaf_feedback_should_long_press(500) == 1);

    printf("envelope 0=%u 1=%u 2=%u 4=%u 8=%u\n",
           (unsigned)qeaf_haptic_envelope(tick, 0),
           (unsigned)qeaf_haptic_envelope(tick, 1),
           (unsigned)qeaf_haptic_envelope(tick, 2),
           (unsigned)qeaf_haptic_envelope(tick, 4),
           (unsigned)qeaf_haptic_envelope(tick, 8));
    CHECK(qeaf_haptic_envelope(tick, 0) == 0);
    CHECK(qeaf_haptic_envelope(tick, 1) == 45);
    CHECK(qeaf_haptic_envelope(tick, 2) == 90);
    CHECK(qeaf_haptic_envelope(tick, 4) == 60);
    CHECK(qeaf_haptic_envelope(tick, 8) == 0);

    qeaf_feedback_t empty;
    qeaf_feedback_init(&empty, qeaf_feedback_default_settings());
    printf("no-emitter rc=%d null rc=%d\n",
           qeaf_feedback_play(&empty, QEAF_HAPTIC_TICK, QEAF_AUDIO_CLICK, 0),
           qeaf_feedback_play(NULL, QEAF_HAPTIC_TICK, QEAF_AUDIO_CLICK, 0));
    CHECK(qeaf_feedback_play(&empty, QEAF_HAPTIC_TICK, QEAF_AUDIO_CLICK, 0) == -1);
    CHECK(qeaf_feedback_play(NULL, QEAF_HAPTIC_TICK, QEAF_AUDIO_CLICK, 0) == -1);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
