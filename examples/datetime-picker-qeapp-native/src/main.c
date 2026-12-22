/* Schedule - date and time picker sample (ABI v8, 720x1560 portrait).
 *
 * A meeting card opens qeaf_date_picker.h or qeaf_time_picker.h, keeps the
 * chosen values and shows the full start summary. The pencil inside each
 * dialog drives the system IME; on a headless host the same field accepts
 * hardware keys through the library's local edit API.
 */
#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf_date_picker.h"
#include "qeaf_time_picker.h"
#include "qeaf_fonts.h"
#include "qeaf_visual_feedback.h"

#define UI_FAMILY QEAF_FONTS_FAMILY_INTER
#define UI_FALLBACK QEAF_FONTS_FAMILY_ROBOTO

#define SCREEN_W 720
#define SCREEN_H 1560

#define CARD_Y 120
#define DATE_ROW_Y 190
#define TIME_ROW_Y 275
#define DURATION_ROW_Y 360
#define ROW_H 70
#define ROW_X 48
#define ROW_W 624

#define SUMMARY_Y 480
#define HINT_Y 690

#define DIALOG_X 24
#define DIALOG_Y 260
#define DIALOG_W 672
#define DIALOG_H 960

#define COL_BG 0xE71Du
#define COL_SURFACE 0xFFFFu
#define COL_INK 0x2104u
#define COL_MUTED 0x8410u
#define COL_ACCENT 0x8AD3u
#define COL_SOFT 0xFDDFu
#define COL_BACKDROP 0x1082u

static const qeaf_app_api_v6 *g_api;
static const qeaf_app_api_v8 *g_v8;
static uint32_t g_now;
static qeaf_vf_touch_t g_touch;

static qeaf_date_t g_date;
static qeaf_date_t g_today;
static int32_t g_hour;
static int32_t g_minute;
static int32_t g_dialog;   /* 0 none, 1 date, 2 time */
static qeaf_date_picker_t g_date_picker;
static qeaf_time_picker_t g_time_picker;

static char *put_str(char *p, const char *s)
{
    while(*s != '\0') *p++ = *s++;
    return p;
}

static char *put_int(char *p, int32_t v)
{
    char digits[12];
    int n = 0;
    uint32_t u = v < 0 ? (uint32_t)(-(v + 1)) + 1u : (uint32_t)v;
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

static void text_at(int x, int y, const char *s, uint32_t size, uint16_t fg,
                    uint16_t bg)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, QEAF_FONTS_REGULAR, (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static void text_at_bold(int x, int y, const char *s, uint32_t size,
                         uint16_t fg, uint16_t bg)
{
    if(g_api == NULL || s == NULL) return;
    qeaf_fonts_style_t style = qeaf_fonts_style(
        UI_FAMILY, QEAF_FONTS_SEMIBOLD, (int32_t)size, fg, bg);
    style.fallback = UI_FALLBACK;
    (void)qeaf_fonts_draw_text(g_api, x, y, &style, s);
}

static int inside(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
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

static void touch_press(int x, int y, int w, int h, int radius, uint16_t base)
{
    qeaf_vf_touch_begin(&g_touch, x, y, w, h, radius, base, g_now);
}

/* "Mon, Aug 17 2026" */
static void format_date(char *out, qeaf_date_t date)
{
    char short_text[24];
    qeaf_date_format_short(short_text, sizeof(short_text), date);
    char *p = put_str(out, short_text);
    *p++ = ' ';
    p = put_int(p, date.year);
    *p = '\0';
}

/* "07:00 AM" */
static void format_time(char *out, int32_t hour, int32_t minute)
{
    char *p = put_int(out, qeaf_time_hour12(hour));
    *p++ = ':';
    *p++ = (char)('0' + (minute / 10) % 10);
    *p++ = (char)('0' + minute % 10);
    *p++ = ' ';
    p = put_str(p, qeaf_time_is_pm(hour) ? "PM" : "AM");
    *p = '\0';
}

static void draw_row(int y, const char *label, const char *value)
{
    rect(ROW_X, y, ROW_W, ROW_H, 18, COL_SURFACE);
    text_at(ROW_X + 24, y + 10, label, 12, COL_MUTED, COL_SURFACE);
    text_at(ROW_X + 24, y + 32, value, 20, COL_INK, COL_SURFACE);
    text_at(ROW_X + ROW_W - 36, y + 22, ">", 20, COL_MUTED, COL_SURFACE);
}

static void draw_main(void)
{
    char text[64];
    char date_text[32];
    char time_text[16];
    char *p;

    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BG);
    text_at_bold(24, 12, "Schedule", 30, COL_INK, COL_BG);
    text_at(24, 56, "Date and time pickers from the QEAF framework", 13,
            COL_MUTED, COL_BG);

    rect(24, CARD_Y, 672, 330, 24, COL_SURFACE);
    text_at_bold(48, CARD_Y + 16, "Team sync", 24, COL_INK, COL_SURFACE);
    text_at(48, CARD_Y + 50, "Weekly planning", 13, COL_MUTED, COL_SURFACE);
    format_date(date_text, g_date);
    format_time(time_text, g_hour, g_minute);
    draw_row(DATE_ROW_Y, "Date", date_text);
    draw_row(TIME_ROW_Y, "Time", time_text);
    rect(ROW_X, DURATION_ROW_Y, ROW_W, 60, 18, COL_SURFACE);
    text_at(ROW_X + 24, DURATION_ROW_Y + 8, "Duration", 12, COL_MUTED,
            COL_SURFACE);
    text_at(ROW_X + 24, DURATION_ROW_Y + 26, "30 min", 18, COL_INK,
            COL_SURFACE);

    rect(24, SUMMARY_Y, 672, 180, 24, COL_SURFACE);
    text_at(48, SUMMARY_Y + 14, "Starts", 12, COL_MUTED, COL_SURFACE);
    p = put_str(text, date_text);
    p = put_str(p, " at ");
    p = put_str(p, time_text);
    *p = '\0';
    text_at_bold(48, SUMMARY_Y + 38, text, 18, COL_INK, COL_SURFACE);
    text_at(48, SUMMARY_Y + 76, "Reminder 5 minutes before", 13, COL_MUTED,
            COL_SURFACE);
    text_at(48, SUMMARY_Y + 102, "Repeats weekly on Monday", 13, COL_MUTED,
            COL_SURFACE);
    text_at(48, SUMMARY_Y + 128, "Calendar: QEAF Lab", 13, COL_MUTED,
            COL_SURFACE);

    rect(24, HINT_Y, 672, 150, 24, COL_SURFACE);
    text_at_bold(48, HINT_Y + 14, "Try it", 18, COL_INK, COL_SURFACE);
    text_at(48, HINT_Y + 44,
            "Tap Date or Time to open the Material picker.", 13, COL_MUTED,
            COL_SURFACE);
    text_at(48, HINT_Y + 72,
            "The pencil opens the OS keyboard; hardware keys", 13, COL_MUTED,
            COL_SURFACE);
    text_at(48, HINT_Y + 96,
            "also edit the field on a headless host.", 13, COL_MUTED,
            COL_SURFACE);

    p = put_str(text, "Today ");
    p = put_str(p, qeaf_date_format_month(date_text, sizeof(date_text), g_today));
    *p = '\0';
    text_at(24, 1480, text, 13, COL_MUTED, COL_BG);
}

/* ---- dialogs ----------------------------------------------------------- */
static void draw_dialog(void)
{
    if(g_dialog == 0) return;
    rect(0, 0, SCREEN_W, SCREEN_H, 0, COL_BACKDROP);
    if(g_dialog == 1) qeaf_cal_draw(g_api, &g_date_picker);
    else qeaf_tp_draw(g_api, &g_time_picker);
}

static void draw(void)
{
    draw_main();
    draw_dialog();
    qeaf_vf_touch_paint(g_api, &g_touch);
}

/* ---- input ------------------------------------------------------------- */
static int32_t key_char(uint32_t code)
{
    if(code >= 2u && code <= 11u)
        return code == 11u ? '0' : (int32_t)('1' + (int32_t)code - 2);
    switch(code) {
    case 12: return '-';
    case 52: return '.';
    case 53: return '/';
    case 57: return ' ';
    case 30: return 'A';
    case 25: return 'P';
    case 50: return 'M';
    default: return 0;
    }
}

/* Hardware keys feed the same edit buffer as the OS IME. */
static void dialog_key(uint32_t code)
{
    int32_t key;
    if(code == 14u) key = 8;
    else if(code == 28u) key = 13;
    else if(code == 1u) key = 27;
    else key = key_char(code);
    if(key == 0) return;

    if(g_dialog == 1) {
        if(!g_date_picker.editing && key != 27) qeaf_cal_edit_start(&g_date_picker);
        int result = qeaf_cal_edit_key(&g_date_picker, key);
        if(result == 1) {
            g_date = g_date_picker.selected;
            g_dialog = 0;
            log_text("schedule: date");
        } else if(result == -1) {
            g_dialog = 0;
        } else if(result == -2) {
            log_text("schedule: date invalid");
        }
    } else if(g_dialog == 2) {
        if(!g_time_picker.editing && key != 27) qeaf_tp_edit_start(&g_time_picker);
        int result = qeaf_tp_edit_key(&g_time_picker, key);
        if(result == 1) {
            g_hour = g_time_picker.hour;
            g_minute = g_time_picker.minute;
            g_dialog = 0;
            log_text("schedule: time");
        } else if(result == -1) {
            g_dialog = 0;
        } else if(result == -2) {
            log_text("schedule: time invalid");
        }
    }
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL) return;
    uint32_t now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : g_now;
    g_now = now;

    if(event->type == QEAF_INPUT_KEY) {
        if(event->pressed) dialog_key(event->code);
        return;
    }
    if(event->type != QEAF_INPUT_TOUCH) return;
    int x = event->x;
    int y = event->y;

    if(g_dialog == 1) {
        int32_t action = qeaf_cal_touch_api(g_api, &g_date_picker, x, y,
                                            event->pressed ? 1 : 0);
        if(!event->pressed) {
            if(action == QEAF_DPICK_OK) {
                g_date = g_date_picker.selected;
                g_dialog = 0;
                log_text("schedule: date");
            } else if(action == QEAF_DPICK_CANCEL) {
                g_dialog = 0;
            } else if(action == QEAF_DPICK_EDIT) {
                log_text("schedule: edit");
            }
            if(g_touch.active) qeaf_vf_touch_end(&g_touch, now);
        }
        draw();
        return;
    }
    if(g_dialog == 2) {
        int32_t action = qeaf_tp_touch_api(g_api, &g_time_picker, x, y,
                                           event->pressed ? 1 : 0);
        if(!event->pressed) {
            if(action == QEAF_TP_OK) {
                g_hour = g_time_picker.hour;
                g_minute = g_time_picker.minute;
                g_dialog = 0;
                log_text("schedule: time");
            } else if(action == QEAF_TP_CANCEL) {
                g_dialog = 0;
            } else if(action == QEAF_TP_EDIT) {
                log_text("schedule: edit");
            }
            if(g_touch.active) qeaf_vf_touch_end(&g_touch, now);
        }
        draw();
        return;
    }

    if(!event->pressed) {
        if(g_touch.active) {
            qeaf_vf_touch_end(&g_touch, now);
            draw();
        }
        return;
    }
    if(inside(x, y, ROW_X, DATE_ROW_Y, ROW_W, ROW_H)) {
        g_dialog = 1;
        qeaf_cal_open(&g_date_picker, g_date, g_today);
        touch_press(ROW_X, DATE_ROW_Y, ROW_W, ROW_H, 18, COL_SURFACE);
        log_text("schedule: date open");
        draw();
        return;
    }
    if(inside(x, y, ROW_X, TIME_ROW_Y, ROW_W, ROW_H)) {
        g_dialog = 2;
        qeaf_tp_set_time(&g_time_picker, g_hour, g_minute);
        g_time_picker.editing = 0;
        g_time_picker.keyboard = QEAF_TP_DIAL;
        touch_press(ROW_X, TIME_ROW_Y, ROW_W, ROW_H, 18, COL_SURFACE);
        log_text("schedule: time open");
        draw();
        return;
    }
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    (void)handle;
    (void)dt_ms;
    g_now = (uint32_t)now_ms;
    qeaf_vf_touch_update(&g_touch, g_now);
    int dirty = qeaf_vf_touch_animating(&g_touch);
    if(g_dialog == 1 && g_date_picker.editing) {
        if(qeaf_cal_edit_poll(g_api, &g_date_picker) != 0) dirty = 1;
    }
    if(g_dialog == 2 && g_time_picker.editing) {
        if(qeaf_tp_edit_poll(g_api, &g_time_picker) != 0) dirty = 1;
    }
    if(dirty) draw();
    return 0;
}

/* ---- lifecycle --------------------------------------------------------- */
void *create(const qeaf_app_api_v2 *api)
{
    if(api == NULL || api->abi_version < 8) return NULL;
    g_api = (const qeaf_app_api_v6 *)api;
    g_v8 = qeaf_api_v8(g_api);
    if(g_v8 == NULL) return NULL;
    return (void *)&g_date;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    g_now = g_v8 != NULL ? (uint32_t)g_v8->now_ms() : 0;
    g_today = qeaf_date_make(2026, 12, 21);
    g_date = qeaf_date_make(2026, 8, 17);
    g_hour = 7;
    g_minute = 0;
    g_dialog = 0;
    qeaf_cal_init(&g_date_picker, DIALOG_X, DIALOG_Y, DIALOG_W, DIALOG_H, g_date,
                  g_today, qeaf_cal_theme_soft());
    qeaf_tp_init(&g_time_picker, DIALOG_X, DIALOG_Y, DIALOG_W, DIALOG_H, g_hour,
                 g_minute, qeaf_tp_theme_soft());
    log_text("schedule: start (ABI v8)");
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
    log_text("schedule: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_api = NULL;
    g_v8 = NULL;
}
