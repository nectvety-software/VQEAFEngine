/* QEAPP native entry point — renders the UI Designer output.
 *
 * This template ships no hand-written screen. What the virtual machine shows
 * when you press Run is exactly what `design/ui.json` compiled into
 * `src/ui_design.c`, so the canvas in the IDE, the preview in the designer and
 * the frame on the device cannot drift apart: there is one source of truth and
 * it is code.
 *
 * The compiler collects every C file under src/ recursively, including the
 * generated `ui_design.c`, and adds `-I <project>/src`, so `ui_design.h`
 * resolves without any build configuration.
 *
 * Freestanding position-independent code: no libc, no syscall, no hardware.
 * All OS access goes through the qeaf_app_api_v6 table passed to create().
 */
#include "qeaf_api.h"
#include "qeaf_material.h"
#include "qeaf_native_abi.h"
#include "qeaf_responsive.h"
#include "ui_design.h"

/* Bottom strip of the canvas reserved for page switching. Touches above it
 * belong to the design itself and are ignored by the template. */
#define APP_CANVAS_W 720
#define APP_CANVAS_H 1560

static int pager_top(void)
{
    qeaf_resp_config_t config = {0};
    config.output.width_px = APP_CANVAS_W;
    config.output.height_px = APP_CANVAS_H;
    config.output.input = QEAF_RESP_INPUT_TOUCH;
    qeaf_resp_metrics_t metrics = qeaf_resp_update(&config);
    int32_t top_dp = metrics.height_dp - 520;
    if(top_dp < 0) top_dp = 0;
    return qeaf_resp_dp_to_px(top_dp, metrics.scale_q8);
}

static struct {
    const qeaf_app_api_v6 *api;
    int started;
    int screen;
} g_app;

/* Paints the design. Every repaint goes through here: the canvas is
 * immediate-mode, so nothing survives between frames and there is no redraw
 * callback from the runtime. */
static void redraw(void)
{
    if(g_app.api == NULL) return;
    if(vqeaf_design_screen_count() <= 0) {
        (void)g_app.api->fill_rounded_rect(0, 0, 720, 1560, 0, QEAF_MD_BACKGROUND);
        qeaf_md_text(g_app.api, 48, 720, "No screen in design/ui.json",
                     QEAF_TEXT_SIZE_TITLE, QEAF_TEXT_WEIGHT_BOLD,
                     QEAF_MD_ON_SURFACE, QEAF_MD_BACKGROUND);
        qeaf_md_text(g_app.api, 48, 776, "Open the UI designer and save a screen.",
                     QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
                     QEAF_MD_ON_VARIANT, QEAF_MD_BACKGROUND);
        return;
    }
    vqeaf_design_draw(g_app.api, g_app.screen);
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION)
        return NULL;
    g_app.api = api;
    g_app.started = 0;
    g_app.screen = 0;
    api->log_utf8("Design QEAPP v6: create");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    if(g_app.api == NULL)
        return -1;
    g_app.started = 1;
    g_app.api->log_utf8("Design QEAPP v6: start");
    g_app.api->log_utf8(vqeaf_design_screen_name(g_app.screen));
    redraw();
    return 0;
}

/* Optional export; the runtime calls it for every touch while the manifest
 * grants input.receive. The design is painted again after every event because
 * the framebuffer has no persistence beyond the current frame. */
void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_app.api == NULL || event == NULL || !g_app.started) return;
    if(event->type != QEAF_INPUT_TOUCH || !event->pressed) return;
    int count = vqeaf_design_screen_count();
    if(count <= 1 || event->y < pager_top()) return;
    g_app.screen = (event->x < 720 / 2)
                       ? (g_app.screen + count - 1) % count
                       : (g_app.screen + 1) % count;
    g_app.api->log_utf8(vqeaf_design_screen_name(g_app.screen));
    redraw();
}

int pause(void *handle)
{
    (void)handle;
    if(g_app.api != NULL)
        g_app.api->log_utf8("Design QEAPP v6: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_app.api != NULL) {
        g_app.api->log_utf8("Design QEAPP v6: resume");
        redraw();
    }
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_app.started = 0;
    if(g_app.api != NULL)
        g_app.api->log_utf8("Design QEAPP v6: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_app.api = NULL;
    g_app.started = 0;
    g_app.screen = 0;
}
