/* Hello VQGraphies QEAPP - a VQGraphies page on QEAF ABI v9.
 *
 * packaging/package.json requests "libraries": ["vqgraphies"], so `qeaf build`
 * links the bundled VQGraphies engine, QEAF components, VQEABI bridge, default
 * lifecycle, freestanding libc and the embedded Montserrat font into the
 * module. Edit build() to design the page with the QEAF components; the bridge
 * handles touch, keys, on_tick frames and the RGB565 band handoff.
 */
#include "vqeabi/vqeabi_app.h"
#include "qeaf/qeaf.h"
#include "qeaf/qeaf_rs.h"

extern const unsigned char vqeabi_font_bytes[];
extern const size_t vqeabi_font_size;

static qeaf_status_bar_t g_status;
static qeaf_card_t g_card;
static qeaf_button_t g_button;

static vqeabi_bridge_t *bridge(void)
{
    return vqeabi_current_bridge();
}

static void on_tap(void *user)
{
    (void)user;
    vqeabi_bridge_t *b = bridge();
    if(!b) return;
    vqeabi_log(b, "hello-vqg: tap");
    vqeabi_invalidate(b);
}

static int build(vqeabi_bridge_t *b)
{
    qeaf_rs_theme(true);
    qeaf_rs_font_dir("engine/fonts");
    qeaf_rs_animations(false);

    vqe_node_t *page = qeaf_rs_page(vqeabi_width(b), vqeabi_height(b));
    if(!page) return -1;

    g_status = qeaf_status_bar(page, "9:41", "VQGraphies");
    qeaf_rs_navigation_bar(page, "HELLO VQGRAPHIES", "<");

    g_card = qeaf_card(page, "VQEABI");
    qeaf_rs_label(g_card.body, "Your page is drawn by VQGraphies.", 16, 0xE6E1F5);
    qeaf_rs_label(g_card.body, "Edit build() in src/main.c", 13, 0x9AA0B4);

    g_button = qeaf_button(page, "Tap me", QEAF_VARIANT_PRIMARY,
                           QEAF_SIZE_MD);
    qeaf_button_on_tap(&g_button, on_tap, NULL);

    return vqeabi_set_root(b, page);
}

const vqeabi_app_t *vqeabi_app_descriptor(void)
{
    static vqeabi_app_t app;
    static int ready;
    if(!ready) {
        app.name = "hello-vqg";
        app.width = VQEABI_DEFAULT_W;
        app.height = VQEABI_DEFAULT_H;
        app.font_data = vqeabi_font_bytes;
        app.font_size = vqeabi_font_size;
        app.font_name = "Montserrat-Medium.ttf";
        app.font_package_path = NULL;
        app.build = build;
        app.event = NULL;
        app.frame = NULL;
        ready = 1;
    }
    return &app;
}
