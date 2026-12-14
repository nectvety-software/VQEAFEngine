/* main_gated.c - verbatim copy of ../native-src/main.c with PROBE_CLIP gates.
 *
 * Same statements in the same order as the real app; PROBE_CLIP drops
 * everything after a marker so the first clip that stops crashing names the
 * statement group responsible. mark() writes through api->log_utf8, which the
 * simulator prints only on a clean exit, so the last surviving marker is what
 * identifies the fault point.
 */
#include <stddef.h>
#include <stdint.h>

#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "qeaf/qeaf_rs.h"

#ifndef PROBE_CLIP
#define PROBE_CLIP 99
#endif

#define CANVAS_W 720
#define CANVAS_H 1560
#define FB_PIXELS ((size_t)CANVAS_W * (size_t)CANVAS_H)
#define BLIT_ROWS 8

static uint32_t g_fb[FB_PIXELS];
static uint16_t g_band[(size_t)CANVAS_W * BLIT_ROWS];

unsigned char *g_font_bytes;
size_t         g_font_size;
static const char *const FONT_IN_PACKAGE = "assets/Montserrat-Medium.ttf";
static const char *const FONT_FAKE_PATH  = "engine/fonts/Montserrat-Medium.ttf";

#define NAME_CAP   24
#define DETAIL_CAP 24
#define TRAIL_CAP  8

typedef struct {
    char name[NAME_CAP];
    char detail[DETAIL_CAP];
    char trail[TRAIL_CAP];
    char lead;
} entry_t;

static const entry_t ENTRIES[] = {
    {"Documents",     "Thu muc",        "OPEN", 'D'},
    {"Pictures",      "Thu muc",        "OPEN", 'D'},
    {"Music",         "Thu muc",        "OPEN", 'D'},
    {"Downloads",     "Thu muc",        "OPEN", 'D'},
    {"Projects",      "Thu muc",        "OPEN", 'D'},
    {"Videos",        "Thu muc",        "OPEN", 'D'},
    {"System",        "Thu muc",        "OPEN", 'D'},
    {"Shared",        "Thu muc",        "OPEN", 'D'},
    {"notes.txt",     "TXT - 2.0 KB",   "TXT",  'T'},
    {"report.pdf",    "PDF - 47.1 KB",  "PDF",  'P'},
    {"vqe-spec.md",   "MD - 18.5 KB",   "MD",   'T'},
    {"theme.conf",    "CONF - 640 B",   "CONF", 'F'},
    {"changelog.txt", "TXT - 15.0 KB",  "TXT",  'T'},
    {"boot.log",      "LOG - 912 B",    "LOG",  'F'},
    {"manifest.json", "JSON - 3.1 KB",  "JSON", 'F'},
    {"icon.png",      "PNG - 7.9 KB",   "PNG",  'F'},
    {"backup.tar",    "TAR - 125.4 KB", "TAR",  'F'},
    {"README.md",     "MD - 5.1 KB",    "MD",   'T'},
    {"keys.conf",     "CONF - 380 B",   "CONF", 'F'},
    {"index.txt",     "TXT - 2.7 KB",   "TXT",  'T'},
};
#define ENTRY_COUNT ((int)(sizeof(ENTRIES) / sizeof(ENTRIES[0])))
#define START_DIR "/opt"

static const qeaf_app_api_v6 *g_api;
static vqe_display_t         *g_disp;
static vqe_node_t            *g_page;
static int32_t                g_started;
static int                    g_selected;

static void mark(const char *what)
{
    if(g_api && g_api->log_utf8) g_api->log_utf8(what);
}

static void apply_neon_theme(void)
{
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
    if(g_page) vqe_node_set_bg(g_page, t.canvas, 255);
}

static void build_page(void)
{
    mark("C page create");
    g_page = qeaf_rs_page(CANVAS_W, CANVAS_H);
    mark(g_page ? "C page ok" : "C page NULL");
    if(g_page == NULL) return;

    mark("C theme");
    apply_neon_theme();
    mark("C theme ok");

#if PROBE_CLIP >= 2
    mark("C status");
    qeaf_rs_status_bar(g_page, "9:41", "5G  87%");
    mark("C nav");
    qeaf_rs_navigation_bar(g_page, "NEON FILES", "<");
    mark("C search");
    qeaf_rs_search_bar(g_page, "Tim tep, thu muc...");
    mark("C label");
    qeaf_rs_label(g_page, START_DIR, 15, 0x9132FD);
    mark("C chrome ok");
#endif

#if PROBE_CLIP >= 3
    for(int i = 0; i < ENTRY_COUNT; i++) {
        const entry_t *e = &ENTRIES[i];
        char lead[2];
        lead[0] = e->lead;
        lead[1] = '\0';
        if(i == 0) mark("C items");
        qeaf_rs_handle *h = qeaf_rs_list_item(g_page, lead, e->name,
                                             e->detail, e->trail);
        if(h != NULL) {
            if(i == g_selected) qeaf_rs_state(h, QEAF_STATE_ACTIVE);
            qeaf_rs_free(h);
        }
    }
    mark("C items ok");
#endif
}

static void present(void)
{
    if(g_api == NULL || g_api->blit_pixels == NULL) return;

    int y = 0;
    while(y < CANVAS_H) {
        int rows = CANVAS_H - y;
        if(rows > BLIT_ROWS) rows = BLIT_ROWS;

        const uint32_t *src = &g_fb[(size_t)y * CANVAS_W];
        for(size_t i = 0; i < (size_t)CANVAS_W * (size_t)rows; i++) {
            uint32_t c = src[i];
            uint16_t r = (uint16_t)((c >> 8) & 0xF800);
            uint16_t g = (uint16_t)((c >> 5) & 0x07E0);
            uint16_t b = (uint16_t)((c >> 3) & 0x001F);
            g_band[i] = (uint16_t)(r | g | b);
        }
        g_api->blit_pixels(0, y, CANVAS_W, rows, CANVAS_W, g_band);
        y += rows;
    }
}

static void redraw(void)
{
    if(g_disp == NULL || g_page == NULL) return;
    mark("C layout");
    vqe_layout(g_page, CANVAS_W, CANVAS_H);
    mark("C refresh");
    vqe_display_refresh(g_disp);
    mark("C present");
    present();
    mark("C present ok");
}

static void load_font(void)
{
    g_font_bytes = NULL;
    g_font_size = 0;
    if(g_api == NULL || g_api->read_file == NULL) return;

    mark("C read_file");
    void *out = NULL;
    size_t size = 0;
    if(g_api->read_file(FONT_IN_PACKAGE, &out, &size) != 0) { mark("C read_file fail"); return; }
    if(out == NULL || size == 0) { mark("C read_file empty"); return; }

    g_font_bytes = (unsigned char *)out;
    g_font_size = size;
    mark("C font ok");
}

void *create(const qeaf_app_api_v6 *api)
{
    if(api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_api = api;
    g_started = 0;
    g_selected = 0;
    api->log_utf8("neon files v6: create");
    return (void *)api;
}

int start(void *handle)
{
    (void)handle;
    if(g_api == NULL) return -1;

    mark("C start");
#if PROBE_CLIP >= 5
    load_font();
#endif
    mark("C rs_theme");
    qeaf_rs_theme(true);
    qeaf_rs_font_dir("engine/fonts");
    qeaf_rs_animations(false);
    mark("C rs prereq ok");

#if PROBE_CLIP >= 6
    mark("C display create");
    g_disp = vqe_display_create(CANVAS_W, CANVAS_H, g_fb);
    mark(g_disp ? "C display ok" : "C display NULL");
    if(g_disp == NULL) {
        g_api->log_utf8("neon files: display create failed");
        return -1;
    }
    vqe_display_set_root(g_disp, NULL);
    mark("C root NULL ok");
#endif

    build_page();
    if(g_page == NULL) {
        g_api->log_utf8("neon files: page create failed");
        return -1;
    }

#if PROBE_CLIP >= 6
    mark("C root set");
    vqe_display_set_root(g_disp, g_page);
#endif

    g_started = 1;
#if PROBE_CLIP >= 4
    redraw();
#endif
    g_api->log_utf8("neon files v6: started");
    return 0;
}

void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL || !g_started) return;
    if(!event->pressed) return;
    if(event->type != QEAF_INPUT_TOUCH) return;

    const int32_t x = event->x;
    const int32_t y = event->y;

    const int32_t list_top = 300;
    const int32_t row_h = 60;
    if(y >= list_top && x >= 0 && x < CANVAS_W) {
        int index = (int)((y - list_top) / row_h);
        if(index >= 0 && index < ENTRY_COUNT) {
            g_selected = index;
            mark("C tap redraw");
            redraw();
            mark("C tap done");
        }
    }
}

int stop(void *handle)
{
    (void)handle;
    g_started = 0;
    if(g_api != NULL) g_api->log_utf8("neon files v6: stop");
    return 0;
}

void destroy(void *handle)
{
    (void)handle;
    g_started = 0;
    g_disp = NULL;
    g_page = NULL;
    g_api = NULL;
}
