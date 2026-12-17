# VQGraphies API reference

All public symbols start with `vqg_` or `VQG_`. Include `vqg/vqg.h` for
everything.

## Handles and enums

`vqg/vqg_types.h`

```c
typedef vqe_node_t  vqg_node_t;
typedef vqe_node_t  vqg_sheet_t;
typedef vqe_color_t vqg_color_t;
```

`VQG_COLOR(0xRRGGBB)` builds a colour value.

- `vqg_role_t`: `CANVAS`, `SURFACE`, `SURFACE_HI`, `SURFACE_LO`, `INK`,
  `INK_SOFT`, `INK_FAINT`, `ACCENT`, `ACCENT_HI`, `ON_ACCENT`, `HAIRLINE`,
  `POSITIVE`, `CAUTION`, `NEGATIVE`, `INFO`, `COUNT`.
- `vqg_tone_t`: `NEUTRAL`, `ACCENT`, `POSITIVE`, `CAUTION`, `NEGATIVE`, `INFO`,
  `COUNT`.
- `vqg_type_t`: `DISPLAY`, `TITLE`, `SUBTITLE`, `BODY`, `LABEL`, `CAPTION`,
  `COUNT`.
- `vqg_metric_t`: `GAP_XS/SM/MD/LG/XL`, `RADIUS_SM/MD/LG/PILL`,
  `STROKE_HAIR/THICK`, `ELEV_SM/MD/LG`, then the **frame** roles
  `MARGIN`, `PAD_CARD`, `PAD_ACTION`, `TOUCH`, `BAR_STATUS`, `BAR_TOP`,
  `BAR_BOTTOM`, `COUNT`.
- `vqg_depth_t`: `SUNKEN`, `FLAT`, `RAISED`, `FLOATING`.
- `vqg_action_t`: `SOLID`, `OUTLINE`, `GHOST`, `COUNT`.
- `vqg_flow_t`: `ROW`, `COLUMN`.
- `vqg_align_t`: `START`, `CENTER`, `END`, `STRETCH`, `BETWEEN`.

## Session

`vqg/vqg.h`

```c
const char * vqg_version(void);
uint32_t     vqg_pump(void);     /* suggested delay; no timers of its own */
void         vqg_redraw(void);   /* no-op; the host calls vqe_display_refresh */
```

## Sheets and nodes

`vqg/vqg_node.h`

```c
vqg_sheet_t * vqg_begin(void);
vqg_sheet_t * vqg_sheet_new(void);
void          vqg_sheet_present(vqg_sheet_t * sheet);
vqg_sheet_t * vqg_sheet_current(void);
void          vqg_sheet_dismiss(vqg_sheet_t * sheet);

vqg_node_t * vqg_node_new(vqg_node_t * parent);
vqg_node_t * vqg_node_surface(vqg_node_t * parent, vqg_depth_t depth);
vqg_node_t * vqg_node_text(vqg_node_t * parent, const char * text, vqg_type_t role);
vqg_node_t * vqg_node_action(vqg_node_t * parent, const char * label,
                             vqg_action_t variant, vqg_tone_t tone);
vqg_node_t * vqg_node_chip(vqg_node_t * parent, const char * label, vqg_tone_t tone);
vqg_node_t * vqg_node_rule(vqg_node_t * parent);
void         vqg_node_drop(vqg_node_t * node);

void vqg_node_say(vqg_node_t * node, const char * text);
void vqg_node_say_fmt(vqg_node_t * node, const char * fmt, ...);
void vqg_node_fill_width(vqg_node_t * node);
void vqg_node_wrap(vqg_node_t * node, bool wrap);

void vqg_node_size(vqg_node_t * node, int32_t w, int32_t h);
void vqg_node_width(vqg_node_t * node, int32_t w);
void vqg_node_height(vqg_node_t * node, int32_t h);

void vqg_node_nip(vqg_node_t * node, int32_t all);
void vqg_node_nip_hor(vqg_node_t * node, int32_t hor);
void vqg_node_nip_ver(vqg_node_t * node, int32_t ver);
void vqg_node_pad(vqg_node_t * node, int32_t all);
void vqg_node_pad_hor(vqg_node_t * node, int32_t hor);
void vqg_node_round(vqg_node_t * node, vqg_metric_t radius);
void vqg_node_scrolls(vqg_node_t * node, bool vertical);
void vqg_node_elastic(vqg_node_t * node, int32_t give, int32_t resist);
void vqg_node_clips(vqg_node_t * node, bool clip);
void vqg_node_grow(vqg_node_t * node, bool grow);
void vqg_node_hitbox(vqg_node_t * node, int32_t px);   /* tap area margin */

void vqg_node_flow(vqg_node_t * node, vqg_flow_t flow,
                   vqg_align_t main, vqg_align_t cross, int32_t gap);
void vqg_node_row(vqg_node_t * node, int32_t gap);
void vqg_node_column(vqg_node_t * node, int32_t gap);

void vqg_node_trail(vqg_node_t * node, vqg_align_t trailing,
                    vqg_align_t vertical, int32_t dx, int32_t dy);
void vqg_node_center(vqg_node_t * node);
```

Macros: `VQG_FIT_CONTENT`, `VQG_PCT(x)`.

Hooks:

```c
typedef void (*vqg_tap_cb_t)(vqg_node_t * node, void * user);
typedef void (*vqg_toggle_cb_t)(vqg_node_t * node, bool checked, void * user);
typedef void (*vqg_repaint_cb_t)(vqg_node_t * node, void * user);

void vqg_node_on_tap(vqg_node_t * n, vqg_tap_cb_t cb, void * user);
void vqg_node_on_toggle(vqg_node_t * n, vqg_toggle_cb_t cb, void * user);
void vqg_node_on_repaint(vqg_node_t * n, vqg_repaint_cb_t cb, void * user);

void vqg_node_clickable(vqg_node_t * n, bool on);
void vqg_node_checkable(vqg_node_t * n, bool on);
bool vqg_node_checked(vqg_node_t * n);
```

## Paint

`vqg/vqg_paint.h`

```c
/* surfaces */
void vqg_paint_surface(vqg_node_t * node, vqg_depth_t depth);
void vqg_paint_canvas(vqg_node_t * node);
void vqg_paint_fill(vqg_node_t * node, vqg_role_t role);
void vqg_paint_wash(vqg_node_t * node, vqg_tone_t tone);

/* ink */
void vqg_paint_text(vqg_node_t * node, vqg_type_t role);
void vqg_paint_text_as(vqg_node_t * node, vqg_type_t role, vqg_role_t ink);
void vqg_paint_text_on(vqg_node_t * node, vqg_type_t role, vqg_tone_t tone);

/* strokes */
void vqg_paint_divider_top(vqg_node_t * node);
void vqg_paint_divider_bottom(vqg_node_t * node);
void vqg_paint_border_none(vqg_node_t * node);

/* actions, chips, meters */
void vqg_paint_action(vqg_node_t * node, vqg_action_t variant, vqg_tone_t tone);
void vqg_paint_chip(vqg_node_t * node, vqg_tone_t tone);
void vqg_paint_meter(vqg_node_t * node, vqg_tone_t tone);

/* focus and selection */
void vqg_paint_focus_ring(vqg_node_t * node, bool on);
void vqg_paint_mark(vqg_node_t * node, bool selected);

/* composite widgets */
void vqg_paint_slider(vqg_node_t * node, vqg_tone_t tone);
void vqg_paint_switch(vqg_node_t * node, vqg_tone_t tone);
void vqg_paint_checkbox(vqg_node_t * node, vqg_tone_t tone);
void vqg_paint_field(vqg_node_t * node);
void vqg_paint_input_row(vqg_node_t * node);
void vqg_paint_field_ink(vqg_node_t * node);
void vqg_paint_picker(vqg_node_t * node);
```

Painters record intent, so a later skin change replays them. They preserve
geometry.

## Skins

`vqg/vqg_skin.h`

```c
typedef struct {
    vqe_font_t * face[VQG_TYPE_COUNT];
    int32_t      letter_space[VQG_TYPE_COUNT];
    int32_t      line_space[VQG_TYPE_COUNT];
} vqg_type_ramp_t;

typedef struct { int32_t v[VQG_METRIC_COUNT]; } vqg_metric_ramp_t;

typedef struct {
    bool     squared;
    bool     flat;
    bool     uppercase_labels;
    int16_t  glass;        /* backdrop blur radius; 0 = opaque skin */
    uint8_t  glass_opa;    /* 0..255, how hard the blur overrides the fill */
    bool     pill_actions; /* actions use RADIUS_PILL, fields RADIUS_SM */
} vqg_shape_traits_t;

typedef struct {
    const char * name;
    const char * summary;
    bool light;
    vqg_color_t palette[VQG_ROLE_COUNT];
    vqg_type_ramp_t type;
    vqg_metric_ramp_t metrics;
    vqg_shape_traits_t shape;
} vqg_skin_t;

const vqg_skin_t * vqg_skin_preset_aurora(void);
const vqg_skin_t * vqg_skin_preset_ember(void);
const vqg_skin_t * vqg_skin_preset_graphite(void);
const vqg_skin_t * vqg_skin_preset_paper(void);
const vqg_skin_t * vqg_skin_preset_terminal(void);
const vqg_skin_t * vqg_skin_preset_glass(void);
const vqg_skin_t * vqg_skin_preset_material(void);
const vqg_skin_t * vqg_skin_preset_material_night(void);
uint32_t           vqg_skin_preset_count(void);
const vqg_skin_t * vqg_skin_preset_at(uint32_t index);

int32_t            vqg_skin_enroll(const vqg_skin_t * skin);
const vqg_skin_t * vqg_skin_find(const char * name);
const vqg_skin_t * vqg_skin_current(void);
bool               vqg_skin_wear(const char * name);
bool               vqg_skin_wear_skin(const vqg_skin_t * skin);
const vqg_skin_t * vqg_skin_cycle(int32_t delta);

vqg_color_t vqg_color_of(vqg_role_t role);
void        vqg_tone_pair(vqg_tone_t tone, vqg_color_t * fill, vqg_color_t * ink);
int32_t     vqg_metric(vqg_metric_t m);
vqe_font_t * vqg_face(vqg_type_t role);
bool        vqg_is_dark(void);

#define vqg_gap(m)    vqg_metric((m))
#define vqg_radius(m) vqg_metric((m))
```

## Kits

`vqg/vqg_kit.h`

```c
/* Chrome: three bars, each independently created and dropped. Heights come
 * from BAR_STATUS / BAR_TOP / BAR_BOTTOM, side padding from MARGIN. */
vqg_status_kit_t    vqg_kit_status(vqg_node_t * parent, const char * clock,
                                   const char * status, int32_t inset);
void                vqg_kit_status_say(vqg_status_kit_t * kit, const char * clock,
                                       const char * status);

vqg_topbar_kit_t    vqg_kit_topbar(vqg_node_t * parent, const char * title,
                                   const char * back_glyph);
void                vqg_kit_topbar_say(vqg_topbar_kit_t * kit, const char * title);
vqg_node_t *        vqg_kit_topbar_action(vqg_topbar_kit_t * kit,
                                          const char * glyph,
                                          vqg_tap_cb_t cb, void * user);

vqg_bottomtab_kit_t vqg_kit_bottomtab(vqg_node_t * parent, uint32_t count);
vqg_tab_kit_t       vqg_kit_tab_add(vqg_bottomtab_kit_t * kit, uint32_t index,
                                    const char * glyph, const char * label,
                                    vqg_tap_cb_t cb, void * user);
void                vqg_kit_bottomtab_select(vqg_bottomtab_kit_t * kit,
                                             uint32_t index);

vqg_header_kit_t vqg_kit_header(vqg_node_t * parent, const char * eyebrow,
                                const char * title, const char * chip_text,
                                vqg_tone_t chip_tone);

vqg_node_t * vqg_kit_panel(vqg_node_t * parent, const char * title);
vqg_row_kit_t vqg_kit_row(vqg_node_t * panel, const char * title,
                          const char * detail, const char * tail_text,
                          vqg_tone_t tail_tone);

vqg_stat_kit_t vqg_kit_stat(vqg_node_t * parent, const char * caption,
                            const char * value, const char * delta_text,
                            vqg_tone_t delta_tone);
void vqg_kit_stat_update(vqg_stat_kit_t * kit, const char * value,
                         const char * delta_text, vqg_tone_t delta_tone);

vqg_node_t * vqg_kit_grid(vqg_node_t * parent, uint32_t columns, int32_t gap);
vqg_node_t * vqg_kit_grid_cell(vqg_node_t * grid);

vqg_gauge_kit_t vqg_kit_gauge(vqg_node_t * parent, int32_t size,
                              const char * caption);
void vqg_kit_gauge_set(vqg_gauge_kit_t * kit, int32_t pct,
                       const char * reading);

vqg_trend_kit_t vqg_kit_trend(vqg_node_t * parent, uint32_t points,
                              int32_t min, int32_t max, vqg_tone_t tone);
void vqg_kit_trend_push(vqg_trend_kit_t * kit, int32_t value);
void vqg_kit_trend_fill(vqg_trend_kit_t * kit, const int32_t * values,
                        uint32_t count);

vqg_node_t * vqg_kit_segments(vqg_node_t * parent, uint32_t count, int32_t gap);
vqg_node_t * vqg_kit_segment(vqg_node_t * segments, const char * label,
                             bool active);
```

Kit structs expose their parts:

- `vqg_header_kit_t`: `root`, `eyebrow`, `title`, `chip`.
- `vqg_row_kit_t`: `root`, `lead`, `title`, `detail`, `tail`.
- `vqg_stat_kit_t`: `root`, `caption`, `value`, `delta`.
- `vqg_gauge_kit_t`: `root`, `arc`, `reading`, `caption`.
- `vqg_trend_kit_t`: `root` (the chart), `chart`, `series` (reserved).

## Components

`vqg/vqg_view.h`

### Card

```c
typedef struct {
    vqg_node_t * root, * header, * title, * trail, * body, * footer;
} vqg_card_view_t;

vqg_card_view_t vqg_card_new(vqg_node_t * parent, const char * title,
                             const char * chip, vqg_tone_t tone);
void vqg_card_set_title(vqg_card_view_t * card, const char * title);
void vqg_card_set_chip(vqg_card_view_t * card, const char * text,
                       vqg_tone_t tone);
vqg_node_t * vqg_card_footer(vqg_card_view_t * card);
```

### List and row

```c
typedef struct {
    vqg_node_t * root, * body;
    uint32_t count;
    vqg_node_t * empty;
} vqg_list_view_t;

typedef struct {
    vqg_node_t * root, * lead, * title, * detail, * tail;
} vqg_row_view_t;

vqg_list_view_t vqg_list_new(vqg_node_t * parent, const char * title,
                             const char * empty_text);
vqg_row_view_t  vqg_list_add(vqg_list_view_t * list, const char * lead_text,
                             const char * title, const char * detail,
                             const char * tail_text, vqg_tone_t tail_tone);
void vqg_row_set_tail(vqg_row_view_t * row, const char * text, vqg_tone_t tone);
void vqg_row_mark(vqg_row_view_t * row, bool selected);
void vqg_list_clear(vqg_list_view_t * list);
```

### File list and file row

A file row is a separate component from a list row: it leads with a tinted
40 px *tile* instead of a label, the name is the first line and a size/date
pair the second, and the row height is derived from the tile
(`tile + 2 × GAP_MD`, which is 72 dp on `material`). The rule is drawn
*between* rows — appending a row moves the separator onto the previous one, so
a list never ends with a hairline on the card's rounded edge.

```c
typedef struct {
    vqg_node_t * root, * tile, * glyph, * stack, * title, * meta, * tail;
} vqg_file_view_t;

typedef struct {
    vqg_node_t *      root, * body;
    uint32_t          count;
    vqg_file_view_t   last;   /* handles of the newest row */
} vqg_filelist_view_t;

vqg_filelist_view_t vqg_filelist_new(vqg_node_t * parent);
vqg_file_view_t vqg_filelist_add(vqg_filelist_view_t * list,
                                 const char * glyph, const char * name,
                                 const char * meta, const char * tail,
                                 vqg_tone_t tone);
void vqg_file_set(vqg_file_view_t * file, const char * name,
                  const char * meta, const char * tail);
void vqg_filelist_clear(vqg_filelist_view_t * list);
```

`tone` tints the tile and the mark, so it should encode the *file type*
(pdf / image / folder / video / document), not a status.

### Button

```c
typedef struct { vqg_node_t * root, * icon, * label; } vqg_button_view_t;

vqg_button_view_t vqg_button_new(vqg_node_t * parent, const char * glyph,
                                 const char * label, vqg_action_t variant,
                                 vqg_tone_t tone);
void vqg_button_set_label(vqg_button_view_t * button, const char * label);
void vqg_button_set_style(vqg_button_view_t * button, vqg_action_t variant,
                          vqg_tone_t tone);
void vqg_button_set_enabled(vqg_button_view_t * button, bool enabled);
void vqg_button_on_tap(vqg_button_view_t * button, vqg_tap_cb_t cb, void * user);
```

### Text box

```c
typedef struct {
    vqg_node_t * root, * caption, * glyph, * field, * hint;
} vqg_textbox_view_t;

vqg_textbox_view_t vqg_textbox_new(vqg_node_t * parent, const char * caption,
                                   const char * placeholder, const char * glyph,
                                   const char * hint, bool multiline);
const char * vqg_textbox_text(const vqg_textbox_view_t * box);
void vqg_textbox_set_text(vqg_textbox_view_t * box, const char * text);
void vqg_textbox_mask(vqg_textbox_view_t * box, bool masked);
void vqg_textbox_set_invalid(vqg_textbox_view_t * box, bool invalid);
void vqg_textbox_on_change(vqg_textbox_view_t * box, vqg_tap_cb_t cb,
                           void * user);
```

### Picker

```c
typedef struct { vqg_node_t * root, * caption, * field; } vqg_picker_view_t;

vqg_picker_view_t vqg_picker_new(vqg_node_t * parent, const char * caption,
                                 const char * options);
uint32_t vqg_picker_index(const vqg_picker_view_t * picker);
/* A tap opens a popup list in the display root; a row selects. */
void     vqg_picker_choose(vqg_picker_view_t * picker, uint32_t index);
void     vqg_picker_text(const vqg_picker_view_t * picker, char * buf,
                         uint32_t size);
void     vqg_picker_set_options(vqg_picker_view_t * picker,
                                const char * options);
```

### Toggle and check

```c
typedef struct {
    vqg_node_t * root, * title, * detail, * sw;
} vqg_toggle_view_t;

vqg_toggle_view_t vqg_toggle_new(vqg_node_t * parent, const char * title,
                                 const char * detail, bool on);
bool vqg_toggle_is_on(const vqg_toggle_view_t * toggle);
void vqg_toggle_set(vqg_toggle_view_t * toggle, bool on);
void vqg_toggle_on_change(vqg_toggle_view_t * toggle, vqg_toggle_cb_t cb,
                          void * user);

typedef struct { vqg_node_t * root; } vqg_check_view_t;

vqg_check_view_t vqg_check_new(vqg_node_t * parent, const char * label, bool on);
bool vqg_check_is_on(const vqg_check_view_t * check);
void vqg_check_set(vqg_check_view_t * check, bool on);
void vqg_check_set_label(vqg_check_view_t * check, const char * label);
const char * vqg_check_label(const vqg_check_view_t * check);
void vqg_check_on_change(vqg_check_view_t * check, vqg_toggle_cb_t cb,
                         void * user);
```

### Slider and meter

```c
typedef struct {
    vqg_node_t * root, * caption, * readout, * slider;
} vqg_slide_view_t;

vqg_slide_view_t vqg_slide_new(vqg_node_t * parent, const char * caption,
                               int32_t min, int32_t max, int32_t value);
int32_t vqg_slide_value(const vqg_slide_view_t * slide);
void    vqg_slide_set(vqg_slide_view_t * slide, int32_t value);
void    vqg_slide_on_change(vqg_slide_view_t * slide, vqg_tap_cb_t cb,
                            void * user);

typedef struct {
    vqg_node_t * root, * caption, * readout, * bar;
} vqg_meter_view_t;

vqg_meter_view_t vqg_meter_new(vqg_node_t * parent, const char * caption,
                               int32_t min, int32_t max, int32_t value,
                               vqg_tone_t tone);
int32_t vqg_meter_value(const vqg_meter_view_t * meter);
void    vqg_meter_set(vqg_meter_view_t * meter, int32_t value,
                      const char * reading);
```

### Dialog

```c
typedef struct {
    vqg_node_t * root, * title, * body, * actions;
} vqg_dialog_view_t;

vqg_dialog_view_t vqg_dialog_new(vqg_node_t * parent, const char * title,
                                 const char * message);
vqg_node_t * vqg_dialog_action(vqg_dialog_view_t * dialog, const char * label,
                               vqg_action_t variant, vqg_tone_t tone);
```

### Badge, avatar, divider, spacer

```c
vqg_node_t * vqg_badge_new(vqg_node_t * parent, const char * text,
                           vqg_tone_t tone);

typedef struct { vqg_node_t * root, * initials; } vqg_avatar_view_t;

vqg_avatar_view_t vqg_avatar_new(vqg_node_t * parent, const char * initials,
                                 int32_t size, vqg_tone_t tone);

vqg_node_t * vqg_divider_new(vqg_node_t * parent);
vqg_node_t * vqg_spacer_new(vqg_node_t * parent, vqg_metric_t gap);
```
