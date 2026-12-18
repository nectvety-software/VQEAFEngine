/* Host probe for qeaf_audiofy.h: formats, queue, transport, tracks, settings.
 * Prints a deterministic trace; ALL PASS only when every CHECK held. */
#include <stdio.h>

#include "qeaf_audiofy.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static qeaf_afy_item_t item(uint32_t id, const char *title, const char *path,
                            uint32_t duration_ms)
{
    qeaf_afy_item_t out;
    qeaf_afy_item_init(&out, id, title, "artist", path, duration_ms);
    return out;
}

int main(void)
{
    /* format catalogue */
    printf("fmt mp3=%u kind=%s\n", (unsigned)qeaf_afy_format_from_path("song.MP3"),
           qeaf_afy_kind_name(qeaf_afy_kind_for_format(QEAF_AFY_FMT_MP3)));
    printf("fmt mp4=%u kind=%s\n", (unsigned)qeaf_afy_format_from_path("movie.mp4"),
           qeaf_afy_kind_name(qeaf_afy_kind_for_format(QEAF_AFY_FMT_MP4)));
    printf("fmt vtt=%u kind=%s\n", (unsigned)qeaf_afy_format_from_path("sub.vtt"),
           qeaf_afy_kind_name(qeaf_afy_kind_for_format(QEAF_AFY_FMT_VTT)));
    printf("fmt m3u8=%u kind=%s\n", (unsigned)qeaf_afy_format_from_path("live.m3u8"),
           qeaf_afy_kind_name(qeaf_afy_kind_for_format(QEAF_AFY_FMT_HLS)));
    printf("fmt bin=%u kind=%s\n", (unsigned)qeaf_afy_format_from_path("x.bin"),
           qeaf_afy_kind_name(qeaf_afy_kind_for_format(QEAF_AFY_FMT_UNKNOWN)));
    printf("content m3u8=%u mpd=%u ism=%u mp3=%u\n",
           (unsigned)qeaf_afy_content_type("live.m3u8"),
           (unsigned)qeaf_afy_content_type("dash.mpd"),
           (unsigned)qeaf_afy_content_type("smooth.ism"),
           (unsigned)qeaf_afy_content_type("song.mp3"));
    CHECK(qeaf_afy_format_from_path("song.MP3") == QEAF_AFY_FMT_MP3);
    CHECK(qeaf_afy_format_from_path(NULL) == QEAF_AFY_FMT_UNKNOWN);
    CHECK(qeaf_afy_format_name(QEAF_AFY_FMT_EAC3)[0] == 'E');

    /* queue */
    qeaf_afy_player_t player;
    qeaf_afy_init(&player);
    CHECK(player.speed_percent == 100);
    CHECK(player.queue_index == -1);
    qeaf_afy_item_t a = item(1, "A", "a.mp3", 5000);
    qeaf_afy_item_t b = item(2, "B", "b.flac", 4000);
    qeaf_afy_item_t c = item(3, "C", "c.mp4", 3000);
    CHECK(qeaf_afy_enqueue(&player, &a) == 0);
    CHECK(qeaf_afy_enqueue(&player, &b) == 1);
    CHECK(qeaf_afy_enqueue(&player, &c) == 2);
    printf("queue count=%d index=%d current=%s\n", (int)player.queue_count,
           (int)player.queue_index, qeaf_afy_current(&player)->title);
    CHECK(qeaf_afy_remove(&player, 1) == 0);
    printf("after_remove count=%d index=%d current=%s\n", (int)player.queue_count,
           (int)player.queue_index, qeaf_afy_current(&player)->title);
    CHECK(qeaf_afy_move(&player, 0, 1) == 0);
    printf("after_move index=%d current=%s\n", (int)player.queue_index,
           qeaf_afy_current(&player)->title);
    CHECK(qeaf_afy_current(&player)->id == 1);

    /* transport */
    CHECK(qeaf_afy_play(&player) == 0);
    printf("play state=%s playing=%u\n",
           qeaf_afy_state_name(player.state), (unsigned)player.playing);
    printf("advance pos=%u\n", (unsigned)qeaf_afy_advance(&player, 500));
    qeaf_afy_set_speed(&player, 200);
    printf("speed pos=%u speed=%u\n", (unsigned)qeaf_afy_advance(&player, 500),
           (unsigned)player.speed_percent);
    printf("seek pos=%u\n", (unsigned)qeaf_afy_seek(&player, 6000));
    CHECK(player.position_ms == 5000);

    player.duration_ms = 1000;
    player.position_ms = 900;
    qeaf_afy_set_repeat(&player, QEAF_AFY_REPEAT_ONE);
    (void)qeaf_afy_advance(&player, 200);
    printf("repeat_one pos=%u playing=%u\n", (unsigned)player.position_ms,
           (unsigned)player.playing);

    qeaf_afy_set_repeat(&player, QEAF_AFY_REPEAT_OFF);
    player.position_ms = 900;
    (void)qeaf_afy_advance(&player, 200);
    printf("repeat_off state=%s playing=%u\n",
           qeaf_afy_state_name(player.state), (unsigned)player.playing);

    qeaf_afy_set_repeat(&player, QEAF_AFY_REPEAT_ALL);
    (void)qeaf_afy_play(&player);
    player.position_ms = 900;
    (void)qeaf_afy_advance(&player, 200);
    printf("repeat_all index=%d\n", (int)player.queue_index);
    CHECK(player.queue_index == 0);

    qeaf_afy_set_shuffle(&player, 1);
    (void)qeaf_afy_next(&player);
    printf("shuffle index=%d\n", (int)player.queue_index);
    CHECK(player.queue_index >= 0 && player.queue_index < player.queue_count);

    /* post-playback actions */
    qeaf_afy_set_shuffle(&player, 0);
    qeaf_afy_set_repeat(&player, QEAF_AFY_REPEAT_OFF);
    qeaf_afy_set_post_action(&player, QEAF_AFY_POST_NEXT);
    player.queue_index = 0;
    player.duration_ms = 1000;
    player.position_ms = 900;
    player.playing = 1;
    (void)qeaf_afy_advance(&player, 200);
    printf("post_next index=%d playing=%u\n", (int)player.queue_index,
           (unsigned)player.playing);

    /* tracks */
    int32_t audio = qeaf_afy_add_track(&player, 10, QEAF_AFY_KIND_AUDIO,
                                      "English", "en");
    int32_t sub = qeaf_afy_add_track(&player, 11, QEAF_AFY_KIND_SUBTITLE,
                                    "Tiếng Việt", "vi");
    CHECK(audio == 0 && sub == 1);
    printf("track audio=%d sub=%d selected_sub=%d\n", (int)audio, (int)sub,
           (int)qeaf_afy_select_track(&player, sub));
    qeaf_afy_disable_subtitles(&player);
    printf("subs_off sub=%d\n", (int)player.subtitle_track);

    /* focus and settings */
    player.playing = 1;
    qeaf_afy_set_focus(&player, QEAF_AFY_FOCUS_LOSS);
    printf("focus playing=%u focus=%s\n", (unsigned)player.playing,
           qeaf_afy_focus_name(player.focus));
    qeaf_afy_set_resize(&player, QEAF_AFY_RESIZE_CROP);
    qeaf_afy_set_post_action(&player, QEAF_AFY_POST_NEXT);
    qeaf_afy_set_eq(&player, QEAF_AFY_EQ_ROCK);
    qeaf_afy_toggle_touch_lock(&player);
    printf("names state=%s repeat=%s resize=%s post=%s eq=%s lock=%u\n",
           qeaf_afy_state_name(QEAF_AFY_STATE_IDLE),
           qeaf_afy_repeat_name(QEAF_AFY_REPEAT_ALL),
           qeaf_afy_resize_name(player.resize),
           qeaf_afy_post_action_name(player.post_action),
           qeaf_afy_eq_name(player.eq_preset), (unsigned)player.touch_lock);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
