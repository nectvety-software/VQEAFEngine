# VQG3D — thư viện đồ họa 2D/3D thống nhất cho QEAF Os

`vqg3d` gom **lõi thuật toán** của 6 dự án đồ họa mã nguồn mở thành một crate
Rust (`crates/vqg3d`) và một header C freestanding
(`framework/application_api/qeaf_gfx.h`) cho app `.vqg` trên QEAF Os.

| Nguồn | Phần port | Module |
|---|---|---|
| three.js (MIT) | scene graph, Mesh/Material/Camera, TRS, chiếu phối cảnh | `math.rs`, `scene.rs` |
| PlayCanvas (MIT) | Entity/Component, tài nguyên, hệ thống phân cấp | `scene.rs` |
| Babylon.js (Apache-2.0) | PBR-lite (roughness/metallic/emissive), animation keyframe | `scene.rs`, `raster.rs` |
| LittleJS (MIT) | vẽ tức thời 2D, sprite lọc key, tilemap, hạt | `immediate2d.rs`, `qeaf_gfx.h` |
| q1k3 (MIT) | rasterizer tam giác đúng phối cảnh + z-buffer `1/w` | `raster.rs`, `qeaf_gfx.h` |
| WaveFunctionCollapse (MIT) | giải ràng buộc tiled/overlapping, entropy, backtrack | `wfc.rs`, `qeaf_gfx.h` |

Xem `crates/vqg3d/THIRD_PARTY_NOTICES.md` và `crates/vqg3d/licenses/` để biết
đầy đủ bản quyền/giấy phép từng nguồn.

## Hai chế độ dùng

1. **Offline bằng Rust (baking)**: dựng scene bằng `vqg3d::Scene`, render ra
   `*.png` (xem trước), `*.rgb565` (RGB565 phẳng) và `*.h` (`static const
   uint16_t ..._pixels[]`) để nhúng vào `.rodata` của `.qen`, hoặc sinh bản đồ
   bằng `wfc::TiledModel` / `wfc::OverlappingModel`.
2. **Trực tiếp trong `.qen` bằng C** (`qeaf_gfx.h`): không libc, không cấp phát;
   app cấp sẵn `static uint16_t rgb[w*h]` + `static float inv_w[w*h]`, gọi
   `qeaf_gfx_clear()`, `qeaf_gfx_draw_mesh()` / `qeaf_gfx_draw_triangle()`,
   `qeaf_gfx_rect/line/circle/sprite()`, `qeaf_gfx_wfc_solve()`, rồi
   `qeaf_gfx_present(api, &fb, x, y)` để đẩy qua `blit_pixels`.

`0xF81F` (magenta) là chroma key cho pixel trong suốt: `blit_pixels` chép thô
RGB565 nên phải dùng `qeaf_gfx_sprite()` / `blit_keyed()` để bỏ pixel key.

## Lệnh

```powershell
cargo test --offline -p vqg3d
cargo run  --offline -p vqg3d -- doctor
cargo run  --offline -p vqg3d -- demo --out out/vqg3d --width 320 --height 240
cargo run  --offline -p vqg3d -- wfc  --out out/wfc --width 8 --height 8
cargo run  --offline -p vqg3d -- render --scene scene.json --out out/scene
```

## Tích hợp với `.vqg`

Mọi kết quả đồ họa đều nhúng vào app `.qen` rồi đóng gói
`python sdk/cli/qeaf.py build <project> --config release` → `.vqg`, validate
`--device violet`, simulate bằng `qeaf-sim` để kiểm chứng lifecycle + pixel hash.
QEAF Os chỉ cài/chạy `.vqg`.
