/* Libs Showcase - a native QEAPP that exercises the new VQEAFEngine
 * libraries together:
 *
 *   qeaf_button_effects.h   Material buttons with water-drop ripple
 *   qeaf_radio.h            33 CSS radio styles
 *   qeaf_box_shadow.h       96 CSS box shadows
 *   qeaf_flubber.h          41 animation presets / 31 curves
 *   qeaf_dynamic_components.h  runtime component registry + JSON schema
 *   qeaf_floating_view.h    draggable floating card
 *   qeaf_plyr.h             media player model feeding the floating card
 *
 * ABI v7 (on_tick drives the animations). Freestanding C: no libc.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_material.h"
#include "qeaf_button_effects.h"
#include "qeaf_box_shadow.h"
#include "qeaf_radio.h"
#include "qeaf_flubber.h"
#include "qeaf_dynamic_components.h"
#include "qeaf_floating_view.h"
#include "qeaf_plyr.h"

#define SCREEN_W 720
#define SCREEN_H 1560
#define APP_BAR_H 116
#define TAB_COUNT 5

enum {
    TAB_BUTTONS = 0,
    TAB_RADIOS,
    TAB_SHADOWS,
    TAB_MOTION,
    TAB_DYNAMIC
};

static const char *const TAB_NAMES[TAB_COUNT] = {
    "Buttons", "Radios", "Shadows", "Motion", "Dynamic"
};

/* Presets cycled by the motion tab. */
static const uint8_t MOTION_PRESETS[6] = {
    QEAF_FL_PRESET_ZOOM_IN, QEAF_FL_PRESET_SHAKE, QEAF_FL_PRESET_MORPH,
    QEAF_FL_PRESET_POP, QEAF_FL_PRESET_WOBBLE, QEAF_FL_PRESET_SWING
};

/* Shadow presets shown by the gallery (indices into the 96-preset catalog). */
static const uint8_t SHADOW_SEED[8] = { 0, 4, 9, 13, 16, 19, 20, 25 };

static const char *const BUTTON_LABELS[4] = { "Filled", "Tonal", "Outlined", "Text" };
static const uint8_t BUTTON_STYLES[4] = {
    QEAF_BX_FILLED, QEAF_BX_TONAL, QEAF_BX_OUTLINED, QEAF_BX_TEXT
};

/* Column + Label + Button + Checkbox + Slider template with one parameter. */
static const char *const DYN_TEMPLATE =
    "{"
    "  \"metadata-version\": 1,"
    "  \"name\": \"showcase-form\","
    "  \"keys\": [\"title\"],"
    "  \"components\": ["
    "    {"
    "      \"id\": \"dyn-root\","
    "      \"type\": \"Column\","
    "      \"properties\": { \"Gap\": 10 },"
    "      \"components\": ["
    "        { \"id\": \"dyn-title\", \"type\": \"Label\","
    "          \"properties\": { \"Text\": \"{title}\", \"FontSize\": 32, \"BackgroundColor\": \"#f8fafd\" } },"
    "        { \"id\": \"dyn-save\", \"type\": \"Button\","
    "          \"properties\": { \"Text\": \"SAVE\", \"BackgroundColor\": \"#0b57d0\", \"TextColor\": \"#ffffff\" } },"
    "        { \"id\": \"dyn-check\", \"type\": \"Checkbox\","
    "          \"properties\": { \"Text\": \"Remember me\", \"Checked\": false } },"
    "        { \"id\": \"dyn-slider\", \"type\": \"Slider\","
    "          \"properties\": { \"Value\": 30 } }"
    "      ]"
    "    }"
    "  ]"
    "}";

static struct {
    const qeaf_app_api_v6 *api;
    const qeaf_app_api_v7 *v7;
    int started;
    int tab;
    uint32_t now_ms;

    /* Buttons tab */
    qeaf_bx_button_t buttons[5];
    qeaf_bx_button_t nav[3];
    uint32_t taps[5];
    uint32_t hero_ms;

    /* Radios tab */
    int radio_page;
    int radio_checked;
    uint32_t radio_flash_ms;

    /* Shadows tab */
    uint8_t shadow_preset[8];

    /* Motion tab */
    qeaf_fl_animator_t motion;
    int motion_index;
    uint32_t motion_ms;

    /* Dynamic tab */
    qeaf_dyn_registry_t dyn;
    int dyn_ready;
    qeaf_dyn_renderer_t dyn_renderer;
    char dyn_log[32];

    /* Floating player */
    qeaf_fv_t floating;
    qeaf_plyr_t player;
    int floating_drag;
    uint32_t player_position_ms;
    uint32_t player_event_ms;
} g;

/* ------------------------------------------------------------- helpers */

static uint16_t blend(uint16_t a, uint16_t b, uint32_t num, uint32_t den)
{
    int32_t ar = (int32_t)((a >> 11) & 0x1F), ag = (int32_t)((a >> 5) & 0x3F), ab = (int32_t)(a & 0x1F);
    int32_t br = (int32_t)((b >> 11) & 0x1F), bg = (int32_t)((b >> 5) & 0x3F), bb = (int32_t)(b & 0x1F);
    ar = ((ar << 3) | (ar >> 2)) + ((((br << 3) | (br >> 2)) - ((ar << 3) | (ar >> 2))) * (int32_t)num / (int32_t)den);
    ag = ((ag << 2) | (ag >> 4)) + ((((bg << 2) | (bg >> 4)) - ((ag << 2) | (ag >> 4))) * (int32_t)num / (int32_t)den);
    ab = ((ab << 3) | (ab >> 2)) + ((((bb << 3) | (bb >> 2)) - ((ab << 3) | (ab >> 2))) * (int32_t)num / (int32_t)den);
    return (uint16_t)((((uint16_t)(ar * 31 / 255)) << 11) | (((uint16_t)(ag * 63 / 255)) << 5) |
                      ((uint16_t)(ab * 31 / 255)));
}

static int append_text(char *buffer, int pos, const char *text)
{
    while(*text != '\0') buffer[pos++] = *text++;
    return pos;
}

static int append_int(char *buffer, int pos, int value)
{
    char digits[12];
    int count = 0;
    if(value < 0) {
        buffer[pos++] = '-';
        value = -value;
    }
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while(value > 0);
    while(count > 0) buffer[pos++] = digits[--count];
    return pos;
}

static const char *finish(char *buffer, int pos)
{
    buffer[pos] = '\0';
    return buffer;
}

static int inside(qeaf_rect_t rect, int x, int y)
{
    return x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h;
}

static qeaf_rect_t rect_of(int x, int y, int w, int h)
{
    qeaf_rect_t rect;
    rect.x = x; rect.y = y; rect.w = w; rect.h = h;
    return rect;
}

/* ------------------------------------------------------------ renderers */

static void canvas_rect(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                        int32_t radius, uint16_t colour)
{
    const qeaf_app_api_v6 *api = user;
    (void)api->fill_rounded_rect(x, y, w, h, radius, colour);
}

static void dyn_canvas_rect(void *user, qeaf_dyn_rect_t rect, int32_t radius, uint16_t colour)
{
    const qeaf_app_api_v6 *api = user;
    (void)api->fill_rounded_rect(rect.x, rect.y, rect.w, rect.h, radius, colour);
}

static void canvas_text(void *user, int32_t x, int32_t y, const char *text,
                        uint32_t size, int bold, uint16_t fg, uint16_t bg)
{
    const qeaf_app_api_v6 *api = user;
    (void)api->draw_text_ex(x, y, text, size,
                            bold ? QEAF_TEXT_WEIGHT_BOLD : QEAF_TEXT_WEIGHT_REGULAR,
                            fg, bg);
}

static int32_t canvas_text_width(void *user, const char *text, uint32_t size)
{
    const qeaf_app_api_v6 *api = user;
    qeaf_text_metrics_t metrics;
    if(api->measure_text(text, size, &metrics) != 0) return 0;
    return metrics.width;
}

static qeaf_radio_renderer_t radio_renderer(void)
{
    qeaf_radio_renderer_t renderer;
    renderer.user = (void *)g.api;
    renderer.rect = canvas_rect;
    renderer.text = canvas_text;
    renderer.text_width = canvas_text_width;
    return renderer;
}

/* ---------------------------------------------------------------- tabs */

static void draw_tabs(void)
{
    int i;
    for(i = 0; i < TAB_COUNT; i++) {
        int x = 8 + i * 144;
        int active = g.tab == i;
        (void)g.api->fill_rounded_rect(x, 62, 136, 40, 20,
                                       active ? QEAF_MD_ON_PRIMARY : QEAF_MD_PRIMARY);
        qeaf_md_text_centered(g.api, x, 62, 136, 40, TAB_NAMES[i], 16,
                              active ? QEAF_TEXT_WEIGHT_BOLD : QEAF_TEXT_WEIGHT_REGULAR,
                              active ? QEAF_MD_PRIMARY : QEAF_MD_ON_PRIMARY,
                              active ? QEAF_MD_ON_PRIMARY : QEAF_MD_PRIMARY);
    }
}

/* ------------------------------------------------------- buttons tab */

static void draw_buttons_tab(void)
{
    char line[96];
    int pos = 0;
    int i;
    for(i = 0; i < 4; i++) {
        qeaf_bx_draw_button(g.api, &g.buttons[i], (qeaf_bx_style_t)BUTTON_STYLES[i],
                            BUTTON_LABELS[i], 24, QEAF_MD_BACKGROUND, NULL);
        if(i > 0) pos = append_text(line, pos, " | ");
        pos = append_int(line, pos, (int)g.taps[i]);
    }
    qeaf_md_text(g.api, 48, 622, finish(line, pos), 16, QEAF_TEXT_WEIGHT_REGULAR,
                 QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
    qeaf_bx_draw_button(g.api, &g.buttons[4], QEAF_BX_FILLED, "WATER DROP", 32,
                        QEAF_MD_BACKGROUND, NULL);
    qeaf_md_text(g.api, 48, 852, "ripple 520 ms, splash 420 ms, hover 8%",
                 16, QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
}

/* -------------------------------------------------------- radios tab */

static void draw_radios_tab(void)
{
    qeaf_radio_renderer_t renderer = radio_renderer();
    int row;
    char caption[32];
    int pos;
    for(row = 0; row < 6; row++) {
        int index = g.radio_page * 6 + row;
        int y = 150 + row * 88;
        const qeaf_radio_style_t *style;
        int checked;
        if(index >= QEAF_RADIO_COUNT) break;
        style = qeaf_radio_style((uint32_t)index);
        checked = index == g.radio_checked;
        if(checked)
            (void)g.api->fill_rounded_rect(40, y - 12, 640, 72, 20, QEAF_MD_PRIMARY_CONTAINER);
        pos = append_text(caption, 0, "Style ");
        pos = append_int(caption, pos, index);
        qeaf_radio_draw(&renderer, style, 64, y, checked, finish(caption, pos),
                        checked ? QEAF_MD_PRIMARY_CONTAINER : QEAF_MD_BACKGROUND);
    }
    pos = append_text(caption, 0, "Page ");
    pos = append_int(caption, pos, g.radio_page + 1);
    pos = append_text(caption, pos, "/6");
    qeaf_md_text(g.api, 48, 702, finish(caption, pos), 16, QEAF_TEXT_WEIGHT_REGULAR,
                 QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
    qeaf_bx_draw_button(g.api, &g.nav[0], QEAF_BX_OUTLINED, "< PREV", 20,
                        QEAF_MD_BACKGROUND, NULL);
    qeaf_bx_draw_button(g.api, &g.nav[1], QEAF_BX_OUTLINED, "NEXT >", 20,
                        QEAF_MD_BACKGROUND, NULL);
}

/* ------------------------------------------------------- shadows tab */

static void draw_shadows_tab(void)
{
    int i;
    char caption[24];
    int pos;
    for(i = 0; i < 8; i++) {
        int x = 48 + (i % 2) * 324;
        int y = 150 + (i / 2) * 132;
        qeaf_rect_t card = rect_of(x, y, 300, 96);
        const qeaf_sh_preset_t *preset = qeaf_sh_preset(g.shadow_preset[i]);
        qeaf_sh_draw(g.api, card, 16, preset, QEAF_MD_BACKGROUND);
        (void)g.api->fill_rounded_rect(card.x, card.y, card.w, card.h, 16, QEAF_MD_SURFACE);
        pos = append_text(caption, 0, "#");
        pos = append_int(caption, pos, g.shadow_preset[i]);
        if(preset != NULL && preset->credits[0] != '\0') {
            pos = append_text(caption, pos, " ");
            pos = append_text(caption, pos, preset->credits);
        }
        qeaf_md_text(g.api, card.x + 16, card.y + 36, finish(caption, pos), 16,
                     QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, QEAF_MD_SURFACE);
    }
    qeaf_md_text(g.api, 48, 696, "tap a card to cycle its shadow", 16,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
}

/* -------------------------------------------------------- motion tab */
static void motion_next(void)
{
    qeaf_fl_body_t body;
    g.motion_index = (g.motion_index + 1) % 6;
    qeaf_fl_body_init(&body, (qeaf_fl_preset_t)MOTION_PRESETS[g.motion_index]);
    qeaf_fl_body_set_duration(&body, 900);
    qeaf_fl_animator_init(&g.motion, &body);
    qeaf_fl_start(&g.motion);
    g.motion_ms = 0;
}

static void draw_motion_tab(void)
{
    qeaf_fl_transform_t value = qeaf_fl_value(&g.motion);
    int w = (int)(160.0f * value.scale_x);
    int h = (int)(160.0f * value.scale_y);
    int x = 360 - w / 2 + (int)value.translation_x;
    int y = 400 - h / 2 + (int)value.translation_y;
    uint16_t colour = blend(QEAF_MD_BACKGROUND, QEAF_MD_PRIMARY,
                            (uint32_t)(value.alpha * 255.0f), 255);
    int fraction = (int)(qeaf_fl_fraction(&g.motion) * 100.0f);
    char line[64];
    int pos;
    if(w < 8) w = 8;
    if(h < 8) h = 8;
    (void)g.api->draw_elevation(x, y, w, h, 24, QEAF_ELEVATION_MEDIUM);
    (void)g.api->fill_rounded_rect(x, y, w, h, 24, colour);
    pos = append_text(line, 0, qeaf_fl_preset_name((qeaf_fl_preset_t)MOTION_PRESETS[g.motion_index]));
    qeaf_md_text(g.api, 48, 560, finish(line, pos), 24, QEAF_TEXT_WEIGHT_BOLD,
                 QEAF_MD_ON_SURFACE, QEAF_MD_BACKGROUND);
    (void)g.api->fill_rounded_rect(48, 600, 624, 12, 6, QEAF_MD_OUTLINE);
    (void)g.api->fill_rounded_rect(48, 600, 624 * fraction / 100, 12, 6, QEAF_MD_PRIMARY);
    qeaf_bx_draw_button(g.api, &g.nav[2], QEAF_BX_TONAL, "NEXT PRESET", 20,
                        QEAF_MD_BACKGROUND, NULL);
}

/* ------------------------------------------------------ dynamic tab */

static void dynamic_ensure(void)
{
    uint32_t created = 0;
    const char *params[1];
    if(g.dyn_ready) return;
    qeaf_dyn_init(&g.dyn);
    qeaf_dyn_set_screen(&g.dyn, (qeaf_dyn_rect_t){ 48, 150, 624, 640 });
    params[0] = "Hello dynamic";
    if(qeaf_dyn_schema(&g.dyn, DYN_TEMPLATE, params, 1, &created) != 0) {
        g.dyn_log[0] = '!';
        g.dyn_log[1] = '\0';
    } else {
        int pos = append_text(g.dyn_log, 0, "created ");
        append_int(g.dyn_log, pos, (int)created);
    }
    g.dyn_ready = 1;
}

static void dynamic_tap(int x, int y)
{
    uint8_t i;
    qeaf_dyn_value_t out;
    for(i = 0; i < QEAF_DYN_MAX_COMPONENTS; i++) {
        const char *id = qeaf_dyn_get_id(&g.dyn, i);
        qeaf_dyn_widget_t *widget;
        if(id[0] == '\0') continue;
        widget = qeaf_dyn_get(&g.dyn, id);
        if(widget == NULL || x < widget->rect.x || x >= widget->rect.x + widget->rect.w ||
           y < widget->rect.y || y >= widget->rect.y + widget->rect.h)
            continue;
        if(widget->kind == QEAF_DYN_BUTTON) {
            (void)qeaf_dyn_invoke(&g.dyn, id, "PerformClick", NULL, 0, &out);
            append_text(g.dyn_log, 0, "saved!");
        } else if(widget->kind == QEAF_DYN_CHECKBOX) {
            (void)qeaf_dyn_invoke(&g.dyn, id, "Toggle", NULL, 0, &out);
            append_text(g.dyn_log, 0, "toggled");
        } else if(widget->kind == QEAF_DYN_SLIDER) {
            int value = (x - widget->rect.x) * 100 / (widget->rect.w > 0 ? widget->rect.w : 1);
            (void)qeaf_dyn_set_property(&g.dyn, id, "Value",
                                         &(qeaf_dyn_value_t){ .kind = QEAF_DYN_VALUE_INT,
                                                              .number = value });
            append_text(g.dyn_log, 0, "slider");
        }
        return;
    }
}

static void draw_dynamic_tab(void)
{
    dynamic_ensure();
    qeaf_dyn_layout(&g.dyn);
    qeaf_dyn_draw(&g.dyn, &g.dyn_renderer);
    qeaf_md_text(g.api, 48, 820, g.dyn_log, 16, QEAF_TEXT_WEIGHT_REGULAR,
                 QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
}

/* ---------------------------------------------------- floating player */

static qeaf_rect_t floating_card(void)
{
    return rect_of(g.floating.position.x, g.floating.position.y, 380, 150);
}

static void draw_floating_player(void)
{
    qeaf_rect_t card = floating_card();
    const qeaf_sh_preset_t *shadow = qeaf_sh_preset(9);
    qeaf_sh_draw(g.api, card, 20, shadow, QEAF_MD_BACKGROUND);
    uint32_t duration = g.player.duration_ms > 0 ? g.player.duration_ms : 1;
    int progress = (int)(260u * g.player_position_ms / duration);
    qeaf_md_text(g.api, card.x + 16, card.y + 12, "Now playing", 16,
                 QEAF_TEXT_WEIGHT_BOLD, QEAF_MD_ON_SURFACE, QEAF_MD_SURFACE);
    qeaf_md_text(g.api, card.x + 16, card.y + 36, g.player.source.bytes, 16,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, QEAF_MD_SURFACE);
    (void)g.api->fill_rounded_rect(card.x + 16, card.y + 66, 260, 8, 4, QEAF_MD_OUTLINE);
    (void)g.api->fill_rounded_rect(card.x + 16, card.y + 66, progress, 8, 4,
                                    QEAF_MD_PRIMARY);
    qeaf_md_text(g.api, card.x + 16, card.y + 84,
                 qeaf_plyr_format(g.player_position_ms).bytes, 16,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, QEAF_MD_SURFACE);
    /* play/pause disc */
    (void)g.api->fill_rounded_rect(card.x + card.w - 64, card.y + 78, 48, 48, 24,
                                    QEAF_MD_PRIMARY);
    qeaf_md_text_centered(g.api, card.x + card.w - 64, card.y + 78, 48, 48,
                          g.player.state == QEAF_PLYR_STATE_PLAYING ? "II" : ">",
                          16, QEAF_TEXT_WEIGHT_BOLD, QEAF_MD_ON_PRIMARY, QEAF_MD_PRIMARY);
}

/* ---------------------------------------------------------------- draw */

static void draw(void)
{
    (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, SCREEN_H, 0, QEAF_MD_BACKGROUND);
    (void)g.api->fill_rounded_rect(0, 0, SCREEN_W, APP_BAR_H, 0, QEAF_MD_PRIMARY);
    qeaf_md_text(g.api, 24, 12, "Libs Showcase", 32, QEAF_TEXT_WEIGHT_BOLD,
                 QEAF_MD_ON_PRIMARY, QEAF_MD_PRIMARY);
    draw_tabs();
    switch(g.tab) {
    case TAB_BUTTONS: draw_buttons_tab(); break;
    case TAB_RADIOS: draw_radios_tab(); break;
    case TAB_SHADOWS: draw_shadows_tab(); break;
    case TAB_MOTION: draw_motion_tab(); break;
    case TAB_DYNAMIC: draw_dynamic_tab(); break;
    default: break;
    }
    draw_floating_player();
    qeaf_md_text(g.api, 24, 1516, "Seven libraries in one app", 16,
                 QEAF_TEXT_WEIGHT_REGULAR, QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
}

/* --------------------------------------------------------------- input */

static void tab_press(int x, int y)
{
    switch(g.tab) {
    case TAB_BUTTONS:
        for(int i = 0; i < 4; i++) {
            if (qeaf_bx_button_hit(&g.buttons[i], x, y))
                qeaf_bx_button_down(&g.buttons[i], x, y);
        }
        if(qeaf_bx_button_hit(&g.buttons[4], x, y))
            qeaf_bx_button_down(&g.buttons[4], x, y);
        break;
    case TAB_RADIOS: {
        int row = (y - 150 + 12) / 88;
        int index = g.radio_page * 6 + row;
        if(y >= 138 && row >= 0 && row < 6 && index < QEAF_RADIO_COUNT) {
            g.radio_checked = index;
            g.radio_flash_ms = 0;
        }
        if(qeaf_bx_button_hit(&g.nav[0], x, y)) {
            qeaf_bx_button_down(&g.nav[0], x, y);
            if(g.radio_page > 0) g.radio_page--;
        }
        if(qeaf_bx_button_hit(&g.nav[1], x, y)) {
            qeaf_bx_button_down(&g.nav[1], x, y);
            if(g.radio_page < 5) g.radio_page++;
        }
        break;
    }
    case TAB_SHADOWS: {
        int col = (x - 48) / 324;
        int row = (y - 150) / 132;
        int index = row * 2 + col;
        if(col >= 0 && col < 2 && row >= 0 && row < 4 && index >= 0 && index < 8) {
            g.shadow_preset[index] = (uint8_t)((g.shadow_preset[index] + 8) % QEAF_SH_COUNT);
        }
        break;
    }
    case TAB_MOTION:
        if(qeaf_bx_button_hit(&g.nav[2], x, y)) {
            qeaf_bx_button_down(&g.nav[2], x, y);
            motion_next();
        }
        break;
    case TAB_DYNAMIC:
        dynamic_tap(x, y);
        break;
    default:
        break;
    }
}

static void tab_release(int x, int y)
{
    if(g.tab == TAB_BUTTONS) {
        for(int i = 0; i < 4; i++) {
            if(qeaf_bx_button_up(&g.buttons[i], x, y)) g.taps[i]++;
        }
        if(qeaf_bx_button_up(&g.buttons[4], x, y)) g.taps[4]++;
    } else if(g.tab == TAB_MOTION) {
        (void)qeaf_bx_button_up(&g.nav[2], x, y);
    } else if(g.tab == TAB_RADIOS) {
        (void)qeaf_bx_button_up(&g.nav[0], x, y);
        (void)qeaf_bx_button_up(&g.nav[1], x, y);
    }
}

static void floating_touch(int phase, int x, int y)
{
    qeaf_fv_touch_t touch;
    touch.phase = (uint8_t)phase;
    touch.point.x = x;
    touch.point.y = y;
    touch.pointers = 1;
    (void)qeaf_fv_touch(&g.floating, touch);
    {
        qeaf_fv_event_t event;
        while(qeaf_fv_next_event(&g.floating, &event)) {
            if(event.kind == QEAF_FV_EVENT_CLICK_VIEW) {
                g.api->log_utf8("showcase: floating click");
                if(g.player.state == QEAF_PLYR_STATE_PLAYING) {
                    qeaf_plyr_pause(&g.player);
                } else {
                    qeaf_plyr_play(&g.player);
                }
            }
        }
    }
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    int x, y;
    (void)handle;
    if(event == NULL || event->type != QEAF_INPUT_TOUCH) return;
    x = event->x;
    y = event->y;
    if(event->pressed) {
        if(g.floating_drag) {
            floating_touch(QEAF_FV_TOUCH_MOVE, x, y);
            return;
        }
        if(inside(floating_card(), x, y)) {
            g.floating_drag = 1;
            g.api->log_utf8("showcase: floating down");
            floating_touch(QEAF_FV_TOUCH_DOWN, x, y);
            return;
        }
        if(y >= 62 && y < 102) {
            int tab = (x - 8) / 144;
            if(tab >= 0 && tab < TAB_COUNT) g.tab = tab;
            draw();
            return;
        }
        tab_press(x, y);
    } else {
        if(g.floating_drag) {
            g.floating_drag = 0;
            floating_touch(QEAF_FV_TOUCH_UP, x, y);
            draw();
            return;
        }
        tab_release(x, y);
    }
    draw();
}

/* --------------------------------------------------------------- ticks */

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    int i;
    (void)handle;
    g.now_ms = (uint32_t)now_ms;
    if(dt_ms > 64) dt_ms = 64;

    for(i = 0; i < 5; i++) qeaf_bx_button_tick(&g.buttons[i], dt_ms);
    for(i = 0; i < 3; i++) qeaf_bx_button_tick(&g.nav[i], dt_ms);

    /* Auto water drop on the hero button. */
    g.hero_ms += dt_ms;
    if(g.hero_ms >= 1400) {
        g.hero_ms = 0;
        qeaf_bx_button_push(&g.buttons[4],
                             qeaf_bx_drop_make(QEAF_BX_RIPPLE,
                                               g.buttons[4].rect.x + 80 + (int32_t)(g.taps[4] % 3) * 200,
                                               g.buttons[4].rect.y + 48));
    }

    /* Motion preset animation, restarting on completion. */
    if(g.motion.state == QEAF_FL_STATE_ENDED) {
        motion_next();
    } else {
        qeaf_fl_advance(&g.motion, dt_ms);
        g.motion_ms += dt_ms;
    }

    /* Player clock (the media engine would normally report this). */
    if(g.player.state == QEAF_PLYR_STATE_PLAYING) {
        g.player_position_ms += dt_ms;
        if(g.player_position_ms >= g.player.duration_ms)
            g.player_position_ms = 0;
        g.player_event_ms += dt_ms;
        if(g.player_event_ms >= 500) {
            g.player_event_ms = 0;
            qeaf_plyr_update_position(&g.player, g.player_position_ms);
        }
    }
    draw();
    return 0;
}

/* ----------------------------------------------------------- lifecycle */

void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 7) return NULL;
    g.api = (const qeaf_app_api_v6 *)api;
    g.v7 = qeaf_api_v7(g.api);
    if(g.v7 == NULL) return NULL;
    g.started = 0;
    g.tab = TAB_BUTTONS;
    g.api->log_utf8("libs-showcase: create (ABI v7)");
    return &g;
}

int start(void *handle)
{
    int i;
    (void)handle;
    if(g.api == NULL || g.started) return 0;
    g.started = 1;

    /* Buttons tab */
    qeaf_bx_button_init(&g.buttons[0], 48, 160, 624, 88);
    qeaf_bx_button_init(&g.buttons[1], 48, 280, 624, 88);
    qeaf_bx_button_init(&g.buttons[2], 48, 400, 624, 88);
    qeaf_bx_button_init(&g.buttons[3], 48, 520, 624, 88);
    qeaf_bx_button_init(&g.buttons[4], 48, 700, 624, 120);
    for(i = 0; i < 5; i++) g.taps[i] = 0;
    g.hero_ms = 0;

    /* Radios tab */
    g.radio_page = 0;
    g.radio_checked = 0;
    qeaf_bx_button_init(&g.nav[0], 48, 760, 300, 72);
    qeaf_bx_button_init(&g.nav[1], 372, 760, 300, 72);

    /* Shadows tab */
    for(i = 0; i < 8; i++) g.shadow_preset[i] = SHADOW_SEED[i];

    /* Motion tab */
    g.motion_index = 0;
    g.motion_ms = 0;
    motion_next();
    qeaf_bx_button_init(&g.nav[2], 48, 660, 624, 88);

    /* Dynamic tab */
    g.dyn_ready = 0;
    g.dyn_renderer.user = (void *)g.api;
    g.dyn_renderer.rect = dyn_canvas_rect;
    g.dyn_renderer.text = canvas_text;
    g.dyn_renderer.text_width = canvas_text_width;
    append_text(g.dyn_log, 0, "ready");

    /* Floating player */
    qeaf_fv_init(&g.floating);
    qeaf_fv_setup(&g.floating, 1, 300, 1330);
    qeaf_fv_set_size(&g.floating, 380, 150);
    qeaf_fv_set_permission(&g.floating, 1);
    qeaf_fv_show(&g.floating);
    g.floating_drag = 0;

    qeaf_plyr_init(&g.player);
    (void)qeaf_plyr_initialize(&g.player, "Demo track.mp4", "", "", "", "audio",
                                QEAF_PLYR_ALL_CONTROLS);
    qeaf_plyr_ready(&g.player);
    qeaf_plyr_set_duration(&g.player, 180000);
    qeaf_plyr_play(&g.player);
    g.player_position_ms = 12000;
    g.player_event_ms = 0;

    g.api->log_utf8("libs-showcase: start");
    draw();
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    if(g.api != NULL) g.api->log_utf8("libs-showcase: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g.api != NULL) g.api->log_utf8("libs-showcase: resume");
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g.started = 0;
    if(g.api != NULL) g.api->log_utf8("libs-showcase: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g.api = NULL;
    g.v7 = NULL;
    g.started = 0;
}
