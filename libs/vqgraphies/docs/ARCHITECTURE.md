# VQGraphies architecture

This document explains how the library is put together and why. For the naming
rules see [`NAMING.md`](NAMING.md). For tasks see [`GUIDE.md`](GUIDE.md). For
the engine see [`ENGINE.md`](ENGINE.md).

## 1. Layers

```
application screen
      |
      v
vqg_view.h     components: card, list, button, text box, picker, ... dialog
      |
      v
vqg_kit.h      composed blocks: header, panel+rows, stat tile, gauge, trend
      |
      +-------------------+
      v                   v
vqg_node.h            vqg_paint.h
structure             appearance
      |                   |
      +---------+---------+
                v
        paint record (vqg_look) per node
                |
                v
        engine: VQE (engine/)
                |
                v
        host display / framebuffer
```

The public surface has four levels:

- `vqg_node.h`: create and arrange the tree. It never sets a colour.
- `vqg_paint.h`: give an existing node a look. It never changes layout.
- `vqg_kit.h`: pre-assembled page blocks.
- `vqg_view.h`: named components with typed child slots.

`vqg_skin.h` supplies the tokens all of them read. `vqg_types.h` holds the
enums and the three handles (`vqg_node_t`, `vqg_sheet_t`, `vqg_color_t`). The
handles are the engine's types:

```c
typedef vqe_node_t  vqg_node_t;
typedef vqe_node_t  vqg_sheet_t;
typedef vqe_color_t vqg_color_t;
```

## 2. Skins are data

A skin is a `vqg_skin_t`:

- a palette, one colour per `vqg_role_t`;
- a type ramp, one runtime font per `vqg_type_t`, with letter and line space;
- a metric ramp, one integer per `vqg_metric_t` (gaps, radii, strokes,
  elevation);
- shape traits: `squared`, `flat`, `uppercase_labels`;
- a `light` flag.

Fonts are loaded from `engine/fonts/Montserrat-Medium.ttf` by the presets at
the sizes the ramp needs. The engine caches them by path and size.

Nothing in a skin knows about widgets. Five presets ship in `vqg_skin.c`.
`vqg_skin_enroll` copies the name into a fixed 16-slot registry, so the skin
pointer must stay alive for the program's lifetime.

### Tone resolution

A tone is an intent, not a colour. `vqg_tone_pair` maps it to:

- `fill`: the skin's surface mixed a little toward the tone colour;
- `ink`: a strong version of the tone, mixed toward the skin's ink.

Accent is special: its chip ink uses `ACCENT_HI` on dark skins. Because both
halves come from the same skin, a chip or an action cannot end up with a fill
and an ink that do not belong together.

## 3. The paint record

Painting is not a one-way style write. Each painter stores a small record in a
side table keyed by node (`src/vqg_look.h`):

```
surface kind + depth/role/tone
ink kind + type role + colour role/tone
action variant + tone
chip flag + tone
meter flag + tone
divider edge
composite widget kind + tone
selected mark
```

The record holds intent, never pixels. That is why it survives a skin change.

The table lives in `vqg_paint.c` and is released with the node
(`vqg_node_drop` and `vqg_sheet_dismiss` walk children first). The engine's
`node->user` slot is used for engine callbacks, so application state goes
through the `vqg_node_on_*` hooks, which keep their own bindings.

### Re-skin walk

`vqg_skin_wear_skin` sets the current skin and calls `vqg__repaint_tree(NULL)`.
The walk visits every live sheet, reads each look, and replays it with the new
skin:

1. surface (canvas, depth or role fill);
2. action, chip or meter;
3. composite widget parts (slider, switch, checkbox, field, picker, input row);
4. divider;
5. selection mark;
6. ink.

Painters are idempotent. Replaying one twice gives the same result. The tree is
not rebuilt, so pointers, typed text, scroll position and selection all stay.

## 4. Painters preserve geometry

Painters only write appearance fields: fill, border, radius, shadow, text
colour, font, tracking and the padding a component owns. They never reset the
node's width, height, grow flag or margins.

Smaller helpers adjust one axis at a time (`vqg_node_pad_hor`,
`vqg_node_width`) so a painter can change its inner spacing without losing the
caller's size. The widget test checks that no component collapses to a default
size.

## 5. Component patterns

Every component follows the same shape:

- the constructor returns a typed struct with named slots, so callers never
  walk the tree to find a part;
- every part is painted through `vqg_paint.h`, so it re-skins;
- the struct is a **caller-owned copy**. Widgets must not store a pointer to
  it.

Bindings that need to outlive the struct use data owned by the tree:

- a node pointer (the label for a slider or meter readout);
- a small heap record holding the callback and user pointer.

The engine reports taps and changes with `(node, user)` and `(node, value,
user)`. `src/vqg_node.c` and `src/vqg_view.c` use small shims to convert these
to the VQG signatures, instead of casting function pointers (which would be
undefined behaviour).

## 6. Layout model

`vqg_node_flow` maps the vocabulary to the engine's flex layout:

- `VQG_FLOW_ROW` / `VQG_FLOW_COLUMN`;
- `VQG_ALIGN_START`, `CENTER`, `END`, `STRETCH`, `BETWEEN`;
- one gap in pixels.

`vqg_node_row` and `vqg_node_column` are the common cases. Sheets are columns
with zero gap. Text is content-sized and does not wrap by default;
`vqg_node_fill_width` switches it to 100% width plus wrapping.

A percent size resolves against the parent's content box, so the parent needs a
definite width or height. `vqg_node_trail` and `vqg_node_center` mark a child
absolute: it keeps its natural size and sits on top of the flow.

## 7. Rendering and verification

The host owns one `vqe_display_t` over an XRGB8888 buffer. The engine lays out
the tree, paints the whole frame into the buffer and calls the flush callback
once with the whole area. There is no partial redraw.

- `tools/shot.c` builds a dashboard and a tall component catalogue, then writes
  PNGs with `tools/png_write.c`. The tall page is captured in viewport slices
  by setting the sheet's scroll offset; each content row is copied exactly
  once.
- `tools/widgets.c` builds every component on a real framebuffer, asserts node
  styles and measured geometry, drives pointer input, and re-skins a live tree.
- `tools/contrast.c` computes the contrast ratio of every ink/background pair
  from the skin palette.

## 8. Invariants

1. `vqg_node.h` never sets colour; `vqg_paint.h` never changes layout.
2. A painter records intent before it draws.
3. Painters preserve geometry.
4. Application code never names a colour.
5. The look table belongs to VQG.
6. A component struct is a copy; do not store its address in a widget.
7. Re-skinning must not rebuild the tree.

## 9. Engine boundary

The boundary is now clean. Public headers include `vqe.h` and expose only
engine value types and handles. Everything below
`vqg_*` is the in-repo engine:

| Need | VQE |
|------|-----|
| object handle | `vqe_node_t` |
| colour | `vqe_color_t` value struct |
| font | `vqe_font_t`, loaded from a TTF at runtime |
| chart series | chart node's point list |
| glyphs | ordinary text (no icon font) |
| percentage size | `VQG_PCT(x)` in `vqg_node.h` |
| printf checking | `VQG_PRINTF` compiler attribute |

The engine has no third-party UI dependency. See the removal notes for the
record of the engine migration.
