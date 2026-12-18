# 2.5D and 3D layer — `qeaf_game3d.h`

A 2.5D/3D renderer that ships **inside** the SDK, as a single header next to
`qeaf_game.h`. Like the 2D layer it is not a runtime: there is no new ABI, no
new OS call and no new package type. A game built on it is an ordinary `.qeapp`
that runs on `qeaf-sim` today and on the panel unchanged.

```
framework/application_api/qeaf_game3d.h   the layer (header-only, ~1030 lines)
examples/game3d-qeapp-native/             runnable 2.5D + 3D demo
product/vqeafengine/test_game3d.py        host-side assertions on the maths
examples/game3d-qeapp-native/tests/       assertions on the rendered frame
```

Read [`GAME_ENGINE.md`](GAME_ENGINE.md) first: the same freestanding rules
apply here, and this document only covers what the 3D layer adds.

---

## What it actually is

Two renderers behind one header, because they answer different questions:

| | 2.5D isometric | 3D perspective |
|---|---|---|
| Projection | `qeaf_g3_iso_project` (diamond, fixed three-quarter view) | camera + `focal` division |
| Depth | `x + y`, resolved by draw order | 1/z buffer, `qeaf_g_fix` per pixel |
| Cost | one diamond per tile, no buffer | one depth test per rasterised pixel |
| Use it for | strategy, RPG, board, town maps | anything that needs to turn |

Both share the SFX layer (particles, flash, shake) and the colour helpers.

---

## Fixed point everywhere

Positions, matrices, depths and colours-in-progress are **Q16.16** (`qeaf_g_fix`,
`QEAF_G_FX_ONE = 1 << 16`). This is not a stylistic choice:

* a `.qen` cannot link `libgcc`/`compiler-rt`, so any `float` or `double`
  operation risks a call to a soft-float helper that `qenlink` rejects;
* integers make host and device bit-identical, which is what lets a framebuffer
  hash be a regression test.

There is a table-driven `qeaf_g3_sin` (1024 units per turn, 65 samples plus
linear interpolation), an integer `qeaf_g3_isqrt64`, and `qeaf_g3_fx_sqrt`.
No `sinf`, no `sqrtf`, no `math.h`.

### The sine invariant that matters

`qeaf_g3_sin` masks its input into `[0, TURN)` and mirrors at **16384**, not at
16320. Both details are load-bearing:

```
turn &= (QEAF_G3_TURN - 1);          /* wrap before taking the quadrant   */
case 1: return  qeaf_g3_sin_span(16384 - scaled);
```

A quadrant is `256` index steps of `64`, so its far end is `64 * 256 = 16384`.
Mirroring at `16320` (which is `63.75 * 256`) skewed the second and fourth
quadrants by 0.6% — `sin(135 degrees)` came out `46053` instead of `46341` — and
broke `sin(-a) == -sin(a)` for every odd angle, which is exactly the symmetry a
camera turn depends on.

`test_game3d.py` sweeps all 1024 turn units and asserts **zero** violations of
`sin(turn) == -sin(-turn)`, plus a worst-case error against `math.sin` of
`0.000087`.

---

## Matrix convention: row vectors, translation in the last row

`qeaf_g3_mat4.m` is row-major and a point is a **row** vector on the left:
`p' = p * M`. `qeaf_g3_mat_point` contracts rows `m[0..10]` and then **adds**
`m[3]`, `m[7]`, `m[11]`.

The consequence that trips people up:

```c
qeaf_g3_mat_mul(a, b)    /* applies a FIRST, then b  — not the usual order */
```

```
mul(scale, move)  applied to x = 1  ->  1*2 + 10 = 22
mul(move, scale)  applied to x = 1  ->  (1+10)*2 = 22 ...  12 without the +10
```

`test_matrix_math` in `test_game3d.py` pins both orders to a number, so a
future "cleanup" of the convention fails immediately instead of producing a
subtly mirrored world.

---

## Camera

```c
typedef struct {
    qeaf_g3_vec3 eye;
    int32_t yaw;       /* positive turns the world right */
    int32_t pitch;     /* positive tilts the view UP */
    int32_t fov;       /* VERTICAL field of view in 1024ths: 192 is ~67 deg */
    qeaf_g_fix near_z, far_z;
} qeaf_g3_camera_t;
```

`qeaf_g3_camera_view` composes `rot(pitch) * rot(yaw) * translate(-eye)`.

### `fov` is vertical, so aspect ratio decides how much you see sideways

This is the single most under-estimated thing in the layer. The horizontal field
is not `fov` — it is `fov` **scaled by the aspect ratio**:

| viewport | aspect | horizontal field |
|---|---|---|
| 360 × 780 | 0.46 (tall) | ~34° |
| 720 × 460 | 1.57 (wide) | ~100° |

A tall viewport therefore has almost no horizontal room: at 360 px wide, a
sprite only had `|x| < 14` world units before it projected outside the frame,
which is why the first version of the demo had figures pinned to the left edge.
If sprites keep landing off-screen, **widen the viewport before moving the
camera** — it is the cheaper fix and it is the real cause.

---

## The module arena is bounded (8 MiB on the old image, 256 MiB now), and `.bss` is not in the package

The renderer needs:

```
2 bytes  colour  (RGB565)
4 bytes  depth   (Q16.16)
----------- 6 bytes per pixel, minimum
```

That arena is `.bss`: allocated at load, never stored in the file. A 5.6 MB arena
therefore still ships inside a **40 KB** `.qeapp`, which is why the numbers below
cost nothing in package size.

| viewport | .bss for the two buffers | fits in 8 MiB budget |
|---|---|---|
| 360 × 780 | 1.68 MB | yes |
| 720 × 460 | 1.94 MB | yes |
| 720 × 700 | 3.03 MB | yes |
| 720 × 1300 | 5.62 MB | yes |
| 720 × 1560 (full canvas) | 6.74 MB | yes, but nothing left for the HUD |

### The limit has several very different values

Historically the **host simulator** refused anything over 2 MiB while the
**device** accepted 8 MiB, so a module that ran on the phone failed in
`qeaf-sim`:

| side | constant | value |
|---|---|---|
| device package reader (QEAFIVELS/Homo) | `QEAPP_NATIVE_MAX` (`homo/framework/qeapp_check.h`) | 8 MiB (cần nâng nếu dùng image này) |
| device package file (QEAFIVELS/Homo) | `QEAPP_MAX_FILE` | 2 MiB |
| device loader (LinuxViolet) | `QEN_MAX_MODULE` (`tools/qeaf/src/qen_loader.c`) | đã bỏ, tới `UINT32_MAX` |
| host simulator | `QEN_MAX_MODULE` + arena bound | **256 MiB** |
| Rust format crate | `MAX_MODULE_SIZE` (`crates/qeaf-format/src/qen.rs`) | **256 MiB** |

The simulator's sources are no longer in this repository, so the bound could not
be fixed at the origin. `sdk/tools/sim_arena_bound.py --raise` now patches it in
the shipped binary, and `build_release.ps1` runs that on every build and reads
the result back. `product/vqeafengine/test_sim_arena_bound.py` pins it: it
rewinds a copy to 2 MiB, proves an over-budget package is rejected there, then
proves the raised binary loads it.

Two consequences worth remembering:

* **The SDK build of `.qeapp` has no package size cap**: the old 512 KiB /
  32-entry limits were SDK policy, not something `qeaf-install` enforces, and
  they are gone (only the 4 GiB zip-bomb guard remains). The OS headers still
  define their own constants (`QEAPP_MAX_FILE`, `QEAPP_STORE_MAX_PACKAGE`), but
  the arena is not part of them; the simulator and the Rust format crate now
  accept modules up to 256 MiB.
* If you build against an old `qeaf-sim.exe` from elsewhere, you get the old
  2 MiB bound and `qeaf_g3_begin` will fail exactly as before. Run
  `python sdk/tools/sim_arena_bound.py --show build/qeapp-simulator/qeaf-sim.exe`
  to see which one you have.

---

## Depth, and why a background is not free to add

The depth buffer stores **reciprocal** view Z (`1/z`). A pixel with a larger
value is nearer, and the test is always `if(inv_z <= depth[i]) skip;`.

That has a useful consequence: a flat background can be a fill plus a distant
depth value instead of real geometry.

```c
paint_ground(&r, 0x1945, QEAF_G_FX(320));
/* every pixel below the horizon gets inv_z = 1/320, which is smaller than
   anything meant to stand on the floor, so sprites, particles and meshes all
   win the depth test against it */
```

Two traps:

1. **The horizon must be computed, not assumed.** `paint_ground` projects a
   point 4000 units along the camera's horizontal forward direction. Filling the
   whole frame turns the sky into ground; filling none of it makes every object
   look like it is floating in a gradient.
2. **Fog must match the ground it fades into.** Fog only mixes a *triangle's*
   colour, never a background pixel. Setting `fog` to the sky colour made the
   far floor lighter than the near floor and the plane read as broken.

---

## Billboards and the transparency sentinel

RGB565 has **no alpha channel** and `blit_pixels` takes no negative stride, so a
real mask would cost another buffer per frame. Instead one colour is reserved:

```c
#define QEAF_G3_TRANSPARENT ((uint16_t)0xF81F)   /* pure magenta */
```

`qeaf_g3_draw_billboard` skips it, which is where a sprite's cut-out silhouette
comes from.

**An art bug this hides:** painting a sprite's detail in `0xF81F` makes that
detail a *hole*. The demo did exactly this to sprite B's head, and the head
came out empty — a silent result that no compile, test or log line reports.
`test_transparent_sentinel_is_not_painted_into_a_sprite` now greps `setup()` for
it.

Billboards are **sorted far to near every frame** (insertion sort, because a
`.qen` cannot call `qsort`) and then depth-tested against the mesh, so a sprite
can pass behind a wall rather than always being drawn over it.

---

## SFX is visual only

ABI v6 exposes fifteen entries and **none of them is audio**. There is no
`play_sound`, no mixer, no PCM buffer. ABI v7 adds timer and app-private storage
only; audio remains absent. Verified by reading the struct, not assumed.

So "SFX" in this engine means three things, all of which are drawn:

| effect | call | notes |
|---|---|---|
| particle burst | `qeaf_g3_particles_burst` | fixed pool of 96, never allocates |
| hit flash | `qeaf_g3_tint` | mixes the **whole** frame toward one colour |
| camera shake | `qeaf_g3_shake` | returns a pixel offset for the blit |

`qeaf_g3_particles_init/step/draw` is a full bounded particle system: gravity,
world-space velocity, per-particle lifetime, fade by remaining life, depth
tested. It is dt-driven like everything else.

**Flash strength is not "more is better".** `qeaf_g3_tint` mixes every pixel, so
`amount = 150` of 256 turns 59% of the frame red and the scene — including the
particles the flash is supposed to punctuate — becomes unreadable. The demo caps
at 64/256 (25%).

---

## Clock: v6 input-owned, v7 on_tick

Same rule as the 2D layer. The engine is dt-driven:

```c
qeaf_g3_particles_step(&particles, 16);   /* dt_ms, supplied by the app */
```

The v6 demo treats one input event as one 16 ms tick. A v7 app may export
`on_tick(handle, now_ms, dt_ms)`; LinuxViolet and `qeaf-sim.exe` (ABI v9)
call it at ~60 Hz and the same `dt_ms` flows into the renderer.

---

## Picking: inverting the pipeline, not guessing a scale

Two different jobs, two different answers.

**2.5D.** `qeaf_g3_iso_project` is `sx = (x-y)*tw/2`, `sy = (x+y)*th/2`, so its
inverse is exact:

```c
a = 2*sx / tw;   /* x - y */
b = 2*sy / th;   /* x + y */
x = (a + b) / 2;  y = (b - a) / 2;
```

Keep the fraction (Q16.16, not integer) or a tap snaps to a 38 px grid and the
burst visibly jumps to a different tile than the finger.

**3D.** The pixel gives a view-space ray (`x = focal*view.x/view.z`); rotate that
ray back to world space and intersect it with the ground plane. The rotation
back is the **transpose** of the view matrix's 3x3, because a rotation is
orthonormal and the translation drops out when the eye is at the origin:

```c
qeaf_g3_vec3 view_to_world_dir(qeaf_g3_vec3 v);   /* transpose m[0..10] */
qeaf_g_fix t = (height - eye.y) / dir.y;          /* ray/plane intersect */
```

`screen_to_world` returns 0 when the ray points up, so aiming at the sky cannot
produce a point at infinity.

---

## Verifying a frame, not just a build

A header that compiles has proved almost nothing. Two layers of tests:

**`product/vqeafengine/test_game3d.py`** — compiles the header three ways
(shipped freestanding flags, `aarch64-linux-musl -mstrict-align`, host), proves
it emits **no undefined symbols**, then runs 14 assertion groups on numbers:
sine, sqrt, vector algebra, matrix order, projection, near clipping, rasteriser,
depth buffer, billboard sort, billboard draw, isometric projection, particles,
colour, shake/flash.

**`examples/game3d-qeapp-native/tests/test_demo.py`** — builds the demo, runs it
on `qeaf-sim`, and reads the raw framebuffer. This exists because the first
working build compiled, packaged and reported a **clean** simulation run while
drawing an almost empty frame.

### The bug that motivated the frame tests

The iso path draws straight into `g_color` with no camera, so it never calls
`qeaf_g3_begin()`. It used to hand the *shared* renderer to `qeaf_g3_present()`,
which blits `r->w × r->h` from `r->color`. On the first frame those were
`0, 0, NULL` — the blit was a silent no-op and the viewport was pure black.

Every test still passed, because they all start on the 3D scene and the 3D path
initialises the renderer as a side effect. The regression is only visible when
**iso is the first scene**, so the test builds a variant that starts there.
Re-introducing the bug now fails with:

```
iso first frame: iso floor missing, the checkerboard did not draw (a=0 b=0)
```

### Decode the framebuffer yourself

`qeaf-sim --fb out.raw` writes **XRGB8888 as B, G, R, X** per pixel.

Do **not** trust `--screenshot` for colour assertions: that path writes the
channels in B, G, R order into an RGB PNG, so a teal ground reads as brown and a
blue sky reads as beige. `test_demo.py` reads `--fb` and decodes `(i+2, i+1, i)`.

---

## Reference demo

`examples/game3d-qeapp-native` — three scenes, one app:

* **3D**: sky gradient, fogged ground plane with a depth-tested grid, an
  8-vertex / 12-triangle column rotating about Y, six depth-sorted billboards at
  three depth bands, particles, flash and shake.
* **2.5D**: an 8×8 diamond checkerboard drawn in painter order by `x + y`, five
  extruded blocks at four heights, a highlighted lane, and a tap that
  unprojects to a continuous world point.
* **FPS**: a first-person corridor rendered at 360×780 with a u16 depth buffer,
  upscaled 2× to the 720×1560 canvas, with sector meshes streamed from
  `assets/sectors/*.msh` through `api->read_file()` and evicted from a two-slot
  LRU pool.
* two real buttons (SWITCH / BURST) plus an FPS entry button instead of a hidden
  gesture zone, because a tap region the user has to guess is not a feature.
* 720 × 460 viewport for the engine scenes, chosen by the arena budget and the
  horizontal field, not by taste.

### FPS scene

The FPS target is deliberately smaller than the canvas: 360×780 RGB565 plus a
u16 depth buffer is 1.1 MB, and presenting duplicates each pixel into a 2×2
block (one `blit_pixels` per internal row, height 2). Depth stores scaled 1/z,
so larger is nearer and a single compare resolves walls, floor and ceiling.

Geometry lives on disk, not in the module. `tools/gen_sectors.py` writes the
QMSH files; the app reads the sector containing the player, keeps two in a
LRU pool and logs `stream load N` / `stream evict N`. The module therefore does
not grow when a level grows, which is the whole point of the split.

The frame-time test runs 40 FPS frames in `qeaf-sim.exe`, subtracts a baseline
run and asserts the average is inside the 30 fps budget (it measures ~1–2 ms
per frame on a desktop CPU).

---

## Known limits

* **No audio.** No entry exists in ABI v6 or v7. This is not an engine gap.
* **No GPU.** Software rasterising only; cost scales with pixel count, which is
  why the arena budget above forces a modest viewport.
* **No textures in `qeaf_game3d`.** Flat shading and `qeaf_g3_shade` per face.
  A textured triangle needs a per-pixel UV walk and a sampler; the ABI has no
  `blit_scaled` either, so billboards are scaled by the CPU in
  `qeaf_g3_draw_billboard`. The FPS scene uses its own small textured-column
  rasteriser instead.
* **No shadows, no lighting model beyond one directional vector plus ambient.**
* **No general 3D clipper for lines.** `qeaf_g3_clip_near` handles triangles;
  the demo's ground grid walks segments in world space and drops samples behind
  the near plane, which is enough for a grid and not enough for arbitrary
  geometry.
* **`QEAF_G3_TRANSPARENT` is a colour, not alpha.** Blend-order effects and soft
  edges are not possible without a second buffer.
