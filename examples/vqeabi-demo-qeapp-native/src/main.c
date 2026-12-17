/* VQGraphies Demo - a VQGraphies page inside a native QEAPP module (ABI v9).
 *
 * The SDK builds this project with packaging/package.json
 * "libraries": ["vqgraphies"]: it compiles the bundled VQGraphies engine,
 * QEAF components, VQEABI bridge, default lifecycle (create/start/on_input/
 * on_tick/...), the freestanding libc runtime and the embedded Montserrat
 * font into the same .qen as this file. The app only returns a descriptor
 * and builds a page in build().
 *
 * VQEABI handles touch/key input and RGB565 band blits through the host
 * table. On ABI v9 the page also asks the host broker (permission
 * net.internet) to resolve "localhost" and prints the result in the card.
 */
#include "vqeabi/vqeabi_app.h"
#include "vqeabi/vqeabi_rt.h"

#include "qeaf/qeaf.h"
#include "qeaf/qeaf_rs.h"

#include <stdio.h>
#include <string.h>

/* Embedded by the SDK from libs/vqgraphies/engine/fonts/Montserrat-Medium.ttf. */
extern const unsigned char vqeabi_font_bytes[];
extern const size_t vqeabi_font_size;

static qeaf_status_bar_t g_status;
static qeaf_card_t g_card;
static qeaf_button_t g_button;
static vqe_node_t *g_net_label;
static int32_t g_taps;
static int g_net_done;
static int g_layout_logged;

static vqeabi_bridge_t *bridge(void)
{
    return vqeabi_current_bridge();
}

static void log_line(vqeabi_bridge_t *b, const char *text)
{
    if(!b || !text) return;
    char buf[192];
    snprintf(buf, sizeof(buf), "vqg-demo: %s", text);
    vqeabi_log(b, buf);
}

/* ABI v9 host-brokered resolve; a v6-v8 host answers -1 (no table). */
static void probe_net(vqeabi_bridge_t *b)
{
    if(!b) return;
    char ip[32];
    char line[96];
    int rc = vqeabi_net_resolve(b, "localhost", ip, sizeof(ip));
    if(rc > 0) {
        snprintf(line, sizeof(line), "localhost -> %s (ABI v%u)", ip,
                 (unsigned)vqeabi_abi_version(b));
    } else {
        snprintf(line, sizeof(line), "net unavailable (%d)", rc);
    }
    g_net_done = 1;
    if(g_net_label) vqe_node_set_text(g_net_label, line);
    log_line(b, line);
    vqeabi_invalidate(b);
}

static void on_tap(void *user)
{
    (void)user;
    vqeabi_bridge_t *b = bridge();
    g_taps++;
    char buf[48];
    snprintf(buf, sizeof(buf), "taps %d", (int)g_taps);
    log_line(b, buf);
    if(b) vqeabi_invalidate(b);
}

static void on_frame(vqeabi_bridge_t *b, uint32_t dt_ms)
{
    if(!g_layout_logged && g_button.base.root && g_card.base.root) {
        g_layout_logged = 1;
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "ui card@%d,%d %dx%d button@%d,%d %dx%d arena=%u/%u",
                 (int)g_card.base.root->x, (int)g_card.base.root->y,
                 (int)g_card.base.root->w, (int)g_card.base.root->h,
                 (int)g_button.base.root->x, (int)g_button.base.root->y,
                 (int)g_button.base.root->w, (int)g_button.base.root->h,
                 (unsigned)vqeabi_rt_arena_used(),
                 (unsigned)vqeabi_rt_arena_peak());
        log_line(b, buf);
    }
    /* start() calls frame(b, 0) after the first frame; probe once there so
     * the first paint is not delayed and no tick is required. */
    if(!g_net_done && dt_ms == 0) probe_net(b);
}

static int build(vqeabi_bridge_t *b)
{
    const int32_t w = vqeabi_width(b);
    const int32_t h = vqeabi_height(b);

    qeaf_rs_theme(true);
    qeaf_rs_font_dir("engine/fonts");
    qeaf_rs_animations(false);

    vqe_node_t *page = qeaf_rs_page(w, h);
    if(!page) return -1;

    g_status = qeaf_status_bar(page, "9:41", "VQGraphies");
    qeaf_rs_navigation_bar(page, "VQGRAPHIES", "<");

    g_card = qeaf_card(page, "ABI v9 bridge");
    qeaf_rs_label(g_card.body, "VQEABI 1.0 on QEAF", 16, 0xE6E1F5);
    g_net_label = qeaf_rs_label(g_card.body, "net pending", 14, 0x9AA0B4);

    g_button = qeaf_button(page, "Tap me", QEAF_VARIANT_PRIMARY,
                           QEAF_SIZE_MD);
    qeaf_button_on_tap(&g_button, on_tap, NULL);

    qeaf_rs_label(page, "VQGraphies + QEAF + VQEABI", 13, 0x9AA0B4);

    if(vqeabi_set_root(b, page) != 0) return -1;
    return 0;
}

/* Filled at runtime: a .qen is mapped at an arbitrary address, so pointer
 * initialisers in .data would leave absolute relocations qenlink rejects. */
const vqeabi_app_t *vqeabi_app_descriptor(void)
{
    static vqeabi_app_t app;
    static int ready;
    if(!ready) {
        app.name = "vqg demo";
        app.width = VQEABI_DEFAULT_W;
        app.height = VQEABI_DEFAULT_H;
        app.font_data = vqeabi_font_bytes;
        app.font_size = vqeabi_font_size;
        app.font_name = "Montserrat-Medium.ttf";
        app.font_package_path = NULL;
        app.build = build;
        app.event = NULL;
        app.frame = on_frame;
        ready = 1;
    }
    return &app;
}
