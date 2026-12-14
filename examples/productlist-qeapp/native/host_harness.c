/* Host harness: runs the sample's real code against a recording API table.
 *
 * This does not test the runtime — it tests what the sample actually does:
 * how many rows ui_image blits, where the cart badges land, and whether a tap
 * inside a hit box increments the right counter. The vision/machine layer is
 * simulated by recording every call, which is enough to catch a wrong blit
 * count or an off-by-one in the hit boxes.
 *
 * Build (host gcc/clang, not freestanding):
 *   cc -I framework/application_api -I examples/productlist-qeapp/src \
 *      examples/productlist-qeapp/native/host_harness.c \
 *      examples/productlist-qeapp/src/ui_design.c \
 *      examples/productlist-qeapp/src/main.c -o harness
 */
#include <stdio.h>
#include <string.h>

#include "qeaf_api.h"
#include "qeaf_native_abi.h"
#include "ui_design.h"

/* ---- recording API ------------------------------------------------------ */

static int g_blits;
static int g_blit_x[4096], g_blit_y[4096], g_blit_w[4096], g_blit_h[4096];
static int g_rounded;
static int g_round_x[2048], g_round_y[2048], g_round_w[2048], g_round_h[2048];
static uint16_t g_round_colour[2048];
static int g_pixels_written;
static uint16_t g_pixel_at[1560][720];

static int QEAF_APP_CALL rec_fill(int x, int y, int w, int h, int radius, uint16_t colour)
{
    int r, c;
    if(g_rounded < 2048) {
        g_round_x[g_rounded] = x;
        g_round_y[g_rounded] = y;
        g_round_w[g_rounded] = w;
        g_round_h[g_rounded] = h;
        g_round_colour[g_rounded] = colour;
        g_rounded++;
    }
    for(r = y; r < y + h && r < 1560; r++)
        for(c = x; c < x + w && c < 720; c++)
            if(r >= 0 && c >= 0) { g_pixel_at[r][c] = colour; g_pixels_written++; }
    return 0;
}

static int QEAF_APP_CALL rec_blit(int x, int y, int w, int h, int stride, const uint16_t *px)
{
    int r, c;
    if(g_blits < 4096) {
        g_blit_x[g_blits] = x;
        g_blit_y[g_blits] = y;
        g_blit_w[g_blits] = w;
        g_blit_h[g_blits] = h;
        g_blits++;
    }
    for(r = 0; r < h; r++)
        for(c = 0; c < w; c++) {
            int dy = y + r, dx = x + c;
            if(dy >= 0 && dy < 1560 && dx >= 0 && dx < 720) {
                g_pixel_at[dy][dx] = px[r * stride + c];
                g_pixels_written++;
            }
        }
    return 0;
}

static int QEAF_APP_CALL rec_measure(const char *text, uint32_t size, qeaf_text_metrics_t *out)
{
    int len = 0;
    while(text != NULL && text[len] != 0) len++;
    if(out != NULL) {
        out->width = len * (int)size / 2;
        out->height = (int)size;
    }
    return 0;
}

static int QEAF_APP_CALL rec_text_ex(int x, int y, const char *utf8, uint32_t size,
                       uint32_t weight, uint16_t fg, uint16_t bg)
{
    (void)x; (void)y; (void)utf8; (void)size; (void)weight; (void)fg; (void)bg;
    return 0;
}

static int QEAF_APP_CALL rec_draw_text(int x, int y, const char *text)
{
    (void)x; (void)y; (void)text;
    return 0;
}

static int QEAF_APP_CALL rec_draw_text_weighted(int x, int y, const char *text, uint32_t weight)
{
    (void)x; (void)y; (void)text; (void)weight;
    return 0;
}

static int QEAF_APP_CALL rec_permission(const char *p) { (void)p; return 0; }
static int QEAF_APP_CALL rec_read_file(const char *p, void **o, size_t *s)
{
    (void)p; (void)o; (void)s;
    return -1;
}
static void QEAF_APP_CALL rec_log(const char *message) { (void)message; }
static void QEAF_APP_CALL rec_free(void *p) { (void)p; }
static int QEAF_APP_CALL rec_read_part(const char *p, uint32_t o, size_t s, void *b)
{
    (void)p; (void)o; (void)s; (void)b;
    return -1;
}
static int QEAF_APP_CALL rec_split(int x, int y, int w, int h, uint32_t axis,
                     const uint32_t *weights, uint32_t n, uint32_t gap,
                     qeaf_rect_t *out)
{
    (void)x; (void)y; (void)w; (void)h; (void)axis;
    (void)weights; (void)n; (void)gap; (void)out;
    return 0;
}
static int QEAF_APP_CALL rec_elevation(int x, int y, int w, int h, int radius, uint32_t level)
{
    (void)x; (void)y; (void)w; (void)h; (void)radius; (void)level;
    return 0;
}

static qeaf_app_api_v6 g_api;

static void api_init(void)
{
    memset(&g_api, 0, sizeof(g_api));
    g_api.size = (uint32_t)sizeof(g_api);
    g_api.abi_version = VQEAF_APP_API_V6_VERSION;
    g_api.log_utf8 = rec_log;
    g_api.draw_text = rec_draw_text;
    g_api.request_permission = rec_permission;
    g_api.read_file = rec_read_file;
    g_api.free = rec_free;
    g_api.blit_pixels = rec_blit;
    g_api.read_file_part = rec_read_part;
    g_api.draw_text_weighted = rec_draw_text_weighted;
    g_api.layout_split_weighted = rec_split;
    g_api.measure_text = rec_measure;
    g_api.draw_text_ex = rec_text_ex;
    g_api.fill_rounded_rect = rec_fill;
    g_api.draw_elevation = rec_elevation;
}

/* Lifecycle the module exports. */
void *create(const qeaf_app_api_v6 *api);
int start(void *h);
int pause(void *h);
int resume(void *h);
int stop(void *h);
void destroy(void *h);
void on_input(void *h, const qeaf_input_event_t *event);

static int g_failures;

static void check(int condition, const char *what)
{
    printf("%s %s\n", condition ? "PASS" : "FAIL", what);
    if(!condition) g_failures++;
}

int main(void)
{
    void *handle;
    qeaf_input_event_t touch;
    int i, total_before;

    api_init();
    handle = create(&g_api);
    check(handle != NULL, "create returns a handle");
    check(start(handle) == 0, "start succeeds");

    /* The design must have painted something. */
    check(g_rounded > 0, "painted rounded surfaces");
    check(g_blits > 0, "ui_image blitted pixels");

    /* Five thumbnails, each 72x72 logical px -> 144x144 on the 2x canvas.
     * Every row of every thumbnail is one blit, so exactly 5*144 rows. */
    {
        int rows = 0;
        for(i = 0; i < g_blits; i++) {
            if(g_blit_h[i] == 1) rows++;
        }
        printf("  blits=%d (single-row blits=%d), rounded fills=%d, pixels=%d\n",
               g_blits, rows, g_rounded, g_pixels_written);
        check(rows == 5 * 144, "five 144px thumbnails blitted row by row");
    }

    /* Thumbnail colours must actually differ from the screen background,
     * which is what separates a real image from the old placeholder rect. */
    {
        uint16_t screen_bg = g_pixel_at[774][4];   /* y=387*2, x=2*2 */
        uint16_t thumb = g_pixel_at[400][60];      /* inside Image1 */
        printf("  screen bg=%04x first thumb=%04x\n", screen_bg, thumb);
        check(thumb != screen_bg, "thumbnail pixels differ from the background");
    }

    /* A thumbnail's corner must be background, its centre an image colour:
     * that is the rounded clip working, not just a rectangle. */
    {
        uint16_t corner = g_pixel_at[368][56];   /* Image1 top-left corner */
        uint16_t centre = g_pixel_at[440][140];  /* Image1 centre */
        printf("  corner=%04x centre=%04x\n", corner, centre);
        check(corner != centre, "thumbnail corner is clipped away");
    }

    /* Cart badges: the seeded counts (2,0,5,1,4) decide which render. */
    {
        int drawn = 0;
        for(i = 0; i < g_rounded; i++) {
            /* Badge is a 20x20 rounded fill near the top-right of a cart. */
            if(g_round_w[i] == 40 && g_round_h[i] == 40 &&
               g_round_colour[i] != 0x0000)
                drawn++;
        }
        printf("  badge fills=%d\n", drawn);
        check(drawn >= 4, "badges drawn for non-zero carts");
    }

    /* Tapping inside the first hit box increments exactly that counter. */
    total_before = vqeaf_cart_count[0];
    memset(&touch, 0, sizeof(touch));
    touch.type = QEAF_INPUT_TOUCH;
    touch.pressed = 1;
    touch.x = 560;    /* inside CartButton1 */
    touch.y = 420;
    on_input(handle, &touch);
    check(vqeaf_cart_count[0] == total_before + 1, "tap increments cart 1");

    /* A tap outside every hit box must change nothing. */
    total_before = vqeaf_cart_count[0];
    touch.x = 40;
    touch.y = 420;
    on_input(handle, &touch);
    check(vqeaf_cart_count[0] == total_before, "tap outside changes nothing");

    /* Only one counter moved, so the hit boxes do not overlap. */
    check(vqeaf_cart_count[1] == 0 && vqeaf_cart_count[2] == 5 &&
          vqeaf_cart_count[3] == 1 && vqeaf_cart_count[4] == 4,
          "other carts untouched");

    /* Counts saturate at 99 instead of wrapping the two-digit buffer. */
    {
        int guard = 0;
        while(vqeaf_cart_count[2] < 99 && guard++ < 200) {
            touch.x = 560;
            touch.y = 850;
            on_input(handle, &touch);
        }
        check(vqeaf_cart_count[2] == 99, "count saturates at 99");
        touch.x = 560;
        touch.y = 850;
        on_input(handle, &touch);
        check(vqeaf_cart_count[2] == 99, "count stays at 99");
    }

    check(stop(handle) == 0, "stop succeeds");
    destroy(handle);
    printf("\n%s (%d failures)\n", g_failures == 0 ? "HARNESS OK" : "HARNESS FAILED",
           g_failures);
    return g_failures != 0;
}
