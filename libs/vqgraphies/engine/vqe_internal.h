/**
 * @file vqe_internal.h
 * @brief Shared by the engine's source files. Not part of the public API.
 */

#ifndef VQE_INTERNAL_H
#define VQE_INTERNAL_H

#include "vqe.h"

/*============================================================================
 * CANVAS
 *===========================================================================*/

/* vqe_canvas_t is declared in vqe.h so hosts can paint a backdrop. */
void vqe__canvas_init(vqe_canvas_t * c, uint32_t * fb, int32_t w, int32_t h);
void vqe__canvas_set_stride(vqe_canvas_t * c, int32_t stride);
void vqe__canvas_fill(vqe_canvas_t * c, vqe_area_t area, vqe_color_t colour);
void vqe__canvas_rect(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                      vqe_color_t colour, uint8_t opa);
void vqe__canvas_border(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                        int16_t width, vqe_color_t colour, uint8_t opa);
void vqe__canvas_grad(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                      vqe_color_t top, vqe_color_t bottom, uint8_t opa);
void vqe__canvas_circle(vqe_canvas_t * c, int32_t cx, int32_t cy,
                        int32_t r, vqe_color_t colour, uint8_t opa);
void vqe__canvas_line(vqe_canvas_t * c, int32_t x1, int32_t y1,
                      int32_t x2, int32_t y2, int16_t width,
                      vqe_color_t colour, uint8_t opa);
void vqe__canvas_arc(vqe_canvas_t * c, int32_t cx, int32_t cy, int32_t r,
                     int32_t start_deg, int32_t end_deg, int16_t width,
                     vqe_color_t colour, uint8_t opa);
void vqe__canvas_text(vqe_canvas_t * c, vqe_font_t * font, const char * text,
                      vqe_area_t box, vqe_color_t colour,
                      vqe_text_align_t align);
void vqe__canvas_text_ex(vqe_canvas_t * c, vqe_font_t * font, const char * text,
                         vqe_area_t box, vqe_color_t colour,
                         vqe_text_align_t align, int8_t letter_space,
                         int8_t line_space, bool nowrap);
void vqe__canvas_border_sides(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                              int16_t width, vqe_color_t colour, uint8_t opa,
                              uint8_t sides);
void vqe__put_px(vqe_canvas_t * c, int32_t x, int32_t y,
                 vqe_color_t colour, uint8_t alpha);

/**
 * Replace the pixels inside a rounded rect with a blurred sample of what is
 * already there, so the result reads as frosted glass rather than a tinted
 * overlay.
 *
 * @param radius  blur radius in pixels, 1..; larger is softer and slower
 * @param opa     0..255, where 255 replaces the area outright and lower values
 *                blend the blur back toward whatever was there
 */
void vqe__canvas_frost(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                       int32_t blur, uint8_t opa);

/**
 * Blend a colour over a rounded rect with a vertical alpha ramp, strongest at
 * the top and gone by @p depth pixels down.
 *
 * This is the specular sheen of a glass edge: a sheet of glass catches light
 * along its upper rim, and that one highlight is most of what separates "a
 * translucent box" from "a piece of glass". Cheap: one alpha per row, then a
 * run of pixels.
 */
void vqe__canvas_veil(vqe_canvas_t * c, vqe_area_t area, int16_t radius,
                      int32_t depth, vqe_color_t colour, uint8_t opa);

vqe_area_t vqe__clip_intersect(vqe_area_t a, vqe_area_t b);
bool       vqe__clip_empty(vqe_area_t a);

/*============================================================================
 * FONT INTERNALS
 *===========================================================================*/

int32_t vqe__font_ascent(vqe_font_t * font);
void    vqe__font_blit(vqe_canvas_t * c, vqe_font_t * font, uint32_t cp,
                       int32_t pen_x, int32_t baseline_y, vqe_color_t colour);
/** Advance in pixels for one UTF-8 code point. */
int32_t vqe__font_advance(vqe_font_t * font, const char * utf8);
int32_t vqe__font_cp_advance(vqe_font_t * font, uint32_t cp);
/** Decode one code point; returns bytes consumed (0 at end of string). */
int32_t vqe__utf8_decode(const char * s, uint32_t * cp);

/**
 * Split text into lines that fit max_w. One word may be split when it is
 * wider than the box. Returns the line count. max_w <= 0 means no wrapping.
 */
void vqe__anim_forget(vqe_node_t * n);
void vqe__popup_forget(vqe_node_t * n);

void vqe__draw_path(vqe_canvas_t * c, vqe_node_t * n, vqe_area_t box);

int32_t vqe__font_wrap(vqe_font_t * font, const char * text, int32_t max_w,
                       const char ** starts, int32_t * lens, int32_t cap);

/*============================================================================
 * DRAW / LAYOUT INTERNALS
 *===========================================================================*/

void vqe__draw_node(vqe_canvas_t * c, vqe_node_t * node);
void vqe__layout_node(vqe_node_t * root, int32_t w, int32_t h);

/** Content box of a node, after padding. */
vqe_area_t vqe__content(vqe_node_t * node);

#endif /* VQE_INTERNAL_H */
