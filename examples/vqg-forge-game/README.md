# VQG Forge Game Sample

Dự án game 2D mẫu cho **QEAF Os** dùng toàn bộ đồ họa do Rust `vqg-forge` sinh
ra (port lõi `codeart2d` của `agent-sprite-forge`, MIT), đóng gói `.vqg`.

## Nội dung

| Spec (`specs/`) | Header nhúng (`src/forge/`) | Vai trò trong game |
|---|---|---|
| `icon.pixelspec.json` | `icon/atlas.h` + `assets/icon.rgba` | Biểu tượng 64×64 BGRA + badge HUD |
| `player.pixelspec.json` | `player/atlas.h` | Nhân vật slime 64×64, 4 khung idle, 2 biến thể palette |
| `hero.anim.json` + `hero.rig.svg` | `hero/rig.h`, `hero/anim.h` | Bạn đồng hành 64×64 thở/idle + bảng `qeaf_g_clip_t` |
| `meadow-layout.json` | `meadow/map.h`, `meadow/tiles.h` | Bản đồ 40×25 ô (32px), `solid_max=1` (nước chặn), spawns/exits |
| `slash.fx.json` | `fx/fx.h` | Hiệu ứng đòn STRIKE (slash + flash + sparks) |

Runtime dùng `framework/application_api/qeaf_game.h` (ABI v6):
`qeaf_g_atlas_init()`, `qeaf_g_tilemap_t`, `qeaf_g_anim_play()`, `qeaf_g_advance()`,
`qeaf_g_dpad_draw()`, `qeaf_g_button_draw()`. Mọi atlas là `uint16_t` RGB565
trong `.rodata` (`0xF81F` = chroma key, lọc bằng `blit_keyed()` trong `main.c`);
`.qen` không giải mã PNG.

## Sinh lại tài sản

```powershell
cd D:\desktop-webapps\VQEAFEngine
powershell -NoProfile -ExecutionPolicy Bypass -File examples\vqg-forge-game\scripts\generate_assets.ps1
```

## Build / kiểm chứng / chạy

```powershell
python sdk/cli/qeaf.py build examples/vqg-forge-game --config all
python sdk/cli/qeaf.py validate examples/vqg-forge-game/build/releases/vqg-forge-game.vqg --device violet
python sdk/cli/qeaf.py simulate examples/vqg-forge-game/build/releases/vqg-forge-game-x86_64.vqg `
  --device violet --screenshot out.png
```

Trên điện thoại: chép `build/releases/vqg-forge-game.vqg` vào `/sdcard/Download`
rồi chạm trong Nova Files (`qeaf-install` → `INSTALL-OK org.vqeaf.vqg-forge-game`).

Điều khiển: D-pad di chuyển, nút **STRIKE** kích hoạt FX; ABI v6 không có đồng hồ
nên mỗi sự kiện là một bước 16 ms.
