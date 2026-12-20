# Font rule — outline/TrueType by default, no pixel fonts without request, follow OS settings

Policy date: 2026-12-20. Canonical prompt:
`ai/prompts/font-no-pixel-prompt.md`. OS settings source of truth:
`D:\os-system\LinuxViolet\docs\fonts.md`.

## Rule

1. **Default:** every app UI uses an outline/TrueType family (Roboto, Inter,
   Be Vietnam Pro, Ubuntu, Google Sans Flex, Montserrat, Open Sans, Noto Sans,
   Kanit, Prompt, Playfair Display, Oswald...). Real text is rendered from
   TTF/OTF outlines.
2. **Forbidden by default:** pixel/bitmap/dot-matrix fonts, runtime
   `font8x8`/`font8x16` faces, hand-drawn dot glyphs, rasterized text images,
   and pixel-style families such as `bitcount-single` for app UI. The 8×8 ASCII
   face is a technical fallback, not a design choice.
3. **Exception:** only when the developer explicitly requests a pixel/bitmap
   font. Record scope (whole app vs decorative element), family and minimum
   size in the app README/changelog; do not spread the exception to other
   screens or body text.
4. **Follow LinuxViolet OS font settings** for UI text: font family, size,
   weight and italic are user settings, not app constants.

## LinuxViolet OS font settings (source of truth)

State files in `/opt/state/`:

| File | Values | Default | Meaning |
|---|---|---|---|
| `font_family` | `0..3` | `0` (Roboto) | 0 Roboto, 1 Montserrat, 2 Ubuntu, 3 DejaVu Mono |
| `font_scale` | `70..200`, presets 85/100/115/130/150 | `100` | System text size |
| `font_weight` | `0..2` | `0` | Regular / Medium (Đậm vừa) / Bold (Đậm) |
| `font_italic` | `0/1` | `0` | Italic |
| `display_scale` | `85..130`, presets 100/110/120 | `100` | Shell layout zoom only (`SDP()`), not app text size |

UI: Settings → Display → Customize display (family/size/weight/italic/display
zoom/reset) and Settings → Accessibility → Font size. Reset clears
`font_family`/`font_weight`/`font_italic` and sets `font_scale=100`; it does not
reset `display_scale`.

### QEAF apps (`.qeapp` under `qeaf-run`)

- Only **font size** is exposed: `qeaf_font_scale_percent(api)` (ABI v8) reads
  `/opt/state/font_scale`, default 100, **clamped 85–150**; ABI v6/v7 or no v8
  table returns `100`.
- Read it **once at startup**; changes apply on the next app run. Scale every
  text size with `qeaf_fonts_scaled_size(logical, percent)` (C) /
  `fonts::scaled_size` (Rust) or the 8 px-cell equivalent. Never hard-code a
  separate zoom factor.
- **ABI v8/v9 does not expose `font_family`, `font_weight` or `font_italic`.**
  Never claim the OS family/weight/italic apply, never read `/opt/state/font_*`
  directly from a `.qeapp`, and keep using the app's own outline family
  (`org.vqeafengine.fonts` / VQGraphies).
- `manifest.font` / `fonts/font_catalog.json` are design/SDK metadata only;
  LinuxViolet and `qeaf-sim` never read them, and a framebuffer hash change does
  not prove font selection.

### Native OS apps (nova-ui / VQE shell)

- `nv_text`/`nv_textw` and `shell_font(px)` automatically apply `font_scale`,
  `font_family`, `font_weight` and `font_italic`; pass the unscaled base `s`
  for geometry, measure with `nv_textw()`/`vqe_font_width()`, and do not
  double-scale or read the state files yourself in normal apps.
- Values are cached per process: a running nova-ui app picks up changes after
  relaunch; shell applies immediately.
- Do not apply `display_scale` in apps — that is shell layout zoom only.
- Custom VQGraphies renderers must use `nv_font_family_path(
  nv_font_family_index())`, `nv_font_weight()`, `nv_font_italic()`,
  `nv_font_scale_percent()` and `vqe_font_open_style()`; never hard-code `.ttf`.
- `nova-ui` does not auto-fallback per glyph: pick a family with Vietnamese
  coverage (Roboto is the safe default); Ubuntu may show `?` for missing marks.
  Bitmap fallback only scales (no style); Material Icons keep their style.

## How to satisfy the font rule

- **QEAPP native apps:** render outline text through the bundled font library
  `org.vqeafengine.fonts` (`framework/application_api/qeaf_fonts.h`,
  `docs/FONTS_LIBRARY.md`) or VQGraphies. `manifest.font` is design/SDK
  metadata only.
- **NovaLinux native apps:** use Roboto TTF via `nv_text`/`nv_textw` (family
  selectable through `/opt/state/font_family`) and `nv_icon` (Material Icons);
  never use `font8x16.h` as the main UI font.
- **Preview/design:** render the family that ships; do not approve a design
  from a pixel-font mock.
- **Text stays live:** no baked text in bitmaps; support Vietnamese
  diacritics/fallback and OS font scale at 85–150%.
- **Never hardcode a `.ttf` path.**

## Verification checklist

- [ ] No `font8x8`/`font8x16`/bitmap glyph path in the main UI code.
- [ ] App calls an outline renderer (font library, VQGraphies, native TTF) —
      not just a `manifest.font` edit.
- [ ] Vietnamese diacritics render with no `?`/tofu.
- [ ] 85%, 100%, 150% OS text scale have no clipping/overflow.
- [ ] QEAF: `qeaf_font_scale_percent` read once, all text sizes scaled, no
      claim of OS family/weight/italic, 100 fallback on v6/v7.
- [ ] Native: family/weight/italic/scale changes reflected after app relaunch;
      `display_scale` not double-applied.
- [ ] Preview/device screenshot shows outline strokes, not a pixel grid.
- [ ] Any pixel-font exception has an explicit developer request + README note.
