# Thư viện đồ họa game 2D / 3D

VQEAFEngine cung cấp hai thư viện **header-only** trên ABI v6 (và dùng được
trong app v7 vì prefix tương thích):

```text
framework/application_api/qeaf_game.h      2D
framework/application_api/qeaf_game3d.h    3D / 2.5D
framework/application_api/qeaf_gamepad_ui.h joystick + A/B/X/Y UI
product/vqeafengine/api/qeaf_game*.h       bản mirror cho build
```

Cả hai là mã freestanding: không libc, không heap, không syscall. Game chỉ gọi
bảng `qeaf_app_api_v6` do runtime truyền vào. Đây là **software renderer**;
không có GPU/shader API trong ABI v6.

## Chọn thư viện

| Cần gì | Dùng |
|---|---|
| Platformer, top-down, tilemap, sprite, UI game | `qeaf_game.h` |
| 2.5D isometric, camera perspective, mesh, billboard, fog | `qeaf_game3d.h` |
| Joystick analog + nút A/B/X/Y đa chạm, có glow/ripple | `qeaf_gamepad_ui.h` |
| Cả hai trong một app | include cả hai; `qeaf_game3d.h` đã include `qeaf_game.h` |

### 2D — `qeaf_game.h`

- Q16.16 fixed point, không float;
- `qeaf_g_paint_*` vẽ atlas/sprite thủ tục;
- `qeaf_g_atlas_*` sprite sheet + frame;
- `qeaf_g_tilemap_*`, `qeaf_g_scene_*`, `qeaf_g_camera_*`;
- `qeaf_g_entity_*` (gravity, collision, animation);
- `qeaf_g_anim_*` clip/frame;
- `qeaf_g_particles_*` — pool particle cố định, visual SFX;
- `qeaf_g_input_*`, `qeaf_g_joystick_*`, `qeaf_g_dpad_*`,
  `qeaf_g_button_draw`;
- `qeaf_g_begin/set_viewport/tick/advance/render`.

### 3D / 2.5D — `qeaf_game3d.h`

- vector/matrix Q16.16, sin table, integer sqrt;
- perspective camera + near clip;
- triangle rasterizer, 1/z depth buffer;
- flat shading, directional light, ambient, fog;
- mesh + `qeaf_g3_draw_mesh`;
- billboard + depth sort + iso helpers;
- `qeaf_g3_particles_*`, flash, camera shake.

SFX trong cả hai thư viện là **visual effect**. ABI v6–v8 không có entry âm
thanh; audio thật cần một ABI sau này và mixer trong OS. ABI v7 thêm timer
(`now_ms`/`on_tick`) và app-private storage; ABI v8 thêm clipboard/bàn phím/cỡ
chữ, không thêm audio.

## Sample

- `examples/game-qeapp-native/` — platformer 720×1560, D-pad cũ.
- `examples/game3d-qeapp-native/` — 2.5D/3D mesh/billboard + scene FPS 360×780.
- `examples/fps-shooter-qeapp-native/` — FPS ABI v8: joystick ảo, bắn/nạp/lựu
  đạn/ngồi, depth u16 và streaming map từ `assets/map.bin`.
- `examples/gamepad-qeapp-native/` — full-screen 720×1560, joystick analog,
  library particles, không app bar/title.
- `examples/gamepad-landscape-qeapp-native/` — 1560×720 qua
  `"orientation": "landscape"`, joystick, animation, visual SFX.
- `examples/flappy-bird-qeapp-native/` — 720×1560, flap physics, pipe/score,
  collision, retry và particles; toàn bộ art vẽ bằng shape API.
- `examples/abi7-timer-storage-qeapp-native/` — timer + `on_tick` + storage
  app-private trên LinuxViolet ABI v7.
- `examples/notifications-qeapp-native/` — Notification Badges manager:
  badge số chưa đọc, chip lọc, toggle row, mark-all/clear-read.
- `examples/furry-guardian-qeapp-native/` — native vertical slice port:
  perspective camera, gate mesh, billboard units, waves/HP/SFX.

`qeaf-sim` chỉ chạy portrait 720×1560. Landscape test bằng
`qeaf-run-host` LinuxViolet hoặc thiết bị; xem [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

## Kiểm thử

```text
python -m unittest product\vqeafengine\test_game.py       # 2D header, joystick, particles
python -m unittest product\vqeafengine\test_game3d.py     # 3D maths/raster/particles
python -m unittest examples\gamepad-qeapp-native\tests\test_project.py
python -m unittest examples\gamepad-landscape-qeapp-native\tests\test_project.py
python -m unittest examples\flappy-bird-qeapp-native\tests\test_project.py
python -m unittest examples\abi7-timer-storage-qeapp-native\tests\test_project.py
```

## Giới hạn

- Canvas mặc định 720×1560; landscape opt-in chỉ có trên runtime OS có
  `orientation` (không phải `qeaf-sim`).
- **Badge là trong app**: ABI v6 không có API đặt badge lên icon launcher/system
  notification; muốn badge ngoài app phải mở rộng OS/ABI.
- Không có texture decoder/PNG; sprite phải là RGB565 do app vẽ sẵn.
- Không có shader, GPU hay retained scene graph; app sở hữu buffer và clock.
- Một frame là immediate-mode; app phải vẽ lại từ `on_input`.
