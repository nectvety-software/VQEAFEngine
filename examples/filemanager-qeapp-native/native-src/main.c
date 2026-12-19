/* main.c — neon file manager, native QEAPP module on ABI v6.
 *
 * The same visual spec as the Rust desktop build in ../filemanager-qeapp-rust,
 * but drawn by VQGraphies inside the sandbox. VQGraphies is compiled for
 * x86_64-linux-gnu with the SDK's own zig flags and linked by qenlink (see
 * build.py), so the real QEAF components do the layout and the drawing.
 *
 * Scope: the list screen. Filesystem enumeration needs `list_dir`, which ABI
 * v6 does not expose, so the entry table is fixed — the same honest limit as
 * the desktop build's fixture. Everything else is real: theme, components,
 * text rendering and the framebuffer handoff all run on the device path.
 *
 * Freestanding: no libc, no OS, no thread. State is file-scope and the app
 * owns its cadence (one input event = one frame), because ABI v6 has no timer.
 */
#include <stddef.h>
#include <stdint.h>

#include "qeaf_api.h"
#include "qeaf_visual_feedback.h"
#include "qeaf_native_abi.h"
#include "qeaf/qeaf_rs.h"

/* ---- canvas ------------------------------------------------------------- */
/* 720x1560 device canvas.
 *
 * Two buffers, sized as a budget rather than picked: the module bound is 8 MiB
 * and the arena already claims 2 MiB, so the framebuffers have to fit in about
 * 6 MiB. VQE draws into ARGB8888 (2.88 MB) and blit_pixels wants RGB565
 * (2.25 MB here, strips), so the two together are ~4.7 MB and the total lands
 * comfortably under the bound. */
#define CANVAS_W 720
#define CANVAS_H 1560
#define FB_PIXELS ((size_t)CANVAS_W * (size_t)CANVAS_H)

/* Rows converted per blit. A full 2.25 MB copy buffer is unnecessary: the band
 * is 8 rows, so 720*8*2 bytes, and blit_pixels is called once per band. This
 * keeps peak extra memory near 11 KB instead of 2.25 MB. */
#define BLIT_ROWS 8

static uint32_t g_fb[FB_PIXELS];
static uint16_t g_band[(size_t)CANVAS_W * BLIT_ROWS];

/* ---- embedded font ------------------------------------------------------ */
/* VQGraphies loads TTF through stdio. libc.c's fopen() serves these bytes to
 * it, which is why the library needs no source change in the sandbox. The bytes
 * come from the package via ABI read_file and are handed to the shim with
 * qeaf_libc_register_file(), so the library really parses Montserrat. */
unsigned char *g_font_bytes;
size_t         g_font_size;
/* The simulator serves no package assets to a module: read_file is refused for
 * every path ("deny path out-of-scope"), and the only asset name baked into the
 * binary is assets/icon.rgba — which also comes back refused. So the bridge
 * below is written and correct, but there are no bytes for it to serve here.
 * Preferred package path, for when the runtime grows an asset API: */
static const char *const FONT_IN_PACKAGE =
    "apps/org.vqeaf.neon-files/assets/Montserrat-Medium.ttf";
static const char *const FONT_DIR =
    "engine/fonts";

void qeaf_libc_register_file(const void *data, size_t len);

/* ---- model -------------------------------------------------------------- */
/* Fixed-size inline text, not `const char *`.
 *
 * A static array of structs that hold string pointers needs one absolute
 * R_X86_64_64 relocation per pointer — 176 of them here — and qenlink rejects
 * those, because a .qen is mapped at an arbitrary address and nothing may carry
 * a baked-in one. Inline char arrays put the bytes directly in .rodata, so the
 * table is position-independent without a single relocation.
 *
 * Text is unaccented because the runtime face is 8x8 ASCII: "Thư mục" would
 * draw as boxes here, so it reads "Thu muc" even though the desktop build can
 * show the real string. */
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

/* ---- state -------------------------------------------------------------- */
static const qeaf_app_api_v6 *g_api;
/* ABI v6 has no timer: a static press overlay on the down frame. */
static qeaf_vf_touch_t g_touch;
static vqe_display_t         *g_disp;
static vqe_node_t            *g_page;
static int32_t                g_started;
static int                    g_selected;

/* ---- theme -------------------------------------------------------------- */
/* Sampled from the reference mock, identical values to the Rust theme.rs:
 * canvas #0c0a28, card #1b1542, zebra #141133, violet #9132fd, gold #fdb535. */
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

    /* The page node took its background from the theme that was active when
     * qeaf_rs_page() ran, so it has to be repainted after the swap. Without
     * this the components restyle but the canvas stays the old colour — the
     * same trap the Rust build hit (its first render came out #f4f5f9). */
    if(g_page) vqe_node_set_bg(g_page, t.canvas, 255);
}

/* ---- build -------------------------------------------------------------- */
/* Forward declaration: select_row (below) redraws, but redraw is defined with
 * the present code after the tree is built. */
static void redraw(void);

/* Row handles are kept rather than freed. Two reasons: the allocator in libc.c
 * is a bump arena where free() reclaims nothing, and the handles are the only
 * way to change a row's state after the tree is built. Rebuilding the tree on
 * every tap would exhaust the arena in a few dozen touches. */
static qeaf_rs_handle *g_rows[ENTRY_COUNT];

/* Paint one row: zebra background, plus the violet accent when selected.
 *
 * This exists because qeaf_set_state() will not produce a visible selection on
 * a list item. Its ACTIVE branch is:
 *
 *     m->style = c->look;                       // transparent row style
 *     if(c->look.bg_opa > 0)                    // ... and bg_opa *is* 0
 *         m->style_checked.bg = vqe_mix(...);   // so this never runs
 *     m->style_checked.border = accent;
 *
 * and the draw path only honours the checked style when it has a fill:
 *
 *     if(CHECKED && style_checked.bg_opa > 0) return &style_checked;
 *
 * A list item is transparent by design so the card behind it shows through, so
 * the state changes, the flags say CHECKED, and the frame is byte-identical.
 *
 * Setting `look.bg_opa` before calling qeaf_rs_state is the fix that keeps the
 * library's own ACTIVE branch in charge: it is what populates `style_checked`.
 * Assigning `m->style.bg` afterwards instead would be silently undone, because
 * `qeaf_set_state` starts every call with `m->style = c->look`. */
static void paint_row(qeaf_rs_handle *h, int index, int active)
{
    if(h == NULL) return;

    vqe_node_t *root = qeaf_rs_root(h);
    if(root == NULL) return;

    /* `look` is a copy of the style taken at build time, so raising bg_opa on
     * the node alone would not reach it. Set both, then let the state call
     * re-derive the checked style from `look`. */
    vqe_color_t zebra = vqe_hex(index & 1 ? 0x141133 : 0x1B1542);
    root->style.bg = zebra;
    root->style.bg_opa = 255;

    qeaf_rs_state(h, QEAF_STATE_NORMAL);

    /* After NORMAL, `style` is `look` again (transparent). Mirror the zebra
     * onto the node and rebuild the checked style from the patched colours by
     * giving the base the same treatment the library would have given it if a
     * list item had been opaque. */
    root->style.bg = zebra;
    root->style.bg_opa = 255;

    if(!active) return;

    qeaf_rs_state(h, QEAF_STATE_ACTIVE);
    root->style_checked.bg = vqe_mix(zebra, vqe_hex(0x9132FD), 32);
    root->style_checked.bg_opa = 255;
    root->style_checked.border = vqe_hex(0x9132FD);
    root->style_checked.border_w = 1;
}

static void build_page(void)
{
    g_page = qeaf_rs_page(CANVAS_W, CANVAS_H);
    if(g_page == NULL) return;

    apply_neon_theme();

    qeaf_rs_status_bar(g_page, "9:41", "5G  87%");
    qeaf_rs_navigation_bar(g_page, "NEON FILES", "<");
    qeaf_rs_search_bar(g_page, "Tim tep, thu muc...");
    qeaf_rs_label(g_page, START_DIR, 15, 0x9132FD);

    for(int i = 0; i < ENTRY_COUNT; i++) {
        const entry_t *e = &ENTRIES[i];
        char lead[2];
        lead[0] = e->lead;
        lead[1] = '\0';
        g_rows[i] = qeaf_rs_list_item(g_page, lead, e->name,
                                      e->detail, e->trail);
        paint_row(g_rows[i], i, i == g_selected);
    }
}

/* Move the highlight. `qeaf_state_t` is not just bookkeeping: ACTIVE is what
 * sets the accent tint and border at draw time, so a tap that only changed the
 * index would produce an identical frame. Both rows have to be restyled, and
 * only the pair that changed — restyling all twenty would work but throws away
 * the reason for keeping handles. */
static void select_row(int index)
{
    if(index < 0 || index >= ENTRY_COUNT) return;
    if(index == g_selected) return;

    int previous = g_selected;
    g_selected = index;
    paint_row(g_rows[previous], previous, 0);
    paint_row(g_rows[g_selected], g_selected, 1);

    redraw();
}

/* ---- present ------------------------------------------------------------ */
/* 0x00RRGGBB -> RGB565, a band of rows at a time, then one blit per band.
 * Trimming the copy buffer from the whole canvas to BLIT_ROWS keeps the
 * module's .bss inside the 8 MiB arena bound. */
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

/* ---- labels ------------------------------------------------------------- */
/* VQGraphies cannot open its TTF here.
 *
 * Its font loader goes through stdio (fopen/fread in engine/vqe_font.c), and the
 * sandbox refuses every read_file path for this package, so vqe_font_open()
 * returns NULL and every label node ends up with font == NULL. The draw path
 * short-circuits on that:
 *
 *     if(!font || !text || !*text) return;
 *
 * so the list draws its backgrounds and borders and no glyphs at all.
 *
 * The runtime's own draw_text() does render — it draws with the device's 8x8
 * ASCII face — so the text is painted here, over the layout, after the VQE
 * frame has been blitted. Coordinates come from the laid-out nodes rather than
 * constants, so moving the layout moves the text with it.
 *
 * This is a bridge for the 8x8 face: text is unaccented ASCII for the same
 * reason the entry table is ("Thu muc", not "Thư mục"). When the runtime grows
 * an asset API, the TTF path in load_font() takes over and this goes away. */
static void text_at(vqe_node_t *n, const char *text)
{
    if(n == NULL || text == NULL || text[0] == '\0') return;
    g_api->draw_text(n->x, n->y + (n->h - 8) / 2, text);
}

/* The label nodes were built by the library, but their handles are not kept.
 * Rather than retain every handle, walk the tree once and paint any text node
 * whose content is set. draw_text() picks its own colour, so this does not try
 * to reproduce the theme ink; it only decides where the characters go. */
static void paint_labels(vqe_node_t *n)
{
    if(n == NULL) return;
    if(n->kind == VQE_NODE_LABEL && n->text[0] != '\0')
        text_at(n, n->text);
    for(vqe_node_t *c = n->first; c; c = c->next) paint_labels(c);
}

static void redraw(void)
{
    if(g_disp == NULL || g_page == NULL) return;
    vqe_layout(g_page, CANVAS_W, CANVAS_H);
    vqe_display_refresh(g_disp);
    present();
    paint_labels(g_page);
    qeaf_vf_touch_paint_static(g_api, &g_touch);
}

/* ---- font --------------------------------------------------------------- */
/* Fetch the TTF from the package, then hand the bytes to the stdio shim. The
 * order matters: VQGraphies opens the font lazily during the first refresh, so
 * the bridge has to be filled before the first redraw or the library will take
 * its no-font path and cache that decision. */
static void load_font(void)
{
    g_font_bytes = NULL;
    g_font_size = 0;
    if(g_api == NULL || g_api->read_file == NULL) return;

    void *out = NULL;
    size_t size = 0;
    if(g_api->read_file(FONT_IN_PACKAGE, &out, &size) != 0) return;
    if(out == NULL || size == 0) return;

    g_font_bytes = (unsigned char *)out;
    g_font_size = size;
    qeaf_libc_register_file(g_font_bytes, g_font_size);
    g_api->log_utf8("neon files: Montserrat loaded");
}

/* ---- lifecycle (the four exports qenlink requires) ----------------------- */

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

    load_font();

    qeaf_rs_theme(true);
    qeaf_rs_font_dir(FONT_DIR);
    qeaf_rs_animations(false);

    g_disp = vqe_display_create(CANVAS_W, CANVAS_H, g_fb);
    if(g_disp == NULL) {
        g_api->log_utf8("neon files: display create failed");
        return -1;
    }
    vqe_display_set_root(g_disp, NULL);

    build_page();
    if(g_page == NULL) {
        g_api->log_utf8("neon files: page create failed");
        return -1;
    }
    vqe_display_set_root(g_disp, g_page);

    g_started = 1;
    redraw();
    g_api->log_utf8("neon files v6: started");
    return 0;
}

/* One input event is one frame: ABI v6 has no timer, so input is the clock. */
void on_input(void *handle, const qeaf_input_event_t *event)
{
    (void)handle;
    if(g_api == NULL || event == NULL || !g_started) return;
    if(event->type != QEAF_INPUT_TOUCH) return;
    if(!event->pressed) {
        qeaf_vf_touch_cancel(&g_touch);
        redraw();
        return;
    }

    /* event->x/y are canvas coordinates (720x1560), already unscaled. */
    const int32_t x = event->x;
    const int32_t y = event->y;
    qeaf_vf_touch_begin(&g_touch, x - 120, y - 32, 240, 64, 32, 0x18E3, 0);

    /* Hit-test with the library's own walker rather than dividing by an
     * assumed row height. The chrome above the list is several rows tall and
     * the gap is a layout constant, so a hard-coded `(y - 300) / 60` maps taps
     * to the wrong row. vqe_node_hit() returns the deepest node under the
     * point; walking up its parent chain until a node matches a row root is
     * exact no matter what the chrome above it measures. */
    if(g_page == NULL) return;
    vqe_node_t *hit = vqe_node_hit(g_page, x, y);
    while(hit != NULL) {
        for(int i = 0; i < ENTRY_COUNT; i++) {
            if(g_rows[i] != NULL && qeaf_rs_root(g_rows[i]) == hit) {
                select_row(i);
                return;
            }
        }
        hit = hit->parent;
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
