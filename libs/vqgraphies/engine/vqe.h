/**
 * @file vqe.h
 * @brief VQE — the standalone engine under VQGraphies.
 *
 * This header provides a node tree, a small style
 * system, flex layout, an anti-aliased software renderer, bitmap text,
 * widgets, a display with timers and pointer input, eased animation and
 * frame-time instrumentation.
 *
 *   vqe_display_t * d = vqe_display_create(720, 1280, fb);
 *   vqe_node_t * root = vqe_node_new(NULL);
 *   vqe_set_flow(root, VQE_FLOW_COLUMN, VQE_ALIGN_START, VQE_ALIGN_STRETCH, 12);
 *   vqe_label(root, "Hello", body_font, ink);
 *   vqe_display_set_root(d, root);
 *   vqe_display_refresh(d);
 *
 * Rendering notes:
 *   - Rounded rectangles, circles, borders and gradients are anti-aliased and
 *     computed per row rather than per pixel, so a full screen costs well
 *     under a 60 Hz frame on modest hardware (see `./build.sh smooth`).
 *   - Lines and arcs take one coverage pass; overlapping stamps are never
 *     drawn, so weight is uniform along a stroke at any angle.
 *   - Rounded clips anti-alias their corners.
 *
 * Known gaps: no RTL, no kerning and no multi-line text editor yet.
 */

#ifndef VQE_H
#define VQE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct vqe_node    vqe_node_t;
typedef struct vqe_display vqe_display_t;
typedef struct vqe_font    vqe_font_t;

/*============================================================================
 * COLOUR AND AREA
 *===========================================================================*/

typedef struct {
    uint8_t r, g, b;
} vqe_color_t;

#define VQE_RGB(r, g, b) ((vqe_color_t){ (uint8_t)(r), (uint8_t)(g), (uint8_t)(b) })
#define VQE_WHITE        VQE_RGB(255, 255, 255)
#define VQE_BLACK        VQE_RGB(0, 0, 0)

vqe_color_t vqe_hex(uint32_t rgb);
/** amount 0 = a, 255 = b. */
vqe_color_t vqe_mix(vqe_color_t a, vqe_color_t b, uint8_t amount);

typedef struct {
    int32_t x1, y1, x2, y2;   /**< inclusive corners */
} vqe_area_t;

static inline int32_t vqe_area_w(vqe_area_t a) { return a.x2 - a.x1 + 1; }
static inline int32_t vqe_area_h(vqe_area_t a) { return a.y2 - a.y1 + 1; }

/*============================================================================
 * STYLE
 *===========================================================================*/

typedef enum {
    VQE_ALIGN_START = 0,
    VQE_ALIGN_CENTER,
    VQE_ALIGN_END,
    VQE_ALIGN_STRETCH,
    VQE_ALIGN_BETWEEN
} vqe_align_t;

typedef enum {
    VQE_FLOW_NONE = 0,
    VQE_FLOW_ROW,
    VQE_FLOW_COLUMN
} vqe_flow_t;

typedef enum {
    VQE_TEXT_LEFT = 0,
    VQE_TEXT_CENTER,
    VQE_TEXT_RIGHT
} vqe_text_align_t;

/** Width or height: size to the content. */
#define VQE_SIZE_CONTENT (-1)

/**
 * Bounce feedback at a scroll limit.
 *
 * A list that is pulled past its end should resist and spring back, not stop
 * dead. This is the depth, in pixels, that a drag may exceed the limit while
 * resisting at vqe_style_t::overscroll_resist of the finger movement.
 * Set 0 to disable and get a hard stop.
 */
#define VQE_OVERSCROLL_DEFAULT 48

typedef struct {
    vqe_color_t bg;                 /**< fill                          */
    vqe_color_t border;
    vqe_color_t text;
    vqe_color_t accent;             /**< filled part, checked track    */
    vqe_color_t track;              /**< unfilled part                 */
    vqe_color_t knob;

    uint8_t  bg_opa;                /**< 0..255                        */
    uint8_t  border_opa;
    uint8_t  shadow_opa;

    int16_t  border_w;
    int16_t  radius;

    int16_t  pad_top, pad_right, pad_bottom, pad_left;
    int16_t  margin_top, margin_right, margin_bottom, margin_left;

    int32_t  w, h;                  /**< fixed px or VQE_SIZE_CONTENT   */
    int16_t  w_pct;                 /**< >0: percent of parent content  */
    int16_t  h_pct;

    bool     grow;                  /**< share free space along flow    */

    uint8_t  shadow_w;
    int16_t  shadow_dy;

    vqe_text_align_t text_align;
    bool     wrap;                  /**< labels wrap at their width      */
    uint8_t  opa;                   /**< 0..255, applies to the subtree  */

    vqe_color_t bg2;                /**< second stop when gradient      */
    bool     gradient;              /**< vertical bg -> bg2 gradient     */

    int8_t   letter_space;          /**< extra px between glyphs       */
    int8_t   line_space;            /**< extra px between lines        */
    int16_t  min_w, min_h;
    /** Border sides: 0 = all, else TOP|BOTTOM|LEFT|RIGHT bits. */
    uint8_t  border_side;

    /**
     * How far past a scroll limit a drag may pull, in pixels. 0 = hard stop.
     * Paired with `overscroll_resist`, which scales the finger movement past
     * the limit (0..255, where 255 means no resistance at all).
     */
    uint8_t  overscroll;
    uint8_t  overscroll_resist;

    /**
     * Frosted backdrop, in pixels.
     *
     * >0 makes a node sample what is already painted underneath it, blur it by
     * this radius, and use that as the fill instead of `bg`. That is what
     * turns a translucent panel into glass: a plain alpha blend shows the
     * content behind it sharply, which reads as a coloured overlay; a blur of
     * the same content reads as a material.
     *
     * 0 disables it. 4..16 is the useful range; the cost is linear in the
     * radius and independent of the radius in area.
     */
    uint8_t  frost;

    /**
     * Strength of the frosted sample, 0..255, where 255 means the blur fully
     * replaces the fill. Lower values mix the blur back toward `bg`, which is
     * how a very subtle pane stays legible over busy content.
     */
    uint8_t  frost_opa;
} vqe_style_t;

enum {
    VQE_SIDE_TOP    = 1u << 0,
    VQE_SIDE_BOTTOM = 1u << 1,
    VQE_SIDE_LEFT   = 1u << 2,
    VQE_SIDE_RIGHT  = 1u << 3
};

void vqe_style_init(vqe_style_t * s);
void vqe_style_pad(vqe_style_t * s, int16_t all);
void vqe_style_pad_hor(vqe_style_t * s, int16_t hor);
void vqe_style_pad_ver(vqe_style_t * s, int16_t ver);
void vqe_style_margin(vqe_style_t * s, int16_t all);

/*============================================================================
 * NODES
 *===========================================================================*/

typedef enum {
    VQE_NODE_PLAIN = 0,
    VQE_NODE_LABEL,
    VQE_NODE_BAR,
    VQE_NODE_SLIDER,
    VQE_NODE_SWITCH,
    VQE_NODE_CHECKBOX,
    VQE_NODE_ARC,
    VQE_NODE_CHART,
    VQE_NODE_TEXTAREA,
    VQE_NODE_PICKER,
    VQE_NODE_IMAGE,
    VQE_NODE_PATH
} vqe_kind_t;

/** Vector path. Build with vqe_path_parse() or the move/line/curve calls. */
typedef struct vqe_path vqe_path_t;

vqe_path_t *vqe_path_new(void);
void        vqe_path_free(vqe_path_t * path);
void        vqe_path_reset(vqe_path_t * path);
bool        vqe_path_parse(vqe_path_t * path, const char * svg);
void        vqe_path_move_to(vqe_path_t * path, float x, float y);
void        vqe_path_line_to(vqe_path_t * path, float x, float y);
void        vqe_path_quad_to(vqe_path_t * path, float cx, float cy,
                             float x, float y);
void        vqe_path_cubic_to(vqe_path_t * path, float c1x, float c1y,
                              float c2x, float c2y, float x, float y);
void        vqe_path_close(vqe_path_t * path);

enum {
    VQE_FLAG_CLICKABLE = 1u << 0,
    VQE_FLAG_CHECKED   = 1u << 1,
    VQE_FLAG_PRESSED   = 1u << 2,
    VQE_FLAG_SCROLL    = 1u << 3,
    VQE_FLAG_HIDDEN    = 1u << 4,
    VQE_FLAG_ABS       = 1u << 5,
    VQE_FLAG_FOCUS     = 1u << 6,
    VQE_FLAG_CLIP      = 1u << 7,
    VQE_FLAG_MULTILINE = 1u << 8,
    VQE_FLAG_SCROLLBAR = 1u << 9
};

#define VQE_TEXT_MAX 160
#define VQE_POINTS_MAX 64

struct vqe_node {
    vqe_node_t * parent, * first, * last, * next, * prev;

    vqe_kind_t  kind;
    uint32_t    flags;

    vqe_style_t style;
    vqe_style_t style_pressed;   /**< optional; bg_opa 0 = derive */
    vqe_style_t style_checked;

    vqe_flow_t  flow;
    vqe_align_t main_align;
    vqe_align_t cross_align;
    int16_t     gap;

    /* Result of the last layout. Absolute, inclusive pixel corners. */
    int32_t x, y, w, h;

    /**
     * Extra px of hit area around the drawn box, on every side.
     *
     * A button may be drawn 44 px tall and still need a 48 px target for a
     * finger. Expanding the *drawn* box would move the layout and make a
     * dense row of controls look loose; expanding only the hit rectangle
     * keeps the picture tight and the tap reliable. The topmost node wins,
     * so an overlap between neighbours resolves the same way it does
     * visually.
     */
    int16_t hit_pad;

    int32_t scroll_y;
    int32_t content_h;

    char        text[VQE_TEXT_MAX];
    char        placeholder[VQE_TEXT_MAX];   /**< textarea prompt          */
    char        options[VQE_TEXT_MAX];       /**< picker options, \n separated */
    vqe_font_t * font;

    int32_t value;               /**< bar, slider, arc, switch state */
    int32_t min, max;
    int32_t points[VQE_POINTS_MAX];
    int32_t point_count;

    /** Absolute placement inside the parent (VQE_FLAG_ABS). */
    int16_t abs_h, abs_v;
    int16_t abs_dx, abs_dy;

    int32_t cursor;              /**< textarea caret, 0..strlen       */
    bool    masked;              /**< textarea password mode          */

    /* Image nodes. img_mode: 1 = RGB565 mask (0xFFFF transparent), the
     * source colour is replaced by img_tint; 2 = 0xAARRGGBB pixels. */
    const void * img_data;
    int16_t     img_w, img_h;
    uint8_t     img_mode;
    uint8_t     img_scale;
    vqe_color_t img_tint;

    /* Vector path nodes. The caller owns the path; the node only borrows it. */
    vqe_path_t * path;
    int32_t      path_w, path_h;   /**< viewbox, 0 = path bounds         */

    void * user;
    void (*on_tap)(vqe_node_t * node, void * user);
    void (*on_change)(vqe_node_t * node, int32_t value, void * user);
};

/** Create a plain node. A NULL parent makes it a root. */
vqe_node_t * vqe_node_new(vqe_node_t * parent);
void         vqe_node_delete(vqe_node_t * node);

void vqe_node_set_flow(vqe_node_t * n, vqe_flow_t flow,
                       vqe_align_t main, vqe_align_t cross, int16_t gap);
void vqe_node_set_size(vqe_node_t * n, int32_t w, int32_t h);
void vqe_node_set_pct(vqe_node_t * n, int16_t w_pct, int16_t h_pct);
void vqe_node_set_pad(vqe_node_t * n, int16_t all);
void vqe_node_set_bg(vqe_node_t * n, vqe_color_t colour, uint8_t opa);
void vqe_node_set_text(vqe_node_t * n, const char * text);
void vqe_node_set_value(vqe_node_t * n, int32_t value);
void vqe_node_add_point(vqe_node_t * n, int32_t value);
void vqe_node_set_range(vqe_node_t * n, int32_t min, int32_t max);

/** Place a node absolutely inside its parent's content box. */
void vqe_node_align(vqe_node_t * n, vqe_align_t hor, vqe_align_t ver,
                    int16_t dx, int16_t dy);
/** Absolute position relative to the parent's content box. */
void vqe_node_set_pos(vqe_node_t * n, int16_t x, int16_t y);
void vqe_node_set_opa(vqe_node_t * n, uint8_t opa);
void vqe_node_set_multiline(vqe_node_t * n, bool on);

/* Widgets. All take an existing parent and return the new node. */
void vqe_node_set_path(vqe_node_t * n, vqe_path_t * path,
                       int32_t view_w, int32_t view_h);
/** Create a path node filled with @p tint. */
vqe_node_t * vqe_path_node(vqe_node_t * parent, vqe_path_t * path,
                           int32_t view_w, int32_t view_h, vqe_color_t tint);

vqe_node_t * vqe_label(vqe_node_t * parent, const char * text,
                       vqe_font_t * font, vqe_color_t ink);
vqe_node_t * vqe_bar(vqe_node_t * parent);
vqe_node_t * vqe_slider(vqe_node_t * parent);
vqe_node_t * vqe_switch(vqe_node_t * parent);
vqe_node_t * vqe_checkbox(vqe_node_t * parent, const char * label,
                          vqe_font_t * font, bool on);
vqe_node_t * vqe_arc(vqe_node_t * parent);
vqe_node_t * vqe_chart(vqe_node_t * parent);

/**
 * A bitmap drawn at scale (1 = native). The RGB565 mask treats 0xFFFF as
 * transparent and paints every other pixel with tint.
 */
vqe_node_t * vqe_image_mask(vqe_node_t * parent, const uint16_t * mask,
                            int32_t w, int32_t h, vqe_color_t tint,
                            int32_t scale);
/** A 0xAARRGGBB bitmap drawn at scale (nearest neighbour). */
vqe_node_t * vqe_image_rgba(vqe_node_t * parent, const uint32_t * pixels,
                            int32_t w, int32_t h, int32_t scale);

/** Single-line field. "+" separated options become a picker. */
vqe_node_t * vqe_textarea(vqe_node_t * parent, const char * placeholder,
                          vqe_font_t * font, vqe_color_t ink);
vqe_node_t * vqe_picker(vqe_node_t * parent, const char * options,
                        vqe_font_t * font, vqe_color_t ink);
void         vqe_picker_set_options(vqe_node_t * n, const char * options);
int32_t      vqe_picker_index(vqe_node_t * n);
void         vqe_picker_choose(vqe_node_t * n, int32_t index);
const char * vqe_picker_text(vqe_node_t * n);

/** Button: a padded surface with a centred label child. */
vqe_node_t * vqe_button(vqe_node_t * parent, const char * label,
                        vqe_font_t * font, vqe_color_t bg, vqe_color_t ink,
                        int16_t radius);

void vqe_node_set_tap(vqe_node_t * n, void (*cb)(vqe_node_t *, void *),
                      void * user);
void vqe_node_set_change(vqe_node_t * n, void (*cb)(vqe_node_t *, int32_t, void *),
                         void * user);

bool vqe_node_checked(vqe_node_t * n);
void vqe_node_set_checked(vqe_node_t * n, bool on);

/*============================================================================
 * LAYOUT
 *===========================================================================*/

/**
 * Lay out a tree inside a w x h box, then update ancestors' content height.
 * Call it before drawing. It is safe to call every frame.
 */
void vqe_layout(vqe_node_t * root, int32_t w, int32_t h);

/** Topmost node under a point, honouring scroll and clipping. */
vqe_node_t * vqe_node_hit(vqe_node_t * root, int32_t x, int32_t y);

/*============================================================================
 * FONT
 *===========================================================================*/

/** Load a TrueType font at a pixel size. Cached by path and size. */
vqe_font_t * vqe_font_open(const char * ttf_path, int32_t px);
void         vqe_font_close_all(void);

int32_t vqe_font_height(vqe_font_t * font);
int32_t vqe_font_line_height(vqe_font_t * font);
int32_t vqe_font_width(vqe_font_t * font, const char * text, int32_t max_w);

/*============================================================================
 * DISPLAY
 *===========================================================================*/

typedef void (*vqe_flush_cb)(void * user, const vqe_area_t * area,
                             const uint32_t * fb);

/** A drawing surface: framebuffer plus clip and opacity state. */
typedef struct {
    uint32_t * fb;
    int32_t    w, h;
    int32_t    stride;
    vqe_area_t clip;
    int32_t    clip_radius;
    uint8_t    opa;
} vqe_canvas_t;

/**
 * Paints everything below the root, before the tree is drawn.
 *
 * A frosted surface samples what is already in the framebuffer, so it needs
 * something to sample. A host that wants glass — or any photographic backdrop —
 * installs one of these and paints into the supplied canvas. Not calling
 * anything leaves the plain clear in place.
 */
typedef bool (*vqe_backdrop_cb)(void * user, vqe_canvas_t * canvas);

vqe_display_t * vqe_display_create(int32_t w, int32_t h, uint32_t * fb);
void            vqe_display_free(vqe_display_t * d);
void            vqe_display_set_root(vqe_display_t * d, vqe_node_t * root);
/** Swap the surface, e.g. after a double buffer flip. */
void            vqe_display_set_fb(vqe_display_t * d, uint32_t * fb);
/** Swap the surface and set its row pitch in pixels. Use this when the
 *  framebuffer pitch is padded beyond the width (DRM dumb buffers). */
void            vqe_display_set_fb_stride(vqe_display_t * d, uint32_t * fb,
                                          int32_t stride);
void            vqe_display_set_flush(vqe_display_t * d,
                                      vqe_flush_cb cb, void * user);
/** Install a painter for everything below the root. Pass NULL to clear. */
void            vqe_display_set_backdrop(vqe_display_t * d,
                                         vqe_backdrop_cb cb, void * user);
/** Layout the root tree and draw it into the framebuffer. */
void            vqe_display_refresh(vqe_display_t * d);

/*============================================================================
 * TIME AND TIMERS
 *===========================================================================*/

uint32_t vqe_time(void);
void     vqe_tick(uint32_t ms);
int32_t  vqe_timer_add(uint32_t period_ms, void (*cb)(void *), void * user);
void     vqe_timer_cancel(int32_t id);

/*============================================================================
 * INPUT
 *===========================================================================*/

/**
 * Feed one pointer event. A press over a switch, checkbox or slider changes
 * its value and calls on_change; a complete click calls on_tap.
 * @return true when a node handled the event.
 */
bool vqe_input_pointer(vqe_display_t * d, int32_t x, int32_t y, bool down);
/** Move while pressed: drags a slider. */
bool vqe_input_move(vqe_display_t * d, int32_t x, int32_t y);

/** Type into the focused textarea. ch = 0 does nothing. */
bool vqe_input_key(vqe_display_t * d, uint32_t ch);
bool vqe_input_backspace(vqe_display_t * d);
void vqe_input_blur(vqe_display_t * d);

/** Keyboard focus: Tab moves, Enter activates, arrows move the caret. */
bool vqe_input_focus_next(vqe_display_t * d);
bool vqe_input_focus_prev(vqe_display_t * d);
bool vqe_input_focus_activate(vqe_display_t * d);
bool vqe_input_cursor(vqe_display_t * d, int32_t delta);

/*============================================================================
 * ANIMATION
 *
 * Every animation runs on the engine clock (vqe_tick) and is re-evaluated
 * during vqe_display_refresh, so there is nothing to pump from a timer.
 *===========================================================================*/

/** Shape of an animation's progress curve. */
typedef enum {
    VQE_EASE_LINEAR = 0,  /**< constant speed                       */
    VQE_EASE_IN,          /**< slow start, fast finish              */
    VQE_EASE_OUT,         /**< fast start, slow finish (UI default)  */
    VQE_EASE_IN_OUT,      /**< smooth both ends                     */
    VQE_EASE_SOFT,        /**< gentle, no visible acceleration      */
    VQE_EASE_COUNT
} vqe_ease_t;

/** Fade a node (and its children) to an opacity over @p ms. */
void vqe_anim_fade(vqe_node_t * n, uint8_t to, uint32_t ms);
/** Fade with an explicit curve. */
void vqe_anim_fade_ease(vqe_node_t * n, uint8_t to, uint32_t ms,
                        vqe_ease_t ease);
/** Animate a scroll container to a y offset. */
void vqe_anim_scroll(vqe_node_t * n, int32_t to, uint32_t ms);
/** Scroll with an explicit curve. */
void vqe_anim_scroll_ease(vqe_node_t * n, int32_t to, uint32_t ms,
                          vqe_ease_t ease);
/** Stop every animation on a node. */
void vqe_anim_stop(vqe_node_t * n);
/** true while any animation is still running. */
bool vqe_anim_active(void);

/**
 * Map a raw 0..1 progress through an easing curve.
 * Exposed because components that drive their own motion (a sheet sliding in,
 * a chip popping) want the same curves the engine uses.
 */
float vqe_ease(vqe_ease_t ease, float t);

/*============================================================================
 * SCROLL FEEL
 *
 * A pointer down anywhere inside a node with VQE_FLAG_SCROLL arms a drag —
 * including the gaps between rows, because a finger does not care where the
 * rows end. Once the pointer has moved VQE_DRAG_SLOP the drag is committed
 * and moves the content 1:1, so dragging feels attached to the content. On
 * release the content keeps going with friction instead of stopping dead, and
 * pulling past either limit meets resistance before springing back. All of it
 * is driven by vqe_tick; nothing has to be pumped by hand.
 *
 * Committing also suppresses on_tap, so a list of buttons stays a list of
 * buttons: press and release inside the slop still taps.
 *===========================================================================*/

/** Default deceleration rate, in px/s of lost speed per px/s of speed. */
#define VQE_FLICK_FRICTION   4.2f
/** A release slower than this (px/s) does not start a flick. */
#define VQE_FLICK_MIN_SPEED  120.0f
/** A drag shorter than this (px) counts as a tap, not a drag. */
#define VQE_DRAG_SLOP        5

/**
 * Throw a scroller with an initial velocity, in px/s. Positive moves content
 * up (scroll_y grows). Friction brings it to rest.
 */
void vqe_scroll_flick(vqe_node_t * n, float velocity);
/** Settle a scroller back inside its limits now, with a spring. */
void vqe_scroll_settle(vqe_node_t * n);
/** Stop any inertia or spring on a node. */
void vqe_scroll_stop(vqe_node_t * n);
/** Current scroll velocity in px/s (0 when at rest). */
float vqe_scroll_velocity(vqe_node_t * n);

/*============================================================================
 * FRAME STATISTICS
 *
 * Cheap instrumentation for judging smoothness: how long the last frame took
 * and how long the worst one took. A UI is smooth when the worst frame still
 * fits the budget (16.7 ms for 60 Hz), not when the average does.
 *===========================================================================*/

/** Wall-clock cost of the most recent vqe_display_refresh, in milliseconds. */
float vqe_frame_last_ms(void);
/** Worst refresh cost since the last vqe_frame_reset. */
float vqe_frame_peak_ms(void);
/** Frames drawn since the last vqe_frame_reset. */
uint32_t vqe_frame_count(void);
void     vqe_frame_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* VQE_H */
