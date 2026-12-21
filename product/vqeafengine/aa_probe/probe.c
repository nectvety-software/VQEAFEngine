/* Host probe for the anti-aliasing upgrade: qeaf_aa.h (2D canvas) and the
 * coverage rasteriser in qeaf_game3d.h. ALL PASS only if CHECKs held. */
#include <stdio.h>
#include <string.h>

#include "qeaf_api.h"
#include "qeaf_aa.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

static uint16_t g_canvas[32 * 32];
static uint16_t g_canvas2[32 * 32];

static int g_blits;
static int QEAF_APP_CALL mock_blit(int x, int y, int w, int h, int stride,
                                  const uint16_t *pixels)
{
    (void)x; (void)y; (void)w; (void)h; (void)stride; (void)pixels;
    g_blits++;
    return 0;
}

static uint32_t hash_pixels(const uint16_t *pixels, int count)
{
    uint32_t hash = 2166136261u;
    for(int i = 0; i < count; i++) {
        hash ^= pixels[i];
        hash = hash * 16777619u;
    }
    return hash;
}

#define W3D 64
#define H3D 48
static uint16_t g_color[W3D * H3D];
static qeaf_g_fix g_depth[W3D * H3D];
static uint16_t g_color_flat[W3D * H3D];
static qeaf_g_fix g_depth_flat[W3D * H3D];

static int count_colors(const uint16_t *pixels, int count, uint16_t *first,
                        uint16_t *second)
{
    uint16_t a = 0, b = 0;
    int distinct = 0;
    for(int i = 0; i < count; i++) {
        uint16_t c = pixels[i];
        if(c == 0) continue;
        if(distinct == 0) { a = c; distinct = 1; }
        else if(c != a && distinct == 1) { b = c; distinct = 2; }
        else if(c != a && c != b) distinct = 3;
    }
    if(first != NULL) *first = a;
    if(second != NULL) *second = b;
    return distinct;
}

int main(void)
{
    qeaf_aa_canvas_t canvas = qeaf_aa_canvas(g_canvas, 32, 32, 32);
    qeaf_aa_clear(&canvas, 0x0000);
    qeaf_aa_disc(&canvas, 16, 16, 8, 0xFFFF);
    int partial = 0, full = 0;
    uint16_t edge_color = 0;
    for(int y = 6; y < 27; y++) {
        for(int x = 6; x < 27; x++) {
            uint16_t c = g_canvas[y * 32 + x];
            if(c == 0) continue;
            if(c == 0xFFFF) full++;
            else {
                partial++;
                if(edge_color == 0) edge_color = c;
            }
        }
    }
    printf("aa disc center=%04X edge=%04X outside=%04X corner=%04X full=%d partial=%d\n",
           g_canvas[16 * 32 + 16], edge_color,
           g_canvas[16 * 32 + 26], g_canvas[24 * 32 + 24], full, partial);
    CHECK(g_canvas[16 * 32 + 16] == 0xFFFF);
    CHECK(edge_color != 0x0000);
    CHECK(edge_color != 0xFFFF);
    CHECK(g_canvas[16 * 32 + 26] == 0x0000);
    CHECK(g_canvas[24 * 32 + 24] == 0x0000);
    CHECK(partial > 0);

    qeaf_aa_clear(&canvas, 0x0000);
    qeaf_aa_round_rect(&canvas, 4, 4, 20, 12, 4, 0xF800);
    partial = full = 0;
    for(int y = 4; y < 16; y++) {
        for(int x = 4; x < 24; x++) {
            uint16_t c = g_canvas[y * 32 + x];
            if(c == 0) continue;
            if(c == 0xF800) full++;
            else partial++;
        }
    }
    printf("aa rect center=%04X outside=%04X full=%d partial=%d\n",
           g_canvas[10 * 32 + 14], g_canvas[0], full, partial);
    CHECK(g_canvas[10 * 32 + 14] == 0xF800);
    CHECK(g_canvas[0] == 0x0000);
    CHECK(partial > 0);

    qeaf_aa_clear(&canvas, 0x0000);
    qeaf_aa_line(&canvas, 2, 2, 29, 10, 0x07E0);
    int painted = 0;
    for(int i = 0; i < 32 * 32; i++) if(g_canvas[i] != 0) painted++;
    printf("aa line painted=%d\n", painted);
    CHECK(painted > 10);
    CHECK(painted < 120);

    qeaf_aa_canvas_t canvas2 = qeaf_aa_canvas(g_canvas2, 32, 32, 32);
    qeaf_aa_clear(&canvas2, 0x0000);
    qeaf_aa_disc(&canvas2, 16, 16, 8, 0xFFFF);
    CHECK(memcmp(g_canvas, g_canvas2, sizeof(g_canvas)) != 0); /* line vs disc */
    qeaf_aa_clear(&canvas2, 0x0000);
    qeaf_aa_disc(&canvas2, 16, 16, 8, 0xFFFF);
    qeaf_aa_clear(&canvas, 0x0000);
    qeaf_aa_disc(&canvas, 16, 16, 8, 0xFFFF);
    CHECK(memcmp(g_canvas, g_canvas2, sizeof(g_canvas)) == 0);

    qeaf_app_api_v6 api;
    memset(&api, 0, sizeof(api));
    api.blit_pixels = mock_blit;
    g_blits = 0;
    CHECK(qeaf_aa_blit(&api, &canvas, 0, 0) == 0);
    CHECK(g_blits == 1);
    CHECK(qeaf_aa_blit(NULL, &canvas, 0, 0) == -1);

    uint32_t hash = hash_pixels(g_canvas, 32 * 32);
    printf("aa hash=%08X\n", (unsigned)hash);

    /* 3D coverage rasteriser. */
    qeaf_g3_camera_t camera;
    camera.eye = qeaf_g3_vec(0, 0, 0);
    camera.yaw = 0;
    camera.pitch = 0;
    camera.fov = 192;
    camera.near_z = QEAF_G_FX(1);
    camera.far_z = QEAF_G_FX(100);
    qeaf_g3_renderer_t renderer;
    for(int i = 0; i < W3D * H3D; i++) {
        g_color[i] = 0;
        g_depth[i] = 0;
        g_color_flat[i] = 0;
        g_depth_flat[i] = 0;
    }
    CHECK(qeaf_g3_begin(&renderer, g_color, g_depth, W3D, H3D, &camera) == 0);
    renderer.aa = 1;
    CHECK(renderer.aa == 1);

    qeaf_g3_pt_t p0 = { 10, 8, 1200 };
    qeaf_g3_pt_t p1 = { 50, 12, 900 };
    qeaf_g3_pt_t p2 = { 14, 40, 1000 };
    CHECK(qeaf_g3_fill_triangle_aa(&renderer, p0, p1, p2, 0xF800) == 1);

    qeaf_g3_renderer_t flat;
    CHECK(qeaf_g3_begin(&flat, g_color_flat, g_depth_flat, W3D, H3D, &camera) == 0);
    flat.aa = 0;
    CHECK(qeaf_g3_fill_triangle(&flat, p0, p1, p2, 0xF800) == 1);

    uint16_t first = 0, second = 0;
    int aa_colors = count_colors(g_color, W3D * H3D, &first, &second);
    int flat_colors = count_colors(g_color_flat, W3D * H3D, &first, &second);
    printf("3d aa colors=%d flat colors=%d\n", aa_colors, flat_colors);
    CHECK(flat_colors == 1);
    CHECK(aa_colors > 1);

    int covered = 0;
    for(int i = 0; i < W3D * H3D; i++) if(g_depth[i] > 0) covered++;
    printf("3d covered=%d depth_center=%d\n", covered,
           (int)g_depth[24 * W3D + 24]);
    CHECK(covered > 20);
    CHECK(g_depth[24 * W3D + 24] > 0);

    /* A nearer triangle wins the depth test. */
    uint16_t before = g_color[24 * W3D + 24];
    qeaf_g3_pt_t q0 = { 20, 18, 3000 };
    qeaf_g3_pt_t q1 = { 40, 18, 3000 };
    qeaf_g3_pt_t q2 = { 24, 34, 3000 };
    (void)qeaf_g3_fill_triangle_aa(&renderer, q0, q1, q2, 0x07E0);
    printf("3d near=%04X before=%04X depth=%d\n", g_color[24 * W3D + 24],
           before, (int)g_depth[24 * W3D + 24]);
    CHECK(g_color[24 * W3D + 24] != before);
    CHECK(g_depth[24 * W3D + 24] == 3000);

    if(g_failures == 0) {
        printf("ALL PASS\n");
    } else {
        printf("FAILURES %d\n", g_failures);
    }
    return g_failures != 0;
}
