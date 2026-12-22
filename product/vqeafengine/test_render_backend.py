"""Host-side tests for framework/render: qeaf_render.h, backend_soft, backend_gpu.

The render interface is only useful if the software backend is a *transparent*
wrapper around qeaf_game3d.h. A picture test cannot prove that, so the harness
compares the buffers underneath:

  * soft mesh drawing through backend_soft is byte-identical (colour and depth)
    to calling qeaf_g3_begin/qeaf_g3_draw_mesh directly with the same camera,
    mesh and model matrix;
  * end_frame's upscale is checked against an independently written
    nearest-neighbour reference, and the blit count proves every row reached
    blit_pixels;
  * a U16-depth target (the fps-shooter sector path) accepts direct drawing but
    refuses the mesh path with QEAF_RENDER_UNSUPPORTED instead of corrupting it;
  * mesh/texture pools recycle handles and report QEAF_RENDER_NO_MEMORY when
    full (a .qen has no heap, so this is the whole lifetime story);
  * the GPU stub answers every entry point with a clean error when the OS has
    no qeaf_gpu_api, target() is NULL, and repeated init/shutdown never crashes
    or accumulates state.

The header probe is compiled freestanding for both shipped targets with
-Werror, and its object must have no undefined symbol: the same gate
qenlink applies to a real .qen.
"""
from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
API_DIR = REPO / "framework" / "application_api"
RENDER_DIR = REPO / "framework" / "render"

HOST_TEST_C = r"""
/* Host harness for qeaf_render.h + backend_soft.h + backend_gpu.h. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "qeaf_api.h"
#include "qeaf_game.h"
#include "qeaf_game3d.h"
#include "qeaf_render.h"
#include "backend_soft.h"
#include "backend_gpu.h"

static int g_failures;

#define CHECK(cond) do {                                                      \
    if(!(cond)) {                                                             \
        printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

#define CHECK_EQ(actual, expected) do {                                       \
    long long a_ = (long long)(actual);                                       \
    long long e_ = (long long)(expected);                                     \
    if(a_ != e_) {                                                           \
        printf("FAIL %s:%d  %s == %lld, expected %lld\n",                     \
               __FILE__, __LINE__, #actual, a_, e_);                          \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

#define W 64
#define H 48
#define SCALE 2
#define OUT_W (W * SCALE)
#define OUT_H (H * SCALE)
#define CANVAS_W (OUT_W + 8)
#define CANVAS_H (OUT_H + 8)

static uint16_t g_color[W * H];
static qeaf_g_fix g_depth_q16[W * H];
static uint16_t g_depth_u16[W * H];
static uint16_t g_row[SCALE * W * SCALE];
static uint16_t g_canvas[CANVAS_W * CANVAS_H];
static int g_blits;

static int QEAF_APP_CALL mock_blit(int x, int y, int w, int h, int stride,
                                  const uint16_t *rgb565)
{
    if(rgb565 == NULL || w <= 0 || h <= 0 || stride < w) return -1;
    for(int32_t row = 0; row < h; row++) {
        int32_t cy = y + row;
        if(cy < 0 || cy >= CANVAS_H) continue;
        for(int32_t col = 0; col < w; col++) {
            int32_t cx = x + col;
            if(cx < 0 || cx >= CANVAS_W) continue;
            g_canvas[cy * CANVAS_W + cx] = rgb565[row * stride + col];
        }
    }
    g_blits++;
    return 0;
}

static qeaf_app_api_v6 g_api;

static void api_init(void)
{
    memset(&g_api, 0, sizeof(g_api));
    g_api.size = (uint32_t)sizeof(g_api);
    g_api.abi_version = VQEAF_APP_API_V6_VERSION;
    g_api.blit_pixels = mock_blit;
}

static qeaf_render_camera camera_at(int32_t x, int32_t y, int32_t z)
{
    qeaf_render_camera cam;
    cam.eye.x = x;
    cam.eye.y = y;
    cam.eye.z = z;
    cam.yaw = 0;
    cam.pitch = 0;
    cam.fov = 192;
    cam.near_z = QEAF_G_FX(1);
    cam.far_z = QEAF_G_FX(100);
    return cam;
}

static qeaf_g3_camera_t g3_camera_at(int32_t x, int32_t y, int32_t z)
{
    qeaf_g3_camera_t cam;
    cam.eye = qeaf_g3_vec(x, y, z);
    cam.yaw = 0;
    cam.pitch = 0;
    cam.fov = 192;
    cam.near_z = QEAF_G_FX(1);
    cam.far_z = QEAF_G_FX(100);
    return cam;
}

/* ---- software presentation keeps the old upscale ----------------------- */
static void test_soft_present(void)
{
    memset(g_canvas, 0, sizeof(g_canvas));
    g_blits = 0;
    for(int32_t y = 0; y < H; y++)
        for(int32_t x = 0; x < W; x++)
            g_color[y * W + x] = (uint16_t)(x * 3 + y * 7 + 1);

    qeaf_soft_backend soft;
    memset(&soft, 0, sizeof(soft));
    soft.api = &g_api;
    soft.color = g_color;
    soft.depth_format = QEAF_RENDER_DEPTH_NONE;
    soft.present_row = g_row;
    soft.scale = SCALE;

    qeaf_render_backend backend;
    qeaf_soft_backend_make(&backend);
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_OK);
    qeaf_render_camera cam = camera_at(0, 0, 0);
    CHECK_EQ(backend.begin_frame(&soft, &cam), QEAF_RENDER_OK);
    qeaf_render_target *target = backend.target(&soft);
    CHECK(target != NULL);
    if(target != NULL) {
        CHECK_EQ(target->width, W);
        CHECK_EQ(target->height, H);
        CHECK_EQ(target->depth_format, QEAF_RENDER_DEPTH_NONE);
    }
    CHECK_EQ(backend.end_frame(&soft, 5, 3), QEAF_RENDER_OK);
    CHECK_EQ(g_blits, H);
    CHECK(backend.target(&soft) == NULL);   /* frame closed */

    int32_t mismatches = 0;
    for(int32_t cy = 0; cy < OUT_H; cy++) {
        for(int32_t cx = 0; cx < OUT_W; cx++) {
            uint16_t expected = g_color[(cy / SCALE) * W + (cx / SCALE)];
            if(g_canvas[(3 + cy) * CANVAS_W + (5 + cx)] != expected)
                mismatches++;
        }
    }
    CHECK_EQ(mismatches, 0);
    backend.shutdown(&soft);
}

/* ---- soft mesh path is byte-identical to qeaf_game3d ------------------- */
static void test_soft_mesh_parity(void)
{
    static const qeaf_g3_vertex_t vertices[4] = {
        { { -QEAF_G_FX(2), -QEAF_G_FX(2), QEAF_G_FX(4) }, 0xF800 },
        { {  QEAF_G_FX(2), -QEAF_G_FX(2), QEAF_G_FX(4) }, 0x07E0 },
        { {  QEAF_G_FX(2),  QEAF_G_FX(2), QEAF_G_FX(4) }, 0x001F },
        { { -QEAF_G_FX(2),  QEAF_G_FX(2), QEAF_G_FX(4) }, 0xFFE0 },
    };
    static const uint16_t indices[6] = { 0, 1, 2, 0, 2, 3 };

    memset(g_color, 0, sizeof(g_color));
    memset(g_depth_q16, 0, sizeof(g_depth_q16));

    qeaf_soft_backend soft;
    memset(&soft, 0, sizeof(soft));
    soft.api = &g_api;
    soft.color = g_color;
    soft.depth = g_depth_q16;
    soft.depth_format = QEAF_RENDER_DEPTH_Q16;
    soft.present_row = g_row;
    soft.scale = SCALE;

    qeaf_render_backend backend;
    qeaf_soft_backend_make(&backend);
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_OK);
    qeaf_render_camera cam = camera_at(0, 0, -QEAF_G_FX(3));
    CHECK_EQ(backend.begin_frame(&soft, &cam), QEAF_RENDER_OK);

    qeaf_render_target *target = backend.target(&soft);
    CHECK(target != NULL);
    CHECK(qeaf_render_depth_q16(target) != NULL);
    CHECK(qeaf_render_depth_u16(target) == NULL);

    qeaf_mesh_desc desc;
    desc.vertices = vertices;
    desc.vertex_count = 4;
    desc.indices = indices;
    desc.index_count = 6;
    desc.stride = QEAF_SOFT_VERTEX_STRIDE;
    qeaf_mesh mesh;
    CHECK_EQ(backend.create_mesh(&soft, &desc, &mesh), QEAF_RENDER_OK);
    CHECK(mesh.id != 0);

    qeaf_g3_mat4 model3 = qeaf_g3_mat_translate(QEAF_G_FX(1), 0, 0);
    qeaf_mat4 model;
    for(int32_t i = 0; i < 16; i++) model.m[i] = model3.m[i];
    CHECK_EQ(backend.draw_mesh(&soft, mesh, NULL, &model), QEAF_RENDER_OK);

    /* Reference: the untouched qeaf_game3d rasterizer. */
    uint16_t ref_color[W * H];
    qeaf_g_fix ref_depth[W * H];
    memset(ref_color, 0, sizeof(ref_color));
    memset(ref_depth, 0, sizeof(ref_depth));
    qeaf_g3_renderer_t renderer;
    qeaf_g3_camera_t gcam = g3_camera_at(0, 0, -QEAF_G_FX(3));
    CHECK_EQ(qeaf_g3_begin(&renderer, ref_color, ref_depth, W, H, &gcam), 0);
    qeaf_g3_tri_t tris[2] = { { 0, 1, 2 }, { 0, 2, 3 } };
    qeaf_g3_mesh_t gmesh;
    gmesh.vertices = vertices;
    gmesh.triangles = tris;
    gmesh.vertex_count = 4;
    gmesh.triangle_count = 2;
    qeaf_g3_draw_mesh(&renderer, &gmesh, model3);

    CHECK(renderer.triangles > 0);
    CHECK(memcmp(g_color, ref_color, sizeof(g_color)) == 0);
    CHECK(memcmp(g_depth_q16, ref_depth, sizeof(g_depth_q16)) == 0);

    backend.destroy_mesh(&soft, mesh);
    backend.shutdown(&soft);
}

/* ---- U16 target: direct drawing works, meshes fail cleanly ------------- */
static void test_soft_u16_mesh_unsupported(void)
{
    static const qeaf_g3_vertex_t vertices[3] = {
        { { 0, 0, QEAF_G_FX(4) }, 0xF800 },
        { { QEAF_G_FX(1), 0, QEAF_G_FX(4) }, 0x07E0 },
        { { 0, QEAF_G_FX(1), QEAF_G_FX(4) }, 0x001F },
    };
    static const uint16_t indices[3] = { 0, 1, 2 };

    memset(g_color, 0, sizeof(g_color));
    memset(g_depth_u16, 0, sizeof(g_depth_u16));

    qeaf_soft_backend soft;
    memset(&soft, 0, sizeof(soft));
    soft.api = &g_api;
    soft.color = g_color;
    soft.depth = g_depth_u16;
    soft.depth_format = QEAF_RENDER_DEPTH_U16;
    soft.present_row = g_row;
    soft.scale = SCALE;

    qeaf_render_backend backend;
    qeaf_soft_backend_make(&backend);
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_OK);
    qeaf_render_camera cam = camera_at(0, 0, -QEAF_G_FX(3));
    CHECK_EQ(backend.begin_frame(&soft, &cam), QEAF_RENDER_OK);
    qeaf_render_target *target = backend.target(&soft);
    CHECK(target != NULL);
    CHECK(qeaf_render_depth_u16(target) != NULL);
    CHECK(qeaf_render_depth_q16(target) == NULL);

    qeaf_mesh_desc desc;
    desc.vertices = vertices;
    desc.vertex_count = 3;
    desc.indices = indices;
    desc.index_count = 3;
    desc.stride = QEAF_SOFT_VERTEX_STRIDE;
    qeaf_mesh mesh;
    CHECK_EQ(backend.create_mesh(&soft, &desc, &mesh), QEAF_RENDER_OK);
    CHECK_EQ(backend.draw_mesh(&soft, mesh, NULL, NULL),
             QEAF_RENDER_UNSUPPORTED);
    CHECK_EQ(backend.end_frame(&soft, 0, 0), QEAF_RENDER_OK);
    backend.shutdown(&soft);
}

/* ---- fixed pools: handles recycle, full pool is a clean error ---------- */
static void test_soft_pools(void)
{
    static const qeaf_g3_vertex_t vertices[3] = {
        { { 0, 0, QEAF_G_FX(4) }, 0xF800 },
        { { QEAF_G_FX(1), 0, QEAF_G_FX(4) }, 0x07E0 },
        { { 0, QEAF_G_FX(1), QEAF_G_FX(4) }, 0x001F },
    };
    static const uint16_t indices[3] = { 0, 1, 2 };
    static const uint16_t pixel[1] = { 0xF800 };

    qeaf_soft_backend soft;
    memset(&soft, 0, sizeof(soft));
    soft.api = &g_api;
    soft.color = g_color;
    soft.depth_format = QEAF_RENDER_DEPTH_NONE;
    soft.present_row = g_row;
    soft.scale = 1;

    qeaf_render_backend backend;
    qeaf_soft_backend_make(&backend);
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_OK);

    qeaf_mesh_desc desc;
    desc.vertices = vertices;
    desc.vertex_count = 3;
    desc.indices = indices;
    desc.index_count = 3;
    desc.stride = QEAF_SOFT_VERTEX_STRIDE;
    qeaf_mesh meshes[QEAF_SOFT_MAX_MESHES];
    for(int32_t i = 0; i < QEAF_SOFT_MAX_MESHES; i++)
        CHECK_EQ(backend.create_mesh(&soft, &desc, &meshes[i]), QEAF_RENDER_OK);
    qeaf_mesh overflow;
    CHECK_EQ(backend.create_mesh(&soft, &desc, &overflow),
             QEAF_RENDER_NO_MEMORY);
    backend.destroy_mesh(&soft, meshes[0]);
    CHECK_EQ(backend.create_mesh(&soft, &desc, &overflow), QEAF_RENDER_OK);

    qeaf_texture_desc tex_desc;
    tex_desc.rgb565 = pixel;
    tex_desc.width = 1;
    tex_desc.height = 1;
    tex_desc.mipmaps = 0;
    qeaf_texture textures[QEAF_SOFT_MAX_TEXTURES];
    for(int32_t i = 0; i < QEAF_SOFT_MAX_TEXTURES; i++)
        CHECK_EQ(backend.create_texture(&soft, &tex_desc, &textures[i]),
                 QEAF_RENDER_OK);
    qeaf_texture tex_overflow;
    CHECK_EQ(backend.create_texture(&soft, &tex_desc, &tex_overflow),
             QEAF_RENDER_NO_MEMORY);
    backend.destroy_texture(&soft, textures[0]);
    CHECK_EQ(backend.create_texture(&soft, &tex_desc, &tex_overflow),
             QEAF_RENDER_OK);
    backend.shutdown(&soft);
}

/* ---- malformed calls are rejected, never dereferenced ----------------- */
/* ---- sprite batching, atlas, tilemap and viewport ---------------------- */
static void test_soft_batches(void)
{
    static const uint16_t atlas[16] = {
        0xF800, 0xF800, 0x07E0, 0x07E0,
        0xF800, 0xF800, 0x07E0, 0x07E0,
        0x001F, 0x001F, 0xFFE0, 0xFFE0,
        0x001F, 0x001F, 0xFFE0, 0xFFE0,
    };
    static const uint16_t tiles[4] = { 0, 3, 1, 2 };

    memset(g_color, 0, sizeof(g_color));
    qeaf_soft_backend soft;
    memset(&soft, 0, sizeof(soft));
    soft.api = &g_api;
    soft.color = g_color;
    soft.depth_format = QEAF_RENDER_DEPTH_NONE;
    soft.present_row = g_row;
    soft.scale = 1;
    qeaf_render_backend backend;
    qeaf_soft_backend_make(&backend);
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_OK);
    CHECK((backend.capabilities(&soft) & QEAF_RENDER_CAP_CPU) != 0u);
    CHECK((backend.capabilities(&soft) & QEAF_RENDER_CAP_TILEMAP) != 0u);

    qeaf_render_camera cam = camera_at(0, 0, 0);
    CHECK_EQ(backend.begin_frame(&soft, &cam), QEAF_RENDER_OK);

    qeaf_texture_desc texture_desc;
    texture_desc.rgb565 = atlas;
    texture_desc.width = 4;
    texture_desc.height = 4;
    texture_desc.mipmaps = 0;
    qeaf_texture texture;
    CHECK_EQ(backend.create_texture(&soft, &texture_desc, &texture),
             QEAF_RENDER_OK);

    qeaf_render_viewport_t viewport = { 8, 8, 16, 16 };
    CHECK_EQ(backend.set_viewport(&soft, viewport), QEAF_RENDER_OK);
    qeaf_sprite_t sprite;
    sprite.x = 4;
    sprite.y = 4;
    sprite.w = 32;
    sprite.h = 32;
    sprite.u0 = 0;
    sprite.v0 = 0;
    sprite.u1 = 256;
    sprite.v1 = 256;
    sprite.color = 0xFFFF;
    sprite.alpha = 255;
    sprite.texture = texture;
    CHECK_EQ(backend.draw_sprites(&soft, &sprite, 1), QEAF_RENDER_OK);
    printf("sprite in=%04X/%04X out=%04X\n", g_color[10 * W + 10],
           g_color[21 * W + 21], g_color[4 * W + 4]);
    CHECK_EQ(g_color[10 * W + 10], 0xF800);
    CHECK_EQ(g_color[21 * W + 21], 0xFFE0);
    CHECK_EQ(g_color[4 * W + 4], 0x0000);
    qeaf_render_stats_t stats = backend.stats(&soft);
    printf("stats sprites=%u draws=%u\n", (unsigned)stats.sprites,
           (unsigned)stats.draw_calls);
    CHECK_EQ(stats.sprites, 1);
    CHECK_EQ(stats.draw_calls, 1);

    qeaf_render_viewport_t full = { 0, 0, W, H };
    CHECK_EQ(backend.set_viewport(&soft, full), QEAF_RENDER_OK);
    qeaf_tilemap_t map;
    map.texture = texture;
    map.x = 32;
    map.y = 0;
    map.tile_w = 2;
    map.tile_h = 2;
    map.atlas_columns = 2;
    map.map_columns = 2;
    map.count = 4;
    map.tiles = tiles;
    map.color = 0xFFFF;
    CHECK_EQ(backend.draw_tilemap(&soft, &map), QEAF_RENDER_OK);
    printf("tilemap t0=%04X t3=%04X tiles=%u\n", g_color[1 * W + 33],
           g_color[1 * W + 35], (unsigned)backend.stats(&soft).tiles);
    CHECK_EQ(g_color[1 * W + 33], 0xF800);
    CHECK_EQ(g_color[1 * W + 35], 0xFFE0);
    CHECK_EQ(backend.stats(&soft).tiles, 4);
    CHECK_EQ(backend.end_frame(&soft, 0, 0), QEAF_RENDER_OK);
    backend.shutdown(&soft);
}

static void test_soft_rejects_bad_args(void)
{
    qeaf_soft_backend soft;
    memset(&soft, 0, sizeof(soft));
    qeaf_render_backend backend;
    qeaf_soft_backend_make(&backend);

    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_BAD_ARG);   /* no colour */
    soft.color = g_color;
    soft.present_row = g_row;
    soft.scale = 0;
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_BAD_ARG);
    soft.scale = 1;
    soft.depth_format = QEAF_RENDER_DEPTH_Q16;
    soft.depth = NULL;
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_BAD_ARG);
    soft.depth_format = QEAF_RENDER_DEPTH_NONE;
    CHECK_EQ(backend.init(&soft, 0, H), QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.init(NULL, W, H), QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.init(&soft, W, H), QEAF_RENDER_OK);

    qeaf_mesh none;
    none.id = 0;
    CHECK_EQ(backend.draw_mesh(&soft, none, NULL, NULL), QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.end_frame(&soft, 0, 0), QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.begin_frame(&soft, NULL), QEAF_RENDER_BAD_ARG);
    backend.shutdown(&soft);
}

/* ---- GPU adapter: clean unsupported, no crash, no state ---------------- */
static void test_gpu_stub(void)
{
    qeaf_gpu_backend gpu;
    memset(&gpu, 0, sizeof(gpu));
    qeaf_render_backend backend;
    qeaf_gpu_backend_make(&backend);

    CHECK(backend.name != NULL);
    CHECK(qeaf_render_supports(&backend));
    CHECK(!qeaf_gpu_backend_available(&gpu));
    printf("gpu caps=%u available=%d\n", (unsigned)backend.capabilities(&gpu),
           qeaf_gpu_backend_available(&gpu));
    CHECK_EQ(backend.capabilities(&gpu), 0u);
    CHECK(strcmp(qeaf_render_error_name(QEAF_RENDER_UNSUPPORTED),
                 "unsupported") == 0);

    CHECK_EQ(backend.init(&gpu, W, H), QEAF_RENDER_UNSUPPORTED);
    qeaf_render_camera cam = camera_at(0, 0, 0);
    CHECK_EQ(backend.begin_frame(&gpu, &cam), QEAF_RENDER_UNSUPPORTED);
    CHECK(backend.target(&gpu) == NULL);

    qeaf_mesh mesh;
    mesh.id = 0;
    qeaf_mat4 model;
    memset(&model, 0, sizeof(model));
    CHECK_EQ(backend.draw_mesh(&gpu, mesh, NULL, &model),
             QEAF_RENDER_UNSUPPORTED);
    CHECK_EQ(backend.end_frame(&gpu, 0, 0), QEAF_RENDER_UNSUPPORTED);

    qeaf_mesh_desc mesh_desc;
    memset(&mesh_desc, 0, sizeof(mesh_desc));
    qeaf_mesh out_mesh;
    out_mesh.id = 7;
    CHECK_EQ(backend.create_mesh(&gpu, NULL, &out_mesh), QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.create_mesh(&gpu, &mesh_desc, &out_mesh),
             QEAF_RENDER_UNSUPPORTED);
    CHECK_EQ(out_mesh.id, 0);

    qeaf_texture_desc tex_desc;
    memset(&tex_desc, 0, sizeof(tex_desc));
    qeaf_texture out_tex;
    out_tex.id = 7;
    CHECK_EQ(backend.create_texture(&gpu, NULL, &out_tex),
             QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.create_texture(&gpu, &tex_desc, &out_tex),
             QEAF_RENDER_UNSUPPORTED);
    CHECK_EQ(out_tex.id, 0);

    backend.destroy_mesh(&gpu, mesh);
    backend.destroy_texture(&gpu, out_tex);
    backend.shutdown(&gpu);
    CHECK_EQ(gpu.width, 0);
    CHECK_EQ(gpu.height, 0);

    /* No allocation exists, so a thousand cycles can only prove the stub
     * keeps no state and never faults; that is exactly the leak contract. */
    for(int32_t i = 0; i < 1000; i++) {
        CHECK_EQ(backend.init(&gpu, W, H), QEAF_RENDER_UNSUPPORTED);
        backend.shutdown(&gpu);
    }
    CHECK_EQ(backend.init(NULL, W, H), QEAF_RENDER_BAD_ARG);
    CHECK_EQ(backend.begin_frame(&gpu, NULL), QEAF_RENDER_BAD_ARG);
}

int main(void)
{
    api_init();
    test_soft_present();
    test_soft_mesh_parity();
    test_soft_u16_mesh_unsupported();
    test_soft_pools();
    test_soft_batches();
    test_soft_rejects_bad_args();
    test_gpu_stub();
    if(g_failures != 0) {
        printf("%d render backend assertion(s) failed\n", g_failures);
        return 1;
    }
    printf("render backend: all assertions passed\n");
    return 0;
}
"""

FREESTANDING_PROBE = r"""
#include "qeaf_render.h"
#include "backend_soft.h"
#include "backend_gpu.h"

int probe(void);

int probe(void)
{
    qeaf_soft_backend soft;
    qeaf_gpu_backend gpu;
    qeaf_render_backend backend;
    (void)soft;
    (void)gpu;
    qeaf_soft_backend_make(&backend);
    qeaf_gpu_backend_make(&backend);
    return qeaf_render_supports(&backend);
}
"""


def find_toolchain() -> tuple[Path, list[Path]]:
    """(zig.exe, include dirs), mirroring test_game3d.py."""
    import importlib.util

    resolver = REPO / "sdk" / "compiler" / "toolchain.py"
    if resolver.is_file():
        spec = importlib.util.spec_from_file_location("qeaf_toolchain", resolver)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        zig = module.find_zig(required=False)
        if zig and API_DIR.is_dir() and RENDER_DIR.is_dir():
            return Path(zig), [API_DIR, RENDER_DIR]
    raise SystemExit(
        "no SDK toolchain found: run `python sdk/cli/qeaf.py toolchain install`")


class RenderBackendTests(unittest.TestCase):
    """Compile and run the render backends on the host."""

    binary: Path
    workdir: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls.workdir = Path(tempfile.mkdtemp(prefix="qeaf-render-test-"))
        zig, include_dirs = find_toolchain()

        cls.include = cls.workdir / "include"
        cls.include.mkdir()
        for folder in include_dirs:
            for header in folder.glob("*.h"):
                shutil.copy2(header, cls.include / header.name)

        source = cls.workdir / "host_test.c"
        source.write_text(HOST_TEST_C, encoding="utf-8")
        cls.source = source
        cls.binary = cls.workdir / ("host_test.exe" if sys.platform == "win32"
                                    else "host_test")
        cls.compile_ok = cls._compile(cls.binary)

    @classmethod
    def _compile(cls, out: Path) -> str | None:
        zig, _ = find_toolchain()
        proc = subprocess.run(
            [str(zig), "cc", "-O1", "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(cls.include), str(cls.source), "-o", str(out)],
            capture_output=True, text=True, encoding="utf-8", errors="replace")
        if proc.returncode != 0:
            return proc.stderr or proc.stdout
        return None

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.workdir, ignore_errors=True)

    def test_host_harness_compiles(self) -> None:
        self.assertIsNone(self.compile_ok,
                          "host harness failed to compile:\n%s" % self.compile_ok)

    def test_headers_compile_freestanding(self) -> None:
        """The shipped compile line for both targets, -Werror, no libc."""
        zig, _ = find_toolchain()
        probe = self.workdir / "freestanding.c"
        probe.write_text(FREESTANDING_PROBE, encoding="utf-8")
        for target, extra in (("x86_64-linux-gnu", []),
                              ("aarch64-linux-musl", ["-mstrict-align"])):
            with self.subTest(target=target):
                obj = self.workdir / ("fs_%s.o" % target)
                proc = subprocess.run(
                    [str(zig), "cc", "-target", target, "-fPIC",
                     "-ffreestanding", "-fno-stack-protector",
                     "-fno-jump-tables", "-O2", "-std=c11", "-Wall", "-Wextra",
                     "-Werror"] + extra +
                    ["-I", str(self.include), "-c", str(probe), "-o", str(obj)],
                    capture_output=True, text=True, encoding="utf-8",
                    errors="replace")
                self.assertEqual(
                    proc.returncode, 0,
                    "freestanding compile failed for %s:\n%s"
                    % (target, (proc.stderr or proc.stdout)[:2000]))

    def test_render_headers_have_no_undefined_symbols(self) -> None:
        """qenlink rejects undefined symbols; a backend must stay header-only."""
        zig, _ = find_toolchain()
        probe = self.workdir / "undefined.c"
        probe.write_text(FREESTANDING_PROBE, encoding="utf-8")
        obj = self.workdir / "undefined.o"
        proc = subprocess.run(
            [str(zig), "cc", "-target", "aarch64-linux-musl", "-fPIC",
             "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
             "-O2", "-std=c11", "-mstrict-align",
             "-I", str(self.include), "-c", str(probe), "-o", str(obj)],
            capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        dumped = subprocess.run([str(zig), "objdump", "-t", str(obj)],
                                capture_output=True, text=True,
                                encoding="utf-8", errors="replace")
        undefined = [line for line in dumped.stdout.splitlines() if "UND" in line]
        self.assertEqual(undefined, [],
                         "render headers emit undefined symbols:\n%s"
                         % "\n".join(undefined))

    def test_logic(self) -> None:
        """Run the assertions inside the harness."""
        self.assertIsNone(self.compile_ok,
                          "host harness failed to compile:\n%s" % self.compile_ok)
        proc = subprocess.run([str(self.binary)], capture_output=True,
                              text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0,
                         "render harness failed:\n"
                         + (proc.stdout or "") + (proc.stderr or ""))
        failures = [line for line in proc.stdout.splitlines()
                    if line.startswith("FAIL")]
        self.assertEqual(failures, [],
                         "%d backend assertion(s) failed:\n%s"
                         % (len(failures), "\n".join(failures)))


if __name__ == "__main__":
    unittest.main()
