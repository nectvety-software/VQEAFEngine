/* Host probe for qeaf_date_picker.h: date maths, layout, hit-testing, touch
 * actions and the painter against a mock ABI table. ALL PASS only if CHECKs
 * held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_date_picker.h"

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
    printf("date leap=%d/%d/%d/%d\n", qeaf_date_leap(2024),
           qeaf_date_leap(2025), qeaf_date_leap(2000), qeaf_date_leap(1900));
    CHECK(qeaf_date_leap(2024) == 1);
    CHECK(qeaf_date_leap(2025) == 0);
    CHECK(qeaf_date_leap(2000) == 1);
    CHECK(qeaf_date_leap(1900) == 0);
    printf("days feb=%d/%d\n", qeaf_date_days_in_month(2024, 2),
           qeaf_date_days_in_month(2025, 2));
    CHECK(qeaf_date_days_in_month(2024, 2) == 29);
    CHECK(qeaf_date_days_in_month(2025, 2) == 28);
    printf("weekday 2026-08-17=%d 2025-08-01=%d 2000-01-01=%d\n",
           qeaf_date_weekday(2026, 8, 17), qeaf_date_weekday(2025, 8, 1),
           qeaf_date_weekday(2000, 1, 1));
    CHECK(qeaf_date_weekday(2026, 8, 17) == 1);
    CHECK(qeaf_date_weekday(2025, 8, 1) == 5);
    CHECK(qeaf_date_weekday(2000, 1, 1) == 6);

    qeaf_date_t date = qeaf_date_make(2025, 1, 31);
    qeaf_date_add_months(&date, 1);
    int32_t a = date.month * 100 + date.day;
    qeaf_date_add_months(&date, 1);
    int32_t b = date.month * 100 + date.day;
    qeaf_date_add_months(&date, -2);
    int32_t c = date.month * 100 + date.day;
    printf("add 2025-01-31 +1=%d +1=%d -2=%d\n", (int)a, (int)b, (int)c);
    CHECK(a == 228);
    CHECK(b == 328);
    CHECK(c == 128);

    char short_text[32];
    char month_text[32];
    qeaf_date_format_short(short_text, sizeof(short_text),
                           qeaf_date_make(2026, 8, 17));
    qeaf_date_format_month(month_text, sizeof(month_text),
                           qeaf_date_make(2026, 8, 17));
    printf("short %s month %s\n", short_text, month_text);
    CHECK(strcmp(month_text, "August 2026") == 0);
    CHECK(strcmp(short_text, "Mon, Aug 17") == 0);

    qeaf_date_picker_t picker;
    qeaf_cal_init(&picker, 24, 116, 672, 960, qeaf_date_make(2025, 8, 17),
                 qeaf_date_make(2026, 12, 20), qeaf_cal_theme_soft());
    picker.focused = qeaf_date_make(2025, 8, 5);
    int32_t offset = qeaf_date_weekday(2025, 8, 1);
    printf("grid offset=%d first=%d last=%d at35\n", (int)offset,
           (int)qeaf_cal_day_at(&picker, offset),
           (int)qeaf_cal_day_at(&picker, offset + 30));
    CHECK(offset == 5);
    CHECK(qeaf_cal_day_at(&picker, 5) == 1);
    CHECK(qeaf_cal_day_at(&picker, 4) == 0);
    CHECK(qeaf_cal_day_at(&picker, 35) == 31);

    qeaf_cal_layout_t layout = qeaf_cal_layout(&picker);
    printf("layout pad=%d cell=%dx%d title=%d\n", (int)layout.pad,
           (int)layout.cell_w, (int)layout.cell_h, (int)layout.title_size);
    CHECK(layout.pad == 30);
    CHECK(layout.cell_w == 87);
    CHECK(layout.cell_h == 72);
    CHECK(layout.title_size == 50);

    int32_t cx, cy;
    qeaf_cal_cell(&picker, 21, &cx, &cy);
    printf("cell21 %d,%d\n", (int)cx, (int)cy);
    CHECK(cx == 97 && cy == 684);

    qeaf_cal_hit_t hit = qeaf_cal_hit_test(&picker, cx, cy);
    printf("hit day=%d prev=%d next=%d drop=%d edit=%d\n", (int)hit.day,
           (int)qeaf_cal_hit_test(&picker, 575, 330).region,
           (int)qeaf_cal_hit_test(&picker, 625, 330).region,
           (int)qeaf_cal_hit_test(&picker, 60, 330).region,
           (int)qeaf_cal_hit_test(&picker, 640, 230).region);
    CHECK(hit.region == QEAF_DPICK_DAY && hit.day == 17);
    CHECK(qeaf_cal_hit_test(&picker, 575, 330).region == QEAF_DPICK_PREV);
    CHECK(qeaf_cal_hit_test(&picker, 625, 330).region == QEAF_DPICK_NEXT);
    CHECK(qeaf_cal_hit_test(&picker, 60, 330).region == QEAF_DPICK_DROPDOWN);
    CHECK(qeaf_cal_hit_test(&picker, 640, 230).region == QEAF_DPICK_EDIT);

    (void)qeaf_cal_touch(&picker, cx, cy, 1);
    printf("touch day=%d selected=%d-%d-%d\n",
           (int)qeaf_cal_touch(&picker, cx, cy, 0), (int)picker.selected.year,
           (int)picker.selected.month, (int)picker.selected.day);
    CHECK(picker.selected.year == 2025 && picker.selected.month == 8 &&
          picker.selected.day == 17);

    (void)qeaf_cal_touch(&picker, 575, 330, 1);
    printf("touch prev=%d shown=%d-%d-%d\n",
           (int)qeaf_cal_touch(&picker, 575, 330, 0), (int)picker.shown.year,
           (int)picker.shown.month, (int)picker.shown.day);
    CHECK(picker.shown.month == 7);

    (void)qeaf_cal_touch(&picker, 60, 330, 1);
    printf("dropdown=%d expanded=%d\n",
           (int)qeaf_cal_touch(&picker, 60, 330, 0), (int)picker.expanded);
    CHECK(picker.expanded == 1);
    int32_t mx = 24 + 30 + 2 * 204 + 100;
    int32_t my = 363 + 22;
    (void)qeaf_cal_touch(&picker, mx, my, 1);
    printf("month=%d shown=%d expanded=%d\n",
           (int)qeaf_cal_touch(&picker, mx, my, 0), (int)picker.shown.month,
           (int)picker.expanded);
    CHECK(picker.shown.month == 3);
    CHECK(picker.expanded == 0);

    int32_t ok_w = qeaf_cal_text_w("OK", 22);
    int32_t cancel_w = qeaf_cal_text_w("Cancel", 22);
    int32_t ok_x = 24 + 672 - 30 - ok_w;
    int32_t cancel_x = ok_x - 44 - cancel_w;
    int32_t foot_y = layout.footer_y + 14;
    (void)qeaf_cal_touch(&picker, cancel_x + 5, foot_y, 1);
    int32_t cancel_action = qeaf_cal_touch(&picker, cancel_x + 5, foot_y, 0);
    (void)qeaf_cal_touch(&picker, ok_x + 5, foot_y, 1);
    int32_t ok_action = qeaf_cal_touch(&picker, ok_x + 5, foot_y, 0);
    printf("cancel=%d ok=%d\n", (int)cancel_action, (int)ok_action);
    CHECK(cancel_action == QEAF_DPICK_CANCEL);
    CHECK(ok_action == QEAF_DPICK_OK);

    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.fill_rounded_rect = mock_fill;
    api.blit_pixels = mock_blit;
    g_fills = g_blits = 0;
    qeaf_cal_draw(&api, &picker);
    printf("draw fills=%d blits=%d\n", g_fills, g_blits);
    CHECK(g_fills > 10 && g_fills < 500);
    CHECK(g_blits > 50 && g_blits < 5000);

    picker.expanded = 1;
    g_fills = g_blits = 0;
    qeaf_cal_draw(&api, &picker);
    printf("draw-menu fills=%d blits=%d\n", g_fills, g_blits);
    CHECK(g_fills < 600);

    qeaf_cal_theme_t light = qeaf_cal_theme_light();
    printf("themes soft=%04X light=%04X\n", picker.theme.accent, light.accent);
    CHECK(picker.theme.accent != light.accent);
    qeaf_cal_draw(NULL, &picker);
    qeaf_cal_draw(&api, NULL);

    qeaf_date_t parsed;
    int ok1 = qeaf_date_parse("2026-08-17", &parsed);
    int ok2 = qeaf_date_parse("17/08/2026", &parsed);
    int ok3 = qeaf_date_parse("20260817", &parsed);
    int bad = qeaf_date_parse("2026-02-30", &parsed);
    char iso[16];
    qeaf_date_format_iso(iso, sizeof(iso), qeaf_date_make(2026, 8, 17));
    printf("parse %d/%d/%d bad=%d iso=%s\n", ok1, ok2, ok3, bad, iso);
    CHECK(ok1 == 1 && ok2 == 1 && ok3 == 1);
    CHECK(bad == 0);
    CHECK(strcmp(iso, "2026-08-17") == 0);

    qeaf_app_api_v8 api8;
    memset(&api8, 0, sizeof(api8));
    api8.size = (uint32_t)sizeof(api8);
    api8.abi_version = 8;
    api8.ime_request = mock_ime_request;
    api8.ime_poll = mock_ime_poll;
    api8.ime_cancel = mock_ime_cancel;
    const qeaf_app_api_v6 *api_v8 = (const qeaf_app_api_v6 *)&api8;

    qeaf_date_picker_t edit;
    qeaf_cal_init(&edit, 24, 40, 672, 960, qeaf_date_make(2025, 8, 17),
                  qeaf_date_make(2026, 12, 20), qeaf_cal_theme_soft());
    int request = qeaf_cal_edit_begin(api_v8, &edit);
    printf("ime begin=%d editing=%d text=%s\n", request, (int)edit.editing,
           edit.edit_text);
    CHECK(request == 7);
    CHECK(edit.editing == 1);
    CHECK(strcmp(edit.edit_text, "2025-08-17") == 0);
    int waiting = qeaf_cal_edit_poll(api_v8, &edit);
    strcpy(g_ime_text, "2026-01-05");
    int done = qeaf_cal_edit_poll(api_v8, &edit);
    printf("ime poll=%d/%d selected=%d-%d-%d editing=%d\n", waiting, done,
           (int)edit.selected.year, (int)edit.selected.month,
           (int)edit.selected.day, (int)edit.editing);
    CHECK(waiting == 0);
    CHECK(done == 1);
    CHECK(edit.selected.year == 2026 && edit.selected.month == 1 &&
          edit.selected.day == 5);
    CHECK(edit.editing == 0);

    (void)qeaf_cal_edit_begin(api_v8, &edit);
    qeaf_cal_edit_cancel(api_v8, &edit);
    CHECK(edit.editing == 0);

    qeaf_cal_layout_t edit_layout = qeaf_cal_layout(&edit);
    int32_t pencil_y = edit_layout.title_y + 10;
    (void)qeaf_cal_touch(&edit, 640, pencil_y, 1);
    int32_t edit_action = qeaf_cal_touch_api(api_v8, &edit, 640, pencil_y, 0);
    printf("ime pencil action=%d editing=%d\n", (int)edit_action,
           (int)edit.editing);
    CHECK(edit_action == QEAF_DPICK_EDIT);
    CHECK(edit.editing == 1);
    qeaf_cal_edit_cancel(api_v8, &edit);

    qeaf_date_picker_t local;
    qeaf_cal_init(&local, 24, 40, 672, 960, qeaf_date_make(2025, 8, 17),
                  qeaf_date_make(2026, 12, 20), qeaf_cal_theme_soft());
    qeaf_cal_edit_start(&local);
    qeaf_cal_edit_set_text(&local, "");
    const char *typing = "2026-03-09";
    for(int i = 0; typing[i] != '\0'; i++)
        (void)qeaf_cal_edit_key(&local, typing[i]);
    int local_commit = qeaf_cal_edit_key(&local, 13);
    printf("local date text=%s commit=%d selected=%d-%d-%d\n", local.edit_text,
           local_commit, (int)local.selected.year, (int)local.selected.month,
           (int)local.selected.day);
    CHECK(local_commit == 1);
    CHECK(local.selected.year == 2026 && local.selected.month == 3 &&
          local.selected.day == 9);

    qeaf_cal_init(&local, 24, 40, 672, 960, qeaf_date_make(2025, 8, 17),
                  qeaf_date_make(2026, 12, 20), qeaf_cal_theme_soft());
    qeaf_cal_edit_start(&local);
    qeaf_cal_edit_set_text(&local, "");
    const char *invalid = "2026-02-30";
    for(int i = 0; invalid[i] != '\0'; i++)
        (void)qeaf_cal_edit_key(&local, invalid[i]);
    int local_invalid = qeaf_cal_edit_key(&local, 13);
    printf("local invalid=%d\n", local_invalid);
    CHECK(local_invalid == -2);

    qeaf_cal_init(&local, 24, 40, 672, 960, qeaf_date_make(2025, 8, 17),
                  qeaf_date_make(2026, 12, 20), qeaf_cal_theme_soft());
    qeaf_cal_edit_start(&local);
    (void)qeaf_cal_edit_key(&local, 8);
    int local_cancel = qeaf_cal_edit_key(&local, 27);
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
