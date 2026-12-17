# VQE — the standalone engine

VQE is the small UI engine under VQGraphies. It lives in
`engine/` and still builds on its own:

```bash
./build.sh engine-demo     # build/engine_demo -> out/vqe-light.png, out/vqe-dark.png
```

The demo links `engine/`, `tools/engine_demo.c`, `tools/png_write.c`, zlib and
libm. Drawn output: `out/vqe-light.png` and
`out/vqe-dark.png`.

**Status:** VQE is the engine the library runs on. The library's tests and
image tools link it. The small demo below still builds
on its own (11 checks: layout, timer, switch, slider, button) and is a quick
way to check the engine alone. See the removal notes for the port record.

## Files

| File | Contents |
|------|----------|
| `engine/vqe.h` | public engine API |
| `engine/vqe_internal.h` | canvas and font helpers shared by the sources |
| `engine/vqe.c` | colours, styles, node tree, widgets, flex layout, hit test |
| `engine/vqe_draw.c` | rounded rects, borders, shadows, circles, lines, arcs, text, node draw walk |
| `engine/vqe_font.c` | TrueType loading through stb_truetype, glyph cache, wrapping |
| `engine/vqe_display.c` | framebuffer display, redraw, timers, pointer input |
| `engine/fonts/` | Montserrat TTF and its notice |
| `engine/vendor/stb_truetype.h` | font rasteriser (public domain / MIT) |

## Node tree

```c
vqe_node_t * root = vqe_node_new(NULL);
vqe_node_t * card = vqe_node_new(root);
vqe_node_t * title = vqe_label(card, "Throughput", title_font, ink);
```

- `vqe_node_new(parent)` appends to the parent. NULL makes a root.
- `vqe_node_delete` removes a node and all children.
- Children are drawn in order. The last child is on top and wins hit testing.
- Coordinates (`x`, `y`, `w`, `h`) are absolute and inclusive, and are written
  by `vqe_layout`.

## Style

`vqe_style_t` holds only paint values and box metrics:

- fill (`bg`, `bg_opa`), border (`border`, `border_opa`, `border_w`), `radius`;
- shadow (`shadow_w`, `shadow_dy`, `shadow_opa`);
- padding and margins;
- text colour, alignment, wrapping, letter and line spacing;
- fixed width/height or `VQE_SIZE_CONTENT`, percent width/height, `grow`;
- `min_w` / `min_h`, subtree `opa`;
- `bg` -> `bg2` vertical `gradient`;
- border sides (top, bottom, left, right);
- `VQE_FLAG_CLIP` clips children to the rounded outline;
- `frost` / `frost_opa`: blurred backdrop and sheen, off at 0 (see *Liquid Glass*);
- widget colours: `accent`, `track`, `knob`.

`active_style` chooses `style_checked`, `style_pressed` or `style` for drawing.
A pressed style with `bg_opa == 0` falls back to the normal style.

## Layout

`vqe_layout(root, w, h)` places the tree in one pass:

1. Each child gets a width: percent of the parent content box, fixed, or
   natural content size.
2. Natural height follows from the kind: text lines, widget height, or the
   sum (column) / maximum (row) of the children.
3. Rows and columns honour `gap`, padding and margins.
4. `grow` children share the free space along the main axis.
5. Main alignment handles `START`, `CENTER`, `END` and `BETWEEN`. Cross
   alignment handles `START`, `CENTER`, `END` and `STRETCH`.
6. A node with `VQE_FLAG_SCROLL` clamps `scroll_y` to its content height.
   Drawing and hit testing apply the scroll offset.

Limits: percent *height* needs a parent with a definite height; a content-sized
parent cannot resolve it. There is no wrapping of flex lines.

## Drawing

`vqe__draw_node` walks the tree. For each node it draws, in order:

1. shadow (two expanded rounded rects, not a real blur);
2. frosted sample of the backdrop, when `frost > 0` (see *Liquid Glass*);
3. fill;
4. focus ring;
5. border ring (outer coverage minus inner coverage);
6. sheen, when `frost > 0`;
7. the widget body;
8. children, clipped to the node's content box.

The renderer blends XRGB8888 pixels. Rounded corners and circles are
anti-aliased from the distance to the corner centre. There is no clip to the
rounded outline itself: children clip to the content rectangle.

Everything paints in order into one framebuffer, so by the time a child draws,
everything *underneath* it — parent fills, earlier siblings, the host's
backdrop — is already pixels. That is what makes step 2 possible at all.

## Text

- `vqe_font_open(path, px)` loads and caches a TrueType font. Cache size is 8
  entries.
- Glyphs are rasterised once into 8-bit alpha bitmaps. `vqe_font_close_all`
  frees them.
- Text is ASCII (bytes 32..126) for now; other bytes draw `?`.
- Wrapping is greedy by spaces; a word wider than the box is split by
  characters. Newlines start a new line.
- No kerning, no shaping, no RTL.

## Widgets

| Widget | Constructor | Behaviour |
|--------|-------------|-----------|
| label | `vqe_label` | text in the content box; wraps when `style.wrap` is set |
| textarea | `vqe_textarea` | field with placeholder, mask and caret; `VQE_FLAG_MULTILINE` wraps and accepts Enter |
| picker | `vqe_picker` | option field; a tap opens a popup list under the display root, capped to the screen and drag-scrollable |
| bar | `vqe_bar` | track plus accent fill, `value`/`min`/`max` |
| slider | `vqe_slider` | track, fill, knob; drag changes the value |
| switch | `vqe_switch` | pill track, knob; press toggles `CHECKED` |
| checkbox | `vqe_checkbox` | 20 px box, check mark, caption |
| arc | `vqe_arc` | 270° gauge from 135° |
| chart | `vqe_chart` | grid plus a line through `points[]` |
| path | `vqe_path_node` | SVG-style fill/stroke shape on `vqe_path_t` |
| button | `vqe_button` | padded surface with a centred label child |

Not yet: table, image, video, submenus.

## Display

```c
uint32_t fb[720 * 1280];
vqe_display_t * d = vqe_display_create(720, 1280, fb);
vqe_display_set_root(d, root);
vqe_display_refresh(d);          /* layout + draw into fb */
```

`vqe_display_set_flush` installs a callback that receives the whole frame.
There is no partial redraw yet: every refresh paints all pixels.

## Timers

```c
int32_t id = vqe_timer_add(100, on_tick, user);   /* repeating */
vqe_tick(ms);
vqe_timer_cancel(id);
```

16 slots, no priorities, no one-shot flag. `vqe_time()` returns the virtual
milliseconds fed to `vqe_tick`.

## Animation

```c
vqe_anim_fade(node, 255, 200);              /* subtree opacity, EASE_OUT */
vqe_anim_scroll(node, 0, 180);              /* scroll_y, EASE_OUT        */

vqe_anim_fade_ease(node, 0, 400, VQE_EASE_SOFT);
vqe_anim_scroll_ease(node, 0, 260, VQE_EASE_IN_OUT);

if(vqe_anim_active()) vqe_display_refresh(d);
```

16 slots. Values advance in `vqe_tick` and at the start of
`vqe_display_refresh`. An animation stops when its node is deleted. Progress is
computed from elapsed time, never from a frame count, so the same animation
lands on the same value at 8 ms steps and at 33 ms steps.

Five curves, all normalised to start at 0 and end at 1 with no overshoot:

| Curve | Shape | Use for |
|-------|-------|---------|
| `VQE_EASE_LINEAR` | constant speed | progress bars, indeterminate sweeps |
| `VQE_EASE_IN` | quadratic, slow start | things leaving the screen |
| `VQE_EASE_OUT` | quadratic, fast start | **default**; anything the user triggered |
| `VQE_EASE_IN_OUT` | smoothstep | scrolls to an anchor, sheets |
| `VQE_EASE_SOFT` | cubic out | long fades, ambience |

`vqe_ease(VQE_EASE_OUT, t)` is public so a component driving its own motion can
reuse the same curves.

There is no keyframe, colour or spring animation yet.

## Frame statistics

```c
vqe_frame_reset();
... draw frames ...
vqe_frame_last_ms();    /* cost of the most recent refresh */
vqe_frame_peak_ms();    /* worst refresh since the reset  */
vqe_frame_count();
```

Smoothness is a worst-frame property, not an average one: at 60 Hz a frame has
16.7 ms, and a single 30 ms frame is a visible hitch even if the mean is 4 ms.
Use `peak` to detect that. The clock is `QueryPerformanceCounter` on Windows and
`CLOCK_MONOTONIC` elsewhere, so the number is real wall time, not the virtual
time fed to `vqe_tick`.

`./build.sh smooth` asserts the peak stays under 16.7 ms for a 109-node screen.

## Rendering cost

Measured on the 360x640 reference dashboard (82 nodes), `gcc -O2`, UCRT64.
Reproduce with `./build.sh smooth` and the numbers in `tools/smooth.c`.

| Stage | Before | After |
|-------|--------|-------|
| full refresh | 6.25 ms | **1.04 ms** |
| layout | 0.064 ms | 0.072 ms |
| 340x44 card, r=12 | 0.170 ms | **0.012 ms** |
| 340x44 card, r=0 | 0.146 ms | **0.003 ms** |
| 340x44 border, r=12, 1 px | 0.171 ms | **0.016 ms** |
| 340x44 gradient, r=12 | 0.171 ms | **0.009 ms** |
| r=40 arc, 8 px, 270° | 0.222 ms | **0.033 ms** |
| 60 single-line text rows | — | 0.498 ms |

Four things account for it:

1. **Per-row instead of per-pixel geometry.** A rounded rectangle only has a
   curve inside its two r-wide corner squares. The fill emits those squares
   column by column and writes the straight middle as a store, so a card costs
   ~576 distance tests instead of ~15 000. Borders do the same for their ring.
2. **Exact division by 255 replaced by shifts.** `(x + 1 + (x >> 8)) >> 8`
   reproduces `x / 255` for every byte product, removing three integer
   divisions from the blend. Verified exhaustively over 0..65535.
3. **Single-pass strokes.** `vqe__canvas_line` and `vqe__canvas_arc` used to
   stamp a rounded rect or a circle at every step, and at partial alpha the
   stamps composited into each other — so a 45° line came out darker than a
   horizontal one and beaded along its length. Both now evaluate coverage once
   per pixel. Line weight is flat to 1.6 % across 0..90°, arc weight to 8 %.
4. **O(1) glyph lookup.** The glyph cache was a linear array scanned per
   advance and per blit, so a 40-character label did 1600 comparisons before
   drawing a pixel. An open-addressed index keyed by code point makes it
   5.3 ns/call.

Rounded clips (`VQE_FLAG_CLIP`) also anti-alias their corners now, which costs
one extra multiply per pixel inside a clipped subtree.

## Input

`vqe_input_pointer(d, x, y, down)` and `vqe_input_move(d, x, y)`.

- Hit testing walks children backwards. A node with `VQE_FLAG_CLICKABLE`, a
  slider, a switch or a checkbox can be hit.
- Press on a switch or checkbox toggles `CHECKED` and calls `on_change`.
- Press or move on a slider maps the pointer x to the value and calls
  `on_change`.
- Press on a text area focuses it; `vqe_input_key(d, ch)` inserts at the caret
  and `vqe_input_backspace(d)` deletes before it. `vqe_input_cursor(d, delta)`
  moves the caret; `vqe_input_blur(d)` drops focus.
- Press on a picker opens a popup list. Tap a row to select; an outside tap
  closes it. Drag inside the list to scroll when it is taller than the cap.
- Press on a clickable node sets `PRESSED`; releasing over the same node calls
  `on_tap`.
- `vqe_input_focus_next` / `_prev` (Tab) walk every clickable node and fields;
  `vqe_input_focus_activate` (Enter) taps or toggles the focused node. There is
  no multi-touch.

## Scroll feel

A pointer down anywhere inside a `VQE_FLAG_SCROLL` node arms a drag. That
includes the gaps between rows and the empty space past the last one, because
`vqe_node_hit` only returns nodes that handle clicks and a finger does not care
where the rows end.

The drag is armed on press but **committed** only once the pointer has moved
`VQE_DRAG_SLOP` (5 px). A press-and-release inside the slop still calls
`on_tap`, so a list of buttons stays a list of buttons. Once committed, the
release skips `on_tap` entirely.

Three behaviours, all stepped from `vqe_tick` against wall time:

| | |
|---|---|
| **attachment** | inside the limits the content moves exactly as far as the finger — `scroll_y -= dy`, no easing, no lag |
| **momentum** | the last drag samples set a velocity (smoothed 60/40 against the previous one); on release anything above `VQE_FLICK_MIN_SPEED` (120 px/s) coasts and decays |
| **elasticity** | past either limit only the part of the movement beyond the limit is scaled by `overscroll_resist`, capped at `overscroll` px; on release it springs back |

Two details worth knowing because they are easy to get wrong:

- **Friction integrates.** Distance per step is the exact integral
  `v0/k * (1 - e^(-k*dt))`, not `v_new * dt`. The latter under-counts by an
  amount that depends on the step size, so the same flick travels further at
  60 Hz than at 30 Hz. With the integral the landing point agrees to ~1 %.
- **Resistance is per step.** Scaling the *absolute* overscroll offset each
  step makes the pull converge on a value short of the cap, so a hard pull
  feels like it barely moves. Only the increment is scaled.

```c
n->style.overscroll = 0;      /* hard stop at the limit */
n->style.overscroll = 48;     /* default give */
n->style.overscroll_resist = 255;  /* no resistance: tracks 1:1 */
n->style.overscroll_resist = 64;   /* heavy, rubbery */

vqe_scroll_flick(node, 1200.0f);  /* throw it programmatically */
vqe_scroll_settle(node);          /* ease back inside the limits */
vqe_scroll_stop(node);            /* freeze */
vqe_scroll_velocity(node);        /* px/s, 0 at rest */
```

`vqe_layout` bounds `scroll_y` to `-overscroll .. max + overscroll` rather than
to the hard limits. Layout runs every frame, so clamping to the hard limits
there would erase an overscroll before it could spring back.

## Liquid Glass

A real pane is three things: it **refracts** what is behind it, it **tints**,
and it **catches a highlight** on the rim. A translucent box only does the
second, which is why it reads as a tinted panel rather than a material.

Three style fields, all off by default:

| field | meaning |
|---|---|
| `frost` | backdrop blur radius in px; `0` disables the whole glass path |
| `frost_opa` | 0..255, how fully the blur replaces the fill; `0` means 255 |
| `bg_opa` | left low (VQGraphies uses 60) so the pane tints without hiding the blur |

### Refraction

`vqe__canvas_frost` copies the rect, blurs it, and composites the result back
inside the rounded outline. Four details matter more than the blur itself:

- **Sample over an expanded rect.** The blur is taken from `area` grown by
  `pass` on every side, so edge pixels average real neighbours instead of
  clamping to themselves. Clamping turns the border into a bright rim of its
  own — the usual giveaway of fake glass. That extra margin is the whole
  difference between "blurred" and "frosted".
- **Blur at half resolution.** A box blur is a low-pass filter, so anything
  finer than its kernel is already being discarded. Averaging 2×2 blocks first
  throws away exactly the frequencies the blur would throw away anyway, for a
  quarter of the work. Composed over a real dashboard the result differs from
  full-resolution blurring by a mean of **0.11 levels**, max 4/255 — invisible.
  The sample is upsampled bilinearly, split into a horizontal pass per source
  row and a vertical blend, so each row's work is reused by the rows that share
  its block.
- **Separable box blur ×3 ≈ Gaussian.** Each pass is a sliding-window sum, so
  cost per pixel is O(1) regardless of radius: only the window edge moves.
- **The window must be a true average.** Dividing by a 16.16 reciprocal is not
  good enough: `round(65536/11)` makes 96 come out 95, and because three passes
  in each direction compose, six passes drift 3 %. A flat field frosted twice
  then comes out visibly darker than one frosted once — the pane is darkening
  the backdrop, not filtering it. The reciprocal is 23.9 fixed point rounded
  *up*, which is exact to well under one level and still a shift instead of a
  divide. The test suite asserts drift ≤ 1 level at every radius.

Compositing goes through `corner_alpha`, the same coverage function the fills
use, so a frosted corner is anti-aliased exactly like an opaque one and the
blur never spills past the rounded edge. Most of a pane is interior, so rows
outside the corner band take a loop with no coverage test in it at all.

Cost, measured on a 663×301 card: **2.5 ms** from 5.0 ms before the
half-resolution pass and the row cache. The whole-pane composite — not the
blur — dominates once the buffer is that small.

The blur radius and the backdrop structure interact: a blur only dissolves
detail *smaller* than itself. Frosting a 20 px checker with a 12 px radius
leaves it visibly checkered — not a bug, just the regime. Measured: a 20 px
checker at radius 40 drops contrast **100 % → 1 %**, and the same call at
radius 0 leaves the pixels untouched.

### Highlight

`vqe__canvas_veil` lays a vertical alpha ramp — deepest at the top, squared
falloff — clipped to the same rounded rect, painted after the border so it sits
on the inside edge of the rim where a specular band physically lands. Measured
on a rendered pane: luma **208 → 40 over 151 rows, monotonic, 0 reversals**.

### Backdrop

The engine cannot know what is behind the window, so the host supplies it:

```c
typedef bool (*vqe_backdrop_cb)(void * user, vqe_canvas_t * canvas);
void vqe_display_set_backdrop(vqe_display_t * d, vqe_backdrop_cb cb, void * user);
```

`vqe_display_refresh` clears, calls the backdrop, then walks the tree. Without
a backdrop a frosted pane blurs black, which is correct and looks like nothing;
the hook exists so a host can paint a wallpaper, a photo, or a blurred copy of
its own previous frame. `tools/shot.c` paints a diagonal colour field plus five
saturated blooms — vivid on purpose, because a flat grey backdrop cannot show
whether glass is working.

A skin that wants glass therefore leaves its canvas **open**: `vqg_paint_canvas`
sets `bg_opa = 0` when the skin's `glass` trait is nonzero. Otherwise the sheet
paints over the backdrop the host just drew, and every pane above it frosts a
flat colour instead of the scene.

## Ownership

- The application owns nodes and deletes the root with `vqe_node_delete`.
- The display does not delete the root.
- Fonts stay in the process-wide cache until `vqe_font_close_all`.
- Input keeps one pressed-node pointer. Clear it by releasing.

## Mapping VQGraphies onto VQE

The engine was built for the existing vocabulary, so the port is mostly
mechanical:

| VQGraphies | VQE |
|------------|-----|
| `vqg_node_t` | `vqe_node_t` |
| `vqg_node_surface` | style fill + radius + shadow |
| `vqg_node_column/row` | `vqe_node_set_flow` |
| `vqg_paint_*` | writes `vqe_style_t` fields |
| `vqg_skin_wear` | swap palette, replay styles |
| `vqg_textbox` | `vqe_textarea` + `vqe_input_key` |
| `vqg_picker` | `vqe_picker` (popup list, screen-capped and drag-scrollable) |
| fonts | `vqe_font_open` |
| labels, bars, sliders, switches, checkboxes, arcs, charts | VQE widgets of the same names |

Everything the vocabulary needs is present: popup list, multi-line editor,
screen fades, keyboard traversal, opacity groups, clip to a rounded shape,
gradients, and the chart/arc detail the kits use.

Still missing, and deliberately so: partial (damage-rectangle) redraw — every
`vqe_display_refresh` paints all pixels — plus kerning, shaping, RTL and
multi-touch.
