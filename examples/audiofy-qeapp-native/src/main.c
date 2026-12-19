/* Audiofy - media-player model demo on qeaf_audiofy.h (ABI v8).
 *
 * The library is the portable half of github.com/googol-apps/Audiofy
 * (Apache-2.0): queue, transport, repeat/shuffle/speed, track selection,
 * resize, equalizer and audio focus. ABI v9 has no audio sink, so this app
 * draws and advances a model - it makes no sound. The subtitle in the header
 * says so on screen.
 *
 * Canvas 720x1560: now-playing card, queue, track chips and settings chips.
 * Touch drives the model; on_tick advances the clock while playing.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_audiofy.h"
#include "qeaf_fonts.h"
#include "qeaf_visual_feedback.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560

#define HDR_H 110
#define CARD_X 24
#define CARD_Y 126
#define CARD_W 672
#define CARD_H 440

#define ART_X 48
#define ART_Y 150
#define ART_W 624
#define ART_H 190

#define BAR_X 48
#define BAR_Y 450
#define BAR_W 624
#define BAR_H 10
#define TIME_Y 462

#define TRANSPORT_Y 520
#define BTN_R 32
#define BTN_PREV_X 168
#define BTN_PLAY_X 288
#define BTN_NEXT_X 408
#define BTN_STOP_X 528

#define QUEUE_HEAD_Y 590
#define QUEUE_ROW_Y 618
#define QUEUE_ROW_H 76
#define QUEUE_GAP 6
#define QUEUE_ROWS 5

#define TRACK_Y 1032
#define TRACK_CHIP_W 208
#define TRACK_CHIP_H 44
#define TRACK_GAP 14

#define SET_Y0 1112
#define SET_CHIP_W 336
#define SET_CHIP_H 52
#define SET_GAP_X 12
#define SET_GAP_Y 8

#define COL_BG 0x0861u
#define COL_CARD 0x18E3u
#define COL_CARD_LIGHT 0x2945u
#define COL_PRIMARY 0x0A7Eu
#define COL_PRIMARY_LIGHT 0x2D7Fu
#define COL_ACCENT 0xFD20u
#define COL_TEXT 0xFFFFu
#define COL_SOFT 0x8410u
#define COL_DIM 0x4208u
#define COL_ART 0x1082u

typedef struct {
    const char *title;
    const char *artist;
    const char *path;
    uint32_t duration_ms;
} seed_t;

static const seed_t SEEDS[] = {
    { "Midnight Drive", "Nova Waves",  "assets/midnight.mp3", 214000 },
    { "Glass Garden",   "Aurora Fields", "assets/garden.flac",  187000 },
    { "Signal Lost",    "Static Bloom", "assets/signal.m4a",   245000 },
    { "Red Horizon",    "Ember Coast", "assets/horizon.mp4",   302000 },
    { "Night Transit",  "Metro Lines", "assets/transit.m3u8",  360000 },
};
#define SEED_COUNT ((int32_t)(sizeof(SEEDS) / sizeof(SEEDS[0])))

static const int32_t SPEEDS[] = { 50, 75, 100, 125, 150, 200 };
#define SPEED_COUNT ((int32_t)(sizeof(SPEEDS) / sizeof(SPEEDS[0])))

static const qeaf_app_api_v6 *g_api;
static qeaf_afy_player_t g_player;
static qeaf_vf_touch_t g_touch;

/* ---- text and geometry helpers ----------------------------------------- */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    unsigned int u;
    if(v < 0) {
        *p++ = '-';
        u = (unsigned int)(-(v + 1)) + 1u;
    } else {
        u = (unsigned int)v;
    }
    if(u == 0u) {
        *p++ = '0';
        return p;
    }
    while(u > 0u && n < 12) {
        digits[n++] = (char)('0' + (int)(u % 10u));
        u /= 10u;
    }
    while(n > 0) *p++ = digits[--n];
    return p;
}

static int text_w(const char *s, uint32_t size, uint32_t weight)
{
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)size, COL_TEXT, COL_BG);
    if(s == NULL) return 0;
    return qeaf_fonts_measure(&style, s);
}

static int line_h(uint32_t size)
{
    return qeaf_fonts_line_height((int32_t)size);
}

static void text_at(int x, int y, const char *s, uint32_t size,
                    uint16_t fg, uint16_t bg, uint32_t weight)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, weight != 0u ? QEAF_FONTS_SEMIBOLD : QEAF_FONTS_REGULAR,
        (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_center(int cx, int y, const char *s, uint32_t size,
                        uint16_t fg, uint16_t bg, uint32_t weight)
{
    text_at(cx - text_w(s, size, weight) / 2, y, s, size, fg, bg, weight);
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static int circle_hit(int x, int y, int cx, int cy, int r)
{
    int dx = x - cx, dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

static void rect(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g_api == NULL) return;
    (void)g_api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void fmt_time(char *out, uint32_t ms)
{
    uint32_t seconds = ms / 1000u;
    char *p = out;
    p = put_int(p, (int)(seconds / 60u));
    *p++ = ':';
    uint32_t rest = seconds % 60u;
    if(rest < 10u) *p++ = '0';
    p = put_int(p, (int)rest);
    *p = '\0';
}

static void log_text(const char *text)
{
    if(g_api != NULL) g_api->log_utf8(text);
}

static void log_int(const char *label, int value)
{
    char buf[64];
    char *p = put_str(buf, label);
    p = put_int(p, value);
    *p = '\0';
    log_text(buf);
}

/* ---- now playing ------------------------------------------------------- */
static void draw_art(int seed)
{
    rect(ART_X, ART_Y, ART_W, ART_H, 20, COL_ART);
    for(int i = 0; i < 26; i++) {
        int h = 28 + ((i * 37 + seed * 53) % 136);
        int x = ART_X + 16 + i * 23;
        int y = ART_Y + ART_H - 18 - h;
        uint16_t color = (i % 3 == 0) ? COL_ACCENT
                        : (i % 3 == 1) ? COL_PRIMARY_LIGHT : 0x4D5Fu;
        rect(x, y, 12, h, 6, color);
    }
}

static void draw_progress(void)
{
    qeaf_afy_item_t *item = qeaf_afy_current(&g_player);
    int fill = 0;
    char left[16], right[16];
    if(g_player.duration_ms > 0)
        fill = (int)((int64_t)BAR_W * g_player.position_ms / g_player.duration_ms);
    if(fill < 0) fill = 0;
    if(fill > BAR_W) fill = BAR_W;
    rect(BAR_X, BAR_Y, BAR_W, BAR_H, BAR_H / 2, COL_CARD_LIGHT);
    if(fill > 0) rect(BAR_X, BAR_Y, fill, BAR_H, BAR_H / 2, COL_ACCENT);
    fmt_time(left, g_player.position_ms);
    fmt_time(right, g_player.duration_ms);
    text_at(BAR_X, TIME_Y, left, 14, COL_SOFT, COL_CARD, 0);
    text_at(BAR_X + BAR_W - text_w(right, 14, 0), TIME_Y, right, 14, COL_SOFT,
            COL_CARD, 0);
    if(item != NULL)
        text_at(BAR_X + BAR_W / 2 -
                    text_w(qeaf_afy_state_name(g_player.state), 14, 0) / 2,
                TIME_Y, qeaf_afy_state_name(g_player.state), 14, COL_DIM,
                COL_CARD, 0);
}

static void draw_transport_button(int cx, const char *glyph, int active)
{
    int y = TRANSPORT_Y - BTN_R;
    uint16_t bg = active ? COL_ACCENT : COL_CARD_LIGHT;
    rect(cx - BTN_R, y, BTN_R * 2, BTN_R * 2, BTN_R, bg);
    text_center(cx, TRANSPORT_Y - line_h(22) / 2, glyph, 22, COL_TEXT, bg, 1);
}

static void draw_card(void)
{
    qeaf_afy_item_t *item = qeaf_afy_current(&g_player);
    rect(CARD_X, CARD_Y, CARD_W, CARD_H, 28, COL_CARD);
    draw_art(g_player.queue_index >= 0 ? g_player.queue_index : 0);
    if(item == NULL) {
        text_at(48, 346, "Queue empty", 28, COL_TEXT, COL_CARD, 1);
        text_at(48, 392, "Tap a row to select.", 16, COL_SOFT, COL_CARD, 0);
        return;
    }
    text_at(48, 346, item->title, 28, COL_TEXT, COL_CARD, 1);
    text_at(48, 388, item->artist, 18, COL_SOFT, COL_CARD, 0);
    {
        const char *name = qeaf_afy_format_name(item->format);
        int w = text_w(name, 14, 0) + 24;
        rect(CARD_X + CARD_W - 24 - w, 348, w, 30, 15, COL_PRIMARY);
        text_center(CARD_X + CARD_W - 24 - w / 2, 348 + (30 - line_h(14)) / 2,
                    name, 14, COL_TEXT, COL_PRIMARY, 0);
    }
    text_at(48, 420, qeaf_afy_kind_name(item->kind), 14, COL_DIM, COL_CARD, 0);
    draw_progress();
    draw_transport_button(BTN_PREV_X, "<<", 0);
    draw_transport_button(BTN_PLAY_X, g_player.playing ? "||" : ">", g_player.playing);
    draw_transport_button(BTN_NEXT_X, ">>", 0);
    draw_transport_button(BTN_STOP_X, "[]", 0);
}

/* ---- queue ------------------------------------------------------------- */
static void draw_queue(void)
{
    text_at(24, QUEUE_HEAD_Y, "Queue", 20, COL_TEXT, COL_BG, 1);
    {
        char info[32];
        char *p = put_str(info, "Post: ");
        p = put_str(p, qeaf_afy_post_action_name(g_player.post_action));
        *p = '\0';
        text_at(696 - text_w(info, 14, 0), QUEUE_HEAD_Y + 4, info, 14, COL_SOFT,
                COL_BG, 0);
    }
    for(int i = 0; i < QUEUE_ROWS && i < g_player.queue_count; i++) {
        qeaf_afy_item_t *item = &g_player.queue[i];
        int y = QUEUE_ROW_Y + i * (QUEUE_ROW_H + QUEUE_GAP);
        int selected = i == g_player.queue_index;
        uint16_t bg = selected ? COL_PRIMARY : COL_CARD;
        uint16_t fg = COL_TEXT;
        uint16_t soft = selected ? 0xE71Fu : COL_SOFT;
        char meta[64];
        char *p = meta;
        rect(24, y, 672, QUEUE_ROW_H, 18, bg);
        p = put_str(p, qeaf_afy_format_name(item->format));
        p = put_str(p, " · ");
        p = put_int(p, (int)(item->duration_ms / 1000u));
        p = put_str(p, "s");
        *p = '\0';
        text_at(48, y + 6, item->title, 18, fg, bg, 1);
        text_at(48, y + 40, meta, 14, soft, bg, 0);
        if(selected) {
            const char *tag = "PLAYING";
            text_at(672 - text_w(tag, 14, 0), y + 26, tag, 14, soft, bg, 0);
        }
    }
}

/* ---- track chips ------------------------------------------------------- */
static const qeaf_afy_track_t *track_at(int32_t index)
{
    if(index < 0 || index >= g_player.track_count) return NULL;
    return &g_player.tracks[index];
}

static void draw_chip(int x, int y, int w, int h, const char *label,
                      int selected, uint16_t accent)
{
    uint16_t bg = selected ? accent : COL_CARD;
    uint16_t fg = selected ? COL_TEXT : COL_SOFT;
    rect(x, y, w, h, h / 2, bg);
    text_center(x + w / 2, y + (h - line_h(14)) / 2, label, 14, fg, bg, 0);
}

static void draw_tracks(void)
{
    const qeaf_afy_track_t *track;
    track = track_at(g_player.audio_track);
    draw_chip(24, TRACK_Y, TRACK_CHIP_W, TRACK_CHIP_H,
              track != NULL ? track->label : "Audio",
              g_player.audio_track >= 0, COL_PRIMARY);
    track = track_at(g_player.subtitle_track);
    draw_chip(24 + TRACK_CHIP_W + TRACK_GAP, TRACK_Y, TRACK_CHIP_W, TRACK_CHIP_H,
              track != NULL ? track->label : "Sub off",
              g_player.subtitle_track >= 0, COL_PRIMARY);
    track = track_at(g_player.video_track);
    draw_chip(24 + (TRACK_CHIP_W + TRACK_GAP) * 2, TRACK_Y, TRACK_CHIP_W,
              TRACK_CHIP_H, track != NULL ? track->label : "Video",
              g_player.video_track >= 0, COL_PRIMARY);
}

/* ---- settings chips ---------------------------------------------------- */
static const char *setting_label(int index, char *buf)
{
    char *p = buf;
    switch(index) {
    case 0:
        p = put_str(p, "Repeat: ");
        p = put_str(p, qeaf_afy_repeat_name(g_player.repeat));
        break;
    case 1:
        p = put_str(p, "Shuffle: ");
        p = put_str(p, g_player.shuffle ? "on" : "off");
        break;
    case 2:
        p = put_str(p, "Speed: ");
        p = put_int(p, g_player.speed_percent);
        p = put_str(p, "%");
        break;
    case 3:
        p = put_str(p, "Resize: ");
        p = put_str(p, qeaf_afy_resize_name(g_player.resize));
        break;
    case 4:
        p = put_str(p, "EQ: ");
        p = put_str(p, qeaf_afy_eq_name(g_player.eq_preset));
        break;
    default:
        p = put_str(p, "Lock: ");
        p = put_str(p, g_player.touch_lock ? "on" : "off");
        break;
    }
    *p = '\0';
    return buf;
}

static int setting_active(int index)
{
    switch(index) {
    case 0: return g_player.repeat != QEAF_AFY_REPEAT_OFF;
    case 1: return g_player.shuffle != 0;
    case 2: return g_player.speed_percent != 100;
    case 3: return g_player.resize != QEAF_AFY_RESIZE_FIT;
    case 4: return g_player.eq_preset != QEAF_AFY_EQ_FLAT;
    default: return g_player.touch_lock != 0;
    }
}

static void draw_settings(void)
{
    for(int i = 0; i < 6; i++) {
        int col = i % 2, row = i / 2;
        int x = 24 + col * (SET_CHIP_W + SET_GAP_X);
        int y = SET_Y0 + row * (SET_CHIP_H + SET_GAP_Y);
        char buf[48];
        draw_chip(x, y, SET_CHIP_W, SET_CHIP_H, setting_label(i, buf),
                  setting_active(i), COL_PRIMARY_LIGHT);
    }
}

/* ---- full frame -------------------------------------------------------- */
static void draw(void)
{
    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    rect(0, 0, SCREEN_W, HDR_H, 0, COL_PRIMARY);
    text_at(28, 6, "Audiofy", 30, COL_TEXT, COL_PRIMARY, 1);
    text_at(28, 64, "Media model - ABI v8 - no audio sink", 14, 0xD71Fu,
            COL_PRIMARY, 0);
    draw_card();
    draw_queue();
    draw_tracks();
    draw_settings();
    text_center(SCREEN_W / 2, 1508,
                "Touch to control - no audio on ABI v9", 14, COL_DIM, COL_BG, 0);
    qeaf_vf_touch_paint(g_api, &g_touch);
}

/* ---- input ------------------------------------------------------------- */
static void cycle_track(int kind)
{
    int32_t current = kind == QEAF_AFY_KIND_AUDIO ? g_player.audio_track
                      : kind == QEAF_AFY_KIND_VIDEO ? g_player.video_track
                      : g_player.subtitle_track;
    int32_t next = -1;
    for(int32_t i = current + 1; i < g_player.track_count; i++)
        if(g_player.tracks[i].kind == kind) { next = i; break; }
    if(next < 0)
        for(int32_t i = 0; i <= current && i < g_player.track_count; i++)
            if(g_player.tracks[i].kind == kind) { next = i; break; }
    if(kind == QEAF_AFY_KIND_SUBTITLE && current >= 0 && next <= current) {
        qeaf_afy_disable_subtitles(&g_player);
        log_text("audiofy: subtitles off");
        return;
    }
    if(next >= 0) {
        (void)qeaf_afy_select_track(&g_player, next);
        log_int("audiofy: track ", (int)next);
    }
}

static int setting_hit(int x, int y)
{
    for(int i = 0; i < 6; i++) {
        int col = i % 2, row = i / 2;
        int cx = 24 + col * (SET_CHIP_W + SET_GAP_X);
        int cy = SET_Y0 + row * (SET_CHIP_H + SET_GAP_Y);
        if(inside(x, y, cx, cy, SET_CHIP_W, SET_CHIP_H)) return i;
    }
    return -1;
}

static void apply_setting(int index)
{
    switch(index) {
    case 0:
        qeaf_afy_set_repeat(&g_player, (g_player.repeat + 1) % 3);
        log_int("audiofy: repeat ", g_player.repeat);
        break;
    case 1:
        qeaf_afy_set_shuffle(&g_player, !g_player.shuffle);
        log_int("audiofy: shuffle ", g_player.shuffle);
        break;
    case 2: {
        int32_t at = 0;
        for(int32_t i = 0; i < SPEED_COUNT; i++)
            if(SPEEDS[i] == g_player.speed_percent) at = i;
        qeaf_afy_set_speed(&g_player, SPEEDS[(at + 1) % SPEED_COUNT]);
        log_int("audiofy: speed ", g_player.speed_percent);
        break;
    }
    case 3:
        qeaf_afy_set_resize(&g_player, (g_player.resize + 1) % 4);
        log_int("audiofy: resize ", g_player.resize);
        break;
    case 4:
        qeaf_afy_set_eq(&g_player, (g_player.eq_preset + 1) % 9);
        log_int("audiofy: eq ", g_player.eq_preset);
        break;
    default:
        qeaf_afy_toggle_touch_lock(&g_player);
        log_int("audiofy: lock ", g_player.touch_lock);
        break;
    }
}

static void touch_transport(int cx, uint32_t now)
{
    qeaf_vf_touch_begin(&g_touch, cx - BTN_R, TRANSPORT_Y - BTN_R,
                        BTN_R * 2, BTN_R * 2, BTN_R, COL_CARD_LIGHT, now);
}

static void touch_setting(int index, uint32_t now)
{
    int col = index % 2, row = index / 2;
    qeaf_vf_touch_begin(&g_touch, 24 + col * (SET_CHIP_W + SET_GAP_X),
                        SET_Y0 + row * (SET_CHIP_H + SET_GAP_Y),
                        SET_CHIP_W, SET_CHIP_H, SET_CHIP_H / 2, COL_CARD, now);
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    if(event->type != QEAF_INPUT_TOUCH) return;
    uint32_t now = (uint32_t)qeaf_api_v8(g_api)->now_ms();
    int x = event->x;
    int y = event->y;

    if(!event->pressed) {
        if(g_touch.active) {
            qeaf_vf_touch_end(&g_touch, now);
            draw();
        }
        return;
    }

    if(g_player.touch_lock) {
        if(setting_hit(x, y) == 5) {
            touch_setting(5, now);
            apply_setting(5);
            draw();
        }
        return;
    }

    if(circle_hit(x, y, BTN_PREV_X, TRANSPORT_Y, BTN_R)) {
        touch_transport(BTN_PREV_X, now);
        log_int("audiofy: prev ", (int)qeaf_afy_prev(&g_player));
        draw();
        return;
    }
    if(circle_hit(x, y, BTN_PLAY_X, TRANSPORT_Y, BTN_R)) {
        touch_transport(BTN_PLAY_X, now);
        (void)qeaf_afy_toggle(&g_player);
        log_text(g_player.playing ? "audiofy: play" : "audiofy: pause");
        draw();
        return;
    }
    if(circle_hit(x, y, BTN_NEXT_X, TRANSPORT_Y, BTN_R)) {
        touch_transport(BTN_NEXT_X, now);
        log_int("audiofy: next ", (int)qeaf_afy_next(&g_player));
        draw();
        return;
    }
    if(circle_hit(x, y, BTN_STOP_X, TRANSPORT_Y, BTN_R)) {
        touch_transport(BTN_STOP_X, now);
        (void)qeaf_afy_stop(&g_player);
        log_text("audiofy: stop");
        draw();
        return;
    }

    for(int i = 0; i < QUEUE_ROWS && i < g_player.queue_count; i++) {
        int ry = QUEUE_ROW_Y + i * (QUEUE_ROW_H + QUEUE_GAP);
        if(inside(x, y, 24, ry, 672, QUEUE_ROW_H)) {
            qeaf_vf_touch_begin(&g_touch, 24, ry, 672, QUEUE_ROW_H, 18,
                                i == g_player.queue_index ? COL_PRIMARY : COL_CARD,
                                now);
            g_player.queue_index = i;
            qeaf_afy_load_current(&g_player);
            log_int("audiofy: select ", i);
            draw();
            return;
        }
    }

    if(y >= TRACK_Y && y < TRACK_Y + TRACK_CHIP_H) {
        for(int i = 0; i < 3; i++) {
            if(inside(x, y, 24 + i * (TRACK_CHIP_W + TRACK_GAP), TRACK_Y,
                      TRACK_CHIP_W, TRACK_CHIP_H)) {
                qeaf_vf_touch_begin(&g_touch,
                                    24 + i * (TRACK_CHIP_W + TRACK_GAP), TRACK_Y,
                                    TRACK_CHIP_W, TRACK_CHIP_H,
                                    TRACK_CHIP_H / 2, COL_CARD, now);
                cycle_track(i == 0 ? QEAF_AFY_KIND_AUDIO
                            : i == 1 ? QEAF_AFY_KIND_SUBTITLE
                            : QEAF_AFY_KIND_VIDEO);
                draw();
                return;
            }
        }
    }

    int setting = setting_hit(x, y);
    if(setting >= 0) {
        touch_setting(setting, now);
        apply_setting(setting);
        draw();
    }
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    if(qeaf_api_v8(g_api) == NULL) return NULL;
    return (void *)&g_player;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    qeaf_afy_init(&g_player);
    for(int32_t i = 0; i < SEED_COUNT; i++) {
        qeaf_afy_item_t item;
        qeaf_afy_item_init(&item, (uint32_t)(i + 1), SEEDS[i].title,
                           SEEDS[i].artist, SEEDS[i].path, SEEDS[i].duration_ms);
        (void)qeaf_afy_enqueue(&g_player, &item);
    }
    (void)qeaf_afy_add_track(&g_player, 1, QEAF_AFY_KIND_AUDIO, "EN", "en");
    (void)qeaf_afy_add_track(&g_player, 2, QEAF_AFY_KIND_AUDIO, "VI", "vi");
    (void)qeaf_afy_add_track(&g_player, 3, QEAF_AFY_KIND_VIDEO, "720p", "und");
    (void)qeaf_afy_add_track(&g_player, 4, QEAF_AFY_KIND_SUBTITLE, "Sub EN", "en");
    (void)qeaf_afy_add_track(&g_player, 5, QEAF_AFY_KIND_SUBTITLE, "Sub VI", "vi");
    (void)qeaf_afy_select_track(&g_player, 0);
    (void)qeaf_afy_select_track(&g_player, 2);
    qeaf_afy_disable_subtitles(&g_player);
    qeaf_afy_set_repeat(&g_player, QEAF_AFY_REPEAT_ALL);
    log_text("audiofy: start (ABI v8, model only, audio=0)");
    draw();
    return 0;
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    int drew = 0;
    if(g_player.playing) {
        (void)qeaf_afy_advance(&g_player, dt_ms);
        draw();
        drew = 1;
    }
    qeaf_vf_touch_update(&g_touch, (uint32_t)now_ms);
    if(!drew && qeaf_vf_touch_animating(&g_touch)) draw();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    (void)qeaf_afy_stop(&g_player);
    log_text("audiofy: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
}
