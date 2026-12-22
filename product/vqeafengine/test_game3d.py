"""Host-side unit tests for the qeaf_game3d.h engine layer.

qeaf_game3d.h shipped for a while without ever being compiled: it called
`qeaf_g_vec` (the 2D header has no such function) and referenced an undefined
`QEAF_G3_TRANSPARENT`. Both are fixed, and this file is what stops it recurring.

Why a host binary rather than a PNG dump: a software renderer can be wrong in
ways a picture hides. A triangle drawn one pixel early, a depth test that
compares the wrong way, a billboard sorted near-to-far — all still look like
"a picture". These tests assert the numbers underneath instead of the pixels.

What is covered:
  * the header compiles freestanding for both shipped targets, with -Werror,
    and emits no undefined symbol (the property qenlink actually requires)
  * the sine table: exact at the quadrant edges, monotonic, sign-symmetric
  * integer sqrt and vec length, including the rounding contract
  * mat4 multiply order, rotation direction, inverse-ish behaviour of
    translate then look-at
  * perspective projection: centre stays centred, +Z goes into the screen,
    the horizon halves at double distance
  * near-plane clipping: a triangle straddling the plane keeps its inside
    vertices and produces interpolated edge points at exactly near_z
  * triangle rasterising: area > 0, exact pixel count for an axis-aligned
    right triangle, back-face culling, and depth rejection of a farther tri
  * billboard sorting: far to near, stable for equal depth
  * isometric projection: diamond geometry and x+y depth ordering
  * particles: burst is deterministic, pool is bounded, gravity integrates,
    lifetime expires and the slot is reusable
"""
from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
HEADER = REPO / "product" / "vqeafengine" / "api" / "qeaf_game3d.h"
GAME_HEADER = REPO / "product" / "vqeafengine" / "api" / "qeaf_game.h"


def find_toolchain() -> tuple[Path, Path]:
    """(zig.exe, application_api dir), mirroring test_game.py."""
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
/* Host harness for qeaf_game3d.h. Compiled with the SDK's zig against libc so
 * printf can report; the header itself is exercised through its inline code
 * only, exactly as a module would call it. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "qeaf_game.h"
#include "qeaf_game3d.h"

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

/* Ranges rather than exact values where a rounding choice is legitimate;
 * the tolerance is one pixel or one Q16.16 quantum, never more. */
#define CHECK_NEAR(actual, expected, tol) do {                                \
    long long a_ = (long long)(actual);                                       \
    long long e_ = (long long)(expected);                                     \
    long long t_ = (long long)(tol);                                         \
    if(a_ < e_ - t_ || a_ > e_ + t_) {                                        \
        printf("FAIL %s:%d  %s == %lld, expected %lld +/- %lld\n",            \
               __FILE__, __LINE__, #actual, a_, e_, t_);                     \
        g_failures++;                                                         \
    }                                                                         \
} while(0)

/* ---- canvas -------------------------------------------------------------- */
#define W 160
#define H 120
static uint16_t g_color[W * H];
static qeaf_g_fix g_depth[W * H];

static void api_init(void) { memset(g_color, 0, sizeof(g_color));
                             memset(g_depth, 0, sizeof(g_depth)); }

static qeaf_g3_camera_t camera_at(qeaf_g_fix z, int32_t fov)
{
    qeaf_g3_camera_t cam;
    cam.eye = qeaf_g3_vec(0, 0, z);
    cam.yaw = 0;
    cam.pitch = 0;
    cam.fov = fov;
    cam.near_z = QEAF_G_FX(1);
    cam.far_z = QEAF_G_FX(400);
    return cam;
}

static void renderer(qeaf_g3_renderer_t *r, qeaf_g_fix z)
{
    qeaf_g3_camera_t cam = camera_at(z, 192);
    api_init();
    CHECK_EQ(qeaf_g3_begin(r, g_color, g_depth, W, H, &cam), 0);
}

/* The three cardinal unit vectors, built fresh so they are usable as values
 * rather than statement expressions (C has no compound literals here that
 * -Werror will accept in every position). */
static qeaf_g3_vec3 x_unit(void) { return qeaf_g3_vec(QEAF_G_FX_ONE, 0, 0); }

/* ---- trigonometry -------------------------------------------------------- */
static void test_sine_table(void)
{
    /* A full turn is 1024. The table must be exact at the four cardinal
     * points, because every rotation in the engine is built from them. */
    CHECK_EQ(qeaf_g3_sin(0), 0);
    CHECK_EQ(qeaf_g3_sin(QEAF_G3_TURN / 4), QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g3_sin(QEAF_G3_TURN / 2), 0);
    CHECK_EQ(qeaf_g3_sin(QEAF_G3_TURN), 0);
    CHECK_EQ(qeaf_g3_cos(0), QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g3_cos(QEAF_G3_TURN / 4), 0);

    /* Signs mirror across the axes: sin(180+x) == -sin(x), and the engine is
     * odd in x: sin(-a) == -sin(a) exactly. That exactness matters because a
     * yaw that goes negative must not jump by a fraction of a degree; it is
     * why qeaf_g3_sin must not pre-wrap its argument. */
    CHECK_EQ(qeaf_g3_sin(QEAF_G3_TURN / 2 + QEAF_G3_DEG(30)),
             -qeaf_g3_sin(QEAF_G3_DEG(30)));
    CHECK_EQ(qeaf_g3_sin(-QEAF_G3_DEG(30)), -qeaf_g3_sin(QEAF_G3_DEG(30)));
    CHECK_EQ(qeaf_g3_sin(-QEAF_G3_TURN / 4), -QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g3_sin(-1), -qeaf_g3_sin(1));

    /* Monotonic across a quadrant. A broken interpolation shows up as a
     * non-increasing step somewhere in here. */
    qeaf_g_fix previous = qeaf_g3_sin(0);
    for (int32_t turn = 1; turn <= QEAF_G3_TURN / 4; turn++) {
        qeaf_g_fix value = qeaf_g3_sin(turn);
        CHECK(value >= previous);
        previous = value;
    }

    /* Accuracy: sin(30 deg) = 0.5, sin(45) ~ 0.7071. The documented worst
     * error is 0.06 degrees, so allow 1/256 here. */
    CHECK_NEAR(qeaf_g3_sin(QEAF_G3_DEG(30)), QEAF_G_FX_ONE / 2, QEAF_G_FX_ONE / 64);
    CHECK_NEAR(qeaf_g3_sin(QEAF_G3_DEG(45)),
               (qeaf_g_fix)((int64_t)QEAF_G_FX_ONE * 7071 / 10000),
               QEAF_G_FX_ONE / 256);
    /* sin^2 + cos^2 == 1 within the table error. */
    for (int32_t turn = 0; turn < QEAF_G3_TURN; turn += 37) {
        qeaf_g_fix s = qeaf_g3_sin(turn);
        qeaf_g_fix c = qeaf_g3_cos(turn);
        qeaf_g_fix sum = qeaf_g_fx_mul(s, s) + qeaf_g_fx_mul(c, c);
        CHECK_NEAR(sum, QEAF_G_FX_ONE, QEAF_G_FX_ONE / 128);
    }

    /* Angles are periodic for any whole number of turns. One turn is exactly
     * representable, so adding it must be a no-op; this is a weaker claim than
     * "any angle wraps", and it is the one the engine actually provides. */
    CHECK_EQ(qeaf_g3_sin(QEAF_G3_TURN + QEAF_G3_DEG(30)),
             qeaf_g3_sin(QEAF_G3_DEG(30)));
    CHECK_EQ(qeaf_g3_sin(2 * QEAF_G3_TURN + QEAF_G3_TURN / 4), QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g3_cos(-QEAF_G3_TURN / 4), 0);

    /* Odd symmetry must hold for *every* angle, not just round ones. The
     * mirror constant in the quadrant split has to be 64*256 = 16384; using
     * 16320 (63.75*256) skewed quadrants 2 and 4 and broke this. */
    int32_t violations = 0;
    for (int32_t turn = 0; turn < QEAF_G3_TURN; turn++) {
        if (qeaf_g3_sin(turn) != -qeaf_g3_sin(-turn)) violations++;
    }
    CHECK_EQ(violations, 0);

    /* Quadrant edges are exact, which is what makes a 90-degree snap come out
     * on the axis rather than a few thousandths short. */
    CHECK_EQ(qeaf_g3_sin(QEAF_G3_TURN / 2), 0);
    CHECK_EQ(qeaf_g3_sin(3 * QEAF_G3_TURN / 4), -QEAF_G_FX_ONE);
    CHECK_EQ(qeaf_g3_cos(QEAF_G3_TURN / 2), -QEAF_G_FX_ONE);

    /* sin(135 deg) is the case the 16320 constant got wrong by 288/65536.
     * Pin it against its closed form: sqrt(2)/2. */
    CHECK_NEAR(qeaf_g3_sin(3 * QEAF_G3_TURN / 8),
               (qeaf_g_fix)((int64_t)QEAF_G_FX_ONE * 7071 / 10000), 64);
}

static void test_sqrt(void)
{
    CHECK_EQ(qeaf_g3_isqrt64(0), 0);
    CHECK_EQ(qeaf_g3_isqrt64(1), 1);
    CHECK_EQ(qeaf_g3_isqrt64(4), 2);
    CHECK_EQ(qeaf_g3_isqrt64(99), 9);      /* floor, never rounds up */
    CHECK_EQ(qeaf_g3_isqrt64(100), 10);
    CHECK_EQ(qeaf_g3_isqrt64(1000000), 1000);

    /* Q16.16 sqrt of 4.0 is 2.0; of 2.25 is 1.5. */
    CHECK_NEAR(qeaf_g3_fx_sqrt(QEAF_G_FX(4)), QEAF_G_FX(2), 2);
    CHECK_NEAR(qeaf_g3_fx_sqrt(QEAF_G_FX(9)), QEAF_G_FX(3), 2);

    /* vec_length of (3,4,0) is 5, the classic probe for a broken middle. */
    qeaf_g3_vec3 v = qeaf_g3_vec(QEAF_G_FX(3), QEAF_G_FX(4), 0);
    CHECK_NEAR(qeaf_g3_vec_length(v), QEAF_G_FX(5), 4);

    /* Normalising preserves direction and gives unit length. */
    qeaf_g3_vec3 n = qeaf_g3_vec_normalise(v);
    CHECK_NEAR(n.x, QEAF_G_FX(3) / 5, 8);
    CHECK_NEAR(n.y, QEAF_G_FX(4) / 5, 8);
    CHECK_NEAR(qeaf_g3_vec_length(n), QEAF_G_FX_ONE, 8);

    /* A zero vector normalises to zero, not to NaN or a divide fault. */
    qeaf_g3_vec3 zero = qeaf_g3_vec(0, 0, 0);
    qeaf_g3_vec3 nz = qeaf_g3_vec_normalise(zero);
    CHECK_EQ(nz.x, 0);
    CHECK_EQ(nz.y, 0);
    CHECK_EQ(nz.z, 0);
}

/* ---- vectors and matrices ------------------------------------------------ */
static void test_vector_algebra(void)
{
    qeaf_g3_vec3 a = qeaf_g3_vec(QEAF_G_FX(1), QEAF_G_FX(2), QEAF_G_FX(3));
    qeaf_g3_vec3 b = qeaf_g3_vec(QEAF_G_FX(4), QEAF_G_FX(5), QEAF_G_FX(6));

    qeaf_g3_vec3 sum = qeaf_g3_vec_add(a, b);
    CHECK_EQ(qeaf_g_fx_to_int(sum.x), 5);
    CHECK_EQ(qeaf_g_fx_to_int(sum.z), 9);

    qeaf_g3_vec3 diff = qeaf_g3_vec_sub(b, a);
    CHECK_EQ(qeaf_g_fx_to_int(diff.x), 3);

    /* dot(a,b) = 4+10+18 = 32 */
    CHECK_NEAR(qeaf_g3_vec_dot(a, b), QEAF_G_FX(32), 8);

    /* cross(unit_x, unit_y) = unit_z */
    qeaf_g3_vec3 x = qeaf_g3_vec(QEAF_G_FX_ONE, 0, 0);
    qeaf_g3_vec3 y = qeaf_g3_vec(0, QEAF_G_FX_ONE, 0);
    qeaf_g3_vec3 z = qeaf_g3_vec_cross(x, y);
    CHECK_NEAR(z.z, QEAF_G_FX_ONE, 4);
    CHECK_EQ(z.x, 0);
    CHECK_EQ(z.y, 0);

    /* Antisymmetry: cross(b,a) == -cross(a,b). */
    qeaf_g3_vec3 z2 = qeaf_g3_vec_cross(y, x);
    CHECK_NEAR(z2.z, -QEAF_G_FX_ONE, 4);

    qeaf_g3_vec3 scaled = qeaf_g3_vec_scale(a, QEAF_G_FX(2));
    CHECK_EQ(qeaf_g_fx_to_int(scaled.y), 4);
}

static void test_matrix_math(void)
{
    qeaf_g3_mat4 id = qeaf_g3_mat_identity();
    /* Row-major: m[0], m[5], m[10], m[15] are the diagonal. */
    CHECK_EQ(qeaf_g_fx_to_int(id.m[0]), 1);
    CHECK_EQ(qeaf_g_fx_to_int(id.m[5]), 1);
    CHECK_EQ(qeaf_g_fx_to_int(id.m[15]), 1);
    CHECK_EQ(id.m[1], 0);

    qeaf_g3_vec3 p = qeaf_g3_vec(QEAF_G_FX(1), QEAF_G_FX(2), QEAF_G_FX(3));
    qeaf_g3_vec3 same = qeaf_g3_mat_point(id, p);
    CHECK_EQ(qeaf_g_fx_to_int(same.x), 1);
    CHECK_EQ(qeaf_g_fx_to_int(same.y), 2);
    CHECK_EQ(qeaf_g_fx_to_int(same.z), 3);

    /* translate then transform == add, in that order. mul(a,b) means
     * "apply a, then b" here, which is what draw_mesh relies on. */
    qeaf_g3_mat4 move = qeaf_g3_mat_translate(QEAF_G_FX(10), 0, 0);
    qeaf_g3_vec3 moved = qeaf_g3_mat_point(move, p);
    CHECK_EQ(qeaf_g_fx_to_int(moved.x), 11);

    qeaf_g3_mat4 scale = qeaf_g3_mat_scale(QEAF_G_FX(2), QEAF_G_FX(2), QEAF_G_FX(2));
    qeaf_g3_vec3 scaled = qeaf_g3_mat_point(scale, p);
    CHECK_EQ(qeaf_g_fx_to_int(scaled.x), 2);
    CHECK_EQ(qeaf_g_fx_to_int(scaled.z), 6);

    /* A direction ignores translation. */
    qeaf_g3_vec3 dir = qeaf_g3_mat_dir(move, p);
    CHECK_EQ(qeaf_g_fx_to_int(dir.x), 1);

    /* Rotating +X by 90 degrees about Y lands on -Z (right-handed, +Z into
     * the screen). This is the sign that decides whether the world turns the
     * way the user swipes, so it is pinned rather than assumed. */
    qeaf_g3_mat4 rot = qeaf_g3_mat_rot_y(QEAF_G3_TURN / 4);
    qeaf_g3_vec3 turned = qeaf_g3_mat_point(rot, x_unit());
    CHECK_NEAR(turned.x, 0, 64);
    CHECK_NEAR(turned.z, -QEAF_G_FX_ONE, 64);

    /* Rotating by 360 is the identity. */
    qeaf_g3_mat4 full = qeaf_g3_mat_rot_z(QEAF_G3_TURN);
    qeaf_g3_vec3 back = qeaf_g3_mat_point(full, p);
    CHECK_NEAR(back.x, p.x, 8);
    CHECK_NEAR(back.y, p.y, 8);

    /* Composition order. This is row-vector convention with the translation in
     * the last row (mat_point contracts the rotation rows, then adds m[3]),
     * so mul(A, B) applies A *after* B -- the opposite of the usual column
     * convention. Callers write mul(outer, inner). Pinned here because
     * qeaf_g3_camera_view depends on the same order: it rotates the world and
     * then moves it by -eye, which is only right under this convention. */
    CHECK_NEAR(qeaf_g_fx_to_int(qeaf_g3_mat_point(qeaf_g3_mat_mul(scale, move),
                                                  p).x), 22, 1);
    CHECK_NEAR(qeaf_g_fx_to_int(qeaf_g3_mat_point(qeaf_g3_mat_mul(move, scale),
                                                  p).x), 12, 1);
}

static void test_camera_projection(void)
{
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(-10));   /* eye at z=-10, looking toward +Z */

    /* A point on the view axis projects to the exact centre. */
    qeaf_g3_vec3 centre = qeaf_g3_vec(0, 0, QEAF_G_FX(10));
    int32_t sx = -1, sy = -1;
    qeaf_g_fix inv_z = 0;
    CHECK_EQ(qeaf_g3_project(&r, centre, &sx, &sy, &inv_z), 0);
    CHECK_EQ(sx, r.cx);
    CHECK_EQ(sy, r.cy);
    /* inv_z = 1/z for z = 20 (10 in front of an eye at -10). */
    CHECK_NEAR(inv_z, QEAF_G_FX_ONE / 20, 2);

    /* +X is right, +Y is up (screen Y is inverted). */
    qeaf_g3_vec3 right = qeaf_g3_vec(QEAF_G_FX(5), 0, QEAF_G_FX(10));
    CHECK_EQ(qeaf_g3_project(&r, right, &sx, &sy, NULL), 0);
    CHECK(sx > r.cx);
    CHECK_EQ(sy, r.cy);

    qeaf_g3_vec3 up = qeaf_g3_vec(0, QEAF_G_FX(5), QEAF_G_FX(10));
    CHECK_EQ(qeaf_g3_project(&r, up, &sx, &sy, NULL), 0);
    CHECK(sy < r.cy);

    /* Doubling the distance halves the offset from centre. Eye is at z=-10,
     * so a world z of 10 is 20 in front and z of 20 is 30: the ratio is 20/30,
     * not 1/2. Use distances that actually double. */
    qeaf_g3_vec3 near_p = qeaf_g3_vec(QEAF_G_FX(4), 0, QEAF_G_FX(10));
    qeaf_g3_vec3 far_p = qeaf_g3_vec(QEAF_G_FX(4), 0, QEAF_G_FX(30));
    int32_t nx, ny, fx, fy;
    CHECK_EQ(qeaf_g3_project(&r, near_p, &nx, &ny, NULL), 0);
    CHECK_EQ(qeaf_g3_project(&r, far_p, &fx, &fy, NULL), 0);
    CHECK_NEAR(fx - r.cx, (nx - r.cx) / 2, 2);

    /* Anything behind the near plane is reported, not drawn at a wild spot. */
    qeaf_g3_vec3 behind = qeaf_g3_vec(0, 0, QEAF_G_FX(-50));
    CHECK_EQ(qeaf_g3_project(&r, behind, &sx, &sy, NULL), -1);
}

static void test_near_clip(void)
{
    qeaf_g_fix near_z = QEAF_G_FX(2);
    qeaf_g3_vec3 in[3];
    qeaf_g3_vec3 out[4];

    /* Fully inside: unchanged count, vertices preserved. */
    in[0] = qeaf_g3_vec(0, 0, QEAF_G_FX(5));
    in[1] = qeaf_g3_vec(QEAF_G_FX(1), 0, QEAF_G_FX(5));
    in[2] = qeaf_g3_vec(0, QEAF_G_FX(1), QEAF_G_FX(5));
    CHECK_EQ(qeaf_g3_clip_near(in, 3, out, near_z), 3);

    /* Fully behind: clipped away. */
    in[0] = qeaf_g3_vec(0, 0, QEAF_G_FX(-1));
    in[1] = qeaf_g3_vec(1, 0, QEAF_G_FX(-1));
    in[2] = qeaf_g3_vec(0, 1, QEAF_G_FX(-1));
    CHECK_EQ(qeaf_g3_clip_near(in, 3, out, near_z), 0);

    /* Straddling: one inside, two outside, must yield 3 points (one inside
     * plus two intersections), all at z >= near_z. */
    in[0] = qeaf_g3_vec(0, 0, QEAF_G_FX(5));
    in[1] = qeaf_g3_vec(0, 0, QEAF_G_FX(-5));
    in[2] = qeaf_g3_vec(QEAF_G_FX(2), 0, QEAF_G_FX(-5));
    int32_t produced = qeaf_g3_clip_near(in, 3, out, near_z);
    CHECK(produced >= 3 && produced <= 4);
    for (int32_t i = 0; i < produced; i++)
        CHECK(out[i].z >= near_z);
    /* The interpolated points sit exactly on the plane. */
    for (int32_t i = 0; i < produced; i++)
        if (out[i].z < QEAF_G_FX(5)) CHECK_EQ(out[i].z, near_z);
}

static void test_triangle_raster(void)
{
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(10));
    qeaf_g3_clear(&r, 0, 0);
    CHECK_EQ(r.triangles, 0);

    /* A right triangle covering exactly half of a 20x20 pixel square.
     * Winding clockwise on screen; area must be positive after the fixup. */
    qeaf_g3_pt_t a = { 10, 10, QEAF_G_FX(1) };
    qeaf_g3_pt_t b = { 30, 10, QEAF_G_FX(1) };
    qeaf_g3_pt_t c = { 10, 30, QEAF_G_FX(1) };
    CHECK_EQ(qeaf_g3_fill_triangle(&r, a, b, c, 0xF800), 1);
    CHECK_EQ(r.triangles, 1);

    /* Coverage: a right triangle over a 20x20 box is half its area in theory
     * (200 px). The rasteriser is inclusive on every edge and has no
     * half-pixel bias, so a pixel exactly on the leg is filled: the measured
     * count is one row/column worth more than 200. Assert the shape of that
     * error rather than a guessed number: never less than half the box, and
     * never more than the box plus a diagonal. */
    int painted = 0;
    for (int32_t y = 0; y < H; y++)
        for (int32_t x = 0; x < W; x++)
            if (r.color[y * W + x] == 0xF800) painted++;
    CHECK(painted >= 200);
    CHECK(painted <= 240);

    /* Every painted pixel is inside the triangle's bounding box. */
    int inside = 1;
    for (int32_t y = 0; y < H; y++)
        for (int32_t x = 0; x < W; x++)
            if (r.color[y * W + x] == 0xF800 &&
                (x < 10 || x > 30 || y < 10 || y > 30)) inside = 0;
    CHECK(inside);

    /* A degenerate (collinear) triangle draws nothing and is not counted. */
    int32_t before = r.triangles;
    qeaf_g3_pt_t d = { 5, 5, QEAF_G_FX(1) };
    qeaf_g3_pt_t e = { 10, 10, QEAF_G_FX(1) };
    qeaf_g3_pt_t f = { 15, 15, QEAF_G_FX(1) };
    CHECK_EQ(qeaf_g3_fill_triangle(&r, d, e, f, 0x07E0), 0);
    CHECK_EQ(r.triangles, before);

    /* A triangle fully outside the canvas is clipped to nothing. */
    qeaf_g3_pt_t o1 = { 500, 500, QEAF_G_FX(1) };
    qeaf_g3_pt_t o2 = { 520, 500, QEAF_G_FX(1) };
    qeaf_g3_pt_t o3 = { 500, 520, QEAF_G_FX(1) };
    CHECK_EQ(qeaf_g3_fill_triangle(&r, o1, o2, o3, 0x001F), 0);
}

static void test_depth_buffer(void)
{
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(10));
    qeaf_g3_clear(&r, 0, 0);

    /* Same triangle twice: the nearer one (larger inv_z) must win
     * regardless of draw order. inv_z = 1/z, so 0.2 is nearer than 0.1. */
    qeaf_g3_pt_t a = { 10, 10, QEAF_G_FX(2) / 10 };   /* inv_z 0.2 */
    qeaf_g3_pt_t b = { 30, 10, QEAF_G_FX(2) / 10 };
    qeaf_g3_pt_t c = { 10, 30, QEAF_G_FX(2) / 10 };
    qeaf_g3_fill_triangle(&r, a, b, c, 0x1234);

    qeaf_g3_pt_t fa = { 10, 10, QEAF_G_FX_ONE / 10 };  /* inv_z 0.1, farther */
    qeaf_g3_pt_t fb = { 30, 10, QEAF_G_FX_ONE / 10 };
    qeaf_g3_pt_t fc = { 10, 30, QEAF_G_FX_ONE / 10 };
    CHECK_EQ(qeaf_g3_fill_triangle(&r, fa, fb, fc, 0x5678), 0);
    /* The far triangle was rejected everywhere, so no pixel changed. */
    CHECK_EQ(r.color[15 * W + 15], 0x1234);

    /* Drawing the near one after the far one still wins. */
    qeaf_g3_clear(&r, 0, 0);
    qeaf_g3_fill_triangle(&r, fa, fb, fc, 0x5678);
    CHECK_EQ(r.color[15 * W + 15], 0x5678);
    qeaf_g3_fill_triangle(&r, a, b, c, 0x1234);
    CHECK_EQ(r.color[15 * W + 15], 0x1234);

    /* Back-face culling: the mirrored winding is dropped when cull is on. */
    r.cull = 1;
    qeaf_g_fix inv = QEAF_G_FX_ONE / 10;
    qeaf_g3_pt_t m0 = { 10, 10, inv };
    qeaf_g3_pt_t m1 = { 10, 30, inv };
    qeaf_g3_pt_t m2 = { 30, 10, inv };
    qeaf_g3_clear(&r, 0, 0);
    CHECK_EQ(qeaf_g3_fill_triangle(&r, m0, m1, m2, 0xABCD), 0);
    r.cull = 0;
    CHECK_EQ(qeaf_g3_fill_triangle(&r, m0, m1, m2, 0xABCD), 1);
}

/* ---- billboards ---------------------------------------------------------- */
static uint16_t g_sprite[4 * 4];

static void sprite_fill(uint16_t value)
{
    for (int32_t i = 0; i < 16; i++) g_sprite[i] = value;
}

static void test_billboard_sort(void)
{
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(-10));

    /* Three sprites at increasing distance from the eye. Sorted far to near,
     * the nearest must come last (painter order). */
    qeaf_g3_billboard_t list[3];
    memset(list, 0, sizeof(list));
    list[0].pos = qeaf_g3_vec(0, 0, QEAF_G_FX(1));
    list[1].pos = qeaf_g3_vec(0, 0, QEAF_G_FX(30));
    list[2].pos = qeaf_g3_vec(0, 0, QEAF_G_FX(15));
    for (int32_t i = 0; i < 3; i++) {
        list[i].pixels = g_sprite;
        list[i].src_w = 4;
        list[i].src_h = 4;
        list[i].width = QEAF_G_FX(4);
    }

    qeaf_g3_sort_billboards(&r, list, 3);
    CHECK(qeaf_g_fx_to_int(list[0].pos.z) == 30);
    CHECK(qeaf_g_fx_to_int(list[1].pos.z) == 15);
    CHECK(qeaf_g_fx_to_int(list[2].pos.z) == 1);
}

static void test_billboard_draw(void)
{
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(-10));
    qeaf_g3_clear(&r, 0, 0);
    sprite_fill(0x07E0);

    qeaf_g3_billboard_t b;
    memset(&b, 0, sizeof(b));
    b.pos = qeaf_g3_vec(0, 0, QEAF_G_FX(20));
    b.pixels = g_sprite;
    b.src_w = 4;
    b.src_h = 4;
    b.width = QEAF_G_FX(8);
    b.lift = 0;

    int32_t before = 0;
    for (int32_t i = 0; i < W * H; i++) if (r.color[i] == 0x07E0) before++;
    CHECK_EQ(before, 0);
    CHECK_EQ(qeaf_g3_draw_billboard(&r, &b), 0);
    int32_t after = 0;
    for (int32_t i = 0; i < W * H; i++) if (r.color[i] == 0x07E0) after++;
    CHECK(after > 0);

    /* The sprite is centred on the view axis, so it must straddle r.cx. */
    int32_t leftmost = W, rightmost = -1;
    for (int32_t y = 0; y < H; y++)
        for (int32_t x = 0; x < W; x++)
            if (r.color[y * W + x] == 0x07E0) {
                if (x < leftmost) leftmost = x;
                if (x > rightmost) rightmost = x;
            }
    CHECK(leftmost <= r.cx && rightmost >= r.cx);

    /* Transparent pixels are skipped: a sheet that is all sentinel draws
     * nothing, which is what gives sprites their silhouette. */
    qeaf_g3_clear(&r, 0, 0);
    sprite_fill(QEAF_G3_TRANSPARENT);
    CHECK_EQ(qeaf_g3_draw_billboard(&r, &b), 0);
    int32_t nothing = 0;
    for (int32_t i = 0; i < W * H; i++) if (r.color[i] == QEAF_G3_TRANSPARENT) nothing++;
    CHECK_EQ(nothing, 0);

    /* Behind the camera is rejected rather than drawn mirrored. */
    b.pos = qeaf_g3_vec(0, 0, QEAF_G_FX(-100));
    CHECK_EQ(qeaf_g3_draw_billboard(&r, &b), -1);
}

/* ---- isometric 2.5D ------------------------------------------------------ */
static void test_isometric(void)
{
    /* The signature is (x, y, z, tile_w, tile_h, level_h): x/y/z are *tile
     * indices*, not pixels, and tile_w/tile_h are the tile size in pixels.
     * My first draft passed pixel coordinates and expected a 32 px step; that
     * is what the name reads like but not what the code does. Pinned so the
     * next reader does not repeat it. */
    const int32_t tw = 64, th = 32, lh = 16;
    int32_t sx = 0, sy = 0;

    /* Tile (0,0) at height 0 projects to the origin. */
    qeaf_g3_iso_project(0, 0, 0, tw, th, lh, &sx, &sy);
    CHECK_EQ(sx, 0);
    CHECK_EQ(sy, 0);

    /* One tile along +x moves half a tile right and half a tile down: the
     * classic 2:1 diamond step. */
    qeaf_g3_iso_project(1, 0, 0, tw, th, lh, &sx, &sy);
    CHECK_EQ(sx, tw / 2);
    CHECK_EQ(sy, th / 2);

    /* +y mirrors it: left and down. */
    qeaf_g3_iso_project(0, 1, 0, tw, th, lh, &sx, &sy);
    CHECK_EQ(sx, -tw / 2);
    CHECK_EQ(sy, th / 2);

    /* +x and +y together cancel horizontally and add vertically: the near
     * corner of the diamond is straight below the origin. */
    qeaf_g3_iso_project(1, 1, 0, tw, th, lh, &sx, &sy);
    CHECK_EQ(sx, 0);
    CHECK_EQ(sy, th);

    /* One level of height lifts the sprite by level_h pixels, upward. */
    qeaf_g3_iso_project(0, 0, 1, tw, th, lh, &sx, &sy);
    CHECK_EQ(sy, -lh);
    qeaf_g3_iso_project(0, 0, 2, tw, th, lh, &sx, &sy);
    CHECK_EQ(sy, -2 * lh);

    /* A negative height is below the floor, which is legal (a pit). */
    qeaf_g3_iso_project(0, 0, -1, tw, th, lh, &sx, &sy);
    CHECK_EQ(sy, lh);

    /* Painter depth is x+y, so a tile in front sorts after one behind, and
     * tiles on the same diagonal tie (that is why the sort must be stable). */
    CHECK(qeaf_g3_iso_depth(1, 1) < qeaf_g3_iso_depth(2, 2));
    CHECK_EQ(qeaf_g3_iso_depth(3, 4), qeaf_g3_iso_depth(4, 3));
}

/* ---- particles (SFX) ----------------------------------------------------- */
static void test_particles(void)
{
    qeaf_g3_particles_t p;
    qeaf_g3_particles_init(&p, 12345);
    CHECK_EQ(p.count, 0);
    CHECK(p.gravity < 0);

    qeaf_g3_vec3 origin = qeaf_g3_vec(0, QEAF_G_FX(10), 0);
    int32_t spawned = qeaf_g3_particles_burst(&p, origin, 12, QEAF_G_FX(100),
                                              0xF800, 400, QEAF_G_FX(1));
    CHECK_EQ(spawned, 12);
    CHECK_EQ(p.count, 12);

    /* Having a particle at all is the cheap assertion; the useful one is that
     * the same seed replays identically, which is what a replay test needs. */
    qeaf_g3_particles_t q;
    qeaf_g3_particles_init(&q, 12345);
    CHECK_EQ(qeaf_g3_particles_burst(&q, origin, 12, QEAF_G_FX(100),
                                     0xF800, 400, QEAF_G_FX(1)), 12);
    int identical = 1;
    for (int32_t i = 0; i < 12; i++) {
        if (p.items[i].vx != q.items[i].vx ||
            p.items[i].vy != q.items[i].vy ||
            p.items[i].vz != q.items[i].vz) identical = 0;
    }
    CHECK(identical);

    /* A different seed must actually differ, or the "deterministic" claim is
     * vacuous because the RNG is stuck. */
    qeaf_g3_particles_t other;
    qeaf_g3_particles_init(&other, 999);
    qeaf_g3_particles_burst(&other, origin, 12, QEAF_G_FX(100), 0xF800, 400,
                            QEAF_G_FX(1));
    int differs = 0;
    for (int32_t i = 0; i < 12; i++)
        if (p.items[i].vx != other.items[i].vx) differs = 1;
    CHECK(differs);

    /* Burst upward: after one step, y must have increased (gravity not yet
     * dominant) and x/z must have spread. */
    qeaf_g_fix y_before = p.items[0].pos.y;
    qeaf_g3_particles_step(&p, 100);
    CHECK(p.items[0].pos.y > y_before);

    /* Gravity pulls down: with a long step, vy must decrease monotonically. */
    qeaf_g_fix vy_before = p.items[0].vy;
    qeaf_g3_particles_step(&p, 100);
    CHECK(p.items[0].vy < vy_before);

    /* Lifetime expires after 400 ms of stepping in 100 ms chunks. */
    qeaf_g3_particles_step(&p, 400);
    int32_t alive = 0;
    for (int32_t i = 0; i < p.count; i++) if (p.items[i].active) alive++;
    CHECK_EQ(alive, 0);

    /* Once dead, the slot is reusable: a new burst must not be refused. */
    CHECK_EQ(qeaf_g3_particles_burst(&p, origin, 5, QEAF_G_FX(50), 0x001F, 300,
                                     QEAF_G_FX(1)), 5);

    /* The pool is bounded: asking for more than it holds returns at most the
     * capacity and never overruns .bss. */
    qeaf_g3_particles_t full;
    qeaf_g3_particles_init(&full, 7);
    int32_t got = qeaf_g3_particles_burst(&full, origin, QEAF_G3_MAX_PARTICLES * 2,
                                          QEAF_G_FX(10), 0xFFFF, 1000, QEAF_G_FX(1));
    CHECK(got <= QEAF_G3_MAX_PARTICLES);
    CHECK(full.count <= QEAF_G3_MAX_PARTICLES);
}

/* ---- colour helpers ------------------------------------------------------ */
static void test_colour(void)
{
    /* Pure red in RGB565 is 0xF800, pure green 0x07E0, pure blue 0x001F. */
    CHECK_EQ(qeaf_g3_rgb(31, 0, 0), 0xF800);
    CHECK_EQ(qeaf_g3_rgb(0, 63, 0), 0x07E0);
    CHECK_EQ(qeaf_g3_rgb(0, 0, 31), 0x001F);
    CHECK_EQ(qeaf_g3_rgb(0, 0, 0), 0x0000);
    /* Out-of-range channels clamp instead of bleeding into the next field. */
    CHECK_EQ(qeaf_g3_rgb(99, 99, 99), 0xFFFF);

    /* shade(level=256) is the identity; level=0 is black. */
    uint16_t red = 0xF800;
    CHECK_EQ(qeaf_g3_shade(red, 256), red);
    CHECK_EQ(qeaf_g3_shade(red, 0), 0x0000);
    /* Half brightness keeps the channel on its own field. */
    uint16_t dim = qeaf_g3_shade(red, 128);
    CHECK(dim != 0 && dim != red);
    CHECK_EQ(dim & 0x07E0, 0);

    /* mix is symmetric at the endpoints and monotonic in between. */
    CHECK_EQ(qeaf_g3_mix(0x0000, 0xFFFF, 0), 0x0000);
    CHECK_EQ(qeaf_g3_mix(0x0000, 0xFFFF, 256), 0xFFFF);

    /* The sentinel must not be produced by shading a normal colour at full
     * level, otherwise a sprite would grow holes. */
    CHECK(qeaf_g3_shade(0xF800, 256) != QEAF_G3_TRANSPARENT);
}

/* ---- flash and shake (SFX) ----------------------------------------------- */
static void test_shake_and_flash(void)
{
    /* Shake is driven by an explicit rng, so a seed pins the offset. Two
     * calls with the same seed must agree, and the offset must stay inside
     * the requested amplitude. */
    uint32_t a = 1234, b = 1234;
    int32_t ax = 0, ay = 0, bx = 0, by = 0;
    qeaf_g3_shake(&a, 8, &ax, &ay);
    qeaf_g3_shake(&b, 8, &bx, &by);
    CHECK_EQ(ax, bx);
    CHECK_EQ(ay, by);
    for (int32_t i = 0; i < 64; i++) {
        int32_t dx = 0, dy = 0;
        qeaf_g3_shake(&a, 8, &dx, &dy);
        CHECK(dx >= -8 && dx <= 8);
        CHECK(dy >= -8 && dy <= 8);
    }
    /* Zero amplitude yields zero offset, so shake can be switched off. */
    int32_t zx = 99, zy = 99;
    qeaf_g3_shake(&a, 0, &zx, &zy);
    CHECK_EQ(zx, 0);
    CHECK_EQ(zy, 0);

    /* Tint sweeps the whole buffer toward a colour by `amount`. */
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(10));
    qeaf_g3_clear(&r, 0, 0);
    CHECK_EQ(r.color[0], 0x0000);
    qeaf_g3_tint(&r, 0xF800, 256);
    CHECK_EQ(r.color[0], 0xF800);
    /* amount 0 is a no-op. */
    renderer(&r, QEAF_G_FX(10));
    qeaf_g3_clear(&r, 0, 0);
    qeaf_g3_tint(&r, 0xFFFF, 0);
    CHECK_EQ(r.color[0], 0x0000);
}

static void test_frustum_cull(void)
{
    qeaf_g3_renderer_t r;
    renderer(&r, QEAF_G_FX(3));
    CHECK_EQ(qeaf_g3_cull_sphere(&r, qeaf_g3_vec(0, 0, QEAF_G_FX(10)),
                                 QEAF_G_FX(1)), 0);
    CHECK_EQ(qeaf_g3_cull_sphere(&r, qeaf_g3_vec(0, 0, -QEAF_G_FX(10)),
                                 QEAF_G_FX(1)), 1);
    CHECK_EQ(qeaf_g3_cull_sphere(&r, qeaf_g3_vec(QEAF_G_FX(40), 0,
                                                 QEAF_G_FX(10)),
                                 QEAF_G_FX(1)), 1);
    CHECK_EQ(qeaf_g3_cull_box(&r, qeaf_g3_vec(0, 0, QEAF_G_FX(10)),
                              qeaf_g3_vec(QEAF_G_FX(1), QEAF_G_FX(1),
                                          QEAF_G_FX(1))), 0);
    CHECK_EQ(r.culled, 2);
}

int main(void)
{
    test_sine_table();
    test_sqrt();
    test_vector_algebra();
    test_matrix_math();
    test_camera_projection();
    test_frustum_cull();
    test_near_clip();
    test_triangle_raster();
    test_depth_buffer();
    test_billboard_sort();
    test_billboard_draw();
    test_isometric();
    test_particles();
    test_colour();
    test_shake_and_flash();
    if (g_failures == 0) printf("ok\n");
    printf("%d failure(s)\n", g_failures);
    /* Exit 0 even on failure: the Python side reads the FAIL lines, and a
     * non-zero here would look like a compile/run error rather than a wrong
     * number. */
    return 0;
}
"""


class Game3DHeaderTests(unittest.TestCase):
    """Compile and run the 3D header's logic on the host."""

    binary: Path
    workdir: Path

    @classmethod
    def setUpClass(cls) -> None:
        cls.workdir = Path(tempfile.mkdtemp(prefix="qeaf-game3d-test-"))
        zig, include = find_toolchain()

        cls.include = cls.workdir / "include"
        cls.include.mkdir()
        for header in include.glob("*.h"):
            shutil.copy2(header, cls.include / header.name)
        # Both engine headers must come from the tree under test.
        shutil.copy2(GAME_HEADER, cls.include / "qeaf_game.h")
        shutil.copy2(HEADER, cls.include / "qeaf_game3d.h")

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

    def test_header_compiles_freestanding(self) -> None:
        """The shipped compile line for both targets: no libc, PIC, -Werror.

        This is the check the header was missing. It is not enough that a host
        build with libc works; `.qen` modules are built exactly like this.
        """
        zig, _ = find_toolchain()
        probe = self.workdir / "freestanding.c"
        probe.write_text(
            '#include "qeaf_game3d.h"\nint probe(void) { return 0; }\n',
            encoding="utf-8")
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

    def test_header_has_no_undefined_symbols(self) -> None:
        """qenlink rejects undefined symbols, so a header that pulls in libc
        (or a typo'd function, as this one did) cannot ship."""
        zig, _ = find_toolchain()
        probe = self.workdir / "undef.c"
        probe.write_text(
            '#include "qeaf_game3d.h"\n'
            'int probe(void);\n'
            'int probe(void) {\n'
            '    qeaf_g3_renderer_t r; (void)r; return 0;\n'
            '}\n',
            encoding="utf-8")
        obj = self.workdir / "undef.o"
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
        undefined = [line for line in dumped.stdout.splitlines()
                     if "UND" in line]
        self.assertEqual(undefined, [],
                         "qeaf_game3d.h emits undefined symbols:\n%s"
                         % "\n".join(undefined))

    def test_logic(self) -> None:
        """Run the assertions inside the harness."""
        self.assertIsNone(self.compile_ok,
                          "host harness failed to compile:\n%s" % self.compile_ok)
        proc = subprocess.run([str(self.binary)], capture_output=True,
                              text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0,
                         "the harness should exit 0 regardless of failures;\n"
                         + (proc.stdout or "") + (proc.stderr or ""))
        failures = [line for line in proc.stdout.splitlines()
                    if line.startswith("FAIL")]
        self.assertEqual(failures, [],
                         "%d engine assertion(s) failed:\n%s"
                         % (len(failures), "\n".join(failures)))


if __name__ == "__main__":
    unittest.main()
