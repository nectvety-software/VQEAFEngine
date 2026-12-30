# Dùng asset `vqg-forge` trong app `.qen` trên QEAF Os

Runtime 2D của QEAF nằm ở `framework/application_api/qeaf_game.h` (ABI v6).
`.qen` là module freestanding: **không giải mã PNG, không cấp phát heap**. Mọi
ảnh phải là mảng `uint16_t` RGB565 phẳng trong `.rodata`, hoặc vẽ lúc khởi động
bằng `qeaf_g_paint_*`.

## 1. Sprite / animation atlas

```c
#include "qeaf_game.h"
#include "assets/forge/slime/atlas.h"   /* slime_pixels[], slime_WIDTH, ... */

qeaf_g_atlas_t atlas;
qeaf_g_atlas_init(&atlas, slime_pixels, slime_WIDTH, slime_HEIGHT,
                  slime_FRAME_W, slime_FRAME_H, 0);
qeaf_g_clip_t clip = { 0, slime_FRAMES, 12, 1 }; /* hoặc dùng anim.h */
/* Với atlas có nền trong suốt, dùng blit_keyed() bỏ pixel 0xF81F thay vì
 * qeaf_g_draw_frame() (raw copy); xem examples/vqg-forge-game/src/main.c. */
```

`0xF81F` là chroma key cho pixel trong suốt. Vì `blit_pixels` chép thô từng
hàng RGB565 (không có kênh alpha), app phải tự bỏ các pixel có giá trị này qua
hàm `blit_keyed()` (xem `examples/vqg-forge-game/src/main.c`); màu đen đục đã
được `vqg-forge` đẩy sang `0x0001` để không trùng key.

## 2. Bản đồ và tileset

```c
#include "assets/forge/meadow/map.h"      /* meadow_tiles[], *_COLS/*_ROWS, SOLID_MAX */
#include "assets/forge/meadow/tiles.h"   /* meadow_tileset_pixels[] */

qeaf_g_atlas_t tileset;
qeaf_g_atlas_init(&tileset, meadow_tileset_pixels, meadow_tileset_WIDTH, ..., 16, 16, 0);
qeaf_g_tilemap_t map = { meadow_COLS, meadow_ROWS, 16, 16, meadow_tiles, meadow_SOLID_MAX };
/* Tile id 0 = rỗng; 1..solid_max chặn di chuyển; > solid_max vẽ được nhưng đi qua được */
qeaf_g_draw_map(api, &scene, &cam, viewport);
```

## 3. Đóng gói `.vqg`

```text
MyApp/
  manifest.json                 format=qeapp, format_version=2, runtime=native,
                                abi_version=6, architecture=["arm64"], icon=assets/icon.rgba
  src/main.c                    #include các header atlas/map/clip
  assets/icon.rgba              64x64 BGRA (16384 byte)
  assets/forge/...              *.h, *.rgb565, *.json từ vqg-forge
  packaging/package.json
```

```powershell
python sdk/cli/qeaf.py build MyApp --config release
python sdk/cli/qeaf.py validate MyApp/build/releases/my-app.vqg --device violet
python sdk/cli/qeaf.py simulate MyApp/build/releases/my-app-x86_64.vqg --device violet --screenshot out.png
```

QEAF Os chỉ cài/chạy `.vqg`: `qeaf-install` → `/opt/apps/<id>` → `run.sh` →
`qeaf-run`. Không đóng gói `.qeapp`, `.vqea`, `.vqea-run`.
