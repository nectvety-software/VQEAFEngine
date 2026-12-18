/* Feedback Lab - interactive demo of qeaf_visual_feedback.h (ABI v8).
 *
 * Four pressable rows show the single effects and four toggle tiles show the
 * state morph with icon turn/bounce. The app owns every state; on_tick repaints
 * only while an animation is still running. Text uses qeaf_fonts.h (Inter).
 *
 * Canvas 720x1560, arm64 manifest; host builds override to x86_64.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_visual_feedback.h"
#include "qeaf_haptic.h"
#include "qeaf_fonts.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560
#define HDR_H 100

#define DEMO_X 24
#define DEMO_W 672
#define DEMO_H 88
#define DEMO_Y0 130
#define DEMO_STRIDE 100

#define TOGGLE_HEAD_Y 540
#define TOGGLE_X0 24
#define TOGGLE_Y0 566
#define TOGGLE_W 330
#define TOGGLE_H 150
#define TOGGLE_GX 12
#define TOGGLE_GY 12

#define INFO_X 24
#define INFO_Y 900
#define INFO_W 672
#define INFO_H 300

#define CHIP2_Y 1230
#define CHIP2_W 208
#define CHIP2_H 46
#define CHIP2_GAP 12

#define KIND_SCALE 0
#define KIND_RIPPLE 1
#define KIND_HIGHLIGHT 2
#define KIND_ELEVATION 3
#define KIND_TOGGLE 4

#define BUTTON_COUNT 8

#define COL_BG 0x0861u
#define COL_CARD 0x18E3u
#define COL_CARD_LIGHT 0x2945u
#define COL_PRIMARY 0x0A7Eu
#define COL_PRIMARY_LIGHT 0x2D7Fu
#define COL_ACCENT 0xFD20u
#define COL_TEXT 0xFFFFu
#define COL_SOFT 0x8410u
#define COL_DIM 0x4208u

typedef struct {
    qeaf_vf_state_t vf;
    qeaf_vf_style_t style;
    const char *label;
    int kind;
} button_t;

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static button_t g_buttons[BUTTON_COUNT];
static int32_t g_active = -1;
static uint32_t g_now;

/* Haptic/audio side: ABI v9 has no vibrator or audio sink, so the emitters
 * only record the cue for the UI (a real OS service would drive hardware). */
static qeaf_feedback_t g_feedback;
static qeaf_haptic_pattern_t g_last_haptic;
static qeaf_audio_click_t g_last_audio;
static uint32_t g_last_haptic_ms;
static uint8_t g_last_haptic_kind;
static uint8_t g_last_audio_kind;
static int32_t g_haptic_seen;
static int32_t g_audio_seen;
static int32_t g_long_fired;

/* ---- text helpers ------------------------------------------------------ */
static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int v)
{
    char digits[12];
    int n = 0;
    unsigned int u = v < 0 ? (unsigned int)(-(v + 1)) + 1u : (unsigned int)v;
    if(v < 0) *p++ = '-';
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

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg, uint32_t weight)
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

static void rect(int x, int y, int w, int h, int radius, uint16_t color)
{
    if(g_api == NULL) return;
    (void)g_api->fill_rounded_rect(x, y, w, h, radius, color);
}

static void log_text(const char *text)
{
    if(g_api != NULL) g_api->log_utf8(text);
}

static void log_label(const char *prefix, const char *label)
{
    char buf[64];
    char *p = put_str(buf, prefix);
    p = put_str(p, label);
    *p = '\0';
    log_text(buf);
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

static void on_haptic(void *user, const qeaf_haptic_pattern_t *pattern)
{
    (void)user;
    g_last_haptic = *pattern;
    g_last_haptic_ms = g_now;
}

static void on_audio(void *user, const qeaf_audio_click_t *click)
{
    (void)user;
    g_last_audio = *click;
}

/* Fires a cue and logs whether it fired, was muted by settings, or hit the
 * 30 ms cooldown. */
static void fire(uint8_t haptic, uint8_t audio)
{
    uint32_t before = g_feedback.suppressed;
    int rc = qeaf_feedback_play(&g_feedback, haptic, audio, g_now);
    const char *result = rc == 0 ? "fired"
                        : g_feedback.suppressed > before ? "suppressed" : "muted";
    char msg[64];
    char *p;
    if(rc == 0) {
        if(haptic != QEAF_HAPTIC_NONE) {
            g_last_haptic_kind = haptic;
            g_haptic_seen = 1;
        }
        if(audio != QEAF_AUDIO_NONE) {
            g_last_audio_kind = audio;
            g_audio_seen = 1;
        }
    }
    p = put_str(msg, "haptic: ");
    p = put_str(p, result);
    p = put_str(p, " ");
    p = put_str(p, qeaf_haptic_name(haptic));
    *p = '\0';
    log_text(msg);
}

/* Any effect still moving? Ripple outlives release, morph outlives toggle. */
static int vf_animating(const qeaf_vf_state_t *state, uint32_t now)
{
    if(state->down) return 1;
    if(now - state->up_ms < QEAF_VF_RELEASE_MS) return 1;
    if(now - state->down_ms < QEAF_VF_RIPPLE_MS) return 1;
    if(state->morph_on && now - state->morph_ms < QEAF_VF_MORPH_MS) return 1;
    return 0;
}

static int scaled(int value, uint32_t scale_q8)
{
    return (int)((int64_t)value * scale_q8 / QEAF_VF_ONE);
}

/* ---- toggle icons ------------------------------------------------------ */
static void draw_toggle_icon(int kind, int cx, int cy, uint16_t fg,
                             uint16_t bg, uint32_t scale_q8)
{
    int s = scaled(1, scale_q8);
    if(s < 1) s = 1;
    switch(kind) {
    case 0: /* Wi-Fi: three bars */
        rect(cx - 20 * s, cy - 14 * s, 40 * s, 5 * s, 2 * s, fg);
        rect(cx - 13 * s, cy - 4 * s, 26 * s, 5 * s, 2 * s, fg);
        rect(cx - 6 * s, cy + 6 * s, 12 * s, 5 * s, 2 * s, fg);
        break;
    case 1: /* Bluetooth: mast plus two side arms */
        rect(cx - 2 * s, cy - 18 * s, 4 * s, 36 * s, 2 * s, fg);
        rect(cx, cy - 16 * s, 12 * s, 4 * s, 2 * s, fg);
        rect(cx + 8 * s, cy - 12 * s, 4 * s, 10 * s, 2 * s, fg);
        rect(cx, cy + 12 * s, 12 * s, 4 * s, 2 * s, fg);
        rect(cx + 8 * s, cy + 2 * s, 4 * s, 10 * s, 2 * s, fg);
        break;
    case 2: /* Torch */
        rect(cx - 6 * s, cy - 8 * s, 12 * s, 24 * s, 4 * s, fg);
        rect(cx - 10 * s, cy - 16 * s, 20 * s, 7 * s, 3 * s, fg);
        rect(cx - 3 * s, cy + 2 * s, 6 * s, 8 * s, 3 * s, bg);
        break;
    default: /* Rotate: square ring plus arrow */
        rect(cx - 16 * s, cy - 16 * s, 32 * s, 5 * s, 2 * s, fg);
        rect(cx - 16 * s, cy + 11 * s, 32 * s, 5 * s, 2 * s, fg);
        rect(cx - 16 * s, cy - 16 * s, 5 * s, 32 * s, 2 * s, fg);
        rect(cx + 11 * s, cy - 16 * s, 5 * s, 20 * s, 2 * s, fg);
        rect(cx + 5 * s, cy - 2 * s, 11 * s, 5 * s, 2 * s, fg);
        break;
    }
}

/* ---- button painting --------------------------------------------------- */
static uint16_t button_surface(const button_t *b)
{
    uint32_t morph = qeaf_vf_morph(&b->vf, g_now);
    return qeaf_vf_surface_color(&b->style, b->vf.toggled, morph);
}

static void draw_press_button(int index)
{
    button_t *b = &g_buttons[index];
    uint16_t surface = button_surface(b);
    int32_t x, y, w, h;
    (void)qeaf_vf_paint(g_api, &b->vf, &b->style, COL_BG, g_now);
    qeaf_vf_scaled_rect(b->style.x, b->style.y, b->style.w, b->style.h,
                        qeaf_vf_scale_q8(&b->vf, g_now), &x, &y, &w, &h);
    text_center(x + w / 2, y + (h - line_h(16)) / 2, b->label, 16, COL_TEXT,
                surface, 1);
}

static void draw_toggle_tile(int index)
{
    button_t *b = &g_buttons[4 + index];
    uint16_t surface = button_surface(b);
    int32_t x, y, w, h;
    (void)qeaf_vf_paint(g_api, &b->vf, &b->style, COL_BG, g_now);
    qeaf_vf_scaled_rect(b->style.x, b->style.y, b->style.w, b->style.h,
                        qeaf_vf_scale_q8(&b->vf, g_now), &x, &y, &w, &h);
    draw_toggle_icon(index, x + w / 2, y + 54,
                     b->vf.toggled ? COL_TEXT : COL_SOFT, surface,
                     qeaf_vf_icon_scale_q8(&b->vf, g_now));
    text_center(x + w / 2, y + h - 36, b->label, 16, COL_TEXT, surface, 1);
}

/* ---- info panel -------------------------------------------------------- */
static void draw_info(void)
{
    char line[112];
    char *p;
    rect(INFO_X, INFO_Y, INFO_W, INFO_H, 24, COL_CARD);
    text_at(48, INFO_Y + 14, "Animation state", 18, COL_TEXT, COL_CARD, 1);

    p = put_str(line, "scale ");
    p = put_int(p, (int)qeaf_vf_scale_q8(&g_buttons[0].vf, g_now));
    p = put_str(p, "  press ");
    p = put_int(p, QEAF_VF_PRESS_SCALE);
    p = put_str(p, "  release ");
    p = put_int(p, QEAF_VF_RELEASE_MS);
    p = put_str(p, " ms");
    *p = '\0';
    text_at(48, INFO_Y + 52, line, 13, COL_SOFT, COL_CARD, 0);

    {
        int32_t max_r = qeaf_vf_ripple_max_radius(&g_buttons[1].style,
                                                 g_buttons[1].vf.touch_x,
                                                 g_buttons[1].vf.touch_y);
        p = put_str(line, "ripple r=");
        p = put_int(p, (int)qeaf_vf_ripple_radius(&g_buttons[1].vf, g_now, max_r));
        p = put_str(p, " alpha=");
        p = put_int(p, (int)qeaf_vf_ripple_alpha(&g_buttons[1].vf, g_now));
        p = put_str(p, " / ");
        p = put_int(p, QEAF_VF_RIPPLE_MS);
        p = put_str(p, " ms");
        *p = '\0';
    }
    text_at(48, INFO_Y + 80, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "highlight alpha=");
    p = put_int(p, (int)qeaf_vf_highlight_alpha(&g_buttons[2].vf, g_now));
    p = put_str(p, " / max ");
    p = put_int(p, QEAF_VF_HIGHLIGHT_MAX);
    *p = '\0';
    text_at(48, INFO_Y + 108, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "elevation ");
    p = put_int(p, (int)qeaf_vf_elevation(&g_buttons[3].vf, &g_buttons[3].style));
    p = put_str(p, " of ");
    p = put_int(p, g_buttons[3].style.elevation);
    *p = '\0';
    text_at(48, INFO_Y + 136, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "morph ");
    p = put_int(p, (int)qeaf_vf_morph(&g_buttons[4].vf, g_now));
    p = put_str(p, "  icon turn ");
    p = put_int(p, (int)qeaf_vf_icon_turn(&g_buttons[4].vf, g_now));
    p = put_str(p, "  scale ");
    p = put_int(p, (int)qeaf_vf_icon_scale_q8(&g_buttons[4].vf, g_now));
    *p = '\0';
    text_at(48, INFO_Y + 164, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "toggled ");
    p = put_int(p, g_buttons[4].vf.toggled);
    p = put_str(p, "  hover ");
    p = put_int(p, g_buttons[4].vf.down);
    p = put_str(p, "  active ");
    p = put_int(p, (int)g_active);
    *p = '\0';
    text_at(48, INFO_Y + 192, line, 13, COL_DIM, COL_CARD, 0);

    p = put_str(line, "haptic ");
    p = put_str(p, g_haptic_seen ? qeaf_haptic_name(g_last_haptic_kind) : "-");
    p = put_str(p, " ");
    p = put_int(p, (int)g_last_haptic.duration_ms);
    p = put_str(p, " ms amp ");
    p = put_int(p, (int)g_last_haptic.amplitude);
    *p = '\0';
    text_at(48, INFO_Y + 220, line, 13, COL_SOFT, COL_CARD, 0);

    p = put_str(line, "audio ");
    p = put_str(p, g_audio_seen ? qeaf_audio_click_name(g_last_audio_kind) : "-");
    p = put_str(p, " gain ");
    p = put_int(p, (int)g_last_audio.gain);
    p = put_str(p, "  fired ");
    p = put_int(p, (int)g_feedback.haptic_fired);
    p = put_str(p, "/");
    p = put_int(p, (int)g_feedback.audio_fired);
    p = put_str(p, " suppressed ");
    p = put_int(p, (int)g_feedback.suppressed);
    *p = '\0';
    text_at(48, INFO_Y + 248, line, 13, COL_SOFT, COL_CARD, 0);

    /* Motor envelope of the last cue. */
    rect(48, INFO_Y + 278, 624, 8, 4, COL_CARD_LIGHT);
    if(g_haptic_seen) {
        uint32_t level = qeaf_haptic_envelope(&g_last_haptic,
                                             g_now - g_last_haptic_ms);
        int32_t width = (int32_t)(624u * level / 255u);
        if(width > 0) rect(48, INFO_Y + 278, width, 8, 4, COL_ACCENT);
    }
}

/* User-settings chips for the haptic policy. */
static void draw_haptic_chips(void)
{
    char labels[3][32];
    char *p;
    p = put_str(labels[0], "Haptics: ");
    p = put_str(p, g_feedback.settings.haptics ? "on" : "off");
    *p = '\0';
    p = put_str(labels[1], "Sounds: ");
    p = put_str(p, g_feedback.settings.touch_sounds ? "on" : "off");
    *p = '\0';
    p = put_str(labels[2], "Reduced: ");
    p = put_str(p, g_feedback.settings.reduced ? "on" : "off");
    *p = '\0';
    int active[3] = { g_feedback.settings.haptics,
                      g_feedback.settings.touch_sounds,
                      g_feedback.settings.reduced };
    for(int i = 0; i < 3; i++) {
        int x = 24 + i * (CHIP2_W + CHIP2_GAP);
        uint16_t bg = active[i] ? COL_PRIMARY : COL_CARD;
        uint16_t fg = active[i] ? COL_TEXT : COL_SOFT;
        rect(x, CHIP2_Y, CHIP2_W, CHIP2_H, CHIP2_H / 2, bg);
        text_center(x + CHIP2_W / 2, CHIP2_Y + (CHIP2_H - line_h(13)) / 2,
                    labels[i], 13, fg, bg, 0);
    }
}

/* ---- full frame -------------------------------------------------------- */
static void draw(void)
{
    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    rect(0, 0, SCREEN_W, HDR_H, 0, COL_PRIMARY);
    text_at(28, 4, "Feedback Lab", 30, COL_TEXT, COL_PRIMARY, 1);
    text_at(28, 58, "qeaf_visual_feedback.h - ABI v8", 14, 0xD71Fu,
            COL_PRIMARY, 0);
    for(int i = 0; i < 4; i++) draw_press_button(i);
    text_at(24, TOGGLE_HEAD_Y, "Toggle tiles", 20, COL_TEXT, COL_BG, 1);
    for(int i = 0; i < 4; i++) draw_toggle_tile(i);
    draw_info();
    draw_haptic_chips();
    text_center(SCREEN_W / 2, 1508,
                "Hold for scale - tap for ripple - tiles morph", 13,
                COL_DIM, COL_BG, 0);
}

/* ---- input ------------------------------------------------------------- */
static int32_t hit_button(int x, int y)
{
    for(int32_t i = 0; i < BUTTON_COUNT; i++) {
        const qeaf_vf_style_t *s = &g_buttons[i].style;
        if(x >= s->x && x < s->x + s->w && y >= s->y && y < s->y + s->h)
            return i;
    }
    return -1;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    if(event->type != QEAF_INPUT_TOUCH) return;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : g_now;

    if(event->pressed && g_active < 0 && event->y >= CHIP2_Y &&
       event->y < CHIP2_Y + CHIP2_H) {
        for(int i = 0; i < 3; i++) {
            int cx = 24 + i * (CHIP2_W + CHIP2_GAP);
            if(!inside(event->x, event->y, cx, CHIP2_Y, CHIP2_W, CHIP2_H))
                continue;
            qeaf_feedback_settings_t settings = g_feedback.settings;
            if(i == 0) settings.haptics = settings.haptics ? 0u : 1u;
            else if(i == 1) settings.touch_sounds = settings.touch_sounds ? 0u : 1u;
            else settings.reduced = settings.reduced ? 0u : 1u;
            qeaf_feedback_set_settings(&g_feedback, settings);
            g_now = now;
            fire(QEAF_HAPTIC_TOGGLE, QEAF_AUDIO_TOGGLE);
            draw();
            return;
        }
    }

    if(event->pressed) {
        if(g_active >= 0) {
            /* Drag while held: tilt, glow follow and magnetic icon. */
            qeaf_vf_move(&g_buttons[g_active].vf, event->x, event->y);
            g_now = now;
            draw();
            return;
        }
        int32_t index = hit_button(event->x, event->y);
        if(index < 0) return;
        g_active = index;
        g_long_fired = 0;
        qeaf_vf_down(&g_buttons[index].vf, event->x, event->y, now);
        log_label("vf: down ", g_buttons[index].label);
        g_now = now;
        fire(QEAF_HAPTIC_TICK, QEAF_AUDIO_CLICK);
    } else {
        if(g_active < 0) return;
        button_t *b = &g_buttons[g_active];
        qeaf_vf_up(&b->vf, now);
        if(b->kind == KIND_TOGGLE) {
            char msg[64];
            char *p;
            qeaf_vf_toggle(&b->vf, now);
            p = put_str(msg, "vf: toggle ");
            p = put_str(p, b->label);
            p = put_str(p, b->vf.toggled ? " on" : " off");
            *p = '\0';
            log_text(msg);
            fire(QEAF_HAPTIC_TOGGLE, QEAF_AUDIO_TOGGLE);
        } else {
            log_label("vf: up ", b->label);
        }
        g_active = -1;
        g_long_fired = 0;
    }
    g_now = now;
    draw();
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)dt_ms;
    g_now = (uint32_t)now_ms;
    if(g_active >= 0 && !g_long_fired &&
       qeaf_feedback_should_long_press(g_now - g_buttons[g_active].vf.down_ms)) {
        fire(QEAF_HAPTIC_LONG_PRESS, QEAF_AUDIO_POP);
        g_long_fired = 1;
    }
    int animating = 0;
    for(int32_t i = 0; i < BUTTON_COUNT; i++)
        if(vf_animating(&g_buttons[i].vf, g_now)) animating = 1;
    if(g_haptic_seen && g_now - g_last_haptic_ms < 120u) animating = 1;
    if(animating) draw();
    return 0;
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_buttons;
}

static void setup_button(int index, int kind, const char *label,
                         qeaf_vf_style_t style)
{
    g_buttons[index].kind = kind;
    g_buttons[index].label = label;
    g_buttons[index].style = style;
    qeaf_vf_init(&g_buttons[index].vf);
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    g_active = -1;
    qeaf_feedback_settings_t settings = qeaf_feedback_default_settings();
    qeaf_feedback_init(&g_feedback, settings);
    qeaf_feedback_set_emitters(&g_feedback, NULL, on_haptic, on_audio);
    g_haptic_seen = 0;
    g_audio_seen = 0;
    g_long_fired = 0;
    setup_button(0, KIND_SCALE, "Scale + Bounce",
                 qeaf_vf_style(DEMO_X, DEMO_Y0, DEMO_W, DEMO_H, 24,
                               COL_CARD_LIGHT, COL_CARD_LIGHT, COL_TEXT,
                               0x0000, 2));
    setup_button(1, KIND_RIPPLE, "Ripple / Ink",
                 qeaf_vf_style(DEMO_X, DEMO_Y0 + DEMO_STRIDE, DEMO_W, DEMO_H, 18,
                               COL_CARD, COL_CARD, COL_TEXT, 0x0000, 0));
    setup_button(2, KIND_HIGHLIGHT, "Highlight Dim",
                 qeaf_vf_style(DEMO_X, DEMO_Y0 + DEMO_STRIDE * 2, DEMO_W, DEMO_H,
                               18, COL_CARD, COL_CARD, COL_TEXT, 0x0000, 0));
    setup_button(3, KIND_ELEVATION, "Elevation FAB",
                 qeaf_vf_style(DEMO_X, DEMO_Y0 + DEMO_STRIDE * 3, DEMO_W, DEMO_H,
                               44, COL_PRIMARY, COL_PRIMARY, COL_TEXT,
                               0x0000, 3));
    static const char *const toggle_labels[4] = {
        "Wi-Fi", "Bluetooth", "Flashlight", "Rotate"
    };
    for(int i = 0; i < 4; i++) {
        setup_button(4 + i, KIND_TOGGLE, toggle_labels[i],
                     qeaf_vf_style(TOGGLE_X0 + (i % 2) * (TOGGLE_W + TOGGLE_GX),
                                   TOGGLE_Y0 + (i / 2) * (TOGGLE_H + TOGGLE_GY),
                                   TOGGLE_W, TOGGLE_H, 24, COL_CARD,
                                   COL_PRIMARY, COL_TEXT, 0x0000, 1));
    }
    log_text("feedback-lab: start (ABI v8)");
    draw();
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
    log_text("feedback-lab: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}
