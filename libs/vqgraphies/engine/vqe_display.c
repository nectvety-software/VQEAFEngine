/**
 * @file vqe_display.c
 * @brief Display, redraw, timers and pointer input.
 */

#include "vqe_internal.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(_WIN32)
#include <windows.h>
#endif

struct vqe_display {
    int32_t       w, h;
    int32_t       stride;   /* row pitch in pixels, >= w */
    uint32_t *    fb;
    vqe_node_t *  root;
    vqe_flush_cb  flush;
    void *        flush_user;
    vqe_backdrop_cb backdrop;
    void *          backdrop_user;
};

static void popup_close(void);
static void anim_update(void);
static void scroll_step(uint32_t dt);

vqe_display_t * vqe_display_create(int32_t w, int32_t h, uint32_t * fb)
{
    if(w <= 0 || h <= 0 || !fb) return NULL;

    vqe_display_t * d = (vqe_display_t *)calloc(1, sizeof(*d));
    if(!d) return NULL;

    d->w = w;
    d->h = h;
    d->stride = w;
    d->fb = fb;
    return d;
}

void vqe_display_free(vqe_display_t * d)
{
    popup_close();
    free(d);
}

void vqe_display_set_root(vqe_display_t * d, vqe_node_t * root)
{
    if(d && d->root != root) popup_close();
    if(d) d->root = root;
}

void vqe_display_set_fb(vqe_display_t * d, uint32_t * fb)
{
    if(d && fb) {
        d->fb = fb;
        d->stride = d->w;
    }
}

void vqe_display_set_fb_stride(vqe_display_t * d, uint32_t * fb, int32_t stride)
{
    if(!d || !fb) return;
    d->fb = fb;
    d->stride = stride >= d->w ? stride : d->w;
}

void vqe_display_set_flush(vqe_display_t * d, vqe_flush_cb cb, void * user)
{
    if(!d) return;
    d->flush = cb;
    d->flush_user = user;
}

void vqe_display_set_backdrop(vqe_display_t * d, vqe_backdrop_cb cb, void * user)
{
    if(!d) return;
    d->backdrop = cb;
    d->backdrop_user = user;
}

/*============================================================================
 * FRAME STATISTICS
 *===========================================================================*/

static float    s_frame_last;
static float    s_frame_peak;
static uint32_t s_frame_count;

/**
 * Monotonic milliseconds.
 *
 * The engine takes no platform headers at the public API level, but it does
 * need a clock better than 1 ms to report frame times honestly. On Windows
 * that means QueryPerformanceCounter; elsewhere clock_gettime. The ANSI clock
 * is the last resort.
 */
static double frame_clock_ms(void)
{
#if defined(_WIN32)
    static LARGE_INTEGER freq;
    static bool ready;
    LARGE_INTEGER now;
    if(!ready) {
        if(!QueryPerformanceFrequency(&freq) || freq.QuadPart == 0)
            return (double)clock() * (1000.0 / (double)CLOCKS_PER_SEC);
        ready = true;
    }
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart * 1000.0 / (double)freq.QuadPart;
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#else
    return (double)clock() * (1000.0 / (double)CLOCKS_PER_SEC);
#endif
}

float vqe_frame_last_ms(void)  { return s_frame_last; }
float vqe_frame_peak_ms(void)  { return s_frame_peak; }
uint32_t vqe_frame_count(void) { return s_frame_count; }

void vqe_frame_reset(void)
{
    s_frame_last = 0.0f;
    s_frame_peak = 0.0f;
    s_frame_count = 0;
}

void vqe_display_refresh(vqe_display_t * d)
{
    if(!d || !d->root) return;

    double t0 = frame_clock_ms();

    anim_update();
    vqe_layout(d->root, d->w, d->h);

    vqe_canvas_t c;
    vqe__canvas_init(&c, d->fb, d->w, d->h);
    vqe__canvas_set_stride(&c, d->stride);

    /* Clear first: the root may not cover the whole screen. A backdrop hook
     * paints over this, so a glass skin has something to refract. */
    vqe_area_t all = { 0, 0, d->w - 1, d->h - 1 };
    vqe__canvas_fill(&c, all, VQE_BLACK);

    if(d->backdrop) d->backdrop(d->backdrop_user, &c);

    vqe__draw_node(&c, d->root);

    if(d->flush) {
        vqe_area_t screen = { 0, 0, d->w - 1, d->h - 1 };
        d->flush(d->flush_user, &screen, d->fb);
    }

    float ms = (float)(frame_clock_ms() - t0);
    s_frame_last = ms;
    if(ms > s_frame_peak) s_frame_peak = ms;
    s_frame_count++;
}

/*============================================================================
 * TIME
 *===========================================================================*/

#define VQE_TIMERS 16

typedef struct {
    bool       active;
    uint32_t   period;
    uint32_t   last;
    void     (*cb)(void *);
    void *     user;
} vqe_timer_slot_t;

static vqe_timer_slot_t  s_timers[VQE_TIMERS];
static uint32_t s_time;

uint32_t vqe_time(void)
{
    return s_time;
}

void vqe_tick(uint32_t ms)
{
    s_time += ms;
    anim_update();
    scroll_step(ms);

    for(int i = 0; i < VQE_TIMERS; i++) {
        vqe_timer_slot_t * t = &s_timers[i];
        if(!t->active) continue;

        while(s_time - t->last >= t->period) {
            t->last += t->period;
            if(t->cb) t->cb(t->user);
        }
    }
}

int32_t vqe_timer_add(uint32_t period_ms, void (*cb)(void *), void * user)
{
    if(period_ms == 0 || !cb) return -1;

    for(int i = 0; i < VQE_TIMERS; i++) {
        if(!s_timers[i].active) {
            s_timers[i].active = true;
            s_timers[i].period = period_ms;
            s_timers[i].last = s_time;
            s_timers[i].cb = cb;
            s_timers[i].user = user;
            return i + 1;
        }
    }
    return -1;
}

void vqe_timer_cancel(int32_t id)
{
    if(id <= 0 || id > VQE_TIMERS) return;
    s_timers[id - 1].active = false;
}

/*============================================================================
 * SCROLL FEEL
 *
 * Three things make a list feel like it is made of matter rather than
 * numbers, and all three were missing:
 *
 *   attachment  - a drag moves the content 1:1, so it tracks the finger
 *   momentum    - letting go keeps the content moving and slowing down
 *   elasticity  - pulling past either end resists, then springs back
 *
 * Everything here is stepped from vqe_tick against real elapsed time, so the
 * feel does not change with the frame rate.
 *===========================================================================*/

#define VQE_SCROLLERS 8

typedef struct {
    vqe_node_t * node;
    float        velocity;    /**< px/s, positive = scrolling down      */
    float        accum;       /**< sub-pixel carry for velocity         */
    bool         flinging;
    bool         settling;
} scroller_t;

static scroller_t s_scrollers[VQE_SCROLLERS];

/* The drag in progress. */
static vqe_node_t * s_drag_node;
static int32_t      s_drag_last_y;
static int32_t      s_drag_total;      /**< distance, for tap-vs-drag */
static bool         s_drag_active;     /**< passed the slop           */
static uint32_t     s_drag_last_ms;
static float        s_drag_velocity;
static float        s_drag_accum;      /**< px carried between samples */

static scroller_t * scroller_for(vqe_node_t * n)
{
    scroller_t * free_slot = NULL;

    for(int i = 0; i < VQE_SCROLLERS; i++) {
        if(s_scrollers[i].node == n && n) return &s_scrollers[i];
        if(!s_scrollers[i].node && !free_slot) free_slot = &s_scrollers[i];
    }
    if(!n) return NULL;
    if(!free_slot) {
        /* Evict the one that is closest to rest. */
        free_slot = &s_scrollers[0];
        for(int i = 1; i < VQE_SCROLLERS; i++)
            if(fabsf(s_scrollers[i].velocity) < fabsf(free_slot->velocity))
                free_slot = &s_scrollers[i];
    }
    memset(free_slot, 0, sizeof(*free_slot));
    free_slot->node = n;
    return free_slot;
}

static int32_t scroll_limit(vqe_node_t * n)
{
    int32_t view_h = n->h - n->style.pad_top - n->style.pad_bottom;
    int32_t max_scroll = n->content_h - view_h;
    return max_scroll > 0 ? max_scroll : 0;
}

void vqe_scroll_stop(vqe_node_t * n)
{
    if(!n) return;
    /* Stopping a node that never moved must not take a scroller slot: the
     * table is small and a press arms this on every touch. */
    for(int i = 0; i < VQE_SCROLLERS; i++) {
        if(s_scrollers[i].node != n) continue;
        s_scrollers[i].flinging = false;
        s_scrollers[i].settling = false;
        s_scrollers[i].velocity = 0.0f;
        s_scrollers[i].accum = 0.0f;
        return;
    }
}

void vqe_scroll_flick(vqe_node_t * n, float velocity)
{
    if(!n || !(n->flags & VQE_FLAG_SCROLL)) return;

    scroller_t * s = scroller_for(n);
    s->velocity = velocity;
    s->accum = 0.0f;
    s->flinging = fabsf(velocity) >= VQE_FLICK_MIN_SPEED;
    s->settling = false;
}

void vqe_scroll_settle(vqe_node_t * n)
{
    if(!n) return;

    /* Nothing to settle if it is already inside its limits and at rest. */
    int32_t limit = scroll_limit(n);
    if(n->scroll_y >= 0 && n->scroll_y <= limit && vqe_scroll_velocity(n) == 0.0f) {
        vqe_scroll_stop(n);
        return;
    }

    scroller_t * s = scroller_for(n);
    s->flinging = false;
    s->velocity = 0.0f;
    s->settling = true;
}

float vqe_scroll_velocity(vqe_node_t * n)
{
    if(!n) return 0.0f;
    for(int i = 0; i < VQE_SCROLLERS; i++)
        if(s_scrollers[i].node == n) return s_scrollers[i].velocity;
    return 0.0f;
}

/**
 * Step every scroller by @p dt milliseconds.
 *
 * Called from vqe_tick, so motion advances with wall time rather than with
 * frames. Two behaviours per step:
 *
 *   fling     decelerate by VQE_FLICK_FRICTION and stop when slow
 *   settle    ease back inside the limits; a small overshoot uses a spring,
 *             a large one would be sluggish, so it eases instead
 */
static void scroll_step(uint32_t dt)
{
    if(dt == 0) return;

    float secs = (float)dt / 1000.0f;

    for(int i = 0; i < VQE_SCROLLERS; i++) {
        scroller_t * s = &s_scrollers[i];
        if(!s->node) continue;

        int32_t max_scroll = scroll_limit(s->node);

        if(s->flinging) {
            /* Exponential decay: velocity loses a fraction of itself, which is
             * what real friction looks like.
             *
             * Distance is the exact integral of v0*e^(-k*t) over the step,
             * not v_new*dt. Summing the decayed velocity biases the result
             * low, and by an amount that depends on the step size — the same
             * flick would travel further at 60 Hz than at 30 Hz. */
            float damp = expf(-VQE_FLICK_FRICTION * secs);
            float dist = (s->velocity / VQE_FLICK_FRICTION) * (1.0f - damp);

            s->velocity *= damp;
            s->accum += dist;

            int32_t step = (int32_t)s->accum;
            if(step != 0) {
                s->accum -= (float)step;
                int32_t y = s->node->scroll_y + step;

                /* Running into a limit kills the momentum rather than
                 * bouncing, which is what a drag-to-scroll list should do. */
                if(y < 0) { y = 0; s->flinging = false; s->velocity = 0.0f; }
                if(y > max_scroll) {
                    y = max_scroll;
                    s->flinging = false;
                    s->velocity = 0.0f;
                }
                s->node->scroll_y = y;
            }

            if(fabsf(s->velocity) < 8.0f || !s->flinging) {
                s->flinging = false;
                s->velocity = 0.0f;
            }
        }

        if(s->settling) {
            int32_t y = s->node->scroll_y;
            int32_t target = y < 0 ? 0 : (y > max_scroll ? max_scroll : y);

            if(y == target) {
                s->settling = false;
            }
            else {
                /* Move a quarter of the remaining distance per 16 ms, which
                 * reads as a spring without needing an integrator. */
                float k = 1.0f - powf(0.75f, secs * 62.5f);
                int32_t delta = (int32_t)((float)(target - y) * k);
                if(delta == 0) delta = target > y ? 1 : -1;
                y += delta;

                if(y < 0) y = 0;
                if(y > max_scroll) y = max_scroll;
                s->node->scroll_y = y;
            }
        }
    }
}

/** Hand a finished drag to the scroller with its release velocity. */
static void drag_release(void)
{
    if(!s_drag_node) return;

    int32_t limit = scroll_limit(s_drag_node);

    if(fabsf(s_drag_velocity) >= VQE_FLICK_MIN_SPEED) {
        vqe_scroll_flick(s_drag_node, s_drag_velocity);
    }

    /* Off either end: spring back regardless of how the drag ended. */
    if(s_drag_node->scroll_y < 0 || s_drag_node->scroll_y > limit)
        vqe_scroll_settle(s_drag_node);

    s_drag_node = NULL;
    s_drag_active = false;
    s_drag_total = 0;
    s_drag_velocity = 0.0f;
    s_drag_accum = 0.0f;
}

/** Find the nearest scrollable ancestor of @p n, including @p n. */
static vqe_node_t * scrollable_for(vqe_node_t * n)
{
    for(; n; n = n->parent)
        if(n->flags & VQE_FLAG_SCROLL) return n;
    return NULL;
}

/**
 * Deepest scrollable node whose box contains the point.
 *
 * Hit testing only returns nodes that handle a click, so the gaps between
 * rows and the empty area past the last row return nothing. A finger lands
 * wherever it lands, though, and dragging there should still scroll the list
 * it is sitting on.
 */
static vqe_node_t * scroll_at(vqe_node_t * n, int32_t x, int32_t y)
{
    if(!n || (n->flags & VQE_FLAG_HIDDEN)) return NULL;
    if(x < n->x || x >= n->x + n->w) return NULL;
    if(y < n->y || y >= n->y + n->h) return NULL;

    for(vqe_node_t * c = n->last; c; c = c->prev) {
        vqe_node_t * hit = scroll_at(c, x, y + n->scroll_y);
        if(hit) return hit;
    }
    if((n->flags & VQE_FLAG_SCROLL) && scroll_limit(n) > 0) return n;
    return NULL;
}

/**
 * Move one scroller by a finger delta.
 *
 * Within the limits the content tracks the finger exactly. Past them, only
 * the part of the movement that lies beyond the limit is scaled by
 * overscroll_resist, and the total excursion is capped by overscroll.
 *
 * Resistance has to be applied per step, not to the absolute offset: scaling
 * the whole offset each time makes the pull converge on a value short of the
 * cap, so a hard pull feels like it barely moves.
 */
static void drag_scroll_by(vqe_node_t * n, int32_t dy)
{
    if(!n || dy == 0) return;

    int32_t max_scroll = scroll_limit(n);
    int32_t y = n->scroll_y;
    int32_t want = y - dy;              /* finger up -> content scrolls down */

    int32_t room = n->style.overscroll ? n->style.overscroll
                                       : VQE_OVERSCROLL_DEFAULT;
    /* 255 means no resistance at all; lower values make the pull harder. */
    int32_t resist = n->style.overscroll_resist ? n->style.overscroll_resist
                                               : 128;

    if(want < 0) {
        if(!n->style.overscroll) {
            want = 0;
        }
        else {
            int32_t was = y < 0 ? -y : 0;              /* already past the top */
            int32_t now = -want;                        /* total past the top */
            int32_t add = now - was;                    /* this step */
            if(add < 0) add = 0;

            int32_t cur = was + add * resist / 255;
            if(cur > room) cur = room;
            want = -cur;
        }
    }
    else if(want > max_scroll) {
        if(!n->style.overscroll) {
            want = max_scroll;
        }
        else {
            int32_t was = y > max_scroll ? y - max_scroll : 0;
            int32_t now = want - max_scroll;
            int32_t add = now - was;
            if(add < 0) add = 0;

            int32_t cur = was + add * resist / 255;
            if(cur > room) cur = room;
            want = max_scroll + cur;
        }
    }

    n->scroll_y = want;
}/*============================================================================
 * INPUT
 *===========================================================================*/

static vqe_node_t * s_pressed;
static vqe_node_t * s_focus;

static vqe_node_t * s_popup;
static vqe_node_t * s_popup_picker;
static bool        s_popup_drag;
static bool        s_popup_moved;

void vqe_input_blur(vqe_display_t * d)
{
    (void)d;
    if(s_focus) s_focus->flags &= ~VQE_FLAG_FOCUS;
    s_focus = NULL;
}

static void focus_on(vqe_display_t * d, vqe_node_t * n)
{
    (void)d;
    if(s_focus == n) return;
    if(s_focus) s_focus->flags &= ~VQE_FLAG_FOCUS;
    s_focus = n;
    if(n) {
        n->flags |= VQE_FLAG_FOCUS;
        n->cursor = (int32_t)strlen(n->text);
    }
}

bool vqe_input_key(vqe_display_t * d, uint32_t ch)
{
    (void)d;
    if(!s_focus || s_focus->kind != VQE_NODE_TEXTAREA) return false;

    if(ch == '\n') {
        if(!(s_focus->flags & VQE_FLAG_MULTILINE)) return false;
    }
    else if(ch < 32 || ch > 126) {
        return false;
    }

    size_t len = strlen(s_focus->text);
    if(len >= VQE_TEXT_MAX - 1) return false;

    int32_t at = s_focus->cursor;
    if(at < 0) at = 0;
    if(at > (int32_t)len) at = (int32_t)len;

    memmove(&s_focus->text[at + 1], &s_focus->text[at], len - (size_t)at + 1);
    s_focus->text[at] = (char)ch;
    s_focus->cursor = at + 1;

    if(s_focus->on_change)
        s_focus->on_change(s_focus, (int32_t)len + 1, s_focus->user);
    return true;
}

bool vqe_input_backspace(vqe_display_t * d)
{
    (void)d;
    if(!s_focus || s_focus->kind != VQE_NODE_TEXTAREA) return false;

    size_t len = strlen(s_focus->text);
    int32_t at = s_focus->cursor;
    if(at < 0) at = 0;
    if(at > (int32_t)len) at = (int32_t)len;
    if(at == 0) return false;

    memmove(&s_focus->text[at - 1], &s_focus->text[at], len - (size_t)at + 1);
    s_focus->cursor = at - 1;

    if(s_focus->on_change)
        s_focus->on_change(s_focus, (int32_t)len - 1, s_focus->user);
    return true;
}

bool vqe_input_cursor(vqe_display_t * d, int32_t delta)
{
    (void)d;
    if(!s_focus || s_focus->kind != VQE_NODE_TEXTAREA) return false;

    int32_t at = s_focus->cursor + delta;
    int32_t len = (int32_t)strlen(s_focus->text);
    if(at < 0) at = 0;
    if(at > len) at = len;
    s_focus->cursor = at;
    return true;
}

/*============================================================================
 * KEYBOARD FOCUS
 *===========================================================================*/

static bool focusable(vqe_node_t * n)
{
    if(n->flags & VQE_FLAG_HIDDEN) return false;
    if(n->flags & VQE_FLAG_CLICKABLE) return true;
    return n->kind == VQE_NODE_SLIDER || n->kind == VQE_NODE_SWITCH
           || n->kind == VQE_NODE_CHECKBOX || n->kind == VQE_NODE_TEXTAREA
           || n->kind == VQE_NODE_PICKER;
}

static int32_t collect_focus(vqe_node_t * n, vqe_node_t ** out, int32_t count,
                             int32_t cap)
{
    for(vqe_node_t * c = n->first; c; c = c->next) {
        if(focusable(c) && count < cap) out[count++] = c;
        count = collect_focus(c, out, count, cap);
    }
    return count;
}

static bool focus_step(vqe_display_t * d, int32_t dir)
{
    if(!d || !d->root) return false;

    vqe_node_t * list[256];
    int32_t count = collect_focus(d->root, list, 0, 256);
    if(count == 0) return false;

    int32_t at = -1;
    for(int32_t i = 0; i < count; i++) if(list[i] == s_focus) at = i;

    int32_t next = at < 0 ? 0 : (at + dir + count) % count;
    focus_on(d, list[next]);
    return true;
}

bool vqe_input_focus_next(vqe_display_t * d) { return focus_step(d, 1); }
bool vqe_input_focus_prev(vqe_display_t * d) { return focus_step(d, -1); }

bool vqe_input_focus_activate(vqe_display_t * d)
{
    (void)d;
    if(!s_focus) return false;

    if(s_focus->kind == VQE_NODE_SWITCH || s_focus->kind == VQE_NODE_CHECKBOX) {
        s_focus->flags ^= VQE_FLAG_CHECKED;
        if(s_focus->on_change)
            s_focus->on_change(s_focus,
                               (s_focus->flags & VQE_FLAG_CHECKED) ? 1 : 0,
                               s_focus->user);
        return true;
    }

    if(s_focus->on_tap) {
        s_focus->on_tap(s_focus, s_focus->user);
        return true;
    }
    return false;
}

static void slider_from_point(vqe_node_t * n, int32_t x)
{
    vqe_area_t box = vqe__content(n);
    int32_t w = vqe_area_w(box);

    int32_t pos = x - box.x1;
    if(pos < 0) pos = 0;
    if(w > 1 && pos > w - 1) pos = w - 1;

    int32_t span = n->max - n->min;
    int32_t value = n->min;
    if(w > 1 && span > 0) value = n->min + (pos * span) / (w - 1);

    if(value != n->value) {
        n->value = value;
        if(n->on_change) n->on_change(n, value, n->user);
    }
}

static void activate(vqe_node_t * n)
{
    n->flags ^= VQE_FLAG_CHECKED;
    if(n->on_change)
        n->on_change(n, (n->flags & VQE_FLAG_CHECKED) ? 1 : 0, n->user);
}

static bool inside(vqe_node_t * root, vqe_node_t * n)
{
    for(; n; n = n->parent) if(n == root) return true;
    return false;
}

static void pick_item(vqe_node_t * item, void * user)
{
    vqe_node_t * picker = (vqe_node_t *)user;
    vqe_picker_choose(picker, item->value);
    if(picker->on_change)
        picker->on_change(picker, picker->value, picker->user);
    popup_close();
}

static int32_t option_count(vqe_node_t * picker)
{
    int32_t count = 1;
    for(const char * p = picker->options; *p; p++)
        if(*p == '\n') count++;
    return count;
}

static void popup_open(vqe_display_t * d, vqe_node_t * picker)
{
    popup_close();
    if(!d || !d->root || !picker) return;

    int32_t line = picker->font ? vqe_font_line_height(picker->font) : 16;
    int32_t item_h = line + 8;
    int32_t count = option_count(picker);
    int32_t w = picker->w > 40 ? picker->w : 200;
    int32_t natural = count * item_h + 8;

    /* Pick the side with more room and cap the height to the screen. */
    int32_t below = d->h - 4 - (picker->y + picker->h + 2);
    int32_t above = picker->y - 2 - 4;
    bool down = below >= natural || below >= above;
    int32_t room = down ? below : above;
    int32_t h = natural < room ? natural : room;
    int32_t py = down ? picker->y + picker->h + 2 : picker->y - h - 2;

    if(h < item_h * 2 + 8) {
        /* Neither side has real room: use the screen, centred. */
        h = d->h - 8;
        if(h > natural) h = natural;
        py = 4;
    }
    if(py < 4) py = 4;
    if(py + h > d->h - 4) py = d->h - 4 - h;

    vqe_node_t * pop = vqe_node_new(d->root);
    if(!pop) return;

    pop->flags |= VQE_FLAG_ABS | VQE_FLAG_CLIP;
    if(h < natural) pop->flags |= VQE_FLAG_SCROLL | VQE_FLAG_SCROLLBAR;
    pop->style.bg = picker->style.bg;
    pop->style.bg2 = vqe_mix(picker->style.bg, VQE_WHITE, 12);
    pop->style.gradient = true;
    pop->style.bg_opa = 255;
    pop->style.border = picker->style.border;
    pop->style.border_w = 1;
    pop->style.border_opa = 255;
    pop->style.radius = 10;
    pop->style.shadow_w = 14;
    pop->style.shadow_dy = 5;
    pop->style.shadow_opa = 60;
    pop->style.overscroll = 24;
    pop->style.pad_top = pop->style.pad_bottom = 4;
    pop->style.pad_left = pop->style.pad_right = 4;
    pop->style.w = w;
    pop->style.h = h;
    pop->style.opa = 255;
    vqe_node_set_flow(pop, VQE_FLOW_COLUMN, VQE_ALIGN_START,
                      VQE_ALIGN_STRETCH, 0);

    /* Absolute offsets count from the root's content box. */
    int32_t ox = d->root->x + d->root->style.pad_left;
    int32_t oy = d->root->y + d->root->style.pad_top;
    vqe_node_set_pos(pop, (int16_t)(picker->x - ox),
                     (int16_t)(py - oy));

    const char * start = picker->options;
    for(int32_t i = 0; i < count; i++) {
        const char * end = start;
        while(*end && *end != '\n') end++;

        char label[VQE_TEXT_MAX];
        int32_t len = (int32_t)(end - start);
        if(len > VQE_TEXT_MAX - 1) len = VQE_TEXT_MAX - 1;
        memcpy(label, start, (size_t)len);
        label[len] = 0;

        vqe_node_t * item = vqe_label(pop, label, picker->font,
                                      picker->style.text);
        if(item) {
            item->style.w_pct = 100;
            item->style.w = VQE_SIZE_CONTENT;
            item->style.pad_left = item->style.pad_right = 8;
            item->style.pad_top = item->style.pad_bottom = 4;
            item->style.wrap = false;
            item->flags |= VQE_FLAG_CLICKABLE;
            item->value = i;

            if(i == picker->value) {
                vqe_color_t accent = picker->style.accent;
                if(accent.r == 0 && accent.g == 0 && accent.b == 0)
                    accent = picker->style.text;
                item->style.bg = vqe_mix(picker->style.bg, accent, 26);
                item->style.bg_opa = 255;
                item->style.radius = 6;
                item->style.text = accent;
            }

            vqe_node_set_tap(item, pick_item, picker);
        }

        start = *end == '\n' ? end + 1 : end;
    }

    s_popup = pop;
    s_popup_picker = picker;
}

void popup_close(void)
{
    if(!s_popup) return;
    if(s_pressed && inside(s_popup, s_pressed)) s_pressed = NULL;
    vqe_node_t * pop = s_popup;
    s_popup = NULL;
    s_popup_picker = NULL;
    vqe_node_delete(pop);
}

void vqe__popup_forget(vqe_node_t * node)
{
    if(!s_popup) return;

    if(node == s_popup) {
        s_popup = NULL;
        s_popup_picker = NULL;
        return;
    }
    if(inside(node, s_popup) || inside(node, s_popup_picker))
        popup_close();
}

bool vqe_input_pointer(vqe_display_t * d, int32_t x, int32_t y, bool down)
{
    if(!d || !d->root) return false;

    vqe_node_t * hit = vqe_node_hit(d->root, x, y);

    if(down && s_popup && !inside(s_popup, hit)) {
        popup_close();
        return true;
    }

    if(down && s_popup && inside(s_popup, hit)) {
        s_popup_drag = true;
        s_popup_moved = false;
    }

    if(down) {
        if(s_pressed) {
            s_pressed->flags &= ~VQE_FLAG_PRESSED;
            s_pressed = NULL;
        }

        /* A missed release must not leave the previous drag attached. */
        s_drag_node = NULL;
        s_drag_active = false;
        s_drag_total = 0;
        s_drag_velocity = 0.0f;
        s_drag_accum = 0.0f;

        /* Arm a scroll drag regardless of whether the point is on a node
         * that handles clicks: the finger is on the list either way. */
        {
            vqe_node_t * sc = hit ? scrollable_for(hit)
                                  : scroll_at(d->root, x, y);
            if(sc && scroll_limit(sc) > 0) {
                vqe_scroll_stop(sc);
                s_drag_node = sc;
                s_drag_last_y = y;
                s_drag_last_ms = s_time;
            }
        }

        if(!hit) return false;

        if(hit->kind == VQE_NODE_SLIDER) {
            s_pressed = hit;
            hit->flags |= VQE_FLAG_PRESSED;
            slider_from_point(hit, x);
            return true;
        }

        /* Everything else that sits inside a scroller can be dragged to
         * scroll it. The drag is armed above; it is committed once the
         * pointer has moved past VQE_DRAG_SLOP. */

        if(hit->kind == VQE_NODE_SWITCH || hit->kind == VQE_NODE_CHECKBOX) {
            activate(hit);
            s_drag_node = NULL;
            return true;
        }

        if(hit->kind == VQE_NODE_TEXTAREA) {
            focus_on(d, hit);
            s_drag_node = NULL;
            return true;
        }

        if(hit->kind == VQE_NODE_PICKER) {
            if(s_popup && s_popup_picker == hit) popup_close();
            else popup_open(d, hit);
            s_drag_node = NULL;
            return true;
        }

        if(hit->flags & VQE_FLAG_CLICKABLE) {
            s_pressed = hit;
            hit->flags |= VQE_FLAG_PRESSED;
            return true;
        }

        return false;
    }

    /* Release. */
    bool dragged = s_popup_moved;
    s_popup_drag = false;
    s_popup_moved = false;

    /* A real drag ends the press without a tap, and hands its speed to the
     * scroller so the content keeps moving. */
    bool scrolled = s_drag_active;
    drag_release();

    if(s_pressed) {
        vqe_node_t * node = s_pressed;
        s_pressed = NULL;
        node->flags &= ~VQE_FLAG_PRESSED;

        if(node->kind == VQE_NODE_SLIDER) return true;
        if(dragged || scrolled) return true;
        if(hit == node && node->on_tap) {
            node->on_tap(node, node->user);
            return true;
        }
    }

    return false;
}

bool vqe_input_move(vqe_display_t * d, int32_t x, int32_t y)
{
    (void)d;

    if(s_pressed && s_pressed->kind == VQE_NODE_SLIDER) {
        slider_from_point(s_pressed, x);
        return true;
    }

    if(s_popup && s_popup_drag) {
        /* The popup is a scroller like any other; the only thing special
         * about it here is that a move past the slop cancels the tap. */
        if(y - s_drag_last_y > 4 || y - s_drag_last_y < -4) s_popup_moved = true;
    }

    if(!s_drag_node) return false;

    int32_t dy = y - s_drag_last_y;
    if(dy == 0) return true;

    s_drag_last_y = y;

    /* Below the slop the finger is still deciding between a tap and a drag.
     * Nothing moves, but the anchor follows so the first real move is not a
     * jump of the whole slop distance. */
    s_drag_total += dy > 0 ? dy : -dy;
    if(!s_drag_active) {
        if(s_drag_total < VQE_DRAG_SLOP) return true;
        s_drag_active = true;
        /* Start the velocity clock at the moment the drag really begins, so
         * a slow deliberate pull does not read as a fast fling. */
        s_drag_last_ms = s_time;
        /* Fall through: the finger has already travelled this far, so the
         * content must already have travelled with it. */
    }

    drag_scroll_by(s_drag_node, dy);

    /* Track release speed from the sample interval. vqe_tick advances s_time,
     * so when the host does not tick there is no dt and no momentum — better
     * than a bogus value. */
    uint32_t now = s_time;
    uint32_t dt = now - s_drag_last_ms;
    if(dt > 0 && dt <= 100) {
        /* dy is the finger delta downward; scroll_y grows as the finger goes
         * up, so the scroller velocity is the negation. */
        float v = -(float)dy * 1000.0f / (float)dt;
        /* Light smoothing: raw per-sample velocity is spiky and would fling
         * on a single jittery report. */
        s_drag_velocity = s_drag_velocity * 0.6f + v * 0.4f;
        s_drag_last_ms = now;
    }
    else if(dt > 100) {
        s_drag_velocity = 0.0f;
        s_drag_last_ms = now;
    }

    return true;
}

/*============================================================================
 * ANIMATION
 *===========================================================================*/

#define VQE_ANIMS 16

enum { ANIM_FADE, ANIM_SCROLL };

typedef struct {
    bool        active;
    vqe_node_t * node;
    int         kind;
    int32_t     from_i, to_i;
    uint8_t     from_b, to_b;
    uint32_t    start, dur;
    vqe_ease_t  ease;
} anim_t;

static anim_t s_anims[VQE_ANIMS];

static anim_t * anim_slot(vqe_node_t * n)
{
    for(int i = 0; i < VQE_ANIMS; i++)
        if(s_anims[i].active && s_anims[i].node == n) return &s_anims[i];
    for(int i = 0; i < VQE_ANIMS; i++)
        if(!s_anims[i].active) return &s_anims[i];
    return &s_anims[0];
}

float vqe_ease(vqe_ease_t ease, float t)
{
    if(t <= 0.0f) return 0.0f;
    if(t >= 1.0f) return 1.0f;

    switch(ease) {
        case VQE_EASE_LINEAR:
            return t;

        case VQE_EASE_IN:
            /* Quadratic in: starts slowly, so the eye reads acceleration. */
            return t * t;

        case VQE_EASE_OUT:
            /* Quadratic out: most travel happens immediately. This is the
             * default for UI motion because it feels responsive. */
            return 1.0f - (1.0f - t) * (1.0f - t);

        case VQE_EASE_IN_OUT:
            /* Smoothstep: zero slope at both ends. */
            return t * t * (3.0f - 2.0f * t);

        case VQE_EASE_SOFT: {
            /* Cubic out: faster decay than QUAD_OUT, good for long fades. */
            float u = 1.0f - t;
            return 1.0f - u * u * u;
        }

        default:
            return t;
    }
}

static void anim_update(void)
{
    uint32_t now = s_time;

    for(int i = 0; i < VQE_ANIMS; i++) {
        anim_t * a = &s_anims[i];
        if(!a->active) continue;

        /* A node deleted mid-flight must not be written to. */
        if(!a->node) { a->active = false; continue; }

        float t = a->dur == 0 ? 1.0f
                              : (float)(now - a->start) / (float)a->dur;
        if(t > 1.0f) t = 1.0f;
        float k = vqe_ease(a->ease, t);

        if(a->kind == ANIM_FADE) {
            int32_t v = a->from_b + (int32_t)((a->to_b - a->from_b) * k);
            a->node->style.opa = (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v));
        }
        else {
            a->node->scroll_y = a->from_i
                              + (int32_t)((a->to_i - a->from_i) * k + 0.5f);
        }

        if(t >= 1.0f) a->active = false;
    }
}

bool vqe_anim_active(void)
{
    for(int i = 0; i < VQE_ANIMS; i++)
        if(s_anims[i].active) return true;
    return false;
}

static void anim_start(vqe_node_t * n, int kind, vqe_ease_t ease, uint32_t ms)
{
    anim_t * a = anim_slot(n);
    a->active = true;
    a->node = n;
    a->kind = kind;
    a->start = s_time;
    a->dur = ms;
    a->ease = ease;
}

void vqe_anim_fade(vqe_node_t * n, uint8_t to, uint32_t ms)
{
    vqe_anim_fade_ease(n, to, ms, VQE_EASE_OUT);
}

void vqe_anim_fade_ease(vqe_node_t * n, uint8_t to, uint32_t ms,
                        vqe_ease_t ease)
{
    if(!n) return;

    anim_start(n, ANIM_FADE, ease, ms);
    anim_t * a = anim_slot(n);
    a->from_b = n->style.opa;
    a->to_b = to;

    if(ms == 0) { n->style.opa = to; a->active = false; }
}

void vqe_anim_scroll(vqe_node_t * n, int32_t to, uint32_t ms)
{
    vqe_anim_scroll_ease(n, to, ms, VQE_EASE_OUT);
}

void vqe_anim_scroll_ease(vqe_node_t * n, int32_t to, uint32_t ms,
                          vqe_ease_t ease)
{
    if(!n) return;

    anim_start(n, ANIM_SCROLL, ease, ms);
    anim_t * a = anim_slot(n);
    a->from_i = n->scroll_y;
    a->to_i = to;

    if(ms == 0) { n->scroll_y = to; a->active = false; }
}

void vqe_anim_stop(vqe_node_t * n)
{
    for(int i = 0; i < VQE_ANIMS; i++)
        if(s_anims[i].node == n) s_anims[i].active = false;
}

void vqe__anim_forget(vqe_node_t * n)
{
    vqe_anim_stop(n);

    /* A queued scroller would otherwise keep stepping a freed node. */
    for(int i = 0; i < VQE_SCROLLERS; i++)
        if(s_scrollers[i].node == n) memset(&s_scrollers[i], 0, sizeof(s_scrollers[i]));
    if(s_drag_node == n) {
        s_drag_node = NULL;
        s_drag_active = false;
        s_drag_velocity = 0.0f;
    }
}
