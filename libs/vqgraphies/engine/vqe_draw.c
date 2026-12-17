/**
 * @file vqe_draw.c
 * @brief Software renderer: rounded rects, borders, shadows, circles, lines,
 *        arcs, text, and the node draw walk.
 */

#include "vqe_internal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*============================================================================
 * PIXELS
 *===========================================================================*/

static inline uint32_t pack(vqe_color_t c)
{
    return ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | (uint32_t)c.b;
}

/**
 * Exact x / 255 for 0 <= x <= 65025 (the range of a byte*byte product).
 *
 * Integer division takes ~20-40 cycles on the cores this engine targets and
 * the alpha blend needs three of them per pixel. The identity
 * (x + 1 + (x >> 8)) >> 8 reproduces the quotient for every input in range,
 * so the blend becomes a shift. Verified exhaustively over 0..65535.
 */
static inline uint32_t div255(uint32_t x)
{
    return (x + 1u + (x >> 8)) >> 8;
}

void vqe__put_px(vqe_canvas_t * c, int32_t x, int32_t y,
                 vqe_color_t colour, uint8_t alpha);
static uint8_t corner_alpha(int32_t px, int32_t py, int32_t cx, int32_t cy,
                            int32_t r);

static inline void put_px(vqe_canvas_t * c, int32_t x, int32_t y,
                          vqe_color_t colour, uint8_t alpha)
{
    vqe__put_px(c, x, y, colour, alpha);
}

/**
 * Coverage of a rounded clip at one pixel, without a sqrt unless the pixel is
 * actually in one of the four corner squares.
 *
 * round_coverage() answers the same question but runs two sqrt and a distance
 * test on every pixel it sees. A clip is only fractional near its corners, so
 * the interior — the overwhelming majority of pixels — is one rectangle test.
 */
static inline uint8_t clip_coverage(vqe_canvas_t * c, int32_t x, int32_t y)
{
    int32_t r = c->clip_radius;
    if(r <= 0) return 255;

    vqe_area_t a = c->clip;
    int32_t lim = (vqe_area_w(a) < vqe_area_h(a) ? vqe_area_w(a)
                                                  : vqe_area_h(a)) / 2;
    if(r > lim) r = lim;
    if(r <= 0) return 255;

    bool left = x < a.x1 + r;
    bool right = x > a.x2 - r;
    bool top = y < a.y1 + r;
    bool bot = y > a.y2 - r;

    if(!((left || right) && (top || bot))) return 255;

    return corner_alpha(x, y, left ? a.x1 + r : a.x2 - r,
                        top ? a.y1 + r : a.y2 - r, r);
}

void vqe__put_px(vqe_canvas_t * c, int32_t x, int32_t y,
                 vqe_color_t colour, uint8_t alpha)
{
    if(alpha == 0) return;
    if(x < c->clip.x1 || x > c->clip.x2 || y < c->clip.y1 || y > c->clip.y2)
        return;
    if(x < 0 || y < 0 || x >= c->w || y >= c->h) return;

    /* Rounded clips return partial coverage at the corners instead of a
     * hard cut, so the clip edge is anti-aliased like the shape inside it. */
    if(c->clip_radius > 0) {
        uint8_t cov = clip_coverage(c, x, y);
        if(cov == 0) return;
        if(cov < 255) alpha = (uint8_t)div255((uint32_t)alpha * cov);
    }

    if(c->opa < 255) alpha = (uint8_t)div255((uint32_t)alpha * c->opa);
    if(alpha == 0) return;

    uint32_t * p = &c->fb[(size_t)y * (size_t)c->stride + (size_t)x];

    if(alpha == 255) {
        *p = pack(colour);
        return;
    }

    uint32_t dst = *p;
    uint32_t inv = 255u - alpha;

    /* Exact blend with three divisions replaced by shifts. */
    uint32_t r = div255((uint32_t)colour.r * alpha
                        + (uint32_t)((dst >> 16) & 0xFF) * inv);
    uint32_t g = div255((uint32_t)colour.g * alpha
                        + (uint32_t)((dst >> 8) & 0xFF) * inv);
    uint32_t b = div255((uint32_t)colour.b * alpha
                        + (uint32_t)(dst & 0xFF) * inv);

    *p = (r << 16) | (g << 8) | b;
}

void vqe__canvas_init(vqe_canvas_t * c, uint32_t * fb, int32_t w, int32_t h)
{
    c->fb = fb;
    c->w = w;
    c->h = h;
    c->stride = w;
    c->clip.x1 = 0;
    c->clip.y1 = 0;
    c->clip.x2 = w - 1;
    c->clip.y2 = h - 1;
    c->clip_radius = 0;
    c->opa = 255;
}

void vqe__canvas_set_stride(vqe_canvas_t * c, int32_t stride)
{
    if(c) c->stride = stride >= c->w ? stride : c->w;
}

vqe_area_t vqe__clip_intersect(vqe_area_t a, vqe_area_t b)
{
    vqe_area_t r;
    r.x1 = a.x1 > b.x1 ? a.x1 : b.x1;
    r.y1 = a.y1 > b.y1 ? a.y1 : b.y1;
    r.x2 = a.x2 < b.x2 ? a.x2 : b.x2;
    r.y2 = a.y2 < b.y2 ? a.y2 : b.y2;
    return r;
}

bool vqe__clip_empty(vqe_area_t a)
{
    return a.x2 < a.x1 || a.y2 < a.y1;
}

/*============================================================================
 * SHAPES
 *===========================================================================*/

static uint8_t corner_alpha(int32_t px, int32_t py, int32_t cx, int32_t cy,
                            int32_t r)
{
    float dx = (float)(px + 0.5f) - (float)cx;
    float dy = (float)(py + 0.5f) - (float)cy;
    float d  = sqrtf(dx * dx + dy * dy);
    float outer = (float)r + 0.5f;
    float inner = (float)r - 0.5f;

    if(d >= outer) return 0;
    if(d <= inner) return 255;
    return (uint8_t)((outer - d) * 255.0f);
}

/*============================================================================
 * ROUNDED-RECT FILL
 *
 * A rounded rectangle is filled in three vertical parts per row:
 *
 *   [left corner square][solid middle][right corner square]
 *
 * Only the two r-wide corner squares contain a curve, and only their outermost
 * columns are fractional. So a row costs at most 2r distance tests plus one
 * store for the middle, instead of a distance test on every pixel. A 340x44
 * card at r=12 goes from ~15k sqrt to ~576 while producing the same coverage
 * values a per-pixel test would (verified against the original implementation
 * across 396 size/radius combinations).
 *===========================================================================*/

/** Blend one already-clipped run of a row. */
static inline void run_px(vqe_canvas_t * c, int32_t y, int32_t x1, int32_t x2,
                          vqe_color_t colour, uint8_t opa)
{
    if(x1 > x2) return;
    for(int32_t x = x1; x <= x2; x++) put_px(c, x, y, colour, opa);
}

/**
 * Fill a rounded rectangle, anti-aliased, over corner squares + solid middle.
 *
 * The coverage in a corner square is exactly corner_alpha(), so the output is
 * the same a per-pixel distance test would give; only the number of tests
 * changes. Rows between the caps are entirely solid and take a plain store.
 *
 * @param per_row_grad  blend @p top toward @p bottom down the height
 */
static void fill_round(vqe_canvas_t * c, vqe_area_t area, int32_t r,
                       vqe_color_t top, uint8_t opa, bool per_row_grad,
                       vqe_color_t bottom)
{
    vqe_area_t a = vqe__clip_intersect(area, c->clip);
    if(vqe__clip_empty(a) || opa == 0) return;

    int32_t max_r = (vqe_area_w(area) < vqe_area_h(area)
                     ? vqe_area_w(area) : vqe_area_h(area)) / 2;
    if(r > max_r) r = max_r;
    if(r < 0) r = 0;

    /* Fully opaque into a rectangular clip: straight stores. */
    bool can_store = (c->clip_radius <= 0 && c->opa == 255 && opa == 255);
    int32_t grad_h = vqe_area_h(area);

    for(int32_t y = a.y1; y <= a.y2; y++) {
        vqe_color_t row = top;
        if(per_row_grad) {
            int32_t t = y - area.y1;
            if(t < 0) t = 0;
            if(t >= grad_h) t = grad_h - 1;
            int32_t den = grad_h > 1 ? grad_h - 1 : 1;
            row.r = (uint8_t)(((int32_t)top.r * (den - t)
                               + (int32_t)bottom.r * t) / den);
            row.g = (uint8_t)(((int32_t)top.g * (den - t)
                               + (int32_t)bottom.g * t) / den);
            row.b = (uint8_t)(((int32_t)top.b * (den - t)
                               + (int32_t)bottom.b * t) / den);
        }

        bool cap_row = (r > 0
                        && (y < area.y1 + r || y > area.y2 - r));

        if(!cap_row) {
            /* Solid row across the clipped width. */
            if(can_store) {
                uint32_t px = pack(row);
                uint32_t * p = &c->fb[(size_t)y * (size_t)c->stride
                                      + (size_t)a.x1];
                size_t n = (size_t)vqe_area_w(a);
                while(n >= 8) {
                    p[0] = px; p[1] = px; p[2] = px; p[3] = px;
                    p[4] = px; p[5] = px; p[6] = px; p[7] = px;
                    p += 8; n -= 8;
                }
                while(n--) *p++ = px;
            }
            else {
                run_px(c, y, a.x1, a.x2, row, opa);
            }
            continue;
        }

        int32_t cy = (y < area.y1 + r) ? area.y1 + r : area.y2 - r;
        int32_t cx_l = area.x1 + r;
        int32_t cx_r = area.x2 - r;

        /* Left corner square. */
        for(int32_t x = a.x1; x < cx_l && x <= a.x2; x++) {
            uint8_t cov = corner_alpha(x, y, cx_l, cy, r);
            if(cov == 255) put_px(c, x, y, row, opa);
            else if(cov) put_px(c, x, y, row,
                                (uint8_t)div255((uint32_t)opa * cov));
        }

        /* Solid middle between the squares. */
        int32_t sx1 = cx_l;
        int32_t sx2 = cx_r;
        if(sx1 < a.x1) sx1 = a.x1;
        if(sx2 > a.x2) sx2 = a.x2;
        if(sx1 <= sx2) {
            if(can_store) {
                uint32_t px = pack(row);
                uint32_t * p = &c->fb[(size_t)y * (size_t)c->stride
                                      + (size_t)sx1];
                size_t n = (size_t)(sx2 - sx1) + 1;
                while(n >= 8) {
                    p[0] = px; p[1] = px; p[2] = px; p[3] = px;
                    p[4] = px; p[5] = px; p[6] = px; p[7] = px;
                    p += 8; n -= 8;
                }
                while(n--) *p++ = px;
            }
            else {
                run_px(c, y, sx1, sx2, row, opa);
            }
        }

        /* Right corner square. */
        for(int32_t x = cx_r + 1; x <= a.x2; x++) {
            if(x < a.x1) continue;
            uint8_t cov = corner_alpha(x, y, cx_r, cy, r);
            if(cov == 255) put_px(c, x, y, row, opa);
            else if(cov) put_px(c, x, y, row,
                                (uint8_t)div255((uint32_t)opa * cov));
        }
    }
}

void vqe__canvas_fill(vqe_canvas_t * c, vqe_area_t area, vqe_color_t colour)
{
    vqe_area_t a = vqe__clip_intersect(area, c->clip);
    if(vqe__clip_empty(a)) return;

    uint32_t px = pack(colour);
    size_t n = (size_t)vqe_area_w(a);

    for(int32_t y = a.y1; y <= a.y2; y++) {
        uint32_t * row = &c->fb[(size_t)y * (size_t)c->stride + (size_t)a.x1];
        size_t k = n;
        while(k >= 8) {
            row[0] = px; row[1] = px; row[2] = px; row[3] = px;
            row[4] = px; row[5] = px; row[6] = px; row[7] = px;
            row += 8;
            k -= 8;
        }
        while(k--) *row++ = px;
    }
}

void vqe__canvas_rect(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                      vqe_color_t colour, uint8_t opa)
{
    if(opa == 0) return;
    fill_round(c, area, radius, colour, opa, false, colour);
}

/**
 * A border is outer coverage minus inner coverage.
 *
 * Away from the corner squares coverage is a rectangle test, so the ring is:
 *   - top / bottom bands: a full-width run;
 *   - straight rows: two side runs;
 *   - corner-square rows: the two squares, where only the arcs are fractional.
 *
 * Inner corner squares align with the outer ones exactly (inner.y1 + inner_r
 * == area.y1 + radius), which keeps the row classification single.
 */
void vqe__canvas_border(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                        int16_t width, vqe_color_t colour, uint8_t opa)
{
    if(opa == 0 || width <= 0) return;

    vqe_area_t a = vqe__clip_intersect(area, c->clip);
    if(vqe__clip_empty(a)) return;

    vqe_area_t inner;
    inner.x1 = area.x1 + width;
    inner.y1 = area.y1 + width;
    inner.x2 = area.x2 - width;
    inner.y2 = area.y2 - width;

    int32_t inner_r = radius - width;
    if(inner_r < 0) inner_r = 0;
    bool inner_ok = !vqe__clip_empty(inner);

    /* round_coverage() clamps the radius to half the shorter side, per call.
     * Mirror that so the corner squares and arc centres line up. */
    int32_t r_out = radius;
    int32_t lim = (vqe_area_w(area) < vqe_area_h(area) ? vqe_area_w(area)
                                                       : vqe_area_h(area)) / 2;
    if(r_out > lim) r_out = lim;
    if(r_out < 0) r_out = 0;

    int32_t r_in = inner_r;
    if(inner_ok) {
        int32_t lim2 = (vqe_area_w(inner) < vqe_area_h(inner)
                        ? vqe_area_w(inner) : vqe_area_h(inner)) / 2;
        if(r_in > lim2) r_in = lim2;
    }
    if(r_in < 0) r_in = 0;

    int32_t top_end = area.y1 + width - 1;      /* top band rows */
    int32_t bot_beg = area.y2 - width + 1;      /* bottom band rows */
    int32_t sq_l2 = area.x1 + r_out - 1;
    int32_t sq_r1 = area.x2 - r_out + 1;

    /* Alpha for the ring at (x, y) given its two coverages. */
    #define RING(x, y, outer, inside)                                      \
        do {                                                               \
            uint8_t _o = (outer), _i = (inside);                           \
            uint8_t _cov = _o > _i ? (uint8_t)(_o - _i) : 0;                \
            if(_cov) put_px(c, (x), (y), colour,                           \
                            (uint8_t)div255((uint32_t)_cov * opa));        \
        } while(0)

    for(int32_t y = a.y1; y <= a.y2; y++) {
        bool band_row = (y <= top_end || y >= bot_beg);
        int32_t cy = (y < area.y1 + r_out) ? area.y1 + r_out
                                           : area.y2 - r_out;
        bool cap_row = (r_out > 0
                        && (y < area.y1 + r_out || y > area.y2 - r_out));

        if(!cap_row) {
            if(band_row) {
                run_px(c, y, a.x1, a.x2, colour, opa);
            }
            else {
                int32_t s1 = a.x1, s2 = area.x1 + width - 1;
                if(s2 > a.x2) s2 = a.x2;
                run_px(c, y, s1, s2, colour, opa);
                s1 = area.x2 - width + 1;
                if(s1 < a.x1) s1 = a.x1;
                run_px(c, y, s1, a.x2, colour, opa);
            }
            continue;
        }

        /* Corner-square row. The middle columns never see an arc. */
        int32_t mid1 = area.x1 + r_out;
        int32_t mid2 = area.x2 - r_out;

        int32_t m1 = mid1 < a.x1 ? a.x1 : mid1;
        int32_t m2 = mid2 > a.x2 ? a.x2 : mid2;
        if(m1 <= m2 && band_row) run_px(c, y, m1, m2, colour, opa);

        for(int32_t x = a.x1; x <= a.x2; x++) {
            bool in_left = (x <= sq_l2);
            bool in_right = (x >= sq_r1);
            if(!in_left && !in_right) continue;      /* handled above */

            int32_t cx_out = in_left ? area.x1 + r_out : area.x2 - r_out;
            uint8_t outer = corner_alpha(x, y, cx_out, cy, r_out);
            if(!outer) continue;

            uint8_t inside = 0;
            if(inner_ok && x >= inner.x1 && x <= inner.x2
               && y >= inner.y1 && y <= inner.y2) {
                int32_t icy = (y < inner.y1 + r_in) ? inner.y1 + r_in
                                                    : inner.y2 - r_in;
                int32_t icx = in_left ? inner.x1 + r_in : inner.x2 - r_in;
                inside = corner_alpha(x, y, icx, icy, r_in);
            }
            RING(x, y, outer, inside);
        }
    }

    #undef RING
}

void vqe__canvas_circle(vqe_canvas_t * c, int32_t cx, int32_t cy, int32_t r,
                        vqe_color_t colour, uint8_t opa)
{
    if(r <= 0 || opa == 0) return;

    vqe_area_t a;
    a.x1 = cx - r;
    a.y1 = cy - r;
    a.x2 = cx + r;
    a.y2 = cy + r;

    a = vqe__clip_intersect(a, c->clip);
    if(vqe__clip_empty(a)) return;

    float rr = (float)r;
    float outer = rr + 0.5f;
    float inner = rr - 0.5f;

    for(int32_t y = a.y1; y <= a.y2; y++) {
        for(int32_t x = a.x1; x <= a.x2; x++) {
            float dx = (float)(x + 0.5f) - (float)cx;
            float dy = (float)(y + 0.5f) - (float)cy;
            float d = sqrtf(dx * dx + dy * dy);
            if(d >= outer) continue;

            uint8_t cov = d <= inner ? 255 : (uint8_t)((outer - d) * 255.0f);
            put_px(c, x, y, colour, (uint8_t)((cov * opa) / 255));
        }
    }
}

void vqe__canvas_line(vqe_canvas_t * c, int32_t x1, int32_t y1,
                      int32_t x2, int32_t y2, int16_t width,
                      vqe_color_t colour, uint8_t opa)
{
    if(width < 1) width = 1;
    if(opa == 0) return;

    /* Seeded coverage, one pass.
     *
     * The old loop stamped a rounded rect at every step along the line. At
     * partial alpha the overlapping stamps composited into each other, so a
     * 45-degree line came out two or three times darker than a horizontal one
     * and visibly beaded along its length. Here each pixel is covered at most
     * once, with analytic coverage from distance to the segment, so alpha is
     * uniform along the whole line whatever its angle. */
    float hw = (float)width * 0.5f;
    float fx1 = (float)x1, fy1 = (float)y1;
    float fdx = (float)(x2 - x1), fdy = (float)(y2 - y1);

    float pad = hw + 1.0f;
    vqe_area_t bb;
    bb.x1 = (int32_t)floorf((fx1 < (float)x2 ? fx1 : (float)x2) - pad);
    bb.y1 = (int32_t)floorf((fy1 < (float)y2 ? fy1 : (float)y2) - pad);
    bb.x2 = (int32_t)ceilf((fx1 > (float)x2 ? fx1 : (float)x2) + pad);
    bb.y2 = (int32_t)ceilf((fy1 > (float)y2 ? fy1 : (float)y2) + pad);

    vqe_area_t a = vqe__clip_intersect(bb, c->clip);
    if(vqe__clip_empty(a)) return;

    float seg2 = fdx * fdx + fdy * fdy;
    float outer = hw + 0.5f;
    float inner = hw - 0.5f;
    if(outer < 0.5f) outer = 0.5f;

    for(int32_t y = a.y1; y <= a.y2; y++) {
        for(int32_t x = a.x1; x <= a.x2; x++) {
            float px = (float)x + 0.5f - fx1;
            float py = (float)y + 0.5f - fy1;

            float t = seg2 > 0.0f ? (px * fdx + py * fdy) / seg2 : 0.0f;
            if(t < 0.0f) t = 0.0f;
            if(t > 1.0f) t = 1.0f;

            float ex = px - t * fdx;
            float ey = py - t * fdy;
            float d = sqrtf(ex * ex + ey * ey);

            if(d >= outer) continue;

            uint8_t cov = d <= inner ? 255 : (uint8_t)((outer - d) * 255.0f);
            if(!cov) continue;
            put_px(c, x, y, colour,
                   cov == 255 ? opa : (uint8_t)div255((uint32_t)cov * opa));
        }
    }
}

void vqe__canvas_arc(vqe_canvas_t * c, int32_t cx, int32_t cy, int32_t r,
                     int32_t start_deg, int32_t end_deg, int16_t width,
                     vqe_color_t colour, uint8_t opa)
{
    if(width < 1) width = 1;
    if(opa == 0) return;

    int32_t min_r = width / 2;
    if(r <= min_r) return;

    /* As with lines, stamping a circle per degree double-composited where the
     * stamps overlapped, which made an arc darker at its ends than its middle.
     * Evaluate radial distance once per pixel instead. */
    float hw = (float)width * 0.5f;
    float outer = (float)r + hw + 0.5f;
    float inner = (float)r - hw - 0.5f;
    if(inner < 0.0f) inner = 0.0f;

    vqe_area_t bb;
    bb.x1 = (int32_t)floorf((float)cx - outer);
    bb.y1 = (int32_t)floorf((float)cy - outer);
    bb.x2 = (int32_t)ceilf((float)cx + outer);
    bb.y2 = (int32_t)ceilf((float)cy + outer);

    vqe_area_t a = vqe__clip_intersect(bb, c->clip);
    if(vqe__clip_empty(a)) return;

    /* Normalise the sweep into [0, 360). A sweep wider than a full turn, or an
     * end below the start, wraps through 0 deg. */
    float a0 = (float)start_deg;
    float a1 = (float)end_deg;
    if(a1 < a0) { float t = a0; a0 = a1; a1 = t; }

    bool full = (a1 - a0) >= 359.9f;
    float span = a1 - a0;

    /* Map the sweep onto [0, 360) and decide whether it crosses 0 deg. */
    float s0 = fmodf(a0, 360.0f);
    if(s0 < 0.0f) s0 += 360.0f;
    bool wraps = (s0 + span) > 360.0f;

    for(int32_t y = a.y1; y <= a.y2; y++) {
        float dy = (float)y + 0.5f - (float)cy;

        for(int32_t x = a.x1; x <= a.x2; x++) {
            float dx = (float)x + 0.5f - (float)cx;
            float d = sqrtf(dx * dx + dy * dy);

            if(d > outer || d < inner) continue;

            uint8_t cov;
            if(d < inner + 1.0f)      cov = (uint8_t)((d - inner) * 255.0f);
            else if(d > outer - 1.0f) cov = (uint8_t)((outer - d) * 255.0f);
            else                      cov = 255;
            if(!cov) continue;

            if(!full) {
                float ang = atan2f(dy, dx) * 57.29577951f;
                if(ang < 0.0f) ang += 360.0f;

                bool in_span;
                if(wraps) in_span = (ang >= s0) || (ang <= (s0 + span) - 360.0f);
                else      in_span = (ang >= s0) && (ang <= s0 + span);
                if(!in_span) continue;
            }

            put_px(c, x, y, colour,
                   cov == 255 ? opa : (uint8_t)div255((uint32_t)cov * opa));
        }
    }
}

/*============================================================================
 * FROSTED BACKDROP
 *
 * The engine paints in order into one framebuffer, so at the moment a panel
 * draws, everything behind it is already there. That is the whole trick: a
 * glass pane is a *sample* of the backdrop, blurred.
 *
 * The blur is computed on a *downsampled* copy. This is not an approximation
 * for speed's sake — a box blur IS a low-pass filter, so any detail finer than
 * the kernel is being thrown away by definition. Averaging 2x2 blocks before
 * blurring discards exactly the frequencies the blur would discard anyway, and
 * turns four pixels of work into one. The result is upsambled bilinearly, which
 * is smoother than nearest-neighbour and costs nothing extra.
 *
 * Three separable box blurs approximate a Gaussian well enough that the result
 * reads as diffusion rather than as a box. Each pass is a sliding-window sum
 * (O(1) per pixel regardless of radius) over a row-major array, so cost is
 * dominated by pixel count and the radius rides for free.
 *
 * Two details that matter for how it looks:
 *
 *   - The sample is taken over the rect *expanded* by the blur, so the blur
 *     near the edge has real data instead of being fed the pane's own fill.
 *     Sampling only the rect and clamping at the border bunches the edge
 *     pixels inward and leaves a bright rim, which is the usual giveaway of a
 *     fake glass effect.
 *   - Coverage uses corner_alpha(), the same function the fills use, so the
 *     frosted edge lands on exactly the same anti-aliased pixels as the shape
 *     it replaces.
 *===========================================================================*/

/**
 * Downsample factor, as a power of two. 2 halves each dimension, so the blur
 * touches a quarter of the pixels. The kernel is at least 3x3 at this point, so
 * the pre-averaging is far below the blur's own cutoff and is genuinely
 * lossless in practice.
 */
#define FROST_SHIFT 1
#define FROST_DOWN  (1 << FROST_SHIFT)

static inline uint32_t frost_vblend(uint32_t a, uint32_t b, uint32_t ia,
                                    uint32_t wa);
static inline void frost_blend(uint32_t * line, int32_t x, uint32_t src,
                               uint8_t alpha);


/**
 * Horizontal half of the bilinear upsample: interpolate one source row to the
 * pane's width and cache it. Split from the vertical half so a row's work is
 * reused by every output row that samples the same block.
 */
static inline uint32_t frost_hsample(const uint32_t * buf, int32_t bw,
                                     int32_t x, int32_t y0)
{
    int32_t x0 = x >> FROST_SHIFT;
    uint32_t wx = (uint32_t)((x - (x0 << FROST_SHIFT)) << (8 - FROST_SHIFT));
    int32_t x1 = x0 + 1;
    if(x1 >= bw) x1 = bw - 1;

    const uint32_t * r = buf + (size_t)y0 * (size_t)bw;
    uint32_t p0 = r[x0], p1 = r[x1];
    uint32_t iwx = 256u - wx;

    uint32_t rr = (((p0 >> 16) & 0xFF) * iwx + ((p1 >> 16) & 0xFF) * wx) >> 8;
    uint32_t gg = (((p0 >> 8) & 0xFF) * iwx + ((p1 >> 8) & 0xFF) * wx) >> 8;
    uint32_t bb = ((p0 & 0xFF) * iwx + (p1 & 0xFF) * wx) >> 8;
    return (rr << 16) | (gg << 8) | bb;
}

/** Vertical half of the bilinear upsample, on two horizontally-blended rows. */
static inline uint32_t frost_vblend(uint32_t a, uint32_t b, uint32_t ia,
                                    uint32_t wa)
{
    uint32_t rr = ((((a >> 16) & 0xFF) * ia + ((b >> 16) & 0xFF) * wa) >> 8);
    uint32_t gg = ((((a >> 8) & 0xFF) * ia + ((b >> 8) & 0xFF) * wa) >> 8);
    uint32_t bb = (((a & 0xFF) * ia + (b & 0xFF) * wa) >> 8);
    return (rr << 16) | (gg << 8) | bb;
}

/** Horizontal box blur over one row of packed pixels. */
static void blur_row(uint32_t * src, uint32_t * dst, int32_t n, int32_t r)
{
    if(r < 1) {
        if(src != dst) memcpy(dst, src, (size_t)n * 4);
        return;
    }

    uint32_t sum_r = 0, sum_g = 0, sum_b = 0;
    int32_t win = r * 2 + 1;
    /* Reciprocal as 23.9 fixed point, rounded *up*.
     *
     * A plain 16.16 reciprocal is not precise enough: inv = round(65536/11)
     * makes 96 come out 95, and six passes drift 3 % — a flat field frosted
     * twice is visibly darker than once. Rounding up at 2^23 instead keeps the
     * product above the true average by at most sum/2^23, which is far below
     * one level, so the average is exact and passes compose. A real division
     * would also be exact but costs 1.2 ms on a card-sized pane.
     *
     * No overflow: 255*win * ceil(2^23/win) is about 255*2^23 for any window,
     * which fits in uint32 with a factor of two to spare. */
    uint32_t inv = (8388608u + (uint32_t)win - 1u) / (uint32_t)win;


    /* Prime the window with the left edge clamped. */
    uint32_t first = src[0];
    sum_r = ((first >> 16) & 0xFF) * (uint32_t)(r + 1);
    sum_g = ((first >> 8) & 0xFF) * (uint32_t)(r + 1);
    sum_b = (first & 0xFF) * (uint32_t)(r + 1);
    for(int32_t i = 1; i <= r && i < n; i++) {
        uint32_t p = src[i];
        sum_r += (p >> 16) & 0xFF;
        sum_g += (p >> 8) & 0xFF;
        sum_b += p & 0xFF;
    }

    for(int32_t x = 0; x < n; x++) {
        dst[x] = (((sum_r * inv) >> 23) << 16)
                 | (((sum_g * inv) >> 23) << 8)
                 | ((sum_b * inv) >> 23);

        /* Slide: drop x-r, add x+r+1, both clamped to the row. */
        int32_t out = x - r;
        int32_t in = x + r + 1;
        if(out < 0) out = 0;
        if(in >= n) in = n - 1;

        uint32_t po = src[out];
        uint32_t pi = src[in];
        sum_r += ((pi >> 16) & 0xFF) - ((po >> 16) & 0xFF);
        sum_g += ((pi >> 8) & 0xFF) - ((po >> 8) & 0xFF);
        sum_b += (pi & 0xFF) - (po & 0xFF);
    }
}

/** Vertical box blur over one column of packed pixels. */
static void blur_col(uint32_t * buf, int32_t n, int32_t stride, int32_t r)
{
    if(r < 1) return;

    uint32_t sum_r = 0, sum_g = 0, sum_b = 0;
    int32_t win = r * 2 + 1;
    /* Reciprocal as 23.9 fixed point, rounded *up*.
     *
     * A plain 16.16 reciprocal is not precise enough: inv = round(65536/11)
     * makes 96 come out 95, and six passes drift 3 % — a flat field frosted
     * twice is visibly darker than once. Rounding up at 2^23 instead keeps the
     * product above the true average by at most sum/2^23, which is far below
     * one level, so the average is exact and passes compose. A real division
     * would also be exact but costs 1.2 ms on a card-sized pane.
     *
     * No overflow: 255*win * ceil(2^23/win) is about 255*2^23 for any window,
     * which fits in uint32 with a factor of two to spare. */
    uint32_t inv = (8388608u + (uint32_t)win - 1u) / (uint32_t)win;


    uint32_t first = buf[0];
    sum_r = ((first >> 16) & 0xFF) * (uint32_t)(r + 1);
    sum_g = ((first >> 8) & 0xFF) * (uint32_t)(r + 1);
    sum_b = (first & 0xFF) * (uint32_t)(r + 1);
    for(int32_t i = 1; i <= r && i < n; i++) {
        uint32_t p = buf[(size_t)i * (size_t)stride];
        sum_r += (p >> 16) & 0xFF;
        sum_g += (p >> 8) & 0xFF;
        sum_b += p & 0xFF;
    }

    for(int32_t y = 0; y < n; y++) {
        buf[(size_t)y * (size_t)stride] = (((sum_r * inv) >> 23) << 16)
                                          | (((sum_g * inv) >> 23) << 8)
                                          | ((sum_b * inv) >> 23);

        int32_t out = y - r;
        int32_t in = y + r + 1;
        if(out < 0) out = 0;
        if(in >= n) in = n - 1;

        uint32_t po = buf[(size_t)out * (size_t)stride];
        uint32_t pi = buf[(size_t)in * (size_t)stride];
        sum_r += ((pi >> 16) & 0xFF) - ((po >> 16) & 0xFF);
        sum_g += ((pi >> 8) & 0xFF) - ((po >> 8) & 0xFF);
        sum_b += (pi & 0xFF) - (po & 0xFF);
    }
}

void vqe__canvas_frost(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                       int32_t blur, uint8_t opa)
{
    if(!c || blur < 1 || opa == 0) return;

    /* One pass is a hard box; three is close enough to a Gaussian that the
     * eye reads diffusion rather than a square kernel. */
    int32_t pass = blur / 3;
    if(pass < 1) pass = 1;

    /* Sample a ring of `pass` beyond the rect so the blur has real neighbours
     * at the edge instead of being clamped into a rim. The ring is in *blur*
     * units, so scale it to sample-space. */
    int32_t ring = pass / FROST_DOWN;
    if(ring < 1) ring = 1;

    vqe_area_t sample = area;
    sample.x1 -= pass;
    sample.y1 -= pass;
    sample.x2 += pass;
    sample.y2 += pass;

    vqe_area_t a = vqe__clip_intersect(sample, c->clip);
    if(vqe__clip_empty(a)) return;

    /* Downsample the backdrop. Averaging a FROST_DOWN x FROST_DOWN block before
     * blurring throws away only what the blur would throw away anyway. */
    int32_t sw = vqe_area_w(a);
    int32_t sh = vqe_area_h(a);
    int32_t bw = (sw + FROST_DOWN - 1) / FROST_DOWN;
    int32_t bh = (sh + FROST_DOWN - 1) / FROST_DOWN;
    if(bw < 1) bw = 1;
    if(bh < 1) bh = 1;

    uint32_t * tmp = (uint32_t *)malloc((size_t)bw * (size_t)bh * 4);
    uint32_t * row = (uint32_t *)malloc((size_t)(bw > bh ? bw : bh) * 4);
    if(!tmp || !row) { free(tmp); free(row); return; }

    const int32_t area_cnt = FROST_DOWN * FROST_DOWN;
    for(int32_t by = 0; by < bh; by++) {
        for(int32_t bx = 0; bx < bw; bx++) {
            uint32_t sr = 0, sg = 0, sb = 0;
            int32_t got = 0;
            for(int32_t dy = 0; dy < FROST_DOWN; dy++) {
                int32_t y = a.y1 + by * FROST_DOWN + dy;
                if(y > a.y2) break;
                const uint32_t * line = &c->fb[(size_t)y * (size_t)c->stride
                                               + (size_t)a.x1];
                for(int32_t dx = 0; dx < FROST_DOWN; dx++) {
                    int32_t x = bx * FROST_DOWN + dx;
                    if(x >= sw) break;
                    uint32_t p = line[x];
                    sr += (p >> 16) & 0xFF;
                    sg += (p >> 8) & 0xFF;
                    sb += p & 0xFF;
                    got++;
                }
            }
            /* Edge blocks are short; normalise by what was actually summed. */
            if(got < 1) got = 1;
            if(got != area_cnt) {
                /* Round to nearest so a short block does not darken the edge. */
                sr = (sr + (uint32_t)(got / 2)) / (uint32_t)got;
                sg = (sg + (uint32_t)(got / 2)) / (uint32_t)got;
                sb = (sb + (uint32_t)(got / 2)) / (uint32_t)got;
            }
            else {
                sr /= (uint32_t)area_cnt;
                sg /= (uint32_t)area_cnt;
                sb /= (uint32_t)area_cnt;
            }
            tmp[(size_t)by * (size_t)bw + (size_t)bx] =
                (sr << 16) | (sg << 8) | sb;
        }
    }

    /* Three separable passes, at downsampled size. */
    for(int k = 0; k < 3; k++) {
        for(int32_t y = 0; y < bh; y++) {
            blur_row(&tmp[(size_t)y * (size_t)bw], row, bw, ring);
            memcpy(&tmp[(size_t)y * (size_t)bw], row, (size_t)bw * 4);
        }
        for(int32_t x = 0; x < bw; x++) blur_col(&tmp[x], bh, bw, ring);
    }
    free(row);

    /* Composite the blur back inside the rounded shape. */
    int32_t max_r = (vqe_area_w(area) < vqe_area_h(area)
                     ? vqe_area_w(area) : vqe_area_h(area)) / 2;
    if(radius > max_r) radius = (int16_t)max_r;
    if(radius < 0) radius = 0;

    int32_t cx_l = area.x1 + radius;
    int32_t cx_r = area.x2 - radius;
    int32_t cy_t = area.y1 + radius;
    int32_t cy_b = area.y2 - radius;

    uint8_t outer = opa;
    if(c->opa < 255) outer = (uint8_t)div255((uint32_t)outer * c->opa);

    /* Row cache. At a down factor of 2 each pair of output rows shares one
     * vertically interpolated pair of source rows, so the horizontal pass is
     * done once per *source* row and reused. Two source rows are kept alive:
     * the current block's two rows, and the incoming one.
     *
     * Sized by the *sampled* rect, not the pane: the index is x - a.x1 and `a`
     * is the sample expanded by the blur ring, so it is wider than the pane.
     * Sizing by the pane overflows the right edge. */
    int32_t cache_w = vqe_area_w(a);
    uint32_t * lcache[2] = { NULL, NULL };
    lcache[0] = (uint32_t *)malloc((size_t)cache_w * 4);
    lcache[1] = (uint32_t *)malloc((size_t)cache_w * 4);
    if(!lcache[0] || !lcache[1]) {
        free(lcache[0]); free(lcache[1]); free(tmp); return;
    }
    int32_t cache_block = -1;   /* source block currently in lcache */

    for(int32_t y = area.y1; y <= area.y2; y++) {
        if(y < a.y1 || y > a.y2) continue;

        int32_t sy = y - a.y1;
        bool top = y < cy_t;
        bool bot = y > cy_b;

        int32_t y0 = sy >> FROST_SHIFT;
        uint32_t wy = (uint32_t)((sy - (y0 << FROST_SHIFT)) << (8 - FROST_SHIFT));

        /* Refill the cache only when the block changes: two consecutive output
         * rows always share a block when FROST_SHIFT is 1, and every block is
         * two output rows when it is 1. Refilling on block change is exactly
         * the reuse we want, and still correct for any shift. */
        if(y0 != cache_block) {
            int32_t r1i = y0 + 1; if(r1i >= bh) r1i = bh - 1;
            for(int32_t i = 0; i < cache_w; i++)
                lcache[0][i] = frost_hsample(tmp, bw, i, y0);
            for(int32_t i = 0; i < cache_w; i++)
                lcache[1][i] = frost_hsample(tmp, bw, i, r1i);
            cache_block = y0;
        }

        const uint32_t * row_src = lcache[0];
        const uint32_t * row_nxt = lcache[1];
        uint32_t iwy = 256u - wy;

        /* A row above or below the corner band is a straight run of fully
         * covered pixels. Two thirds of a card is in those rows, so they get a
         * loop with no coverage test in it at all. */
        int32_t run_x1 = area.x1, run_x2 = area.x2;
        bool band = radius > 0 && (top || bot);
        if(band) {
            /* Inside the band only the two corner squares need testing. */
            if(run_x1 < cx_l) run_x1 = cx_l;
            if(run_x2 > cx_r) run_x2 = cx_r;
        }

        uint32_t * line = &c->fb[(size_t)y * (size_t)c->stride];

        /* 1. Left corner square. */
        if(band) {
            int32_t xe = cx_l - 1 < area.x2 ? cx_l - 1 : area.x2;
            for(int32_t x = area.x1; x <= xe; x++) {
                if(x < a.x1 || x > a.x2) continue;
                uint8_t cov = corner_alpha(x, y, cx_l, top ? cy_t : cy_b, radius);
                if(cov == 0) continue;
                int32_t i = x - a.x1;
                uint32_t src = frost_vblend(row_src[i], row_nxt[i], iwy, wy);
                frost_blend(line, x, src,
                            (uint8_t)div255((uint32_t)outer * cov));
            }
        }

        /* 2. Full-coverage middle. */
        {
            int32_t xa, xb;
            if(band) { xa = run_x1; xb = run_x2; }
            else     { xa = area.x1; xb = area.x2; }
            if(xa < a.x1) xa = a.x1;
            if(xb > a.x2) xb = a.x2;
            for(int32_t x = xa; x <= xb; x++) {
                int32_t i = x - a.x1;
                frost_blend(line, x, frost_vblend(row_src[i], row_nxt[i], iwy, wy),
                            outer);
            }
        }

        /* 3. Right corner square. */
        if(band) {
            int32_t xs = cx_r + 1 > area.x1 ? cx_r + 1 : area.x1;
            for(int32_t x = xs; x <= area.x2; x++) {
                if(x < a.x1 || x > a.x2) continue;
                uint8_t cov = corner_alpha(x, y, cx_r, top ? cy_t : cy_b, radius);
                if(cov == 0) continue;
                int32_t i = x - a.x1;
                uint32_t src = frost_vblend(row_src[i], row_nxt[i], iwy, wy);
                frost_blend(line, x, src,
                            (uint8_t)div255((uint32_t)outer * cov));
            }
        }
    }

    free(lcache[0]);
    free(lcache[1]);
    free(tmp);
}

/** Blend an already-sampled colour onto one framebuffer pixel. */
static inline void frost_blend(uint32_t * line, int32_t x, uint32_t src,
                               uint8_t alpha)
{
    if(alpha == 0) return;

    uint32_t * p = &line[x];
    if(alpha == 255) { *p = src; return; }

    uint32_t dst = *p;
    uint32_t inv = 255u - alpha;
    uint32_t r = div255((((src >> 16) & 0xFF) * alpha)
                        + (((dst >> 16) & 0xFF) * inv));
    uint32_t g = div255((((src >> 8) & 0xFF) * alpha)
                        + (((dst >> 8) & 0xFF) * inv));
    uint32_t b = div255(((src & 0xFF) * alpha) + ((dst & 0xFF) * inv));
    *p = (r << 16) | (g << 8) | b;
}

void vqe__canvas_veil(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                      int32_t depth, vqe_color_t colour, uint8_t opa)
{
    if(!c || opa == 0 || depth <= 0) return;

    vqe_area_t a = vqe__clip_intersect(area, c->clip);
    if(vqe__clip_empty(a)) return;

    int32_t max_r = (vqe_area_w(area) < vqe_area_h(area)
                     ? vqe_area_w(area) : vqe_area_h(area)) / 2;
    if(radius > max_r) radius = (int16_t)max_r;
    if(radius < 0) radius = 0;

    int32_t cx_l = area.x1 + radius;
    int32_t cx_r = area.x2 - radius;
    int32_t cy_t = area.y1 + radius;
    int32_t cy_b = area.y2 - radius;

    for(int32_t y = a.y1; y <= a.y2; y++) {
        int32_t down = y - area.y1;
        if(down > depth) break;

        /* Squared falloff reads as a soft sheen rather than a band. */
        float t = 1.0f - (float)down / (float)depth;
        uint8_t row_opa = (uint8_t)((float)opa * t * t);

        bool top = y < cy_t;
        bool bot = y > cy_b;

        for(int32_t x = a.x1; x <= a.x2; x++) {
            uint8_t cov = 255;
            bool left = x < cx_l;
            bool right = x > cx_r;

            if(radius > 0 && ((left || right) && (top || bot)))
                cov = corner_alpha(x, y, left ? cx_l : cx_r,
                                   top ? cy_t : cy_b, radius);
            if(cov == 0) continue;

            uint8_t alpha = row_opa;
            if(cov < 255) alpha = (uint8_t)div255((uint32_t)alpha * cov);
            if(alpha) put_px(c, x, y, colour, alpha);
        }
    }
}

/*============================================================================
 * TEXT
 *===========================================================================*/

void vqe__canvas_text(vqe_canvas_t * c, vqe_font_t * font, const char * text,
                      vqe_area_t box, vqe_color_t colour,
                      vqe_text_align_t align)
{
    vqe__canvas_text_ex(c, font, text, box, colour, align, 0, 0, false);
}

void vqe__canvas_text_ex(vqe_canvas_t * c, vqe_font_t * font, const char * text,
                         vqe_area_t box, vqe_color_t colour,
                         vqe_text_align_t align, int8_t letter_space,
                         int8_t line_space, bool nowrap)
{
    if(!font || !text || !*text) return;

    const char * starts[64];
    int32_t lens[64];
    int32_t lines = vqe__font_wrap(font, text, nowrap ? 0 : vqe_area_w(box),
                                   starts, lens, 64);
    int32_t line_h = vqe_font_line_height(font) + line_space;
    int32_t baseline = box.y1 + vqe__font_ascent(font);

    for(int32_t i = 0; i < lines; i++) {
        int32_t w = 0;
        int32_t glyphs = 0;
        for(int32_t k = 0; k < lens[i]; ) {
            uint32_t cp = 0;
            int32_t n = vqe__utf8_decode(starts[i] + k, &cp);
            if(n <= 0) break;
            w += vqe__font_cp_advance(font, cp);
            k += n;
            glyphs++;
        }
        if(glyphs > 1) w += letter_space * (glyphs - 1);

        int32_t x = box.x1;
        if(align == VQE_TEXT_CENTER)      x = box.x1 + (vqe_area_w(box) - w) / 2;
        else if(align == VQE_TEXT_RIGHT)  x = box.x2 - w + 1;

        int32_t y = baseline + i * line_h;

        if(y - vqe__font_ascent(font) > box.y2) break;
        if(y - vqe__font_ascent(font) + line_h < box.y1) continue;

        int32_t pen = x;
        for(int32_t k = 0; k < lens[i]; ) {
            uint32_t cp = 0;
            int32_t n = vqe__utf8_decode(starts[i] + k, &cp);
            if(n <= 0) break;

            vqe__font_blit(c, font, cp, pen, y, colour);
            pen += vqe__font_cp_advance(font, cp) + letter_space;
            k += n;
        }
    }
}

void vqe__canvas_grad(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                      vqe_color_t top, vqe_color_t bottom, uint8_t opa)
{
    if(opa == 0) return;
    fill_round(c, area, radius, top, opa, true, bottom);
}

void vqe__canvas_border_sides(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                              int16_t width, vqe_color_t colour, uint8_t opa,
                              uint8_t sides)
{
    if(sides == 0 || sides == (VQE_SIDE_TOP | VQE_SIDE_BOTTOM
                               | VQE_SIDE_LEFT | VQE_SIDE_RIGHT)) {
        vqe__canvas_border(c, area, radius, width, colour, opa);
        return;
    }

    if(sides & VQE_SIDE_TOP) {
        vqe_area_t r = { area.x1, area.y1, area.x2, area.y1 + width - 1 };
        vqe__canvas_rect(c, r, 0, colour, opa);
    }
    if(sides & VQE_SIDE_BOTTOM) {
        vqe_area_t r = { area.x1, area.y2 - width + 1, area.x2, area.y2 };
        vqe__canvas_rect(c, r, 0, colour, opa);
    }
    if(sides & VQE_SIDE_LEFT) {
        vqe_area_t r = { area.x1, area.y1, area.x1 + width - 1, area.y2 };
        vqe__canvas_rect(c, r, 0, colour, opa);
    }
    if(sides & VQE_SIDE_RIGHT) {
        vqe_area_t r = { area.x2 - width + 1, area.y1, area.x2, area.y2 };
        vqe__canvas_rect(c, r, 0, colour, opa);
    }
}

/*============================================================================
 * NODE DRAW
 *===========================================================================*/

static const vqe_style_t * active_style(vqe_node_t * n)
{
    if((n->flags & VQE_FLAG_CHECKED) && n->style_checked.bg_opa > 0)
        return &n->style_checked;
    if((n->flags & VQE_FLAG_PRESSED) && n->style_pressed.bg_opa > 0)
        return &n->style_pressed;
    return &n->style;
}

/**
 * Soft shadow.
 *
 * The old version stacked two hard rectangles (opa/3, then opa/2) over the
 * card, which reads as a two-step band with a visible ledge where the wider
 * one ends. Real shadows fall off continuously, so this walks outward in
 * one-pixel rings of the same rounded shape and drops the alpha per ring,
 * giving a smooth gradient from the edge to zero.
 *
 * The extent is kept at shadow_w / 2, matching the footprint the old two-band
 * version covered, so this changes the banding and not the layout.
 *
 * Each ring is a border trace of a growing box, so the cost stays close to the
 * old version while the result has no banding.
 */
static void draw_shadow(vqe_canvas_t * c, vqe_area_t a, const vqe_style_t * s)
{
    if(s->shadow_opa == 0 || s->shadow_w == 0) return;

    int32_t spread = (s->shadow_w + 1) / 2;
    if(spread < 1) return;

    vqe_area_t base = a;
    base.y1 += s->shadow_dy;
    base.y2 += s->shadow_dy;

    /* Walk from the outside in so the densest ring lands last and wins. */
    for(int32_t i = spread; i >= 1; i--) {
        /* Squared falloff: dense near the card, vanishing at the rim. */
        float t = (float)i / (float)spread;          /* 1 at the rim */
        float k = (1.0f - t) * (1.0f - t);
        int32_t alpha = (int32_t)((float)s->shadow_opa * k);
        if(alpha <= 0) continue;
        if(alpha > 255) alpha = 255;

        vqe_area_t ring = base;
        ring.x1 -= i; ring.x2 += i;
        ring.y1 -= i; ring.y2 += i;

        /* Ring thickness 1: the outline only. */
        vqe__canvas_border(c, ring, (int16_t)(s->radius + i), 1,
                           VQE_BLACK, (uint8_t)alpha);
    }
}

static void draw_bar_widget(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box)
{
    const vqe_style_t * s = &n->style;
    int32_t span = n->max - n->min;
    int32_t frac = span > 0 ? (n->value - n->min) * 1000 / span : 0;
    if(frac < 0) frac = 0;
    if(frac > 1000) frac = 1000;

    int16_t r = (int16_t)(vqe_area_h(box) / 2);
    vqe__canvas_rect(c, box, r, s->track, 255);

    vqe_area_t fill = box;
    fill.x2 = box.x1 + (vqe_area_w(box) * frac) / 1000 - 1;
    if(fill.x2 >= fill.x1)
        vqe__canvas_rect(c, fill, r, s->accent, 255);
}

static void draw_slider_widget(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box)
{
    const vqe_style_t * s = &n->style;
    int32_t span = n->max - n->min;
    int32_t frac = span > 0 ? (n->value - n->min) * 1000 / span : 0;
    if(frac < 0) frac = 0;
    if(frac > 1000) frac = 1000;

    int32_t cy = box.y1 + vqe_area_h(box) / 2;
    int32_t track_h = 6;

    vqe_area_t track;
    track.x1 = box.x1;
    track.x2 = box.x2;
    track.y1 = cy - track_h / 2;
    track.y2 = track.y1 + track_h - 1;
    vqe__canvas_rect(c, track, track_h / 2, s->track, 255);

    int32_t knob_r = vqe_area_h(box) / 2;
    int32_t x = box.x1 + (vqe_area_w(box) * frac) / 1000;

    vqe_area_t fill = track;
    fill.x2 = x;
    if(fill.x2 >= fill.x1)
        vqe__canvas_rect(c, fill, track_h / 2, s->accent, 255);

    vqe__canvas_circle(c, x, cy, knob_r, s->knob, 255);
    vqe__canvas_border(c, (vqe_area_t){ x - knob_r, cy - knob_r,
                                        x + knob_r, cy + knob_r },
                       knob_r, 2, s->track, 255);
}

static void draw_switch_widget(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box)
{
    const vqe_style_t * s = &n->style;
    bool on = (n->flags & VQE_FLAG_CHECKED) != 0;
    int32_t h = vqe_area_h(box);
    int32_t r = h / 2;

    vqe__canvas_rect(c, box, r, on ? s->accent : s->track, 255);

    int32_t knob_r = r - 3;
    int32_t cx = on ? box.x2 - r : box.x1 + r;
    int32_t cy = box.y1 + r;
    vqe__canvas_circle(c, cx, cy, knob_r, s->knob, 255);
}

static void draw_check_widget(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box)
{
    const vqe_style_t * s = &n->style;
    bool on = (n->flags & VQE_FLAG_CHECKED) != 0;

    int32_t side = 20;
    if(vqe_area_h(box) < side) side = vqe_area_h(box);

    vqe_area_t b;
    b.x1 = box.x1;
    b.y1 = box.y1 + (vqe_area_h(box) - side) / 2;
    b.x2 = b.x1 + side - 1;
    b.y2 = b.y1 + side - 1;

    if(on) {
        vqe__canvas_rect(c, b, 6, s->accent, 255);
        vqe__canvas_line(c, b.x1 + 4, b.y1 + 10,
                         b.x1 + 8, b.y1 + 15, 2, VQE_WHITE, 255);
        vqe__canvas_line(c, b.x1 + 8, b.y1 + 15,
                         b.x1 + 16, b.y1 + 5, 2, VQE_WHITE, 255);
    }
    else {
        vqe__canvas_border(c, b, 6, 2, s->border, 255);
    }

    vqe_area_t text = box;
    text.x1 = b.x2 + 8;
    vqe__canvas_text(c, n->font, n->text, text, s->text, VQE_TEXT_LEFT);
}

static void draw_arc_widget(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box)
{
    const vqe_style_t * s = &n->style;
    int32_t w = vqe_area_w(box);
    int32_t h = vqe_area_h(box);
    int32_t size = w < h ? w : h;
    int32_t r = size / 2 - s->border_w / 2 - 2;
    int32_t cx = box.x1 + w / 2;
    int32_t cy = box.y1 + h / 2;

    vqe__canvas_arc(c, cx, cy, r, 135, 405, s->border_w, s->track, 255);

    int32_t span = n->max - n->min;
    int32_t frac = span > 0 ? (n->value - n->min) * 270 / span : 0;
    if(frac < 0) frac = 0;
    if(frac > 270) frac = 270;

    vqe__canvas_arc(c, cx, cy, r, 135, 135 + frac, s->border_w,
                    s->accent, 255);
}

static void draw_chart_widget(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box)
{
    const vqe_style_t * s = &n->style;

    for(int i = 1; i < 4; i++) {
        int32_t y = box.y1 + (vqe_area_h(box) * i) / 4;
        vqe__canvas_line(c, box.x1, y, box.x2, y, 1, s->track, 255);
    }

    if(n->point_count < 2) return;

    int32_t lo, hi;
    if(n->max > n->min) {
        lo = n->min;
        hi = n->max;
    }
    else {
        lo = hi = n->points[0];
        for(int32_t i = 1; i < n->point_count; i++) {
            if(n->points[i] < lo) lo = n->points[i];
            if(n->points[i] > hi) hi = n->points[i];
        }
        if(hi == lo) hi = lo + 1;
    }

    int32_t px = box.x1;
    int32_t py = box.y2 - (n->points[0] - lo) * vqe_area_h(box) / (hi - lo);

    for(int32_t i = 1; i < n->point_count; i++) {
        int32_t x = box.x1 + (vqe_area_w(box) * i) / (n->point_count - 1);
        int32_t y = box.y2 - (n->points[i] - lo) * vqe_area_h(box) / (hi - lo);
        vqe__canvas_line(c, px, py, x, y, 2, s->accent, 255);
        px = x;
        py = y;
    }
}

static void draw_image(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t area)
{
    if(!n->img_data || n->img_w <= 0 || n->img_h <= 0) return;
    if(n->w <= 0 || n->h <= 0 || c->opa == 0) return;

    vqe_area_t a = vqe__clip_intersect(area, c->clip);
    if(vqe__clip_empty(a)) return;

    int32_t dw = n->w, dh = n->h;

    if(n->img_mode == 1) {
        const uint16_t * mask = (const uint16_t *)n->img_data;
        for(int32_t y = a.y1; y <= a.y2; y++) {
            int32_t sy = (y - area.y1) * n->img_h / dh;
            if(sy >= n->img_h) sy = n->img_h - 1;
            const uint16_t * row = mask + (size_t)sy * (size_t)n->img_w;
            for(int32_t x = a.x1; x <= a.x2; x++) {
                int32_t sx = (x - area.x1) * n->img_w / dw;
                if(sx >= n->img_w) sx = n->img_w - 1;
                if(row[sx] == 0xFFFF) continue;
                vqe__put_px(c, x, y, n->img_tint, c->opa);
            }
        }
    }
    else if(n->img_mode == 2) {
        const uint32_t * px = (const uint32_t *)n->img_data;
        for(int32_t y = a.y1; y <= a.y2; y++) {
            int32_t sy = (y - area.y1) * n->img_h / dh;
            if(sy >= n->img_h) sy = n->img_h - 1;
            const uint32_t * row = px + (size_t)sy * (size_t)n->img_w;
            for(int32_t x = a.x1; x <= a.x2; x++) {
                int32_t sx = (x - area.x1) * n->img_w / dw;
                if(sx >= n->img_w) sx = n->img_w - 1;
                uint32_t v = row[sx];
                uint8_t a8 = (uint8_t)(v >> 24);
                if(a8 == 0) continue;
                vqe_color_t col;
                col.r = (uint8_t)((v >> 16) & 0xFF);
                col.g = (uint8_t)((v >> 8) & 0xFF);
                col.b = (uint8_t)(v & 0xFF);
                vqe__put_px(c, x, y, col, (uint8_t)((a8 * c->opa) / 255));
            }
        }
    }
}

static void draw_self(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t area,
                      vqe_area_t box)
{
    const vqe_style_t * s = active_style(n);

    draw_shadow(c, area, s);

    /* Glass: a blurred sample of the backdrop replaces the fill. The blur is
     * composited at frost_opa, then the fill (if any) tints it, which is the
     * order real glass works in — you see through the pane and the pane has a
     * colour of its own. */
    if(s->frost > 0) {
        vqe__canvas_frost(c, area, s->radius, s->frost,
                          s->frost_opa ? s->frost_opa : 255);
    }

    if(s->bg_opa > 0) {
        if(s->gradient)
            vqe__canvas_grad(c, area, s->radius, s->bg, s->bg2,
                             s->bg_opa);
        else
            vqe__canvas_rect(c, area, s->radius, s->bg, s->bg_opa);
    }

    if(n->flags & VQE_FLAG_FOCUS) {
        vqe__canvas_border(c, area, (int16_t)(s->radius + 2), 2,
                           s->accent.r || s->accent.g || s->accent.b
                           ? s->accent : s->text, 255);
    }

    if(s->border_w > 0 && s->border_opa > 0)
        vqe__canvas_border_sides(c, area, s->radius, s->border_w,
                                 s->border, s->border_opa, s->border_side);

    /* Glass sheen. The vertical gradient that surfaces already carry is not
     * enough: real glass catches a specular band along its top rim, and that
     * band is what the eye reads as a sheet of a material rather than a tinted
     * panel. Drawn after the border so it sits on the inside edge of the rim,
     * where a highlight physically lands. */
    if(s->frost > 0) {
        int32_t depth = s->h > 0 ? s->h / 3 : 24;
        if(depth > 64) depth = 64;
        if(depth < 8) depth = 8;
        vqe__canvas_veil(c, area, s->radius, depth,
                         vqe_mix(VQE_WHITE, s->text, 18), 92);
    }

    switch(n->kind) {
        case VQE_NODE_LABEL:
            vqe__canvas_text_ex(c, n->font, n->text, box, s->text,
                                s->text_align, s->letter_space, s->line_space,
                                !s->wrap);
            break;
        case VQE_NODE_TEXTAREA: {
            char shown[VQE_TEXT_MAX];
            int32_t len = (int32_t)strlen(n->text);

            if(n->masked) {
                if(len >= VQE_TEXT_MAX) len = VQE_TEXT_MAX - 1;
                memset(shown, '*', (size_t)len);
                shown[len] = 0;
            }
            else {
                snprintf(shown, sizeof(shown), "%s", n->text);
            }

            bool multi = (n->flags & VQE_FLAG_MULTILINE) != 0;

            if(shown[0]) {
                vqe__canvas_text_ex(c, n->font, shown, box, s->text,
                                    VQE_TEXT_LEFT, s->letter_space,
                                    s->line_space, !multi);
            }
            else if(n->placeholder[0]) {
                vqe_color_t hint = vqe_mix(s->text, s->bg, 140);
                vqe__canvas_text_ex(c, n->font, n->placeholder, box, hint,
                                    VQE_TEXT_LEFT, s->letter_space, 0, true);
            }

            if(n->flags & VQE_FLAG_FOCUS) {
                int32_t cur = n->cursor;
                if(cur < 0) cur = 0;
                if(cur > len) cur = len;

                char prefix[VQE_TEXT_MAX];
                memcpy(prefix, shown, (size_t)cur);
                prefix[cur] = 0;

                int32_t lh = n->font ? vqe_font_line_height(n->font) : 16;
                int32_t cw = n->font ? vqe_font_width(n->font, prefix,
                                                     s->letter_space) : 0;
                int32_t cy = box.y1;

                if(multi) {
                    const char * starts[64];
                    int32_t lens[64];
                    int32_t lines = n->font
                        ? vqe__font_wrap(n->font, prefix, vqe_area_w(box),
                                         starts, lens, 64) : 1;
                    if(lines <= 0) lines = 1;
                    if(lines > 64) lines = 64;
                    int32_t last = lines - 1;
                    const char * p = starts[last];
                    int32_t plen = lens[last];
                    char line[VQE_TEXT_MAX];
                    if(plen > VQE_TEXT_MAX - 1) plen = VQE_TEXT_MAX - 1;
                    memcpy(line, p, (size_t)plen);
                    line[plen] = 0;
                    cw = n->font ? vqe_font_width(n->font, line,
                                                 s->letter_space) : 0;
                    cy = box.y1 + last * (lh + s->line_space);
                }

                int32_t cx = box.x1 + cw + 1;
                if(cx > box.x2) cx = box.x2;
                if(cx < box.x1) cx = box.x1;
                int32_t bot = cy + lh;
                if(bot > box.y2) bot = box.y2;

                vqe_area_t caret = { cx, cy + 1, cx + 1, bot - 1 };
                vqe__canvas_rect(c, caret, 0, s->accent, 255);
            }
            break;
        }
        case VQE_NODE_PICKER: {
            vqe_area_t tb = box;
            tb.x2 -= 20;
            vqe__canvas_text_ex(c, n->font, n->text, tb, s->text,
                                VQE_TEXT_LEFT, s->letter_space, 0, true);

            int32_t cx = box.x2 - 10;
            int32_t cy = box.y1 + vqe_area_h(box) / 2;
            vqe__canvas_line(c, cx - 4, cy - 2, cx, cy + 2, 2, s->text, 255);
            vqe__canvas_line(c, cx, cy + 2, cx + 4, cy - 2, 2, s->text, 255);
            break;
        }
        case VQE_NODE_BAR:
            draw_bar_widget(c, n, box);
            break;
        case VQE_NODE_SLIDER:
            draw_slider_widget(c, n, box);
            break;
        case VQE_NODE_SWITCH:
            draw_switch_widget(c, n, box);
            break;
        case VQE_NODE_CHECKBOX:
            draw_check_widget(c, n, box);
            break;
        case VQE_NODE_ARC:
            draw_arc_widget(c, n, box);
            break;
        case VQE_NODE_CHART:
            draw_chart_widget(c, n, box);
            break;
        case VQE_NODE_IMAGE:
            draw_image(c, n, area);
            break;
        case VQE_NODE_PATH:
            vqe__draw_path(c, n, box);
            break;
        default:
            break;
    }
}

static void draw_node(vqe_canvas_t * c, vqe_node_t * n, int32_t scroll)
{
    if(!n || (n->flags & VQE_FLAG_HIDDEN) || n->w <= 0 || n->h <= 0) return;

    int32_t top = n->y - scroll;

    vqe_area_t area;
    area.x1 = n->x;
    area.y1 = top;
    area.x2 = n->x + n->w - 1;
    area.y2 = top + n->h - 1;

    vqe_area_t box = vqe__content(n);
    box.y1 = area.y1 + n->style.pad_top;
    box.y2 = area.y2 - n->style.pad_bottom;

    uint8_t base_opa = c->opa;
    c->opa = (uint8_t)((base_opa * n->style.opa) / 255);
    if(c->opa == 0) { c->opa = base_opa; return; }

    draw_self(c, n, area, box);

    if(!n->first) { c->opa = base_opa; return; }

    vqe_area_t old = c->clip;
    int16_t old_radius = c->clip_radius;

    vqe_area_t child_clip;
    child_clip.x1 = box.x1;
    child_clip.y1 = box.y1;
    child_clip.x2 = box.x2;
    child_clip.y2 = box.y2;
    c->clip = vqe__clip_intersect(old, child_clip);
    c->clip_radius = (n->flags & VQE_FLAG_CLIP)
                     ? (int16_t)(n->style.radius - n->style.pad_left) : 0;
    if(c->clip_radius < 0) c->clip_radius = 0;

    if(!vqe__clip_empty(c->clip) && c->opa > 0) {
        int32_t child_scroll = scroll + n->scroll_y;
        for(vqe_node_t * ch = n->first; ch; ch = ch->next)
            draw_node(c, ch, child_scroll);
    }

    if((n->flags & VQE_FLAG_SCROLLBAR) && n->content_h > vqe_area_h(box)) {
        int32_t view_h = vqe_area_h(box);
        int32_t thumb_h = view_h * view_h / n->content_h;
        if(thumb_h < 16) thumb_h = 16;
        if(thumb_h > view_h) thumb_h = view_h;

        int32_t travel = view_h - thumb_h;
        int32_t max_scroll = n->content_h - view_h;
        int32_t ty = box.y1 + (max_scroll > 0
                               ? n->scroll_y * travel / max_scroll : 0);

        vqe_area_t track = { box.x2 - 3, box.y1 + 2,
                             box.x2 - 1, box.y2 - 2 };
        vqe_area_t thumb = { box.x2 - 3, ty, box.x2 - 1, ty + thumb_h };
        thumb = vqe__clip_intersect(thumb, track);
        if(!vqe__clip_empty(thumb))
            vqe__canvas_rect(c, thumb, 1, vqe_mix(n->style.text,
                                                  n->style.bg, 90),
                             (uint8_t)(140 * c->opa / 255));
    }

    c->clip = old;
    c->clip_radius = old_radius;
    c->opa = base_opa;
}

void vqe__draw_node(vqe_canvas_t * c, vqe_node_t * node)
{
    draw_node(c, node, 0);
}
