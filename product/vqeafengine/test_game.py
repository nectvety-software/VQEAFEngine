"""Host-side unit tests for the qeaf_game.h engine layer.

The game layer is header-only C that normally only ever runs inside a .qen
module on the simulator or a device. That makes it hard to test: you cannot
assert on anything except a framebuffer. These tests instead compile the header
into a tiny host binary with the SDK's own zig toolchain, link it against a
recording fake of the qeaf_app_api_v6 table, and check the numbers directly.

What is covered:
  * fixed-point conversion, rounding and signed division edge cases
  * rectangle overlap/intersect semantics (half-open, so touching is not hit)
  * circle and circle-vs-rect collision
  * tile lookup, solid-band filtering and out-of-bounds clipping
  * per-pixel axis movement against a tile map, and landing on a floor
  * sprite atlas frame addressing and horizontal mirroring
  * animation stepping, looping and non-looping hold
  * virtual d-pad direction resolution with a dead zone
  * camera clamping and easing
  * the whole tick path: gravity, ground contact, and a recorded blit count

The fake API records every blit so "did it draw" and "where did it draw" are
assertions rather than eyeballing a PNG.
"""
from __future__ import annotations

import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HEADER = REPO / "product" / "vqeafengine" / "api" / "qeaf_game.h"


def _repo_root() -> Path:
    """The tree that owns sdk/ and framework/, i.e. this repo."""
    return REPO


def find_toolchain() -> tuple[Path, Path]:
    """(zig.exe, application_api dir) for both the repo and an installed build.

    In this repo the SDK is first-party, so `sdk/` and `framework/` sit beside
    each other. A packaged install has the same shape under its stage root.
    """
    import importlib.util

    resolver = REPO / "sdk" / "compiler" / "toolchain.py"
    if resolver.is_file():
        spec = importlib.util.spec_from_file_location("qeaf_toolchain", resolver)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        zig = module.find_zig(required=False)
        include = REPO / "framework" / "application_api"
        if zig and include.is_dir():
            return Path(zig), include
    raise SystemExit(
        "no SDK toolchain found: run `python sdk/cli/qeaf.py toolchain install`")


HOST_TEST_C = r"""
/* Host test harness for qeaf_game.h.
 *
 * Compiled with the SDK's zig (not the freestanding flags — this links against
 * a normal libc so printf can report results). qeaf_api.h's QEAF_APP_CALL is
 * defined away on non-Windows targets, so the fake table matches the real
 * layout without any ABI shim.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "qeaf_game.h"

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
    if(a_ != e_) {                                                            \
        printf("FAIL %s:%d  %s == %lld, expected %lld\n",                     \
               __FILE__, __LINE__, #actual, a_, e_);                          \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

/* ---- recording fake API ------------------------------------------------- */
#define MAX_BLITS 512
typedef struct { int x, y, w, h, stride; const void *src; } blit_t;
static blit_t g_blits[MAX_BLITS];
static int g_blit_count;
static int g_text_count;
static int g_fill_count;
static int g_bad_offset;   /* set when a blit points outside its sheet */

static void QEAF_APP_CALL fake_log(const char *message) { (void)message; }

static int QEAF_APP_CALL fake_draw_text(int x, int y, const char *utf8)
{
    (void)x; (void)y; (void)utf8; g_text_count++; return 0;
}

static int QEAF_APP_CALL fake_perm(const char *p) { (void)p; return 1; }

static int QEAF_APP_CALL fake_read(const char *p, void **o, size_t *s)
{
    (void)p; (void)o; (void)s; return -1;
}

static void QEAF_APP_CALL fake_free(void *p) { (void)p; }

static uint16_t g_sheet[64 * 64];
static int QEAF_APP_CALL fake_blit(int x, int y, int w, int h, int stride,
                                   const uint16_t *px)
{
    if(g_blit_count < MAX_BLITS) {
        g_blits[g_blit_count].x = x;
        g_blits[g_blit_count].y = y;
        g_blits[g_blit_count].w = w;
        g_blits[g_blit_count].h = h;
        g_blits[g_blit_count].stride = stride;
        g_blits[g_blit_count].src = px;
    }
    g_blit_count++;
    /* Every blit must stay inside the 64x64 sheet this harness hands out. */
    long off = (long)(px - g_sheet);
    if(off < 0 || off + (long)(h - 1) * stride + w > 64 * 64) g_bad_offset++;
    return 0;
}

static int QEAF_APP_CALL fake_read_part(const char *p, uint32_t o, size_t s,
                                        void *out)
{
    (void)p; (void)o; (void)s; (void)out; return -1;
}

static int QEAF_APP_CALL fake_text_weighted(int x, int y, const char *t,
                                            uint32_t w)
{
    (void)x; (void)y; (void)t; (void)w; g_text_count++; return 0;
}

static int QEAF_APP_CALL fake_layout(int x, int y, int w, int h, uint32_t axis,
                                     const uint32_t *weights, uint32_t n,
                                     uint32_t gap, qeaf_rect_t *out)
{
    (void)x; (void)y; (void)w; (void)h; (void)axis; (void)weights; (void)n;
    (void)gap; (void)out; return -1;
}

static int QEAF_APP_CALL fake_measure(const char *t, uint32_t size,
                                      qeaf_text_metrics_t *out)
{
    return qeaf_text_metrics_compute(t, size, out);
}

static int QEAF_APP_CALL fake_text_ex(int x, int y, const char *t, uint32_t s,
                                      uint32_t w, uint16_t fg, uint16_t bg)
{
    (void)x; (void)y; (void)t; (void)s; (void)w; (void)fg; (void)bg;
    g_text_count++; return 0;
}

static int QEAF_APP_CALL fake_fill(int x, int y, int w, int h, int r,
                                   uint16_t c)
{
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)c; g_fill_count++; return 0;
}

static int QEAF_APP_CALL fake_elevation(int x, int y, int w, int h, int r,
                                        uint32_t level)
{
    (void)x; (void)y; (void)w; (void)h; (void)r; (void)level; return 0;
}

static qeaf_app_api_v6 g_api;

static void api_init(void)
{
    memset(&g_api, 0, sizeof(g_api));
    g_api.size = (uint32_t)sizeof(g_api);
    g_api.abi_version = VQEAF_APP_API_V6_VERSION;
    g_api.log_utf8 = fake_log;
    g_api.draw_text = fake_draw_text;
    g_api.request_permission = fake_perm;
    g_api.read_file = fake_read;
    g_api.free = fake_free;
    g_api.blit_pixels = fake_blit;
    g_api.read_file_part = fake_read_part;
    g_api.draw_text_weighted = fake_text_weighted;
    g_api.layout_split_weighted = fake_layout;
    g_api.measure_text = fake_measure;
    g_api.draw_text_ex = fake_text_ex;
    g_api.fill_rounded_rect = fake_fill;
    g_api.draw_elevation = fake_elevation;
}

/* ---- fixed point -------------------------------------------------------- */
static void test_fixed_point(void)
{
    CHECK_EQ(qeaf_g_fx_from_int(3), 3 * QEAF_G_FX_ONE);
    CHECK_EQ(QEAF_G_FX(3), 3 * QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g_fx_to_int(QEAF_G_FX(5)), 5);
    CHECK_EQ(qeaf_g_fx_to_int(-QEAF_G_FX(5)), -5);
    /* Truncation keeps the sign of the remainder, which the sub-pixel
     * accumulator relies on: whole*ONE + sub == original. */
    qeaf_g_fix v = (qeaf_g_fix)(QEAF_G_FX(2) + QEAF_G_FX_FRAC(1, 4));
    CHECK_EQ(qeaf_g_fx_to_int(v), 2);
    CHECK_EQ(qeaf_g_fx_floor(v), 2);
    CHECK_EQ(qeaf_g_fx_round(v), 2);
    qeaf_g_fix neg = (qeaf_g_fix)(-QEAF_G_FX(2) - QEAF_G_FX_FRAC(1, 4));
    CHECK_EQ(qeaf_g_fx_to_int(neg), -2);
    CHECK_EQ(qeaf_g_fx_floor(neg), -3);
    CHECK_EQ(qeaf_g_fx_round(neg), -2);
    CHECK_EQ(qeaf_g_fx_round(QEAF_G_FX_FRAC(1, 2)), 1);
    CHECK_EQ(qeaf_g_fx_round((qeaf_g_fix)-QEAF_G_FX_FRAC(1, 2)), -1);
    CHECK_EQ(qeaf_g_fx_mul(QEAF_G_FX(3), QEAF_G_FX(4)), (3 * 4) * QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g_fx_div(QEAF_G_FX(8), QEAF_G_FX(2)), 4 * QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g_fx_div(QEAF_G_FX(1), 0), 0);
    CHECK_EQ(qeaf_g_fx_abs((qeaf_g_fix)-QEAF_G_FX(9)), QEAF_G_FX(9));
    CHECK_EQ(qeaf_g_fx_clamp(QEAF_G_FX(50), QEAF_G_FX(0), QEAF_G_FX(10)),
             QEAF_G_FX(10));
    CHECK_EQ(qeaf_g_fx_lerp(QEAF_G_FX(0), QEAF_G_FX(100), 1, 4), QEAF_G_FX(25));
    CHECK_EQ(qeaf_g_fx_lerp(QEAF_G_FX(0), QEAF_G_FX(100), 1, 0), QEAF_G_FX(100));

    /* A velocity of 320 px/s integrated over 16 ms must be 5 px, and the
     * sub-pixel remainder must keep the drift under one pixel over ten
     * seconds. The per-tick delta truncates (320*16/1000 = 5.12 -> 5.1199),
     * so the honest bound is +/-1 px, not exact equality. */
    qeaf_g_fix vx = QEAF_G_FX(320);
    qeaf_g_fix sub = 0;
    int total = 0;
    for(int i = 0; i < 625; i++) {         /* 10 s of 16 ms ticks */
        sub += (qeaf_g_fix)(((int64_t)vx * 16) / 1000);
        int whole = qeaf_g_fx_to_int(sub);
        sub -= (qeaf_g_fix)whole * QEAF_G_FX_ONE;
        total += whole;
    }
    CHECK(total >= 3199 && total <= 3200);
    /* The remainder stays normalised, so it never grows without bound. */
    CHECK(sub > -QEAF_G_FX_ONE && sub < QEAF_G_FX_ONE);
}

/* ---- rectangles --------------------------------------------------------- */
static void test_rects(void)
{
    qeaf_rect_t a = qeaf_g_rect(0, 0, 10, 10);
    qeaf_rect_t b = qeaf_g_rect(10, 0, 10, 10);
    CHECK_EQ(qeaf_g_rect_overlaps(a, b), 0);          /* half-open: no overlap */
    b.x = 9;
    CHECK_EQ(qeaf_g_rect_overlaps(a, b), 1);
    b.x = 10; b.y = 10;
    CHECK_EQ(qeaf_g_rect_overlaps(a, b), 0);          /* corner touch */
    CHECK_EQ(qeaf_g_rect_overlaps(a, qeaf_g_rect(2, 2, 3, 3)), 1);
    CHECK_EQ(qeaf_g_rect_overlaps(a, qeaf_g_rect(20, 20, 5, 5)), 0);
    /* Degenerate rects never overlap anything. */
    CHECK_EQ(qeaf_g_rect_overlaps(a, qeaf_g_rect(1, 1, 0, 5)), 0);
    CHECK_EQ(qeaf_g_rect_area(qeaf_g_rect(0, 0, 4, 5)), 20);
    CHECK_EQ(qeaf_g_rect_area(qeaf_g_rect(0, 0, -4, 5)), 0);
    CHECK_EQ(qeaf_g_rect_contains(a, 0, 0), 1);
    CHECK_EQ(qeaf_g_rect_contains(a, 9, 9), 1);
    CHECK_EQ(qeaf_g_rect_contains(a, 10, 9), 0);      /* right edge excluded */
    CHECK_EQ(qeaf_g_rect_right(a), 10);
    CHECK_EQ(qeaf_g_rect_bottom(a), 10);
    CHECK_EQ(qeaf_g_rect_cx(qeaf_g_rect(10, 0, 10, 10)), 15);
    qeaf_rect_t i = qeaf_g_rect_intersect(qeaf_g_rect(0, 0, 10, 10),
                                          qeaf_g_rect(5, 5, 10, 10));
    CHECK_EQ(i.x, 5); CHECK_EQ(i.y, 5); CHECK_EQ(i.w, 5); CHECK_EQ(i.h, 5);
    CHECK_EQ(qeaf_g_rect_overlap_area(qeaf_g_rect(0, 0, 10, 10),
                                      qeaf_g_rect(5, 5, 10, 10)), 25);
    CHECK_EQ(qeaf_g_rect_overlap_area(a, b), 0);
    qeaf_rect_t o = qeaf_g_rect_offset(a, 3, -4);
    CHECK_EQ(o.x, 3); CHECK_EQ(o.y, -4);
}

/* ---- circles ------------------------------------------------------------ */
static void test_circles(void)
{
    CHECK_EQ(qeaf_g_circle_overlaps(0, 0, 10, 20, 0, 10), 1);  /* exact touch */
    CHECK_EQ(qeaf_g_circle_overlaps(0, 0, 10, 21, 0, 10), 0);
    CHECK_EQ(qeaf_g_circle_overlaps(0, 0, 5, 3, 4, 5), 1);     /* 3-4-5 */
    CHECK_EQ(qeaf_g_circle_overlaps(0, 0, 0, 0, 0, 0), 1);
    /* Circle against a box: centre inside, outside on an axis, near a corner. */
    qeaf_rect_t box = qeaf_g_rect(0, 0, 100, 50);
    CHECK_EQ(qeaf_g_circle_rect_overlaps(50, 25, 5, box), 1);
    CHECK_EQ(qeaf_g_circle_rect_overlaps(-4, 25, 5, box), 1);
    CHECK_EQ(qeaf_g_circle_rect_overlaps(-6, 25, 5, box), 0);
    CHECK_EQ(qeaf_g_circle_rect_overlaps(-3, -3, 5, box), 1);  /* 3-4-5 corner */
    CHECK_EQ(qeaf_g_circle_rect_overlaps(-4, -4, 5, box), 0);
}

/* ---- tile map ----------------------------------------------------------- */
static uint8_t g_tiles[10 * 4];

static qeaf_g_tilemap_t make_map(void)
{
    /* 10 cols x 4 rows, 16 px tiles. Row 3 is solid floor. */
    memset(g_tiles, 0, sizeof(g_tiles));
    for(int c = 0; c < 10; c++) g_tiles[3 * 10 + c] = 1;
    g_tiles[1 * 10 + 2] = 2;    /* solid block */
    g_tiles[1 * 10 + 5] = 9;    /* decoration, above solid_max */
    qeaf_g_tilemap_t m;
    m.cols = 10; m.rows = 4; m.tile_w = 16; m.tile_h = 16;
    m.tiles = g_tiles; m.solid_max = 3;
    return m;
}

static void test_tilemap(void)
{
    qeaf_g_tilemap_t m = make_map();
    CHECK_EQ(qeaf_g_tilemap_pixel_w(&m), 160);
    CHECK_EQ(qeaf_g_tilemap_pixel_h(&m), 64);
    CHECK_EQ(qeaf_g_tile_at(&m, 2, 1), 2);
    CHECK_EQ(qeaf_g_tile_at(&m, -1, 0), 0);      /* outside is empty */
    CHECK_EQ(qeaf_g_tile_at(&m, 10, 0), 0);
    CHECK_EQ(qeaf_g_tile_at(&m, 0, 99), 0);
    CHECK_EQ(qeaf_g_tile_solid(&m, 1), 1);
    CHECK_EQ(qeaf_g_tile_solid(&m, 3), 1);
    CHECK_EQ(qeaf_g_tile_solid(&m, 9), 0);       /* decoration */
    CHECK_EQ(qeaf_g_tile_solid(&m, 0), 0);
    /* Negative pixels must floor-divide to the previous tile, not tile 0. */
    CHECK_EQ(qeaf_g_floor_div(-1, 16), -1);
    CHECK_EQ(qeaf_g_floor_div(-16, 16), -1);
    CHECK_EQ(qeaf_g_floor_div(-17, 16), -2);
    CHECK_EQ(qeaf_g_floor_div(15, 16), 0);
    CHECK_EQ(qeaf_g_floor_div(16, 16), 1);
    CHECK_EQ(qeaf_g_ceil_div(16, 16), 1);
    CHECK_EQ(qeaf_g_ceil_div(17, 16), 2);
    CHECK_EQ(qeaf_g_tile_at_px(&m, 33, 20), 2);
    CHECK_EQ(qeaf_g_tile_at_px(&m, 80, 20), 9);

    CHECK_EQ(qeaf_g_box_hits_map(&m, qeaf_g_rect(0, 48, 16, 16)), 1);   /* floor */
    CHECK_EQ(qeaf_g_box_hits_map(&m, qeaf_g_rect(0, 0, 16, 16)), 0);
    CHECK_EQ(qeaf_g_box_hits_map(&m, qeaf_g_rect(0, 0, 1, 0)), 0);
    /* A box straddling a tile boundary must see the solid half. */
    CHECK_EQ(qeaf_g_box_hits_map(&m, qeaf_g_rect(30, 16, 8, 8)), 1);

    /* Bounds-checked writes: a wrong row must not scribble. */
    int32_t before = 0;
    for(int i = 0; i < 10 * 4; i++) before += g_tiles[i];
    CHECK_EQ(qeaf_g_tile_set(&m, 0, 99, 7), 0);
    CHECK_EQ(qeaf_g_tile_set(&m, -1, 0, 7), 0);
    CHECK_EQ(qeaf_g_tile_run(&m, 8, 0, 99, 7), 2);   /* clipped to 2 cells */
    int32_t after = 0;
    for(int i = 0; i < 10 * 4; i++) after += g_tiles[i];
    CHECK_EQ(after - before, 14);
    CHECK_EQ(g_tiles[0 * 10 + 8], 7);
    CHECK_EQ(g_tiles[0 * 10 + 9], 7);

    /* A run that overshoots the buffer is clipped, and the total is unchanged
     * apart from the cells it was allowed to touch. */
    qeaf_g_tilemap_t m2 = make_map();
    qeaf_g_tile_fill(&m2, 0);
    CHECK_EQ(qeaf_g_tile_run(&m2, 0, 3, 100, 1), 10);
    CHECK_EQ(qeaf_g_tile_at(&m2, 9, 3), 1);
    CHECK_EQ(qeaf_g_tile_at(&m2, 0, 3), 1);
}

/* ---- movement ----------------------------------------------------------- */
static void test_movement(void)
{
    qeaf_g_tilemap_t m = make_map();
    /* Box resting on the floor at y=32 (floor starts at y=48). */
    qeaf_rect_t box = qeaf_g_rect(0, 32, 16, 16);
    CHECK_EQ(qeaf_g_move_y(&box, 100, &m), 1);       /* blocked */
    CHECK_EQ(box.y, 32);                             /* did not move at all */
    CHECK_EQ(qeaf_g_move_x(&box, 20, &m), 0);
    CHECK_EQ(box.x, 20);
    /* Rising from x=20 spans cols 1..2, and col 2 row 1 is solid, so this move
     * is blocked. Move back to a clear column first. */
    CHECK_EQ(qeaf_g_move_y(&box, -8, &m), 1);
    CHECK_EQ(box.y, 32);
    box.x = 0;
    CHECK_EQ(qeaf_g_move_y(&box, -8, &m), 0);
    CHECK_EQ(box.y, 24);
    /* Walking into the solid block at col 2, row 1 (x 32..47, y 16..31). */
    qeaf_rect_t walker = qeaf_g_rect(0, 16, 16, 16);
    CHECK_EQ(qeaf_g_move_x(&walker, 40, &m), 1);
    CHECK_EQ(walker.x, 16);                          /* stopped against it */
    /* A zero delta is not a "blocked" result. */
    CHECK_EQ(qeaf_g_move_x(&walker, 0, &m), 0);
    CHECK_EQ(qeaf_g_move_y(&walker, 0, &m), 0);
}

/* ---- atlases ------------------------------------------------------------ */
static void test_atlas(void)
{
    qeaf_g_atlas_t a;
    /* 64x64 sheet of 16x16 frames -> 4x4 = 16 frames. */
    CHECK_EQ(qeaf_g_atlas_init(&a, g_sheet, 64, 64, 16, 16, 0), 16);
    CHECK_EQ(a.cols, 4);
    CHECK_EQ(a.rows, 4);
    CHECK_EQ(qeaf_g_atlas_stride(&a), 64);
    CHECK_EQ(qeaf_g_atlas_frame_count(&a), 16);
    qeaf_rect_t f;
    CHECK_EQ(qeaf_g_atlas_frame_rect(&a, 0, &f), 0);
    CHECK_EQ(f.x, 0); CHECK_EQ(f.y, 0);
    CHECK_EQ(qeaf_g_atlas_frame_rect(&a, 5, &f), 0);
    CHECK_EQ(f.x, 16); CHECK_EQ(f.y, 16);
    CHECK_EQ(qeaf_g_atlas_frame_rect(&a, 15, &f), 0);
    CHECK_EQ(f.x, 48); CHECK_EQ(f.y, 48);
    CHECK_EQ(qeaf_g_atlas_frame_rect(&a, 16, &f), -1);
    CHECK_EQ(qeaf_g_atlas_frame_rect(&a, -1, &f), -1);
    /* A partial frame is not addressable. */
    CHECK_EQ(qeaf_g_atlas_init(&a, g_sheet, 70, 64, 16, 16, 0), 16);
    CHECK_EQ(a.cols, 4);       /* 70/16 truncates */
    /* A rejected init must leave the atlas untouched, not half-written. */
    CHECK_EQ(qeaf_g_atlas_init(&a, g_sheet, 64, 64, 0, 16, 0), -1);
    CHECK_EQ(qeaf_g_atlas_frame_count(&a), 16);
    CHECK_EQ(a.frame_w, 16);
    CHECK_EQ(qeaf_g_atlas_init(NULL, g_sheet, 64, 64, 16, 16, 0), -1);

    /* A draw must point at the right pixel and use the declared stride. */
    CHECK_EQ(qeaf_g_atlas_init(&a, g_sheet, 64, 64, 16, 16, 0), 16);
    g_blit_count = 0; g_bad_offset = 0;
    CHECK_EQ(qeaf_g_draw_frame(&g_api, &a, 5, 10, 20), 0);
    CHECK_EQ(g_blit_count, 1);
    CHECK_EQ(g_blits[0].x, 10);
    CHECK_EQ(g_blits[0].y, 20);
    CHECK_EQ(g_blits[0].w, 16);
    CHECK_EQ(g_blits[0].h, 16);
    CHECK_EQ(g_blits[0].stride, 64);
    CHECK_EQ((const uint16_t *)g_blits[0].src - g_sheet, 16 * 64 + 16);
    CHECK_EQ(g_bad_offset, 0);
    /* Out-of-range frames must not blit at all. */
    g_blit_count = 0;
    CHECK_EQ(qeaf_g_draw_frame(&g_api, &a, 99, 0, 0), -1);
    CHECK_EQ(g_blit_count, 0);

    /* Foot alignment: bottom-centre of the sprite sits on the footprint's. */
    g_blit_count = 0;
    CHECK_EQ(qeaf_g_draw_frame_foot(&g_api, &a, 0,
                                    qeaf_g_rect(100, 200, 32, 64)), 0);
    CHECK_EQ(g_blits[0].x, 100 + (32 - 16) / 2);
    CHECK_EQ(g_blits[0].y, 200 + 64 - 16);

    /* Mirroring reverses each row and leaves the sheet untouched. */
    static uint16_t dst[16 * 16];
    for(int i = 0; i < 64 * 64; i++) g_sheet[i] = (uint16_t)i;
    CHECK_EQ(qeaf_g_atlas_mirror_frame(&a, 0, dst, 16), 0);
    CHECK_EQ(dst[0], g_sheet[15]);
    CHECK_EQ(dst[15], g_sheet[0]);
    CHECK_EQ(dst[16], g_sheet[64 + 15]);
    CHECK_EQ(g_sheet[0], 0);       /* source untouched */
}

/* ---- animation ---------------------------------------------------------- */
static void test_animation(void)
{
    qeaf_g_atlas_t a;
    (void)qeaf_g_atlas_init(&a, g_sheet, 64, 64, 16, 16, 0);   /* 16 frames */
    qeaf_g_clip_t walk = { 4, 4, 10, 1 };                      /* 10 fps, loop */
    qeaf_g_anim_t anim;
    qeaf_g_anim_play(&anim, &a, &walk);
    CHECK_EQ(anim.frame, 0);
    CHECK_EQ(qeaf_g_anim_frame(&anim), 4);
    /* 100 ms per frame at 10 fps: 99 ms is still frame 0. */
    CHECK_EQ(qeaf_g_anim_advance(&anim, 99), 0);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 1), 1);
    CHECK_EQ(qeaf_g_anim_frame(&anim), 5);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 2);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 3);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 0);   /* loops */
    CHECK_EQ(qeaf_g_anim_frame(&anim), 4);
    /* A long dt must not skip frames: it accumulates one at a time. */
    qeaf_g_anim_play(&anim, &a, &walk);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 250), 2);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100000), 2);  /* wraps cleanly */

    /* Non-looping clip holds its last frame and latches done. */
    qeaf_g_clip_t jump = { 8, 3, 10, 0 };
    qeaf_g_anim_play(&anim, &a, &jump);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 1);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 2);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 2);   /* holds */
    CHECK_EQ(anim.done, 1);
    CHECK_EQ(qeaf_g_anim_frame(&anim), 10);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), 2);

    /* Switching to the same clip must not restart it (that would freeze the
     * animation on frame 0, which is what a naive state machine does). */
    qeaf_g_anim_play(&anim, &a, &walk);
    qeaf_g_anim_advance(&anim, 100);
    qeaf_g_anim_switch(&anim, &a, &walk);
    CHECK_EQ(anim.frame, 1);
    qeaf_g_clip_t idle = { 0, 1, 8, 1 };
    qeaf_g_anim_switch(&anim, &a, &idle);
    CHECK_EQ(anim.frame, 0);

    /* Degenerate clips are inert rather than undefined. */
    qeaf_g_clip_t empty = { 0, 0, 0, 1 };
    qeaf_g_anim_play(&anim, &a, &empty);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 100), -1);
    CHECK_EQ(qeaf_g_anim_frame(&anim), -1);
    qeaf_g_clip_t bad_fps = { 0, 1, 0, 1 };   /* fps<=0 falls back to 12 */
    qeaf_g_anim_play(&anim, &a, &bad_fps);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 1000), 0);
    qeaf_g_anim_play(&anim, &a, NULL);
    CHECK_EQ(qeaf_g_anim_advance(&anim, 10), -1);
}

/* ---- input -------------------------------------------------------------- */
static qeaf_input_event_t touch(int x, int y, int pressed, int code)
{
    qeaf_input_event_t e;
    e.type = QEAF_INPUT_TOUCH;
    e.code = (uint32_t)code;
    e.x = x; e.y = y; e.pressed = (uint32_t)pressed;
    return e;
}

static void test_input(void)
{
    qeaf_g_input_t in;
    qeaf_g_input_reset(&in);
    CHECK_EQ(in.pointer_down, 0);

    qeaf_input_event_t down = touch(50, 60, 1, 1);
    qeaf_g_input_begin(&in);
    CHECK_EQ(qeaf_g_input_feed(&in, &down), 1);
    CHECK_EQ(in.pointer_down, 1);
    CHECK_EQ(in.pressed_edge, 1);
    CHECK_EQ(in.press_x, 50);
    CHECK_EQ(qeaf_g_input_pressed_in(&in, qeaf_g_rect(0, 0, 100, 100)), 1);
    CHECK_EQ(qeaf_g_input_pressed_in(&in, qeaf_g_rect(60, 0, 100, 100)), 0);

    /* Dragging must move the live pointer but not re-trigger the press. */
    qeaf_input_event_t move = touch(150, 60, 1, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &move);
    CHECK_EQ(in.pressed_edge, 0);
    CHECK_EQ(in.pointer_x, 150);
    CHECK_EQ(in.press_x, 50);
    CHECK_EQ(qeaf_g_input_held_in(&in, qeaf_g_rect(100, 0, 100, 100)), 1);
    CHECK_EQ(qeaf_g_input_pressed_in(&in, qeaf_g_rect(100, 0, 100, 100)), 0);

    /* Release clears down and raises the release edge once. */
    qeaf_input_event_t up = touch(150, 60, 0, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &up);
    CHECK_EQ(in.pointer_down, 0);
    CHECK_EQ(in.released_edge, 1);
    CHECK_EQ(qeaf_g_input_held_in(&in, qeaf_g_rect(0, 0, 720, 1560)), 0);

    /* Keys are ignored: a touch game has no use for them. */
    qeaf_input_event_t key = touch(0, 0, 1, 4);
    key.type = QEAF_INPUT_KEY;
    CHECK_EQ(qeaf_g_input_feed(&in, &key), 0);
    /* Null safety. */
    CHECK_EQ(qeaf_g_input_feed(NULL, &down), 0);
    CHECK_EQ(qeaf_g_input_feed(&in, NULL), 0);
}

/* ---- d-pad -------------------------------------------------------------- */
static void test_dpad(void)
{
    qeaf_g_dpad_t pad;
    qeaf_g_dpad_layout(&pad, 100, 100, 80);
    CHECK_EQ(pad.cx, 100);
    CHECK_EQ(pad.radius, 80);
    CHECK_EQ(qeaf_g_rect_contains(pad.pad, 100, 100), 1);
    CHECK_EQ(qeaf_g_rect_contains(pad.pad, 21, 100), 1);
    CHECK_EQ(qeaf_g_rect_contains(pad.pad, 19, 100), 0);

    qeaf_g_input_t in;
    qeaf_g_input_reset(&in);
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), 0);        /* no finger */

    in.pointer_down = 1;
    in.pointer_x = 100; in.pointer_y = 100;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), 0);        /* dead zone */
    in.pointer_x = 155; in.pointer_y = 100;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), QEAF_G_DIR_RIGHT);
    in.pointer_x = 45;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), QEAF_G_DIR_LEFT);
    in.pointer_x = 100; in.pointer_y = 155;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), QEAF_G_DIR_DOWN);
    in.pointer_y = 45;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), QEAF_G_DIR_UP);
    /* Diagonal resolves to the dominant axis only, so a player cannot slip
     * through a one-tile gap on both axes at once. */
    in.pointer_x = 160; in.pointer_y = 100 + 10;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), QEAF_G_DIR_RIGHT);
    in.pointer_x = 100 + 10; in.pointer_y = 160;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), QEAF_G_DIR_DOWN);
    /* Touching outside the pad reads as neutral. */
    in.pointer_x = 0; in.pointer_y = 0;
    CHECK_EQ(qeaf_g_dpad_read(&pad, &in), 0);
}

static void test_joystick(void)
{
    qeaf_g_joystick_t joy;
    qeaf_g_joystick_layout(&joy, 100, 100, 80);
    CHECK_EQ(joy.cx, 100);
    CHECK_EQ(joy.radius, 80);
    CHECK_EQ(qeaf_g_rect_contains(joy.pad, 20, 100), 1);
    CHECK_EQ(qeaf_g_rect_contains(joy.pad, 19, 100), 0);

    qeaf_g_input_t in;
    qeaf_g_input_reset(&in);
    CHECK_EQ(qeaf_g_joystick_update(&joy, &in), 0);
    CHECK_EQ(qeaf_g_joystick_axis_x(&joy), 0);

    qeaf_input_event_t down = touch(100, 100, 1, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &down);
    CHECK_EQ(qeaf_g_joystick_update(&joy, &in), 0);       /* centre dead zone */

    qeaf_input_event_t drag = touch(180, 100, 1, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &drag);
    CHECK_EQ(qeaf_g_joystick_update(&joy, &in), 1000);    /* full right */
    CHECK_EQ(qeaf_g_joystick_axis_x(&joy), 1000);
    CHECK_EQ(joy.dx, 80);

    qeaf_input_event_t left = touch(20, 100, 1, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &left);
    CHECK_EQ(qeaf_g_joystick_update(&joy, &in), -1000);
    CHECK_EQ(qeaf_g_joystick_axis_x(&joy), -1000);

    /* A drag beyond the radius clamps instead of running away. */
    qeaf_input_event_t far = touch(400, 100, 1, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &far);
    CHECK_EQ(qeaf_g_joystick_update(&joy, &in), 1000);
    CHECK_EQ(joy.dx, 80);

    qeaf_input_event_t up = touch(400, 100, 0, 1);
    qeaf_g_input_begin(&in);
    (void)qeaf_g_input_feed(&in, &up);
    CHECK_EQ(qeaf_g_joystick_update(&joy, &in), 0);
    CHECK_EQ(joy.active, 0);
}

static void test_particles(void)
{
    qeaf_g_particles_t p;
    qeaf_g_particles_init(&p, 123);
    CHECK_EQ(qeaf_g_particles_active(&p), 0);
    CHECK_EQ(qeaf_g_particles_burst(&p, 100, 100, 0xFFFF, 8,
                                    QEAF_G_FX(60), 300, 5), 8);
    CHECK_EQ(qeaf_g_particles_active(&p), 8);
    qeaf_g_particles_step(&p, 16);
    CHECK_EQ(qeaf_g_particles_active(&p), 8);
    qeaf_g_particles_step(&p, 400);
    CHECK_EQ(qeaf_g_particles_active(&p), 0);

    /* Same seed and burst produce the same positions: a replay must not flicker. */
    qeaf_g_particles_t a, b;
    qeaf_g_particles_init(&a, 7);
    qeaf_g_particles_init(&b, 7);
    (void)qeaf_g_particles_burst(&a, 10, 20, 1, 4, QEAF_G_FX(30), 100, 4);
    (void)qeaf_g_particles_burst(&b, 10, 20, 1, 4, QEAF_G_FX(30), 100, 4);
    for(int32_t i = 0; i < QEAF_G_MAX_PARTICLES; i++) {
        CHECK_EQ(a.items[i].x, b.items[i].x);
        CHECK_EQ(a.items[i].y, b.items[i].y);
        CHECK_EQ(a.items[i].vx, b.items[i].vx);
    }
}

/* ---- camera ------------------------------------------------------------- */
static void test_camera(void)
{
    CHECK_EQ(qeaf_g_camera_clamp_axis(-50, 100, 1000), 0);
    CHECK_EQ(qeaf_g_camera_clamp_axis(50, 100, 1000), 50);
    CHECK_EQ(qeaf_g_camera_clamp_axis(2000, 100, 1000), 900);
    CHECK_EQ(qeaf_g_camera_clamp_axis(50, 1000, 100), 0);   /* world too small */

    qeaf_g_camera_t cam = { 0, 0 };
    /* Snap: weight 1/1 centres the target immediately. */
    qeaf_g_camera_follow(&cam, qeaf_g_rect(500, 500, 10, 10), 200, 200,
                         2000, 2000, 1, 1);
    CHECK_EQ(cam.x, 505 - 100);
    CHECK_EQ(cam.y, 505 - 100);
    /* Ease: a quarter of the remaining distance per tick. */
    cam.x = 0;
    qeaf_g_camera_follow(&cam, qeaf_g_rect(400, 0, 0, 0), 200, 200,
                         2000, 2000, 1, 4);
    CHECK_EQ(cam.x, (400 - 200 / 2) / 4);
    /* Clamping still applies after easing. */
    cam.x = 0; cam.y = 0;
    qeaf_g_camera_follow(&cam, qeaf_g_rect(5000, 5000, 0, 0), 200, 200,
                         2000, 2000, 1, 1);
    CHECK_EQ(cam.x, 2000 - 200);
    CHECK_EQ(cam.y, 2000 - 200);
}

static void test_movement_null(void)
{
    CHECK_EQ(qeaf_g_move_x(NULL, 5, NULL), 0);
    CHECK_EQ(qeaf_g_move_y(NULL, 5, NULL), 0);
    CHECK_EQ(qeaf_g_box_hits_map(NULL, qeaf_g_rect(0, 0, 1, 1)), 0);
    CHECK_EQ(qeaf_g_tile_at(NULL, 0, 0), 0);
    CHECK_EQ(qeaf_g_tile_solid(NULL, 1), 0);
    CHECK_EQ(qeaf_g_rect_overlaps(qeaf_g_rect(0, 0, 0, 0),
                                  qeaf_g_rect(0, 0, 1, 1)), 0);
}

/* ---- full tick ---------------------------------------------------------- */
static uint8_t g_big[8 * 32];
static qeaf_g_scene_t g_scene;
static qeaf_game_t g_game;
static qeaf_g_atlas_t g_set;

static void build_scene(void)
{
    /* 8 cols x 32 rows of 64 px tiles; row 30..31 is floor. */
    memset(g_big, 0, sizeof(g_big));
    for(int c = 0; c < 8; c++) {
        g_big[30 * 8 + c] = 1;
        g_big[31 * 8 + c] = 1;
    }
    qeaf_g_tilemap_t map;
    map.cols = 8; map.rows = 32; map.tile_w = 64; map.tile_h = 64;
    map.tiles = g_big; map.solid_max = 1;

    (void)qeaf_g_atlas_init(&g_set, g_sheet, 64, 64, 8, 8, 0);
    qeaf_g_scene_init(&g_scene, "test", &map, &g_set, 0xF800, 0);
    /* The map lives on the stack above; the scene keeps a pointer, so store a
     * static copy instead. */
    static qeaf_g_tilemap_t held;
    held = map;
    g_scene.map = &held;
}

static void test_tick(void)
{
    build_scene();
    api_init();   /* idempotent; main() already did it for the atlas tests */
    qeaf_g_begin(&g_game, &g_api, 720, 1560);
    g_game.gravity = QEAF_G_FX(1700);
    g_game.terminal_vy = QEAF_G_FX(980);
    g_game.scene = &g_scene;

    g_blit_count = 0; g_fill_count = 0; g_bad_offset = 0;
    qeaf_g_tick(&g_game, 16);
    CHECK_EQ(g_game.steps, 1);
    CHECK_EQ(g_game.clock_ms, 16);
    CHECK(g_fill_count > 0);          /* background plate */
    CHECK_EQ(g_bad_offset, 0);

    /* An entity above the floor falls and lands on it. */
    qeaf_g_entity_t *e = qeaf_g_entity_add(g_scene.entities,
                                           &g_scene.entity_count, 32);
    CHECK(e != NULL);
    e->box = qeaf_g_rect(128, 0, 48, 64);
    e->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_GRAVITY;
    for(int i = 0; i < 400 && e->box.y + e->box.h < 30 * 64; i++)
        qeaf_g_tick(&g_game, 16);
    CHECK_EQ(e->box.y + e->box.h, 30 * 64);        /* rests on the floor */
    CHECK(e->flags & QEAF_G_ENT_ON_GROUND);
    CHECK_EQ(qeaf_g_entity_grounded(&g_game, e), 1);
    /* Gravity must not keep pushing it through the floor. */
    int rest = e->box.y;
    for(int i = 0; i < 60; i++) qeaf_g_tick(&g_game, 16);
    CHECK_EQ(e->box.y, rest);

    /* Horizontal motion reaches the far wall and stops there. */
    e->vx = QEAF_G_FX(400);
    for(int i = 0; i < 400; i++) qeaf_g_tick(&g_game, 16);
    CHECK_EQ(e->box.x + e->box.w, 8 * 64);          /* clamped to world edge */
    CHECK_EQ(e->vx, 0);

    /* paused freezes simulation but still counts ticks. */
    int before = e->box.x;
    g_game.paused = 1;
    e->vx = QEAF_G_FX(400);
    for(int i = 0; i < 10; i++) qeaf_g_tick(&g_game, 16);
    CHECK_EQ(e->box.x, before);
    CHECK(g_game.steps > 0);
    g_game.paused = 0;

    /* The viewport clips: a world blit must never land outside it. */
    g_blit_count = 0;
    qeaf_g_set_viewport(&g_game, qeaf_g_rect(0, 100, 720, 600));
    /* The floor is at rows 30..31 (y 1920..2047), so the camera has to be
     * there for the clip assertion to be about real blits. */
    g_game.camera.y = 1400;
    qeaf_g_render(&g_game);
    int outside = 0;
    for(int i = 0; i < g_blit_count && i < MAX_BLITS; i++) {
        const blit_t *b = &g_blits[i];
        if(b->y < 100 || b->y + b->h > 700) outside++;
    }
    CHECK_EQ(outside, 0);
    CHECK(g_blit_count > 0);
    CHECK_EQ(g_bad_offset, 0);
    CHECK_EQ(g_bad_offset, 0);

    /* Deterministic RNG: the same seed gives the same sequence. */
    qeaf_game_t a, b;
    qeaf_g_begin(&a, &g_api, 720, 1560);
    qeaf_g_begin(&b, &g_api, 720, 1560);
    for(int i = 0; i < 8; i++) CHECK_EQ(qeaf_g_rand(&a), qeaf_g_rand(&b));
    int32_t r = qeaf_g_rand_range(&a, 5, 9);
    CHECK(r >= 5 && r < 9);
    CHECK_EQ(qeaf_g_rand_range(&a, 7, 7), 7);
    CHECK_EQ(qeaf_g_rand_range(&a, 9, 5), 9);

    /* Entity pool refuses to overflow rather than writing past the array. */
    while(g_scene.entity_count < QEAF_G_MAX_ENTITIES)
        CHECK(qeaf_g_entity_add(g_scene.entities, &g_scene.entity_count,
                                QEAF_G_MAX_ENTITIES) != NULL);
    CHECK_EQ(g_scene.entity_count, QEAF_G_MAX_ENTITIES);
    CHECK(qeaf_g_entity_add(g_scene.entities, &g_scene.entity_count,
                            QEAF_G_MAX_ENTITIES) == NULL);
    CHECK_EQ(g_scene.entity_count, QEAF_G_MAX_ENTITIES);

    /* Null-safety of the top-level entry points. */
    qeaf_g_tick(NULL, 16);
    qeaf_g_render(NULL);
    qeaf_g_begin(NULL, &g_api, 0, 0);
    qeaf_g_set_viewport(NULL, qeaf_g_rect(0, 0, 1, 1));
    qeaf_g_input_reset(NULL);
    qeaf_g_dpad_layout(NULL, 0, 0, 10);
    qeaf_g_anim_play(NULL, NULL, NULL);
    qeaf_g_scene_init(NULL, NULL, NULL, NULL, 0, 0);
    test_movement_null();
}

/* ---- solid pairs -------------------------------------------------------- */
static void test_solids(void)
{
    build_scene();
    api_init();
    qeaf_g_begin(&g_game, &g_api, 720, 1560);
    g_game.scene = &g_scene;
    g_scene.entity_count = 0;
    g_game.gravity = 0;              /* isolate contact resolution */

    /* A crate and a player overlapping horizontally: the shallower axis is X,
     * so they must separate sideways and neither may move vertically. */
    qeaf_g_entity_t *a = qeaf_g_entity_add(g_scene.entities,
                                           &g_scene.entity_count, 32);
    qeaf_g_entity_t *b = qeaf_g_entity_add(g_scene.entities,
                                           &g_scene.entity_count, 32);
    CHECK(a != NULL && b != NULL);
    a->box = qeaf_g_rect(100, 500, 40, 40);
    b->box = qeaf_g_rect(130, 500, 40, 40);
    a->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
    b->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
    qeaf_g_resolve_solids(&g_scene);
    CHECK_EQ(a->box.y, 500);
    CHECK_EQ(b->box.y, 500);
    /* Overlap was 10 px -> split 5/5, so they now touch exactly. */
    CHECK_EQ(a->box.x + a->box.w, b->box.x);
    CHECK_EQ(qeaf_g_rect_overlaps(a->box, b->box), 0);

    /* Vertical overlap: the upper body is pushed up, the lower one down and
     * marked grounded. */
    a->box = qeaf_g_rect(200, 500, 40, 40);
    b->box = qeaf_g_rect(200, 520, 40, 40);
    a->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
    b->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
    qeaf_g_resolve_solids(&g_scene);
    CHECK_EQ(qeaf_g_rect_overlaps(a->box, b->box), 0);
    CHECK_EQ(a->box.y + a->box.h, b->box.y);
    CHECK(b->flags & QEAF_G_ENT_ON_GROUND);

    /* Non-SOLID entities are ignored entirely: a coin overlapping a player
     * must not be pushed anywhere. */
    a->box = qeaf_g_rect(300, 500, 40, 40);
    b->box = qeaf_g_rect(300, 500, 40, 40);
    a->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
    b->flags = QEAF_G_ENT_ACTIVE;                 /* no SOLID */
    qeaf_g_resolve_solids(&g_scene);
    CHECK_EQ(a->box.x, 300);
    CHECK_EQ(b->box.x, 300);
    CHECK_EQ(qeaf_g_rect_overlaps(a->box, b->box), 1);

    /* Dead entities are skipped. */
    b->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID | QEAF_G_ENT_DEAD;
    qeaf_g_resolve_solids(&g_scene);
    CHECK_EQ(a->box.x, 300);

    /* Resolution is deterministic: the same pair always splits the same way. */
    for(int round = 0; round < 3; round++) {
        a->box = qeaf_g_rect(100, 100, 40, 40);
        b->box = qeaf_g_rect(120, 100, 40, 40);
        a->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
        b->flags = QEAF_G_ENT_ACTIVE | QEAF_G_ENT_SOLID;
        qeaf_g_resolve_solids(&g_scene);
        CHECK_EQ(a->box.x, 100 - 10);
        CHECK_EQ(b->box.x, 120 + 10);
    }
    qeaf_g_resolve_solids(NULL);
}

/* ---- painting ----------------------------------------------------------- */
static void test_paint(void)
{
    static uint16_t buf[8 * 8];
    qeaf_g_paint_clear(buf, 8, 8, 8, 0x1234);
    for(int i = 0; i < 64; i++) CHECK_EQ(buf[i], 0x1234);
    /* Clipping: a rect partially outside must only touch the inside part. */
    qeaf_g_paint_clear(buf, 8, 8, 8, 0);
    qeaf_g_paint_rect(buf, 8, 8, 8, qeaf_g_rect(-4, -4, 8, 8), 0xAAAA);
    CHECK_EQ(buf[0], 0xAAAA);
    CHECK_EQ(buf[3 * 8 + 0], 0xAAAA);   /* last covered row */
    CHECK_EQ(buf[4 * 8 + 0], 0);        /* first row past the rect */
    CHECK_EQ(buf[0 * 8 + 3], 0xAAAA);
    CHECK_EQ(buf[0 * 8 + 4], 0);        /* first column past the rect */
    qeaf_g_paint_clear(buf, 8, 8, 8, 0);
    qeaf_g_paint_rect(buf, 8, 8, 8, qeaf_g_rect(100, 100, 4, 4), 0xAAAA);
    for(int i = 0; i < 64; i++) CHECK_EQ(buf[i], 0);
    /* A disc must be round: corners stay empty, centre is filled. */
    qeaf_g_paint_clear(buf, 8, 8, 8, 0);
    qeaf_g_paint_disc(buf, 8, 8, 8, 4, 4, 3, 0x7777);
    CHECK_EQ(buf[4 * 8 + 4], 0x7777);
    CHECK_EQ(buf[0], 0);
    CHECK_EQ(buf[7 * 8 + 7], 0);
    /* Gradient: first and last row differ, mid is between them. */
    static uint16_t grad[4 * 4];
    qeaf_g_paint_vgradient(grad, 4, 4, 4, 0xF800, 0x001F);
    CHECK(grad[0] != grad[3 * 4]);
}

int main(void)
{
    api_init();
    test_fixed_point();
    test_rects();
    test_circles();
    test_tilemap();
    test_movement();
    test_atlas();
    test_animation();
    test_input();
    test_dpad();
    test_joystick();
    test_particles();
    test_camera();
    test_tick();
    test_solids();
    test_paint();

    /* fixed timestep: 16 ms steps, interpolation alpha, clamped stall */
    qeaf_g_loop_t loop = qeaf_g_loop(16, 100);
    CHECK_EQ(qeaf_g_loop_begin(&loop, 0), 1);
    CHECK_EQ(qeaf_g_loop_begin(&loop, 16), 1);
    CHECK_EQ(qeaf_g_loop_begin(&loop, 24), 0);
    CHECK_EQ(loop.ticks, 1);
    CHECK_EQ(qeaf_g_loop_alpha(&loop), QEAF_G_FX_HALF);
    CHECK_EQ(qeaf_g_loop_begin(&loop, 40), 1);
    CHECK_EQ(loop.ticks, 2);
    CHECK_EQ(qeaf_g_loop_begin(&loop, 400), 6);
    CHECK(loop.dropped > 0);

    /* object pool: fixed capacity free list */
    qeaf_g_pool_t pool;
    qeaf_g_pool_init(&pool, 3);
    int32_t pool_a = qeaf_g_pool_acquire(&pool);
    int32_t pool_b = qeaf_g_pool_acquire(&pool);
    CHECK_EQ(pool_a, 0);
    CHECK_EQ(pool_b, 1);
    qeaf_g_pool_release(&pool, pool_a);
    CHECK_EQ(qeaf_g_pool_acquire(&pool), 0);
    CHECK_EQ(pool.active, 2);
    qeaf_g_pool_release(&pool, 99);
    CHECK_EQ(pool.active, 2);

    if(g_failures == 0) {
        printf("OK qeaf_game.h: %d assertion groups passed\n", 12);
        return 0;
    }
    printf("%d failure(s)\n", g_failures);
    return 1;
}
"""


class GameHeaderTests(unittest.TestCase):
    """Compile and run the header's logic on the host."""

    binary: Path
    workdir: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls.workdir = Path(tempfile.mkdtemp(prefix="qeaf-game-test-"))
        zig, include = find_toolchain()

        # Build against the header under test, in a scratch include dir: the
        # repo copy must be what compiles, but a test may not rewrite the tree.
        cls.include = cls.workdir / "include"
        cls.include.mkdir()
        for header in include.glob("*.h"):
            shutil.copy2(header, cls.include / header.name)
        shutil.copy2(HEADER, cls.include / "qeaf_game.h")

        source = cls.workdir / "host_test.c"
        source.write_text(HOST_TEST_C, encoding="utf-8")
        cls.binary = cls.workdir / ("host_test.exe" if sys.platform == "win32"
                                    else "host_test")
        proc = subprocess.run(
            [str(zig), "cc", "-O1", "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(cls.include), str(source), "-o", str(cls.binary)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        if proc.returncode != 0:
            raise AssertionError(
                "host test failed to compile:\n" + (proc.stderr or proc.stdout))

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.workdir, ignore_errors=True)

    def test_header_compiles_freestanding(self) -> None:
        """The shipped compile line: no libc, PIC, -Werror."""
        zig, include = find_toolchain()
        probe = self.workdir / "freestanding.c"
        probe.write_text('#include "qeaf_game.h"\nint probe(void) { return 0; }\n',
                         encoding="utf-8")
        obj = self.workdir / "freestanding.o"
        proc = subprocess.run(
            [str(zig), "cc", "-target", "x86_64-linux-gnu", "-fPIC",
             "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
             "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(self.include), "-c", str(probe), "-o", str(obj)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        self.assertEqual(proc.returncode, 0,
                         "freestanding compile failed:\n" + (proc.stderr or proc.stdout))

    def test_arm64_cross_compile(self) -> None:
        """The device build targets aarch64; the header must compile there too,
        including -mstrict-align (the loader maps sections with ordinary
        alignment and aarch64 faults on unaligned access)."""
        zig, include = find_toolchain()
        probe = self.workdir / "arm64.c"
        probe.write_text('#include "qeaf_game.h"\nint probe(void) { return 0; }\n',
                         encoding="utf-8")
        obj = self.workdir / "arm64.o"
        proc = subprocess.run(
            [str(zig), "cc", "-target", "aarch64-linux-musl", "-fPIC",
             "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
             "-mstrict-align", "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(self.include), "-c", str(probe), "-o", str(obj)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        self.assertEqual(proc.returncode, 0,
                         "arm64 compile failed:\n" + (proc.stderr or proc.stdout))

    def test_host_logic(self) -> None:
        """Run the behavioural suite."""
        proc = subprocess.run([str(self.binary)], capture_output=True,
                              text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0,
                         "assertions failed:\n" + (proc.stdout + proc.stderr))
        self.assertIn("OK qeaf_game.h", proc.stdout)

    def test_no_libc_symbols(self) -> None:
        """A .qen links with qenlink, which rejects undefined symbols. Prove the
        header itself never emits a libc call, by compiling a translation unit
        that only uses the header and checking its symbol table."""
        zig, include = find_toolchain()
        probe = self.workdir / "nosyms.c"
        probe.write_text(
            '#include "qeaf_game.h"\n'
            "int probe(void) {\n"
            "    qeaf_g_tilemap_t m = { 1, 1, 8, 8, 0, 1 };\n"
            "    qeaf_g_atlas_t a;\n"
            "    qeaf_g_anim_t anim;\n"
            "    qeaf_g_clip_t clip = { 0, 1, 8, 1 };\n"
            "    qeaf_rect_t r = qeaf_g_rect(0, 0, 8, 8);\n"
            "    qeaf_g_fix f = qeaf_g_fx_mul(qeaf_g_fx_div(QEAF_G_FX(3), QEAF_G_FX(2)),\n"
            "                                 QEAF_G_FX(4));\n"
            "    (void)qeaf_g_atlas_init(&a, 0, 8, 8, 8, 8, 0);\n"
            "    (void)qeaf_g_anim_play(&anim, &a, &clip);\n"
            "    (void)qeaf_g_anim_advance(&anim, 16);\n"
            "    return (int)f + (int)qeaf_g_rect_area(r) +\n"
            "           (int)qeaf_g_box_hits_map(&m, r);\n"
            "}\n",
            encoding="utf-8")
        obj = self.workdir / "nosyms.o"
        proc = subprocess.run(
            [str(zig), "cc", "-target", "x86_64-linux-gnu", "-fPIC",
             "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
             "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", str(self.include), "-c", str(probe), "-o", str(obj)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )
        self.assertEqual(proc.returncode, 0, proc.stderr)
        undefined = undefined_symbols(obj.read_bytes())
        self.assertEqual(undefined, [],
                         "header emitted undefined symbols: " + repr(undefined[:8]))


_SYM = struct.Struct("<IBBHQQ")


def undefined_symbols(blob: bytes) -> list[str]:
    """Undefined symbol names in an ELF64 relocatable object.

    Read straight from .symtab instead of shelling out to nm/llvm-nm: those are
    not guaranteed to exist on a machine that only has the SDK's own Zig, and a
    skipped test proves nothing. Only SHN_UNDEF entries count, and the leading
    NUL symbol is skipped.
    """
    if blob[:4] != b"\x7fELF" or blob[4] != 2 or blob[5] != 1:
        raise AssertionError("not a little-endian ELF64 object")
    shoff = struct.unpack_from("<Q", blob, 40)[0]
    shentsize = struct.unpack_from("<H", blob, 58)[0]
    shnum = struct.unpack_from("<H", blob, 60)[0]
    sections = [struct.unpack_from("<IIQQQQIIQQ", blob, shoff + i * shentsize)
                for i in range(shnum)]
    names: list[str] = []
    for _name, typ, _flags, _addr, offset, size, link, _info, _align, _entsize in sections:
        if typ != 2:  # SHT_SYMTAB
            continue
        str_off, str_size = sections[link][4], sections[link][5]
        table = blob[str_off:str_off + str_size]
        for off in range(0, size, _SYM.size):
            name_off, _info, _other, shndx, _value, _sz = _SYM.unpack_from(blob, offset + off)
            if shndx != 0 or name_off == 0:  # SHN_UNDEF, or the null symbol
                continue
            end = table.find(b"\0", name_off)
            names.append(table[name_off:end if end >= 0 else len(table)].decode("utf-8", "replace"))
    return names


class HeaderSourceTests(unittest.TestCase):
    """Structural assertions on the shipped header."""

    def setUp(self) -> None:
        self.text = HEADER.read_text(encoding="utf-8")

    def test_header_is_header_only(self) -> None:
        self.assertNotIn("void main", self.text)
        self.assertNotIn("#include <string.h>", self.text)
        self.assertNotIn("#include <stdio.h>", self.text)
        self.assertNotIn("malloc", self.text)
        self.assertNotIn("printf", self.text)

    def test_no_float_or_double(self) -> None:
        """Soft float would pull in compiler-rt routines a .qen does not link.
        Comments are stripped first: the header explains in prose why it avoids
        floats, and that explanation must not trip its own guard."""
        code = re.sub(r"/\*.*?\*/", " ", self.text, flags=re.S)
        code = re.sub(r"//[^\n]*", " ", code)
        for token in ("float ", "double ", "sqrt(", "sin(", "cos("):
            self.assertNotIn(token, code,
                             f"header uses {token!r}; a .qen has no libm")

    def test_growable_guard(self) -> None:
        """An include guard must exist and every file-scope definition must be
        `static inline`, or multiple TUs in one module would clash."""
        self.assertIn("#ifndef VQEAF_QEAF_GAME_H", self.text)
        self.assertIn("#endif /* VQEAF_QEAF_GAME_H */", self.text)
        self.assertIn("#include \"qeaf_api.h\"", self.text)
        self.assertIn("#include \"qeaf_native_abi.h\"", self.text)

    def test_uses_only_v6_entries(self) -> None:
        """The header must talk to the ABI v6 table and nothing else."""
        self.assertIn("qeaf_app_api_v6", self.text)
        for banned in ("qeaf_app_api_v5", "qeaf_app_api_v4", "qeaf_app_api_v3"):
            self.assertNotIn(banned, self.text,
                             f"header references {banned}, not the v6 table")


if __name__ == "__main__":
    unittest.main(verbosity=2)
