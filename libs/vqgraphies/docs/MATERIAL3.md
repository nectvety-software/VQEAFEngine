# Material 3

VQGraphies ships two Material 3 skins: `material` (light) and
`material-night` (dark). Both are pure data in `src/vqg_skin.c` — a palette, a
metric ramp, a type ramp and a few shape traits. No layout code, no component
code, no fork of the library.

```c
vqg_skin_wear("material");        /* light  */
vqg_skin_wear("material-night");  /* dark   */
```

This document explains what makes Material 3 *Material 3*, how its tokens map
onto this vocabulary, which parts of the spec were deliberately departed from,
and — at the end — a prompt you can paste into an agent to reproduce or extend
the work.

---

## 1. What Material 3 actually is

Most "Material" skins are Material **2**: white cards, a coloured app bar, a
drop shadow, a 4 dp corner. Material 3 (Material You) replaced that with four
ideas, and if you miss any one of them the result reads as "flat Material 2"
rather than M3.

**Tonal palettes.** Colour is no longer "a hue plus tints". Every hue is
expanded into a *tone ramp* — the same hue at tones 0, 10, 20 … 100, where tone
is perceptual lightness (CIELAB L\*), not RGB. A surface is not "white with
10 % purple"; it is tone 98 of the neutral palette, which happens to carry a
violet tint because M3 derives neutrals from the primary hue.

**Roles, not colours.** A component never names a colour. It asks for
`surface-container-high` or `on-primary-container`. The scheme decides what
that is, and it is a different value in light and dark. This is the same idea
this library already had (`VQG_ROLE_CANVAS`, `VQG_ROLE_INK`), which is why M3
maps onto it almost one-to-one.

**Five surface levels.** `surface`, `surface-container-lowest` / `-low` /
default / `-high` / `-highest`. Depth is expressed by *tone step*, not by
shadow. In the light scheme containers get darker as they rise; in the dark
scheme they get lighter. That inversion is the single most distinctive thing
about M3 and the easiest thing to get wrong.

**Shape as a scale.** Corners are not one radius. M3 publishes a scale — 0, 4,
8, 12, 16, 28, full — and assigns them by component: a text field is 4, a
card is 12, a dialog is 28, a button is full (a pill). Expressive shape (the
squircle pass) is a later addition on top of this.

Two supporting ideas follow from those: **elevation is tonal first, shadow
second** (a raised surface changes tone before it casts anything), and
**motion is emphasised** (long, decelerating transitions). The second is
handled by the engine's easing curves, not by the skin.

---

## 2. Token mapping

The vocabulary has 15 roles. M3 has rather more, so the mapping is a
projection — a few M3 roles land on the same VQG role, and that is fine as
long as the *component* outcomes are right.

| VQG role | Material 3 role | Light | Dark |
|---|---|---|---|
| `CANVAS` | below the block (see §3) | `#EDE7F3` | `#111015` |
| `SURFACE` | surface (cards) | `#FEF7FF` | `#1D1B20` |
| `SURFACE_HI` | surface-container-highest | `#FFFFFF` | `#36343B` |
| `SURFACE_LO` | a tone between page and card | `#E2DCE9` | `#2A2731` |
| `INK` | on-surface | `#1D1B20` | `#E6E0E9` |
| `INK_SOFT` | on-surface-variant | `#49454F` | `#CAC4D0` |
| `INK_FAINT` | outline | `#79747E` | `#A9A4B0` |
| `ACCENT` | primary | `#6750A4` | `#D0BCFF` |
| `ACCENT_HI` | primary-container / primary-80 | `#7F67BE` | `#EADDFF` |
| `ON_ACCENT` | on-primary | `#FFFFFF` | `#381E72` |
| `HAIRLINE` | outline-variant (raised) | `#C4BED0` | `#5A5563` |
| `POSITIVE` | tertiary / custom | `#386A20` | `#8BD17C` |
| `CAUTION` | custom | `#7D5260` | `#F2B8C6` |
| `NEGATIVE` | error | `#B3261E` | `#F2B8B5` |
| `INFO` | custom | `#0061A4` | `#9EC9F0` |

Metrics follow the 4 dp grid, and the radii follow the shape scale:

| VQG metric | M3 | Value |
|---|---|---|
| `GAP_XS` … `GAP_XL` | 4 dp scale | 4 / 8 / 16 / 24 / 32 |
| `RADIUS_SM` | text fields | 4 |
| `RADIUS_MD` | sunken / inner containers | 12 |
| `RADIUS_LG` | cards, panels, active popups | 28 |
| `RADIUS_PILL` | buttons, chips, switches | 100 |

`RADIUS_LG` is 28 rather than M3's card radius of 12 because in this vocabulary
one metric serves cards, panels *and* popups; 28 is M3's dialog radius, and a
card at 28 still reads as M3 while a dialog at 12 does not.

Type: M3's display / headline / title / body / label / caption become this
vocabulary's `DISPLAY` / `TITLE` / `SUBTITLE` / `BODY` / `LABEL` / `CAPTION`
at 45 / 22 / 18 / 14 / 14 / 12 px. M3's body is nominally 16; 14 is used
here because `BODY` is the card reading size and the reference layout is
dense.

---

## 3. Three decisions that make it read as M3

### The surface ramp has to be a *step*

The obvious mapping is literal: `CANVAS` → surface, `SURFACE` →
surface-container-low. That gives a page of `#FEF7FF` and cards of `#F7F2FA` —
a tone step of **−6 luma**, and in the wrong direction (the card sinks into the
page instead of sitting on it). The alternative literal mapping, page →
surface-container-lowest (`#FFFFFF`) and card → surface (`#FEF7FF`), is
**−5.9 luma**: the same problem, and this one is exactly what M3's own tokens
produce.

That is not a mistake in M3 — the spec's whole surface stack spans tones 94–100
by design. M3 carries depth with *elevation*, and a near-white card on a
near-white page is intentional because the card also carries a level-1 shadow
and, in a real app, sits in a scrolling context where its edges are visible
against other content. Here a card gets a 14 px shadow at alpha 32/255 — a
whisper on a near-white page. So the tone step is doing almost all of the work,
and a step that is *negative* cannot be rescued by it at all.

So the ramp is widened deliberately. The page is moved two steps down the
stack, from container-lowest to a tone level with **container-high**
(`#EDE7F3`, luma 233, against container-high's 232), and the card keeps surface
`#FEF7FF`. The step becomes **+16 luma**, which is visible and points the right
way: the card floats above the page rather than being punched into it.

The dark scheme does the same in the same direction — page `#111015`, card
`#1D1B20`, raised `#36343B` — giving **+11** page→card and **+25**
card→raised. Dark needs less absolute step to be visible (the eye is more
sensitive near black), so +11 there reads with about the clarity +16 does in
light.

Both numbers are *wider than the spec*. That is a departure, and it is listed
as one in §4.

### Actions are pills; fields are not

A button and a text field are both "a medium-radius box" in a small token
vocabulary, but M3 draws them with *opposite* shapes: a filled button is a
full pill, a text field is a 4 dp rectangle. Sitting 4 dp beside full is the
signature of the system.

Rather than compromise both, the skin declares `pill_actions`, and:

- `vqg_paint_action` uses `RADIUS_PILL` when the flag is set;
- `vqg_paint_field` uses `RADIUS_SM` when it is set, and keeps `RADIUS_MD`
  when it is not.

The second half matters as much as the first. Making the field radius
*unconditionally* small was the obvious move and it was wrong: it reshaped
every field in the six older skins (aurora 14 → 8, paper 4 → 2, glass 18 → 10)
to serve one design language. The small field only means something *beside a
pill*; without one it is just a smaller box. Gating it on the same trait keeps
the six skins byte-identical while giving M3 the pairing it needs — and
`build/widgets` now asserts the field radius both ways, so neither value can
drift unnoticed again.

Measured on the rendered frame: button radius 100 on a 44 px tall button
(full pill), field shell radius 4 on a 30 px row, card radius 28.

### Primary is spent sparingly

M3 is a *tonal* system: the primary is an accent, not a background. On the
rendered dashboard the violet occupies **3.1 %** of the frame — the filled
button, the active segment pill, and the trend line. Everything else is
neutral tones. If the accent rises much above ~5 % it stops reading as M3 and
starts reading as a coloured theme.

---

## 4. Deliberate departures from the spec

Being honest about where this is *not* literal M3:

- **The surface ramp is wider than the spec.** M3's five container tones span
  about 6 luma in total. Its depth model assumes elevation overlays and a
  level-1 shadow that is visible against real content; here the shadow is 14 px
  at alpha 32 on a near-white page, so tone carries nearly all of the depth.
  The page was pushed down to `#EDE7F3` and the card kept at surface `#FEF7FF`,
  giving a **+16** step where the spec's own tokens produce **−6**. The same
  reasoning widened the dark ramp to **+11** / **+25**. Depth is correct; the
  exact tones are not the spec's.
- **The hairline is darker than outline-variant.** This vocabulary has no
  opacity on hairlines, so a translucent spec border has to be flattened to a
  solid. Flattening outline-variant (`#CAC4D0`) at the spec's 40 % over each
  surface gives `#E9E3EC` on a card (**1.20**), `#DFD9E5` on the page
  (**1.14**) and `#D8D2DF` in a field (**1.10**). The gate needs 1.2
  everywhere, so the spec value passes on the card and fails on the other two —
  and on the page it is a border you cannot see. Solid `#C4BED0` (light) and
  `#5A5563` (dark) clear 1.2 on every surface: 1.35 in a field, 1.72 on a card,
  and 2.37 on a dark card.
- **State layers are approximated.** M3 specifies an 8 % primary overlay on
  hover and 12 % on press. The engine's pressed style does a solid fill swap,
  so the pressed state is `SURFACE_HI` or a darkened accent rather than a
  composited overlay. Visually close; mechanically different.
- **No squircle / expressive shape.** The renderer draws circular-arc
  corners, so the M3 expressive shape pass (superellipse corners) is out of
  reach without a new rasteriser.
- **Elevation is tonal *between levels*, shadow *within* one.** This engine's
  four depths do not have four tones: `FLAT` and `RAISED` both fill with
  `SURFACE` (they differ only by shadow and border), `SUNKEN` drops to
  `SURFACE_LO`, and only `FLOATING` steps up to `SURFACE_HI` and adds a
  gradient. So outward depth from the page is tonal — `CANVAS` → `SURFACE` —
  while distinctions *among* raised surfaces are carried by the shadow alone.
  M3 instead assigns a distinct container tone to every level. Blur values
  follow M3's level 1/3/6 dp as 8/14/22 px.
- **Fonts.** The engine ships Montserrat. M3 specifies Roboto / Roboto Flex.
  The type ramp is set to M3's *scale*, not its face. Swapping in Roboto is a
  one-line change in `ramp_type`'s call site once a TTF is in `engine/fonts/`.

---

## 5. Verifying it

M3 is a system with numbers, so it can be checked rather than eyeballed. The
gates that cover these skins:

```bash
./build.sh check      # contrast + widgets + smooth, every skin
```

- `build/contrast` asserts every ink/surface pair at 4.5:1 and every hairline
  at 1.2:1. Both M3 schemes pass 15 pairs each, first run, no tuning.
- `build/widgets` asserts the *rendered* geometry — that a solid action takes
  the radius the skin declares (which is how the `pill_actions` regression was
  caught: the test had medium radius hard-coded and failed loudly on the new
  skins).
- The probe used during development (`.scratch/m3probe.c`, gitignored) reads
  the frame back and reports the page/card luma step, the pill ratio, and
  accent coverage. Those three numbers are what distinguish M3 from a flat
  colour scheme:

```
skin             light  canvas   card     field    step
aurora           yes    246      255      233      +9
ember            no     12       21       17       +9
graphite         no     19       27       15       +8
paper            yes    237      247      224      +10
terminal         no     0        13       7        +13
glass            yes    236      248      224      +12
material         yes    233      249      222      +16
material-night   no     16       27       40       +11
```

Run against *every* skin, not just the new ones, this is also a consistency
check on the vocabulary: all eight raise the card above the page, and M3 is the
widest of them by a clear margin — which is the point. Measured geometry on the
rendered `material` frame:

```
card    x 24 y 24 w 672 h 118  radius 28   bg=luma 249  page=233  (+16)
button  w 672 h 44             radius 100  -> full pill (h/2 = 22)
field   shell w 672 h 30       radius 4    -> 4 dp
accent coverage 3.1% of frame
```

---

## 6. Prompt

The prompt below reproduces this work from a clean checkout. It is written for
an agent with filesystem and shell access to the repository, and it assumes
the toolchain in `README.md` (MSYS2 UCRT64 + `./build.sh`).

> **Task.** Add a Material 3 skin family to VQGraphies — `material` (light)
> and `material-night` (dark) — as *data only*, and write the documentation.
>
> **Constraints.**
> - Do not write a new renderer, component, or layout path. A skin is a
>   palette, a metric ramp, a type ramp and shape traits in `src/vqg_skin.c`.
>   If Material 3 needs a capability the vocabulary lacks, add the *smallest
>   trait* that expresses it (as `pill_actions` does) and wire it in the
>   painter — never special-case a skin name anywhere.
> - Every new public symbol follows the naming contract in `docs/NAMING.md`.
> - All eight skins must pass `./build.sh check`. Do not weaken an assertion
>   to make a new skin pass; make the assertion read the skin's declared
>   traits so it keeps its teeth for every skin.
>
> **Material 3 specifics to honour.**
> 1. Tonal surfaces. In light the surface stack darkens as containers rise; in
>    dark it lightens. Do *not* map the tokens literally: the spec's whole
>    stack spans ~6 luma and reads as one flat sheet here, because a card's
>    level-1 shadow is invisible on a near-white page — tone has to carry the
>    depth. Choose tones for a *visible* page→card step (≥12 luma) in the
>    correct direction, and say so in the docs as a deliberate departure.
>    Verify the direction by rendering, not by reasoning about hex codes.
> 2. Primary is an accent. Target roughly 3–5 % of frame coverage. In dark use
>    primary-80 (`#D0BCFF`) with on-primary `#381E72`.
> 3. Shape scale. Filled buttons are pills, text fields are 4 dp, cards are
>    12–28 dp. Express the button case with a `pill_actions` shape trait rather
>    than a second radius ramp. Gate the 4 dp field on that *same* trait: a
>    small field only carries meaning beside a pill, and applying it
>    unconditionally reshapes every field in the existing skins.
> 4. Verify with numbers, not by looking. Add or use a probe that reads the
>    framebuffer and reports: page luma, card luma, their step, the button
>    radius against its height, and accent coverage. Treat a negative step, a
>    step under 12, or an accent coverage outside 2–6 % as a failure.
>
> **Verification.**
> - `./build.sh check` — 8 skins × (contrast + widgets + smooth), 0 failures.
> - `./build.sh shot` — one PNG per skin plus a component catalogue in `out/`.
> - Report the measured ramp step for both schemes in the final message.
>
> **Pitfalls seen on the first attempt.** Watch for these; they are the
> expensive ones.
> - A literal token mapping produced a card *darker* than the page (step −6).
>   The rendered image looked like one flat sheet. Fix by widening the ramp.
> - The first dark ramp came out at +2 with a 1.7:1 hairline. A step that small
>   is invisible even though the hex codes "look" different.
> - The existing geometry assertion hard-coded `VQG_RADIUS_MD`, so both new
>   skins failed on arrival. The fix is to make the assertion read the skin's
>   declared trait — not to relax the assertion, and not to change the constant.
> - The first attempt applied the 4 dp field radius *unconditionally*. The gate
>   passed anyway, because nothing asserted field radius at all — but all six
>   older skins had quietly changed shape. Check for side effects on the
>   existing skins explicitly: render every skin before and after and compare
>   the PNGs byte for byte. Then add the missing assertion so the next person
>   cannot repeat the mistake.
> - The probe initially reported a field radius of 0; it was reading the column
>   wrapper instead of the field shell (`box.field->parent`). A probe that lies
>   is worse than no probe — sanity-check it against a value you already know.
>
> **Documentation** (`docs/MATERIAL3.md`): explain the tonal model and why it
> differs from Material 2; give the role mapping table for both schemes; call
> out each deliberate departure from the spec with the measurement that
> forced it; include this prompt.

Because the skin is data, a reviewer can diff it without reading a single
line of engine code — and swapping it at runtime is the normal path:

```c
vqg_skin_wear("material");
vqg_skin_wear("material-night");   /* the live tree repaints, nothing rebuilds */
```
