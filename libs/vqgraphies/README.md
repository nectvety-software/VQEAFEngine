# VQGraphies

A drawing library with its own vocabulary. Application code talks about
**sheets, nodes, roles, tones and skins** instead of objects, styles, parts and
themes.

VQGraphies runs on **VQE**, the UI engine in `engine/`. There is no other
third-party UI engine. The only third-party files are the single-header
TrueType rasteriser and the Montserrat font.

```c
#include "vqg/vqg.h"

vqg_begin();
vqg_node_t * page = vqg_sheet_current();
vqg_node_pad(page, vqg_gap(VQG_GAP_LG));
vqg_node_column(page, vqg_gap(VQG_GAP_LG));

vqg_card_view_t card = vqg_card_new(page, "Throughput", "+12.4%",
                                    VQG_TONE_POSITIVE);
vqg_node_text(card.body, "1,284 nodes online", VQG_TYPE_BODY);
vqg_meter_view_t disk = vqg_meter_new(card.body, "DISK", 0, 100, 64,
                                      VQG_TONE_CAUTION);

vqg_skin_wear("ember");   /* the live tree repaints, nothing is rebuilt */
```

## What it does

- **Eight built-in skins**, all driven from one layout: `aurora` (light, cool
  indigo), `ember` (dark, warm amber), `graphite` (dark neutral, flat),
  `paper` (warm off-white, editorial), `terminal` (black, phosphor, squared),
  `glass` (frosted panes over a blurred backdrop), and `material` /
  `material-night` (Material 3: tonal ramps, violet primary, pill actions).
- **A design language, not a colour scheme.** `material` is the proof: it
  shares no layout code with the others yet gets a tonal surface ramp, 4 dp
  fields beside pill buttons, and a dark scheme where surfaces get *lighter*
  as they rise. See [Material 3](docs/MATERIAL3.md).
- **Liquid Glass as a trait, not a theme.** A skin with `shape.glass` set
  paints every raised surface as a real pane: a separable-blur sample of the
  backdrop, a light tint, and a specular rim band. The host supplies the
  backdrop through one callback, so the glass has something to refract.
- **Runtime re-skinning.** Every painter records *intent* on the node, not
  colours. Wearing a skin replays that intent. The tree is never rebuilt and no
  application code re-runs.
- **Semantic colours only.** Code names a role (`VQG_ROLE_INK_SOFT`) or a tone
  (`VQG_TONE_NEGATIVE`), never a hex value. A tone resolves to a fill *and* a
  legible ink.
- **Structure and paint are separate layers.** `vqg_node.h` arranges, never
  colours. `vqg_paint.h` colours, never arranges.
- **Components on top**: card, list, button, text box, picker, toggle, check,
  slider, meter, dialog, avatar, badge, divider and spacer.
- **A reference application, not just a catalogue.** `tools/fileapp.c` builds a
  file manager on a real 390×844 frame from the public API only — chrome, a
  search field, a storage card, a segmented control and five file rows. Its
  specification, written the way a Figma file is organised, is
  [`docs/DESIGN-FILEAPP.md`](docs/DESIGN-FILEAPP.md).
- **Screen chrome as tokens, not constants**: status strip, top app bar and
  bottom navigation are separate kits, each taking its height from the skin
  (24 / 52–64 / 64–80 dp) and padding to the screen margin. The layout grid
  is data, so a skin can be dense or airy without a call site changing. Touch
  targets reach 48 dp through a hit margin, so the picture stays tight and the
  tap still lands — see [`docs/LAYOUT.md`](docs/LAYOUT.md).
- **LinuxViolet QEAF component library**: 18 reusable components with a light and a
  dark theme, three sizes, five states and overlay motion. See
  [`docs/QEAF.md`](docs/QEAF.md).
- **AMBER component library**: 14 instrument-style components for charcoal and
  cream sheets — ring gauges, dotted multi-rings, ticked dials, rounded bar
  columns, area trends, glowing sliders, meters, squircle toggles, pills, icon
  tiles, rows and a vector glyph set — in matching dark and light themes. See
  [`docs/AMBER.md`](docs/AMBER.md).
- **Native QEAF modules (VQEABI)**: a bridge that runs a VQGraphies page
  inside a VQEAFEngine native `.qen` module on the QEAF call table (ABI
  v6–v8) — RGB565 band blits, touch and Linux-keycode input, default
  lifecycle exports, embedded-font mounting and a freestanding libc runtime.
  `examples/qeaf_native/build.py` builds, signs and simulates a `.qeapp`. See
  [`docs/VQEABI.md`](docs/VQEABI.md).
- **Component packages (`.vqe`)**: the library ships as Android-style library
  archives — `org.vqgraphies.engine`, `.vqg`, `.qeaf`, `.amber`, `.vqeabi`
  and a suite bundle — each a ZIP with a JSON manifest, headers, prebuilt
  static archive, sources, assets and docs, resolved and linked by
  `tools/vqe.py`. See [`docs/VQE.md`](docs/VQE.md).
- **Vector paths**: SVG-style `M/L/H/V/C/Q/Z` paths with anti-aliased fill,
  stroke and gradient, plus a safe Rust wrapper over the C library.

## Documentation

| Document | Contents |
|----------|----------|
| [`docs/NAMING.md`](docs/NAMING.md) | The naming contract: prefixes, verbs, nouns, enums |
| [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) | Layers, paint records, re-skin walk, invariants |
| [`docs/GUIDE.md`](docs/GUIDE.md) | Task guide: build, display, layout, components, skins |
| [`docs/LAYOUT.md`](docs/LAYOUT.md) | The dp grid: margins, card padding, chrome heights, touch targets |
| [`docs/API.md`](docs/API.md) | Function reference by header |
| [`docs/ENGINE.md`](docs/ENGINE.md) | The VQE engine: nodes, layout, draw, fonts, widgets, input |
| [`docs/MATERIAL3.md`](docs/MATERIAL3.md) | Material 3: the tonal model, token mapping, prompt |
| [`docs/DESIGN-FILEAPP.md`](docs/DESIGN-FILEAPP.md) | A file manager screen as a Figma spec: frame, variables, components, auto-layout, redlines |
| [`docs/QEAF.md`](docs/QEAF.md) | LinuxViolet QEAF: 18 components, themes, sizes, states, usage |
| [`docs/AMBER.md`](docs/AMBER.md) | AMBER: 14 instrument components, themes, geometry, icons |
| [`docs/VQEABI.md`](docs/VQEABI.md) | VQEABI: QEAF native ABI bridge, lifecycle, runtime, `.qeapp` build |
| [`docs/VQE.md`](docs/VQE.md) | `.vqe` component packages: manifest, layout, resolver, limits |


## Layout

```
include/vqg/     public headers (types, skin, paint, node, kit, view)
include/qeaf/    LinuxViolet QEAF component + Rust ABI headers
include/amber/   AMBER component header
include/vqeabi/  QEAF native ABI bridge, runtime, vendored QEAF ABI headers
rust/qeaf/       safe Rust wrapper crate and example
src/             VQGraphies + QEAF + AMBER implementation on VQE; vqeabi* is the native bridge
engine/          VQE: nodes, styles, flex layout, software renderer
  vqe.h          public engine API
  vqe*.c         tree, draw, font, display, timers, input
  fonts/         Montserrat TTF and its notice
  vendor/        stb_truetype.h (font rasteriser)
tools/shot.c     headless renderer: dashboard + catalogue, one PNG per skin
tools/fileapp.c  the reference application: a file manager on a 390x844 frame
tools/widgets.c  regression test: 742 component checks, every skin
tools/qeaf_showcase.c  QEAF library scenes, light and dark
tools/qeaf_check.c     QEAF behaviour checks
tools/amber_showcase.c AMBER instrument sheets, dark and light
tools/amber_check.c    AMBER behaviour checks
tools/contrast.c contrast audit: 75 ink/background pairs
tools/smooth.c   render smoothness: AA edges, easing, frame budget
tools/vqe.py     .vqe packer, verifier and dependency resolver
tools/package.sh release tarball/zip packager; tools/package/ holds its templates
examples/        hello.c (vocabulary sample), demo.c (AMBER PPM);
                 qeaf_native/ builds and simulates the VQEABI .qeapp demo
docs/            naming, architecture, guide, API, engine, packages
build.sh         gcc + ar, no CMake
```

## Build

`build.sh` uses `gcc` and `ar` directly. The PNG tools need `zlib` (`-lz`).

```bash
./build.sh lib         # build/libvqg.a (library + engine)
./build.sh shot        # build/shot
./build.sh app         # build/fileapp and render out/app-<skin>.png
./build.sh check       # build and run contrast, widget, QEAF, AMBER and smoothness tests
./build.sh amber       # build/amber_showcase and render out/amber-*.png
./build.sh amber-check # AMBER behaviour checks
./build.sh smooth      # smoothness alone: AA uniformity, easing, frame peak
./build.sh gallery     # render out/*.png and out/gallery.html
./build.sh vqe         # dist/vqe/*.vqe: component packages + suite bundle
./build.sh engine-demo # engine alone: out/vqe-light.png, out/vqe-dark.png
python examples/qeaf_native/build.py --target x86_64 --sim   # VQEABI .qeapp demo

# Windows (MSYS2 / UCRT64)
PATH=/c/msys64/ucrt64/bin:$PATH ./build.sh gallery
```

`FORCE=1` is accepted; the script recompiles the archive on every run.

## Verification

- `build/contrast`: 120 checks. Every ink, tone and hairline pair in every skin
  meets its contrast target. Glass skins are harder: a chip tints toward the
  accent and sits on a blurred backdrop, so the band between accent and white
  has to stay legible on its own.
- `build/widgets`: 742 checks. Builds every component for every skin on a real
  framebuffer, checks styles, values, layout, pointer input and re-skinning,
  and probes the chrome bars and the touch target with a pointer walk.
  For a glass skin it also asserts that a card is *frosted*, not merely
  translucent.
- `build/amber_check`: 122 checks. Theme contrast pairs (text AAA on canvas and
  raised surfaces, muted and accent inks AA), every AMBER constructor and
  setter, clamping, gauge angles, slider knob travel and pointer drag through
  the hidden slider, toggle/pill/tile taps, and pixel proofs for the bar
  colours and gradient direction, the canvas and the meter fill.
- `build/smooth`: 63 checks. Line weight is measured at seven angles and arc
  weight at five points along its sweep, so a stroke that beads or darkens by
  angle fails. Corners must be anti-aliased, shadows must fall off
  monotonically, the five easing curves must stay inside 0..1 and be
  distinguishable, an animation must land on the same value at 8 ms and 33 ms
  steps, and the worst frame of a 109-node screen must fit 16.7 ms. Scroll feel
  is measured too: a drag must move the content exactly as far as the finger,
  a sub-slop movement must not scroll or swallow the tap, a release must coast
  and come to rest inside the limits, pulling past either end must resist and
  spring back to exactly the limit, and a fling must land within 3 % at 8 ms
  and 33 ms steps. The frost is measured rather than eyeballed: a 20 px
  checker behind a pane must lose 99 % of its contrast, a frosted corner must
  still be anti-aliased, radius 0 must leave every pixel untouched, every pane
  column must be frosted (a real overflow was found here), a flat field must
  come back flat at every radius (a real 3 % darkening was found here), and
  the sheen must fade monotonically without reversing.
- `.vqe` packages (`./build.sh vqe`): six archives in `dist/vqe/` (engine,
  vqg, qeaf, amber, vqeabi, suite bundle) pass manifest/checksum verification
  and are each linked from a fresh resolved tree with `--whole-archive`:
  engine, vqg, qeaf and vqeabi (137 checks: bands, touch, keys, storage,
  clipboard, IME, lifecycle against mock ABI v6/v7/v8 tables) smoke programs
  pass, AMBER's packaged `demo.c` renders 420×420 with 1658 colours and 496
  amber tones, and the bundle's `smoke.c` reports `vqg 0.2.0` with 6377 amber
  pixels and a working v6 bridge.
- `examples/qeaf_native/build.py --target x86_64 --sim`: compiles VQGraphies,
  QEAF and VQEABI freestanding, links a `.qen` (8 exports, bss 7349761 of the
  8 MiB bound), signs a `.qeapp` and runs it in `qeaf-sim.exe`: lifecycle
  create→destroy, permissions `0x0000000b`, the embedded Montserrat font
  loads, keys type into the search field, touches drive slider/switch/buttons,
  `outstanding allocs: 0`, `denied decisions: 0`.
- `build/shot`: writes `out/<skin>.png`, `out/components-<skin>.png`,
  `out/before_switch.png` and `out/after_switch.png`. Open `out/gallery.html`
  for a side-by-side sheet.

## Display model

The host owns the display and feeds it:

```c
static uint32_t fb[720 * 1280];
vqe_display_t * d = vqe_display_create(720, 1280, fb);

vqg_begin();                                  /* creates the first sheet   */
vqe_display_set_root(d, vqg_sheet_current());
vqe_display_set_flush(d, flush_cb, user);     /* whole-frame callback      */

vqe_display_refresh(d);                       /* layout + draw + flush     */
```

A glass skin also wants a backdrop — whatever the panes should refract:

```c
vqe_display_set_backdrop(d, paint_wallpaper, my_state);
```

It runs after the clear and before the tree, so the whole scene is already in
the framebuffer when a frosted pane samples it.

Pointer input goes to `vqe_input_pointer`, keys to `vqe_input_key`. See
[`docs/GUIDE.md`](docs/GUIDE.md).

## Limits

- Text is ASCII only. The engine rasterises the Montserrat TTF at runtime.
- A picker opens a popup list in the display root. The list closes on an
  outside tap. Long lists get a height cap, a scrollbar and drag scrolling.
- Any `VQE_FLAG_SCROLL` container can be dragged, flicked and pulled past its
  ends. See [Scroll feel](docs/ENGINE.md#scroll-feel).
- Glass is real but bounded: the frost is a separable box blur over the current
  framebuffer, so it refracts what has *already been painted*, not what is
  behind the window. The host supplies that through
  `vqe_display_set_backdrop`. There is no refraction of the pane's own edges
  and no parallax. See [Liquid Glass](docs/ENGINE.md#liquid-glass).
- The text box is single-line or three-line multiline. Typing needs
  `vqe_input_key`; there is no on-screen keyboard.
- Focus moves with `vqe_input_focus_next` (Tab); Enter activates. The host
  sends those calls.
- Fade and scroll animations exist (`vqe_anim_fade`, `vqe_anim_scroll`) and
  advance on `vqe_tick`. Dialogs use a gradient and nodes clip children to
  rounded corners. A frame is still drawn in full: no partial redraw.
- The icons in the examples are plain text glyphs, not an icon font.
- Rendering is verified through the headless framebuffer tools, not on a
  physical panel.
