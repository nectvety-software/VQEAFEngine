# Prompt chuẩn — Tạo đồ họa game 2D bằng mã Rust (`vqg-forge`)

> Áp dụng khi người dùng yêu cầu **nhân vật, chuyển động/animation, bản đồ,
> hiệu ứng** cho game 2D chạy trên QEAF Os. Nguồn gốc: port lõi `codeart2d` của
> `agent-sprite-forge` (MIT, 0x0funky) sang Rust trong
> `D:\desktop-webapps\VQEAFEngine\crates\vqg-forge`.

## Hợp đồng bắt buộc

1. **Không vẽ bằng tay trong `src/main.c` và không phụ thuộc API ảnh/video ngoài.**
   Viết đặc tả JSON theo schema `codeart2d.*.v1` rồi biên dịch bằng
   `vqg-forge` (Rust):
   - Nhân vật / vật phẩm / icon → `codeart2d.pixelspec.v1` → `vqg-forge sprite ...`
   - Chuyển động (idle, walk, attack) → `codeart2d.rig_anim.v1` (+ rig SVG nếu có)
     → `vqg-forge anim ...`
   - Bản đồ / màn chơi → `codeart2d.layout_spec.v1` → `vqg-forge map ...`
   - Hiệu ứng → `codeart2d.fx.v1` → `vqg-forge fx ...`
2. **Đầu ra bắt buộc cho app `.qen`**: `*.rgb565` + `*.h` (`uint16_t` RGB565
   phẳng, `0xF81F` = chroma key trong suốt) để `#include` vào `.rodata`, dùng
   hàm blit lọc key (mẫu `blit_keyed()` trong `examples/vqg-forge-game/src/main.c`)
   vì `blit_pixels` là bản sao RGB565 thô, không có alpha) và dùng
   `qeaf_g_atlas_init()`, `qeaf_g_anim_play()`, `qeaf_g_tilemap_t`. PNG chỉ để
   xem trước/kiểm chứng; `.qen` không giải mã PNG và không cấp phát động.
3. **Mọi asset phải đi vào gói `.vqg`** qua
   `python sdk/cli/qeaf.py build <project> --config release`, sau đó
   `validate ... --device violet` và `simulate ... --screenshot out.png`.
   QEAF Os chỉ cài/chạy `.vqg`.
4. **Quy tắc font & UI**: outline/TrueType, không dùng font pixel/bitmap trừ khi
   yêu cầu rõ ràng; text scale qua `qeaf_font_scale_percent()`.
5. **Kiểm chứng thực**: `cargo test --offline -p vqg-forge` phải pass; sinh ảnh
   PNG mở được (Pillow/Image.open), atlas RGB565 có đúng kích thước
   `sheet_w * sheet_h * 2` byte, `map.tiles` đúng `cols * rows` byte, và gói
   `.vqg` chạy được trên `qeaf-sim` với lifecycle + pixel hash.

## Lệnh chuẩn

```powershell
cd D:\desktop-webapps\VQEAFEngine
cargo test --offline -p vqg-forge
cargo run  --offline -p vqg-forge -- validate crates/vqg-forge/examples/slime.pixelspec.json
cargo run  --offline -p vqg-forge -- sprite   <spec.json> --variant <name> --out <project>/assets/forge/<name>
cargo run  --offline -p vqg-forge -- anim     <anim.json> [--rig <rig.svg>] --out <project>/assets/forge/<name>
cargo run  --offline -p vqg-forge -- map      <layout.json> --out <project>/assets/forge/<name>
cargo run  --offline -p vqg-forge -- fx       <fx.json> --out <project>/assets/forge/<name>
python sdk/cli/qeaf.py build <project> --config release
python sdk/cli/qeaf.py validate <project>/build/releases/<name>.vqg --device violet
python sdk/cli/qeaf.py simulate <project>/build/releases/<name>-x86_64.vqg --device violet --screenshot out.png
```

Chi tiết schema, runtime và giới hạn: `docs/VQG_FORGE.md`,
`.agents/skills/agent-sprite-forge/SKILL.md`, `crates/vqg-forge/README.md`.
