---
name: vqg3d
description: Unified 2D/3D graphics library for QEAF Os, porting the core algorithms of three.js, PlayCanvas, Babylon.js, LittleJS, q1k3 and WaveFunctionCollapse into crates/vqg3d (Rust) and framework/application_api/qeaf_gfx.h (freestanding C). Use for perspective 3D scenes, software rasterization with z-buffer, PBR-lite materials, animation clips, immediate 2D sprites/particles, tilemaps and procedural WFC map generation in .vqg games. Never uses MRE/VXP/VXPEmu.
---

# VQG3D — thư viện đồ họa cho QEAF Os

Nguồn sự thật: `crates/vqg3d/` (Rust), `framework/application_api/qeaf_gfx.h`
(C freestanding), `docs/VQG3D.md`, `crates/vqg3d/THIRD_PARTY_NOTICES.md`.

## Chọn lớp phù hợp

| Nhu cầu | Rust (baking offline) | C trong `.qen` (`qeaf_gfx.h`) |
|---|---|---|
| Scene 3D, camera, ánh sáng, animation | `vqg3d::demo_scene()`, `Scene`, `Camera`, `AnimationClip` | `qeaf_gfx_draw_mesh()` với `Mat4` tĩnh |
| Tam giác/texture/z-buffer | `raster::render_scene()` → PNG/RGB565/C header | `qeaf_gfx_draw_triangle()` + `inv_w[]` |
| Sprite 2D, tile, hạt | `immediate2d::Canvas2D`, `Particles` | `qeaf_gfx_rect/line/circle/sprite()` |
| Sinh bản đồ procedural | `wfc::TiledModel` / `OverlappingModel` | `qeaf_gfx_wfc_solve()` (≤ 8 tile, ≤ 8×8) |

## Luật bắt buộc

1. `.qen` không libc/heap/GPU/PNG decoder: dùng `static uint16_t rgb[w*h]` +
   `static float inv_w[w*h]`, xuất hình qua `qeaf_gfx_present()` → `blit_pixels`.
2. `0xF81F` là chroma key; `blit_pixels` chép thô nên phải lọc key khi vẽ sprite.
3. Mọi tài sản đi vào gói `.vqg`: `python sdk/cli/qeaf.py build <project>
   --config release`, `validate --device violet`, `simulate --screenshot`.
4. Font UI outline/TrueType, không pixel font; không dùng MRE/VXP/VXPEmu.
5. Kiểm chứng bằng `cargo test --offline -p vqg3d` + ảnh PNG/RGB565 mở được +
   lifecycle/pixel hash của `.vqg` trên simulator.

## Lệnh nhanh

```powershell
cargo test --offline -p vqg3d
cargo run  --offline -p vqg3d -- doctor
cargo run  --offline -p vqg3d -- demo --out out/vqg3d --width 320 --height 240
cargo run  --offline -p vqg3d -- wfc  --out out/wfc --width 8 --height 8
```

Xem `PROMPT.md`, `references/algorithms.md` và `docs/VQG3D.md`.
