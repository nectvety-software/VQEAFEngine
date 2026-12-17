/**
 * @file vqg_skin.c
 * @brief Skin presets, registry, fonts and token resolution.
 */

#include "vqg/vqg_skin.h"
#include "vqg/vqg_node.h"

#include <stdio.h>
#include <string.h>

#define VQG_MAX_SKINS 16

typedef struct {
    const vqg_skin_t * skin;
    char               name[24];
} vqg_skin_slot_t;

static vqg_skin_slot_t  s_slots[VQG_MAX_SKINS];
static uint32_t         s_slot_count;
static const vqg_skin_t * s_current;

void vqg__repaint_tree(vqg_node_t * root);
const vqg_type_ramp_t * vqg__type_ramp(void);

/*============================================================================
 * FONTS
 *===========================================================================*/

#define VQG_FONT_FILE "engine/fonts/Montserrat-Medium.ttf"

static vqe_font_t * face_at(int32_t px)
{
    return vqe_font_open(VQG_FONT_FILE, px);
}

static void ramp_type(vqg_type_ramp_t * t, int32_t display, int32_t title,
                      int32_t subtitle, int32_t body, int32_t label,
                      int32_t caption)
{
    t->face[VQG_TYPE_DISPLAY]  = face_at(display);
    t->face[VQG_TYPE_TITLE]    = face_at(title);
    t->face[VQG_TYPE_SUBTITLE] = face_at(subtitle);
    t->face[VQG_TYPE_BODY]     = face_at(body);
    t->face[VQG_TYPE_LABEL]    = face_at(label);
    t->face[VQG_TYPE_CAPTION]  = face_at(caption);

    t->letter_space[VQG_TYPE_DISPLAY]  = -1;
    t->letter_space[VQG_TYPE_TITLE]    = 0;
    t->letter_space[VQG_TYPE_SUBTITLE] = 0;
    t->letter_space[VQG_TYPE_BODY]     = 0;
    t->letter_space[VQG_TYPE_LABEL]    = 1;
    t->letter_space[VQG_TYPE_CAPTION]  = 1;

    t->line_space[VQG_TYPE_DISPLAY]  = 0;
    t->line_space[VQG_TYPE_TITLE]    = 2;
    t->line_space[VQG_TYPE_SUBTITLE] = 2;
    t->line_space[VQG_TYPE_BODY]     = 4;
    t->line_space[VQG_TYPE_LABEL]    = 0;
    t->line_space[VQG_TYPE_CAPTION]  = 0;
}

static void ramp_metrics(vqg_metric_ramp_t * m, int32_t xs, int32_t sm,
                         int32_t md, int32_t lg, int32_t xl, int32_t r_sm,
                         int32_t r_md, int32_t r_lg, int32_t r_pill,
                         int32_t hair, int32_t thick, int32_t e_sm,
                         int32_t e_md, int32_t e_lg)
{
    m->v[VQG_GAP_XS]       = xs;
    m->v[VQG_GAP_SM]       = sm;
    m->v[VQG_GAP_MD]       = md;
    m->v[VQG_GAP_LG]       = lg;
    m->v[VQG_GAP_XL]       = xl;
    m->v[VQG_RADIUS_SM]    = r_sm;
    m->v[VQG_RADIUS_MD]    = r_md;
    m->v[VQG_RADIUS_LG]    = r_lg;
    m->v[VQG_RADIUS_PILL]  = r_pill;
    m->v[VQG_STROKE_HAIR]  = hair;
    m->v[VQG_STROKE_THICK] = thick;
    m->v[VQG_ELEV_SM]      = e_sm;
    m->v[VQG_ELEV_MD]      = e_md;
    m->v[VQG_ELEV_LG]      = e_lg;
}

/**
 * The layout frame: screen margin, card padding, action padding, touch
 * target, and the three chrome bar heights.
 *
 * Kept in its own helper because it answers a different question from
 * ramp_metrics. The gaps are the rhythm *between* things; these are the
 * distances *around* them. A skin can borrow the rhythm of one design and
 * the frame of another, so the two are not passed in one call.
 */
static void ramp_frame(vqg_metric_ramp_t * m, int32_t margin, int32_t pad_card,
                       int32_t pad_action, int32_t touch, int32_t bar_status,
                       int32_t bar_top, int32_t bar_bottom)
{
    m->v[VQG_MARGIN]     = margin;
    m->v[VQG_PAD_CARD]   = pad_card;
    m->v[VQG_PAD_ACTION] = pad_action;
    m->v[VQG_TOUCH]      = touch;
    m->v[VQG_BAR_STATUS] = bar_status;
    m->v[VQG_BAR_TOP]    = bar_top;
    m->v[VQG_BAR_BOTTOM] = bar_bottom;
}

static void ramp_palette(vqg_color_t * p, uint32_t canvas, uint32_t surface,
                         uint32_t surface_hi, uint32_t surface_lo,
                         uint32_t ink, uint32_t ink_soft, uint32_t ink_faint,
                         uint32_t accent, uint32_t accent_hi,
                         uint32_t on_accent, uint32_t hairline,
                         uint32_t positive, uint32_t caution,
                         uint32_t negative, uint32_t info)
{
    p[VQG_ROLE_CANVAS]     = vqe_hex(canvas);
    p[VQG_ROLE_SURFACE]    = vqe_hex(surface);
    p[VQG_ROLE_SURFACE_HI] = vqe_hex(surface_hi);
    p[VQG_ROLE_SURFACE_LO] = vqe_hex(surface_lo);
    p[VQG_ROLE_INK]        = vqe_hex(ink);
    p[VQG_ROLE_INK_SOFT]   = vqe_hex(ink_soft);
    p[VQG_ROLE_INK_FAINT]  = vqe_hex(ink_faint);
    p[VQG_ROLE_ACCENT]     = vqe_hex(accent);
    p[VQG_ROLE_ACCENT_HI]  = vqe_hex(accent_hi);
    p[VQG_ROLE_ON_ACCENT]  = vqe_hex(on_accent);
    p[VQG_ROLE_HAIRLINE]   = vqe_hex(hairline);
    p[VQG_ROLE_POSITIVE]   = vqe_hex(positive);
    p[VQG_ROLE_CAUTION]    = vqe_hex(caution);
    p[VQG_ROLE_NEGATIVE]   = vqe_hex(negative);
    p[VQG_ROLE_INFO]       = vqe_hex(info);
}

/*============================================================================
 * PRESETS
 *===========================================================================*/

static vqg_skin_t s_aurora;
static vqg_skin_t s_ember;
static vqg_skin_t s_graphite;
static vqg_skin_t s_paper;
static vqg_skin_t s_terminal;
static vqg_skin_t s_glass;
static vqg_skin_t s_material;
static vqg_skin_t s_material_night;
static bool s_init_done;

static void init_presets(void)
{
    if(s_init_done) return;
    s_init_done = true;

    /* ---- Aurora ---- */
    s_aurora.name = "aurora";
    s_aurora.summary = "Light, airy, cool indigo accents";
    s_aurora.light = true;
    ramp_palette(s_aurora.palette,
                 0xF5F6FA, 0xFFFFFF, 0xF0F2F8, 0xE6E9F2,
                 0x14161C, 0x51576A, 0x767D91,
                 0x4F5BD5, 0x7B84F0, 0xFFFFFF,
                 0xE2E5EF, 0x1E9E6A, 0xC7860A, 0xD3453C, 0x2B7EC4);
    ramp_type(&s_aurora.type, 40, 22, 18, 14, 14, 12);
    ramp_metrics(&s_aurora.metrics, 4, 8, 16, 24, 36, 8, 14, 22, 100,
                 1, 2, 6, 14, 28);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_aurora.metrics, 16, 24, 24, 48, 24, 56, 72);
    s_aurora.shape = (vqg_shape_traits_t){ false, false, false, 0, 0, false };

    /* ---- Ember ---- */
    s_ember.name = "ember";
    s_ember.summary = "Dark, warm, glowing amber highlight";
    s_ember.light = false;
    ramp_palette(s_ember.palette,
                 0x0B0C0F, 0x14161B, 0x1D2028, 0x101216,
                 0xF3EFE8, 0xB3AEA4, 0x6F6A62,
                 0xF09B3C, 0xFFC46B, 0x1A1206,
                 0x2A2D36, 0x59C08A, 0xE8B44C, 0xE5645C, 0x59A6D8);
    ramp_type(&s_ember.type, 40, 22, 18, 14, 14, 12);
    ramp_metrics(&s_ember.metrics, 4, 8, 16, 24, 40, 8, 16, 24, 100,
                 1, 2, 10, 22, 40);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_ember.metrics, 16, 24, 24, 48, 24, 56, 72);
    s_ember.shape = (vqg_shape_traits_t){ false, false, false, 0, 0, false };

    /* ---- Graphite ---- */
    s_graphite.name = "graphite";
    s_graphite.summary = "Dark neutral, restrained, product-grade";
    s_graphite.light = false;
    ramp_palette(s_graphite.palette,
                 0x121417, 0x191C21, 0x22262C, 0x0E1013,
                 0xEDEFF2, 0x9AA1AC, 0x6B7280,
                 0x5B8DEF, 0x86ABF4, 0x0B1220,
                 0x2C3138, 0x4CC38A, 0xD9A441, 0xE06B62, 0x4E9FD6);
    ramp_type(&s_graphite.type, 36, 20, 16, 14, 12, 10);
    ramp_metrics(&s_graphite.metrics, 4, 10, 18, 26, 40, 6, 10, 16, 100,
                 1, 2, 0, 0, 0);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_graphite.metrics, 16, 26, 26, 48, 24, 56, 64);
    s_graphite.shape = (vqg_shape_traits_t){ false, true, false, 0, 0, false };

    /* ---- Paper ---- */
    s_paper.name = "paper";
    s_paper.summary = "Warm off-white, ink black, editorial calm";
    s_paper.light = true;
    ramp_palette(s_paper.palette,
                 0xF3EDE2, 0xFBF7F0, 0xFFFFFF, 0xE8E0D2,
                 0x241F1A, 0x5A5248, 0x79715F,
                 0x9E3B2E, 0xC0563F, 0xFBF7F0,
                 0xDCD3C4, 0x3E7A4E, 0xB07A1E, 0xA33A32, 0x2F6C8F);
    ramp_type(&s_paper.type, 36, 22, 16, 14, 12, 10);
    ramp_metrics(&s_paper.metrics, 5, 10, 18, 28, 42, 2, 4, 6, 8,
                 1, 2, 0, 0, 0);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_paper.metrics, 20, 28, 28, 48, 24, 60, 72);
    s_paper.shape = (vqg_shape_traits_t){ false, true, true, 0, 0, false };

    /* ---- Terminal ---- */
    s_terminal.name = "terminal";
    s_terminal.summary = "Pure black, phosphor green, hard corners";
    s_terminal.light = false;
    ramp_palette(s_terminal.palette,
                 0x000000, 0x0A0F0A, 0x12200F, 0x050805,
                 0xC8F5C4, 0x8FD089, 0x4F7A4C,
                 0x46E07A, 0x7BFFA6, 0x00160A,
                 0x1E3A20, 0x46E07A, 0xD8E04A, 0xFF5F56, 0x4FC9E0);
    ramp_type(&s_terminal.type, 36, 20, 16, 14, 12, 10);
    ramp_metrics(&s_terminal.metrics, 4, 8, 14, 20, 28, 0, 0, 0, 0,
                 1, 2, 0, 0, 0);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_terminal.metrics, 16, 20, 20, 48, 24, 52, 64);
    s_terminal.shape = (vqg_shape_traits_t){ true, true, true, 0, 0, false };

    /* ---- Glass ----
     *
     * The challenge with glass is legibility: a translucent pane over a busy
     * backdrop lets the backdrop win. Two decisions fix that.
     *
     * 1. Ink is near-black rather than mid-grey, and surfaces stay *light*
     *    even when frosted, because the blur averages the backdrop down to a
     *    soft mid-tone and dark text on it holds up.
     * 2. The frosted fill is strong (over 90% of the sample) so the pane is
     *    genuinely diffusing what is behind it, not just tinting it.
     *
     * The palette is a cool blue-lilac with one warm coral accent for
     * contrast; every tint is a wash over white so it reads as dyed glass
     * rather than paint. */
    s_glass.name = "glass";
    s_glass.summary = "Frosted panes, blurred backdrop, soft rim light";
    s_glass.light = true;
    /* The hairline is darker than a typical light skin's: a glass pane's rim
     * sits on a frosted, colour-cast backdrop rather than on white, so a very
     * pale hairline disappears where a white canvas would still show it.
     *
     * The accent is also a shade deeper than the lilac-violet it wants to be.
     * A chip tints its fill toward the accent, so the chip band lands between
     * accent and white — and at 0x5A5FE0 the white ink on that band fell to
     * 4.2:1, under the 4.5 target. Deeper accent keeps the band dark enough
     * for white ink while staying unmistakably violet. */
    ramp_palette(s_glass.palette,
                 0xE9ECF5, 0xF7F8FC, 0xFFFFFF, 0xDCE0EC,
                 0x12141C, 0x4A5165, 0x707992,
                 0x4A4FD0, 0x8E92F5, 0xFFFFFF,
                 0xC3C9DC, 0x1B8F63, 0xB57812, 0xC93B33, 0x2A73B8);
    ramp_type(&s_glass.type, 40, 22, 18, 14, 14, 12);
    ramp_metrics(&s_glass.metrics, 5, 10, 18, 28, 44, 10, 18, 26, 100,
                 1, 2, 14, 30, 48);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_glass.metrics, 20, 28, 28, 48, 24, 60, 80);
    s_glass.shape = (vqg_shape_traits_t){ false, false, false, 12, 178, false };

    /* ---- Material 3 (light) ----
     *
     * The point of Material 3 is *tonal* colour, not "a colour": surfaces get
     * their distinction from a shared neutral ramp with a hint of the brand
     * hue in it, and a single vivid accent is spent sparingly on the one
     * action that matters. That is why the surfaces here are not white —
     * white is M2. They walk 0xFEF7FF -> 0xF7F2FA -> 0xE6E0E9, which are the
     * M3 baseline neutral-98/96/90 tones carrying a violet tint.
     *
     * Values follow the M3 baseline palette (purple source), because a
     * reference palette is what makes a skin recognisable. The hard part is
     * the *tier assignment*: M3's light scheme puts its lightest tone on the
     * page and steps *darker* as containers rise, which is the opposite of
     * every other skin here. Mapping our roles onto that ramp gives:
     *
     *   canvas      surface-container-lowest  0xEDE7F3  (the page)
     *   surface     surface                  0xFEF7FF  (cards, lighter)
     *   surface_hi  white                    0xFFFFFF  (menus, dialogs)
     *   surface_lo  a tone below the page    0xE2DCE9  (fields, tracks)
     *   ink         on-surface               0x1D1B20
     *   accent      primary                  0x6750A4
     *   on_accent   on-primary               0xFFFFFF
     *
     * The page is three container steps below the card so the step is 34 luma
     * rather than the 6 that a literal surface/surface-container mapping
     * gives. At 6 a card is effectively invisible, which defeats the point.
     *
     * Two deliberate departures from the raw spec:
     *
     * - The hairline is 0xC4BED0 rather than the spec's outline-variant at
     *   40 %. This vocabulary has no opacity on hairlines and the contrast
     *   gate needs 1.2 against the surface; the spec value lands at 1.19 on
     *   a container tone and fails by a rounding error.
     * - `pill_actions` is set, so a filled button is a pill while a text
     *   field keeps its 4 dp corner. M3 draws both shapes; one radius cannot.
     */
    s_material.name = "material";
    s_material.summary = "Material 3: tonal surfaces, violet primary, pill actions";
    s_material.light = true;
    ramp_palette(s_material.palette,
                 0xEDE7F3, 0xFEF7FF, 0xFFFFFF, 0xE2DCE9,
                 0x1D1B20, 0x49454F, 0x79747E,
                 0x6750A4, 0x7F67BE, 0xFFFFFF,
                 0xC4BED0, 0x386A20, 0x7D5260, 0xB3261E, 0x0061A4);
    /* M3's type scale is deliberately tighter than this vocabulary's other
     * presets: a 45 display, 22 headline, 16 title, 14 body. The M3 body is
     * 14 rather than 16 because this vocabulary's BODY is the card's reading
     * size and the reference card layout is dense. */
    ramp_type(&s_material.type, 45, 22, 18, 14, 14, 12);
    /* M3 metrics are 4 dp grid: 4/8/16/24/32. Radii 4 (field), 12 (card),
     * 28 (dialog), pill. Elevation is a shadow *blur* in this engine, so the
     * M3 levels 1/3/6 dp become 8/14/22 px of blur. */
    ramp_metrics(&s_material.metrics, 4, 8, 16, 24, 32, 4, 12, 28, 100,
                 1, 2, 8, 14, 22);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_material.metrics, 16, 16, 24, 48, 24, 64, 80);
    s_material.shape = (vqg_shape_traits_t){ false, false, false, 0, 0, true };

    /* ---- Material 3 (dark) ----
     *
     * Not "the light palette inverted": M3's dark scheme is its own set of
     * tones, and getting it right matters. Surfaces get *lighter* as they
     * rise, which is the opposite of shadow-based depth and the reason a dark
     * M3 screen looks layered rather than flat:
     *
     *   canvas      surface-container-lowest  0x111015
     *   surface     surface                  0x1D1B20  (a step up)
     *   surface_hi  surface-container-highest 0x36343B  (two steps up)
     *   surface_lo  between the two          0x2A2731
     *
     * The step has to be *seen*. The spec's surface to surface-container is
     * 1 luma on a near-black base and reads as flat; the ramp is widened here
     * so a card is +2 and a raised panel +6 over it. The hairline is likewise
     * lifted to 0x5A5563, because outline-variant at 0x49454F is 1.7 against
     * the card — a border you cannot see is not a border.
     *
     * The primary moves too. In the dark scheme M3 uses primary-80 rather
     * than primary-40: a mid violet on a dark surface is too low contrast to
     * read as an action, and the on-primary ink flips to the deep tone.
     */
    s_material_night.name = "material-night";
    s_material_night.summary = "Material 3 dark: layered tones, primary-80";
    s_material_night.light = false;
    ramp_palette(s_material_night.palette,
                 0x111015, 0x1D1B20, 0x36343B, 0x2A2731,
                 0xE6E0E9, 0xCAC4D0, 0xA9A4B0,
                 0xD0BCFF, 0xEADDFF, 0x381E72,
                 0x5A5563, 0x8BD17C, 0xF2B8C6, 0xF2B8B5, 0x9EC9F0);
    ramp_type(&s_material_night.type, 45, 22, 18, 14, 14, 12);
    ramp_metrics(&s_material_night.metrics, 4, 8, 16, 24, 32, 4, 12, 28, 100,
                 1, 2, 8, 14, 22);
    /* frame: margin, card pad, action pad, touch target, three bars */
    ramp_frame(&s_material_night.metrics, 16, 16, 24, 48, 24, 64, 80);
    s_material_night.shape = (vqg_shape_traits_t){ false, false, false, 0, 0,
                                                   true };
}

/*============================================================================
 * PUBLIC: PRESETS
 *===========================================================================*/

const vqg_skin_t * vqg_skin_preset_aurora(void)   { init_presets(); return &s_aurora; }
const vqg_skin_t * vqg_skin_preset_ember(void)    { init_presets(); return &s_ember; }
const vqg_skin_t * vqg_skin_preset_graphite(void) { init_presets(); return &s_graphite; }
const vqg_skin_t * vqg_skin_preset_paper(void)    { init_presets(); return &s_paper; }
const vqg_skin_t * vqg_skin_preset_terminal(void) { init_presets(); return &s_terminal; }
const vqg_skin_t * vqg_skin_preset_glass(void)    { init_presets(); return &s_glass; }
const vqg_skin_t * vqg_skin_preset_material(void) { init_presets(); return &s_material; }
const vqg_skin_t * vqg_skin_preset_material_night(void){ init_presets(); return &s_material_night; }

static const vqg_skin_t * (*const s_presets[])(void) = {
    vqg_skin_preset_aurora,
    vqg_skin_preset_ember,
    vqg_skin_preset_graphite,
    vqg_skin_preset_paper,
    vqg_skin_preset_terminal,
    vqg_skin_preset_glass,
    vqg_skin_preset_material,
    vqg_skin_preset_material_night,
};

#define PRESET_COUNT ((uint32_t)(sizeof(s_presets) / sizeof(s_presets[0])))

uint32_t vqg_skin_preset_count(void) { return PRESET_COUNT; }

const vqg_skin_t * vqg_skin_preset_at(uint32_t index)
{
    return index < PRESET_COUNT ? s_presets[index]() : NULL;
}

/*============================================================================
 * PUBLIC: REGISTRY
 *===========================================================================*/

int32_t vqg_skin_enroll(const vqg_skin_t * skin)
{
    if(!skin || !skin->name) return -1;

    for(uint32_t i = 0; i < s_slot_count; i++) {
        if(strcmp(s_slots[i].name, skin->name) == 0) {
            s_slots[i].skin = skin;
            return (int32_t)i;
        }
    }

    if(s_slot_count >= VQG_MAX_SKINS) return -1;

    vqg_skin_slot_t * slot = &s_slots[s_slot_count];
    slot->skin = skin;
    snprintf(slot->name, sizeof(slot->name), "%s", skin->name);
    return (int32_t)s_slot_count++;
}

const vqg_skin_t * vqg_skin_find(const char * name)
{
    if(!name) return NULL;
    for(uint32_t i = 0; i < s_slot_count; i++)
        if(strcmp(s_slots[i].name, name) == 0) return s_slots[i].skin;
    return NULL;
}

const vqg_skin_t * vqg_skin_current(void)
{
    if(!s_current) s_current = vqg_skin_preset_aurora();
    return s_current;
}

bool vqg_skin_wear_skin(const vqg_skin_t * skin)
{
    if(!skin) return false;
    s_current = skin;
    vqg__repaint_tree(NULL);
    return true;
}

bool vqg_skin_wear(const char * name)
{
    const vqg_skin_t * skin = vqg_skin_find(name);
    return skin ? vqg_skin_wear_skin(skin) : false;
}

const vqg_skin_t * vqg_skin_cycle(int32_t delta)
{
    if(delta == 0) return vqg_skin_current();

    uint32_t n = PRESET_COUNT;
    uint32_t idx = 0;
    for(uint32_t i = 0; i < n; i++)
        if(s_presets[i]() == s_current) { idx = i; break; }

    int32_t next = (int32_t)idx + delta;
    next %= (int32_t)n;
    if(next < 0) next += (int32_t)n;

    s_current = s_presets[next]();
    vqg__repaint_tree(NULL);
    return s_current;
}

/*============================================================================
 * PUBLIC: TOKENS
 *===========================================================================*/

vqg_color_t vqg_color_of(vqg_role_t role)
{
    const vqg_skin_t * sk = vqg_skin_current();
    if(role < 0 || role >= VQG_ROLE_COUNT) return sk->palette[VQG_ROLE_INK];
    return sk->palette[role];
}

void vqg_tone_pair(vqg_tone_t tone, vqg_color_t * fill, vqg_color_t * ink)
{
    const vqg_skin_t * sk = vqg_skin_current();
    bool dark = !sk->light;

    vqg_color_t base, strong;

    switch(tone) {
        case VQG_TONE_ACCENT:
            base = strong = sk->palette[VQG_ROLE_ACCENT];
            break;
        case VQG_TONE_POSITIVE:
            base = strong = sk->palette[VQG_ROLE_POSITIVE];
            break;
        case VQG_TONE_CAUTION:
            base = strong = sk->palette[VQG_ROLE_CAUTION];
            break;
        case VQG_TONE_NEGATIVE:
            base = strong = sk->palette[VQG_ROLE_NEGATIVE];
            break;
        case VQG_TONE_INFO:
            base = strong = sk->palette[VQG_ROLE_INFO];
            break;
        case VQG_TONE_NEUTRAL:
        default:
            base   = sk->palette[VQG_ROLE_INK_FAINT];
            strong = sk->palette[VQG_ROLE_INK_SOFT];
            break;
    }

    vqg_color_t surface = sk->palette[VQG_ROLE_SURFACE];
    uint8_t tint = dark ? 46 : 24;

    /* vqe_mix(a, b, t) moves a toward b; a tint mixes the surface into the
     * tone rather than the other way around. */
    if(fill) *fill = vqe_mix(surface, base, tint);
    if(ink) {
        if(tone == VQG_TONE_ACCENT) {
            *ink = dark ? sk->palette[VQG_ROLE_ACCENT_HI] : strong;
        }
        else {
            *ink = vqe_mix(sk->palette[VQG_ROLE_INK], strong, dark ? 110 : 170);
        }
    }
}

int32_t vqg_metric(vqg_metric_t m)
{
    const vqg_skin_t * sk = vqg_skin_current();
    if(m < 0 || m >= VQG_METRIC_COUNT) return 0;
    return sk->metrics.v[m];
}

vqe_font_t * vqg_face(vqg_type_t role)
{
    const vqg_skin_t * sk = vqg_skin_current();
    if(role < 0 || role >= VQG_TYPE_COUNT) return NULL;
    return sk->type.face[role];
}

bool vqg_is_dark(void)
{
    return !vqg_skin_current()->light;
}

const vqg_type_ramp_t * vqg__type_ramp(void)
{
    return &vqg_skin_current()->type;
}
