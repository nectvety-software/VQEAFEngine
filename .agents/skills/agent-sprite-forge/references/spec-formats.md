# Spec formats (ported from `codeart2d` v1)

All specs are UTF-8 JSON. `vqg-forge validate <file>` checks them before rendering.

## `codeart2d.pixelspec.v1` — characters, props, icons

- `name`, `canvas: [w, h]`, `anchor_px: [x, y]`
- `palette`: `{ "k": "#1a1c2c", ... }`; `variants`: `{ "blue": { "g": "#3b5dc9" } }`
- `poses`: named ASCII art row arrays (`.` or space = transparent, other chars index `palette`)
- `layers`: `[{name, z, origin:[x,y], rows:[...]}]`, sorted by `z`
- `frames`: `[{name, layers: {layer: {rows: "pose_name" | [...], dx, dy}}}]`
- `clips`: `{ "idle": { "frames": [...], "duration_ms": [...], "loop": true } }`
- `outline`: `{ "mode": "solid", "color": "k" }` adds a 4-neighbour silhouette border

Example: `crates/vqg-forge/examples/slime.pixelspec.json`.

## `codeart2d.rig_anim.v1` — motion and animation clips

- `rig`: path to SVG rig (`data-codeart="rig.v1"`, `<g id="..." data-pivot="x y" data-z="...">`,
  `<rect>`/`<circle>` with CSS classes mapped in `<style>`)
- `states`: state → clip name; `entry_reference`: default clip
- `clips.<name>.frames`: frame count; `duration_ms`: number or per-frame array;
  `loop`; `ease`: `linear|sine|in|out`
- `clips.<name>.tracks.<bone>.translate`: `[[t, [dx, dy]], ...]`;
  `.rotate`: `[[t, degrees], ...]`, `t ∈ [0,1]`

`vqg-forge anim` evaluates tracks at `t = i / frames`, emits `rig_anim.json`
(sampled transforms), `anim.h` (`qeaf_g_clip_t` table) and, with `--rig`,
`rig.png`/`rig.rgb565`/`rig.h` for rig preview. SVG `<path>` curves are not
rasterised by the Rust rig preview; use PixelSpec frames for complex poses.

Example: `crates/vqg-forge/examples/hero.anim.json` + `hero.rig.svg`.

## `codeart2d.layout_spec.v1` — maps and levels

- `map_id`, `size: [cols, rows]`, `tile_size`, `seed`, `base`
- `materials`: `{ "grass": {"color":"#5aa344"}, "water": {"color":"#2c62ab","walkable":false} }`
- `terrain`: shapes `ellipse` (`center`, `radius`, `wobble`), `road` (`width`, `points`), `rect` (`x,y,w,h`)
- `scatter`: `[{material, density}]` uses the deterministic seeded PRNG
- `spawns`, `exits`, `actor`: copied to `map.json` for game logic

Output: `map.tiles` (row-major `u8`, ids `1..=solid_max` are solid), `map.h`,
`tiles.rgb565`, `tiles.h`, `tiles.png`, `map.png`, `map.json`.

Example: `crates/vqg-forge/examples/meadow-layout.json`.

## `codeart2d.fx.v1` — combat and ambient effects

- `canvas: [w, h]`, `origin`, `palette`, `ramps`: named colour progressions
- `effects`: `[{id, durationMs, impactMs, seed, loop, ramps, primitives}]`
- `primitives`: `slash` (arc), `flash` (rays), `sparks` (gravity particles),
  `ring` (expanding), `dust` (soft blobs), `projectile` (orb + trail)

Output: `fx.png`, `fx.rgb565`, `fx.rgba`, `fx.h`, `fx.json`.

Example: `crates/vqg-forge/examples/slash.fx.json`.
