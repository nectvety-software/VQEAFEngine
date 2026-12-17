/**
 * @file vqeabi.h
 * @brief VQEAF ABI bridge: run VQGraphies inside a QEAF native module.
 *
 * VQEAFEngine runs native apps as freestanding position-independent modules
 * (.qen) that talk to the host through an immediate-mode call table
 * (qeaf_api.h, ABI v2..v9). VQGraphies draws into its own retained-mode
 * framebuffer through VQE (vqe.h). This header is the seam between the two:
 *
 *   host RGB565 <- vqeabi_present() <- vqe_display_refresh() <- VQE tree
 *   host touch  ->  vqeabi_input()  ->  vqe_input_pointer()/vqe_input_move()
 *   host tick   ->  vqeabi_tick()   ->  vqe_tick() + refresh when dirty
 *
 * The bridge does not own the ABI table; the host passes it to create(). It
 * accepts the frozen v6 table and upgrades itself in place when the table
 * reports v7 (storage + clock + on_tick), v8 (clipboard, IME, font scale) or
 * v9 (host-brokered TCP/UDP sockets gated on net.internet), exactly as
 * qeaf_api.h specifies. A v5 or older table is rejected because v6 is the
 * first revision with blit_pixels (the framebuffer handoff).
 *
 * Usage (see examples/qeaf_native/main.c):
 *
 *     vqeabi_bridge_t b;
 *     if(vqeabi_init(&b, api, 720, 1560) != 0) return NULL;
 *     vqe_display_t *d = vqeabi_display(&b);
 *     vqeabi_set_root(&b, qeaf_rs_page(720, 1560));
 *     vqeabi_refresh(&b);                      // layout + draw + RGB565 blit
 *     vqeabi_touch(&b, x, y, true);
 *     vqeabi_touch(&b, x, y, false);
 *     vqeabi_refresh(&b);
 *     vqeabi_shutdown(&b);
 *
 * This file is host-buildable: linking vqeabi.c alone only needs vqe.h and
 * the QEAF headers. The freestanding libc that VQGraphies needs inside a
 * module lives in vqeabi_rt.c; the default lifecycle glue lives in
 * vqeabi_app.c.
 */

#ifndef VQEABI_H
#define VQEABI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "vqe.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VQEABI_VERSION_MAJOR 1
#define VQEABI_VERSION_MINOR 0
#define VQEABI_VERSION_STRING "1.0.0"

/* First ABI revision with blit_pixels; last one this bridge knows. */
#define VQEABI_ABI_MIN 6u
#define VQEABI_ABI_MAX 9u

#define VQEABI_DEFAULT_W 720
#define VQEABI_DEFAULT_H 1560

/* Rows converted and blitted per call. Keeps the RGB565 staging buffer small
 * (720*8*2 = 11.5 KiB) instead of a second full framebuffer (2.25 MiB). */
#ifndef VQEABI_BAND_ROWS
#define VQEABI_BAND_ROWS 8
#endif

/* Bridge state flags. */
#define VQEABI_FLAG_DIRTY   (1u << 0)  /**< needs a refresh on the next tick */
#define VQEABI_FLAG_STARTED (1u << 1)  /**< start() succeeded                */
#define VQEABI_FLAG_IME     (1u << 2)  /**< IME requested; poll on tick      */

/* Shapes of the host services that are not plain call-throughs. */
#define VQEABI_IME_TEXT     0
#define VQEABI_IME_NUMERIC  1
#define VQEABI_IME_PASSWORD 2

#define VQEABI_CLIP_TEXT 1

/* Socket kinds for the ABI v9 helpers (same values as qeaf_net_kind_t). */
#define VQEABI_NET_TCP 1
#define VQEABI_NET_UDP 2

/**
 * One bridged app surface. Embed it in the app (typically a static) or let
 * vqeabi_app.c own it. All fields are private to the bridge except the
 * documented read-only accessors; vqeabi_init() zeroes the struct.
 */
typedef struct vqeabi_bridge {
    const void *api;           /**< qeaf_app_api_v6* (prefix-compatible) */
    uint32_t    abi_version;   /**< 6, 7, 8 or 9, read from the table    */
    uint32_t    api_size;      /**< table size in bytes, read from api   */
    int32_t     width;
    int32_t     height;
    uint32_t   *fb;            /**< ARGB8888 surface the VQE display draws into */
    uint16_t   *band;          /**< RGB565 staging buffer (band_rows rows) */
    int32_t     band_rows;
    vqe_display_t *display;
    vqe_node_t *root;
    uint32_t    flags;
    uint32_t    frames;
    uint64_t    last_ms;
    uint32_t    shift;         /**< hardware shift modifier state */
    uint32_t    pointer_down;
    int32_t     pointer_x, pointer_y;
    void       *font_data;     /**< read_file() font buffer owned by bridge */
    size_t      font_size;
} vqeabi_bridge_t;

/* ---- lifecycle ---------------------------------------------------------- */

/**
 * Bind @p b to a QEAF native call table and allocate the framebuffer, band
 * buffer and VQE display. @p width/height are the canvas size the host
 * declared (720x1560 for portrait). Returns 0 on success, -1 when api is NULL,
 * its abi_version is outside 6..9, its size is too small for that revision,
 * or memory is exhausted. On failure nothing is left allocated.
 */
int vqeabi_init(vqeabi_bridge_t *b, const void *api, int32_t width,
                int32_t height);
/** Release the display, framebuffer, band and any owned font buffer. */
void vqeabi_shutdown(vqeabi_bridge_t *b);

uint32_t vqeabi_abi_version(const vqeabi_bridge_t *b);
bool     vqeabi_has_v7(const vqeabi_bridge_t *b);
bool     vqeabi_has_v8(const vqeabi_bridge_t *b);
bool     vqeabi_has_v9(const vqeabi_bridge_t *b);
int32_t  vqeabi_width(const vqeabi_bridge_t *b);
int32_t  vqeabi_height(const vqeabi_bridge_t *b);
vqe_display_t *vqeabi_display(vqeabi_bridge_t *b);

/** Attach the page/root tree to the display and request a redraw. */
int vqeabi_set_root(vqeabi_bridge_t *b, vqe_node_t *root);

/* ---- rendering ---------------------------------------------------------- */

/** Mark the surface dirty so the next input/tick refreshes it. */
void vqeabi_invalidate(vqeabi_bridge_t *b);
bool vqeabi_needs_redraw(const vqeabi_bridge_t *b);

/** Layout the root tree, draw it into the framebuffer and present it. */
void vqeabi_refresh(vqeabi_bridge_t *b);
/** Convert the current framebuffer to RGB565 in bands and call blit_pixels. */
void vqeabi_present(vqeabi_bridge_t *b);

/* ---- input -------------------------------------------------------------- */

/** Pointer press/release at canvas coordinates. Returns true when consumed. */
bool vqeabi_touch(vqeabi_bridge_t *b, int32_t x, int32_t y, bool down);
/** Pointer move while pressed (drags sliders, scroll views). */
bool vqeabi_move(vqeabi_bridge_t *b, int32_t x, int32_t y);
/** Raw qeaf_input_event_t*: touch and Linux-keycode key events. */
bool vqeabi_input(vqeabi_bridge_t *b, const void *event);
/** Type one Unicode code point into the focused textarea. */
bool vqeabi_key(vqeabi_bridge_t *b, uint32_t codepoint);
/** Type a UTF-8 string; returns how many code points were accepted. */
int  vqeabi_type(vqeabi_bridge_t *b, const char *utf8);
bool vqeabi_backspace(vqeabi_bridge_t *b);
void vqeabi_blur(vqeabi_bridge_t *b);

/* ---- time --------------------------------------------------------------- */

/**
 * Advance VQE's clock by @p dt_ms and refresh when the surface is dirty or an
 * animation is running. Returns true when a frame was drawn. ABI v7+ calls
 * this from on_tick at ~60 Hz; ABI v6 has no timer and relies on input.
 */
bool vqeabi_tick(vqeabi_bridge_t *b, uint64_t now_ms, uint32_t dt_ms);
uint64_t vqeabi_now_ms(const vqeabi_bridge_t *b);

/* ---- host services (thin, version-checked) ------------------------------ */

void vqeabi_log(const vqeabi_bridge_t *b, const char *message);
/** Read a package file through ABI v2 read_file. Free with vqeabi_free(). */
int  vqeabi_read_file(const vqeabi_bridge_t *b, const char *path, void **out,
                      size_t *size);
void vqeabi_free(const vqeabi_bridge_t *b, void *ptr);
/** ABI v7 write_file (app data directory). Returns bytes or -1. */
int  vqeabi_write_file(const vqeabi_bridge_t *b, const char *path,
                       const void *data, size_t size);
int  vqeabi_list_dir(const vqeabi_bridge_t *b, const char *path, char *buffer,
                     uint32_t capacity);
int  vqeabi_remove_file(const vqeabi_bridge_t *b, const char *path);
/** ABI v8 clipboard helpers. */
int  vqeabi_clipboard_set_text(const vqeabi_bridge_t *b, const char *text);
int  vqeabi_clipboard_peek_text(const vqeabi_bridge_t *b, char *out,
                                size_t cap);
/** ABI v8 IME helpers. While active, vqeabi_tick() polls and types the result. */
int  vqeabi_ime_request(vqeabi_bridge_t *b, int kind, const char *initial);
int  vqeabi_ime_poll(vqeabi_bridge_t *b, char *out, size_t cap);
void vqeabi_ime_cancel(vqeabi_bridge_t *b);
/** ABI v8 system font scale in percent, or 100 when unavailable. */
int  vqeabi_font_scale_percent(const vqeabi_bridge_t *b);
/** ABI v9 host-brokered TCP/UDP sockets (permission net.internet).
 *  Every call returns QEAF_NET_ERR_PERM (-2) without the permission and
 *  QEAF_NET_ERR_GENERIC (-1) on a host older than v9. */
int  vqeabi_net_resolve(const vqeabi_bridge_t *b, const char *host,
                        char *out, size_t cap);
int  vqeabi_net_open(const vqeabi_bridge_t *b, int kind, const char *host,
                     uint16_t port);
int  vqeabi_net_state(const vqeabi_bridge_t *b, int sock);
int  vqeabi_net_send(const vqeabi_bridge_t *b, int sock, const void *data,
                     size_t len);
int  vqeabi_net_recv(const vqeabi_bridge_t *b, int sock, void *buffer,
                     size_t cap);
int  vqeabi_net_close(const vqeabi_bridge_t *b, int sock);

#ifdef __cplusplus
}
#endif

#endif /* VQEABI_H */
