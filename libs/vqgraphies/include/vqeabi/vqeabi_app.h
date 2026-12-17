/**
 * @file vqeabi_app.h
 * @brief Default QEAF lifecycle for a VQGraphies app plus font mounting.
 *
 * vqeabi_app.c exports create/start/pause/resume/stop/destroy/on_input/on_tick
 * and drives a vqeabi_bridge_t from a small descriptor the app provides:
 *
 *     static int build(vqeabi_bridge_t *b) {
 *         vqe_node_t *page = qeaf_rs_page(vqeabi_width(b), vqeabi_height(b));
 *         ...
 *         vqeabi_set_root(b, page);
 *         return 0;
 *     }
 *     const vqeabi_app_t *vqeabi_app_descriptor(void) {
 *         static const vqeabi_app_t app = {
 *             .name = "my app", .width = 720, .height = 1560,
 *             .font_data = font_bytes, .font_size = sizeof(font_bytes),
 *             .font_name = "Montserrat-Medium.ttf",
 *             .build = build,
 *         };
 *         return &app;
 *     }
 *
 * The runtime (vqeabi_rt.c) provides the freestanding libc VQGraphies needs.
 * Font bytes are embedded in the module or fetched with read_file and served
 * to VQGraphies's stdio font loader through a basename-matched file table.
 */

#ifndef VQEABI_APP_H
#define VQEABI_APP_H

#include "vqeabi/vqeabi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vqeabi_app {
    const char *name;            /**< used in log lines                        */
    int32_t     width, height;   /**< 0 means VQEABI_DEFAULT_W / _H            */
    const void *font_data;       /**< embedded TTF bytes, can be NULL           */
    size_t      font_size;
    const char *font_name;       /**< basename the loader sees; default
                                      "Montserrat-Medium.ttf"                   */
    const char *font_package_path; /**< or package path read via read_file      */
    /** Build the UI tree and call vqeabi_set_root(). 0 on success. */
    int  (*build)(vqeabi_bridge_t *b);
    /** Optional raw event hook called after the bridge has handled @p event. */
    void (*event)(vqeabi_bridge_t *b, const void *event);
    /** Optional per-tick update, e.g. invalidate when a timed value changes. */
    void (*frame)(vqeabi_bridge_t *b, uint32_t dt_ms);
} vqeabi_app_t;

/** Implemented by the app: returns a static descriptor (never NULL). */
const vqeabi_app_t *vqeabi_app_descriptor(void);

/** Bridge of the running default lifecycle, or NULL before create(). */
vqeabi_bridge_t *vqeabi_current_bridge(void);

/** Register embedded font bytes under @p file_name (not copied). */
int vqeabi_mount_font_bytes(const char *file_name, const void *data,
                            size_t size);
/**
 * Fetch @p package_path through ABI read_file and register its bytes under
 * @p file_name. The buffer is owned by @p b and released on shutdown.
 */
int vqeabi_mount_font_package(vqeabi_bridge_t *b, const char *package_path,
                              const char *file_name);

#ifdef __cplusplus
}
#endif

#endif /* VQEABI_APP_H */
