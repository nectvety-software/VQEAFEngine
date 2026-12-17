/**
 * @file amber.c
 * @brief AMBER core: themes, font, path geometry, glyphs, shared helpers.
 */

#include "amber_internal.h"
#include "qeaf/qeaf.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define AMBER_PI 3.14159265358979f

/*============================================================================
 * THEME
 *===========================================================================*/

static amber_theme_t s_theme;
static bool          s_theme_set;

amber_theme_t amber_theme_dark(void)
{
    amber_theme_t t;
    memset(&t, 0, sizeof(t));
    t.dark       = true;
    t.canvas     = vqe_hex(0x181818);
    t.surface    = vqe_hex(0x1f1f26);
    t.surface_hi = vqe_hex(0x2b2b35);
    t.surface_lo = vqe_hex(0x141418);
    t.text       = vqe_hex(0xf4eee2);
    t.muted      = vqe_hex(0xbdb4a6);
    t.faint      = vqe_hex(0x77726c);
    t.border     = vqe_hex(0x3a3a45);

    t.track      = vqe_hex(0x4c4c5a);
    t.accent     = vqe_hex(0xf8b848);
    t.accent_hi  = vqe_hex(0xffd47f);
    t.accent_lo  = vqe_hex(0xc9842e);
    t.on_accent  = vqe_hex(0x241705);
    t.accent_ink = vqe_hex(0xf8c870);
    t.stroke     = vqe_hex(0xf8b848);

    t.positive   = vqe_hex(0x8fd47a);
    t.caution    = vqe_hex(0xf8b848);
    t.negative   = vqe_hex(0xff7263);

    t.radius      = 28;
    t.tile_radius = 18;
    t.glow_opa    = 64;
    return t;
}

amber_theme_t amber_theme_light(void)
{
    amber_theme_t t;
    memset(&t, 0, sizeof(t));
    t.dark       = false;
    t.canvas     = vqe_hex(0xf8e8d8);
    t.surface    = vqe_hex(0xfdf6ec);
    t.surface_hi = vqe_hex(0xfffbf4);
    t.surface_lo = vqe_hex(0xecdcc9);
    t.text       = vqe_hex(0x483828);
    t.muted      = vqe_hex(0x6b5847);
    t.faint      = vqe_hex(0x9c8672);
    t.border     = vqe_hex(0xe0cfbb);

    t.track      = vqe_hex(0xe2d1be);
    t.accent     = vqe_hex(0xf8b848);
    t.accent_hi  = vqe_hex(0xffd47f);
    t.accent_lo  = vqe_hex(0xe09a3a);
    t.on_accent  = vqe_hex(0x352204);
    t.accent_ink = vqe_hex(0x9a5b10);
    t.stroke     = vqe_hex(0xdf9c3c);

    t.positive   = vqe_hex(0x4f9448);
    t.caution    = vqe_hex(0xc27a1c);
    t.negative   = vqe_hex(0xc9503f);

    t.radius      = 28;
    t.tile_radius = 18;
    t.glow_opa    = 80;
    return t;
}

void amber_theme_use(const amber_theme_t * theme)
{
    if(!theme) return;
    s_theme = *theme;
    s_theme_set = true;
}

const amber_theme_t *amber_theme(void)
{
    if(!s_theme_set) {
        s_theme = amber_theme_dark();
        s_theme_set = true;
    }
    return &s_theme;
}

vqe_font_t *amber_font(int px)
{
    return qeaf_font(px);
}

void amber_font_dir(const char * dir)
{
    qeaf_font_dir(dir);
}

/*============================================================================
 * GEOMETRY
 *===========================================================================*/

void amber__pt(float cx, float cy, float r, float deg, float * x, float * y)
{
    float a = deg * AMBER_PI / 180.0f;
    if(x) *x = cx + r * sinf(a);
    if(y) *y = cy - r * cosf(a);
}

/** Append a circular arc; the current point must sit at angle @p a0. */
static void arc_to(vqe_path_t * p, float cx, float cy, float r,
                   float a0, float a1)
{
    float da = a1 - a0;
    if(fabsf(da) < 0.01f) return;
    int segs = (int)ceilf(fabsf(da) / 45.0f);
    if(segs < 1) segs = 1;
    float step = da / (float)segs;
    float k = 4.0f / 3.0f * tanf((step * AMBER_PI / 180.0f) / 4.0f);

    for(int i = 0; i < segs; i++) {
        float s = a0 + step * (float)i;
        float e = s + step;
        float sx, sy, ex, ey;
        amber__pt(cx, cy, r, s, &sx, &sy);
        amber__pt(cx, cy, r, e, &ex, &ey);
        float ts = s * AMBER_PI / 180.0f;
        float te = e * AMBER_PI / 180.0f;
        /* d/dangle of (sin, -cos) is (cos, -sin) */
        float c1x = sx + k * r * cosf(ts);
        float c1y = sy - k * r * sinf(ts);
        float c2x = ex - k * r * cosf(te);
        float c2y = ey + k * r * sinf(te);
        vqe_path_cubic_to(p, c1x, c1y, c2x, c2y, ex, ey);
    }
}

void amber__circle(vqe_path_t * p, float cx, float cy, float r)
{
    float x0, y0;
    amber__pt(cx, cy, r, 0.0f, &x0, &y0);
    vqe_path_move_to(p, x0, y0);
    arc_to(p, cx, cy, r, 0.0f, 360.0f);
    vqe_path_close(p);
}

void amber__donut(vqe_path_t * p, float cx, float cy, float r_out, float r_in)
{
    amber__circle(p, cx, cy, r_out);
    if(r_in > 0.0f) amber__circle(p, cx, cy, r_in);
}

void amber__sector(vqe_path_t * p, float cx, float cy, float r_out,
                   float r_in, float a0, float a1)
{
    float x, y;
    amber__pt(cx, cy, r_out, a0, &x, &y);
    vqe_path_move_to(p, x, y);
    arc_to(p, cx, cy, r_out, a0, a1);
    amber__pt(cx, cy, r_in, a1, &x, &y);
    vqe_path_line_to(p, x, y);
    arc_to(p, cx, cy, r_in, a1, a0);
    vqe_path_close(p);
}

static void ngon(vqe_path_t * p, float cx, float cy, float r, int n)
{
    for(int i = 0; i < n; i++) {
        float a = 360.0f * (float)i / (float)n;
        float x, y;
        amber__pt(cx, cy, r, a, &x, &y);
        if(i == 0) vqe_path_move_to(p, x, y);
        else       vqe_path_line_to(p, x, y);
    }
    vqe_path_close(p);
}

void amber__dots(vqe_path_t * p, float cx, float cy, float r, float a0,
                 float a1, int count, float dot_r)
{
    if(count < 1) return;
    for(int i = 0; i < count; i++) {
        float a = count == 1 ? (a0 + a1) / 2.0f
                             : a0 + (a1 - a0) * (float)i / (float)(count - 1);
        float x, y;
        amber__pt(cx, cy, r, a, &x, &y);
        ngon(p, x, y, dot_r, 8);
    }
}

void amber__round_rect(vqe_path_t * p, float x, float y, float w, float h,
                       float r)
{
    if(w <= 0.0f || h <= 0.0f) return;
    if(r > w / 2.0f) r = w / 2.0f;
    if(r > h / 2.0f) r = h / 2.0f;
    if(r < 0.0f) r = 0.0f;

    const int steps = 4;   /* 22.5 degrees per corner step */
    vqe_path_move_to(p, x + r, y);
    vqe_path_line_to(p, x + w - r, y);
    for(int i = 1; i <= steps; i++) {
        float a = 90.0f * (float)i / (float)steps;
        float px, py;
        amber__pt(x + w - r, y + r, r, a, &px, &py);
        vqe_path_line_to(p, px, py);
    }
    vqe_path_line_to(p, x + w, y + h - r);
    for(int i = 1; i <= steps; i++) {
        float a = 90.0f + 90.0f * (float)i / (float)steps;
        float px, py;
        amber__pt(x + w - r, y + h - r, r, a, &px, &py);
        vqe_path_line_to(p, px, py);
    }
    vqe_path_line_to(p, x + r, y + h);
    for(int i = 1; i <= steps; i++) {
        float a = 180.0f + 90.0f * (float)i / (float)steps;
        float px, py;
        amber__pt(x + r, y + h - r, r, a, &px, &py);
        vqe_path_line_to(p, px, py);
    }
    vqe_path_line_to(p, x, y + r);
    for(int i = 1; i <= steps; i++) {
        float a = 270.0f + 90.0f * (float)i / (float)steps;
        float px, py;
        amber__pt(x + r, y + r, r, a, &px, &py);
        vqe_path_line_to(p, px, py);
    }
    vqe_path_close(p);
}

/*============================================================================
 * NODES
 *===========================================================================*/

vqe_node_t *amber__abs(vqe_node_t * parent, int32_t x, int32_t y,
                       int32_t w, int32_t h)
{
    vqe_node_t * n = vqe_node_new(parent);
    if(!n) return NULL;
    n->style.w = w;
    n->style.h = h;
    vqe_node_set_pos(n, (int16_t)x, (int16_t)y);
    return n;
}

vqe_node_t *amber__path(vqe_node_t * parent, vqe_path_t * path,
                        int32_t vw, int32_t vh,
                        int32_t x, int32_t y, int32_t w, int32_t h,
                        vqe_color_t tint)
{
    if(!path) return NULL;
    vqe_node_t * n = vqe_path_node(parent, path, vw, vh, tint);
    if(!n) {
        vqe_path_free(path);
        return NULL;
    }
    n->style.w = w;
    n->style.h = h;
    vqe_node_set_pos(n, (int16_t)x, (int16_t)y);
    return n;
}

void amber__grad(vqe_node_t * n, vqe_color_t top, vqe_color_t bottom)
{
    if(!n) return;
    n->style.bg = top;
    n->style.bg2 = bottom;
    n->style.gradient = true;
}

/*============================================================================
 * ICONS
 *===========================================================================*/

vqe_path_t *amber__icon_path(amber_icon_t icon)
{
    vqe_path_t * p = vqe_path_new();
    if(!p) return NULL;

    switch(icon) {
    case AMBER_ICON_DOT:
        amber__circle(p, 12.0f, 12.0f, 6.6f);
        break;
    case AMBER_ICON_RECORD:
        /* outer ring with a hole, plus a centre dot (three contours:
         * ring band = 1 crossing, hole centre + dot = 3 crossings -> filled) */
        amber__circle(p, 12.0f, 12.0f, 9.6f);
        amber__circle(p, 12.0f, 12.0f, 6.2f);
        amber__circle(p, 12.0f, 12.0f, 3.0f);
        break;
    case AMBER_ICON_PLAY:
        vqe_path_parse(p, "M 7.6 4.4 L 19.4 12 L 7.6 19.6 Z");
        break;
    case AMBER_ICON_PAUSE:
        amber__round_rect(p, 6.4f, 4.8f, 3.8f, 14.4f, 1.7f);
        amber__round_rect(p, 13.8f, 4.8f, 3.8f, 14.4f, 1.7f);
        break;
    case AMBER_ICON_HEART:
        vqe_path_parse(p, "M 12 20.6 C 4.8 15.2 2.6 10.2 6.1 7.2 "
                          "C 8.6 5.1 11.2 6.3 12 8.7 "
                          "C 12.8 6.3 15.4 5.1 17.9 7.2 "
                          "C 21.4 10.2 19.2 15.2 12 20.6 Z");
        break;
    case AMBER_ICON_BUBBLE:
        vqe_path_parse(p, "M 7 4.2 H 17 Q 20.8 4.2 20.8 8 V 11.4 "
                          "Q 20.8 15.2 17 15.2 H 16 V 19.8 L 10.6 15.2 H 7 "
                          "Q 3.2 15.2 3.2 11.4 V 8 Q 3.2 4.2 7 4.2 Z");
        break;
    case AMBER_ICON_POINTER:
        vqe_path_parse(p, "M 21.2 2.8 L 3.1 10.4 L 9.9 13.1 L 12.6 19.9 Z");
        break;
    case AMBER_ICON_CHECK:
        vqe_path_parse(p, "M 9.2 16.4 L 4.6 11.8 L 2.6 13.8 L 9.2 20.4 "
                          "L 21.4 8.2 L 19.4 6.2 Z");
        break;
    case AMBER_ICON_PLUS:
        vqe_path_parse(p, "M 9 2.4 H 15 V 9 H 21.6 V 15 H 15 V 21.6 H 9 "
                          "V 15 H 2.4 V 9 H 9 Z");
        break;
    default:
        break;
    }
    return p;
}

vqe_node_t *amber_icon(vqe_node_t * parent, amber_icon_t icon, int32_t px,
                       vqe_color_t ink)
{
    if(!parent || icon <= AMBER_ICON_NONE || icon >= AMBER_ICON_COUNT
       || px <= 0)
        return NULL;
    vqe_path_t * p = amber__icon_path(icon);
    if(!p) return NULL;
    vqe_node_t * n = vqe_path_node(parent, p, 24, 24, ink);
    if(!n) {
        vqe_path_free(p);
        return NULL;
    }
    n->style.w = px;
    n->style.h = px;
    return n;
}

/*============================================================================
 * GAUGE ARCS
 *===========================================================================*/

void amber__gauge_arc(amber__gauge_t * g, int32_t start, int32_t sweep,
                      int32_t value)
{
    if(!g || !g->arc) return;
    const amber_theme_t * t = amber_theme();
    int32_t v = value < 0 ? 0 : value > 100 ? 100 : value;
    float frac = (float)v / 100.0f;

    vqe_path_t * ap = vqe_path_new();
    if(!ap) return;

    bool full = frac >= 0.9995f;
    if(frac <= 0.0005f) {
        /* Empty: one point, no contour, nothing is drawn. */
        vqe_path_move_to(ap, 0.0f, 0.0f);
    }
    else if(full) {
        amber__donut(ap, g->cx, g->cy, g->r_out, g->r_in);
    }
    else {
        amber__sector(ap, g->cx, g->cy, g->r_out, g->r_in,
                      (float)start, (float)start + (float)sweep * frac);
    }
    vqe_node_set_path(g->arc, ap, g->vw, g->vh);
    amber__grad(g->arc, t->accent_hi, t->accent_lo);
    vqe_node_set_opa(g->arc, frac <= 0.0005f ? 0 : 255);

    bool caps = frac > 0.0005f && !full;
    float rm = (g->r_out + g->r_in) / 2.0f;
    int32_t d = g->cap_d;
    if(d < 2) d = 2;
    float hr = (float)d / 2.0f;

    vqe_node_t * cn[2] = { g->cap0, g->cap1 };
    float ang[2] = { (float)start, (float)start + (float)sweep * frac };

    for(int i = 0; i < 2; i++) {
        if(!cn[i]) continue;
        if(!caps) {
            vqe_node_set_opa(cn[i], 0);
            continue;
        }
        float px, py;
        amber__pt(g->cx, g->cy, rm, ang[i], &px, &py);

        vqe_path_t * cp = vqe_path_new();
        if(!cp) continue;
        amber__circle(cp, hr, hr, hr - 0.15f);
        vqe_node_set_path(cn[i], cp, d, d);
        vqe_node_set_pos(cn[i], (int16_t)floorf(px - hr + 0.5f),
                         (int16_t)floorf(py - hr + 0.5f));
        vqe_node_set_opa(cn[i], 255);

        /* Colour the cap like the sweep gradient at that height. */
        float ty = py / (float)(g->vh > 0 ? g->vh : 1);
        if(ty < 0.0f) ty = 0.0f;
        if(ty > 1.0f) ty = 1.0f;
        cn[i]->style.bg = vqe_mix(t->accent_hi, t->accent_lo,
                                  (uint8_t)(ty * 255.0f));
    }
}
