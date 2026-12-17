# Nhật ký thay đổi — VQEAFEngine / QEAF SDK

Phiên bản SDK hiện tại: **VQEAF SDK 0.1.0** (`qeaf version`). Nhật ký ghi theo
phiên bản ABI native và các đợt cập nhật SDK/engine.

## Định dạng thư viện `.vqe` (2026-12-17)

### SDK / compiler

- `sdk/tools/vqe.py` (mới): bộ đóng gói/kiểm/giải `.vqe` (VQE format 1, theo
  `docs/VQE.md` của VQGraphies) — `pack`, `list`, `verify`, `extract`,
  `resolve [--repo]`, `verify_consumers`.
  - 5 lớp VQGraphies dựng lại từ `libs/vqgraphies` bằng `zig cc -target
    x86_64-windows-gnu` + `zig ar` (giữ id/tên file/bố cục upstream):
    `org.vqgraphies.engine|vqg|qeaf|amber|vqeabi` (`vqgraphies-*-0.2.0.vqe`).
  - 8 gói header-only `org.vqeafengine.*` (kind mới `header`, bản 0.1.0) từ
    `framework/application_api`: `qeaf`, `material`, `game2d`, `game3d`,
    `gamepad-ui`, `media`, `net`, `os-services`, khai báo phụ thuộc theo chuỗi
    `#include`.
  - Bundle `org.vqgraphies`→`org.vqeafengine`:
    `vqeafengine-libraries-0.1.0.vqe` chứa `README.md`, `docs/VQE.md`,
    `docs/VQGRAPHIES.md`, `examples/smoke.c` (`sdk/tools/vqe_smoke.c`) và 13
    `payload/*.vqe`; `dist/vqe/SHA256SUMS.txt`.
  - `pack` kiểm từng gói (checksum, schema, đường dẫn, thành viên bundle), rồi
    `resolve` từng gói vào cây tạm và biên dịch probe consumer bằng
    `zig cc -I tree/include`; kiểm `zig ar t` không rỗng.
- `sdk/cli/qeaf.py`: lệnh `qeaf vqe ...` chuyển nguyên tham số cho
  `sdk/tools/vqe.py` (`--help` đi thẳng tới đó).
- `sdk/tools/vqe_smoke.c` (mới): consumer mẫu của bundle — kiểm `vqg_version`,
  vẽ AMBER và đếm 6377 điểm amber, theme QEAF, VQEABI với bảng v6 giả + bảng
  v9 (net suy giảm `-1`), và helper của các gói header (game2d, game3d,
  gamepad-ui, storage, time).
- `product/vqeafengine/test_vqe_packages.py` (mới, 13 test): pack vào thư mục
  tạm, verify 14 gói + `SHA256SUMS.txt`, kiểm manifest/bundle, chống sửa byte
  / entry lạ / tên `../` / thiếu file, luật `header` không có lib, resolve gói
  header, resolve bundle + biên dịch & chạy `examples/smoke.c`; đã thêm vào
  `run_windows.bat`.
- Tài liệu: `docs/VQE.md` (mới, tiếng Việt), cập nhật `docs/VQGRAPHIES.md`,
  `docs/README.md`, `sdk/cli/README.md`, `libs/vqgraphies/VENDOR.md`.
  `dist/vqe/` được `.gitignore`.

## Simulator `qeaf-sim.exe` ABI v9 dựng từ nguồn (2026-12-17)

- `sdk/simulator/win32/src/qeaf_sim.c`: front-end `qeaf-sim` (ABI v2..v9), giữ
  CLI/báo cáo/`--ui` của binary cũ; giải nén `.qeapp` bằng `CreateProcessA`
  (`tar.exe`) thay `system()`; sửa cảnh báo biên dịch (`LoadCursorA`,
  `net_errno` unused).
- `sdk/simulator/qesim.py`: `find_zig` từ toolchain SDK, `CORE_SOURCES` đủ 6
  nguồn → `build_simulator()` dựng `qeaf-sim.exe` khi thiếu/cũ bằng zig và nâng
  trần arena 8 MiB; `build_host()`; `png`/`screenshot` giữ nguyên.
- `sdk/cli/qeaf.py`: `qeaf simulate` dựng simulator từ nguồn (không còn nhánh
  ABI 6/7), luôn báo ABI 9; fallback bản có sẵn khi thiếu nguồn.
- `build/qeapp-simulator/qeaf-sim.exe`: thay bằng bản ABI v9 dựng từ nguồn,
  trần module arena 8 MiB (`sim_arena_bound.py --raise`).
- Test: `product/vqeafengine/test_sdk.py` (`SimulatorAvailabilityTests` mới),
  `examples/abi7-…`, `examples/abi9-…` (echo server loopback),
  `examples/vqeabi-demo-…` chuyển từ "simulator từ chối" sang "simulator chạy
  v7/v9"; `sdk/simulator/win32/README.md`, `CHANGELOG.md` cập nhật.
- Tài liệu ABI/VM/OS/NETWORK/KEYBOARD/GAME cập nhật: simulator là ABI v2..v9
  (v8 clipboard trong bộ nhớ tiến trình, IME headless; socket Winsock thật).

## Tích hợp thư viện VQGraphies (2026-12-17)

### SDK / compiler

- `libs/vqgraphies/` (mới): bản sao VQGraphies 0.2.0 (include, src, engine,
  docs, rust/qeaf) kèm `VENDOR.md`; thư viện tìm theo thứ tự
  `VQEAF_VQGRAPHIES` → `libs/vqgraphies` → `D://os-system//LibraryS//VQGraphies`.
- `sdk/compiler/vqg.py` (mới): danh sách 13 nguồn freestanding (VQE, QEAF,
  VQEABI, lifecycle, `vqeabi_rt.c`), nhúng Montserrat thành
  `vqeabi_font_bytes`/`vqeabi_font_size`, kiểm tra phiên bản.
- `sdk/compiler/qecompile.py`: `packaging/package.json` nhận
  `"libraries": ["vqgraphies"]`; `validate_packaging` kiểm tra mảng/trùng/tên
  lạ; `compile_native(..., libraries=)` biên dịch thư viện (nới cảnh báo `-w`)
  + font + `src/*.c` của app (vẫn `-Wall -Wextra -Werror`) và thêm include
  VQGraphies; `native_compile_command(..., includes=, strict=)`.
- `sdk/cli/qeaf.py`: `qeaf create --vqgraphies` (ngụ ý native, ABI 9, quyền
  `net.internet`, template mới `sdk/templates/hello-qeapp-vqgraphies`);
  `create` giữ các khoá thêm của template trong `packaging/package.json`
  (trước đây ghi đè làm mất `libraries`); `qeaf doctor` in VQGraphies.
- `examples/vqeabi-demo-qeapp-native` (mới): trang QEAF trên VQEABI ABI 9,
  card/nút/nhãn, `vqeabi_net_resolve("localhost")` trong `on_frame`; build
  x86_64 + arm64 bằng `qeaf build`; test build/inspect/validate/simulator từ
  chối/chạy host (skip nếu không có WSL).
- `examples/filemanager-qeapp-native/build.py`, `probe/run_probe.py` dùng
  `find_vqgraphies()`; `examples/filemanager-qeapp-rust/Cargo.toml` trỏ crate
  `qeaf` sang `libs/vqgraphies/rust/qeaf`; workspace `Cargo.toml` loại trừ
  crate này.
- `product/vqeafengine/test_sdk.py`: thêm `VqGraphiesIntegrationTests` (4 test)
  — resolver, header trùng framework, validate `libraries`, create + build
  `--vqgraphies` (66 test SDK đều qua).
- Tài liệu: [docs/VQGRAPHIES.md](docs/VQGRAPHIES.md); cập nhật
  [docs/README.md](docs/README.md).

### VQGraphies (upstream `D://os-system//LibraryS//VQGraphies`)

- VQEABI lên ABI v9: `include/vqeabi/qeaf_api.h` + `qeaf_native_abi.h` đồng bộ
  framework; `VQEABI_ABI_MAX 9`; `vqeabi_has_v9()`; kiểm tra kích thước bảng
  v9 khi init; 6 wrapper `vqeabi_net_resolve/open/state/send/recv/close`
  (`VQEABI_NET_TCP/UDP`, suy giảm `-1` trên v6–v8); `vqeabi_app.c` thông báo
  "ABI v6..v9".
- `tools/package/vqeabi_smoke.c`: mock bảng v9 + 164 kiểm tra; chạy thật bằng
  gcc UCRT64 (164/164 qua). `docs/VQEABI.md` cập nhật bảng v9 và giới hạn.
- `examples/qeaf_native/build.py`: `--abi 9`, manifest thêm `net.internet`;
  demo build được ABI 9 cho x86_64 (419 KB) và arm64 (397 KB).

## ABI v9 — kết nối internet (2026-12-17)

### SDK / compiler

- `sdk/cli/qeaf.py`, `sdk/qeapp/package.py`, `sdk/compiler/qen.py`,
  `sdk/compiler/qecompile.py`: chấp nhận `abi_version` **2–9**; thông báo lỗi
  đổi thành "2, 3, 4, 5, 6, 7, 8 or 9".
- `framework/application_api/qeaf_api.h`:
  - `qeaf_app_api_v9` là superset của v8 (kích thước **272 byte** trên arm64),
    giữ nguyên prefix v2–v8.
  - Thêm 6 callback: `net_resolve`, `net_open`, `net_state`, `net_send`,
    `net_recv`, `net_close`; enum `qeaf_net_kind_t` (TCP/UDP),
    `qeaf_net_state_t` (CLOSED/CONNECTING/OPEN), giới hạn
    `QEAF_NET_MAX_SOCKETS 8`, `QEAF_NET_MAX_IO 1 MiB` và mã lỗi
    `QEAF_NET_ERR_*` (-1..-11).
  - Helper `qeaf_api_supports_v9()` / `qeaf_api_v9()`.
- `framework/application_api/qeaf_native_abi.h`: thêm
  `QEAF_PERM_NET_INTERNET = 1u << 5` (quyền `net.internet`) và
  `QEAPP_IMPORT_API_V9 "qeaf_app_api_v9"`.
- `framework/application_api/qeaf_net.h` (mới): wrapper C
  `qeaf_net_resolve/open/state/send/recv/close`; host v6–v8 trả `-1`.
- `sdk/rust/src/api.rs`: thêm `ApiV9Raw`/`ApiV9` (layout 272 byte, assert
  `size_of`), các phương thức `net_*`, hằng `NET_*`/`NET_ERR_*`,
  `PERM_NET_INTERNET`, `permission_bit("net.internet")`; sửa lỗi biên dịch
  `ApiV8Raw` lồng struct con (nay liệt kê đủ field như v2–v7).
- `sdk/qeapp/package.py`: `KNOWN_PERMISSIONS` thêm `net.internet`.
- Rust `qeaf-format`/`qeaf-pack`: `import_by_abi` nhận 8/9, validate manifest
  và module nhận ABI 2–9, lọc import `(2..=9)`, test cập nhật theo.
- Runtime hỗ trợ ABI v9: **LinuxViolet `qeaf-run`** (`qeaf_host.c` thêm broker
  socket không chặn + `g_api_v9`/`qeaf_host_api_v9()`, `qeaf-run.c` chọn bảng
  v9, `qen_loader.c` nhận import `qeaf_app_api_v9`, `include/` đồng bộ
  header). `qeaf-sim.exe` vẫn v6-only; simulator build từ source tối đa v7.
- `examples/abi9-internet-qeapp-native` (mới): probe ABI v9 kiểm chứng
  resolve IPv4/localhost, TCP loopback echo, refused, giới hạn 8 socket, lỗi
  tham số và quyền `net.internet` (thiếu quyền → `-2`); `test-host.sh` thêm
  khối ABI9 (`ABI9_OK`, `ABI9_PERMISSION_OK`).
- Tài liệu: [docs/ABI_V9.md](docs/ABI_V9.md); cập nhật
  [docs/README.md](docs/README.md), [docs/NETWORK.md](docs/NETWORK.md).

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

### Máy ảo VQEAF — ảnh ROM VQE shell LinuxViolet (2026-12-17)

- `product/vqeafengine/app_overlay/os_assets/screens/`: thay bộ ảnh ROM bằng ảnh
  render **VQE shell** của LinuxViolet — giao diện chính hiện tại
  (`tools/shell-vq/*`, `tools/shell/preview.sh` →
  `out/vqg-demo/shell-{lock,home,apps,control,recents,settings,power}.ppm`,
  17/12). 1080×2340 PPM → 720×1560 PNG bằng LANCZOS 2/3. Còn **7 màn hình**
  (`apps`, `control`, `home`, `lock`, `power`, `recents`, `settings`); bộ 25
  ảnh classic `tools/launcher` (kể cả `home_apps`, `quick`, `store`…) nghỉ.
  Script: `tmp/update_rom_screens.py`; backup bộ cũ:
  `tmp/rom_screens_backup_launcher_20261217`.
- `OsLauncherView` viết lại theo shell VQE: 7 stage (`lock`→`home`→`apps`,
  `control`, `settings`, `recents`, `power`), tất cả đều tới được; vuốt lên từ
  dock mở ngăn ứng dụng, vuốt xuống từ thanh trạng thái mở trung tâm điều
  khiển, vuốt xuống trong ngăn ứng dụng về Home; trong trung tâm điều khiển:
  bánh răng / **Cài đặt** → `settings`, **Gần đây** → `recents`, **Nguồn** →
  `power`. Vùng chạm đo lại từ `screens_home.c` / `screens_system.c` (ô icon
  `x-16, y-16, 126×214`, dock 100/273/446/619 tại y 1448, pill 231..489 ×
  1252..1325, gear 624..704 × 106..182, nút rộng y 1032/1156).
- `prepare_app.py` `OS_SCREENS` còn 7 tên; `docs/VM.md` viết lại mục "QEAF OS
  trên màn hình máy ảo". `tmp/check_launcher.py` (offscreen Qt) kiểm 43 điểm:
  stage, vùng chạm, gutter trơ, cử chỉ, và `grab()` từng stage khớp PNG đã
  stage (mean|d| 0.3–1.6 so với 15–204 của bộ launcher cũ) → `LAUNCHER OK`.
- Test stale được sửa: `test_sdk` chờ thông báo ABI cũ (thiếu `or 8`);
  `test_qenlink_bss` đặt tên accessor theo `LIFECYCLE_EXPORTS`
  (`create`/`start`). Hai bộ `gamepad-landscape` và `abi7-timer-storage` gọi
  `wsl` nên bị sandbox chặn trên máy này (không liên quan thay đổi ảnh ROM).
- Đóng gói lại MSI 17/12 bằng `build_release.ps1` (overlay
  `build\app-20261217-064356`): `dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi`
  146.056.277 B, sha256 `4c2ba8cd…5576d7`; payload `VQEAFEngine.exe` 6.890.946 B
  `53773124…31bcb`; receipt `VQEAFEngine-1.0.0-x64.build.json` khớp. Kiểm cab
  (`tmp/verify_msi_screens.py`): exe + 7 PNG trong `cab*.cab` khớp hash overlay.
  Cài perMachine thay bản 16/12: ARP chỉ còn ProductCode
  `{D62B77B9-1EEE-4F34-88DA-472601821C05}`, exe đã cài đúng hash receipt, 7 ảnh
  ROM mới trong `C:\Program Files\VQEAFEngine\app\os_assets\screens`, smoke
  `VQEAFENGINE_SMOKE_EXIT=1` exit 0.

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
