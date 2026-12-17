/**
 * @file vqg_kit.c
 * @brief Composed kits built from nodes + paint.
 */

#include "vqg/vqg_kit.h"
#include "vqg/vqg_node.h"
#include "vqg/vqg_paint.h"
#include "vqg/vqg_skin.h"

#include <stdio.h>
#include <string.h>

/*============================================================================
 * CHROME: STATUS STRIP, TOP APP BAR, BOTTOM NAVIGATION
 *
 * Three bars, three heights, all read from the skin's frame. They are built
 * here rather than in vqg_view.c because a bar is a *composition* — a strip
 * with two labels, a title row with a trailing slot — not a single control.
 *
 * Each bar repaints itself through the skin's roles, so wearing another skin
 * recolours it with no extra work. None of them hard-codes a height, a
 * colour, or a font size.
 *===========================================================================*/

vqg_status_kit_t vqg_kit_status(vqg_node_t * parent, const char * clock,
                                 const char * status, int32_t inset)
{
    vqg_status_kit_t kit = { 0 };
    if(!parent) return kit;

    /* The strip is chrome on the canvas, not a panel: no radius, no border,
     * no shadow. It sits at the absolute top so it reads as part of the
     * device rather than the page. */
    kit.root = vqg_node_new(parent);
    vqg_node_width(kit.root, VQG_PCT(100));
    vqg_node_height(kit.root, vqg_metric(VQG_BAR_STATUS) + (inset > 0 ? inset : 0));
    vqg_node_pad_hor(kit.root, vqg_metric(VQG_MARGIN));
    vqg_node_flow(kit.root, VQG_FLOW_ROW, VQG_ALIGN_BETWEEN, VQG_ALIGN_CENTER,
                  vqg_gap(VQG_GAP_SM));

    vqg_paint_fill(kit.root, VQG_ROLE_CANVAS);

    kit.clock = vqe_label(kit.root, clock ? clock : "",
                          vqg_face(VQG_TYPE_CAPTION),
                          vqg_color_of(VQG_ROLE_INK_SOFT));
    if(kit.clock) kit.clock->style.wrap = false;

    kit.status = vqe_label(kit.root, status ? status : "",
                           vqg_face(VQG_TYPE_CAPTION),
                           vqg_color_of(VQG_ROLE_INK_FAINT));
    if(kit.status) kit.status->style.wrap = false;

    return kit;
}

void vqg_kit_status_say(vqg_status_kit_t * kit, const char * clock,
                        const char * status)
{
    if(!kit) return;
    if(kit->clock)  vqg_node_say(kit->clock, clock ? clock : "");
    if(kit->status) vqg_node_say(kit->status, status ? status : "");
}

vqg_topbar_kit_t vqg_kit_topbar(vqg_node_t * parent, const char * title,
                                 const char * back_glyph)
{
    vqg_topbar_kit_t kit = { 0 };
    if(!parent) return kit;

    kit.root = vqg_node_new(parent);
    vqg_node_width(kit.root, VQG_PCT(100));
    vqg_node_height(kit.root, vqg_metric(VQG_BAR_TOP));
    vqg_node_pad_hor(kit.root, vqg_metric(VQG_MARGIN));
    vqg_node_flow(kit.root, VQG_FLOW_ROW, VQG_ALIGN_START, VQG_ALIGN_CENTER,
                  vqg_gap(VQG_GAP_SM));
    vqg_paint_fill(kit.root, VQG_ROLE_CANVAS);
    vqg_paint_divider_bottom(kit.root);

    if(back_glyph && back_glyph[0]) {
        kit.back = vqe_label(kit.root, back_glyph, vqg_face(VQG_TYPE_TITLE),
                             vqg_color_of(VQG_ROLE_INK));
        if(kit.back) {
            kit.back->style.wrap = false;
            /* A glyph has no visual box of its own, so it gets the touch
             * target through a hit margin instead of a drawn size. */
            vqg_node_hitbox(kit.back, vqg_metric(VQG_TOUCH) / 2);
            vqg_node_clickable(kit.back, true);
        }
    }

    kit.title = vqg_node_text(kit.root, title ? title : "", VQG_TYPE_TITLE);
    if(kit.title) {
        vqg_node_grow(kit.title, true);
        vqg_paint_text_as(kit.title, VQG_TYPE_TITLE, VQG_ROLE_INK);
    }

    kit.actions = vqg_node_new(kit.root);
    vqg_node_height(kit.actions, VQG_FIT_CONTENT);
    vqg_node_width(kit.actions, VQG_FIT_CONTENT);
    vqg_node_row(kit.actions, vqg_gap(VQG_GAP_XS));

    return kit;
}

void vqg_kit_topbar_say(vqg_topbar_kit_t * kit, const char * title)
{
    if(!kit || !kit->title) return;
    vqg_node_say(kit->title, title ? title : "");
}

vqg_node_t * vqg_kit_topbar_action(vqg_topbar_kit_t * kit, const char * glyph,
                                    vqg_tap_cb_t cb, void * user)
{
    if(!kit || !kit->actions) return NULL;

    vqg_node_t * act = vqe_label(kit->actions, glyph ? glyph : "",
                                 vqg_face(VQG_TYPE_TITLE),
                                 vqg_color_of(VQG_ROLE_INK_SOFT));
    if(!act) return NULL;

    act->style.wrap = false;
    vqg_node_hitbox(act, vqg_metric(VQG_TOUCH) / 2);
    vqg_node_clickable(act, true);
    if(cb) vqg_node_on_tap(act, cb, user);
    return act;
}

vqg_bottomtab_kit_t vqg_kit_bottomtab(vqg_node_t * parent, uint32_t count)
{
    vqg_bottomtab_kit_t kit = { 0 };
    if(!parent || count == 0) return kit;

    kit.root = vqg_node_new(parent);
    vqg_node_width(kit.root, VQG_PCT(100));
    vqg_node_height(kit.root, vqg_metric(VQG_BAR_BOTTOM));
    vqg_node_pad_hor(kit.root, vqg_metric(VQG_MARGIN));
    vqg_node_flow(kit.root, VQG_FLOW_ROW, VQG_ALIGN_START, VQG_ALIGN_CENTER, 0);
    vqg_paint_fill(kit.root, VQG_ROLE_SURFACE);
    vqg_paint_divider_top(kit.root);

    /* One row of equal destinations. The bar pads once on the outside; the
     * destinations then divide what is left, so the outer margin is not
     * applied again between them. */
    kit.row = vqg_node_new(kit.root);
    vqg_node_width(kit.row, VQG_PCT(100));
    vqg_node_height(kit.row, VQG_FIT_CONTENT);
    vqg_node_flow(kit.row, VQG_FLOW_ROW, VQG_ALIGN_START, VQG_ALIGN_CENTER, 0);

    kit.count = count;
    return kit;
}

vqg_tab_kit_t vqg_kit_tab_add(vqg_bottomtab_kit_t * kit, uint32_t index,
                               const char * glyph, const char * label,
                               vqg_tap_cb_t cb, void * user)
{
    vqg_tab_kit_t tab = { 0 };
    if(!kit || !kit->row || index >= kit->count) return tab;

    tab.root = vqg_node_new(kit->row);
    vqg_node_grow(tab.root, true);
    vqg_node_height(tab.root, VQG_FIT_CONTENT);
    vqg_node_column(tab.root, vqg_gap(VQG_GAP_XS));
    vqg_node_flow(tab.root, VQG_FLOW_COLUMN, VQG_ALIGN_CENTER,
                  VQG_ALIGN_CENTER, 2);
    vqg_node_pad(tab.root, vqg_gap(VQG_GAP_XS));
    vqg_node_clickable(tab.root, true);
    if(cb) vqg_node_on_tap(tab.root, cb, user);

    tab.glyph = vqe_label(tab.root, glyph ? glyph : "",
                          vqg_face(VQG_TYPE_TITLE),
                          vqg_color_of(VQG_ROLE_INK_FAINT));
    if(tab.glyph) tab.glyph->style.wrap = false;

    tab.label = vqe_label(tab.root, label ? label : "",
                          vqg_face(VQG_TYPE_CAPTION),
                          vqg_color_of(VQG_ROLE_INK_FAINT));
    if(tab.label) tab.label->style.wrap = false;

    /* First destination is active by default, the way a nav bar opens. */
    if(index == 0) kit->active = 0;
    if(index == kit->active) {
        if(tab.glyph) tab.glyph->style.text = vqg_color_of(VQG_ROLE_ACCENT);
        if(tab.label) tab.label->style.text = vqg_color_of(VQG_ROLE_ACCENT);
    }

    return tab;
}

void vqg_kit_bottomtab_select(vqg_bottomtab_kit_t * kit, uint32_t index)
{
    if(!kit || !kit->row || index >= kit->count) return;

    kit->active = index;

    /* Walk the destinations in order and repaint each one's ink. The bar owns
     * its children, so this is safe to call as often as a tab changes. */
    uint32_t i = 0;
    for(vqg_node_t * tab = kit->row->first; tab; tab = tab->next, i++) {
        bool on = (i == index);
        vqg_color_t ink = on ? vqg_color_of(VQG_ROLE_ACCENT)
                             : vqg_color_of(VQG_ROLE_INK_FAINT);
        for(vqe_node_t * child = tab->first; child; child = child->next) {
            child->style.text = ink;
        }
    }
}



vqg_header_kit_t vqg_kit_header(vqg_node_t * parent,
                                const char * eyebrow,
                                const char * title,
                                const char * chip_text,
                                vqg_tone_t chip_tone)
{
    vqg_header_kit_t kit = { 0 };
    if(!parent) return kit;

    kit.root = vqg_node_new(parent);
    vqg_node_width(kit.root, VQG_PCT(100));
    vqg_node_height(kit.root, VQG_FIT_CONTENT);
    vqg_node_flow(kit.root, VQG_FLOW_ROW, VQG_ALIGN_START, VQG_ALIGN_CENTER,
                  vqg_gap(VQG_GAP_MD));

    vqg_node_t * stack = vqg_node_new(kit.root);
    vqg_node_grow(stack, true);
    vqg_node_height(stack, VQG_FIT_CONTENT);
    vqg_node_column(stack, 2);

    if(eyebrow && eyebrow[0]) {
        kit.eyebrow = vqg_node_text(stack, eyebrow, VQG_TYPE_CAPTION);
        kit.eyebrow->style.letter_space = 2;
    }

    kit.title = vqg_node_text(stack, title ? title : "", VQG_TYPE_TITLE);

    if(chip_text && chip_text[0]) {
        kit.chip = vqg_node_chip(kit.root, chip_text, chip_tone);
    }

    return kit;
}

/*============================================================================
 * PANEL + ROWS
 *===========================================================================*/

vqg_node_t * vqg_kit_panel(vqg_node_t * parent, const char * title)
{
    if(!parent) return NULL;

    vqg_node_t * panel = vqg_node_surface(parent, VQG_DEPTH_RAISED);
    vqg_node_width(panel, VQG_PCT(100));
    vqg_node_height(panel, VQG_FIT_CONTENT);
    vqg_node_column(panel, 0);
    vqg_node_pad(panel, 0);

    if(title && title[0]) {
        vqg_node_t * head = vqg_node_new(panel);
        vqg_node_width(head, VQG_PCT(100));
        vqg_node_height(head, VQG_FIT_CONTENT);
        vqg_node_pad(head, vqg_gap(VQG_GAP_MD));
        vqg_node_pad_hor(head, vqg_gap(VQG_GAP_LG));

        vqg_node_t * label = vqg_node_text(head, title, VQG_TYPE_LABEL);
        vqg_node_fill_width(label);

        vqg_paint_divider_bottom(head);
    }

    return panel;
}

vqg_row_kit_t vqg_kit_row(vqg_node_t * panel,
                          const char * title,
                          const char * detail,
                          const char * tail_text,
                          vqg_tone_t tail_tone)
{
    vqg_row_kit_t row = { 0 };
    if(!panel) return row;

    row.root = vqg_node_new(panel);
    vqg_node_width(row.root, VQG_PCT(100));
    vqg_node_height(row.root, VQG_FIT_CONTENT);
    vqg_node_pad(row.root, vqg_gap(VQG_GAP_MD));
    vqg_node_pad_hor(row.root, vqg_gap(VQG_GAP_LG));
    vqg_node_flow(row.root, VQG_FLOW_ROW, VQG_ALIGN_START, VQG_ALIGN_CENTER,
                  vqg_gap(VQG_GAP_MD));
    vqg_paint_divider_bottom(row.root);

    vqg_node_t * stack = vqg_node_new(row.root);
    vqg_node_grow(stack, true);
    vqg_node_height(stack, VQG_FIT_CONTENT);
    vqg_node_column(stack, 2);

    row.title = vqg_node_text(stack, title ? title : "", VQG_TYPE_BODY);
    vqg_paint_text_as(row.title, VQG_TYPE_BODY, VQG_ROLE_INK);

    if(detail && detail[0]) {
        row.detail = vqg_node_text(stack, detail, VQG_TYPE_CAPTION);
    }

    if(tail_text && tail_text[0]) {
        row.tail = vqg_node_chip(row.root, tail_text, tail_tone);
    }

    return row;
}

/*============================================================================
 * STAT TILE
 *===========================================================================*/

vqg_stat_kit_t vqg_kit_stat(vqg_node_t * parent,
                            const char * caption,
                            const char * value,
                            const char * delta_text,
                            vqg_tone_t delta_tone)
{
    vqg_stat_kit_t kit = { 0 };
    if(!parent) return kit;

    kit.root = vqg_node_surface(parent, VQG_DEPTH_RAISED);
    vqg_node_width(kit.root, VQG_FIT_CONTENT);
    vqg_node_height(kit.root, VQG_FIT_CONTENT);
    vqg_node_column(kit.root, vqg_gap(VQG_GAP_XS) + 2);
    vqg_node_pad(kit.root, vqg_gap(VQG_GAP_MD));

    kit.caption = vqg_node_text(kit.root, caption ? caption : "", VQG_TYPE_CAPTION);
    kit.caption->style.letter_space = 1;

    kit.value = vqg_node_text(kit.root, value ? value : "--", VQG_TYPE_TITLE);

    if(delta_text && delta_text[0]) {
        vqg_node_t * wrap = vqg_node_new(kit.root);
        vqg_node_height(wrap, VQG_FIT_CONTENT);
        vqg_node_row(wrap, vqg_gap(VQG_GAP_XS));
        kit.delta = vqg_node_chip(wrap, delta_text, delta_tone);
    }

    return kit;
}

void vqg_kit_stat_update(vqg_stat_kit_t * kit, const char * value,
                         const char * delta_text, vqg_tone_t delta_tone)
{
    if(!kit) return;

    if(kit->value && value) vqg_node_say(kit->value, value);

    if(kit->delta) {
        if(delta_text && delta_text[0]) {
            vqg_paint_chip(kit->delta, delta_tone);
            if(kit->delta->first) vqg_node_say(kit->delta->first, delta_text);
            else vqg_node_say(kit->delta, delta_text);
        }
        else {
            vqg_node_drop(kit->delta);
            kit->delta = NULL;
        }
    }
}

/*============================================================================
 * GRID
 *===========================================================================*/

#define VQG_MAX_GRIDS 16

typedef struct {
    vqg_node_t * grid;
    vqg_node_t * row;
    int32_t      column;
    int32_t      columns;
    int32_t      gap;
} grid_state_t;

static grid_state_t s_grids[VQG_MAX_GRIDS];

static grid_state_t * grid_of(vqg_node_t * grid, bool create)
{
    for(int i = 0; i < VQG_MAX_GRIDS; i++)
        if(s_grids[i].grid == grid) return &s_grids[i];

    if(!create) return NULL;

    for(int i = 0; i < VQG_MAX_GRIDS; i++) {
        if(!s_grids[i].grid) {
            memset(&s_grids[i], 0, sizeof(s_grids[i]));
            s_grids[i].grid = grid;
            return &s_grids[i];
        }
    }
    return NULL;
}

vqg_node_t * vqg_kit_grid(vqg_node_t * parent, uint32_t columns, int32_t gap)
{
    if(!parent || columns == 0) return NULL;

    vqg_node_t * grid = vqg_node_new(parent);
    vqg_node_width(grid, VQG_PCT(100));
    vqg_node_height(grid, VQG_FIT_CONTENT);
    vqg_node_column(grid, gap);

    grid_state_t * st = grid_of(grid, true);
    if(st) {
        st->columns = (int32_t)columns;
        st->gap = gap;
    }

    return grid;
}

vqg_node_t * vqg_kit_grid_cell(vqg_node_t * grid)
{
    if(!grid) return NULL;

    grid_state_t * st = grid_of(grid, true);
    if(!st) return NULL;

    if(!st->row || st->column >= st->columns) {
        st->row = vqg_node_new(grid);
        vqg_node_width(st->row, VQG_PCT(100));
        vqg_node_height(st->row, VQG_FIT_CONTENT);
        vqg_node_row(st->row, st->gap);
        st->column = 0;
    }

    vqg_node_t * cell = vqg_node_new(st->row);
    vqg_node_grow(cell, true);
    vqg_node_height(cell, VQG_FIT_CONTENT);
    st->column++;
    return cell;
}

/*============================================================================
 * GAUGE
 *===========================================================================*/

vqg_gauge_kit_t vqg_kit_gauge(vqg_node_t * parent, int32_t size,
                              const char * caption)
{
    vqg_gauge_kit_t kit = { 0 };
    if(!parent) return kit;

    kit.root = vqg_node_new(parent);
    vqg_node_size(kit.root, size, size);

    kit.arc = vqe_arc(kit.root);
    vqe_node_set_size(kit.arc, size, size);
    kit.arc->flags &= ~VQE_FLAG_CLICKABLE;

    int32_t w = size >= 140 ? vqg_metric(VQG_STROKE_THICK) * 4 : 10;
    kit.arc->style.border_w = (int16_t)w;
    kit.arc->style.track = vqg_color_of(VQG_ROLE_SURFACE_LO);
    kit.arc->style.accent = vqg_color_of(VQG_ROLE_ACCENT);
    vqe_node_set_range(kit.arc, 0, 100);
    vqe_node_set_value(kit.arc, 0);

    kit.reading = vqg_node_text(kit.root, "0%", VQG_TYPE_TITLE);
    kit.reading->style.text_align = VQE_TEXT_CENTER;
    vqg_node_width(kit.reading, VQG_PCT(100));
    vqg_node_trail(kit.reading, VQG_ALIGN_CENTER, VQG_ALIGN_CENTER, 0, 2);

    if(caption && caption[0]) {
        kit.caption = vqg_node_text(kit.root, caption, VQG_TYPE_CAPTION);
        kit.caption->style.text_align = VQE_TEXT_CENTER;
        vqg_node_width(kit.caption, VQG_PCT(100));
        vqg_node_trail(kit.caption, VQG_ALIGN_CENTER, VQG_ALIGN_END, 0, -6);
    }

    return kit;
}

void vqg_kit_gauge_set(vqg_gauge_kit_t * kit, int32_t pct, const char * reading)
{
    if(!kit || !kit->arc) return;

    if(pct < 0) pct = 0;
    if(pct > 100) pct = 100;

    vqe_node_set_value(kit->arc, pct);

    if(kit->reading) {
        if(reading) {
            vqg_node_say(kit->reading, reading);
        }
        else {
            char buf[8];
            snprintf(buf, sizeof(buf), "%d%%", (int)pct);
            vqg_node_say(kit->reading, buf);
        }
    }
}

/*============================================================================
 * TREND
 *===========================================================================*/

vqg_trend_kit_t vqg_kit_trend(vqg_node_t * parent, uint32_t points,
                              int32_t min, int32_t max, vqg_tone_t tone)
{
    vqg_trend_kit_t kit = { 0 };
    if(!parent) return kit;

    if(points < 2) points = 2;

    kit.chart = vqe_chart(parent);
    vqg_node_width(kit.chart, VQG_PCT(100));
    vqg_node_height(kit.chart, 140);

    vqg_color_t fill, ink;
    vqg_tone_pair(tone, &fill, &ink);
    if(tone == VQG_TONE_ACCENT) ink = vqg_color_of(VQG_ROLE_ACCENT);

    kit.chart->style.accent = ink;
    kit.chart->style.track = vqg_color_of(VQG_ROLE_HAIRLINE);
    kit.chart->min = min;
    kit.chart->max = max;

    kit.root = kit.chart;
    return kit;
}

void vqg_kit_trend_push(vqg_trend_kit_t * kit, int32_t value)
{
    if(kit && kit->chart) vqe_node_add_point(kit->chart, value);
}

void vqg_kit_trend_fill(vqg_trend_kit_t * kit, const int32_t * values, uint32_t count)
{
    if(!kit || !kit->chart || !values) return;
    for(uint32_t i = 0; i < count; i++)
        vqe_node_add_point(kit->chart, values[i]);
}

/*============================================================================
 * SEGMENTS
 *===========================================================================*/

vqg_node_t * vqg_kit_segments(vqg_node_t * parent, uint32_t count, int32_t gap)
{
    if(!parent) return NULL;

    vqg_node_t * seg = vqg_node_surface(parent, VQG_DEPTH_SUNKEN);
    vqg_node_width(seg, VQG_PCT(100));
    vqg_node_height(seg, VQG_FIT_CONTENT);
    vqg_node_row(seg, gap);
    vqg_node_pad(seg, gap / 2);
    (void)count;

    return seg;
}

vqg_node_t * vqg_kit_segment(vqg_node_t * segments, const char * label, bool active)
{
    if(!segments) return NULL;

    vqg_node_t * node = vqg_node_new(segments);
    vqg_node_grow(node, true);
    vqg_node_height(node, VQG_FIT_CONTENT);
    vqg_paint_surface(node, active ? VQG_DEPTH_RAISED : VQG_DEPTH_FLAT);
    vqg_node_round(node, VQG_RADIUS_MD);

    if(!active) {
        node->style.bg_opa = 0;
        node->style.shadow_w = 0;
        node->style.shadow_opa = 0;
        node->style.border_w = 0;
    }

    vqg_node_pad(node, vqg_gap(VQG_GAP_XS) + 4);
    vqg_node_flow(node, VQG_FLOW_ROW, VQG_ALIGN_CENTER, VQG_ALIGN_CENTER, 0);
    node->style.pad_left = node->style.pad_right = (int16_t)vqg_gap(VQG_GAP_SM);

    vqg_node_t * text = vqe_label(node, label ? label : "",
                                  vqg_face(VQG_TYPE_LABEL),
                                  vqg_color_of(active ? VQG_ROLE_INK
                                                      : VQG_ROLE_INK_SOFT));
    text->flags &= ~VQE_FLAG_CLICKABLE;
    text->style.text_align = VQE_TEXT_CENTER;

    return node;
}
