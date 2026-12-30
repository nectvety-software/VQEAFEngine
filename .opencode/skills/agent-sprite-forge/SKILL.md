---
name: agent-sprite-forge
description: Turn a request into 2D QEAF game graphics in Rust — characters and palette variants (PixelSpec), motion and animation clips (rig_anim), tilemaps and collision layouts (layout_spec), and combat FX (fx). Ports the deterministic codeart2d core of 0x0funky/agent-sprite-forge (MIT) into crates/vqg-forge, baking PNG/BGRA/RGB565 atlases, qeaf_g_clip_t tables and qeaf_g_tilemap_t data for .vqg packages. Use for any sprite, character, boss, animation, tileset, map, level, parallax or FX request on QEAF Os / VQEAFEngine. Never uses MRE/VXP/VXPEmu or external image APIs.
---

# Agent Sprite Forge — Rust code-art for QEAF `.vqg` games

Rust port of the `codeart2d` core from
[0x0funky/agent-sprite-forge](https://github.com/0x0funky/agent-sprite-forge)
(MIT, © 2026 0x0funky). Source of truth: `crates/vqg-forge/` and
`docs/VQG_FORGE.md`.

## Route a request

| User asks for | Spec to write | Command |
|---|---|---|
| Character, creature, boss, prop, icon, palette variant | `codeart2d.pixelspec.v1` | `vqg-forge sprite <spec> --out DIR [--variant NAME]` |
| Idle breathing, walk, run, attack, motion clips | `codeart2d.rig_anim.v1` (+ `<rig.svg>`) | `vqg-forge anim <anim> [--rig <svg>] --out DIR` |
| Level, room, tilemap, collision, spawns/exits | `codeart2d.layout_spec.v1` | `vqg-forge map <layout> --out DIR` |
| Slash, flash, sparks, ring, dust, projectile | `codeart2d.fx.v1` | `vqg-forge fx <fx> --out DIR` |
| Check a spec before rendering | any of the above | `vqg-forge validate <spec>` |

Working examples are in `crates/vqg-forge/examples/` (copied under MIT from
upstream). Run from `D:\desktop-webapps\VQEAFEngine`:

```powershell
cargo test --offline -p vqg-forge
cargo run  --offline -p vqg-forge -- sprite crates/vqg-forge/examples/slime.pixelspec.json --variant blue --out MyApp/assets/forge/slime
cargo run  --offline -p vqg-forge -- anim   crates/vqg-forge/examples/hero.anim.json --rig crates/vqg-forge/examples/hero.rig.svg --out MyApp/assets/forge/hero
cargo run  --offline -p vqg-forge -- map    crates/vqg-forge/examples/meadow-layout.json --out MyApp/assets/forge/meadow
cargo run  --offline -p vqg-forge -- fx     crates/vqg-forge/examples/slash.fx.json --out MyApp/assets/forge/fx
```

## Required rules

1. **Code-drawn Rust only, offline.** No external image/video API or CLI;
   everything is deterministic from JSON + seed and reproducible byte-for-byte.
   Disclose the result as code-drawn art.
2. **Bake for QEAF `.qen`.** Use `*.rgb565` + `*.h` in `.rodata` via
   `qeaf_g_atlas_init()` / `qeaf_g_tilemap_t` / `qeaf_g_clip_t`; PNG is a preview
   only because `.qen` has no PNG decoder and no allocator. `0xF81F` is the
   chroma key; `blit_pixels` is a raw copy, so skip keyed pixels with a helper
   like `blit_keyed()` in `examples/vqg-forge-game/src/main.c`.
3. **Package as `.vqg`.** Build with `python sdk/cli/qeaf.py build <project>
   --config release`, validate `--device violet`, run `qeaf-sim` for visual
   proof (screenshot + lifecycle log + pixel hash). QEAF Os installs/runs only
   `.vqg`.
4. **Never draw a pixel/bitmap font by default**; outline/TrueType UI only,
   `qeaf_font_scale_percent()` for text sizes. Never use MRE/VXP/VXPEmu.
5. **Prove it.** `cargo test --offline -p vqg-forge` passes, generated PNG
   decodes cleanly, RGB565 byte length = `sheet_w * sheet_h * 2`,
   `map.tiles` length = `cols * rows`, and the `.vqg` actually runs.

## References

- `references/spec-formats.md` — schema fields and how to author characters,
  motion, maps and FX from a free-form request.
- `references/qeaf-runtime.md` — using generated atlases/tiles/clips in C/Rust
  `.qen` apps and packaging `.vqg`.
- `PROMPT.md` — canonical operating prompt.
- `docs/VQG_FORGE.md`, `docs/VQG_FORMAT.md`, `docs/GAME_ENGINE.md`.
