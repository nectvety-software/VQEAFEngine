# AMBER Component Library

AMBER is a second component layer beside QEAF, on the same VQE engine. It
carries the design language of two reference sheets — a dark charcoal
instrument sheet and a cream paper specimen sheet — in one header: 14 named
components, a dark and a light theme, vector glyphs, and instrument-style
geometry drawn with anti-aliased paths.

- Header: `include/amber/amber.h`
- Sources: `src/amber.c`, `src/amber_parts.c`, `src/amber_internal.h`
- Showcase: `./build.sh amber` writes `out/amber-dark.png`, `out/amber-light.png`
- Checks: `./build.sh amber-check` (122 behaviour checks)

## Start

```c
#include "amber/amber.h"

amber_theme_t theme = amber_theme_dark();
amber_theme_use(&theme);
amber_font_dir("engine/fonts");

vqe_node_t * page = vqe_node_new(NULL);       /* or a VQG sheet */
page->style.w = 760;
page->style.h = 1360;
page->style.bg = amber_theme()->canvas;
page->style.bg_opa = 255;
vqe_display_set_root(display, page);

amber_card_t card = amber_card(page, 222, 222);
amber_ring_t ring = amber_ring(card.body, 168, 20, 72);
amber_ring_set(&ring, 84);

vqe_display_refresh(display);
```

Components capture the current theme when you create them. Call
`amber_theme_use` before you build a page. To re-theme a page, build it again.

## Theme

```c
typedef struct {
    bool        dark;
    vqe_color_t canvas, surface, surface_hi, surface_lo;
    vqe_color_t text, muted, faint, border;
    vqe_color_t track;
    vqe_color_t accent, accent_hi, accent_lo;
    vqe_color_t on_accent, accent_ink, stroke;
    vqe_color_t positive, caution, negative;
    int16_t     radius, tile_radius;
    uint8_t     glow_opa;
} amber_theme_t;

amber_theme_t        amber_theme_dark(void);
amber_theme_t        amber_theme_light(void);
void                 amber_theme_use(const amber_theme_t * theme);
const amber_theme_t *amber_theme(void);
vqe_font_t          *amber_font(int px);
void                 amber_font_dir(const char * dir);
```

| Token | Dark | Light | Used by |
| --- | --- | --- | --- |
| `canvas` | `#181818` | `#f8e8d8` | page background |
| `surface` | `#1f1f26` | `#fdf6ec` | card bottom stop |
| `surface_hi` | `#2b2b35` | `#fffbf4` | card top stop, rim tile top |
| `surface_lo` | `#141418` | `#ecdcc9` | slider well, meter track, dark toggle |
| `text` | `#f4eee2` | `#483828` | titles, row title, icons on paper |
| `muted` | `#bdb4a6` | `#6b5847` | captions, row detail, outline tile glyph |
| `faint` | `#77726c` | `#9c8672` | dial ticks, dotted ring, light outlines |
| `border` | `#3a3a45` | `#e0cfbb` | card edge |
| `track` | `#4c4c5a` | `#e2d1be` | dim bars, empty ring/meter, outlines |
| `accent` | `#f8b848` | `#f8b848` | the amber |
| `accent_hi` | `#ffd47f` | `#ffd47f` | gradient top, halo colour |
| `accent_lo` | `#c9842e` | `#e09a3a` | gradient bottom |
| `on_accent` | `#241705` | `#352204` | ink and glyphs on amber fills |
| `accent_ink` | `#f8c870` | `#9a5b10` | amber text on canvas or surface |
| `stroke` | `#f8b848` | `#df9c3c` | outline pill and round-outline tile rim |
| `positive` | `#8fd47a` | `#4f9448` | spare semantic tone |
| `caution` | `#f8b848` | `#c27a1c` | spare semantic tone |
| `negative` | `#ff7263` | `#c9503f` | spare semantic tone |
| `radius` | 28 | 28 | card corner |
| `tile_radius` | 18 | 18 | tile corner at 56 px, scaled with size |
| `glow_opa` | 64 | 80 | halo opacity behind glowing parts |

Dark is the default until `amber_theme_use` is called. `amber_font` returns the
shared Montserrat face at `px` and is cached; it delegates to the QEAF font
cache, so `amber_font_dir` and `qeaf_font_dir` are the same switch.

The dark sheet is charcoal on charcoal with amber light: cards run
`surface_hi` to `surface` so the top edge catches light, and only amber parts
glow. The light sheet is cream paper with brown ink; gradients darken to
`accent_lo` and `accent_ink` carries amber into text.

Contrast is checked, not assumed: `text` on `canvas` and on `surface_hi` is at
least 7:1 (AAA), `muted` on `surface`, `on_accent` on `accent`, and
`accent_ink` on `surface_hi` and on `canvas` are at least 4.5:1 (AA), in both
themes.

## Angles

Gauge angles are degrees, `0` at 12 o'clock, positive clockwise:

```c
x = cx + r * sin(angle);
y = cy - r * cos(angle);
```

`-90` is 9 o'clock, `+90` is 3 o'clock, `180` is 6 o'clock. Arcs are built from
cubic Béziers with at most 45° per segment, so a ring is smooth at any size.

## Sizes

| Constant | Value | Meaning |
| --- | --- | --- |
| `AMBER_SLIDER_H` | 48 px | slider root height (28 px track, 26 px knob) |
| `AMBER_TOGGLE_SIZE` | 56 px | toggle squircle |
| `AMBER_BARS_MAX` | 16 | bar columns |
| `AMBER_TREND_MAX` | 32 | trend points |

Other fixed measures: card padding 18 px and child gap 12 px; blob 48 px tall
with a 40 px disc and a 22 px glyph; row 64 px tall with a 44×14 lead pill;
icon viewbox 24×24 scaled to `px`; dial height `ceil(size/2 + 8)` or less.

Constructors reuse the parent node as the layout root and return a struct by
value. Invalid arguments return a zeroed struct (`root == NULL`) instead of
asserting; the guards are listed under each component.

## Behaviour

- **Slider** drags through VQE pointer input. The visible slider is custom art;
  an invisible `vqe_slider` (opacity 0, range 0..100) sits over it as the drag
  surface. Pointer down and move update the value, repaint the knob and fill
  and call `on_change`. `amber_slider_set` repaints without calling the
  callback.
- **Toggle** is clickable. A tap flips `VQE_FLAG_CHECKED`, repaints, then calls
  `on_change` with 1 or 0. `amber_toggle_set` repaints without calling back.
- **Pill** and **tile** roots are clickable with a 4 px hit margin; a tap calls
  the registered callback.
- **Gauges, bars, trend, meter** are read-only; setters repaint the paths.
- **Halo glow** is a separate amber node behind the glowing part with
  `bg_opa = glow_opa`. The engine's shadow pass paints black only, so amber
  light is painted as an opaque-ish shape, not a blurred shadow.

## Components

### 1. Card — `amber_card_t`

```c
amber_card_t c = amber_card(page, 222, 222);
amber_row_t r = amber_row(c.body, 186, "Pulse", "Resting 64 bpm", "72");
```

Gradient surface block (`surface_hi` → `surface`), 1 px border, soft shadow,
radius `theme.radius`, padding 18 px. `body` is the root: children flow in a
centered column with a 12 px gap. Rejects a NULL parent.

### 2. Ring — `amber_ring_t`

```c
amber_ring_t r = amber_ring(card.body, 168, 20, 72);
amber_ring_set(&r, 84);                     /* clamps 0..100 */
amber_ring_set_angles(&r, -90, 300);        /* start, sweep */
int32_t v = amber_ring_value(&r);
```

Closed ring gauge with a dim `track`, an amber-gradient `arc` and two round
`cap` discs at the radial ends. `size` ≥ 16, `thickness` clamped to
2..`size/2 - 2`. Default angles `-90, 360`. Value 0 hides arc and caps; 100
draws a full donut without caps; in between the arc is an annular sector with
round caps tinted to the gradient at their height.

### 3. Multi-ring — `amber_rings_t`

```c
amber_rings_t g = amber_rings(card.body, 168, 64);
amber_rings_set(&g, 88);
```

Three layers at `size` ≥ 40: a 28-dot outer ring in `faint`, a dim track ring
and an inner amber arc starting at 12 o'clock. The dotted ring is made of
8-sided dots, not a dashed stroke.

### 4. Dial — `amber_dial_t`

```c
amber_dial_t d = amber_dial(card.body, 186, 68);
amber_dial_set(&d, 40);
```

Semicircular gauge, `size` ≥ 48, `-90..90` sweep. Thirteen tick dots sit just
outside the arc, a dim sector is the track, and the amber sweep grows from
9 o'clock over the top. The root height is computed from the size
(`size/2` plus the stroke and padding, stored in `d.h`); the dial is about half
as tall as it is wide.

### 5. Bars — `amber_bars_t`

```c
const int16_t v[5] = { -36, -58, -80, 94, 100 };
amber_bars_t b = amber_bars(card.body, 160, 150, v, 5);
amber_bars_set(&b, v, 5);
```

Rounded columns on a shared baseline. `vals[i]` is a signed percent of `h`:
positive draws an amber gradient column, negative draws a flat `track` column
of the same magnitude, 0 draws nothing. `w` ≥ 12, `h` ≥ 12; up to 16 values.
Column width is 52 % of the slot, clamped so columns never touch or overhang,
and every column is at least as tall as it is wide.

### 6. Trend — `amber_trend_t`

```c
const int16_t pts[7] = { 16, 26, 22, 42, 38, 60, 76 };
amber_trend_t t = amber_trend(card.body, 186, 140, pts, 7, true);
amber_trend_set(&t, pts, 7);
```

Thick polyline through 0..100 heights, oldest first, left to right. With
`fill == true` a gradient area is drawn under the line and a 10 px dot marks the
last point. One point hides the area (nothing to fill); fewer than two points
draws no line. `w` ≥ 16, `h` ≥ 16, up to 32 points.

### 7. Slider — `amber_slider_t`

```c
amber_slider_t s = amber_slider(card.body, 220, 58);
amber_slider_on_change(&s, on_value, ctx);
amber_slider_set(&s, 80);
amber_slider_set_width(&s, 280);
int32_t v = amber_slider_value(&s);
```

Pill slider, `w` ≥ 48, fixed height `AMBER_SLIDER_H`. The track is an outlined
pill, the fill a gradient pill ending under the knob, the knob a bright disc
with a 42 px halo behind it. The knob travels from `x = 13` to `x = w - 13`.
The hidden `hit` node is the drag surface; `amber_value_cb_t` receives 0..100.

### 8. Meter — `amber_meter_t`

```c
amber_meter_t m = amber_meter(card.body, 186, 24, 62);
amber_meter_set(&m, 88);
```

Read-only pill track (`surface_lo` with a `track` outline), amber gradient
fill inset 3 px, and a round marker with a 2 px surface rim standing 2 px proud
of the track. `w` ≥ 24, `h` ≥ 8. Value 0 hides fill and marker; 100 fills the
inner width with the marker clamped inside the track.

### 9. Toggle — `amber_toggle_t`

```c
amber_toggle_t t = amber_toggle(row, true);
amber_toggle_on_change(&t, on_toggle, ctx);
amber_toggle_set(&t, false);
bool on = amber_toggle_is_on(&t);
```

56 px squircle. On: gradient face (`accent_hi` → `accent`), no border, a halo
behind it. Off: flat `surface_lo` face with a 2 px outline (`track` in dark,
`faint` in light), no halo. Tap flips it; hit margin 4 px.

### 10. Pill — `amber_pill_t`

```c
amber_pill_t p = amber_pill(row, "Start", AMBER_PILL_GLOW, 112, 44);
amber_pill_on_tap(&p, on_start, ctx);
amber_pill_set_label(&p, "Stop");
```

Pill button, `w` ≥ 20, `h` ≥ 16, radius `h/2`, centred 14 px label.

| Variant | Face | Ink | Halo |
| --- | --- | --- | --- |
| `AMBER_PILL_OUTLINE` | hollow, 2 px `stroke` | `accent_ink` | none |
| `AMBER_PILL_FILL` | gradient `accent` → `accent_lo` | `on_accent` | none |
| `AMBER_PILL_GLOW` | gradient `accent_hi` → `accent` | `on_accent` | amber, `glow_opa` |

A NULL or empty label leaves `label == NULL`.

### 11. Blob — `amber_blob_t`

```c
amber_blob_t b = amber_blob(row, 230, AMBER_ICON_CHECK);
```

`w` ≥ 80, 48 px tall: a 40 px amber-gradient disc at x 4 with a 22 px glyph in
`on_accent`, a 42 px halo behind it, and an outlined pill track to its right
(`w - 60` wide, 24 px tall). Use it as an icon coin with a status or progress
slot.

### 12. Tile — `amber_tile_t`

```c
amber_tile_t t = amber_tile(row, 64, AMBER_ICON_HEART, AMBER_TILE_SOLID);
amber_tile_on_tap(&t, open_heart, ctx);
```

Icon tile `size` ≥ 24 with a glyph at 38 % of the size. Radius is `size/2` for
round variants, else `tile_radius * size / 56` (18 px at 56). Halo extends
6 px beyond the face. Variants:

| Variant | Face | Rim | Ink | Halo |
| --- | --- | --- | --- | --- |
| `AMBER_TILE_SOLID` | gradient `accent_hi` → `accent` | — | `on_accent` | amber |
| `AMBER_TILE_OUTLINE` | hollow | 2 px `track` (dark) / `faint` (light) | `muted` | none |
| `AMBER_TILE_RIM` | gradient `surface_hi` → `surface` | 3 px `accent` | amber ink | 2/3 amber |
| `AMBER_TILE_ROUND` | amber disc gradient | — | `on_accent` | amber |
| `AMBER_TILE_ROUND_OUTLINE` | hollow disc | 2 px `stroke` | `accent_ink` | none |

### 13. Row — `amber_row_t`

```c
amber_row_t r = amber_row(list, 696, "Morning walk", "4.2 km  -  52 min", "312");
```

List row, `w` ≥ 120, 64 px tall, padding 10 px, row flow with a 14 px gap:
44×14 amber lead pill, a growing column with a 15 px title and an optional
12 px muted detail, and an optional 15 px `accent_ink` value on the right.
`detail` or `value` may be NULL; the nodes are then absent.

### 14. Icons — `amber_icon`

```c
vqe_node_t * ic = amber_icon(row, AMBER_ICON_HEART, 24, amber_theme()->text);
```

Vector glyphs on a 24×24 viewbox, scaled to `px` square, filled with `ink`.
They are `vqe_path` nodes, so they inherit gradient, opacity and node
positioning like any other node. Available: `DOT`, `RECORD` (three concentric
discs), `PLAY`, `PAUSE`, `HEART`, `BUBBLE`, `POINTER`, `CHECK`, `PLUS`.
`AMBER_ICON_NONE`, an unknown value, `px <= 0` or a NULL parent returns NULL.

## Geometry and paths

All custom art is anti-aliased vector geometry; nothing is a bitmap.

- `amber__circle`, `amber__donut`, `amber__sector` build closed paths from
  cubic arcs. `amber__sector` is an annular sector: outer arc, radial line,
  inner arc reversed, close.
- `amber__round_rect` builds pill and bar columns from 22.5° corner steps.
- `amber__dots` places 8-gon dots around an arc for dial ticks and the dotted
  ring. Dots are separate contours inside one path.
- The path fill is scanline parity fill. Two contours (donut) fill the ring
  with a hole; three concentric contours (RECORD) fill the outer band and the
  inner disc; separate dots fill individually.
- Vertical gradients on paths run `style.bg` at the top to `style.bg2` at the
  bottom, across the node box.
- `amber__gauge_arc` is the one code path behind ring, multi-ring and dial:
  it builds the sector or donut for the current value, applies the
  `accent_hi` → `accent_lo` gradient, and positions and tints both cap discs.
- Path limits are the engine's: 1024 points and 32 contours per path.

## Limits

- Text is ASCII only, in the shared Montserrat face. Icons are vector glyphs,
  not an icon font.
- Value components are 0..100. There are no negative or arbitrary ranges; use
  `bars` with signed values for bidirectional data.
- The slider and toggle report user changes only. Programmatic setters repaint
  without firing callbacks, so there is no feedback loop.
- Theme changes do not repaint existing components. Rebuild the page.
- Callback storage is heap-allocated: each `*_on_tap` binding allocates a small
  slot, and each slider or toggle allocates a core. They live as long as the
  tree; there is no unbind call, so binding the same pill twice leaves the
  first slot unused. Do not copy a handle after binding it.
- Halos are amber shapes at low opacity, not blurred shadows. On very light
  backgrounds they read faintly by design.
- No animation: values jump to their new geometry on the next refresh.

## Build and test

```sh
./build.sh amber          # showcase sheets in out/amber-dark.png, out/amber-light.png
./build.sh amber-check    # 122 behaviour checks
./build.sh check          # the whole suite: contrast, widgets, QEAF, AMBER, smooth
./build.sh gallery        # rebuilds the sheets and out/gallery.html
```

`amber_check` covers the theme contrast pairs, every constructor and setter,
clamping, angle handling, slider knob travel, pointer drag on the hidden
slider, toggle/pill/tile taps, and pixel proofs on a framebuffer for the bars
(colours and gradient direction), the canvas and the meter fill.
