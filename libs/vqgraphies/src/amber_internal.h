/**
 * @file amber_internal.h
 * @brief Internals shared by amber.c and amber_parts.c. Not installed API.
 */

#ifndef AMBER_INTERNAL_H
#define AMBER_INTERNAL_H

#include "amber/amber.h"

/* ---- geometry: coordinates are in the target node's pixel box ----------- */

/** Point on a circle. 0 degrees is 12 o'clock, positive is clockwise. */
void amber__pt(float cx, float cy, float r, float deg, float *x, float *y);

/** Append a full circle contour. */
void amber__circle(vqe_path_t * p, float cx, float cy, float r);
/** Two circles; with even-odd fill this is a ring with a hole. */
void amber__donut(vqe_path_t * p, float cx, float cy, float r_out, float r_in);
/** Filled annulus sector from angle @p a0 to @p a1 (degrees, clockwise). */
void amber__sector(vqe_path_t * p, float cx, float cy, float r_out,
                   float r_in, float a0, float a1);
/** A row of small round dots along an arc, @p count dots from a0 to a1. */
void amber__dots(vqe_path_t * p, float cx, float cy, float r, float a0,
                 float a1, int count, float dot_r);
/** Pill / rounded rect. Falls back to a disc when w <= h. */
void amber__round_rect(vqe_path_t * p, float x, float y, float w, float h,
                       float r);

/* ---- nodes -------------------------------------------------------------- */

/** Absolute child with a fixed box, positioned at (x, y) in the parent. */
vqe_node_t *amber__abs(vqe_node_t * parent, int32_t x, int32_t y,
                       int32_t w, int32_t h);
/** Absolute vector-path child with a fixed box. Takes ownership of @p path. */
vqe_node_t *amber__path(vqe_node_t * parent, vqe_path_t * path,
                        int32_t vw, int32_t vh,
                        int32_t x, int32_t y, int32_t w, int32_t h,
                        vqe_color_t tint);
/** Vertical gradient on a plain node (opaque) or a path node (fill stays). */
void amber__grad(vqe_node_t * n, vqe_color_t top, vqe_color_t bottom);

/* ---- icons -------------------------------------------------------------- */

/** Glyph outline in a 24 x 24 view box. Caller owns the path. */
vqe_path_t *amber__icon_path(amber_icon_t icon);

/* ---- gauge arcs (ring, rings, dial share this) -------------------------- */

typedef struct {
    vqe_node_t *arc;        /**< sweep node                                  */
    vqe_node_t *cap0;       /**< start cap                                   */
    vqe_node_t *cap1;       /**< end cap                                     */
    int32_t     vw, vh;     /**< view box and node box                      */
    float       cx, cy;     /**< centre                                       */
    float       r_out, r_in;/**< outer / inner radius                         */
    int32_t     cap_d;      /**< rounded cap diameter                        */
} amber__gauge_t;

void amber__gauge_arc(amber__gauge_t * g, int32_t start, int32_t sweep,
                      int32_t value);

#endif /* AMBER_INTERNAL_H */
