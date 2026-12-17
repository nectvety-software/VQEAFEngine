/**
 * @file amber_parts.c
 * @brief AMBER components on the VQE engine.
 */

#include "amber_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AMBER_PI 3.14159265358979f

static int32_t clamp100(int32_t v)
{
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

static vqe_color_t hot(const amber_theme_t * t)
{
    return t->dark ? t->accent_hi : t->accent_lo;
}

/*============================================================================
 * CALLBACK SLOTS
 *===========================================================================*/

typedef struct {
    amber_tap_cb_t cb;
    void         * user;
} amber__tap_slot_t;

static void tap_shim(vqe_node_t * n, void * user)
{
    (void)n;
    amber__tap_slot_t * s = (amber__tap_slot_t *)user;
    if(s && s->cb) s->cb(s->user);
}

static void bind_tap(vqe_node_t * n, amber_tap_cb_t cb, void * user)
{
    if(!n) return;
    amber__tap_slot_t * s = (amber__tap_slot_t *)calloc(1, sizeof(*s));
    if(!s) return;
    s->cb = cb;
    s->user = user;
    vqe_node_set_tap(n, tap_shim, s);
}

static vqe_node_t * make_clickable(vqe_node_t * parent, int32_t w, int32_t h,
                                   int16_t hit_pad)
{
    vqe_node_t * n = vqe_node_new(parent);
    if(!n) return NULL;
    n->style.w = w;
    n->style.h = h;
    n->flags |= VQE_FLAG_CLICKABLE;
    n->hit_pad = hit_pad;
    return n;
}

/*============================================================================
 * 1. CARD
 *===========================================================================*/

amber_card_t amber_card(vqe_node_t * parent, int32_t w, int32_t h)
{
    amber_card_t c;
    memset(&c, 0, sizeof(c));
    if(!parent) return c;
    const amber_theme_t * t = amber_theme();

    c.root = vqe_node_new(parent);
    if(!c.root) return c;
    c.root->style.w = w;
    c.root->style.h = h;
    c.root->style.radius = t->radius;
    amber__grad(c.root, t->surface_hi, t->surface);
    c.root->style.bg_opa = 255;
    c.root->style.border = t->border;
    c.root->style.border_opa = t->dark ? 110 : 180;
    c.root->style.border_w = 1;
    c.root->style.shadow_w = 22;
    c.root->style.shadow_dy = 6;
    c.root->style.shadow_opa = t->dark ? 90 : 24;
    c.root->style.pad_top = c.root->style.pad_bottom = 18;
    c.root->style.pad_left = c.root->style.pad_right = 18;
    vqe_node_set_flow(c.root, VQE_FLOW_COLUMN, VQE_ALIGN_START,
                      VQE_ALIGN_CENTER, 12);
    c.body = c.root;
    return c;
}

/*============================================================================
 * 2. RING
 *===========================================================================*/

static void ring_apply(amber_ring_t * r)
{
    const amber_theme_t * t = amber_theme();
    int32_t size = r->size;
    float c = (float)size / 2.0f;
    float ro = c - 0.5f;
    float ri = ro - (float)r->thickness;
    if(ri < 1.0f) ri = 1.0f;

    vqe_path_t * tp = vqe_path_new();
    if(tp && r->track) {
        amber__donut(tp, c, c, ro, ri);
        vqe_node_set_path(r->track, tp, size, size);
    }
    if(r->track) {
        r->track->style.gradient = false;
        r->track->style.bg = t->track;
        vqe_node_set_opa(r->track, 255);
    }

    amber__gauge_t g;
    memset(&g, 0, sizeof(g));
    g.arc = r->arc;
    g.cap0 = r->cap0;
    g.cap1 = r->cap1;
    g.vw = size;
    g.vh = size;
    g.cx = c;
    g.cy = c;
    g.r_out = ro;
    g.r_in = ri;
    g.cap_d = r->thickness;
    amber__gauge_arc(&g, r->start, r->sweep, r->value);
}

amber_ring_t amber_ring(vqe_node_t * parent, int32_t size, int32_t thickness,
                        int32_t value)
{
    amber_ring_t r;
    memset(&r, 0, sizeof(r));
    if(!parent || size < 16) return r;
    const amber_theme_t * t = amber_theme();

    if(thickness < 2) thickness = 2;
    if(thickness > size / 2 - 2) thickness = size / 2 - 2;
    r.size = size;
    r.thickness = thickness;
    r.start = -90;
    r.sweep = 360;
    r.value = clamp100(value);

    r.root = vqe_node_new(parent);
    if(!r.root) return r;
    r.root->style.w = size;
    r.root->style.h = size;

    r.track = amber__abs(r.root, 0, 0, size, size);
    r.arc   = amber__path(r.root, vqe_path_new(), size, size, 0, 0, size, size,
                          t->accent);
    r.cap0  = amber__path(r.root, vqe_path_new(), thickness, thickness,
                          0, 0, thickness, thickness, t->accent);
    r.cap1  = amber__path(r.root, vqe_path_new(), thickness, thickness,
                          0, 0, thickness, thickness, t->accent);
    ring_apply(&r);
    return r;
}

void amber_ring_set(amber_ring_t * r, int32_t value)
{
    if(!r || !r->root) return;
    r->value = clamp100(value);
    ring_apply(r);
}

void amber_ring_set_angles(amber_ring_t * r, int32_t start, int32_t sweep)
{
    if(!r || !r->root) return;
    if(sweep < 10) sweep = 10;
    if(sweep > 360) sweep = 360;
    r->start = start;
    r->sweep = sweep;
    ring_apply(r);
}

int32_t amber_ring_value(const amber_ring_t * r)
{
    return r ? r->value : 0;
}

/*============================================================================
 * 3. RINGS
 *===========================================================================*/

static void rings_apply(amber_rings_t * r)
{
    const amber_theme_t * t = amber_theme();
    int32_t size = r->size;
    float c = (float)size / 2.0f;
    float ro = c - 0.5f;

    /* dotted outer ring */
    float r_dots = ro - 1.5f;
    const int dot_n = 28;
    float dot_r = size >= 100 ? 1.7f : 1.3f;
    vqe_path_t * dp = vqe_path_new();
    if(dp && r->dots) {
        amber__dots(dp, c, c, r_dots, 0.0f, 360.0f - 360.0f / (float)dot_n,
                    dot_n, dot_r);
        vqe_node_set_path(r->dots, dp, size, size);
        amber__grad(r->dots, t->faint, t->faint);
        r->dots->style.gradient = false;
        r->dots->style.bg = t->faint;
        vqe_node_set_opa(r->dots, 220);
    }

    /* track ring */
    float t_out = ro - 6.0f;
    float t_th = (float)(size / 26);
    if(t_th < 4.0f) t_th = 4.0f;
    float t_in = t_out - t_th;
    vqe_path_t * tp = vqe_path_new();
    if(tp && r->track) {
        amber__donut(tp, c, c, t_out, t_in);
        vqe_node_set_path(r->track, tp, size, size);
        r->track->style.gradient = false;
        r->track->style.bg = t->track;
        vqe_node_set_opa(r->track, 255);
    }

    /* inner amber arc */
    float gap = (float)(size / 24);
    if(gap < 4.0f) gap = 4.0f;
    float a_out = t_in - gap;
    float a_th = (float)(size / 16);
    if(a_th < 5.0f) a_th = 5.0f;
    float a_in = a_out - a_th;
    if(a_in < 2.0f) a_in = 2.0f;

    amber__gauge_t g;
    memset(&g, 0, sizeof(g));
    g.arc = r->arc;
    g.cap0 = r->cap0;
    g.cap1 = r->cap1;
    g.vw = size;
    g.vh = size;
    g.cx = c;
    g.cy = c;
    g.r_out = a_out;
    g.r_in = a_in;
    g.cap_d = (int32_t)ceilf(a_th);
    amber__gauge_arc(&g, -90, 360, r->value);
}

amber_rings_t amber_rings(vqe_node_t * parent, int32_t size, int32_t value)
{
    amber_rings_t r;
    memset(&r, 0, sizeof(r));
    if(!parent || size < 40) return r;
    const amber_theme_t * t = amber_theme();
    r.size = size;
    r.value = clamp100(value);

    r.root = vqe_node_new(parent);
    if(!r.root) return r;
    r.root->style.w = size;
    r.root->style.h = size;

    r.dots  = amber__path(r.root, vqe_path_new(), size, size, 0, 0, size, size,
                          t->faint);
    r.track = amber__abs(r.root, 0, 0, size, size);
    r.arc   = amber__path(r.root, vqe_path_new(), size, size, 0, 0, size, size,
                          t->accent);
    r.cap0  = amber__path(r.root, vqe_path_new(), 8, 8, 0, 0, 8, 8, t->accent);
    r.cap1  = amber__path(r.root, vqe_path_new(), 8, 8, 0, 0, 8, 8, t->accent);
    rings_apply(&r);
    return r;
}

void amber_rings_set(amber_rings_t * r, int32_t value)
{
    if(!r || !r->root) return;
    r->value = clamp100(value);
    rings_apply(r);
}

/*============================================================================
 * 4. DIAL
 *===========================================================================*/

static void dial_geom(int32_t size, int32_t * h_out, float * cx, float * cy,
                      float * R, int32_t * th_out)
{
    int32_t th = size / 12;
    if(th < 6) th = 6;
    float r = (float)size / 2.0f - (float)th / 2.0f - 9.0f;
    if(r < 8.0f) r = 8.0f;
    float ccx = (float)size / 2.0f;
    float ccy = r + (float)th / 2.0f + 2.0f;
    if(h_out) *h_out = (int32_t)ceilf(ccy + (float)th / 2.0f + 2.0f);
    if(cx) *cx = ccx;
    if(cy) *cy = ccy;
    if(R) *R = r;
    if(th_out) *th_out = th;
}

static void dial_apply(amber_dial_t * d)
{
    const amber_theme_t * t = amber_theme();
    int32_t size = d->w;
    int32_t h = 0, th = 0;
    float R = 0, cx = 0, cy = 0;
    dial_geom(size, &h, &cx, &cy, &R, &th);
    d->h = h;

    /* ticks outside the arc */
    float tick_r = R + (float)th / 2.0f + 5.5f;
    vqe_path_t * kp = vqe_path_new();
    if(kp && d->ticks) {
        amber__dots(kp, cx, cy, tick_r, -90.0f, 90.0f, 13, 1.5f);
        vqe_node_set_path(d->ticks, kp, size, h);
        d->ticks->style.gradient = false;
        d->ticks->style.bg = t->faint;
        vqe_node_set_opa(d->ticks, 230);
    }

    float r_out = R + (float)th / 2.0f;
    float r_in = R - (float)th / 2.0f;

    vqe_path_t * tp = vqe_path_new();
    if(tp && d->track) {
        amber__sector(tp, cx, cy, r_out, r_in, -90.0f, 90.0f);
        vqe_node_set_path(d->track, tp, size, h);
        d->track->style.gradient = false;
        d->track->style.bg = t->track;
        vqe_node_set_opa(d->track, 255);
    }

    amber__gauge_t g;
    memset(&g, 0, sizeof(g));
    g.arc = d->arc;
    g.cap0 = d->cap0;
    g.cap1 = d->cap1;
    g.vw = size;
    g.vh = h;
    g.cx = cx;
    g.cy = cy;
    g.r_out = r_out;
    g.r_in = r_in;
    g.cap_d = th;
    amber__gauge_arc(&g, -90, 180, d->value);
}

amber_dial_t amber_dial(vqe_node_t * parent, int32_t size, int32_t value)
{
    amber_dial_t d;
    memset(&d, 0, sizeof(d));
    if(!parent || size < 48) return d;
    const amber_theme_t * t = amber_theme();
    int32_t h = 0;
    dial_geom(size, &h, NULL, NULL, NULL, NULL);
    d.w = size;
    d.h = h;
    d.value = clamp100(value);

    d.root = vqe_node_new(parent);
    if(!d.root) return d;
    d.root->style.w = size;
    d.root->style.h = h;

    d.ticks = amber__path(d.root, vqe_path_new(), size, h, 0, 0, size, h,
                          t->faint);
    d.track = amber__abs(d.root, 0, 0, size, h);
    d.arc   = amber__path(d.root, vqe_path_new(), size, h, 0, 0, size, h,
                          t->accent);
    d.cap0  = amber__path(d.root, vqe_path_new(), 12, 12, 0, 0, 12, 12,
                          t->accent);
    d.cap1  = amber__path(d.root, vqe_path_new(), 12, 12, 0, 0, 12, 12,
                          t->accent);
    dial_apply(&d);
    return d;
}

void amber_dial_set(amber_dial_t * d, int32_t value)
{
    if(!d || !d->root) return;
    d->value = clamp100(value);
    dial_apply(d);
}

/*============================================================================
 * 5. BARS
 *===========================================================================*/

static void bars_apply(amber_bars_t * b)
{
    const amber_theme_t * t = amber_theme();
    int32_t w = b->w, h = b->h, n = b->n;

    vqe_path_t * lit = vqe_path_new();
    vqe_path_t * dim = vqe_path_new();
    if(lit && dim && n > 0 && w > 0 && h > 0) {
        float slot = (float)w / (float)n;
        float bw = slot * 0.52f;
        if(bw < 3.0f) bw = 3.0f;
        if(bw > slot - 1.0f) bw = slot - 1.0f;
        if(bw > (float)h) bw = (float)h;
        for(int i = 0; i < n; i++) {
            int32_t v = b->vals[i];
            if(v == 0) continue;
            bool on = v > 0;
            int32_t mag = on ? v : -v;
            if(mag > 100) mag = 100;
            float bh = (float)h * (float)mag / 100.0f;
            if(bh < bw) bh = bw;
            if(bh > (float)h) bh = (float)h;
            float x = (float)i * slot + (slot - bw) / 2.0f;
            amber__round_rect(on ? lit : dim, x, (float)h - bh, bw, bh,
                              bw / 2.0f);
        }
    }

    if(dim) {
        vqe_node_set_path(b->dim, dim, w, h);
        b->dim->style.gradient = false;
        b->dim->style.bg = t->track;
        vqe_node_set_opa(b->dim, 255);
    }
    if(lit) {
        vqe_node_set_path(b->lit, lit, w, h);
        amber__grad(b->lit, t->accent_hi, t->accent_lo);
        vqe_node_set_opa(b->lit, 255);
    }
}

amber_bars_t amber_bars(vqe_node_t * parent, int32_t w, int32_t h,
                        const int16_t * vals, int32_t n)
{
    amber_bars_t b;
    memset(&b, 0, sizeof(b));
    if(!parent || w < 12 || h < 12) return b;
    const amber_theme_t * t = amber_theme();
    b.w = w;
    b.h = h;
    if(n < 0) n = 0;
    if(n > AMBER_BARS_MAX) n = AMBER_BARS_MAX;
    b.n = n;
    if(vals) {
        for(int i = 0; i < n; i++) b.vals[i] = vals[i];
    }

    b.root = vqe_node_new(parent);
    if(!b.root) return b;
    b.root->style.w = w;
    b.root->style.h = h;

    b.dim = amber__path(b.root, vqe_path_new(), w, h, 0, 0, w, h, t->track);
    b.lit = amber__path(b.root, vqe_path_new(), w, h, 0, 0, w, h, t->accent);
    bars_apply(&b);
    return b;
}

void amber_bars_set(amber_bars_t * b, const int16_t * vals, int32_t n)
{
    if(!b || !b->root) return;
    if(n < 0) n = 0;
    if(n > AMBER_BARS_MAX) n = AMBER_BARS_MAX;
    b->n = n;
    for(int i = 0; i < n; i++) b->vals[i] = vals ? vals[i] : 0;
    bars_apply(b);
}

/*============================================================================
 * 6. TREND
 *===========================================================================*/

static float trend_x(const amber_trend_t * t, int i)
{
    if(t->n <= 1) return (float)t->w / 2.0f;
    return (float)i * (float)(t->w - 1) / (float)(t->n - 1);
}

static float trend_y(const amber_trend_t * t, int i)
{
    int32_t v = t->pts[i];
    if(v < 0) v = 0;
    if(v > 100) v = 100;
    return (float)(t->h - 1) - (float)v * (float)(t->h - 2) / 100.0f;
}

static void trend_apply(amber_trend_t * t)
{
    const amber_theme_t * th = amber_theme();
    int32_t w = t->w, h = t->h;
    int32_t n = t->n;

    if(n < 2) {
        /* nothing to draw */
        vqe_path_t * e1 = vqe_path_new();
        vqe_path_t * e2 = vqe_path_new();
        vqe_path_t * e3 = vqe_path_new();
        if(e1) { vqe_path_move_to(e1, 0, 0); vqe_node_set_path(t->area, e1, w, h); }
        if(e2) { vqe_path_move_to(e2, 0, 0); vqe_node_set_path(t->line, e2, w, h); }
        if(e3) { vqe_path_move_to(e3, 0, 0); vqe_node_set_path(t->dot, e3, 10, 10); }
        vqe_node_set_opa(t->area, 0);
        vqe_node_set_opa(t->dot, 0);
        return;
    }

    /* area under the curve */
    vqe_path_t * ap = vqe_path_new();
    if(ap) {
        if(t->fill) {
            float base = (float)(h - 1);
            vqe_path_move_to(ap, trend_x(t, 0), base);
            for(int i = 0; i < n; i++)
                vqe_path_line_to(ap, trend_x(t, i), trend_y(t, i));
            vqe_path_line_to(ap, trend_x(t, n - 1), base);
            vqe_path_close(ap);
            vqe_node_set_path(t->area, ap, w, h);
            amber__grad(t->area, th->accent_hi, th->accent_lo);
            vqe_node_set_opa(t->area, th->dark ? 120 : 96);
        }
        else {
            vqe_path_move_to(ap, 0, 0);
            vqe_node_set_path(t->area, ap, w, h);
            vqe_node_set_opa(t->area, 0);
        }
    }

    /* thick line as non-overlapping per-segment quads (even-odd safe) */
    vqe_path_t * lp = vqe_path_new();
    if(lp) {
        const float half = 2.0f;
        for(int i = 0; i + 1 < n; i++) {
            float xa = trend_x(t, i), xb = trend_x(t, i + 1);
            float ya = trend_y(t, i), yb = trend_y(t, i + 1);
            if(xb <= xa + 0.05f) xb = xa + 0.05f;
            float dx = xb - xa;
            float dy = yb - ya;
            float len = sqrtf(dx * dx + dy * dy);
            float hv = half * len / dx;
            if(hv > half * 3.0f) hv = half * 3.0f;
            if(hv < half) hv = half;
            vqe_path_move_to(lp, xa, ya - hv);
            vqe_path_line_to(lp, xb, yb - hv);
            vqe_path_line_to(lp, xb, yb + hv);
            vqe_path_line_to(lp, xa, ya + hv);
            vqe_path_close(lp);
        }
        vqe_node_set_path(t->line, lp, w, h);
        t->line->style.gradient = false;
        t->line->style.bg = th->accent;
        vqe_node_set_opa(t->line, 255);
    }

    /* marker on the newest point */
    float dx = trend_x(t, n - 1), dy = trend_y(t, n - 1);
    vqe_path_t * dp = vqe_path_new();
    if(dp) {
        amber__circle(dp, 5.0f, 5.0f, 4.2f);
        vqe_node_set_path(t->dot, dp, 10, 10);
        t->dot->style.gradient = false;
        t->dot->style.bg = hot(th);
        vqe_node_set_opa(t->dot, 255);
        vqe_node_set_pos(t->dot, (int16_t)floorf(dx - 4.0f),
                         (int16_t)floorf(dy - 4.0f));
    }
}

amber_trend_t amber_trend(vqe_node_t * parent, int32_t w, int32_t h,
                          const int16_t * pts, int32_t n, bool fill)
{
    amber_trend_t t;
    memset(&t, 0, sizeof(t));
    if(!parent || w < 16 || h < 16) return t;
    const amber_theme_t * th = amber_theme();
    t.w = w;
    t.h = h;
    t.fill = fill;
    if(n < 0) n = 0;
    if(n > AMBER_TREND_MAX) n = AMBER_TREND_MAX;
    t.n = n;
    if(pts) {
        for(int i = 0; i < n; i++) t.pts[i] = pts[i];
    }

    t.root = vqe_node_new(parent);
    if(!t.root) return t;
    t.root->style.w = w;
    t.root->style.h = h;

    t.area = amber__path(t.root, vqe_path_new(), w, h, 0, 0, w, h, th->accent_hi);
    t.line = amber__path(t.root, vqe_path_new(), w, h, 0, 0, w, h, th->accent);
    t.dot  = amber__path(t.root, vqe_path_new(), 10, 10, 0, 0, 10, 10, hot(th));
    trend_apply(&t);
    return t;
}

void amber_trend_set(amber_trend_t * t, const int16_t * pts, int32_t n)
{
    if(!t || !t->root) return;
    if(n < 0) n = 0;
    if(n > AMBER_TREND_MAX) n = AMBER_TREND_MAX;
    t->n = n;
    for(int i = 0; i < n; i++) t->pts[i] = pts ? pts[i] : 0;
    trend_apply(t);
}

/*============================================================================
 * 7. SLIDER
 *===========================================================================*/

typedef struct {
    vqe_node_t * root;
    vqe_node_t * hit;
    vqe_node_t * track;
    vqe_node_t * fill;
    vqe_node_t * halo;
    vqe_node_t * knob;
    int32_t      w;
    amber_value_cb_t cb;
    void       * user;
} amber__slider_core_t;

static void slider_place(amber__slider_core_t * c)
{
    const int32_t H = AMBER_SLIDER_H;
    const int32_t tr = 28;
    const int32_t kr = 13;
    int32_t w = c->w;
    int32_t v = c->hit ? clamp100(c->hit->value) : 0;

    int32_t cx = kr + (w - 2 * kr) * v / 100;

    c->track->style.w = w;
    c->track->style.h = tr;
    vqe_node_set_pos(c->track, 0, (int16_t)((H - tr) / 2));

    int32_t fw = cx + 2;
    if(fw > w) fw = w;
    c->fill->style.w = fw;
    c->fill->style.h = tr;
    vqe_node_set_pos(c->fill, 0, (int16_t)((H - tr) / 2));
    vqe_node_set_opa(c->fill, v > 0 ? 255 : 0);

    c->halo->style.w = 42;
    c->halo->style.h = 42;
    vqe_node_set_pos(c->halo, (int16_t)(cx - 21), (int16_t)(H / 2 - 21));
    vqe_node_set_opa(c->halo, 255);

    c->knob->style.w = kr * 2;
    c->knob->style.h = kr * 2;
    vqe_node_set_pos(c->knob, (int16_t)(cx - kr), (int16_t)(H / 2 - kr));
}

static void slider_shim(vqe_node_t * n, int32_t value, void * user)
{
    (void)n;
    amber__slider_core_t * c = (amber__slider_core_t *)user;
    if(!c || !c->hit) return;
    c->hit->value = clamp100(value);
    slider_place(c);
    if(c->cb) c->cb(value, c->user);
}

amber_slider_t amber_slider(vqe_node_t * parent, int32_t w, int32_t value)
{
    amber_slider_t s;
    memset(&s, 0, sizeof(s));
    if(!parent || w < 48) return s;
    const amber_theme_t * t = amber_theme();

    s.root = vqe_node_new(parent);
    if(!s.root) return s;
    s.w = w;
    s.root->style.w = w;
    s.root->style.h = AMBER_SLIDER_H;

    amber__slider_core_t * c = (amber__slider_core_t *)calloc(1, sizeof(*c));
    if(!c) return s;
    s.core = c;
    c->root = s.root;
    c->w = w;

    /* 1. invisible drag surface */
    s.hit = vqe_slider(s.root);
    c->hit = s.hit;
    if(s.hit) {
        s.hit->style.w = w;
        s.hit->style.h = AMBER_SLIDER_H;
        s.hit->style.opa = 0;
        s.hit->hit_pad = 8;
        vqe_node_set_range(s.hit, 0, 100);
        s.hit->value = clamp100(value);
        vqe_node_set_pos(s.hit, 0, 0);
        vqe_node_set_change(s.hit, slider_shim, c);
    }
    if(value < 0) value = 0;
    if(value > 100) value = 100;

    /* 2. outlined pill track */
    s.track = vqe_node_new(s.root);
    c->track = s.track;
    s.track->style.radius = 14;
    s.track->style.bg = t->surface_lo;
    s.track->style.bg_opa = 255;
    s.track->style.border = t->track;
    s.track->style.border_opa = 255;
    s.track->style.border_w = 2;

    /* 3. gradient fill */
    s.fill = vqe_node_new(s.root);
    c->fill = s.fill;
    s.fill->style.radius = 14;
    amber__grad(s.fill, t->accent_hi, t->accent);
    s.fill->style.bg_opa = 255;

    /* 4. halo under the knob */
    s.halo = vqe_node_new(s.root);
    c->halo = s.halo;
    s.halo->style.radius = 21;
    s.halo->style.bg = t->accent;
    s.halo->style.bg_opa = t->glow_opa;

    /* 5. knob: bright disc with a gentle top highlight */
    s.knob = vqe_node_new(s.root);
    c->knob = s.knob;
    s.knob->style.radius = 13;
    s.knob->style.bg = vqe_mix(t->accent_hi, VQE_WHITE, 110);
    s.knob->style.bg2 = t->accent;
    s.knob->style.gradient = true;
    s.knob->style.bg_opa = 255;

    slider_place(c);
    return s;
}

void amber_slider_set(amber_slider_t * s, int32_t value)
{
    if(!s || !s->core) return;
    amber__slider_core_t * c = (amber__slider_core_t *)s->core;
    if(c->hit) c->hit->value = clamp100(value);
    slider_place(c);
}

int32_t amber_slider_value(const amber_slider_t * s)
{
    if(!s || !s->core) return 0;
    const amber__slider_core_t * c = (const amber__slider_core_t *)s->core;
    return c->hit ? clamp100(c->hit->value) : 0;
}

void amber_slider_set_width(amber_slider_t * s, int32_t w)
{
    if(!s || !s->core || w < 48) return;
    amber__slider_core_t * c = (amber__slider_core_t *)s->core;
    c->w = w;
    c->root->style.w = w;
    if(c->hit) c->hit->style.w = w;
    s->w = w;
    slider_place(c);
}

void amber_slider_on_change(amber_slider_t * s, amber_value_cb_t cb, void * user)
{
    if(!s || !s->core) return;
    amber__slider_core_t * c = (amber__slider_core_t *)s->core;
    c->cb = cb;
    c->user = user;
}

/*============================================================================
 * 8. METER
 *===========================================================================*/

static void meter_apply(amber_meter_t * m)
{
    const amber_theme_t * t = amber_theme();
    int32_t w = m->w, h = m->h;
    int32_t v = clamp100(m->value);
    int32_t inset = 3;
    int32_t track_h = h;
    if(!m->root) return;

    m->track->style.w = w;
    m->track->style.h = track_h;
    m->track->style.radius = (int16_t)(track_h / 2);
    vqe_node_set_pos(m->track, 0, 0);
    m->track->style.bg = t->surface_lo;
    m->track->style.bg_opa = 255;
    m->track->style.border = t->track;
    m->track->style.border_opa = 255;
    m->track->style.border_w = 2;
    m->track->style.gradient = false;

    int32_t inner_h = h - inset * 2;
    int32_t inner_w = w - inset * 2;
    int32_t fw = inner_w * v / 100;
    if(fw < inner_h) fw = inner_h;      /* keep the left cap round */
    if(v == 0) fw = 0;

    m->fill->style.w = fw;
    m->fill->style.h = inner_h;
    m->fill->style.radius = (int16_t)(inner_h / 2);
    m->fill->style.bg_opa = 255;
    vqe_node_set_pos(m->fill, (int16_t)inset, (int16_t)inset);
    vqe_node_set_opa(m->fill, v > 0 ? 255 : 0);

    /* marker: circle standing slightly proud of the track, ringed by the
     * surface so it reads as a knob even on an opaque fill */
    int32_t md = h + 2;
    if(md > 34) md = 34;
    int32_t cx = inset + inner_w * v / 100;
    int32_t min_x = md / 2;
    int32_t max_x = w - md / 2;
    if(cx < min_x) cx = min_x;
    if(cx > max_x) cx = max_x;

    m->marker->style.w = md;
    m->marker->style.h = md;
    m->marker->style.radius = (int16_t)(md / 2);
    m->marker->style.bg = vqe_mix(t->accent_hi, VQE_WHITE, 60);
    m->marker->style.bg2 = t->accent;
    m->marker->style.gradient = true;
    m->marker->style.bg_opa = 255;
    m->marker->style.border = t->surface_hi;
    m->marker->style.border_opa = 255;
    m->marker->style.border_w = 2;
    vqe_node_set_pos(m->marker, (int16_t)(cx - md / 2),
                     (int16_t)((h - md) / 2));
    vqe_node_set_opa(m->marker, v > 0 ? 255 : 0);
}

amber_meter_t amber_meter(vqe_node_t * parent, int32_t w, int32_t h,
                          int32_t value)
{
    amber_meter_t m;
    memset(&m, 0, sizeof(m));
    if(!parent || w < 24 || h < 8) return m;
    const amber_theme_t * t = amber_theme();
    m.w = w;
    m.h = h;
    m.value = clamp100(value);

    m.root = vqe_node_new(parent);
    if(!m.root) return m;
    m.root->style.w = w;
    m.root->style.h = h;

    m.track = amber__abs(m.root, 0, 0, w, h);
    m.fill = amber__abs(m.root, 3, 3, w - 6, h - 6);
    amber__grad(m.fill, t->accent_hi, t->accent);

    m.marker = vqe_node_new(m.root);
    meter_apply(&m);
    return m;
}

void amber_meter_set(amber_meter_t * m, int32_t value)
{
    if(!m || !m->root) return;
    m->value = clamp100(value);
    meter_apply(m);
}

/*============================================================================
 * 9. TOGGLE
 *===========================================================================*/

typedef struct {
    vqe_node_t * root;
    vqe_node_t * halo;
    vqe_node_t * face;
    amber_value_cb_t cb;
    void       * user;
} amber__toggle_core_t;

static void toggle_apply(amber__toggle_core_t * c)
{
    const amber_theme_t * t = amber_theme();
    bool on = (c->root->flags & VQE_FLAG_CHECKED) != 0;

    if(on) {
        amber__grad(c->face, t->accent_hi, t->accent);
        c->face->style.bg_opa = 255;
        c->face->style.border_w = 0;
        c->face->style.border_opa = 0;
        c->face->style.radius = 18;
        c->face->style.shadow_w = 0;
        vqe_node_set_opa(c->halo, 255);
    }
    else {
        c->face->style.gradient = false;
        c->face->style.bg = t->surface_lo;
        c->face->style.bg_opa = 255;
        c->face->style.border = t->dark ? t->track : t->faint;
        c->face->style.border_opa = t->dark ? 255 : 210;
        c->face->style.border_w = 2;
        c->face->style.radius = 18;
        vqe_node_set_opa(c->halo, 0);
    }
    (void)t;
}

static void toggle_shim(vqe_node_t * n, void * user)
{
    (void)n;
    amber__toggle_core_t * c = (amber__toggle_core_t *)user;
    if(!c || !c->root) return;
    c->root->flags ^= VQE_FLAG_CHECKED;
    toggle_apply(c);
    if(c->cb) c->cb((c->root->flags & VQE_FLAG_CHECKED) ? 1 : 0, c->user);
}

amber_toggle_t amber_toggle(vqe_node_t * parent, bool on)
{
    amber_toggle_t tg;
    memset(&tg, 0, sizeof(tg));
    if(!parent) return tg;
    const amber_theme_t * t = amber_theme();
    const int32_t sz = AMBER_TOGGLE_SIZE;

    tg.root = make_clickable(parent, sz, sz, 4);
    if(!tg.root) return tg;

    amber__toggle_core_t * c = (amber__toggle_core_t *)calloc(1, sizeof(*c));
    if(!c) return tg;
    tg.core = c;
    c->root = tg.root;

    tg.halo = amber__abs(tg.root, -8, -8, sz + 16, sz + 16);
    tg.halo->style.radius = 26;
    tg.halo->style.bg = t->accent;
    tg.halo->style.bg_opa = t->glow_opa;
    c->halo = tg.halo;

    tg.face = amber__abs(tg.root, 0, 0, sz, sz);
    tg.face->style.radius = t->tile_radius;
    c->face = tg.face;

    if(on) tg.root->flags |= VQE_FLAG_CHECKED;
    toggle_apply(c);
    vqe_node_set_tap(tg.root, toggle_shim, c);
    return tg;
}

static bool toggle_flag(const amber_toggle_t * t)
{
    return t && t->root && (t->root->flags & VQE_FLAG_CHECKED) != 0;
}

void amber_toggle_set(amber_toggle_t * t, bool on)
{
    if(!t || !t->root || !t->core) return;
    if(on) t->root->flags |= VQE_FLAG_CHECKED;
    else   t->root->flags &= ~VQE_FLAG_CHECKED;
    toggle_apply((amber__toggle_core_t *)t->core);
}

bool amber_toggle_is_on(const amber_toggle_t * t)
{
    return toggle_flag(t);
}

void amber_toggle_on_change(amber_toggle_t * t, amber_value_cb_t cb, void * user)
{
    if(!t || !t->core) return;
    amber__toggle_core_t * c = (amber__toggle_core_t *)t->core;
    c->cb = cb;
    c->user = user;
}

/*============================================================================
 * 10. PILL
 *===========================================================================*/

amber_pill_t amber_pill(vqe_node_t * parent, const char * label,
                        amber_pill_variant_t variant, int32_t w, int32_t h)
{
    amber_pill_t p;
    memset(&p, 0, sizeof(p));
    if(!parent || w < 20 || h < 16) return p;
    const amber_theme_t * t = amber_theme();
    p.variant = variant;

    p.root = make_clickable(parent, w, h, 4);
    if(!p.root) return p;

    /* halo behind everything */
    p.halo = amber__abs(p.root, -4, -4, w + 8, h + 8);
    p.halo->style.radius = (int16_t)((h + 8) / 2);
    p.halo->style.bg = t->accent;
    p.halo->style.bg_opa = variant == AMBER_PILL_GLOW ? t->glow_opa : 0;

    p.face = amber__abs(p.root, 0, 0, w, h);
    p.face->style.radius = (int16_t)(h / 2);

    vqe_color_t ink = t->text;
    switch(variant) {
    case AMBER_PILL_OUTLINE:
        p.face->style.bg_opa = 0;
        p.face->style.border = t->stroke;
        p.face->style.border_opa = 255;
        p.face->style.border_w = 2;
        ink = t->accent_ink;
        break;
    case AMBER_PILL_FILL:
        p.face->style.bg_opa = 255;
        amber__grad(p.face, t->accent, t->accent_lo);
        ink = t->on_accent;
        break;
    case AMBER_PILL_GLOW:
    default:
        p.face->style.bg_opa = 255;
        amber__grad(p.face, t->accent_hi, t->accent);
        ink = t->on_accent;
        break;
    }

    if(label && *label) {
        vqe_font_t * f = amber_font(14);
        p.label = vqe_label(p.root, label, f, ink);
        if(p.label) {
            p.label->style.w = w;
            p.label->style.wrap = false;
            p.label->style.text_align = VQE_TEXT_CENTER;
            int32_t lh = vqe_font_line_height(f);
            vqe_node_set_pos(p.label, 0, (int16_t)((h - lh) / 2 - 1));
        }
    }
    return p;
}

void amber_pill_set_label(amber_pill_t * p, const char * label)
{
    if(!p || !p->label) return;
    vqe_node_set_text(p->label, label ? label : "");
}

void amber_pill_on_tap(amber_pill_t * p, amber_tap_cb_t cb, void * user)
{
    if(!p || !p->root) return;
    bind_tap(p->root, cb, user);
}

/*============================================================================
 * 11. BLOB
 *===========================================================================*/

amber_blob_t amber_blob(vqe_node_t * parent, int32_t w, amber_icon_t icon)
{
    amber_blob_t b;
    memset(&b, 0, sizeof(b));
    if(!parent || w < 80) return b;
    const amber_theme_t * t = amber_theme();

    b.root = vqe_node_new(parent);
    if(!b.root) return b;
    b.root->style.w = w;
    b.root->style.h = 48;

    b.halo = amber__abs(b.root, 2, 2, 44, 44);
    b.halo->style.radius = 22;
    b.halo->style.bg = t->accent;
    b.halo->style.bg_opa = t->glow_opa;

    b.face = amber__abs(b.root, 4, 4, 40, 40);
    b.face->style.radius = 20;
    amber__grad(b.face, t->accent_hi, t->accent);
    b.face->style.bg_opa = 255;

    const int32_t gpx = 22;
    b.glyph = amber_icon(b.root, icon, gpx, t->on_accent);
    if(b.glyph) vqe_node_set_pos(b.glyph, (int16_t)(4 + (40 - gpx) / 2),
                                 (int16_t)(4 + (40 - gpx) / 2));

    int32_t tx = 56;
    int32_t tw = w - tx - 4;
    b.track = amber__abs(b.root, tx, 12, tw, 24);
    b.track->style.radius = 12;
    b.track->style.bg_opa = 0;
    b.track->style.border = t->track;
    b.track->style.border_opa = 255;
    b.track->style.border_w = 2;
    return b;
}

/*============================================================================
 * 12. TILE
 *===========================================================================*/

amber_tile_t amber_tile(vqe_node_t * parent, int32_t size, amber_icon_t icon,
                        amber_tile_variant_t variant)
{
    amber_tile_t tl;
    memset(&tl, 0, sizeof(tl));
    if(!parent || size < 24) return tl;
    const amber_theme_t * t = amber_theme();
    tl.variant = variant;

    bool round  = variant == AMBER_TILE_ROUND
                  || variant == AMBER_TILE_ROUND_OUTLINE;
    bool lit    = variant == AMBER_TILE_SOLID || variant == AMBER_TILE_ROUND;
    bool glow   = lit || variant == AMBER_TILE_RIM;

    int16_t r = round ? (int16_t)(size / 2)
                      : (int16_t)(t->tile_radius * size / 56);
    if(r < 6) r = 6;

    tl.root = make_clickable(parent, size, size, 4);
    if(!tl.root) return tl;

    tl.halo = amber__abs(tl.root, -6, -6, size + 12, size + 12);
    tl.halo->style.radius = (int16_t)(r + 6);
    tl.halo->style.bg = t->accent;
    tl.halo->style.bg_opa = glow ? (uint8_t)(variant == AMBER_TILE_RIM
                                             ? t->glow_opa * 2 / 3
                                             : t->glow_opa) : 0;

    tl.face = amber__abs(tl.root, 0, 0, size, size);
    tl.face->style.radius = r;

    vqe_color_t ink = t->on_accent;
    switch(variant) {
    case AMBER_TILE_SOLID:
    case AMBER_TILE_ROUND:
        tl.face->style.bg_opa = 255;
        amber__grad(tl.face, t->accent_hi, t->accent);
        ink = t->on_accent;
        break;
    case AMBER_TILE_OUTLINE:
        tl.face->style.bg_opa = 0;
        tl.face->style.border = t->dark ? t->track : t->faint;
        tl.face->style.border_opa = t->dark ? 255 : 210;
        tl.face->style.border_w = 2;
        ink = t->muted;
        break;
    case AMBER_TILE_RIM:
        tl.face->style.bg_opa = 255;
        amber__grad(tl.face, t->surface_hi, t->surface);
        tl.face->style.border = t->accent;
        tl.face->style.border_opa = 255;
        tl.face->style.border_w = 3;
        ink = t->dark ? t->accent : t->accent_ink;
        break;
    case AMBER_TILE_ROUND_OUTLINE:
    default:
        tl.face->style.bg_opa = 0;
        tl.face->style.border = t->stroke;
        tl.face->style.border_opa = 255;
        tl.face->style.border_w = 2;
        ink = t->accent_ink;
        break;
    }

    const int32_t gpx = size * 38 / 100;
    tl.glyph = amber_icon(tl.root, icon, gpx, ink);
    if(tl.glyph) vqe_node_set_pos(tl.glyph, (int16_t)((size - gpx) / 2),
                                  (int16_t)((size - gpx) / 2));
    return tl;
}

void amber_tile_on_tap(amber_tile_t * t, amber_tap_cb_t cb, void * user)
{
    if(!t || !t->root) return;
    bind_tap(t->root, cb, user);
}

/*============================================================================
 * 13. ROW
 *===========================================================================*/

amber_row_t amber_row(vqe_node_t * parent, int32_t w, const char * title,
                      const char * detail, const char * value)
{
    amber_row_t r;
    memset(&r, 0, sizeof(r));
    if(!parent || w < 120) return r;
    const amber_theme_t * t = amber_theme();

    r.root = vqe_node_new(parent);
    if(!r.root) return r;
    r.root->style.w = w;
    r.root->style.h = 64;
    r.root->style.pad_left = 10;
    r.root->style.pad_right = 10;
    vqe_node_set_flow(r.root, VQE_FLOW_ROW, VQE_ALIGN_START,
                      VQE_ALIGN_CENTER, 14);

    r.lead = vqe_node_new(r.root);
    if(r.lead) {
        r.lead->style.w = 44;
        r.lead->style.h = 14;
        r.lead->style.radius = 7;
        amber__grad(r.lead, t->accent_hi, t->accent);
        r.lead->style.bg_opa = 255;
    }

    vqe_node_t * col = vqe_node_new(r.root);
    if(col) {
        col->style.grow = true;
        vqe_node_set_flow(col, VQE_FLOW_COLUMN, VQE_ALIGN_CENTER,
                          VQE_ALIGN_START, 4);
        r.title = vqe_label(col, title ? title : "", amber_font(15), t->text);
        if(r.title) r.title->style.wrap = false;
        if(detail && *detail) {
            r.detail = vqe_label(col, detail, amber_font(12), t->muted);
            if(r.detail) r.detail->style.wrap = false;
        }
    }

    if(value && *value) {
        r.trail = vqe_label(r.root, value, amber_font(15), t->accent_ink);
        if(r.trail) r.trail->style.wrap = false;
    }
    return r;
}
