/**
 * @file vqeabi_app.c
 * @brief Default QEAF lifecycle exports for a VQGraphies app.
 *
 * Defines create/start/pause/resume/stop/destroy/on_input/on_tick (the names
 * qenlink exports) and drives a vqeabi_bridge_t from the descriptor returned
 * by vqeabi_app_descriptor(). Apps that need their own lifecycle leave this
 * file out and use vqeabi.h directly.
 */

#include "vqeabi/vqeabi_app.h"
#include "vqeabi/vqeabi_rt.h"

#include "vqeabi/qeaf_api.h"
#include "vqeabi/qeaf_native_abi.h"

#include <stdio.h>
#include <string.h>

static vqeabi_bridge_t   s_bridge;
static const vqeabi_app_t *s_app;
static int                s_started;

static void app_log(vqeabi_bridge_t *b, const char *suffix)
{
    if(!b || !suffix) return;
    const char *name = (s_app && s_app->name && s_app->name[0]) ? s_app->name
                                                               : "vqeabi";
    char buf[160];
    snprintf(buf, sizeof(buf), "%s: %s", name, suffix);
    vqeabi_log(b, buf);
}

vqeabi_bridge_t *vqeabi_current_bridge(void)
{
    return s_app ? &s_bridge : NULL;
}

int vqeabi_mount_font_bytes(const char *file_name, const void *data,
                            size_t size)
{
    if(!file_name || !data || size == 0) return -1;
    return vqeabi_rt_add_file(file_name, data, size);
}

int vqeabi_mount_font_package(vqeabi_bridge_t *b, const char *package_path,
                              const char *file_name)
{
    if(!b || !package_path || !file_name) return -1;

    void *out = NULL;
    size_t size = 0;
    if(vqeabi_read_file(b, package_path, &out, &size) != 0) return -1;
    if(out == NULL || size == 0) return -1;

    if(b->font_data) {
        vqeabi_free(b, b->font_data);
        b->font_data = NULL;
        b->font_size = 0;
    }
    b->font_data = out;
    b->font_size = size;
    if(vqeabi_rt_add_file(file_name, out, size) != 0) {
        vqeabi_free(b, out);
        b->font_data = NULL;
        b->font_size = 0;
        return -1;
    }
    return 0;
}

/*============================================================================
 * LIFECYCLE EXPORTS
 *===========================================================================*/

void *create(const qeaf_app_api_v2 *api)
{
    s_app = vqeabi_app_descriptor();
    if(s_app == NULL) {
        if(api && api->log_utf8) api->log_utf8("vqeabi: vqeabi_app_descriptor() returned NULL");
        return NULL;
    }

    int32_t w = s_app->width > 0 ? s_app->width : VQEABI_DEFAULT_W;
    int32_t h = s_app->height > 0 ? s_app->height : VQEABI_DEFAULT_H;
    if(vqeabi_init(&s_bridge, api, w, h) != 0) {
        if(api && api->log_utf8)
            api->log_utf8("vqeabi: init failed (ABI v6..v9 with blit_pixels required)");
        s_app = NULL;
        return NULL;
    }

    s_started = 0;
    app_log(&s_bridge, "create");
    return &s_bridge;
}

int start(void *handle)
{
    vqeabi_bridge_t *b = (vqeabi_bridge_t *)handle;
    if(b == NULL || s_app == NULL) return -1;

    /* Fonts must be mounted before build()/the first refresh: qeaf_rs/AMBER
     * open the TTF lazily and cache a failed open. */
    const char *fname = (s_app->font_name && s_app->font_name[0])
                      ? s_app->font_name : "Montserrat-Medium.ttf";
    if(s_app->font_data != NULL && s_app->font_size > 0) {
        if(vqeabi_mount_font_bytes(fname, s_app->font_data,
                                   s_app->font_size) != 0) {
            app_log(b, "embedded font registration failed");
        } else {
            char mounted[96];
            snprintf(mounted, sizeof(mounted), "font mounted: %s (%u bytes)",
                     fname, (unsigned)s_app->font_size);
            app_log(b, mounted);
        }
    } else if(s_app->font_package_path != NULL &&
              s_app->font_package_path[0] != '\0') {
        if(vqeabi_mount_font_package(b, s_app->font_package_path,
                                     fname) != 0)
            app_log(b, "package font unavailable; text falls back to runtime font");
    }

    if(s_app->build == NULL || s_app->build(b) != 0 || b->root == NULL) {
        app_log(b, "build failed");
        return -1;
    }

    s_started = 1;
    b->flags |= VQEABI_FLAG_STARTED;
    vqeabi_invalidate(b);
    vqeabi_refresh(b);
    if(s_app->frame) s_app->frame(b, 0u);

    app_log(b, "started");
    return 0;
}

int pause(void *handle)
{
    (void)handle;
    return 0;
}

int resume(void *handle)
{
    vqeabi_bridge_t *b = (vqeabi_bridge_t *)handle;
    if(b != NULL && s_started) {
        vqeabi_invalidate(b);
        vqeabi_refresh(b);
    }
    return 0;
}

int stop(void *handle)
{
    vqeabi_bridge_t *b = (vqeabi_bridge_t *)handle;
    if(b != NULL) app_log(b, "stop");
    s_started = 0;
    if(b != NULL) b->flags &= ~VQEABI_FLAG_STARTED;
    return 0;
}

void destroy(void *handle)
{
    vqeabi_bridge_t *b = (vqeabi_bridge_t *)handle;
    if(b != NULL) app_log(b, "destroy");
    vqeabi_shutdown(b != NULL ? b : &s_bridge);
    s_started = 0;
    s_app = NULL;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    vqeabi_bridge_t *b = (vqeabi_bridge_t *)handle;
    if(b == NULL || event == NULL || !s_started) return;

    vqeabi_input(b, event);
    if(s_app && s_app->event) s_app->event(b, event);
    if(vqeabi_needs_redraw(b)) vqeabi_refresh(b);
}

int on_tick(void *handle, uint64_t now_ms, uint32_t dt_ms)
{
    vqeabi_bridge_t *b = (vqeabi_bridge_t *)handle;
    if(b == NULL || !s_started) return 0;

    vqeabi_rt_set_clock_ms(now_ms);
    if(s_app && s_app->frame) s_app->frame(b, dt_ms);
    vqeabi_tick(b, now_ms, dt_ms);
    return 0;
}
