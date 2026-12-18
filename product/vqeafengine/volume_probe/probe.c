/* Shared behavioral probe for qeaf_volume.h (C11).
 * product/vqeafengine/volume_probe/harness.rs runs the same scenario against
 * volume.rs and prints the same trace; test_volume.py compares both. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "qeaf_volume.h"

static int g_fail = 0;

static void check(const char *name, int cond)
{
    if (cond) {
        printf("check %s ok\n", name);
    } else {
        printf("check %s FAIL\n", name);
        g_fail++;
    }
}

/* ---------------------------------------------------------------- host */

typedef struct {
    int32_t state[QEAF_VOL_STATE_COUNT];
    int32_t apply_stream[64];
    int32_t apply_level[64];
    int32_t apply_count;
    int32_t call_active;
    uint32_t now;
    int32_t writes;
} fake_host_t;

static void fake_reset(fake_host_t *h, uint32_t now)
{
    for (int i = 0; i < QEAF_VOL_STATE_COUNT; i++) h->state[i] = -1;
    for (int i = 0; i < 64; i++) {
        h->apply_stream[i] = 0;
        h->apply_level[i] = 0;
    }
    h->apply_count = 0;
    h->call_active = 0;
    h->now = now;
    h->writes = 0;
}

static int32_t fake_read(void *user, int32_t key, int32_t fallback)
{
    fake_host_t *h = (fake_host_t *)user;
    if (key < 0 || key >= QEAF_VOL_STATE_COUNT) return fallback;
    return h->state[key] >= 0 ? h->state[key] : fallback;
}

static void fake_write(void *user, int32_t key, int32_t value)
{
    fake_host_t *h = (fake_host_t *)user;
    if (key < 0 || key >= QEAF_VOL_STATE_COUNT) return;
    h->state[key] = value;
    h->writes++;
}

static void fake_apply(void *user, int32_t stream, int32_t level)
{
    fake_host_t *h = (fake_host_t *)user;
    if (h->apply_count < 64) {
        h->apply_stream[h->apply_count] = stream;
        h->apply_level[h->apply_count] = level;
        h->apply_count++;
    }
}

static int32_t fake_call_active(void *user)
{
    return ((fake_host_t *)user)->call_active;
}

static uint32_t fake_now(void *user)
{
    return ((fake_host_t *)user)->now;
}

static void fake_host_init(fake_host_t *h, qeaf_vol_host_t *host)
{
    host->user = h;
    host->read_state = fake_read;
    host->write_state = fake_write;
    host->apply = fake_apply;
    host->call_active = fake_call_active;
    host->now_ms = fake_now;
}

static void print_applies(const char *label, const fake_host_t *h)
{
    printf("applies %s n=%d\n", label, h->apply_count);
    for (int i = 0; i < h->apply_count; i++) {
        printf("apply %d stream=%d level=%d\n", i,
               h->apply_stream[i], h->apply_level[i]);
    }
}

/* ------------------------------------------------------------ recorder */

typedef struct {
    int32_t rects;
    int32_t texts;
    uint64_t hash;
} rec_t;

static void rec_reset(rec_t *rec)
{
    rec->rects = 0;
    rec->texts = 0;
    rec->hash = 1469598103934665603ull;
}

static void rec_mix(rec_t *rec, uint32_t v)
{
    rec->hash ^= (uint64_t)v;
    rec->hash *= 1099511628211ull;
}

static void rec_rect(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                     int32_t radius, uint16_t colour)
{
    rec_t *rec = (rec_t *)user;
    rec->rects++;
    rec_mix(rec, (uint32_t)x);
    rec_mix(rec, (uint32_t)y);
    rec_mix(rec, (uint32_t)w);
    rec_mix(rec, (uint32_t)h);
    rec_mix(rec, (uint32_t)radius);
    rec_mix(rec, (uint32_t)colour);
}

static void rec_text(void *user, int32_t x, int32_t y, const char *text,
                     uint32_t size, uint16_t colour)
{
    rec_t *rec = (rec_t *)user;
    int32_t n = 0;
    rec->texts++;
    rec_mix(rec, (uint32_t)x);
    rec_mix(rec, (uint32_t)y);
    rec_mix(rec, size);
    rec_mix(rec, (uint32_t)colour);
    while (text[n] != '\0') {
        rec_mix(rec, (uint32_t)(unsigned char)text[n]);
        n++;
    }
}

static int32_t rec_width(void *user, const char *text, uint32_t size)
{
    uint32_t n = 0;
    (void)user;
    while (text[n] != '\0') n++;
    return (int32_t)(n * (size / 4));
}

static qeaf_vol_renderer_t rec_renderer(rec_t *rec)
{
    qeaf_vol_renderer_t ren;
    ren.user = rec;
    ren.rect = rec_rect;
    ren.text = rec_text;
    ren.text_width = rec_width;
    return ren;
}

static void print_draw(const char *label, const rec_t *rec)
{
    printf("draw %s rects=%d texts=%d hash=%016llx\n", label,
           rec->rects, rec->texts, (unsigned long long)rec->hash);
}

/* -------------------------------------------------------------- scenario */

int main(void)
{
    qeaf_vol_rect_t pill, mute, card, bars[QEAF_VOL_STREAM_COUNT], btns;
    qeaf_vol_host_t host;
    fake_host_t fh;
    qeaf_vol_t v, hv;
    rec_t rec;
    qeaf_vol_renderer_t ren;

    /* constants and names */
    check("const_streams",
          QEAF_VOL_STREAM_MEDIA == 0 && QEAF_VOL_STREAM_CALL == 1 &&
          QEAF_VOL_STREAM_ALARM == 2 && QEAF_VOL_STREAM_COUNT == 3);
    check("const_limits",
          QEAF_VOL_LEVEL_MIN == 0 && QEAF_VOL_LEVEL_MAX == 100 &&
          QEAF_VOL_DEFAULT_LEVEL == 50 && QEAF_VOL_KEY_STEP == 10);
    check("const_timers",
          QEAF_VOL_HOLD_DELAY_MS == 400 && QEAF_VOL_HOLD_REPEAT_MS == 80 &&
          QEAF_VOL_HIDE_MS == 1600 && QEAF_VOL_HIDE_EXPANDED_MS == 4000);
    check("const_keys",
          QEAF_VOL_KEY_VOLUME_DOWN == 114 && QEAF_VOL_KEY_VOLUME_UP == 115);
    check("const_state_keys",
          QEAF_VOL_STATE_VOLUME == 0 && QEAF_VOL_STATE_VOLUME_CALL == 1 &&
          QEAF_VOL_STATE_VOLUME_ALARM == 2 && QEAF_VOL_STATE_MUTED == 3 &&
          QEAF_VOL_STATE_DND == 4 && QEAF_VOL_STATE_PREV_MEDIA == 5 &&
          QEAF_VOL_STATE_PREV_CALL == 6 && QEAF_VOL_STATE_COUNT == 7);
    check("state_names",
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_VOLUME), "volume") == 0 &&
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_VOLUME_CALL), "volume_call") == 0 &&
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_VOLUME_ALARM), "volume_alarm") == 0 &&
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_MUTED), "volume_muted") == 0 &&
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_DND), "dnd") == 0 &&
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_PREV_MEDIA), "volume_prev") == 0 &&
          strcmp(qeaf_vol_state_name(QEAF_VOL_STATE_PREV_CALL), "volume_call_prev") == 0 &&
          strcmp(qeaf_vol_state_name(99), "") == 0);
    check("stream_names",
          strcmp(qeaf_vol_stream_name(QEAF_VOL_STREAM_MEDIA), "media") == 0 &&
          strcmp(qeaf_vol_stream_name(QEAF_VOL_STREAM_CALL), "call") == 0 &&
          strcmp(qeaf_vol_stream_name(QEAF_VOL_STREAM_ALARM), "alarm") == 0);
    check("stream_keys",
          qeaf_vol_stream_key(QEAF_VOL_STREAM_MEDIA) == QEAF_VOL_STATE_VOLUME &&
          qeaf_vol_stream_key(QEAF_VOL_STREAM_CALL) == QEAF_VOL_STATE_VOLUME_CALL &&
          qeaf_vol_stream_key(QEAF_VOL_STREAM_ALARM) == QEAF_VOL_STATE_VOLUME_ALARM);
    check("palette_panel", QEAF_VOL_PANEL == QEAF_VOL_RGB565(23, 28, 34));
    check("palette_panel2", QEAF_VOL_PANEL2 == QEAF_VOL_RGB565(32, 38, 46));
    check("palette_accent", QEAF_VOL_ACCENT == QEAF_VOL_RGB565(43, 176, 149));

    /* geometry */
    check("unit_720", qeaf_vol_unit(720, 1560) == 2);
    check("unit_360", qeaf_vol_unit(360, 640) == 1);
    check("unit_small", qeaf_vol_unit(100, 100) == 1);
    check("unit_1080", qeaf_vol_unit(1080, 2340) == 3);
    qeaf_vol_pill_rect(720, 1560, &pill, &mute);
    check("pill_720",
          pill.x == 584 && pill.y == 506 && pill.w == 112 && pill.h == 424);
    check("mute_720",
          mute.x == 592 && mute.y == 958 && mute.w == 96 && mute.h == 96);
    qeaf_vol_pill_rect(360, 640, &pill, &mute);
    check("pill_360",
          pill.x == 292 && pill.y == 183 && pill.w == 56 && pill.h == 212);
    check("mute_360",
          mute.x == 296 && mute.y == 409 && mute.w == 48 && mute.h == 48);
    qeaf_vol_panel_rect(720, 1560, &card, bars, &btns);
    check("card_720",
          card.x == 96 && card.y == 484 && card.w == 600 && card.h == 464);
    check("bar0_720",
          bars[0].x == 176 && bars[0].y == 528 && bars[0].w == 60 &&
          bars[0].h == 312);
    check("bar1_720",
          bars[1].x == 365 && bars[1].y == 528 && bars[1].w == 60 &&
          bars[1].h == 312);
    check("bar2_720",
          bars[2].x == 554 && bars[2].y == 528 && bars[2].w == 60 &&
          bars[2].h == 312);
    check("btns_720",
          btns.x == 96 && btns.y == 972 && btns.w == 600 && btns.h == 104);
    check("level_at_top", qeaf_vol_level_at(&bars[0], 528) == 100);
    check("level_at_mid", qeaf_vol_level_at(&bars[0], 684) == 50);
    check("level_at_bottom", qeaf_vol_level_at(&bars[0], 840) == 0);
    check("level_at_clamp_hi", qeaf_vol_level_at(&bars[0], 10) == 100);
    check("level_at_clamp_lo", qeaf_vol_level_at(&bars[0], 2000) == 0);
    check("hit_stream_0", qeaf_vol_hit_stream(720, 1560, 206, 600) == 0);
    check("hit_stream_1", qeaf_vol_hit_stream(720, 1560, 395, 600) == 1);
    check("hit_stream_2", qeaf_vol_hit_stream(720, 1560, 584, 600) == 2);
    check("hit_stream_pad", qeaf_vol_hit_stream(720, 1560, 165, 600) == 0);
    check("hit_stream_none", qeaf_vol_hit_stream(720, 1560, 95, 600) == -1);

    /* default in-memory model */
    qeaf_vol_init(&v, NULL);
    check("default_media", qeaf_vol_level(&v) == 50);
    check("default_call", qeaf_vol_call_level(&v) == 50);
    check("default_alarm", qeaf_vol_alarm_level(&v) == 50);
    check("default_flags",
          qeaf_vol_muted(&v) == 0 && qeaf_vol_dnd(&v) == 0 &&
          qeaf_vol_active(&v) == 0 && qeaf_vol_holding(&v) == 0 &&
          qeaf_vol_expanded(&v) == 0 && qeaf_vol_focus(&v) == 0 &&
          qeaf_vol_dragging(&v) == 0);

    /* step, clamp and hidden timeout */
    qeaf_vol_set_clock(&v, 1000);
    check("step_up_15", qeaf_vol_step(&v, 15) == 65);
    check("step_level", qeaf_vol_level(&v) == 65);
    check("active_after_step", qeaf_vol_active(&v) == 1);
    qeaf_vol_set_clock(&v, 2600);
    check("active_deadline", qeaf_vol_active(&v) == 1);
    qeaf_vol_set_clock(&v, 2601);
    check("inactive_after_deadline", qeaf_vol_active(&v) == 0);
    check("step_clamp_hi", qeaf_vol_step(&v, 1000) == 100);
    check("step_clamp_lo", qeaf_vol_step(&v, -1000) == 0);
    check("alarm_untouched", qeaf_vol_alarm_level(&v) == 50);
    check("call_follows_media", qeaf_vol_call_level(&v) == 0);

    /* host keys: press, hold repeats, release */
    fake_reset(&fh, 1000);
    fake_host_init(&fh, &host);
    qeaf_vol_init(&hv, &host);
    check("host_default_media", qeaf_vol_level(&hv) == 50);
    qeaf_vol_key(&hv, 115, 1);
    check("key_up_60", qeaf_vol_level(&hv) == 60);
    check("key_holding", qeaf_vol_holding(&hv) == 1);
    check("key_apply_press",
          fh.apply_count == 1 &&
          fh.apply_stream[0] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[0] == 60);
    check("tick_dirty_press", qeaf_vol_tick(&hv) == 1);
    check("tick_idle_before_repeat", qeaf_vol_tick(&hv) == 0);
    fh.now = 1399;
    check("tick_1399", qeaf_vol_tick(&hv) == 0 && qeaf_vol_level(&hv) == 60);
    fh.now = 1400;
    check("repeat_1400",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 70);
    check("repeat_no_apply", fh.apply_count == 1);
    fh.now = 1479;
    check("tick_dirty_after_repeat", qeaf_vol_tick(&hv) == 1);
    check("tick_idle_1479", qeaf_vol_tick(&hv) == 0);
    fh.now = 1480;
    check("repeat_1480",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 80);
    fh.now = 1560;
    check("repeat_1560",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 90);
    fh.now = 1640;
    check("repeat_1640",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 100);
    fh.now = 1720;
    check("repeat_clamped",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 100);
    check("repeats_never_apply", fh.apply_count == 1);
    fh.now = 1750;
    qeaf_vol_key(&hv, 115, 0);
    check("release_stops_hold", qeaf_vol_holding(&hv) == 0);
    check("release_applies_once",
          fh.apply_count == 2 &&
          fh.apply_stream[1] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[1] == 100);

    fh.now = 2000;
    qeaf_vol_key(&hv, 114, 1);
    check("key_down_90", qeaf_vol_level(&hv) == 90);
    check("key_down_apply",
          fh.apply_count == 3 && fh.apply_stream[2] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[2] == 90);
    check("tick_clear_2000", qeaf_vol_tick(&hv) == 1);
    fh.now = 2399;
    check("tick_2399", qeaf_vol_tick(&hv) == 0);
    fh.now = 2400;
    check("repeat_down_2400",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 80);
    fh.now = 2480;
    check("repeat_down_2480",
          qeaf_vol_tick(&hv) == 1 && qeaf_vol_level(&hv) == 70);
    fh.now = 2500;
    check("tick_dirty_2500", qeaf_vol_tick(&hv) == 1);
    check("tick_idle_2500", qeaf_vol_tick(&hv) == 0);
    check("repeats_still_no_apply", fh.apply_count == 3);
    fh.now = 2510;
    qeaf_vol_key(&hv, 114, 0);
    check("release_down_70",
          fh.apply_count == 4 && fh.apply_stream[3] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[3] == 70);
    fh.now = 2600;
    qeaf_vol_key(&hv, 30, 1);
    check("key_other_ignored",
          qeaf_vol_level(&hv) == 70 && qeaf_vol_holding(&hv) == 0);

    /* call_active routes keys to the call stream */
    fh.call_active = 1;
    fh.now = 3000;
    qeaf_vol_key(&hv, 115, 1);
    check("call_key_up_80",
          qeaf_vol_call_level(&hv) == 80 && qeaf_vol_level(&hv) == 70);
    check("call_key_apply",
          fh.apply_count == 5 && fh.apply_stream[4] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[4] == 80);
    fh.now = 3010;
    qeaf_vol_key(&hv, 115, 0);
    check("call_release_apply",
          fh.apply_count == 6 && fh.apply_stream[5] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[5] == 80);
    fh.call_active = 0;

    /* expanded panel: focus keys, tap/drag/drop, collapse, auto-hide */
    fake_reset(&fh, 5000);
    fh.state[QEAF_VOL_STATE_VOLUME] = 40;
    fh.state[QEAF_VOL_STATE_VOLUME_CALL] = 60;
    fh.state[QEAF_VOL_STATE_VOLUME_ALARM] = 30;
    qeaf_vol_init(&hv, &host);
    check("host_loaded_levels",
          qeaf_vol_level(&hv) == 40 && qeaf_vol_call_level(&hv) == 60 &&
          qeaf_vol_alarm_level(&hv) == 30);
    qeaf_vol_expand(&hv);
    check("expand_state", qeaf_vol_expanded(&hv) == 1 && qeaf_vol_focus(&hv) == 0);
    check("expand_dirty", qeaf_vol_tick(&hv) == 1);
    check("expand_idle", qeaf_vol_tick(&hv) == 0);
    fh.now = 5100;
    qeaf_vol_key(&hv, 115, 1);
    check("focus_key_media",
          qeaf_vol_level(&hv) == 50 &&
          fh.apply_count == 1 && fh.apply_stream[0] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[0] == 50);
    fh.now = 5110;
    qeaf_vol_key(&hv, 115, 0);
    check("focus_key_release",
          fh.apply_count == 2 && fh.apply_stream[1] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[1] == 50);
    fh.now = 5150;
    check("tap_bar1", qeaf_vol_tap(&hv, 720, 1560, 395, 606) == 1);
    check("tap_bar1_state",
          qeaf_vol_call_level(&hv) == 75 && qeaf_vol_focus(&hv) == 1 &&
          qeaf_vol_dragging(&hv) == 1 && qeaf_vol_expanded(&hv) == 1);
    check("tap_bar1_apply",
          fh.apply_count == 3 && fh.apply_stream[2] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[2] == 75);
    fh.now = 5200;
    check("drag_bar1", qeaf_vol_drag(&hv, 720, 1560, 395, 684) == 1);
    check("drag_bar1_state",
          qeaf_vol_call_level(&hv) == 50 && qeaf_vol_focus(&hv) == 1 &&
          qeaf_vol_dragging(&hv) == 1);
    check("drag_no_apply", fh.apply_count == 3);
    check("drag_return_dragging", qeaf_vol_drag(&hv, 720, 1560, 395, 400) == 1);
    check("drag_level_kept", qeaf_vol_call_level(&hv) == 50);
    qeaf_vol_drop(&hv);
    check("drop_state",
          qeaf_vol_dragging(&hv) == 0 && qeaf_vol_call_level(&hv) == 50);
    check("drop_apply",
          fh.apply_count == 4 && fh.apply_stream[3] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[3] == 50);
    fh.now = 6000;
    qeaf_vol_key(&hv, 115, 1);
    check("focus_key_call_60",
          qeaf_vol_call_level(&hv) == 60 && qeaf_vol_level(&hv) == 50 &&
          fh.apply_count == 5 && fh.apply_stream[4] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[4] == 60);
    fh.now = 6010;
    qeaf_vol_key(&hv, 115, 0);
    check("focus_key_call_release",
          fh.apply_count == 6 && fh.apply_stream[5] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[5] == 60);
    check("tap_outside", qeaf_vol_tap(&hv, 720, 1560, 10, 10) == 1);
    check("tap_outside_state",
          qeaf_vol_expanded(&hv) == 0 && qeaf_vol_call_level(&hv) == 60);
    check("collapse_dirty", qeaf_vol_tick(&hv) == 1);
    check("collapse_idle", qeaf_vol_tick(&hv) == 0);
    fh.now = 7000;
    qeaf_vol_expand(&hv);
    check("expand_again_dirty", qeaf_vol_tick(&hv) == 1);
    fh.now = 11000;
    check("auto_hide_exact", qeaf_vol_tick(&hv) == 0 && qeaf_vol_expanded(&hv) == 1);
    fh.now = 11001;
    check("auto_hide_after", qeaf_vol_tick(&hv) == 1 && qeaf_vol_expanded(&hv) == 0);
    check("auto_hide_next", qeaf_vol_tick(&hv) == 0);
    print_applies("focus", &fh);

    /* expanded buttons: mute, unmute, DND, DND off, card tap */
    fake_reset(&fh, 2000);
    fh.state[QEAF_VOL_STATE_VOLUME] = 40;
    fh.state[QEAF_VOL_STATE_VOLUME_CALL] = 60;
    fh.state[QEAF_VOL_STATE_VOLUME_ALARM] = 30;
    qeaf_vol_init(&hv, &host);
    qeaf_vol_expand(&hv);
    check("btn_expand_dirty", qeaf_vol_tick(&hv) == 1);
    fh.now = 2100;
    check("tap_mute_half", qeaf_vol_tap(&hv, 720, 1560, 246, 1024) == 1);
    check("mute_on_state",
          qeaf_vol_muted(&hv) == 1 && qeaf_vol_level(&hv) == 0 &&
          qeaf_vol_call_level(&hv) == 0 && qeaf_vol_focus(&hv) == 1 &&
          fh.state[QEAF_VOL_STATE_PREV_MEDIA] == 40 &&
          fh.state[QEAF_VOL_STATE_PREV_CALL] == 60);
    check("mute_on_applies",
          fh.apply_count == 2 && fh.apply_stream[0] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[0] == 0 && fh.apply_stream[1] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[1] == 0);
    fh.now = 2200;
    check("tap_mute_half_off", qeaf_vol_tap(&hv, 720, 1560, 246, 1024) == 1);
    check("mute_off_state",
          qeaf_vol_muted(&hv) == 0 && qeaf_vol_level(&hv) == 40 &&
          qeaf_vol_call_level(&hv) == 60 && qeaf_vol_focus(&hv) == 1);
    check("mute_off_applies",
          fh.apply_count == 4 && fh.apply_stream[2] == QEAF_VOL_STREAM_MEDIA &&
          fh.apply_level[2] == 40 && fh.apply_stream[3] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[3] == 60);
    fh.now = 2300;
    check("tap_dnd_half", qeaf_vol_tap(&hv, 720, 1560, 500, 1024) == 1);
    check("dnd_on_state",
          qeaf_vol_dnd(&hv) == 1 && qeaf_vol_call_level(&hv) == 0 &&
          qeaf_vol_level(&hv) == 40 &&
          fh.state[QEAF_VOL_STATE_PREV_CALL] == 60);
    check("dnd_on_apply",
          fh.apply_count == 5 && fh.apply_stream[4] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[4] == 0);
    fh.now = 2400;
    check("tap_dnd_half_off", qeaf_vol_tap(&hv, 720, 1560, 500, 1024) == 1);
    check("dnd_off_state",
          qeaf_vol_dnd(&hv) == 0 && qeaf_vol_call_level(&hv) == 60);
    check("dnd_off_apply",
          fh.apply_count == 6 && fh.apply_stream[5] == QEAF_VOL_STREAM_CALL &&
          fh.apply_level[5] == 60);
    fh.now = 2500;
    check("tap_card_inside", qeaf_vol_tap(&hv, 720, 1560, 120, 500) == 1);
    check("tap_card_state",
          qeaf_vol_expanded(&hv) == 1 && qeaf_vol_call_level(&hv) == 60);
    check("card_dirty", qeaf_vol_tick(&hv) == 1);
    check("card_idle", qeaf_vol_tick(&hv) == 0);
    qeaf_vol_set_clock(&v, 2500);
    check("active_from_host", qeaf_vol_active(&hv) == 1);
    fh.now = 6500;
    check("card_deadline", qeaf_vol_active(&hv) == 1);
    fh.now = 6501;
    check("card_expired", qeaf_vol_active(&hv) == 0);
    check("card_collapsed", qeaf_vol_tick(&hv) == 1 && qeaf_vol_expanded(&hv) == 0);
    check("card_collapsed_idle", qeaf_vol_tick(&hv) == 0);
    print_applies("buttons", &fh);

    /* collapsed mute button and pill */
    fh.now = 7000;
    qeaf_vol_set_stream(&hv, QEAF_VOL_STREAM_MEDIA, 40, 0);
    check("show_dirty", qeaf_vol_tick(&hv) == 1);
    check("show_idle", qeaf_vol_tick(&hv) == 0);
    check("tap_collapsed_mute", qeaf_vol_tap(&hv, 720, 1560, 640, 1006) == 1);
    check("collapsed_muted",
          qeaf_vol_muted(&hv) == 1 && qeaf_vol_level(&hv) == 0 &&
          qeaf_vol_call_level(&hv) == 0);
    fh.now = 7100;
    check("tap_collapsed_mute_off", qeaf_vol_tap(&hv, 720, 1560, 640, 1006) == 1);
    check("collapsed_unmuted",
          qeaf_vol_muted(&hv) == 0 && qeaf_vol_level(&hv) == 40 &&
          qeaf_vol_call_level(&hv) == 60);
    fh.now = 7200;
    check("tap_pill", qeaf_vol_tap(&hv, 720, 1560, 640, 606) == 1);
    check("pill_expanded", qeaf_vol_expanded(&hv) == 1);
    check("pill_dirty", qeaf_vol_tick(&hv) == 1);
    fh.now = 7300;
    check("tap_pill_outside", qeaf_vol_tap(&hv, 720, 1560, 10, 10) == 1);
    check("pill_collapsed", qeaf_vol_expanded(&hv) == 0);
    check("pill_collapse_dirty", qeaf_vol_tick(&hv) == 1);
    fh.now = 9000;
    check("inactive_taps",
          qeaf_vol_tap(&hv, 720, 1560, 640, 606) == 0 &&
          qeaf_vol_tap(&hv, 720, 1560, 640, 1006) == 0 &&
          qeaf_vol_drag(&hv, 720, 1560, 395, 600) == 0);
    rec_reset(&rec);
    ren = rec_renderer(&rec);
    qeaf_vol_draw(&hv, 720, 1560, &ren);
    print_draw("inactive", &rec);
    print_applies("collapsed", &fh);

    /* in-memory mute / dnd */
    qeaf_vol_init(&v, NULL);
    qeaf_vol_set_clock(&v, 500);
    check("inmem_step_60", qeaf_vol_step(&v, 10) == 60);
    qeaf_vol_toggle_mute(&v);
    check("inmem_mute_on",
          qeaf_vol_muted(&v) == 1 && qeaf_vol_level(&v) == 0 &&
          qeaf_vol_call_level(&v) == 0);
    check("inmem_unmute_ready", qeaf_vol_tick(&v) == 1);
    qeaf_vol_toggle_mute(&v);
    check("inmem_mute_off",
          qeaf_vol_muted(&v) == 0 && qeaf_vol_level(&v) == 60 &&
          qeaf_vol_call_level(&v) == 60);

    qeaf_vol_init(&v, NULL);
    qeaf_vol_set_clock(&v, 100);
    qeaf_vol_step(&v, 20);
    qeaf_vol_toggle_dnd(&v);
    check("inmem_dnd_on",
          qeaf_vol_dnd(&v) == 1 && qeaf_vol_call_level(&v) == 0 &&
          qeaf_vol_level(&v) == 70);
    qeaf_vol_toggle_dnd(&v);
    check("inmem_dnd_off",
          qeaf_vol_dnd(&v) == 0 && qeaf_vol_call_level(&v) == 70);

    /* unmute with no saved levels: media 50, call follows media */
    fake_reset(&fh, 300);
    fh.state[QEAF_VOL_STATE_VOLUME] = 0;
    fh.state[QEAF_VOL_STATE_VOLUME_CALL] = 0;
    fh.state[QEAF_VOL_STATE_MUTED] = 1;
    qeaf_vol_init(&hv, &host);
    qeaf_vol_toggle_mute(&hv);
    check("unmute_default_levels",
          qeaf_vol_muted(&hv) == 0 && qeaf_vol_level(&hv) == 50 &&
          qeaf_vol_call_level(&hv) == 50);
    print_applies("unmute_default", &fh);

    /* drawing traces */
    fake_reset(&fh, 1000);
    fh.state[QEAF_VOL_STATE_VOLUME] = 65;
    fh.state[QEAF_VOL_STATE_VOLUME_CALL] = 40;
    fh.state[QEAF_VOL_STATE_VOLUME_ALARM] = 0;
    qeaf_vol_init(&hv, &host);
    qeaf_vol_set_stream(&hv, QEAF_VOL_STREAM_MEDIA, 65, 0);
    rec_reset(&rec);
    ren = rec_renderer(&rec);
    qeaf_vol_draw(&hv, 720, 1560, &ren);
    print_draw("collapsed", &rec);

    fh.now = 1100;
    qeaf_vol_toggle_mute(&hv);
    rec_reset(&rec);
    qeaf_vol_draw(&hv, 720, 1560, &ren);
    print_draw("collapsed_muted", &rec);

    fh.now = 1200;
    qeaf_vol_toggle_mute(&hv);
    fh.now = 1250;
    qeaf_vol_expand(&hv);
    qeaf_vol_set_stream(&hv, QEAF_VOL_STREAM_MEDIA, 65, 0);
    rec_reset(&rec);
    qeaf_vol_draw(&hv, 720, 1560, &ren);
    print_draw("expanded", &rec);

    fh.now = 1300;
    qeaf_vol_toggle_mute(&hv);
    fh.now = 1310;
    qeaf_vol_toggle_dnd(&hv);
    rec_reset(&rec);
    qeaf_vol_draw(&hv, 720, 1560, &ren);
    print_draw("expanded_muted_dnd", &rec);

    /* collapsed with call_active uses the call stream */
    {
        fake_host_t fc;
        qeaf_vol_host_t host_c;
        qeaf_vol_t cv;
        fake_reset(&fc, 1400);
        fc.state[QEAF_VOL_STATE_VOLUME] = 65;
        fc.state[QEAF_VOL_STATE_VOLUME_CALL] = 80;
        fc.state[QEAF_VOL_STATE_VOLUME_ALARM] = 0;
        fc.call_active = 1;
        fake_host_init(&fc, &host_c);
        qeaf_vol_init(&cv, &host_c);
        qeaf_vol_set_stream(&cv, QEAF_VOL_STREAM_MEDIA, 65, 1);
        rec_reset(&rec);
        qeaf_vol_draw(&cv, 720, 1560, &ren);
        print_draw("collapsed_call", &rec);
    }

    if (g_fail) {
        printf("FAIL %d\n", g_fail);
        return 1;
    }
    printf("ALL PASS\n");
    return 0;
}
