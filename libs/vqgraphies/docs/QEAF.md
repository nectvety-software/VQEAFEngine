# LinuxViolet QEAF UI Component Library

QEAF is a reusable component layer on the VQE engine. One header gives 18
named components, a light and a dark theme, three sizes, five states, and
entry animation for overlays.

- Header: `include/qeaf/qeaf.h`
- Sources: `src/qeaf.c`, `src/qeaf_controls.c`, `src/qeaf_overlay.c`
- Showcase: `./build.sh qeaf` writes `out/qeaf-*.png`
- Checks: `./build.sh qeaf-check`

## Start

```c
#include "qeaf/qeaf.h"

qeaf_theme_t theme = qeaf_theme_dark();
qeaf_theme_use(&theme);

vqe_node_t * page = vqe_node_new(NULL);       /* or a VQG sheet */
vqe_display_set_root(display, page);

qeaf_navigation_bar_t nav = qeaf_navigation_bar(page, "Home", "<");
qeaf_card_t card = qeaf_card(page, "Status");
qeaf_label(card.body, "All systems normal", qeaf_font(15),
           qeaf_theme()->text);

vqe_layout(page, W, H);
vqe_display_refresh(display);
```

Components capture the current theme when you create them. Call
`qeaf_theme_use` before you build a page. To re-theme a page, build it again.

## Theme

```c
typedef struct {
    bool dark, flat;
    vqe_color_t canvas, surface, surface_hi, surface_lo;
    vqe_color_t text, muted, faint, border;
    vqe_color_t accent, on_accent;
    vqe_color_t positive, caution, negative, on_negative;
    int16_t radius, gap, border_w;
} qeaf_theme_t;

qeaf_theme_t qeaf_theme_light(void);
qeaf_theme_t qeaf_theme_dark(void);
void qeaf_theme_use(const qeaf_theme_t * theme);
const qeaf_theme_t * qeaf_theme(void);
vqe_font_t * qeaf_font(int px);
```

Edit a copy of a preset to brand the library. `flat` drops shadows.
`qeaf_font` gives the shared type face at any size.

## Sizes, width and height

Every component takes a `qeaf_size_t`:

| size | control height | body font | padding |
| --- | --- | --- | --- |
| `QEAF_SIZE_SM` | 34 px | 13 px | 10 px |
| `QEAF_SIZE_MD` | 44 px | 15 px | 14 px |
| `QEAF_SIZE_LG` | 52 px | 17 px | 18 px |

Every component starts with `qeaf_base_t`, so size is flexible after
construction:

```c
qeaf_set_width(&button.base, 220);   /* px */
qeaf_set_width(&card.base, 0);       /* fill the parent (100%) */
qeaf_set_height(&card.base, 180);    /* px; 0 = content height */
qeaf_set_grow(&card.base, true);     /* share a row or column */
```

`qeaf_set_grow` also clears a 100% width so two nodes can share a row.

## States

```c
qeaf_set_state(&button.base, QEAF_STATE_ACTIVE);
qeaf_state(&button.base);
```

| state | effect |
| --- | --- |
| `QEAF_STATE_NORMAL` | base style, tap target on |
| `QEAF_STATE_ACTIVE` | checked style with accent tint and border |
| `QEAF_STATE_FOCUSED` | engine focus ring |
| `QEAF_STATE_PRESSED` | pressed style, darker fill |
| `QEAF_STATE_DISABLED` | 55% opacity, tap target removed |

The engine also sets pressed while a finger is down, so buttons react without
extra code. `DISABLED` removes `VQE_FLAG_CLICKABLE`; return to `NORMAL`
restores it.

## Animation

Overlays fade in over 160 ms: dialog, bottom sheet, context menu, notification.
The scrim captures every tap so the page below stays inert. A context-menu
scrim tap closes the menu. `qeaf_notification_dismiss` removes the banner at
once.

```c
qeaf_animations(false);   /* turn entry motion off for tests or stills */
```

Motion is short and does not change layout. There is no spring, keyframe or
colour tween in the engine yet.

## Components

All constructors take `parent` first and return a struct by value. Keep the
struct if you need the child nodes or setters. Every root is a normal VQE node,
so layout, clipping and scrolling work as usual.

### 1. Button — `qeaf_button_t`

```c
qeaf_button_t b = qeaf_button(parent, "Save",
                              QEAF_VARIANT_PRIMARY, QEAF_SIZE_MD);
qeaf_button_on_tap(&b, on_save, ctx);
qeaf_button_set_label(&b, "Saved");
```

Variants: `PRIMARY`, `SECONDARY`, `GHOST`, `DANGER`. Pill shape. Use for one
clear action.

### 2. Icon button — `qeaf_icon_button_t`

```c
qeaf_icon_button_t b = qeaf_icon_button(row, "+",
                                        QEAF_VARIANT_SECONDARY,
                                        QEAF_SIZE_MD);
```

Square button for a glyph. VQE has no vector icon set, so pass a text glyph
and say what it means in docs or a tooltip.

### 3. Card — `qeaf_card_t`

```c
qeaf_card_t c = qeaf_card(page, "Deploy");
vqe_label(c.body, "Ready", qeaf_font(13), qeaf_theme()->muted);
```

Elevated block with title and a `body` column. Use for one subject on a page.

### 4. Panel — `qeaf_panel_t`

```c
qeaf_panel_t p = qeaf_panel(page, "TEAM");
qeaf_list_item(p.body, "AK", "Ada Kim", "Design", "Owner");
```

Flat grouping block with a hairline border. No shadow. Use to group rows
inside a page. Card and panel do not duplicate: card is elevated content,
panel is a flat group.

### 5. Dialog — `qeaf_dialog_t`

```c
qeaf_dialog_t d = qeaf_dialog(page, "Roll back?",
                              "Traffic returns to v2.");
qeaf_dialog_action(&d, "Keep", QEAF_VARIANT_SECONDARY, NULL, NULL);
qeaf_dialog_action(&d, "Roll back", QEAF_VARIANT_DANGER, do_rollback, app);
qeaf_dialog_close(&d);
```

Full-page scrim plus a centred card (84% width). Use for a blocking choice.
Parent must have a definite height, such as a page or sheet.

### 6. Bottom sheet — `qeaf_bottom_sheet_t`

```c
qeaf_bottom_sheet_t s = qeaf_bottom_sheet(page, "Choose region");
qeaf_list_item(s.body, "01", "eu-west-1", "Dublin", "12 ms");
qeaf_bottom_sheet_close(&s);
```

Scrim plus a sheet anchored to the bottom. Height is 55% of the parent and
the sheet scrolls when content is taller. Use for short tasks and pickers.

### 7. Navigation bar — `qeaf_navigation_bar_t`

```c
qeaf_navigation_bar_t n = qeaf_navigation_bar(page, "Files", "<");
qeaf_navigation_bar_on_back(&n, go_back, app);
qeaf_navigation_bar_action(&n, "?", open_help, app);
```

56 px header with back glyph, centred title and an action row.

### 8. Status bar — `qeaf_status_bar_t`

```c
qeaf_status_bar_t s = qeaf_status_bar(page, "9:41", "5G  100%");
qeaf_status_bar_set(&s, "10:02", "LTE");
```

26 px device strip. Left clock, right status text. No interaction.

### 9. Slider — `qeaf_slider_t`

```c
qeaf_slider_t s = qeaf_slider(body, "CPU share", 0, 100, 72);
qeaf_slider_on_change(&s, on_cpu, app);
qeaf_slider_set(&s, 40);          /* clamps to range */
```

Label, live readout and a track. The readout updates while the user drags.

### 10. Switch — `qeaf_switch_t`

```c
qeaf_switch_t s = qeaf_switch(body, "Auto scale", true);
qeaf_switch_on_change(&s, on_toggle, app);
bool on = qeaf_switch_is_on(&s);
```

Row with a label and an on/off switch. Use for an immediate setting.

### 11. Checkbox — `qeaf_checkbox_t`

```c
qeaf_checkbox_t c = qeaf_checkbox(body, "I agree", false);
qeaf_checkbox_on_change(&c, on_agree, app);
```

Check row. Use inside a form when the change is applied later. Do not use a
switch for the same job.

### 12. Progress bar — `qeaf_progress_t`

```c
qeaf_progress_t p = qeaf_progress(body, "Disk used", 0, 100, 64,
                                  QEAF_TONE_CAUTION);
qeaf_progress_set(&p, 80);
```

Label, percent readout and a filled bar. Read-only.

### 13. Notification — `qeaf_notification_t`

```c
qeaf_notification_t n = qeaf_notification(page, "Build passed",
    "All 18 components compiled.", QEAF_TONE_POSITIVE);
qeaf_notification_dismiss(&n);
```

Banner with tone glyph, title, detail and a close glyph. Fades in. The close
glyph removes the banner at once. `qeaf_notification_dismiss` does the same for
code that closes it; after either path the handle is stale, so do not use it
again.

### 14. Widget — `qeaf_widget_t`

```c
qeaf_widget_t w = qeaf_widget(row, "Requests", "48.2k", "+12% this week");
qeaf_set_grow(&w.base, true);
qeaf_widget_set(&w, "51.0k", "+6%");
```

Compact metric tile with a big value. Use a few per row for a dashboard. A
card is free-form; a widget has one fixed metric.

### 15. App icon — `qeaf_app_icon_t`

```c
qeaf_app_icon_t i = qeaf_app_icon(grid, "F", "Files",
                                  QEAF_TONE_ACCENT, QEAF_SIZE_MD);
qeaf_app_icon_on_tap(&i, open_files, app);
```

Rounded tile, glyph and label below. Tile is 46, 60 or 76 px by size.

### 16. Search bar — `qeaf_search_bar_t`

```c
qeaf_search_bar_t s = qeaf_search_bar(page, "Search files");
qeaf_search_on_submit(&s, run_search, app);
const char * q = qeaf_search_text(&s);
qeaf_search_clear(&s);
```

Pill field with glyph, clear glyph and a `Go` action. For a simple query box.
For a choice from a list, use a picker, not a search bar with fake results.

### 17. List item — `qeaf_list_item_t`

```c
qeaf_list_item_t i = qeaf_list_item(panel.body, "AK", "Ada Kim",
                                    "Design", "Owner");
qeaf_list_item_on_tap(&i, open_person, app);
```

Row with leading badge, title, detail, trailing text and chevron. Use inside a
card or panel. Not a replacement for a button.

### 18. Context menu — `qeaf_context_menu_t`

```c
qeaf_context_menu_t m = qeaf_context_menu(page, x, y);
qeaf_context_item(&m, "Open logs", QEAF_TONE_NEUTRAL, on_logs, app);
qeaf_context_item(&m, "Remove", QEAF_TONE_NEGATIVE, on_remove, app);
```

Scrim plus a 220 px menu at a point. An item tap closes the menu, then calls
your callback. Use for short actions on an object. For a blocking choice, use
a dialog.

## Reuse rules

- Keep the 18 roles separate. Do not add a second button, card or modal type.
- Build small components into bigger ones: list items in a panel, buttons in
  a dialog, app icons in a page.
- Get a theme from `qeaf_theme()` instead of hard-coded colours.
- Use sizes and `qeaf_set_width`/`qeaf_set_height` before layout.
- Put overlays on a page with a definite height.
- Keep callbacks short. QEAF runs them inside the input pass.

## Limits

- ASCII text and text glyphs only. No vector icon set, no emoji font.
- Overlays use absolute nodes and fade in; no slide, spring or gesture dismiss.
  A sheet closes through `qeaf_bottom_sheet_close`.
- Theme changes do not repaint existing components. Rebuild the page.
- The callback registry holds 128 entries; it is sized for a normal screen,
  not a long-lived stream of throwaway components.

## Vector paths

VQE now draws SVG-style vector paths, in the spirit of mirui's `path!`
(MIT). No mirui code is copied. Supported commands: `M/m`, `L/l`, `H/h`,
`V/v`, `C/c`, `Q/q` and `Z/z`.
Arcs are not supported.

```c
vqe_path_t * star = vqe_path_new();
vqe_path_parse(star, "M12 2 L15 9 L22 9 L16 14 L19 21 L12 17 L5 21 "
                     "L8 14 L2 9 L9 9 Z");

vqe_node_t * icon = vqe_path_node(row, star, 24, 24, theme.accent);
icon->style.w = icon->style.h = 40;
```

- The fill is `style.bg`; the node draws no box (`bg_opa` stays 0).
- Add `style.border_w` and `style.border` for a stroke.
- Set `style.gradient` and `style.bg2` for a vertical gradient fill.
- The path is borrowed. Free it after the page is gone.
- Fit uses the viewbox and keeps the aspect ratio, centred in the node.

API: `vqe_path_new/free/reset/parse`, `vqe_path_move_to/line_to/quad_to/
cubic_to/close`, `vqe_path_node`, `vqe_node_set_path`.

## Rust wrapper

The crate `rust/qeaf` is a safe wrapper over this C library. It compiles the
C sources with `gcc` (GNU target) in `build.rs`, owns the framebuffer, and
gives typed handles.

```sh
cd rust/qeaf
cargo run --example showcase     # writes out/qeaf-rust.ppm
```

```rust
use qeaf::{Engine, Size, Variant};

let mut app = Engine::new(760, 1000);
app.theme(false);
app.navigation_bar("Rust on VQE", "<");
app.label("Hello", 22, qeaf::TEXT);
app.button("Save", Variant::Primary, Size::Md);

let card = app.card("Card");
card.body().unwrap().label("Built from Rust", 13, qeaf::MUTED);

app.layout();
app.refresh();
app.save_ppm("page.ppm").unwrap();
```

- `Engine` owns display, page and framebuffer. `Component` borrows the engine;
drop it before the engine.
- All 18 constructors are bound. Size, state, width, height, grow, close and
the common setters are bound too.
- Rust now has a safe tap callback for a component root: `on_tap`. It stores
  the Rust closure and frees it when the component is dropped.
- Value changes, navigation back and search submit still use the C API.
- Font lookup order: `QEAF_FONT_DIR`, `./engine/fonts`, `../../engine/fonts`,
  then the crate path. `Engine::font_dir` overrides it.
- Tests: `cargo test` covers all 18 handles, states, setters, path pixels and
  text pixels with the font fallback.
- The crate needs `gcc`, `ar` and MSRV 1.85. Host target is GNU on Windows.

## Build and test

```sh
./build.sh qeaf          # showcase images in out/qeaf-*.png
./build.sh qeaf-check    # 76 behaviour checks
./build.sh rust          # build, run and convert the Rust example
./build.sh check         # also runs cargo test for the wrapper
./build.sh gallery       # always rebuilds the Rust scene
```
