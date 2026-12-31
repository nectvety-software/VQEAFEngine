# Prompt chuẩn — Đồ họa 2D/3D bằng Rust `vqg3d` cho QEAF Os

> Dùng khi người dùng yêu cầu dựng cảnh 3D, camera, ánh sáng, sprite 2D,
> tilemap, hạt hoặc sinh bản đồ procedurally cho game `.vqg` trên QEAF Os.

## Hợp đồng bắt buộc

1. **Dùng `crates/vqg3d` (Rust) để bake hoặc `qeaf_gfx.h` (C freestanding) để
   render trong `.qen`** — port lõi của three.js, PlayCanvas, Babylon.js,
   LittleJS, q1k3, WaveFunctionCollapse (xem `crates/vqg3d/THIRD_PARTY_NOTICES.md`).
   Không viết lại raycaster/rasterizer tự tạo khi thư viện đã có.
2. **`.qen` không có libc, heap, GPU hay PNG decoder**: atlas là `uint16_t`
   RGB565 phẳng trong `.rodata` (`qeaf_gfx_atlas` / `qeaf_gfx_fb_t`), hoặc vẽ
   trực tiếp vào buffer tĩnh rồi `qeaf_gfx_present(api, &fb, ...)` qua
   `blit_pixels`. `0xF81F` là chroma key; bỏ pixel key khi vẽ sprite.
3. **3D**: dùng `Scene`/`Node`/`Mesh`/`Material`/`Camera`/`Light`/`AnimationClip`
   offline hoặc `qeaf_gfx_draw_mesh()` trên thiết bị (z-buffer `1/w`, frustum
   clip, perspective-correct UV, Lambert + specular, fog).
4. **2D & sinh bản đồ**: `Canvas2D`/`Particles` (LittleJS) và
   `wfc::TiledModel` / `wfc::OverlappingModel` (WaveFunctionCollapse, seed xác
   định, có backtracking).
5. **Đóng gói `.vqg`** qua `python sdk/cli/qeaf.py build <project> --config
   release`, validate `--device violet`, simulate x86_64 có screenshot + pixel
   hash + lifecycle log. UI text dùng font outline, không pixel font.

## Lệnh kiểm chứng

```powershell
cargo test --offline -p vqg3d
cargo run  --offline -p vqg3d -- demo --out out/vqg3d --width 320 --height 240
cargo run  --offline -p vqg3d -- wfc  --out out/wfc
python sdk/cli/qeaf.py validate <project>/build/releases/<name>.vqg --device violet
python sdk/cli/qeaf.py simulate <project>/build/releases/<name>-x86_64.vqg --device violet --screenshot out.png
```

Tài liệu: `docs/VQG3D.md`, `crates/vqg3d/README.md`,
`framework/application_api/qeaf_gfx.h`, `.agents/skills/vqg3d/SKILL.md`.
