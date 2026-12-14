# Game engine layer — `qeaf_game.h`

A 2D game engine that ships **inside** the SDK, as a single header next to
`qeaf_material.h`. It is not a runtime: there is no new ABI, no new OS call and
no new package type. Every game built on it is an ordinary `.qeapp` that runs on
`qeaf-sim` today and on the panel unchanged.

```
framework/application_api/qeaf_game.h     the engine (header-only, ~1300 lines)
examples/game-qeapp-native/               runnable reference game
examples/gamepad-qeapp-native/            full-screen analog joystick sample
examples/gamepad-landscape-qeapp-native/  1560x720 landscape sample (OS orientation)
product/vqeafengine/test_game.py          260 host-side assertions
```

The two gamepad samples demonstrate a floating analog stick, no app bar/title
bar, animation and **visual** SFX. ABI v6 has no audio entry; real sound needs a
future ABI and OS mixer. The landscape sample requires a `qeaf-run` that reads
`"orientation": "landscape"`; `qeaf-sim` remains portrait-only.

> **2.5D and 3D.** A second header, [`qeaf_game3d.h`](GAME_3D.md), adds an
> isometric projection, a perspective camera with a 1/z depth buffer, triangle
> meshes, depth-sorted billboards and the same particle/flash/shake SFX layer.
> It reuses this document's freestanding rules and Q16.16 maths; only the
> projection differs. The two layers are independent — an app can include one
> or both.

---

## Why a header and not a runtime

A `.qen` module is freestanding position-independent code. It has **no libc, no
allocator, no syscall and no widget tree**, and `qenlink` rejects undefined
symbols, so a game cannot call `malloc`, `printf`, `sin` or `sqrt` — the link
fails. Anything that would normally be an engine `.dll` therefore has to be
`static inline` code the compiler folds into the module.

That is the same constraint `qeaf_material.h` already works under, so the game
layer follows the same style: pure integer maths plus direct function-pointer
calls into the `qeaf_app_api_v6` table.

---

## The one hard constraint: there is no clock

ABI v6 exposes exactly fifteen entries:

```
size, abi_version, log_utf8, draw_text, request_permission, read_file, free,
blit_pixels, read_file_part, draw_text_weighted, layout_split_weighted,
measure_text, draw_text_ex, fill_rounded_rect, draw_elevation
```

There is **no `now_ms()`, no `sleep()`, no `request_frame()` and no per-frame
callback**. The only hook an app gets is `on_input(handle, event)`, delivered
between `start` and `pause`, and the framebuffer is immediate-mode: nothing
survives between frames, so the app repaints from that hook.

The engine is therefore **dt-driven, not frame-driven**. The app owns the
cadence and passes `dt_ms` to `qeaf_g_tick()`. The reference game advances one
16 ms step per input event, which is the natural reading of "the user pressed
something" on a touch panel:

```c
void on_input(void *handle, const qeaf_input_event_t *event)
{
    qeaf_g_input_begin(&g_game.input);
    if (!qeaf_g_input_feed(&g_game.input, event)) return;
    apply_controls();
    qeaf_g_advance(&g_game, 1, 16);   /* one step, then repaint */
}
```

Every function below takes `dt_ms`. If the host ever grows a real clock, only
the number changes — no engine code needs to know.

> **Consequence to be honest about:** with no clock, animation and physics
> advance when input arrives, not when time passes. A game that must keep moving
> while the user holds still (an idle animation, a timer, an enemy patrol) needs
> the app to send periodic events. `qeaf-sim` can do that with a long `--touches`
> script; a device shell that only sends touches will look frozen when idle.
> This is an ABI limitation, not an engine one, and it is the reason the demo's
> HUD prints a simulated clock.

---

## What the header provides

| Area | Key functions |
| --- | --- |
| Q16.16 fixed point | `QEAF_G_FX`, `qeaf_g_fx_from_int/_to_int/_round/_floor`, `_mul/_div/_abs/_clamp/_lerp` |
| Rectangles | `qeaf_g_rect`, `_overlaps`, `_contains`, `_intersect`, `_overlap_area`, `_offset` |
| Circles | `qeaf_g_circle_overlaps`, `qeaf_g_circle_rect_overlaps` |
| Tile map | `qeaf_g_tile_at`, `_at_px`, `_solid`, `_set`, `_fill`, `_run`, `qeaf_g_box_hits_map` |
| Movement | `qeaf_g_move_x`, `qeaf_g_move_y` (per-pixel, tile-blocked) |
| Sprite atlas | `qeaf_g_atlas_init`, `_frame_rect`, `_draw_frame`, `_draw_frame_foot`, `_mirror_frame` |
| Procedural art | `qeaf_g_paint_clear/_rect/_disc/_ring/_vgradient` |
| Animation | `qeaf_g_anim_play/_switch/_advance/_frame`, `qeaf_g_clip_t` |
| Visual SFX | `qeaf_g_particles_init/_spawn/_burst/_step/_draw`, `qeaf_g_particles_active` |
| Input | `qeaf_g_input_reset/_begin/_feed`, `_pressed_in`, `_held_in` |
| Virtual controls | `qeaf_g_dpad_layout/_read/_draw`, `qeaf_g_joystick_layout/_update/_axis_x/_axis_y/_draw`, `qeaf_g_button_draw` |
| Entities | `qeaf_g_entity_add`, `qeaf_g_entity_step`, `_grounded`, `qeaf_g_resolve_solids` |
| Scene | `qeaf_g_scene_init`, `qeaf_g_scene_update` |
| Camera | `qeaf_g_camera_follow`, `qeaf_g_camera_clamp_axis` |
| Game loop | `qeaf_g_begin`, `qeaf_g_set_viewport`, `qeaf_g_tick`, `qeaf_g_advance`, `qeaf_g_render` |
| Determinism | `qeaf_g_rand`, `qeaf_g_rand_range` (xorshift32, seeded by `qeaf_g_begin`) |

`qeaf_g_joystick_update(&joy, &input)` must run after folding each event and
before reading `_axis_x/_axis_y`; `_draw` uses the same state. The press origin
decides whether the stick owns the finger, so dragging outside the base keeps
moving instead of cancelling. The runtime sends `pressed=1` move events while a
finger is held; without those a joystick could only use its first contact point.

### Fixed point, not floats

Velocities are Q16.16 pixels per second. Floats would need `libgcc`/`compiler-rt`
soft-float helpers, which a `.qen` does not link; integers keep the module
self-contained **and** make host and device bit-identical, which is what lets a
replay produce the same framebuffer hash.

Sub-pixel movement is carried across ticks:

```c
int64_t delta = ((int64_t)e->vx * dt_ms) / 1000;
e->sub_x += (qeaf_g_fix)delta;
int32_t whole = qeaf_g_fx_to_int(e->sub_x);
e->sub_x -= (qeaf_g_fix)whole * QEAF_G_FX_ONE;
```

Ten seconds of 16 ms ticks at 320 px/s lands within one pixel of 3200 px, and
the remainder stays normalised inside ±1 px. Both are asserted in the tests.

### Tile collision is per-pixel, on purpose

`qeaf_g_move_x/_move_y` step one pixel at a time, leading edge first. That is
slower than a sweep, but at 720×1560 a frame never moves more than a handful of
pixels and the result is exactly reproducible: a swept test gives different
answers once fixed-point remainders are involved, and host/device drift is
exactly what this engine cannot afford. Both return `1` when blocked so the
caller zeroes that axis — which is what makes an actor *rest* on a ledge instead
of buzzing against it.

### Assets: no decoder, no allocator

A `.qen` cannot read a PNG and cannot allocate. Sprites are therefore either
baked into `.rodata` at build time or **painted at startup** into a static
`uint16_t` buffer with `qeaf_g_paint_*`. The reference game draws its entire
tileset, player sheet and coin spin that way — no art pipeline, no external
files, and the package stays ~100 KB.

An atlas is a flat RGB565 sheet cut into a uniform grid, because that is the only
image model `blit_pixels(x, y, w, h, stride, pixels)` can consume.

**Flipping requires real pixels.** There is no negative-stride blit, so "face
left" is a precomputed mirrored copy (`qeaf_g_atlas_mirror_frame`).

### The viewport is clipped by arithmetic

ABI v6 has no clip stack, so `qeaf_g_set_viewport()` reserves a rectangle of the
canvas for the world and the tile renderer refuses to blit outside it. A tile
straddling the edge is blitted only for its inside rows — the source pointer is
advanced by the clipped amount with the same stride, so a partial tile costs one
blit, not a per-pixel loop. Without this, the level paints over the HUD bar and
under the on-screen controls.

### Solid versus non-empty tiles

`qeaf_g_tilemap_t.solid_max` splits the tile ids: `1..solid_max` block movement,
anything above is drawn but walkable. Decoration (water, grass, lamps) therefore
costs no collider and the renderer and the collider cannot disagree.

Every tile write goes through `qeaf_g_tile_set/_run`, which bounds-check. An
earlier version of the demo used a row index past the end of the map and
scribbled into the module's `.bss`; the bounds check makes that a no-op.

---

## Building and running

```bash
# Build the reference game for the phone (manifest default is arm64)
ZIG=<stage>/sdk/toolchain/zig/zig.exe \
  python <stage>/sdk/cli/qeaf.py build examples/game-qeapp-native --config release

# The host simulator executes x86_64 only; build that target for a local run
ZIG=<stage>/sdk/toolchain/zig/zig.exe \
  python <stage>/sdk/cli/qeaf.py build examples/game-qeapp-native \
  --target x86_64 --config release

# Run the x86_64 package on the simulator and dump the frame
qeaf-sim build/releases/vqeaf-game-demo-x86_64.qeapp --device violet --fb out.raw

# 40 taps on the right arrow: panel coordinates are 1.5x the canvas
qeaf-sim ... --touches "330,2145,1;330,2145,1;..." --fb out.raw
```

> **Coordinates:** `--touches` takes **panel** coordinates (1080×2340), not
> canvas coordinates (720×1560). A touch that "does nothing" is usually a touch
> that missed by 1.5×. This cost real debugging time; check it first.

Convert a dump to a viewable PNG:

```bash
python tools/fb_to_png.py out.raw out.png
```

---

## Verification

```
python -m unittest product.vqeafengine.test_game     # 8 test groups, 260 assertions
python -m unittest product.vqeafengine.test_vqea    # 13 tests
python product/vqeafengine/verify.py <stage>        # release gate
```

`test_game.py` compiles the header **twice** with the SDK's own zig — once with
the shipped freestanding flags (`-fPIC -ffreestanding -Werror`) and once for
`aarch64-linux-musl -mstrict-align` — then links a host binary against a
recording fake of the v6 table so the logic can be asserted on numbers instead
of pixels. It also proves the header emits **no undefined symbols**, which is
the property `qenlink` actually requires.

`verify.py` builds the demo with the packaged compiler, runs it on the packaged
simulator, and requires that 40 touches produce 40 ticks, move the player, change
the framebuffer hash, and stay inside the per-call budget. A static header that
merely existed would fail all four.

---

## Reference game

`examples/game-qeapp-native` — a side-scrolling platformer:

* 48×24 tile world (3072×1536 px) scrolled by a clamped, eased camera
* a 720×1160 world viewport between a HUD bar and a control shelf
* gravity, per-pixel tile collision, jump gated on `qeaf_g_entity_grounded`
* four-frame walk cycle, mirrored left-facing sheet, six-frame coin spin
* eight coins, collected by AABB overlap, counted in the HUD
* SOLID entity contact resolved on the shallowest axis (crate stacking)
* a virtual d-pad and JUMP button, since the panel has no buttons
* a simulated clock, because ABI v6 has none
