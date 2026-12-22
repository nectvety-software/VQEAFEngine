/* Host probe for qeaf_time_picker.h: time maths, layout, hit-testing, touch
 * actions and painting against a mock ABI table. ALL PASS only if CHECKs
 * held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_time_picker.h"

static int g_failures;

static char g_ime_text[24];

static int QEAF_APP_CALL mock_ime_request(qeaf_ime_kind_t kind,
                                         const char *initial)
{
    (void)kind;
    (void)initial;
    return 7;
}

static int QEAF_APP_CALL mock_ime_poll(char *out, size_t cap)
{
    size_t i = 0;
    if(g_ime_text[0] == '\0') return 0;
    while(g_ime_text[i] != '\0' && i + 1 < cap) {
        out[i] = g_ime_text[i];
        i++;
    }
    out[i] = '\0';
    g_ime_text[0] = '\0';
    return 1;
}

static void QEAF_APP_CALL mock_ime_cancel(void)
{
    g_ime_text[0] = '\0';
}

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static int g_fills;
static int g_blits;

static int QEAF_APP_CALL mock_fill(int x, int y, int w, int h, int radius,
                                  uint16_t color)
{
    (void)x; (void)y; (void)w; (void)h; (void)radius; (void)color;
    g_fills++;
    return 0;
}

static int QEAF_APP_CALL mock_blit(int x, int y, int w, int h, int stride,
                                  const uint16_t *pixels)
{
    (void)x; (void)y; (void)w; (void)h; (void)stride; (void)pixels;
    g_blits++;
    return 0;
}

int main(void)
{
    int32_t hour = 25, minute = 70;
    qeaf_time_normalize(&hour, &minute);
    printf("time 25:70=%d:%d", (int)hour, (int)minute);
    hour = -1;
    minute = 0;
    qeaf_time_normalize(&hour, &minute);
    printf(" -1:0=%d:%d\n", (int)hour, (int)minute);
    CHECK(hour == 23 && minute == 0);

    printf("hour12 0=%d 7=%d 12=%d 23=%d\n", (int)qeaf_time_hour12(0),
           (int)qeaf_time_hour12(7), (int)qeaf_time_hour12(12),
           (int)qeaf_time_hour12(23));
    CHECK(qeaf_time_hour12(0) == 12);
    CHECK(qeaf_time_hour12(12) == 12);
    CHECK(qeaf_time_hour12(23) == 11);

    int32_t ux, uy;
    qeaf_tp_unit(0, &ux, &uy);
    printf("unit 0=%d,%d", (int)ux, (int)uy);
    CHECK(ux == 0 && uy == -100);
    qeaf_tp_unit(15, &ux, &uy);
    printf(" 15=%d,%d", (int)ux, (int)uy);
    CHECK(ux == 100 && uy == 0);
    qeaf_tp_unit(30, &ux, &uy);
    printf(" 30=%d,%d", (int)ux, (int)uy);
    CHECK(ux == 0 && uy == 100);
    qeaf_tp_unit(45, &ux, &uy);
    printf(" 45=%d,%d\n", (int)ux, (int)uy);

    qeaf_time_picker_t picker;
    qeaf_tp_init(&picker, 24, 40, 672, 960, 7, 0, qeaf_tp_theme_soft());
    qeaf_tp_layout_t l = qeaf_tp_layout(&picker);
    printf("layout pad=%d field=%dx%d hour=%d ampm=%d/%d dial=%d,%d r=%d nr=%d footer=%d wheel=%d/%d/%d\n",
           (int)l.pad, (int)l.field_h, (int)l.field_h, (int)l.hour_w,
           (int)l.ampm_x, (int)l.ampm_w, (int)l.dial_cx, (int)l.dial_cy,
           (int)l.dial_r, (int)l.number_r, (int)l.footer_y, (int)l.wheel_y,
           (int)l.wheel_h, (int)l.wheel_row_h);
    CHECK(l.pad == 30);
    CHECK(l.hour_w == 210);
    CHECK(l.ampm_x == 542);
    CHECK(l.ampm_w == 124);
    CHECK(l.dial_cx == 360);
    CHECK(l.dial_cy == 577);
    CHECK(l.dial_r == 168);
    CHECK(l.number_r == 137);
    CHECK(l.footer_y == 943);
    CHECK(l.wheel_y == 297);
    CHECK(l.wheel_row_h == 96);

    int32_t dial_x = l.dial_cx + QEAF_TP_RING_X[7] * l.number_r / 100;
    int32_t dial_y = l.dial_cy + QEAF_TP_RING_Y[7] * l.number_r / 100;
    qeaf_tp_hit_t hit = qeaf_tp_hit_test(&picker, dial_x, dial_y);
    printf("hit hour=%d minute=%d am=%d pm=%d keyboard=%d dial7=%d/%d\n",
           (int)qeaf_tp_hit_test(&picker, 100, 150).region,
           (int)qeaf_tp_hit_test(&picker, 400, 150).region,
           (int)qeaf_tp_hit_test(&picker, 600, 150).region,
           (int)qeaf_tp_hit_test(&picker, 600, 197).region,
           (int)qeaf_tp_hit_test(&picker, 60, 950).region,
           (int)hit.region, (int)hit.value);
    CHECK(qeaf_tp_hit_test(&picker, 100, 150).region == QEAF_TP_HOUR_BOX);
    CHECK(qeaf_tp_hit_test(&picker, 400, 150).region == QEAF_TP_MINUTE_BOX);
    CHECK(qeaf_tp_hit_test(&picker, 600, 150).region == QEAF_TP_AM);
    CHECK(qeaf_tp_hit_test(&picker, 600, 197).region == QEAF_TP_PM);
    CHECK(qeaf_tp_hit_test(&picker, 60, 950).region == QEAF_TP_KEYBOARD);
    CHECK(hit.region == QEAF_TP_DIAL_NUMBER && hit.value == 7);

    (void)qeaf_tp_touch(&picker, 400, 150, 1);
    printf("touch minute mode=%d\n", (int)qeaf_tp_touch(&picker, 400, 150, 0));
    CHECK(picker.mode == QEAF_TP_MINUTE);

    (void)qeaf_tp_touch(&picker, 528, 577, 1);
    printf("touch dial minute=%d\n", (int)qeaf_tp_touch(&picker, 528, 577, 0));
    CHECK(picker.minute == 15);

    (void)qeaf_tp_touch(&picker, 600, 197, 1);
    (void)qeaf_tp_touch(&picker, 600, 197, 0);
    printf("touch pm hour=%d", (int)picker.hour);
    (void)qeaf_tp_touch(&picker, 600, 150, 1);
    (void)qeaf_tp_touch(&picker, 600, 150, 0);
    printf(" am hour=%d\n", (int)picker.hour);
    CHECK(picker.hour == 7);

    (void)qeaf_tp_touch(&picker, 60, 950, 1);
    printf("keyboard=%d wheel=%d\n",
           (int)qeaf_tp_touch(&picker, 60, 950, 0), (int)picker.keyboard);
    CHECK(picker.keyboard == QEAF_TP_WHEEL);

    qeaf_tp_hit_t wheel = qeaf_tp_hit_test(&picker, 100, l.wheel_y + l.wheel_row_h);
    printf("wheel-hour region=%d row=%d", (int)wheel.region, (int)wheel.value);
    (void)qeaf_tp_touch(&picker, 100, l.wheel_y + l.wheel_row_h, 1);
    qeaf_tp_touch_move(&picker, 100, l.wheel_y + 2 * l.wheel_row_h);
    (void)qeaf_tp_touch(&picker, 100, l.wheel_y + 2 * l.wheel_row_h, 0);
    printf(" drag hour=%d\n", (int)picker.hour);
    CHECK(picker.hour == 6);

    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.fill_rounded_rect = mock_fill;
    api.blit_pixels = mock_blit;
    picker.keyboard = QEAF_TP_DIAL;
    g_fills = g_blits = 0;
    qeaf_tp_draw(&api, &picker);
    printf("draw fills=%d blits=%d\n", g_fills, g_blits);
    CHECK(g_fills > 20 && g_fills < 500);
    CHECK(g_blits > 100 && g_blits < 5000);

    picker.keyboard = QEAF_TP_WHEEL;
    g_fills = g_blits = 0;
    qeaf_tp_draw(&api, &picker);
    printf("draw-wheel fills=%d blits=%d\n", g_fills, g_blits);
    CHECK(g_fills > 8 && g_fills < 500);

    qeaf_tp_theme_t light = qeaf_tp_theme_light();
    printf("themes soft=%04X light=%04X\n", picker.theme.accent, light.accent);
    CHECK(picker.theme.accent != light.accent);
    qeaf_tp_draw(NULL, &picker);
    qeaf_tp_draw(&api, NULL);

    int32_t ph = 0, pm = 0;
    int p1 = qeaf_tp_parse("07:30", &ph, &pm);
    printf("parse 07:30=%d:%d\n", (int)ph, (int)pm);
    int p2 = qeaf_tp_parse("7:30 PM", &ph, &pm);
    printf("parse 7:30PM=%d:%d\n", (int)ph, (int)pm);
    int p3 = qeaf_tp_parse("0730", &ph, &pm);
    printf("parse 0730=%d:%d\n", (int)ph, (int)pm);
    int pbad = qeaf_tp_parse("99:99", &ph, &pm);
    printf("parse bad=%d\n", pbad);
    CHECK(p1 == 1 && p2 == 1 && p3 == 1);
    CHECK(pbad == 0);

    qeaf_app_api_v8 api8;
    memset(&api8, 0, sizeof(api8));
    api8.size = (uint32_t)sizeof(api8);
    api8.abi_version = 8;
    api8.ime_request = mock_ime_request;
    api8.ime_poll = mock_ime_poll;
    api8.ime_cancel = mock_ime_cancel;
    const qeaf_app_api_v6 *api_v8 = (const qeaf_app_api_v6 *)&api8;

    qeaf_time_picker_t edit;
    qeaf_tp_init(&edit, 24, 40, 672, 960, 7, 0, qeaf_tp_theme_soft());
    int request = qeaf_tp_edit_begin(api_v8, &edit);
    printf("ime begin=%d editing=%d text=%s\n", request, (int)edit.editing,
           edit.edit_text);
    CHECK(request == 7);
    CHECK(edit.editing == 1);
    CHECK(strcmp(edit.edit_text, "07:00") == 0);
    strcpy(g_ime_text, "18:45");
    int done = qeaf_tp_edit_poll(api_v8, &edit);
    printf("ime poll=%d hour=%d minute=%d editing=%d\n", done, (int)edit.hour,
           (int)edit.minute, (int)edit.editing);
    CHECK(done == 1);
    CHECK(edit.hour == 18 && edit.minute == 45);
    CHECK(edit.editing == 0);

    int32_t pencil_x = 24 + 672 - 30 - 16;
    int32_t pencil_y = l.header_y + 10;
    qeaf_tp_hit_t pencil = qeaf_tp_hit_test(&edit, pencil_x, pencil_y);
    printf("pencil region=%d\n", (int)pencil.region);
    CHECK(pencil.region == QEAF_TP_EDIT);
    (void)qeaf_tp_touch(&edit, pencil_x, pencil_y, 1);
    int32_t pencil_action = qeaf_tp_touch_api(api_v8, &edit, pencil_x, pencil_y, 0);
    printf("pencil action=%d editing=%d\n", (int)pencil_action,
           (int)edit.editing);
    CHECK(pencil_action == QEAF_TP_EDIT);
    CHECK(edit.editing == 1);
    qeaf_tp_edit_cancel(api_v8, &edit);

    edit.editing = 1;
    g_fills = g_blits = 0;
    qeaf_tp_draw(&api, &edit);
    printf("draw-editing fills=%d blits=%d\n", g_fills, g_blits);
    CHECK(g_fills > 5);

    qeaf_time_picker_t local;
    qeaf_tp_init(&local, 24, 40, 672, 960, 7, 0, qeaf_tp_theme_soft());
    qeaf_tp_edit_start(&local);
    qeaf_tp_edit_set_text(&local, "");
    const char *typing = "18:45";
    for(int i = 0; typing[i] != '\0'; i++)
        (void)qeaf_tp_edit_key(&local, typing[i]);
    int local_commit = qeaf_tp_edit_key(&local, 13);
    printf("local time text=%s commit=%d time=%d:%d\n", local.edit_text,
           local_commit, (int)local.hour, (int)local.minute);
    CHECK(local_commit == 1);
    CHECK(local.hour == 18 && local.minute == 45);

    qeaf_tp_init(&local, 24, 40, 672, 960, 7, 0, qeaf_tp_theme_soft());
    qeaf_tp_edit_start(&local);
    qeaf_tp_edit_set_text(&local, "99:99");
    int local_invalid = qeaf_tp_edit_key(&local, 13);
    printf("local invalid=%d\n", local_invalid);
    CHECK(local_invalid == -2);

    qeaf_tp_init(&local, 24, 40, 672, 960, 7, 0, qeaf_tp_theme_soft());
    qeaf_tp_edit_start(&local);
    (void)qeaf_tp_edit_key(&local, 8);
    int local_cancel = qeaf_tp_edit_key(&local, 27);
    printf("local cancel=%d editing=%d\n", local_cancel, (int)local.editing);
    CHECK(local_cancel == -1);
    CHECK(local.editing == 0);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
