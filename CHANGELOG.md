# Nhật ký thay đổi — VQEAFEngine / QEAF SDK

Phiên bản SDK hiện tại: **VQEAF SDK 0.1.0** (`qeaf version`). Nhật ký ghi theo
phiên bản ABI native và các đợt cập nhật SDK/engine.

## SDK 0.1.0 — ABI v8: dịch vụ hệ thống dùng chung (2026-12-16)

### SDK / compiler

- `sdk/cli/qeaf.py` và `sdk/compiler/qecompile.py`: chấp nhận
  `abi_version` **2–8** (trước đây 2–7).
- `sdk/compiler/qen.py`: thêm `ABI 8` / import `qeaf_app_api_v8`; header
  `.qen` vẫn 64 byte, `abi_version` byte 10.
- `framework/application_api/qeaf_api.h`:
  - `qeaf_app_api_v8` là superset của v7 (kích thước 224 byte trên arm64),
    giữ nguyên prefix v2–v7.
  - Thêm 10 callback: clipboard (`clip_set_text`, `clip_set_uri`,
    `clip_set_file`, `clip_peek`, `clip_count`, `clip_clear`), IME hệ thống
    (`ime_request`, `ime_poll`, `ime_cancel`) và `font_scale_percent`.
  - Helper `qeaf_api_supports_v8()` / `qeaf_api_v8()`; enum
    `qeaf_clip_kind_t` (TEXT/FILE/IMAGE/URI) và `qeaf_ime_kind_t`
    (TEXT/NUMERIC/PASSWORD).
- `framework/application_api/qeaf_native_abi.h`: thêm
  `QEAPP_IMPORT_API_V8 "qeaf_app_api_v8"`, mô tả ABI 2–8.
- `framework/application_api/qeaf_os_services.h` (mới): wrapper C cho
  clipboard/IME/font scale; trên host v6/v7 các thao tác trả `-1`/0 và font
  scale mặc định 100%.
- `sdk/rust/src/api.rs`: thêm `ApiV8Raw`/`ApiV8` (layout 224 byte), các
  phương thức clipboard/IME/font scale và kế thừa toàn bộ API v7.
- `sdk/compiler/qenlink.py`:
  - `QEN_IMAGE_BASE = 0x40000000`.
  - Chấp nhận `R_AARCH64_ABS64` / `R_X86_64_64` **trong data** (bảng con trỏ
    dữ liệu), cộng base khi link; từ chối ABS64 trong code.
- `sdk/qeapp/package.py`: chấp nhận `abi_version` **8** khi validate manifest
  và kiểm tra import `qeaf_app_api_v8`.
- `sdk/compiler/qecompile.py` / `sdk/qeapp/package.py`: giới hạn gói mặc định
  vẫn 512 KiB, có thể nâng bằng `VQEAF_QEAPP_MAX_BYTES` (ví dụ DOOM ~4.8 MiB).
- Runtime hỗ trợ ABI v8: **LinuxViolet `qeaf-run`**. `qeaf-sim.exe` prebuilt
  vẫn ABI v6-only; simulator build từ source hỗ trợ tối đa ABI v7, nên gói v8
  phải chạy bằng `qeaf-run-host` hoặc thiết bị.

### Header / thư viện mới

- `qeaf_os_services.h` — clipboard, bàn phím hệ thống, cỡ chữ hệ thống.
- Tài liệu: [docs/ABI_V8.md](docs/ABI_V8.md),
  [docs/KEYBOARD.md](docs/KEYBOARD.md),
  [docs/OS_SERVICES.md](docs/OS_SERVICES.md),
  [docs/OS_SERVICES_PROMPT.md](docs/OS_SERVICES_PROMPT.md),
  [docs/KEYBOARD_PROMPT.md](docs/KEYBOARD_PROMPT.md),
  [docs/ABI_V7.md](docs/ABI_V7.md). Skills agent `qeafengine-agent` (cả
  `ai/skills/` và `.agents/skills/`) cập nhật luật 13 và
  `references/os-services.md`.
- `examples/codeeditor-qeapp` chuyển sang ABI v8: bỏ bàn phím tự vẽ
  (`qeaf_keyboard.*` → `legacy/`), thêm toolbar soạn thảo `qeaf_toolbar.*`,
  nhập liệu `qeaf_ime_*`, clipboard dùng chung `qeaf_clip_*`, cỡ chữ theo
  `qeaf_font_scale_percent()`, nhấn giữ chọn từ + 2 handle kéo được + menu
  `CUT/COPY/PASTE/ALL`; lưu dự án `.qep` vào storage riêng (RAM fallback).
- `examples/abi8-os-services-qeapp-native` (mới): probe ABI v8 kiểm tra
  clipboard 4 loại/dedup/peek, font scale, và IME headless trả `-1`; chạy
  trong LinuxViolet `tools/qeaf/test-host.sh` (ABI8_OK).
- Mẫu/Tài liệu liên quan đã có: `qeaf_gamepad_ui.h`,
  `examples/gamepad-ui-qeapp-native/`, `examples/doom-qeapp-native/`.

## ABI v7 — timer + app-private storage (2026-12-15)

- `qeaf_app_api_v7`: thêm `write_file`, `list_dir`, `remove_file`, `now_ms`
  (19 field, giữ 15 field v6).
- `on_tick(handle, now_ms, dt_ms)` tuỳ chọn; `qeaf_time.h`,
  `qeaf_storage.h`; mẫu `examples/abi7-timer-storage-qeapp-native/`.
- Runtime chọn bảng theo ABI module: v2–v6 nhận bảng v6, v7 nhận bảng v7.
- Storage sandbox `<app-dir>/data/`, write tối đa 1 MiB, kiểm tra path
  traversal.
- `qeaf-sim.exe` prebuilt v6-only; v7 chạy trên LinuxViolet `qeaf-run`.

## ABI v6 — Material UI

- `measure_text`, `draw_text_ex`, `fill_rounded_rect`, `draw_elevation`.
- Thang chữ Material, canvas 720×1560 (landscape 1560×720), `qeaf_ui.h`.
- Các module ABI 2–5 nhận bảng v6 tương thích ngược.

## ABI v5 / v4 / v3 / v2

- **v5**: `layout_split_weighted`.
- **v4**: `draw_text_weighted`.
- **v3**: `blit_pixels`, `read_file_part`.
- **v2**: `log_utf8`, `draw_text`, `request_permission`, `read_file`, `free`.

## Thư viện & mẫu (không đổi ABI)

- **Media libraries**: `qeaf_videoplayer.h` (QVF, video không tiếng),
  `qeaf_musicplayer.h` (model/UI, không audio); xem
  [docs/MEDIA_LIBRARIES.md](docs/MEDIA_LIBRARIES.md). Bản OS native dùng
  Chromium/FFmpeg/mpg123/aplay nằm ở LinuxViolet.
- **Gamepad UI**: `framework/application_api/qeaf_gamepad_ui.h` — joystick đa
  chạm + A/B/X/Y có glow/ripple/elevation; demo portrait/landscape và DOOM.
- **Game layers**: `qeaf_game.h` (2D), `qeaf_game3d.h` (2.5D/3D), xem
  [docs/GRAPHICS_LIBRARY.md](docs/GRAPHICS_LIBRARY.md).
- **DOOM native QEAPP**: `examples/doom-qeapp-native` — doomgeneric,
  shareware WAD, canvas 1560×720, không audio; cần runtime map QEN tại
  `0x40000000`, ABS64 data relocations và `read_file` ≥ 32 MiB.
- **ABI v7 probe**: `examples/abi7-timer-storage-qeapp-native/`.

## Bản OS & runtime liên quan

- LinuxViolet hỗ trợ runtime QEAF native ABI **v2–v8**; xem
  `D:/os-system/LinuxViolet/CHANGELOG.md` và `docs/qeaf.md`.
- Ảnh OS mới nhất: `D:/os-system/LinuxViolet/out/boot-novalinux.music-app.img`
  (SHA-256 `0ccaba55d14d9f9ee881dc32a282ce2620b1746b857a677d599af84dac84949f`).
- Chưa flash/test trên thiết bị thật tại thời điểm ghi.
