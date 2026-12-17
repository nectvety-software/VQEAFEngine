# File manager: a Figma-ready screen specification

This is the design document for the reference application in
`tools/fileapp.c`. It is written the way a Figma file is organised — frames,
components, variants, variables, auto-layout — so that a designer can rebuild
the screen 1:1 without reading any C, and a developer can read the C and see
that it is the same document.

The screen is a file manager because it is the smallest screen that needs
almost every component: chrome, a field, a card with a meter, a segmented
control, a section header, a list of rows, and a floating action.

![the screen](../out/app-material.png)

---

## 1. The frame

| | |
|---|---|
| Size | **390 × 844** |
| Name | `Files / 390×844` |
| Scale | 1:1. The PNG *is* the frame — measure anything on it and the number is the dp value. |
| Background | `canvas` |
| Layout grid | 8 dp rows, 16 dp side margins |
| Clip content | on (the body scrolls) |

390 × 844 is the logical size of a current phone. It is chosen over 360 × 800
because the extra 44 dp of height is what lets five file rows fit at rest
without scrolling — and a design that shows a list cut off by its own
navigation bar reads as unfinished, even when scrolling is the correct
behaviour.

### Vertical budget

The whole design is one constraint: 844 dp split four ways.

| Band | Height | From |
|---|---|---|
| Status bar | 24 | `frame/bar-status` |
| Top app bar | 64 | `frame/bar-top` |
| Body | **676** | the remainder — `grow` |
| Bottom nav | 80 | `frame/bar-bottom` |
| **Total** | **844** | |

Only the body is flexible. Every other band is a fixed token, so a skin can
make its chrome taller and the body absorbs the difference — which is exactly
what happens across the eight skins (see §7).

---

## 2. Variables

Set these up as a Figma variable collection named **VQG**, with two modes:
`Light` and `Dark`. Nothing in the design references a hex value directly.

### Colour

| Variable | Light | Dark | Used for |
|---|---|---|---|
| `color/canvas` | `#EDE7F3` | `#111015` | page, top bar |
| `color/surface` | `#FEF7FF` | `#1D1B20` | cards, nav bar |
| `color/surface-hi` | `#FFFFFF` | `#36343B` | raised, pressed |
| `color/surface-lo` | `#E2DCE9` | `#2A2731` | fields, segmented track |
| `color/ink` | `#1D1B20` | `#E6E0E9` | file names, titles |
| `color/ink-soft` | `#49454F` | `#CAC4D0` | section labels, meta |
| `color/ink-faint` | `#79747E` | `#A9A4B0` | trailing sizes |
| `color/accent` | `#6750A4` | `#D0BCFF` | FAB, meter, active tab |
| `color/accent-hi` | `#7F67BE` | `#EADDFF` | gradient stops |
| `color/on-accent` | `#FFFFFF` | `#381E72` | ink on the FAB |
| `color/hairline` | `#C4BED0` | `#5A5563` | dividers, field border |
| `color/positive` | `#386A20` | `#8BD17C` | image tiles |
| `color/caution` | `#7D5260` | `#F2B8C6` | document tiles |
| `color/negative` | `#B3261E` | `#F2B8B5` | pdf tiles |
| `color/info` | `#0061A4` | `#9EC9F0` | video tiles |

### Type

Montserrat. Sizes are the frame's dp; line height is the size plus the
skin's `line_space`.

| Style | Size | Letter | Line | Used for |
|---|---|---|---|---|
| `type/display` | 45 | −1 | +0 | hero numbers (not used here) |
| `type/title` | 22 | 0 | +2 | "Files" |
| `type/subtitle` | 18 | 0 | +2 | (not used here) |
| `type/body` | 14 | 0 | +4 | file names |
| `type/label` | 14 | +1 | +0 | section headers, nav, actions |
| `type/caption` | 12 | +1 | +0 | meta, sizes, storage line |

### Spacing, radius, frame

| Variable | Value | Note |
|---|---|---|
| `gap/xs` … `gap/xl` | 4 / 8 / 16 / 24 / 32 | the rhythm *between* things |
| `radius/sm` | 4 | fields, file tiles |
| `radius/md` | 12 | cards |
| `radius/lg` | 28 | dialogs |
| `radius/full` | 100 | segmented control, FAB |
| `frame/margin` | 16 | screen side margin |
| `frame/pad-card` | 16 | padding inside a card or row |
| `frame/pad-action` | 24 | horizontal padding in an action |
| `frame/touch` | 48 | minimum touch target |
| `frame/bar-status` | 24 | |
| `frame/bar-top` | 64 | |
| `frame/bar-bottom` | 80 | |

`gap/*` and `frame/*` are deliberately separate collections. `gap` is the
space between siblings; `frame` is the space around a thing. Merging them
makes it impossible to give a card 16 dp of internal padding while the stack
beside it breathes at 24.

---

## 3. Components

Build these as components, not as groups. The variants listed are the ones the
screen actually uses; anything else is speculative.

| Component | Size | Variants | Notes |
|---|---|---|---|
| `Chrome / Status Bar` | 390 × 24 | — | auto-layout, space-between, pad-h 16 |
| `Chrome / Top App Bar` | 390 × 64 | `Back = true/false` | title grows; actions are a nested auto-layout with gap 4 |
| `Chrome / Bottom Nav` | 390 × 80 | `Items = 3/4` | each destination grows equally; exactly one `Active` |
| `Chrome / Nav Item` | fill × 44 | `State = active/inactive` | column, gap 2, centred, pad 4 |
| `Chrome / Compose FAB` | 56 × 56 | — | radius full, absolute |
| `Input / Search` | fill × 40 | `State = empty/focused/filled` | row, gap 8, pad-h 16, radius 4 |
| `Card / Storage` | 358 × 84 | — | column, gap 8, pad 16, radius 12 |
| `Control / Segmented` | 358 × 34 | `Count = 4` | row, gap 4, pad 2, radius 12 (see §10) |
| `Section / Header` | 358 × 14 | `Action = true/false` | row, space-between |
| `List / File Row` | 358 × 72 | `Type = pdf/img/dir/vid/doc`, `Tail = true/false` | row, gap 16, pad 16 |
| `List / File Group` | 358 × 360 | `Rows = 1…n` | column, radius 12, **zero padding** |

Two of those decisions carry the design:

**`List / File Row` is its own component, not a list row with a leading label.**
It leads with a 40 × 40 tile, the name is the first line, and a size-and-date
pair is the second. Keeping it separate means its height can be *derived*
from the tile (`40 + 2 × gap/md` = 72) rather than typed in, and a file
manager can restyle its rows without touching every other list in the product.

**`List / File Group` has zero padding.** Each row carries its own 16 dp, so
the group must not add more or the first row is indented twice. The rows also
own the separators — see §4.

---

## 4. Auto-layout tree

This is the tree to build. `↕` is a vertical auto-layout, `↔` horizontal.
Every number is a variable from §2.

```
Files / 390×844                       ↕ gap 0        clip on
├─ Chrome / Status Bar                24   ↔ space-between  pad-h 16
│  ├─ "9:41"                              type/caption  ink
│  └─ "100%"                              type/caption  ink
├─ Chrome / Top App Bar               64   ↔ space-between  pad-h 16
│  │                                       fill canvas · 1 dp bottom hairline
│  ├─ "Files"                        grow   type/title  ink
│  └─ Actions                         ↔ gap 4
│     ├─ Search glyph                      type/title  ink-soft
│     └─ Overflow glyph                    type/title  ink-soft
├─ Body                            676  ↕ gap 16  pad 16/16  fill container
│  │                                       clip on · vertical scroll
│  ├─ Input / Search                  40   ↔ gap 8  pad-h 16  radius 4
│  │  │                                   fill surface-lo · 1 dp hairline
│  │  ├─ Glyph                            type/caption  ink-faint
│  │  └─ "Search files"                   type/caption  ink-faint
│  ├─ Card / Storage                  84   ↕ gap 8  pad 16  radius 12
│  │  │                                   (horizontal pad is frame/pad-card,
│  │  │                                    so it lines up with the rows below)
│  │  ├─ Header                      14   ↔ space-between
│  │  │  ├─ "Storage"                     type/label  ink
│  │  │  └─ "Manage"                      type/label  accent
│  │  ├─ Meter caption               14   ↔ space-between
│  │  │  ├─ "42.6 GB of 64 GB used"       type/caption  ink-soft
│  │  │  └─ "66%"                         type/caption  ink
│  │  └─ Meter track                 10   radius full  fill surface-lo
│  │     └─ Meter fill               66%   radius full  fill accent
│  ├─ Control / Segmented             34   ↔ gap 4  pad 2  radius 12
│  │  │                                   fill surface-lo
│  │  ├─ "All"                    active   radius 12  fill surface
│  │  ├─ "Docs"
│  │  ├─ "Media"
│  │  └─ "Images"
│  ├─ Section / Header                14   ↔ space-between
│  │  ├─ "RECENT"                         type/label  ink-soft
│  │  └─ "See all"                        type/label  accent
│  └─ List / File Group              360   ↕ gap 0  pad 0  radius 12
│     ├─ List / File Row              72   ↔ gap 16  pad 16
│     │  ├─ Tile                     40×40 radius 4  fill = tone 12 %
│     │  │  └─ "PDF"                      type/caption  tone
│     │  ├─ Stack                grow     ↕ gap 2
│     │  │  ├─ "Q4-roadmap.pdf"           type/body  ink
│     │  │  └─ "2.4 MB · Today"           type/caption  ink-soft
│     │  └─ "2.4 MB"                      type/caption  ink-faint
│     ├─ … four more rows …
│     └─ 1 dp bottom hairline on every row except the last
├─ Chrome / Bottom Nav                80   ↔ pad-h 16  fill surface
│  │                                       1 dp top hairline
│  └─ 4 × Chrome / Nav Item       fill     ↕ gap 2  centred  pad 4
└─ Chrome / Compose FAB            56×56   absolute, right 16, bottom 96
```

**The separator rule.** The hairline belongs *between* rows, so adding a row
moves the separator onto the row above it and the last row never carries one.
Drawing it on the bottom of every row instead leaves a line sitting on the
group's rounded bottom edge, which looks like a bug in a corner.

---

## 5. Redlines

Measured from the rendered frame, not estimated. Every number below is what
the layout engine actually produced for the `material` skin at 390 × 844.

| Element | x | y | w | h |
|---|---|---|---|---|
| Status bar | 0 | 0 | 390 | 24 |
| Top app bar | 0 | 24 | 390 | 64 |
| Search field | 16 | 104 | 358 | 40 |
| Storage card | 16 | 160 | 358 | 84 |
| Segmented control | 16 | 260 | 358 | 34 |
| Section header | 16 | 310 | 358 | 14 |
| File group | 16 | 340 | 358 | 360 |
| File row | 16 | 340 | 358 | 72 |
| File tile | 32 | 356 | 40 | 40 |
| Bottom nav | 0 | 764 | 390 | 80 |
| Compose FAB | 318 | 692 | 56 | 56 |

Derived, and worth checking in Figma after the build:

- Body top (88) = status (24) + top bar (64).
- Row height 72 = tile 40 + 2 × `gap/md` (16). Change the tile and the row
  follows; do not type 72.
- Body content ends at 700, the FAB starts at 692, the nav at 764. The FAB
  therefore overlaps the bottom 8 dp of the file group and nothing else — the
  last row's trailing text is clear.
- The FAB's bottom is 96 above the screen edge: `bar-bottom` (80) + `gap/md`
  (16).

---

## 6. States

Only the states this screen can actually reach. Each is a variant, not a
hand-painted copy.

| Component | State | Change |
|---|---|---|
| `List / File Row` | pressed | fill `surface-lo` |
| `List / File Row` | selected | fill accent at 12 %, 3 dp accent bar on the leading edge |
| `Chrome / Nav Item` | active | glyph and label `accent`, glyph sits on a 12 % accent pill |
| `Chrome / Nav Item` | inactive | glyph and label `ink-faint` |
| `Input / Search` | focused | 2 dp accent ring, border `accent` |
| `Input / Search` | invalid | border `negative` |
| `Chrome / Compose FAB` | pressed | fill `accent-hi` |
| `Control / Segmented` | selected | fill `surface`, label `ink` |
| `Control / Segmented` | unselected | fill transparent, label `ink-soft` |

---

## 7. Across skins

The same tree, unchanged, in all eight skins. This is the check that the
spec is a *design* and not a picture of one — a skin that changes the chrome
height moves the body, and nothing else has to be touched.

| Skin | Status | Top bar | Body | Nav | Sum |
|---|---|---|---|---|---|
| `aurora` | 24 | 56 | 692 | 72 | 844 |
| `ember` | 24 | 56 | 692 | 72 | 844 |
| `graphite` | 24 | 56 | 700 | 64 | 844 |
| `paper` | 24 | 60 | 688 | 72 | 844 |
| `terminal` | 24 | 52 | 704 | 64 | 844 |
| `glass` | 24 | 60 | 680 | 80 | 844 |
| `material` | 24 | 64 | 676 | 80 | 844 |
| `material-night` | 24 | 64 | 676 | 80 | 844 |

Rebuild the frame once per mode; the components do the rest.

---

## 8. Building it in Figma

1. **Variables first.** Create the collection and both modes before drawing
   anything. Every fill and every text style should bind to a variable, so
   switching modes is one click and not an afternoon.
2. **Text styles.** Six styles, one per type role. Do not create a style per
   size you happen to need.
3. **Components bottom-up.** Tile → File Row → File Group → Card → Segmented →
   Nav Item → the three chrome bars. The FAB last.
4. **The frame.** 390 × 844, fill `canvas`, clip content on. Drop the three
   chrome bars in as instances and set the body to *Fill container*.
5. **The body.** Vertical auto-layout, gap 16, padding 16/16, **Fill
   container** vertically, clip content on, scrolling on.
6. **Set the frame to the dark mode** and fix anything that disappears. The
   tinted tiles are the usual casualty: a 12 % wash of `negative` on a near
   black card is invisible, so dark mode may need the tile at 20 %.
7. **Redline pass.** Overlay the numbers from §5. If a number disagrees with
   the table, the table is right — it came out of the layout engine.

---

## 9. The one thing the implementation had to learn

Worth knowing if you build this in Figma, because it is the same rule.

In Figma, a body that is *Fill container* **and** *Clip content* takes the
space left over and scrolls whatever does not fit. That is two properties, and
the second one is what makes the first safe.

The engine had the two properties but not the rule: a child that grows was
given *its content height plus any leftover*, so a long list grew past its
share and pushed the bottom navigation off the screen. The list was scrollable
— but nothing had told the layout that it was *allowed to be short*. The fix
is that a node which both grows and scrolls is a viewport: it takes exactly
its share, and its content scrolls inside it.

If you reproduce this screen and the nav bar falls off the bottom when you add
a sixth row, that is this bug, and the fix is to make sure the body is
constrained rather than sized by its content.

---

## 10. Limits

- **The FAB overlaps the list.** It is anchored to the screen, not to the
  content, so how much it overlaps depends on how tall the list happens to be
  in a given skin. That is how a FAB behaves in Material; the correct
  production fix is 72 dp of bottom padding inside the scroll content so any
  row can be scrolled clear of it. At rest with five rows nothing needs to
  scroll, so the padding would only add dead space — which is why it is not
  there.
- **The glyphs are ASCII.** `Q` for search, `...` for overflow, `+` for
  compose. A real product uses an icon set; the vocabulary has no icon font,
  and a text glyph is honest about that.
- **The status bar is not a safe area.** 24 dp is the design's number. A
  notched device needs the host to pass an inset, and the strip grows by
  exactly that.
- **The meter's value is static.** 66 % is drawn, not driven. The component
  takes a value; this screen does not animate it.
- **No empty, loading, or error state.** A file manager needs all three; this
  document covers the loaded state only, because that is the one that
  constrains the layout.
- **The segmented control is not a pill.** M3 draws a segmented button fully
  rounded; this one is 12 dp on both the track and the segments. Making it a
  pill means changing the track *and* the segments together, and the track's
  radius is shared with every sunken well in the engine — so it is a separate
  piece of work, not a value to nudge here. The screen inherits 12.

---

## Files

| | |
|---|---|
| `tools/fileapp.c` | the screen, built from the public API only |
| `src/vqg_view.c` | `vqg_filelist_new` / `vqg_filelist_add` / `vqg_file_set` |
| `include/vqg/vqg_view.h` | the component contract |
| `docs/LAYOUT.md` | the dp grid and the touch-target argument |
| `docs/MATERIAL3.md` | where the palette and shape decisions come from |
| `out/app-<skin>.png` | the rendered frame, one per skin |

Run it with:

```
PATH=/c/msys64/ucrt64/bin:$PATH ./build.sh app
```

`VQG_DEBUG=1 ./build/fileapp out material` prints the measured bands, which is
how §5 and §7 were produced.
