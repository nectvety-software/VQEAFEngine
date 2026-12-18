/* qeaf_theme.h - palette and layout metrics for the code editor.
 *
 * The canvas is the app's own 720x1560 surface (360x780 logical px at the
 * shell's 2x scale), so every number here is a canvas pixel, not a dp. Bands
 * are stacked from the top and from the bottom so the editor viewport absorbs
 * whatever is left instead of being pinned to a magic height.
 *
 * Look: light Material 3 chrome (white surfaces, soft grey controls, green
 * accent) with a light syntax palette tuned to stay readable on the white
 * editor and on the soft-green selection highlight. There is NO status bar
 * band: the app bar starts at y = 0 and the full height goes to the content.
 *
 * Colours are RGB565 because that is what ABI v6 takes.
 */
#ifndef QEAF_THEME_H
#define QEAF_THEME_H

#include <stdint.h>

#include "qeaf_material.h"

#define TH_W 720
#define TH_H 1560

/* ---- vertical bands ---------------------------------------------------- */
#define TH_APPBAR_Y 0                        /* app bar starts at the very top */
#define TH_APPBAR_H 112                      /* 56 dp */
#define TH_TABS_Y (TH_APPBAR_Y + TH_APPBAR_H)
#define TH_TABS_H 88                         /* 44 dp */
#define TH_EDIT_Y (TH_TABS_Y + TH_TABS_H)

#define TH_KEYBAR_H 80
/* The OS keyboard is an overlay drawn by qeaf-run at the bottom of the panel,
 * not part of this app's node tree. Its height maps to about 564 canvas px;
 * the editor's own toolbar sits just above it and nothing interactive is
 * placed inside the reserved band. */
#define TH_KB_RESERVE 564
#define TH_KB_Y (TH_H - TH_KB_RESERVE)
#define TH_KEYBAR_Y (TH_KB_Y - TH_KEYBAR_H)

#define TH_EDIT_H (TH_KEYBAR_Y - TH_EDIT_Y)

/* ---- editor metrics ---------------------------------------------------- */
/* The code face is Roboto Mono 20 px: 12 px advance, 27 px line, 29 px row
 * pitch (24 rows fit the 716 px viewport, so the whole Python starter is on
 * screen without scrolling). The defaults match what create() sets at 100%
 * OS font scale. */
#define TH_GUTTER_W 64
#define TH_TEXT_X (TH_GUTTER_W + 8)
#define TH_ADV 12                            /* code glyph advance */
#define TH_LINE_H 29                         /* row pitch, not glyph height */
#define TH_EDIT_ROWS (TH_EDIT_H / TH_LINE_H)
#define TH_EDIT_COLS ((TH_W - TH_TEXT_X - 8) / TH_ADV)

/* ---- project list ------------------------------------------------------ */
/* Cards flow from the top and the action button follows the last one, so a
 * list of one project does not leave the button floating at the bottom of an
 * empty screen. Four slots is what the store keeps. */
#define TH_LIST_TOP (TH_APPBAR_H + 16)                    /* 128 */
#define TH_CARD_X 32
#define TH_CARD_W (TH_W - 2 * TH_CARD_X)                  /* 656 */
#define TH_CARD_H 196
#define TH_CARD_GAP 20
#define TH_CARD_Y(i) (TH_LIST_TOP + (i) * (TH_CARD_H + TH_CARD_GAP))
#define TH_NEW_BTN_H 80
#define TH_DELETE_W 96
#define TH_DELETE_H 64

/* ---- new project ------------------------------------------------------- */
#define TH_FIELD_X 32
#define TH_FIELD_Y 224
#define TH_FIELD_W (TH_W - 2 * TH_FIELD_X)
#define TH_FIELD_H 76
#define TH_CHIP_Y 364
#define TH_CHIP_H 64
#define TH_CHIP_GAP 12
/* Six chips (py/c/html/css/js/rs) with five gaps between them: a full row is
 * 6*W + 5*gap == TH_FIELD_W, so the last chip ends flush with the field. */
#define TH_CHIP_N 6
#define TH_CHIP_W ((TH_FIELD_W - (TH_CHIP_N - 1) * TH_CHIP_GAP) / TH_CHIP_N)
#define TH_CREATE_Y (TH_CHIP_Y + TH_CHIP_H + 40)
#define TH_CREATE_H 72

/* ---- run console ------------------------------------------------------- */
/* Covers the editor and the key toolbar but stops at the keyboard, so the
 * sheet never hides the thing the user types on. */
#define TH_CON_Y 480
#define TH_CON_H (TH_KEYBAR_Y - TH_CON_Y)                 /* 436 */
#define TH_CON_ROW_H 20
#define TH_CON_TEXT_Y (TH_CON_Y + 96)

/* ---- chrome ------------------------------------------------------------ */
/* Page background is a whisper of green-grey; bars, cards and the editor
 * surface are white on top of it, so cards read without relying on shadow. */
#define TH_C_BG QEAF_MD_RGB565(244, 247, 245)
#define TH_C_PANEL QEAF_MD_RGB565(255, 255, 255)
#define TH_C_SOFT QEAF_MD_RGB565(241, 244, 242)
#define TH_C_GUTTER QEAF_MD_RGB565(241, 245, 243)
#define TH_C_LINEHL QEAF_MD_RGB565(226, 240, 233)
#define TH_C_KEY QEAF_MD_RGB565(241, 244, 242)
#define TH_C_KEY_ACT QEAF_MD_RGB565(206, 234, 220)
#define TH_C_BORDER QEAF_MD_RGB565(222, 227, 224)
#define TH_C_FG QEAF_MD_RGB565(32, 33, 36)
#define TH_C_DIM QEAF_MD_RGB565(95, 99, 104)
#define TH_C_FAINT QEAF_MD_RGB565(128, 134, 139)
#define TH_C_ACCENT QEAF_MD_RGB565(1, 135, 95)
#define TH_C_ACCENT_SOFT QEAF_MD_RGB565(206, 234, 220)
#define TH_C_ACCENT_INK QEAF_MD_RGB565(0, 79, 58)
#define TH_C_WARN QEAF_MD_RGB565(176, 96, 0)
#define TH_C_WARN_SOFT QEAF_MD_RGB565(254, 239, 213)
#define TH_C_ERROR QEAF_MD_RGB565(179, 38, 30)
#define TH_C_ERROR_SOFT QEAF_MD_RGB565(252, 232, 230)
#define TH_C_ON_ACCENT QEAF_MD_RGB565(255, 255, 255)
#define TH_C_CARET QEAF_MD_RGB565(1, 135, 95)
#define TH_C_SEL QEAF_MD_RGB565(200, 230, 201)
#define TH_C_SNACK QEAF_MD_RGB565(48, 49, 52)

/* ---- syntax (light surface) -------------------------------------------- */
#define TH_C_KEYWORD QEAF_MD_RGB565(166, 38, 164)
#define TH_C_STRING QEAF_MD_RGB565(24, 128, 56)
#define TH_C_COMMENT QEAF_MD_RGB565(120, 126, 132)
#define TH_C_NUMBER QEAF_MD_RGB565(176, 96, 0)
#define TH_C_PRE QEAF_MD_RGB565(26, 115, 232)
#define TH_C_TAG QEAF_MD_RGB565(0, 122, 138)
#define TH_C_ATTR QEAF_MD_RGB565(123, 31, 162)
#define TH_C_PROP QEAF_MD_RGB565(26, 115, 232)

#endif /* QEAF_THEME_H */
