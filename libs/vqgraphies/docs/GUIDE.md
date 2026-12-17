# VQGraphies guide

A task guide for using the library. For the rules behind it, read
[`ARCHITECTURE.md`](ARCHITECTURE.md). For signatures, read [`API.md`](API.md).
For the engine under it, read [`ENGINE.md`](ENGINE.md).

## 1. Build

```bash
./build.sh lib        # build/libvqg.a (library + VQE)
./build.sh check      # contrast and widget tests
./build.sh gallery    # PNGs and out/gallery.html
./build.sh clean      # remove build/ and out/
```

On Windows, use MSYS2 UCRT64. `build.sh` adds the toolchain to `PATH` if `gcc`
is missing. The PNG tools need zlib.

## 2. Set up a display

The host owns the display. Create it, give it a framebuffer, then create the
first sheet and attach it.

```c
#define W 720
#define H 1280
static uint32_t fb[W * H];

static void flush_cb(void * user, const vqe_area_t * area, const uint32_t * px)
{
    /* The whole frame is already in fb; copy it to the panel here. */
    (void)user; (void)area; (void)px;
}

vqe_display_t * d = vqe_display_create(W, H, fb);
vqe_display_set_flush(d, flush_cb, NULL);

vqg_begin();                                   /* enrols skins, makes a sheet */
vqe_display_set_root(d, vqg_sheet_current());

vqe_display_refresh(d);                        /* layout + draw + flush */
```

`vqg_pump()` returns a suggested delay in ms. `vqg_redraw()` is a no-op: the
host owns `vqe_display_refresh`.

Pointer events: `vqe_input_pointer(d, x, y, down)` and `vqe_input_move`.
Typing: `vqe_input_key(d, ch)` and `vqe_input_backspace`, after a text box has
focus from a tap. Tab and Enter reach the whole tree through
`vqe_input_focus_next`, `vqe_input_focus_prev` and `vqe_input_focus_activate`.

## 3. Sheets and pages

A sheet is a full-screen page.

```c
vqg_sheet_t * page = vqg_sheet_current();
vqg_node_pad(page, vqg_gap(VQG_GAP_LG));
vqg_node_column(page, vqg_gap(VQG_GAP_LG));
vqg_node_scrolls(page, true);
```

- `vqg_sheet_new()` creates a page that is not shown.
- `vqg_sheet_present(sheet)` makes it current. There is no transition.
- `vqg_sheet_dismiss(sheet)` deletes it and its tree.

The host must point the display at the current sheet itself:
`vqe_display_set_root(d, vqg_sheet_current());`.

## 4. Arrange a page

| Call | Effect |
|------|--------|
| `vqg_node_pad(node, px)` | inner spacing |
| `vqg_node_pad_hor(node, px)` | horizontal inner spacing |
| `vqg_node_nip(node, px)` | outer margin |
| `vqg_node_nip_hor/ver` | horizontal or vertical margin |
| `vqg_node_column(node, gap)` | stack children top to bottom |
| `vqg_node_row(node, gap)` | place children left to right |
| `vqg_node_flow(node, flow, main, cross, gap)` | full control |
| `vqg_node_grow(node, true)` | take the free space along the flow |
| `vqg_node_size/width/height` | fixed size in px |
| `VQG_FIT_CONTENT` | size to children |
| `VQG_PCT(100)` | percentage of the parent's content box |
| `vqg_node_round(node, VQG_RADIUS_MD)` | corner radius from the skin |
| `vqg_node_scrolls(node, true)` | drag, flick and bounce past the ends |
| `vqg_node_elastic(node, 48, 128)` | how hard the ends resist |
| `vqg_node_trail(node, h, v, dx, dy)` | place at an edge or centre |
| `vqg_node_center(node)` | centre in the parent |
| `vqg_node_hitbox(node, px)` | grow the tap area without moving anything |

### The dp grid

Spacing comes in two kinds, and the vocabulary keeps them apart. The five
**gaps** are the rhythm *between* children — how far apart two labels sit. The
**frame** is the distance *around* everything: the screen margin, the padding
inside a card, the height of a bar.

| Role | Light value | Meaning |
|---|---|---|
| `VQG_MARGIN` | 16 | left/right margin of the screen |
| `VQG_PAD_CARD` | 16 | padding inside a card, all four sides |
| `VQG_PAD_ACTION` | 24 | horizontal padding inside a button |
| `VQG_TOUCH` | 48 | **minimum tap target**, not a drawn height |
| `VQG_BAR_STATUS` | 24 | status strip height |
| `VQG_BAR_TOP` | 56–64 | top app bar height |
| `VQG_BAR_BOTTOM` | 64–80 | bottom navigation height |

Read them through the same accessor as any other metric:

```c
vqg_node_pad_hor(node, vqg_metric(VQG_MARGIN));
vqg_node_height(bar,  vqg_metric(VQG_BAR_TOP));
```

`VQG_TOUCH` is the one that needs explaining. A button is *drawn* 44 px tall —
the middle of the 40–48 range a button should look like — and reaches 48 px as
a **hit area**. Expanding the drawn box would make a dense action row look
loose and would move its neighbours; growing only the hit rect keeps the
picture tight and the tap reliable:

```c
vqg_node_hitbox(icon, 8);   /* a 32 px glyph becomes a 48 px target */
```

Overlaps resolve topmost-first, the same order as drawing.


Text is content-sized and does not wrap by default. Call
`vqg_node_fill_width` to make it fill the parent and wrap. Inside a row, use
`vqg_node_grow` so a label takes the free space.

Percent sizes need a parent with a definite size. A content-sized parent
cannot resolve `VQG_PCT`.

## 5. Paint

Painters take an existing node. They record intent and draw it with the current
skin.

```c
vqg_node_t * panel = vqg_node_new(page);
vqg_paint_surface(panel, VQG_DEPTH_RAISED);   /* card */
vqg_node_pad(panel, vqg_gap(VQG_GAP_LG));

vqg_node_t * title = vqg_node_text(panel, "Throughput", VQG_TYPE_TITLE);
vqg_paint_text_as(title, VQG_TYPE_TITLE, VQG_ROLE_INK);

vqg_node_t * chip = vqg_node_chip(panel, "+12.4%", VQG_TONE_POSITIVE);
vqg_node_t * act  = vqg_node_action(panel, "Deploy",
                                    VQG_ACTION_SOLID, VQG_TONE_ACCENT);
```

Depths: `SUNKEN`, `FLAT`, `RAISED`, `FLOATING`. Variants: `SOLID`, `OUTLINE`,
`GHOST`. Tones: `NEUTRAL`, `ACCENT`, `POSITIVE`, `CAUTION`, `NEGATIVE`, `INFO`.

### Text roles

`DISPLAY`, `TITLE`, `SUBTITLE`, `BODY`, `LABEL`, `CAPTION`. The skin owns the
font, size and tracking. Never set a font size in application code.

## 6. Components

Headers: `vqg/vqg_view.h`. Each constructor returns a struct with named slots.

### Card

```c
vqg_card_view_t c = vqg_card_new(page, "Fleet", "LIVE", VQG_TONE_POSITIVE);
vqg_node_text(c.body, "4 nodes", VQG_TYPE_BODY);

vqg_node_t * footer = vqg_card_footer(&c);
vqg_button_view_t b = vqg_button_new(footer, NULL, "Apply",
                                     VQG_ACTION_SOLID, VQG_TONE_ACCENT);
vqg_button_on_tap(&b, on_apply, state);
```

### List

```c
vqg_list_view_t list = vqg_list_new(page, "Fleet", "No nodes yet.");
vqg_row_view_t row = vqg_list_add(&list, "01", "edge-oregon-1",
                                  "us-west-2 / 12", "OK", VQG_TONE_POSITIVE);
vqg_row_mark(&row, true);
vqg_row_set_tail(&row, "DEGRADED", VQG_TONE_CAUTION);
```

### File list

A file row is not a list row with a label where the icon goes: it leads with a
tinted square *tile*, and its height is derived from that tile rather than
chosen. Use it for anything that is a document rather than a record.

```c
vqg_filelist_view_t files = vqg_filelist_new(page);
vqg_filelist_add(&files, "PDF", "Q4-roadmap.pdf", "2.4 MB · Today",
                 "2.4 MB", VQG_TONE_NEGATIVE);
vqg_filelist_add(&files, "IMG", "screenshot-1412.png", "812 KB · Today",
                 "812 KB", VQG_TONE_POSITIVE);
```

The tone tints the tile and the mark, so it should encode the *file type*, not
a status — a red tile on every error is a status; a red tile on every PDF is a
type. The separator is drawn *between* rows: appending a row moves the rule
onto the previous one, so the group never ends with a hairline sitting on its
own rounded edge. `vqg_file_set` retitles a row in place.

### Text box

```c
vqg_textbox_view_t box = vqg_textbox_new(c.body, "SERVICE", "e.g. api",
                                         "^", "ms", false);
vqg_textbox_set_text(&box, "checkout");
vqg_textbox_mask(&box, true);            /* password */
vqg_textbox_set_invalid(&box, true);     /* negative edge + caption */
const char * v = vqg_textbox_text(&box);
```

The glyph is plain text, not an icon font. The field takes typed input only
when it has focus; a tap focuses it. Pass `true` for `multiline` to get a
three-line field that wraps and accepts Enter. `vqe_input_key` inserts at the
caret; `vqe_input_cursor` moves it.

### Picker, toggle, check, slider, meter

```c
vqg_picker_view_t p = vqg_picker_new(c.body, "REGION", "us-west-2\neu-west-1");
vqg_picker_choose(&p, 1);

vqg_toggle_view_t t = vqg_toggle_new(c.body, "Page on failure", "on-call", true);
vqg_check_view_t  k = vqg_check_new(c.body, "I understand", false);

vqg_slide_view_t s = vqg_slide_new(c.body, "CPU", 0, 100, 72);
vqg_slide_set(&s, 80);

vqg_meter_view_t m = vqg_meter_new(c.body, "DISK", 0, 100, 64,
                                   VQG_TONE_CAUTION);
vqg_meter_set(&m, 90, "90 GB");
```

Tapping a picker opens a popup list near the field. Tap a row to select it;
tap outside to close. The selected row is highlighted. A long list is capped
to the screen: drag it to scroll, and a thin scrollbar shows the position. A
slider keeps its readout live; a meter clamps to its range.

### Dialog

```c
vqg_dialog_view_t d = vqg_dialog_new(page, "Roll back to v2?",
                                     "This removes 3 replica sets.");
vqg_dialog_action(&d, "Keep v3",  VQG_ACTION_OUTLINE, VQG_TONE_NEUTRAL);
vqg_dialog_action(&d, "Roll back", VQG_ACTION_SOLID, VQG_TONE_NEGATIVE);
```

The panel fills its parent's width and sits at `VQG_DEPTH_FLOATING`. It has no
scrim and no built-in close; remove `d.root` with `vqg_node_drop`.

### Screen chrome: status strip, top bar, bottom bar

Three separate kits, because a screen routinely wants some and not others — a
kiosk drops the status strip, a modal drops the bottom bar:

```c
vqg_node_column(page, 0);
vqg_kit_status(page, "9:41", "100%", 0);   /* 0 = no notch inset */
vqg_kit_topbar(page, "Instances", "<");

vqg_node_t * body = vqg_node_new(page);
vqg_node_grow(body, true);       /* takes whatever height is left */
vqg_node_width(body, VQG_PCT(100));

vqg_bottomtab_kit_t bt = vqg_kit_bottomtab(page, 3);
vqg_kit_tab_add(&bt, 0, "o", "Fleet", on_tab, state);
vqg_kit_tab_add(&bt, 1, "=", "Logs",  on_tab, state);
vqg_kit_tab_add(&bt, 2, "@", "Me",    on_tab, state);
vqg_kit_bottomtab_select(&bt, 0);          /* exactly one is active */
```

Each bar takes its height from the skin (`VQG_BAR_STATUS`, `VQG_BAR_TOP`,
`VQG_BAR_BOTTOM`) and pads to `VQG_MARGIN`, so the three line up with the
content and with each other. The bottom bar paints a hairline on its top edge
and a top bar on its bottom edge — that is what makes the frame read as a
frame. Glyphs get a hit margin rather than a drawn box, so a 20 px back arrow
is still a 48 px target.

For a notched device the status strip is taller, and the extra height is the
host's number, not a guess:

```c
vqg_kit_status(page, "9:41", "100%", insets.top);   /* e.g. 28 - 24 */
```

## 7. Skins

```c
vqg_skin_wear("terminal");         /* by name */
vqg_skin_wear_skin(my_skin);       /* by pointer; enrol first */
vqg_skin_cycle(1);                 /* next preset */
```

Eight presets: `aurora`, `ember`, `graphite`, `paper`, `terminal`, `glass`,
`material`, `material-night`.

### Glass

`glass` is the only preset that is a *material* rather than a palette. Its
`shape.glass` is nonzero, so every raised and floating surface — cards, the
app bar, dialogs, sheets — is painted as a pane: a blurred sample of whatever
is behind it, a light tint, and a specular band along the top rim. Flat
surfaces stay solid, which is what makes the raised ones read as glass by
contrast rather than by colour.

Glass needs something to refract. Supply a backdrop, or the panes blur black:

```c
static bool backdrop(void * user, vqe_canvas_t * c)
{
    /* Paint the wallpaper / photo / previous frame here. */
    return true;
}

vqe_display_set_backdrop(display, backdrop, my_state);
```

A glass skin also leaves the sheet canvas open (`bg_opa = 0`), so the host's
backdrop shows through the page instead of being covered by one flat colour.

Any skin can borrow the look — it is a trait, not a name:

```c
mine = *vqg_skin_preset_aurora();
mine.shape.glass = 14;      /* px of blur; 0 keeps the skin opaque */
mine.shape.glass_opa = 178; /* how hard the blur overrides the fill */
```

### Material 3

`material` and `material-night` are the same scheme in two polarities, built
from Material 3's tonal palettes. Two things make them read as M3:

Raising a surface moves it *away* from the page in lightness. In the light
scheme the page is the lowest container and cards are lighter; in the dark
scheme the page is near-black and cards are lighter too. If you edit the
palette, keep that step at least 12 luma or the depth reads flat.

Actions are pills while fields are nearly square. That split cannot be
expressed with a single radius, so the skin carries one trait for it:

```c
mine = *vqg_skin_preset_material();
mine.shape.pill_actions = true;  /* solid actions take RADIUS_PILL */
```

With `pill_actions` off, an action takes `RADIUS_MD` like every other control —
which is right for the six palette skins and wrong for M3. The trait also
governs the field: with it set a field is `RADIUS_SM` (4 dp), because a 4 dp
field next to a pill button *is* the M3 signature; with it clear the field
keeps `RADIUS_MD`. Both halves read the same flag on purpose — a small field
only means something beside a pill, and applying it unconditionally would
reshape fields in every skin. `docs/MATERIAL3.md` covers the token mapping,
the reasoning behind each tier, and where the presets deliberately depart from
the specification.

### Custom skin

Copy a preset, change fields, enrol it. Fonts are loaded by the preset; if you
copy one, the font pointers stay valid.

```c
static vqg_skin_t mine;
mine = *vqg_skin_preset_aurora();
mine.name = "mine";
mine.palette[VQG_ROLE_ACCENT] = VQG_COLOR(0x3366CC);
vqg_skin_enroll(&mine);
vqg_skin_wear("mine");
```

The pointer must stay valid for the program's lifetime. Registering the same
name again replaces the entry.

## 8. Hooks

```c
static void on_tap(vqg_node_t * n, void * user) { ... }
static void on_toggle(vqg_node_t * n, bool checked, void * user) { ... }
static void on_repaint(vqg_node_t * n, void * user) { ... }

vqg_node_on_tap(node, on_tap, state);
vqg_node_on_toggle(switch_node, on_toggle, state);
vqg_node_on_repaint(arc, on_repaint, arc_state);
```

`on_repaint` runs during a skin change, after the recorded look is replayed. Use
it for widgets that paint themselves (arc, chart).

## 9. Test your screen

- Add the screen to `tools/widgets.c` and assert styles and geometry.
- Add it to `tools/shot.c` to get a PNG for every skin.
- Run `./build.sh check` and `./build.sh gallery`.

## 10. Common mistakes

| Symptom | Cause | Fix |
|---------|-------|-----|
| A label is one long clipped line | labels do not wrap by default | `vqg_node_fill_width` |
| A label overflows a row | it kept its content width | `vqg_node_grow(label, true)` |
| A percent size becomes 0 | parent is content-sized | give the parent a definite size |
| Chip text vanishes | ink and fill were set to the same role | use a tone pair |
| Skin change resets state | rebuilding instead of repainting | `vqg_skin_wear`, not a new sheet |
| Input does nothing | the display has no root or the node is not clickable | `vqe_display_set_root`, `vqg_node_clickable` |

## 11. Rules for application code

- Name roles and tones, never colours or font sizes.
- Use the highest layer that fits: component, then kit, then paint, then node.
- Keep the display, timers and input feeding in the host. VQG owns the tree.
