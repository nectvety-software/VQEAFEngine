/**
 * @file amber.h
 * @brief AMBER component library: an amber-on-charcoal / amber-on-cream set.
 *
 * AMBER is a second component layer beside QEAF, on the same VQE engine. It
 * carries the design language of the two reference sheets: instrument-style
 * ring gauges, ticked dials, rounded bar columns, gradient sliders with a
 * glowing knob, amber squircle toggles, outlined and glowing pills, icon tiles
 * and vector glyphs. Two themes ship with it:
 *
 *   dark   charcoal canvas, two-tone cards, amber #f8b848 glow
 *   light  cream paper canvas, ink #483828, amber #f8b848 accent
 *
 * Order of use:
 *   1. amber_theme_use(&theme)        pick a theme (default: dark)
 *   2. create components on a page    amber_ring(page, 160, 18, 72)
 *   3. vqe_display_refresh(display)   layout + draw
 *
 * Geometry that the VQE built-in widgets cannot express (arbitrary arcs,
 * dotted rings, rounded bar columns, area fills, glowing knobs) is drawn with
 * anti-aliased vector paths (vqe_path) and stacked nodes; nothing here is a
 * bitmap.
 *
 * Components:
 *   card      gradient surface block
 *   ring      thick circular gauge with rounded caps
 *   rings     multi-ring: dotted outer ring + track + inner arc
 *   dial      semicircular gauge with dotted ticks
 *   bars      rounded bar columns, lit amber and dim track
 *   trend     thick trend line with optional gradient area fill
 *   slider    pill slider: gradient fill, glowing knob, drag input
 *   meter     read-only pill track, amber fill and round marker
 *   toggle    amber squircle switch, clickable
 *   pill      pill button: outline, fill or glow
 *   blob      round amber icon blob with a trailing outlined track
 *   tile      icon tile: solid, outline, rim, round, round-outline
 *   row       list row: amber lead pill, title, detail, trailing value
 *   icon      vector glyphs (dot, record, play, pause, heart, bubble, ...)
 */

#ifndef AMBER_H
#define AMBER_H

#include "vqe.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * THEME
 *===========================================================================*/

typedef struct {
    bool        dark;

    vqe_color_t canvas;      /**< page background                          */
    vqe_color_t surface;     /**< card bottom / resting surface            */
    vqe_color_t surface_hi;  /**< card top highlight                       */
    vqe_color_t surface_lo;  /**< sunken well (slider tracks)              */
    vqe_color_t text;        /**< primary ink                              */
    vqe_color_t muted;       /**< secondary ink                            */
    vqe_color_t faint;       /**< ticks, dotted rings                      */
    vqe_color_t border;      /**< card edge, outline strokes               */

    vqe_color_t track;       /**< dim bars, pill outline, empty track      */
    vqe_color_t accent;      /**< #f8b848 amber                            */
    vqe_color_t accent_hi;   /**< gradient top, knob, glow core            */
    vqe_color_t accent_lo;   /**< gradient bottom, deep amber              */
    vqe_color_t on_accent;   /**< ink on an amber fill                     */
    vqe_color_t accent_ink;  /**< amber text on a surface, legible         */
    vqe_color_t stroke;      /**< amber outline legible on the canvas      */

    vqe_color_t positive;
    vqe_color_t caution;
    vqe_color_t negative;

    int16_t     radius;      /**< card corner radius, e.g. 28              */
    int16_t     tile_radius; /**< icon tile corner radius, e.g. 18         */
    uint8_t     glow_opa;    /**< halo strength behind glowing parts       */
} amber_theme_t;

amber_theme_t        amber_theme_dark(void);
amber_theme_t        amber_theme_light(void);
void                 amber_theme_use(const amber_theme_t * theme);
const amber_theme_t *amber_theme(void);

/** Shared font at @p px. Cached, same face as the rest of the library. */
vqe_font_t *amber_font(int px);
/** Folder that holds Montserrat-Medium.ttf. Default: engine/fonts. */
void amber_font_dir(const char * dir);

/*============================================================================
 * SHARED TYPES
 *===========================================================================*/

typedef void (*amber_tap_cb_t)(void * user);
typedef void (*amber_value_cb_t)(int32_t value, void * user);

/*----------------------------------------------------------------------------
 * ICONS (used by blob and tile, declared here so they can name a glyph)
 *--------------------------------------------------------------------------*/

typedef enum {
    AMBER_ICON_NONE = 0,
    AMBER_ICON_DOT,
    AMBER_ICON_RECORD,
    AMBER_ICON_PLAY,
    AMBER_ICON_PAUSE,
    AMBER_ICON_HEART,
    AMBER_ICON_BUBBLE,
    AMBER_ICON_POINTER,
    AMBER_ICON_CHECK,
    AMBER_ICON_PLUS,
    AMBER_ICON_COUNT
} amber_icon_t;

/*============================================================================
 * 1. CARD
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *body;        /**< same as root: children flow in a column   */
} amber_card_t;

/** A gradient surface block. Children flow top to bottom with a 12 px gap. */
amber_card_t amber_card(vqe_node_t * parent, int32_t w, int32_t h);

/*============================================================================
 * 2. RING
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *track;       /**< full ring, dim                            */
    vqe_node_t *arc;         /**< value sweep, amber gradient               */
    vqe_node_t *cap0;        /**< start cap                                 */
    vqe_node_t *cap1;        /**< end cap                                   */
    int32_t     size;
    int32_t     thickness;
    int32_t     start;       /**< degrees, 0 = 12 o'clock, clockwise        */
    int32_t     sweep;       /**< degrees of travel, 360 = closed ring      */
    int32_t     value;       /**< 0..100                                    */
} amber_ring_t;

/** Ring gauge of outer diameter @p size and stroke @p thickness. */
amber_ring_t amber_ring(vqe_node_t * parent, int32_t size, int32_t thickness,
                        int32_t value);
void    amber_ring_set(amber_ring_t * r, int32_t value);
void    amber_ring_set_angles(amber_ring_t * r, int32_t start, int32_t sweep);
int32_t amber_ring_value(const amber_ring_t * r);

/*============================================================================
 * 3. RINGS — multi-ring
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *dots;        /**< dotted outer ring                         */
    vqe_node_t *track;
    vqe_node_t *arc;
    vqe_node_t *cap0;
    vqe_node_t *cap1;
    int32_t     size;
    int32_t     value;
} amber_rings_t;

amber_rings_t amber_rings(vqe_node_t * parent, int32_t size, int32_t value);
void          amber_rings_set(amber_rings_t * r, int32_t value);

/*============================================================================
 * 4. DIAL — semicircular gauge with ticks
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *ticks;       /**< dotted scale along the outside            */
    vqe_node_t *track;
    vqe_node_t *arc;
    vqe_node_t *cap0;
    vqe_node_t *cap1;
    int32_t     w, h;
    int32_t     value;
} amber_dial_t;

/** Half-circle gauge @p size wide; the root is @p size x (size/2 + 8). */
amber_dial_t amber_dial(vqe_node_t * parent, int32_t size, int32_t value);
void         amber_dial_set(amber_dial_t * d, int32_t value);

/*============================================================================
 * 5. BARS
 *===========================================================================*/

#define AMBER_BARS_MAX 16

typedef struct {
    vqe_node_t *root;
    vqe_node_t *lit;         /**< amber columns                             */
    vqe_node_t *dim;         /**< track columns                             */
    int32_t     w, h, n;
    int16_t     vals[AMBER_BARS_MAX];
} amber_bars_t;

/**
 * Rounded columns on a shared baseline.
 *
 * vals[i] is a signed percentage of @p h: positive draws an amber column,
 * negative draws a dim track column of the same magnitude. 0 draws nothing.
 * So {-36, -62, -86, 96, 100} is three rising dim steps and two lit columns.
 */
amber_bars_t amber_bars(vqe_node_t * parent, int32_t w, int32_t h,
                        const int16_t * vals, int32_t n);
void         amber_bars_set(amber_bars_t * b, const int16_t * vals, int32_t n);

/*============================================================================
 * 6. TREND
 *===========================================================================*/

#define AMBER_TREND_MAX 32

typedef struct {
    vqe_node_t *root;
    vqe_node_t *area;        /**< gradient fill under the line, if fill    */
    vqe_node_t *line;        /**< thick polyline                           */
    vqe_node_t *dot;         /**< marker on the last point                 */
    int32_t     w, h, n;
    bool        fill;
    int16_t     pts[AMBER_TREND_MAX];   /**< 0 = bottom, 100 = top        */
} amber_trend_t;

/** Trend line left to right. @p pts hold 0..100 heights, oldest first. */
amber_trend_t amber_trend(vqe_node_t * parent, int32_t w, int32_t h,
                          const int16_t * pts, int32_t n, bool fill);
void          amber_trend_set(amber_trend_t * t, const int16_t * pts,
                              int32_t n);

/*============================================================================
 * 7. SLIDER
 *===========================================================================*/

#define AMBER_SLIDER_H 48

typedef struct {
    vqe_node_t *root;
    vqe_node_t *hit;         /**< invisible drag surface (value 0..100)     */
    vqe_node_t *track;       /**< outlined pill track                       */
    vqe_node_t *fill;        /**< amber gradient fill                       */
    vqe_node_t *halo;        /**< glow ring around the knob                 */
    vqe_node_t *knob;        /**< bright round knob                         */
    int32_t     w;
    void       *core;        /**< internal state; do not touch              */
} amber_slider_t;

/** Pill slider @p w wide, value 0..100. Draggable through VQE pointer input. */
amber_slider_t amber_slider(vqe_node_t * parent, int32_t w, int32_t value);
void           amber_slider_set(amber_slider_t * s, int32_t value);
int32_t        amber_slider_value(const amber_slider_t * s);
void           amber_slider_set_width(amber_slider_t * s, int32_t w);
void           amber_slider_on_change(amber_slider_t * s, amber_value_cb_t cb,
                                      void * user);

/*============================================================================
 * 8. METER
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *track;
    vqe_node_t *fill;
    vqe_node_t *marker;      /**< round marker at the fill edge             */
    int32_t     w, h;
    int32_t     value;
} amber_meter_t;

/** Read-only pill track with an amber fill and a round marker. */
amber_meter_t amber_meter(vqe_node_t * parent, int32_t w, int32_t h,
                          int32_t value);
void          amber_meter_set(amber_meter_t * m, int32_t value);

/*============================================================================
 * 9. TOGGLE
 *===========================================================================*/

#define AMBER_TOGGLE_SIZE 56

typedef struct {
    vqe_node_t *root;
    vqe_node_t *halo;
    vqe_node_t *face;
    void       *core;
} amber_toggle_t;

/** Amber squircle tile that reads on when lit and sunk when off. */
amber_toggle_t amber_toggle(vqe_node_t * parent, bool on);
void           amber_toggle_set(amber_toggle_t * t, bool on);
bool           amber_toggle_is_on(const amber_toggle_t * t);
void           amber_toggle_on_change(amber_toggle_t * t, amber_value_cb_t cb,
                                      void * user);

/*============================================================================
 * 10. PILL
 *===========================================================================*/

typedef enum {
    AMBER_PILL_OUTLINE = 0,  /**< hollow amber outline                     */
    AMBER_PILL_FILL,         /**< solid amber fill                         */
    AMBER_PILL_GLOW          /**< bright gradient with a halo underneath   */
} amber_pill_variant_t;

typedef struct {
    vqe_node_t *root;
    vqe_node_t *halo;
    vqe_node_t *face;
    vqe_node_t *label;
    amber_pill_variant_t variant;
} amber_pill_t;

/** Pill button @p w x @p h. @p label may be NULL for a blank pill. */
amber_pill_t amber_pill(vqe_node_t * parent, const char * label,
                        amber_pill_variant_t variant, int32_t w, int32_t h);
void         amber_pill_set_label(amber_pill_t * p, const char * label);
void         amber_pill_on_tap(amber_pill_t * p, amber_tap_cb_t cb,
                               void * user);

/*============================================================================
 * 11. BLOB
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *halo;
    vqe_node_t *face;
    vqe_node_t *glyph;
    vqe_node_t *track;       /**< outlined pill track on the right          */
} amber_blob_t;

/** Round amber icon blob (40 px) with a trailing outlined track. */
amber_blob_t amber_blob(vqe_node_t * parent, int32_t w, amber_icon_t icon);

/*============================================================================
 * 12. TILE
 *===========================================================================*/

typedef enum {
    AMBER_TILE_SOLID = 0,    /**< amber squircle with a soft halo          */
    AMBER_TILE_OUTLINE,      /**< squircle outline, muted glyph            */
    AMBER_TILE_RIM,          /**< surface tile with an amber rim           */
    AMBER_TILE_ROUND,        /**< amber disc with a soft halo              */
    AMBER_TILE_ROUND_OUTLINE /**< disc outline, amber glyph                */
} amber_tile_variant_t;

typedef struct {
    vqe_node_t *root;
    vqe_node_t *halo;
    vqe_node_t *face;
    vqe_node_t *glyph;
    amber_tile_variant_t variant;
} amber_tile_t;

amber_tile_t amber_tile(vqe_node_t * parent, int32_t size, amber_icon_t icon,
                        amber_tile_variant_t variant);
void         amber_tile_on_tap(amber_tile_t * t, amber_tap_cb_t cb,
                               void * user);

/*============================================================================
 * 13. ROW
 *===========================================================================*/

typedef struct {
    vqe_node_t *root;
    vqe_node_t *lead;        /**< amber pill                                */
    vqe_node_t *title;
    vqe_node_t *detail;
    vqe_node_t *trail;       /**< value text, right aligned                 */
} amber_row_t;

/** List row @p w wide. @p detail and @p value may be NULL. */
amber_row_t amber_row(vqe_node_t * parent, int32_t w, const char * title,
                      const char * detail, const char * value);

/*============================================================================
 * 14. ICON
 *===========================================================================*/

/** Vector glyph, @p px square, filled with @p ink. Returns the path node. */
vqe_node_t *amber_icon(vqe_node_t * parent, amber_icon_t icon, int32_t px,
                       vqe_color_t ink);

#ifdef __cplusplus
}
#endif

#endif /* AMBER_H */
