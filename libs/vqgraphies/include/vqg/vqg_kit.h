/**
 * @file vqg_kit.h
 * @brief Composed kits: pre-assembled panels built out of nodes + paint.
 *
 * Kits are the "high level" of VQG. They return the pieces so callers can
 * still reach in and adjust, but they already look right for the active skin.
 */

#ifndef VQG_KIT_H
#define VQG_KIT_H

#include "vqg_types.h"
#include "vqg_node.h"   /* vqg_tap_cb_t: chrome bars take tap handlers */

#ifdef __cplusplus
extern "C" {
#endif

/*============================================================================
 * APP CHROME
 *===========================================================================*/

/**
 * One page frame's worth of chrome: a status strip, a top app bar and a
 * bottom navigation bar.
 *
 * These are three separate items rather than one "chrome" object because an
 * application routinely wants some and not others — a kiosk drops the status
 * strip, a modal screen drops the bottom bar, a tablet keeps only the top bar.
 * Each is independently created and independently dropped, and each reads its
 * height from the skin's frame (`VQG_BAR_STATUS`, `VQG_BAR_TOP`,
 * `VQG_BAR_BOTTOM`) so a skin can make the chrome taller without any call
 * site changing.
 *
 * The bars are *not* a safe-area system. A device with a notch makes the
 * status strip taller, and that is the host's number to supply: pass
 * `inset` to `vqg_kit_status` when the hardware needs it. Nothing here
 * guesses at a phone model.
 */
typedef struct {
    vqg_node_t * root;   /**< the strip itself                          */
    vqg_node_t * clock;  /**< leading label                             */
    vqg_node_t * status; /**< trailing label (battery, signal, ...)     */
} vqg_status_kit_t;

/**
 * Create the status strip.
 *
 * @param clock  leading text, e.g. "9:41"
 * @param status trailing text, e.g. "100%"
 * @param inset  extra height for a notch / punch-hole camera, in px. 0 uses
 *               the skin's `VQG_BAR_STATUS` exactly.
 */
vqg_status_kit_t vqg_kit_status(vqg_node_t * parent, const char * clock,
                                const char * status, int32_t inset);

/** Update both labels in place. */
void vqg_kit_status_say(vqg_status_kit_t * kit, const char * clock,
                        const char * status);

/**
 * Top app bar: a back affordance, a title, and a trailing action slot.
 *
 * The bar's height is `VQG_BAR_TOP`. The back glyph is optional — pass NULL
 * for a root screen. Actions are added with vqg_kit_topbar_action.
 */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * back;    /**< NULL when no back affordance was requested  */
    vqg_node_t * title;
    vqg_node_t * actions; /**< trailing slot; always present               */
} vqg_topbar_kit_t;

vqg_topbar_kit_t vqg_kit_topbar(vqg_node_t * parent, const char * title,
                                const char * back_glyph);

/** Change the heading. */
void vqg_kit_topbar_say(vqg_topbar_kit_t * kit, const char * title);

/** Append a trailing action. Returns the node, for hooks. */
vqg_node_t * vqg_kit_topbar_action(vqg_topbar_kit_t * kit, const char * glyph,
                                   vqg_tap_cb_t cb, void * user);

/**
 * One bottom navigation destination: a glyph and a caption.
 */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * glyph;
    vqg_node_t * label;
} vqg_tab_kit_t;

/**
 * Bottom navigation bar with @p count destinations.
 *
 * The bar's height is `VQG_BAR_BOTTOM`. Destinations are added with
 * vqg_kit_tab_add, and exactly one is marked active — the active one takes
 * the accent ink and a tinted pill behind its glyph, which is the part that
 * makes a bottom bar read as navigation rather than as a row of buttons.
 */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * row;    /**< the destinations, evenly grown             */
    uint32_t     count;
    uint32_t     active; /**< index of the active destination            */
} vqg_bottomtab_kit_t;

vqg_bottomtab_kit_t vqg_kit_bottomtab(vqg_node_t * parent, uint32_t count);

/** Fill destination @p index with a glyph and a caption. */
vqg_tab_kit_t vqg_kit_tab_add(vqg_bottomtab_kit_t * kit, uint32_t index,
                              const char * glyph, const char * label,
                              vqg_tap_cb_t cb, void * user);

/** Move the active marker. */
void vqg_kit_bottomtab_select(vqg_bottomtab_kit_t * kit, uint32_t index);

/*============================================================================
 * HEADER
 *===========================================================================*/

/** Header bar: optional eyebrow, title, optional trailing chip. */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * eyebrow;  /**< may be NULL */
    vqg_node_t * title;
    vqg_node_t * chip;     /**< may be NULL */
} vqg_header_kit_t;

vqg_header_kit_t vqg_kit_header(vqg_node_t * parent,
                                const char * eyebrow,
                                const char * title,
                                const char * chip_text,
                                vqg_tone_t chip_tone);

/*============================================================================
 * STACK OF ROWS
 *===========================================================================*/

/** One row inside a list panel. */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * lead;   /**< left icon/text slot, may be NULL */
    vqg_node_t * title;
    vqg_node_t * detail; /**< may be NULL */
    vqg_node_t * tail;   /**< right slot (chip, value), may be NULL */
} vqg_row_kit_t;

/** A panel that stacks rows with hairline separators. */
vqg_node_t * vqg_kit_panel(vqg_node_t * parent, const char * title);

/** Append a two-line row with a trailing chip. Returns the row pieces. */
vqg_row_kit_t vqg_kit_row(vqg_node_t * panel,
                          const char * title,
                          const char * detail,
                          const char * tail_text,
                          vqg_tone_t tail_tone);

/*============================================================================
 * METRIC TILE
 *===========================================================================*/

/** A stat tile: caption, big value, delta chip. */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * caption;
    vqg_node_t * value;
    vqg_node_t * delta;   /**< chip node, may be NULL */
} vqg_stat_kit_t;

vqg_stat_kit_t vqg_kit_stat(vqg_node_t * parent,
                            const char * caption,
                            const char * value,
                            const char * delta_text,
                            vqg_tone_t delta_tone);

/** Update a stat tile in place. */
void vqg_kit_stat_update(vqg_stat_kit_t * kit, const char * value,
                         const char * delta_text, vqg_tone_t delta_tone);

/*============================================================================
 * GRID
 *===========================================================================*/

/** Evenly divided grid container. Children are added with vqg_kit_grid_cell. */
vqg_node_t * vqg_kit_grid(vqg_node_t * parent, uint32_t columns, int32_t gap);

/** A cell inside a grid. */
vqg_node_t * vqg_kit_grid_cell(vqg_node_t * grid);

/*============================================================================
 * GAUGE
 *===========================================================================*/

/** Arc gauge with a centred reading. */
typedef struct {
    vqg_node_t * root;
    vqg_node_t * arc;
    vqg_node_t * reading;
    vqg_node_t * caption;
} vqg_gauge_kit_t;

vqg_gauge_kit_t vqg_kit_gauge(vqg_node_t * parent, int32_t size,
                              const char * caption);

void vqg_kit_gauge_set(vqg_gauge_kit_t * kit, int32_t pct, const char * reading);

/*============================================================================
 * TREND (LINE CHART)
 *===========================================================================*/

typedef struct {
    vqg_node_t * root;
    vqg_node_t * chart;
    void       * series;   /**< reserved; the engine keeps one series */
} vqg_trend_kit_t;

vqg_trend_kit_t vqg_kit_trend(vqg_node_t * parent, uint32_t points,
                              int32_t min, int32_t max, vqg_tone_t tone);

void vqg_kit_trend_push(vqg_trend_kit_t * kit, int32_t value);
void vqg_kit_trend_fill(vqg_trend_kit_t * kit, const int32_t * values, uint32_t count);

/*============================================================================
 * ACCORDION / SEGMENTED CONTROL
 *===========================================================================*/

/** Segmented control: returns the root; segments are added with vqg_kit_segment. */
vqg_node_t * vqg_kit_segments(vqg_node_t * parent, uint32_t count, int32_t gap);

/** Configure one segment. Calling with active=true selects it. */
vqg_node_t * vqg_kit_segment(vqg_node_t * segments, const char * label, bool active);

#ifdef __cplusplus
}
#endif

#endif /* VQG_KIT_H */
