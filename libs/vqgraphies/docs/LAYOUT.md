# Layout: the dp grid

Every pixel number in a screen comes from the skin. Nothing in a component
names a distance, so a skin can be dense or airy without a call site changing.
This document is the grid those numbers follow.

Two families, deliberately separate:

- **gaps** — the rhythm *between* children (`VQG_GAP_XS` … `VQG_GAP_XL`).
- **frame** — the distances *around* everything (`VQG_MARGIN`,
  `VQG_PAD_CARD`, `VQG_PAD_ACTION`, `VQG_TOUCH`, and the three bar heights).

A design language can share a rhythm and disagree about its frame. Keeping them
in different roles is what lets one move without dragging the other.

---

## 1. The numbers

| Position / element | Standard (dp) | Note when building |
|---|---|---|
| Screen margin, both sides | **16** (`VQG_MARGIN`) | default for phone; use 24 on tablet or a roomy form |
| Between blocks / cards | **12 – 16** (`VQG_GAP_MD` … `VQG_GAP_LG`) | separates content groups, cards, list sections |
| Between small elements | **8** (or **4**) (`VQG_GAP_SM` / `VQG_GAP_XS`) | icon-to-label, sub-label under a title, badge/chip clusters |
| Padding inside a card | **12 – 16** (`VQG_PAD_CARD`) | even on all four sides, so text never touches the rounded edge |
| Button / input side padding | **16 – 24** (`VQG_PAD_ACTION`) | button height 40–48; tap target must still reach 48 |
| Status bar | **24** (28–32 with a notch) (`VQG_BAR_STATUS`) | a separate component so it can be switched off |
| Top app bar | **56 – 64** (`VQG_BAR_TOP`) | |
| Bottom navigation | **64 – 80** (`VQG_BAR_BOTTOM`) | |

The ranges are ranges because they are *roles*, not constants: a skin picks a
value inside the range and the contract still holds. What is **not**
negotiable is the touch target.

---

## 2. Touch target is not drawn height

This is the one rule that cannot be expressed by a number on the skin, and the
one most often got wrong.

A button is **drawn 44 px** — the middle of the 40–48 range a button should
*look* like — and **reaches 48 px as a hit area**. Two ways to satisfy the
target:

| Approach | Result |
|---|---|
| Draw 48 px tall | the row gets loose, neighbours move, the picture changes |
| Draw 44, grow the hit rect to 48 | the picture stays tight, the tap still lands |

This library takes the second. `vqg_node_hitbox(node, 2)` grows a 44 px
button's hit rect to 48 without changing its layout:

```c
vqg_button_view_t b = vqg_button_new(page, NULL, "Deploy",
                                     VQG_ACTION_SOLID, VQG_TONE_ACCENT);
/* already done by the painter: hit_pad = (TOUCH - 44) / 2 */
```

Icon-only controls need it more, because a glyph has no box at all:

```c
vqg_node_t * back = vqe_label(bar, "<", vqg_face(VQG_TYPE_TITLE), ink);
vqg_node_hitbox(back, vqg_metric(VQG_TOUCH) / 2);   /* 24 px each side */
```

`vqg_paint_action` applies the margin automatically, so a button built through
the vocabulary is correct without the caller thinking about it.

### Why a margin and not a minimum size

A minimum *size* would force the drawn box to grow and move its neighbours. A
margin is purely a hit-test concern: layout is already done when the pointer
arrives, so the rectangle can be enlarged without reflowing anything. Overlaps
resolve topmost-first, matching draw order — so where two targets overlap, the
one you can see on top is the one you hit.

---

## 3. Vertical rhythm

The three bands and the body are laid out as a column with no gap, and the body
takes the remainder:

```c
vqg_node_column(page, 0);
vqg_kit_status(page, "9:41", "100%", 0);     /* BAR_STATUS */
vqg_kit_topbar(page, "Instances", "<");       /* BAR_TOP    */

vqg_node_t * body = vqg_node_new(page);
vqg_node_grow(body, true);                   /* the rest   */

vqg_bottomtab_kit_t bt = vqg_kit_bottomtab(page, 3);   /* BAR_BOTTOM */
```

On a 640 dp screen with the Material skin that resolves to 24 + 64 + 472 + 80 =
640 exactly. The gaps *inside* the body then use the rhythm roles, so the body
is the only place the gap ramp appears.

---

## 4. What each skin chose

The frame is data per skin, which is why two skins can both be correct and look
nothing alike.

| Skin | margin | card pad | action pad | status | top | bottom |
|---|---|---|---|---|---|---|
| `aurora` | 16 | 24 | 24 | 24 | 56 | 72 |
| `ember` | 16 | 24 | 24 | 24 | 56 | 72 |
| `graphite` | 16 | 26 | 26 | 24 | 56 | 64 |
| `paper` | 20 | 28 | 28 | 24 | 60 | 72 |
| `terminal` | 16 | 20 | 20 | 24 | 52 | 64 |
| `glass` | 20 | 28 | 28 | 24 | 60 | 80 |
| `material` | 16 | 16 | 24 | 24 | 64 | 80 |
| `material-night` | 16 | 16 | 24 | 24 | 64 | 80 |

`paper` and `glass` are roomier because their design language is editorial and
spatial. `material` takes the tightest card padding (16) and the tallest bars,
which is M3's own proportion: dense surfaces, generous chrome.

---

## 5. Checking it

`build/widgets` asserts the parts that a number alone cannot prove:

- each bar's height equals its skin role, so no bar drifts to a constant;
- the three bars stack in order and together fill the screen;
- the skin's values sit inside the documented ranges;
- a pointer walk outward from a button's centre reaches at least half the
  touch target — the property a finger actually cares about.

That last check is the one that fails if `hit_pad` is ever dropped, which is
how the touch-target work was verified rather than assumed.
