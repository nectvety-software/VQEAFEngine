# vqg-forge

Rust port of the deterministic `codeart2d` core from
[agent-sprite-forge](https://github.com/0x0funky/agent-sprite-forge) (MIT),
producing QEAF-ready 2D game assets: characters/sprites (`pixelspec.v1`),
motion (`rig_anim.v1`), tilemaps (`layout_spec.v1`) and FX (`fx.v1`).

```powershell
cargo test --offline -p vqg-forge
cargo run  --offline -p vqg-forge -- sprite examples/slime.pixelspec.json --variant blue --out out/slime
cargo run  --offline -p vqg-forge -- anim   examples/hero.anim.json --rig examples/hero.rig.svg --out out/hero
cargo run  --offline -p vqg-forge -- map    examples/meadow-layout.json --out out/meadow
cargo run  --offline -p vqg-forge -- fx     examples/slash.fx.json --out out/fx
```

Outputs: PNG preview, BGRA `.rgba`, flat RGB565 atlas + C header for
`framework/application_api/qeaf_game.h` (`0xF81F` = chroma key; caller skips keyed
pixels because `blit_pixels` is a raw copy), and JSON
metadata. See `../../docs/VQG_FORGE.md` for the full integration guide and
`THIRD_PARTY_NOTICES.md` for upstream attribution.
