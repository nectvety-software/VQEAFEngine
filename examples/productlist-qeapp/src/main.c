/* main.c - sample QEAPP: a product list with thumbnails and cart buttons.
 *
 * What this sample is for: it is the reference for the components added to the
 * UI Designer for it — `Image` with a synthesised thumbnail and `CartButton`
 * with a live count badge — driven end to end, from `design/ui.json` through
 * the generated C to a running frame.
 *
 * The screen is entirely generated. `design/ui.json` compiles to
 * `src/ui_design.c`, and this file only adds the two things a design file
 * cannot express on its own: painting, and tap handling.
 *
 * Freestanding position-independent code: no libc, no syscall, no hardware.
 * All OS access goes through the qeaf_app_api_v6 table passed to create().
 *
 * The text on screen is ASCII because the runtime's text primitive is an 8x8
 * ASCII face; the accented Vietnamese names live in the manifest only.
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_visual_feedback.h"
#include "qeaf_native_abi.h"
#include "ui_design.h"

/* Hit boxes for the five cart buttons, in canvas coordinates. These cannot be
 * derived from the design at runtime: the ABI exposes no component list, so
 * the generated code is draw-only. Keeping them in one table makes the
 * coupling obvious if the list is edited.
 *
 * A 44 px minimum is the touch floor from ui_design_tokens.TOUCH_MIN; the
 * buttons themselves are 44 logical px tall, which is 88 on the 2x canvas. */
typedef struct {
    int x;
    int y;
    int w;
    int h;
} hit_box_t;

#define CART_COUNT 5

static const hit_box_t g_cart_hit[CART_COUNT] = {
    {512, 400, 152, 88},   /* CartButton1 */
    {512, 616, 152, 88},   /* CartButton2 */
    {512, 832, 152, 88},   /* CartButton3 */
    {512, 1048, 152, 88},  /* CartButton4 */
    {512, 1264, 152, 88},  /* CartButton5 */
};

static struct {
    const qeaf_app_api_v6 *api;
    int started;
    int total;
} g_app;

/* ABI v6 has no on_tick, so the press overlay is drawn statically on the
 * down frame and cleared on release. */
static qeaf_vf_touch_t g_touch;

/* Paints the design. Every repaint goes through here: the canvas is
 * immediate-mode, so nothing survives between frames and the runtime offers no
 * redraw callback. */
static void redraw(void)
{
    if(g_app.api == NULL) return;
    if(vqeaf_design_screen_count() <= 0) {
        (void)g_app.api->fill_rounded_rect(0, 0, 720, 1560, 0, QEAF_MD_BACKGROUND);
        qeaf_md_text(g_app.api, 48, 720, "No screen in design/ui.json",
                     QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
                     QEAF_MD_ON_SURFACE, QEAF_MD_BACKGROUND);
        return;
    }
    vqeaf_design_draw(g_app.api, 0);
    qeaf_vf_touch_paint_static(g_app.api, &g_touch);
}

/* Recomputes the cart total from the per-button counters the generated code
 * owns, and writes it to the log. The design renders the badges; the total is
 * only visible in kmsg, because the sample has no summary bar of its own. */
static void refresh_total(void)
{
    int i;
    g_app.total = 0;
    for(i = 0; i < VQEAF_CART_SLOTS; i++)
        g_app.total += vqeaf_cart_count[i];
    if(g_app.api != NULL)
        g_app.api->log_utf8("cart: item added");
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION)
        return NULL;
    g_app.api = api;
    g_app.started = 0;
    g_app.total = 0;
    /* The cart counters are deliberately left alone: the generated module
     * seeds them with the values the designer shows, so the first frame
     * matches the preview. Clearing them here is what would make every badge
     * disappear on the device. */
    api->log_utf8("Product list QEAPP v6: create");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    if(g_app.api == NULL)
        return -1;
    g_app.started = 1;
    g_app.api->log_utf8("Product list QEAPP v6: start");
    redraw();
    return 0;
}

/* Called for every touch while the manifest grants input.receive. The frame is
 * painted again afterwards because the framebuffer keeps nothing between
 * events. */
void on_input(void *handle, const qeaf_input_event_t *event)
{
    int i;
    (void)handle;
    if(g_app.api == NULL || event == NULL || !g_app.started) return;
    if(event->type != QEAF_INPUT_TOUCH) return;
    if(!event->pressed) {
        qeaf_vf_touch_cancel(&g_touch);
        redraw();
        return;
    }
    for(i = 0; i < CART_COUNT; i++) {
        if(event->x < g_cart_hit[i].x || event->x >= g_cart_hit[i].x + g_cart_hit[i].w)
            continue;
        if(event->y < g_cart_hit[i].y || event->y >= g_cart_hit[i].y + g_cart_hit[i].h)
            continue;
        qeaf_vf_touch_begin(&g_touch, g_cart_hit[i].x, g_cart_hit[i].y,
                            g_cart_hit[i].w, g_cart_hit[i].h,
                            g_cart_hit[i].h / 2, QEAF_MD_PRIMARY, 0);
        if(vqeaf_cart_count[i] < 99)
            vqeaf_cart_count[i]++;
        refresh_total();
        redraw();
        return;
    }
}

int pause(void *handle)
{
    (void)handle;
    if(g_app.api != NULL)
        g_app.api->log_utf8("Product list QEAPP v6: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_app.api != NULL) {
        g_app.api->log_utf8("Product list QEAPP v6: resume");
        redraw();
    }
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_app.started = 0;
    if(g_app.api != NULL)
        g_app.api->log_utf8("Product list QEAPP v6: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_app.api = NULL;
    g_app.started = 0;
    g_app.total = 0;
}
