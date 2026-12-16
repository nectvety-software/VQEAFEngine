/* qeaf_theme.h - palette and layout metrics for the code editor.
 *
 * The canvas is the app's own 720x1560 surface (360x780 logical px at the
 * shell's 2x scale), so every number here is a canvas pixel, not a dp. Bands
 * are stacked from the top and from the bottom so the editor viewport absorbs
 * whatever is left instead of being pinned to a magic height.
 *
 * Colours are RGB565 because that is what ABI v6 takes. The chrome palette is
 * the OS one (NV_BG/NV_TEXT/NV_BORDER/NV_ACCENT in tools/ui-kit/nova-ui.h);
 * the syntax palette is a dark terminal scheme chosen so no two roles collide
 * when they sit on the same line.
 */
#ifndef QEAF_THEME_H
#define QEAF_THEME_H

#include <stdint.h>

#include "qeaf_material.h"

#define TH_W 720
#define TH_H 1560

/* ---- vertical bands ---------------------------------------------------- */
#define TH_STATUS_H 48                       /* ROM status bar, 24 dp */
#define TH_APPBAR_Y TH_STATUS_H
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
#define TH_GUTTER_W 64
#define TH_TEXT_X (TH_GUTTER_W + 8)
#define TH_ADV 16                            /* glyph advance at size 16 */
#define TH_LINE_H 24
#define TH_EDIT_ROWS (TH_EDIT_H / TH_LINE_H)
#define TH_EDIT_COLS ((TH_W - TH_TEXT_X - 8) / TH_ADV)

/* ---- project list ------------------------------------------------------ */
/* Cards flow from the top and the action button follows the last one, so a
 * list of one project does not leave the button floating at the bottom of an
 * empty screen. Four slots is what the store keeps. */
#define TH_LIST_TOP (TH_APPBAR_Y + TH_APPBAR_H + 16)      /* 176 */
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
#define TH_CON_H (TH_KEYBAR_Y - TH_CON_Y)                 /* 534 */
#define TH_CON_ROW_H 20
#define TH_CON_TEXT_Y (TH_CON_Y + 96)

/* ---- chrome ------------------------------------------------------------ */
#define TH_C_BG QEAF_MD_RGB565(11, 15, 20)
#define TH_C_PANEL QEAF_MD_RGB565(19, 26, 34)
#define TH_C_GUTTER QEAF_MD_RGB565(15, 21, 28)
#define TH_C_LINEHL QEAF_MD_RGB565(23, 32, 43)
#define TH_C_KEY QEAF_MD_RGB565(28, 37, 48)
#define TH_C_KEY_ACT QEAF_MD_RGB565(43, 59, 74)
#define TH_C_BORDER QEAF_MD_RGB565(42, 58, 73)
#define TH_C_FG QEAF_MD_RGB565(232, 238, 244)
#define TH_C_DIM QEAF_MD_RGB565(143, 161, 179)
#define TH_C_FAINT QEAF_MD_RGB565(91, 107, 124)
#define TH_C_ACCENT QEAF_MD_RGB565(0, 200, 83)
#define TH_C_WARN QEAF_MD_RGB565(255, 179, 71)
#define TH_C_CARET QEAF_MD_RGB565(0, 230, 118)
#define TH_C_SEL QEAF_MD_RGB565(20, 82, 58)

/* ---- syntax ------------------------------------------------------------ */
#define TH_C_KEYWORD QEAF_MD_RGB565(255, 123, 114)
#define TH_C_STRING QEAF_MD_RGB565(126, 231, 135)
#define TH_C_COMMENT QEAF_MD_RGB565(110, 127, 144)
#define TH_C_NUMBER QEAF_MD_RGB565(121, 192, 255)
#define TH_C_PRE QEAF_MD_RGB565(255, 166, 87)
#define TH_C_TAG QEAF_MD_RGB565(126, 231, 135)
#define TH_C_ATTR QEAF_MD_RGB565(210, 168, 255)
#define TH_C_PROP QEAF_MD_RGB565(121, 192, 255)

#endif /* QEAF_THEME_H */
