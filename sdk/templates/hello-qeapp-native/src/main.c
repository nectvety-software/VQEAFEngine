/* Hello Native QEAPP - framework API v6 + Material Design sample.
 *
 * Freestanding position-independent code: no libc, no syscall, no hardware.
 * All OS access goes through the qeaf_app_api_v6 table passed to create().
 * App state lives in static .bss; the handle returned by create() points at it.
 */
#include "qeaf_material.h"

static struct {
    const qeaf_app_api_v6 *api;
    int started;
} g_app;

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION)
        return NULL;
    g_app.api = api;
    g_app.started = 0;
    api->log_utf8("Hello Native QEAPP v6: create");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    if(g_app.api == NULL)
        return -1;
    g_app.started = 1;
    g_app.api->log_utf8("Hello Native QEAPP v6: start");
    (void)g_app.api->fill_rounded_rect(0, 0, 720, 1560, 0, QEAF_MD_BACKGROUND);
    qeaf_md_app_bar(g_app.api, 132, "Hello QEAPP", "Material Design on native ABI v6");
    qeaf_md_card(g_app.api, 48, 180, 624, 360, QEAF_MD_RADIUS_LG,
                 QEAF_ELEVATION_MEDIUM, QEAF_MD_SURFACE);
    qeaf_md_text(g_app.api, 88, 224, "Large readable type", QEAF_TEXT_SIZE_TITLE,
                 QEAF_TEXT_WEIGHT_BOLD, QEAF_MD_ON_SURFACE, QEAF_MD_SURFACE);
    qeaf_md_text(g_app.api, 88, 292, "No bitmap-font guesswork: v6 sizes glyphs.",
                 QEAF_TEXT_SIZE_BODY, QEAF_TEXT_WEIGHT_REGULAR,
                 QEAF_MD_ON_VARIANT, QEAF_MD_SURFACE);
    qeaf_md_button(g_app.api, 88, 380, 248, 88, "Got it", 1,
                   QEAF_MD_ON_PRIMARY, QEAF_MD_PRIMARY);
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    if(g_app.api != NULL)
        g_app.api->log_utf8("Hello Native QEAPP v6: pause");
    return 0;
}

int resume(void *handle)
{
    (void)handle;
    if(g_app.api != NULL) {
        g_app.api->log_utf8("Hello Native QEAPP v6: resume");
        (void)start(handle);
    }
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_app.started = 0;
    if(g_app.api != NULL)
        g_app.api->log_utf8("Hello Native QEAPP v6: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_app.api = NULL;
    g_app.started = 0;
}
