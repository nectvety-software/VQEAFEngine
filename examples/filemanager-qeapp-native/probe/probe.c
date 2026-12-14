/* probe.c - bisection harness for the native module crash.
 * PROBE_LEVEL selects how much of the real app runs:
 *   1  create/start/stop/destroy only, one log line
 *   2  + qeaf_rs_theme / font_dir / animations
 *   3  + qeaf_rs_page (empty page)
 *   4  + the chrome components (status/nav/search/label)
 *   5  + 20 list items
 *   6  + vqe_display_create(720x1560, static fb)
 *   7  + vqe_layout + vqe_display_refresh  (full raster)
 *   8  + blit_pixels handoff
 */
#include <stddef.h>
#include <stdint.h>

#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf/qeaf_rs.h"

#ifndef PROBE_LEVEL
#define PROBE_LEVEL 1
#endif

#define CANVAS_W 720
#define CANVAS_H 1560
#define FB_PIXELS ((size_t)CANVAS_W * (size_t)CANVAS_H)

static const qeaf_app_api_v6 *g_api;
static vqe_display_t *g_disp;
static vqe_node_t *g_page;
static uint32_t g_fb[FB_PIXELS];
static uint16_t g_band[(size_t)CANVAS_W * 8];

static void mark(const char *what)
{
#if PROBE_LEVEL >= 1
    if(g_api && g_api->log_utf8) g_api->log_utf8(what);
#else
    (void)what;
#endif
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_api = api;
    mark("P create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;
    mark("P start");

#if PROBE_LEVEL >= 2
    mark("P rs_theme");
    qeaf_rs_theme(true);
    qeaf_rs_font_dir("engine/fonts");
    qeaf_rs_animations(false);
#endif

#if PROBE_LEVEL >= 3
    mark("P rs_page");
    g_page = qeaf_rs_page(CANVAS_W, CANVAS_H);
    mark(g_page ? "P rs_page ok" : "P rs_page NULL");
    if(g_page == NULL) return -1;
#endif

#if PROBE_LEVEL >= 4
    mark("P chrome");
    qeaf_rs_status_bar(g_page, "9:41", "5G  87%");
    qeaf_rs_navigation_bar(g_page, "NEON FILES", "<");
    qeaf_rs_search_bar(g_page, "Tim tep, thu muc...");
    qeaf_rs_label(g_page, "/opt", 15, 0x9132FD);
    mark("P chrome ok");
#endif

#if PROBE_LEVEL >= 5
    {
        static const char *names[] = {
            "Documents", "Pictures", "Music", "Downloads", "Projects",
            "Videos", "System", "Shared", "notes.txt", "report.pdf",
            "vqe-spec.md", "theme.conf", "changelog.txt", "boot.log",
            "manifest.json", "icon.png", "backup.tar", "README.md",
            "keys.conf", "index.txt"
        };
        mark("P items");
        for(int i = 0; i < 20; i++) {
            qeaf_rs_handle *h = qeaf_rs_list_item(g_page, "D", names[i],
                                                  "Thu muc", "OPEN");
            if(h) qeaf_rs_free(h);
        }
        mark("P items ok");
    }
#endif

#if PROBE_LEVEL >= 6
    mark("P display");
    g_disp = vqe_display_create(CANVAS_W, CANVAS_H, g_fb);
    mark(g_disp ? "P display ok" : "P display NULL");
    if(g_disp == NULL) return -1;
    vqe_display_set_root(g_disp, g_page);
#endif

#if PROBE_LEVEL >= 7
    mark("P layout");
    vqe_layout(g_page, CANVAS_W, CANVAS_H);
    mark("P refresh");
    vqe_display_refresh(g_disp);
    mark("P refresh ok");
#endif

#if PROBE_LEVEL >= 9
    {
        mark("P read_file start");
        void *out = NULL;
        size_t size = 0;
        int rc = g_api->read_file ? g_api->read_file("assets/Montserrat-Medium.ttf",
                                                     &out, &size) : -1;
        mark("P read_file done");
        if(rc == 0 && out != NULL) mark("P font bytes ok");
    }
    /* keep the pointer live across a redraw so a stale read shows up */
    if(g_disp && g_page) { vqe_display_refresh(g_disp); mark("P post-font refresh"); }
#endif

#if PROBE_LEVEL >= 10
    {
        mark("P theme swap");
        qeaf_theme_t t = qeaf_theme_dark();
        t.canvas     = vqe_hex(0x0C0A28);
        t.surface    = vqe_hex(0x1B1542);
        t.surface_hi = vqe_hex(0x241A5C);
        t.surface_lo = vqe_hex(0x141133);
        t.text       = vqe_hex(0xF7F7F7);
        t.muted      = vqe_hex(0xB4A5F1);
        t.faint      = vqe_hex(0x7975B5);
        t.border     = vqe_hex(0x2E2267);
        t.accent     = vqe_hex(0x9132FD);
        t.on_accent  = vqe_hex(0xFFFFFF);
        t.caution    = vqe_hex(0xFDB535);
        t.radius     = 22;
        t.gap        = 10;
        t.border_w   = 1;
        qeaf_theme_use(&t);
        mark("P theme use ok");
        if(g_page) vqe_node_set_bg(g_page, t.canvas, 255);
        mark("P set_bg ok");
        if(g_disp && g_page) {
            vqe_layout(g_page, CANVAS_W, CANVAS_H);
            vqe_display_refresh(g_disp);
        }
        mark("P theme refresh ok");
    }
#endif

#if PROBE_LEVEL >= 11
    {
        mark("P state active");
        static const char *names2[] = {
            "Documents", "Pictures", "Music", "Downloads", "Projects",
            "Videos", "System", "Shared", "notes.txt", "report.pdf",
            "vqe-spec.md", "theme.conf", "changelog.txt", "boot.log",
            "manifest.json", "icon.png", "backup.tar", "README.md",
            "keys.conf", "index.txt"
        };
        for(int i = 0; i < 20; i++) {
            char lead[2]; lead[0] = 'D'; lead[1] = 0;
            qeaf_rs_handle *h = qeaf_rs_list_item(g_page, lead, names2[i],
                                                 "Thuc muc", "OPEN");
            if(h) {
                if(i == 3) qeaf_rs_state(h, QEAF_STATE_ACTIVE);
                qeaf_rs_free(h);
            }
        }
        mark("P state ok");
        if(g_disp && g_page) {
            vqe_layout(g_page, CANVAS_W, CANVAS_H);
            vqe_display_refresh(g_disp);
        }
        mark("P state refresh ok");
    }
#endif

#if PROBE_LEVEL >= 8
    mark("P blit");
    for(int y = 0; y < CANVAS_H; y += 8) {
        int rows = CANVAS_H - y;
        if(rows > 8) rows = 8;
        const uint32_t *src = &g_fb[(size_t)y * CANVAS_W];
        for(size_t i = 0; i < (size_t)CANVAS_W * (size_t)rows; i++) {
            uint32_t c = src[i];
            g_band[i] = (uint16_t)((((c >> 8) & 0xF800)) |
                                   (((c >> 5) & 0x07E0)) |
                                   (((c >> 3) & 0x001F)));
        }
        g_api->blit_pixels(0, y, CANVAS_W, rows, CANVAS_W, g_band);
    }
    mark("P blit ok");
#endif

    mark("P started");
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle; (void)event;
}

int stop(void *handle) { (void)handle; mark("P stop"); return 0; }
void destroy(void *handle) { (void)handle; mark("P destroy"); }
