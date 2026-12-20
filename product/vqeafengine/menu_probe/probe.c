/* Host probe for qeaf_menu.h: select field, layout, hit-testing, touch,
 * keyboard, submenu/disabled/separator handling and painting with an icon
 * callback. ALL PASS only if CHECKs held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_menu.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static int g_fills;
static int g_blits;
static int g_icons;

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

static void icon_cb(const qeaf_app_api_v6 *api, int32_t icon, int32_t cx,
                    int32_t cy, int32_t size, uint16_t fg, uint16_t bg,
                    void *user)
{
    (void)api; (void)icon; (void)cx; (void)cy; (void)size; (void)fg; (void)bg;
    (void)user;
    g_icons++;
}

int main(void)
{
    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.fill_rounded_rect = mock_fill;
    api.blit_pixels = mock_blit;

    qeaf_select_t field = qeaf_select(100, 100, 300, 56, "Label", "Item 2");
    printf("select hit=%d/%d\n", qeaf_select_hit(&field, 120, 120),
           qeaf_select_hit(&field, 10, 10));
    CHECK(qeaf_select_hit(&field, 120, 120) == 1);
    CHECK(qeaf_select_hit(&field, 10, 10) == 0);
    g_fills = g_blits = 0;
    qeaf_menu_theme_t soft_theme = qeaf_menu_theme_soft();
    (void)qeaf_select_draw(&api, &field, &soft_theme);
    qeaf_menu_theme_t light_theme = qeaf_menu_theme_light();
    (void)qeaf_select_draw(&api, &field, &light_theme);
    printf("select draw fills=%d blits=%d\n", g_fills, g_blits);
    CHECK(g_fills > 5);
    CHECK(g_blits > 0);

    qeaf_menu_t menu;
    qeaf_menu_init(&menu);
    CHECK(qeaf_menu_add(&menu, "Item 1", 1, QEAF_MENU_FLAG_ENABLED) == 0);
    CHECK(qeaf_menu_add(&menu, "Item 2", 2,
                        QEAF_MENU_FLAG_ENABLED | QEAF_MENU_FLAG_CHECKED) == 1);
    CHECK(qeaf_menu_add(&menu, "Create", 3,
                        QEAF_MENU_FLAG_ENABLED | QEAF_MENU_FLAG_SUBMENU) == 2);
    CHECK(qeaf_menu_add(&menu, "", 0, QEAF_MENU_FLAG_SEPARATOR) == 3);
    CHECK(qeaf_menu_add(&menu, "Disabled", 0, QEAF_MENU_FLAG_ENABLED) == 4);
    qeaf_menu_set_item(&menu, 4, "Disabled", 0, 0);
    menu.open = 1;
    qeaf_menu_layout(&menu, 100, 100, 300, 56, 300, 720, 1560);
    printf("layout %d,%d %dx%d visible=%d\n", (int)menu.px, (int)menu.py,
           (int)menu.pw, (int)menu.ph, (int)menu.visible);
    CHECK(menu.px == 100);
    CHECK(menu.py == 162);
    CHECK(menu.pw == 300);
    CHECK(menu.ph == 336);
    CHECK(menu.visible == 5);

    int32_t row1 = qeaf_menu_row_y(&menu, 1) + menu.item_h / 2;
    printf("hit row1=%d outside=%d\n",
           (int)qeaf_menu_hit(&menu, 150, row1),
           (int)qeaf_menu_hit(&menu, 10, 10));
    CHECK(qeaf_menu_hit(&menu, 150, row1) == 1);
    CHECK(qeaf_menu_hit(&menu, 10, 10) == -1);

    (void)qeaf_menu_touch(&menu, 150, row1, 1);
    int32_t action = qeaf_menu_touch(&menu, 150, row1, 0);
    printf("touch select action=%d chosen=%d open=%d\n", (int)action,
           (int)menu.chosen, (int)menu.open);
    CHECK(action == QEAF_MENU_ACTION_SELECT);
    CHECK(menu.chosen == 1);
    CHECK(menu.open == 0);

    menu.open = 1;
    menu.selected = 0;
    (void)qeaf_menu_key(&menu, QEAF_MENU_KEY_DOWN);
    (void)qeaf_menu_key(&menu, QEAF_MENU_KEY_DOWN);
    printf("key down selected=%d", (int)menu.selected);
    action = qeaf_menu_key(&menu, QEAF_MENU_KEY_ENTER);
    printf(" enter=%d chosen=%d\n", (int)action, (int)menu.chosen);
    CHECK(action == QEAF_MENU_ACTION_SUBMENU);
    CHECK(menu.chosen == 2);

    menu.open = 1;
    menu.selected = 4;
    action = qeaf_menu_key(&menu, QEAF_MENU_KEY_ENTER);
    printf("key disabled=%d\n", (int)action);
    CHECK(action == QEAF_MENU_ACTION_NONE);

    menu.selected = 2;
    (void)qeaf_menu_key(&menu, QEAF_MENU_KEY_DOWN);
    printf("separator-skip selected=%d\n", (int)menu.selected);
    CHECK(menu.selected == 0);

    (void)qeaf_menu_touch(&menu, 10, 10, 1);
    action = qeaf_menu_touch(&menu, 10, 10, 0);
    printf("outside action=%d open=%d\n", (int)action, (int)menu.open);
    CHECK(action == QEAF_MENU_ACTION_CLOSE);
    CHECK(menu.open == 0);

    menu.open = 1;
    qeaf_menu_layout(&menu, 100, 1400, 300, 56, 300, 720, 1560);
    printf("flip y=%d\n", (int)menu.py);
    CHECK(menu.py == 1058);
    qeaf_menu_layout(&menu, 600, 100, 300, 56, 300, 720, 1560);
    printf("clamp x=%d\n", (int)menu.px);
    CHECK(menu.px == 412);

    qeaf_menu_layout(&menu, 100, 100, 300, 56, 300, 720, 1560);
    menu.open = 1;
    g_fills = g_blits = g_icons = 0;
    qeaf_menu_theme_t theme = qeaf_menu_theme_soft();
    (void)qeaf_menu_draw(&api, &menu, &theme, icon_cb, NULL);
    printf("draw fills=%d blits=%d icons=%d\n", g_fills, g_blits, g_icons);
    CHECK(g_fills > 2 && g_fills < 40);
    CHECK(g_blits > 0);
    CHECK(g_icons == 3);

    qeaf_menu_theme_t light = qeaf_menu_theme_light();
    printf("themes soft=%d/%04X light=%d/%04X\n", (int)theme.icon_right,
           theme.accent, (int)light.icon_right, light.accent);
    CHECK(theme.icon_right == 1);
    CHECK(light.icon_right == 0);
    CHECK(theme.accent != light.accent);

    (void)qeaf_menu_draw(NULL, &menu, &theme, icon_cb, NULL);
    (void)qeaf_menu_draw(&api, NULL, &theme, icon_cb, NULL);
    (void)qeaf_menu_touch(NULL, 0, 0, 1);
    (void)qeaf_menu_key(NULL, QEAF_MENU_KEY_UP);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
