# VQGraphies — naming contract

VQGraphies (VQG) is a drawing vocabulary on the VQE engine. It keeps the
engine, the display and the widgets, and replaces the *language* you write UI
in. This document is the contract: if a symbol exists, it follows these rules.

## 1. Why rename at all

A generic UI API names drawing steps: object, style, part, display. Reading a
screenful of it tells you *how* something is drawn, never *what* it is for.
VQG names things by intent, so a line of UI code reads as a description of
the design rather than a sequence of style calls.

The rename is not cosmetic. Three vocabulary choices carry real behaviour:

- **role** instead of colour — code asks for `VQG_ROLE_INK_SOFT`, never `#8A90A2`.
  Every role is resolved through the active skin, which is what makes
  re-skinning a tree walk instead of a rebuild.
- **tone** instead of colour pair — a chip asks for `VQG_TONE_NEGATIVE` and gets a
  fill *and* a legible ink that both derive from the skin, so contrast can never
  silently break.
- **skin** instead of theme — a skin is data (palette, metric ramp, type ramp,
  shape traits), and wearing one re-paints the live tree.

## 2. Prefixes

| Prefix  | Meaning                                   | Example            |
|---------|-------------------------------------------|--------------------|
| `vqg_`  | public function                           | `vqg_node_surface` |
| `VQG_`  | public macro, enum, constant              | `VQG_DEPTH_RAISED` |
| `vqg__` | internal cross-file helper (not public)   | `vqg__repaint_tree`|

Nothing is exported without one of these. There are no bare names.

## 3. Grammar: verb first, noun second

Functions are `<prefix><verb>_<noun>`. The noun names the *thing*, the verb names
the *operation*. This ordering means an autocomplete list groups by object, and a
call site reads left-to-right as an action.

```
vqg_paint_surface   paint  + surface      -> apply the "raised card" look
vqg_node_row        node   + row          -> arrange children left to right
vqg_skin_wear       skin   + wear         -> activate a skin
vqg_kit_header      kit    + header       -> build a header block
```

Verbs in use, and only these:

| Verb    | Means                                          |
|---------|------------------------------------------------|
| `begin` | start a session, initialise                    |
| `new`   | create a bare thing                            |
| `paint` | apply a look (records intent, then draws)      |
| `node`  | create + configure in one step                 |
| `kit`   | create a composed multi-part block             |
| `wear`  | activate a skin                                |
| `enroll`| register a skin in the registry                |
| `say`   | set the text of a text node                    |
| `drop`  | delete a node                                  |
| `set`   | change a value on an existing thing            |
| `of`    | pure lookup against current state              |

## 4. The noun set

These are the only nouns in the public API. Each names an intent.

| VQG noun     | Engine counterpart          | Why the new word             |
|--------------|-----------------------------|------------------------------|
| `sheet`      | screen                      | it is a page, not a monitor  |
| `node`       | object / widget             | one tree, one kind of thing  |
| `surface`    | styled container            | what it looks like, not what class it is |
| `ink`        | text colour                 | colour of meaning, not pixels |
| `role`       | palette entry               | semantic slot                |
| `tone`       | semantic colour pair        | intent, resolved to fill+ink |
| `skin`       | theme                       | a worn appearance            |
| `palette`    | theme style                 | the colour table of a skin   |
| `face`       | font                        | the typeface of a role       |
| `type`       | font role                   | display / title / body / …   |
| `gap`        | spacing token               | distance between things      |
| `nip`        | margin (outer)              | outside the box              |
| `pad`        | padding (inner)             | inside the box               |
| `round`      | radius                      | corner treatment             |
| `depth`      | elevation                   | where it sits in the stack   |
| `flow`       | flex layout                 | a direction of travel        |
| `trail`      | align                       | where a thing is parked      |
| `chip`       | badge / pill                | small tonal label            |
| `meter`      | progress bar                | a measured quantity          |
| `gauge`      | arc gauge                   | a dial                       |
| `trend`      | line chart                  | a shape over time            |
| `kit`        | composed component          | pre-assembled block          |
| `dialog`     | modal panel                 | a question with actions, not a screen |
| `look`       | recorded paint intent       | (internal) what a node wants to be |

## 5. Two-tier structure

`vqg_node.h` is **structure** — it builds and arranges the tree, and never
touches colour. `vqg_paint.h` is **paint** — it takes an existing node and gives
it an appearance, and never touches layout. Keeping these separate is what makes
the re-skin walk legal: paint can be replayed on any node at any time without
moving anything.

`vqg_kit.h` composes the two into blocks that already look right.

## 6. Enum naming

Enums are `VQG_<FAMILY>_<MEMBER>`, always with `_COUNT` as the last member so
loops and range checks stay in sync automatically.

```c
typedef enum { VQG_ROLE_CANVAS, ..., VQG_ROLE_INFO, VQG_ROLE_COUNT } vqg_role_t;
```

Shape traits are booleans on the skin, not extra enums: `squared`, `flat`,
`uppercase_labels`. A skin that sets `flat` gets borders instead of shadows
without any call site changing.

## 7. What VQG does *not* rename

The display, timers, input feeding and the framebuffer belong to the host.
Renaming them would add a mapping layer with no design payoff. The host uses
`vqe_display_*` and `vqe_input_*` next to the `vqg_*` calls.

## 8. Two rules that prevent real bugs

**Geometry outlives paint.** A painter writes appearance fields only. It never
resets the node's width, height, grow flag or margins, because those belong to
the caller. Use the node layer for layout and the paint layer for looks.

**The paint record has its own table.** `vqg_paint.c` keeps each look in a side
list keyed by node. Application state goes through the `vqg_node_on_*` hooks,
not through the engine node's `user` slot.
