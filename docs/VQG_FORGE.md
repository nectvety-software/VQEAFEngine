# VQG Forge — đồ họa game 2D bằng mã Rust cho QEAF Os

`vqg-forge` là bản port **lõi `codeart2d`** của
[agent-sprite-forge](https://github.com/0x0funky/agent-sprite-forge) (MIT,
© 2026 0x0funky) sang **Rust**, tích hợp trực tiếp với runtime game 2D của QEAF
(`framework/application_api/qeaf_game.h`) và gói ứng dụng `.vqg`.

Agent dùng skill `.agents/skills/agent-sprite-forge/` để biến yêu cầu thành
đặc tả JSON → `vqg-forge` dựng khung hình, atlas RGB565, tileset và bảng clip
→ nhúng vào mã C/Rust của app `.qen` → đóng gói `.vqg` → chạy trên máy ảo
`qeaf-sim` hoặc cài trên QEAF Os. Không cần API ảnh/video bên ngoài; mọi đầu ra
đều xác định theo seed và có thể tái tạo byte-for-byte.

## Đặc tả hỗ trợ (giữ tương thích schema ASF)

| Lệnh | Schema | Đầu ra chính | Dùng cho |
|---|---|---|---|
| `sprite` | `codeart2d.pixelspec.v1` | `sheet.png`, `sheet.rgba`, `sheet.rgb565`, `atlas.h`, `sprite.json` | Nhân vật, vật phẩm, icon, biến thể palette, outline |
| `anim` | `codeart2d.rig_anim.v1` | `rig_anim.json`, `anim.h`, tuỳ chọn `rig.png` / `rig.rgb565` / `rig.h` | Chuyển động: idle thở, đi, chạy, đánh (keyframe translate/rotate, ease linear/sine) |
| `map` | `codeart2d.layout_spec.v1` | `map.tiles`, `map.h`, `tiles.png`, `tiles.rgb565`, `tiles.h`, `map.png`, `map.json` | Bản đồ: ellipse/road/rect, seed, collision `solid_max`, spawns/exits |
| `fx` | `codeart2d.fx.v1` | `fx.png`, `fx.rgb565`, `fx.rgba`, `fx.h`, `fx.json` | Hiệu ứng: slash, flash, sparks, ring, dust, projectile |
| `validate` | tự nhận diện | `valid <schema>` | Kiểm tra spec trước khi render |

## Lệnh

```powershell
# Từ gốc VQEAFEngine
cargo build --offline -p vqg-forge
cargo test  --offline -p vqg-forge
cargo run   --offline -p vqg-forge -- doctor
cargo run   --offline -p vqg-forge -- sprite crates/vqg-forge/examples/slime.pixelspec.json --variant blue --out out/slime
cargo run   --offline -p vqg-forge -- anim   crates/vqg-forge/examples/hero.anim.json --rig crates/vqg-forge/examples/hero.rig.svg --out out/hero
cargo run   --offline -p vqg-forge -- map    crates/vqg-forge/examples/meadow-layout.json --out out/meadow
cargo run   --offline -p vqg-forge -- fx     crates/vqg-forge/examples/slash.fx.json --out out/fx

# Hoặc qua vqeaf CLI
cargo run --offline -p qeaf-cli -- forge validate crates/vqg-forge/examples/slime.pixelspec.json
```

## Tích hợp với runtime QEAF 2D

- `.qen` **không có bộ giải mã PNG và không cấp phát động**: atlas phải được
  nạp từ `.rodata` dạng `uint16_t` RGB565 phẳng, hoặc vẽ bằng `qeaf_g_paint_*`.
  `vqg-forge` sinh thẳng `*.rgb565` + `*.h` (`static const uint16_t <symbol>_pixels[]`)
  để `#include` trực tiếp vào `src/main.c`, khởi tạo bằng `qeaf_g_atlas_init()`.
- **`0xF81F` (magenta) là chroma key cho pixel trong suốt.** `blit_pixels` của
  QEAF là bản sao hàng RGB565 thô (không có alpha, không tự bỏ pixel nền), nên
  app phải dùng hàm blit có lọc key (xem `blit_keyed()` trong
  `examples/vqg-forge-game/src/main.c`) trước khi vẽ sprite lên nền. Bộ ghi
  RGB565 ánh xạ alpha = 0 → `0xF81F`, màu đen đục → `0x0001` để không trùng key.
- Bản đồ xuất `map.tiles` (row-major `u8`, 0 rỗng, `1..=solid_max` chặn di
  chuyển) khớp `qeaf_g_tilemap_t`; `tiles.rgb565` + `tiles.h` là tileset atlas.
- Animation xuất bảng `qeaf_g_clip_t` `{first, count, fps, loop}`, dùng với
  `qeaf_g_anim_play()` / `qeaf_g_anim_advance()`.
- Đóng gói app vào `.vqg`:
  `python sdk/cli/qeaf.py build <project> --config release` rồi
  `python sdk/cli/qeaf.py validate <project>/build/releases/<name>.vqg --device violet`.

## Giới hạn đã biết

- Rig SVG chỉ hỗ trợ `<g data-pivot>`, `<rect>`, `<circle>` và màu từ `<style>`;
  đường cong `<path>` phức tạp không được raster hoá (vẫn có thể dùng PixelSpec
  hoặc vẽ bằng tay trong app).
- `fx` dùng định dạng nén stored cho PNG (không nén) nên tệp preview lớn hơn;
  atlas RGB565 gọn hơn và là thứ thực sự nhúng vào `.vqg`.
- Không port các route ảnh/video dùng API/CLI ngoài (`generate2dmedia`,
  `video2dsprite`) sang Rust; quy trình lõi code-art chạy hoàn toàn offline.

## Phân quyền / ghi công

Lõi ý tưởng, schema và ví dụ được port từ `agent-sprite-forge` theo **MIT**
(© 2026 0x0funky). Xem `crates/vqg-forge/THIRD_PARTY_NOTICES.md` và
`crates/vqg-forge/LICENSE-ASF-MIT.txt`.
