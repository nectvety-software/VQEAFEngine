# vqg3d

Unified 2D/3D graphics core for QEAF Os, porting the algorithms of
three.js, PlayCanvas, Babylon.js, LittleJS, q1k3 and WaveFunctionCollapse into
one Rust crate (`std`) plus a freestanding C header
`framework/application_api/qeaf_gfx.h`.

- `math.rs` — Vec3/Vec4, column-major Mat4 (perspective/lookAt/TRS), Quat slerp, RGB565
- `scene.rs` — Node/Component scene graph, Mesh, Texture, PBR-lite Material, Light, Camera, AnimationClip
- `raster.rs` — q1k3-style frustum-clipped, perspective-correct triangle rasterizer with `1/w` z-buffer, Lambert/specular shading, fog, PNG/RGB565/C-header output
- `immediate2d.rs` — LittleJS-style immediate 2D canvas, keyed sprite blit (`0xF81F`), tilemap, particles
- `wfc.rs` — tiled + overlapping WaveFunctionCollapse with backtracking
- `qeaf_gfx.h` — header-only C port for `.qen` modules (`blit_pixels`, 0 alloc, 0 libc)

```powershell
cargo test --offline -p vqg3d
cargo run  --offline -p vqg3d -- doctor
cargo run  --offline -p vqg3d -- demo --out out/vqg3d --width 320 --height 240
cargo run  --offline -p vqg3d -- wfc  --out out/wfc --width 8 --height 8 --seed 7
```

See `../../docs/VQG3D.md` and `THIRD_PARTY_NOTICES.md`.
