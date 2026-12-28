# VQEAFEngine

IDE PySide6 để phát triển ứng dụng **QEAPP native** chạy trên QEAF OS và
**Máy ảo VQEAF**. SDK QEAF (**VQEAF SDK 0.1.0**) biên dịch C/C++17 hoặc Rust
`no_std` freestanding thành module `.qen` (**ABI cài trên QEAF OS: 2–11**; mặc
định template là v6), đóng gói thành **`.vqg`** có chữ ký (ZIP chứa
`manifest.json` format_version 2, module `.qen`, `assets/icon.rgba` và chữ ký)
mà bộ cài `nova-package` của QEAF OS cài trực tiếp. **`.vqg` là định dạng gói
duy nhất**; `.qeapp` và `.vqea` đã bị loại bỏ (SDK chỉ còn đọc `.qeapp` cũ để
chuyển bằng `qeaf vqg`). Nhật ký thay đổi theo ABI/SDK:
[CHANGELOG.md](CHANGELOG.md).

> **VQEAFEngine và VXPEngine là hai dự án khác nhau.**
> Chúng chỉ dùng chung vỏ giao diện người dùng/installer. VQEAFEngine không dùng
> SDK MRE, `.vxp`, VXPEmu hay quy trình đóng gói của VXPEngine. Engine coremre,
> template VXP, các gói core và tài liệu VXP đã được **loại bỏ khỏi kho mã này**;
> khi làm việc với QEAPP, hãy dùng `qeaf.py`, `.vqg`, `.qen` và QEAF OS.

OS đích duy nhất của SDK/runtime trong kho này là **LinuxViolet**
(`D:\os-system\LinuxViolet`, hoặc `$env:VQEAF_OS_ROOT` khi cần ghim cây khác).

## Thành phần

- **IDE**: trình soạn thảo, quản lý dự án, build/run, Máy ảo VQEAF, công cụ
  thiết kế UI và kiểm tra gói.
- **QEAPP native**: `manifest.json` format version 2, `runtime = "native"`,
  module `.qen` kiến trúc `x86_64` hoặc `arm64`. Template và `qeaf create` mặc
  định **arm64** cho điện thoại LinuxViolet; `x86_64` chỉ dùng cho
  `qeaf-sim` trên host. `architecture` + `entry` phải khớp nhau; thiết bị thật
  là `aarch64`. Manifest có thể đặt `"orientation": "landscape"` để runtime OS
  cấp canvas 1560×720 và xoay display; `qeaf-sim` vẫn chỉ chạy portrait.
  Xem [docs/ARM64.md](docs/ARM64.md) và
  [docs/OS_ALIGNMENT.md](docs/OS_ALIGNMENT.md).
- **SDK QEAF**: `qeaf.py` (create/build/inspect/validate/preview/simulate/sign),
  compiler C/C++ và Rust, `qenlink`, simulator `qeaf-sim.exe`. Nằm ngay trong
  kho mã này tại `sdk/`, cùng header ABI ở `framework/application_api/`.
- **Công cụ Rust**: workspace `crates/` (std) port các công cụ `.qen` / `.vqg`
  sang Rust, binary `vqeaf`. Đây là công cụ kiểm tra/đóng gói, không phải
  runtime; `qeaf-sim` vẫn là runtime host.
- **QEAF OS**: giao diện thiết bị, launcher và runtime ứng dụng.
- **`.vqg`**: gói cài đặt duy nhất — ZIP đã ký (manifest, module `.qen`,
  icon, HMAC và chữ ký publisher Ed25519). Xem
  [đặc tả `.vqg`](docs/VQG_FORMAT.md).

## Chạy từ mã nguồn

```bat
run_windows.bat
```

Script tự tạo/sửa `.venv`, cài dependency còn thiếu và mở IDE. Có thể chạy trực tiếp:

```powershell
& ".venv\Scripts\python.exe" app\main.py
```

Yêu cầu: Windows x64, Python 3.11+, PySide6. Build QEAPP cần SDK QEAF và Zig
theo hướng dẫn của SDK.

## Dự án QEAPP

Scaffold native C nằm trong `template_qeapp_native/`; scaffold Rust `no_std`
nằm trong `template_qeapp_rust/` và dùng `sdk/rust/`. Cấu trúc tối thiểu:

```text
<project>/
  manifest.json
  src/main.c
  native/arm64/app.qen
  assets/icon.png
  assets/icon.rgba
  packaging/package.json
  build/releases/<ten>.vqg
  build/debug/<ten>.vqg
```

Template mới mặc định **arm64 cho QEAF OS (violet)**. Trong IDE: **Tạo dự án →
QEAPP native**, sau đó dùng thanh build:

- **Build .vqg** — biên dịch và đóng gói bản release arm64 ra `<tên>.vqg` để cài trên QEAF OS;
- **Run máy ảo QEAPP** — tự build bản x86_64 từ cùng mã nguồn rồi mở máy ảo;
- **Validate .vqg** — kiểm tra manifest, module `.qen`, chữ ký và điều kiện cài trên violet (`validate --device violet`).

Từ CLI, cùng một dự án build cho cả hai kiến trúc:

```powershell
python sdk\cli\qeaf.py build <project> --config release
python sdk\cli\qeaf.py build <project> --target x86_64 --config release
python sdk\cli\qeaf.py validate <project>\build\releases\<ten>.vqg --device violet
python sdk\cli\qeaf.py inspect <project>\build\releases\<ten>.vqg
```

## Quy trình lập trình → build `.vqg` cài trên QEAF OS

`.vqg` mà `nova-package` trên QEAF OS cài đặt là **gói ZIP đã ký** (không phải
container VQFA) với các ràng buộc bắt buộc:

- `manifest.json` có `"format": "qeapp"`, `"format_version": 2`, `"runtime": "native"`;
- `abi_version` là số nguyên trong khoảng **2..11** và **khớp** `abi_version` trong
  header 64 byte của module `.qen` (ABI 12 bị OS từ chối với `ABI_UNSUPPORTED`,
  SDK đã chặn từ lúc validate/build);
- `entry` là đường dẫn tương đối tới `.qen` (ví dụ `native/arm64/app.qen`), `architecture`
  là mảng đúng 1 phần tử (`["arm64"]` khi cài lên điện thoại);
- có `assets/icon.rgba` đúng **64×64 BGRA = 16.384 byte**;
- chữ ký `SIGNATURE` (HMAC-SHA256 khóa dev mặc định) hợp lệ; khi cài trên máy thật bằng
  Nova Files / `qeaf-install`, gói cần được ký publisher Ed25519 mà máy tin cậy
  (xem mục **Ký publisher** bên dưới).

Các bước từ đầu (chạy từ thư mục gốc VQEAFEngine):

```powershell
# 1. Kiểm tra toolchain: Zig 0.13.0 (cho C) và/hoặc Rust target bare-metal (cho Rust)
python sdk\cli\qeaf.py doctor
python sdk\cli\qeaf.py toolchain install   # nếu Zig chưa có; Rust: rustup target add aarch64-unknown-none x86_64-unknown-none

# 2. Tạo dự án — MẶC ĐỊNH (không cần cờ) là native C ABI v6 arm64 -> .vqg
python sdk\cli\qeaf.py create MyApp --id org.example.myapp --package-name my-app
#    hoặc native Rust no_std (không cần Zig, chỉ cần rustup target):
python sdk\cli\qeaf.py create MyRustApp --rust --id org.example.myrust --package-name my-rust

# 3. Viết code trong MyApp/src/main.c (hoặc MyRustApp/src/main.rs), rồi build:
python sdk\cli\qeaf.py build MyApp --config release
#    Tệp kết quả: MyApp\build\releases\my-app.vqg

# 4. Kiểm tra trước khi chép vào điện thoại:
python sdk\cli\qeaf.py validate MyApp\build\releases\my-app.vqg --device violet
python sdk\cli\qeaf.py inspect MyApp\build\releases\my-app.vqg
```

Tùy chọn `build` / `package` hữu ích:

- `--config release|debug|all` (mặc định `release` từ `qeaf build`): bản debug có thêm
  `debug/source-map.json` và bản sao nguồn trong `build/debug/<tên>.vqg`.
- `--target arm64|aarch64|x86_64`: build sang kiến trúc khác mà không sửa `manifest.json`
  trên đĩa; nếu khác kiến trúc gốc thì tên tệp có hậu tố `-x86_64.vqg` / `-arm64.vqg`.
- `-o <path>` / `--output <path>`: ghi gói ra đúng đường dẫn chỉ định (tự tạo thư mục cha,
  thay tệp nguyên tử). Yêu cầu `--config` là `release` hoặc `debug` (không đi kèm `all`),
  và với dự án native đuôi tệp phải là `.vqg`. Ví dụ:
  `python sdk\cli\qeaf.py build MyApp -o D:\dist\my-app-1.0.0.vqg`.

**Script `.qe` v1 cũ (`--script`):** chỉ dùng cho công cụ cũ; build ra `<tên>.qeapp`
kèm thông báo nhắc rõ. Muốn cài trên QEAF OS (`nova-package`, Nova Files, `qeaf-install`)
hãy tạo dự án native mặc định hoặc `--rust`.

### Ký publisher và cài lên điện thoại

```powershell
# Tạo cặp khóa publisher Ed25519 của nhà phát triển (giữ publisher.key bí mật)
python sdk\cli\qeaf.py publisher init --name "TenBan" --out keys

# Build kèm chữ ký publisher (đặt VQEAF_PUBLISHER_KEY trước khi build) rồi sign lại bằng khóa đó:
$env:VQEAF_PUBLISHER_KEY = "keys\publisher.key"
python sdk\cli\qeaf.py build MyApp --config release
python sdk\cli\qeaf.py validate MyApp\build\releases\my-app.vqg --device violet
# (Tùy chọn) Thêm khóa pub vào kho tin cậy cục bộ rồi kiểm bằng --require-trusted:
# python sdk\cli\qeaf.py trust add keys\publisher.pub
```

Chép tệp `.vqg` sang điện thoại rồi cài bằng **Nova Files** (chạm tệp `.vqg`) hoặc lệnh
`qeaf-install` trên QEAF OS. Khóa công khai của publisher phải được thêm vào danh sách
tin cậy của thiết bị trước nếu máy đòi `--require-trusted`. Để chạy thử nhanh trên PC,
build bản `x86_64` rồi `python sdk\cli\qeaf.py simulate <tệp>-x86_64.vqg`.

Tab **Thiết kế UI** xem trước trực tiếp trong IDE và, khi Máy ảo VQEAF đang
chạy đúng dự án, tự build lại và nạp lại `.vqg` sau mỗi lần tự lưu thiết kế
(giống chu trình sửa giao diện trong Android Studio). Xem
[docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

Lệnh SDK tương đương:

```powershell
& ".venv\Scripts\python.exe" sdk\cli\qeaf.py build "D:\Projects\Demo" --config release
& ".venv\Scripts\python.exe" sdk\cli\qeaf.py build "D:\Projects\Demo" --target x86_64 --config release
& ".venv\Scripts\python.exe" sdk\cli\qeaf.py inspect "D:\Projects\Demo\build\releases\demo.vqg"
& ".venv\Scripts\python.exe" sdk\cli\qeaf.py simulate "D:\Projects\Demo\build\releases\demo-x86_64.vqg"
```

IDE tìm SDK theo thứ tự: biến `VQEAF_SDK`, `sdk/cli/qeaf.py` trong cây dự án,
rồi `sdk/cli/qeaf.py` của chính kho mã này. **SDK, header ABI và engine game là
thành phần hạng nhất của kho mã** (`sdk/`, `framework/application_api/`), không
phụ thuộc checkout OS bên ngoài. Bản cài đặt dùng
`C:\Program Files\VQEAFEngine\sdk\cli\qeaf.py`.

## Toolchain Zig

`zig.exe` là trình biên dịch C duy nhất trong pipeline và **không** nằm trong
kho mã (321 MB). Lần đầu, nạp bản pin sẵn `0.13.0`:

```powershell
python sdk\cli\qeaf.py toolchain install   # tải, kiểm SHA-256, giải nén
python sdk\cli\qeaf.py toolchain status
python sdk\cli\qeaf.py toolchain path      # in đường dẫn cho script
```

Bản cài đặt vào `%LOCALAPPDATA%\VQEAFEngine\toolchain\zig-0.13.0`. Thứ tự tìm:
`ZIG` → `sdk/toolchain/zig` → cache người dùng → `QEAFDROPOS` → `zig` trên PATH.
`qeaf doctor` báo toolchain thiếu mà **không** tự tải.

## Công cụ Rust — `vqeaf`

Workspace `crates/` là bản port công cụ desktop sang Rust (`std`), tách biệt
với `sdk/rust/` (API `no_std` chạy bên trong `.qen`). Sáu crate:
`qeaf-format` (`.qen` + manifest), `qeaf-zip`, `qeaf-sign`, `qeaf-pack`
(`.vqg`), `qeaf-vqea` (bundle đời cũ) và `qeaf-cli` (binary `vqeaf`).

```powershell
cargo test --locked
cargo run --locked -p qeaf-cli -- version
cargo run --locked -p qeaf-cli -- package  "D:\Projects\MyApp" --config release
cargo run --locked -p qeaf-cli -- inspect  "D:\Projects\MyApp\build\releases\my-app.vqg" --json
cargo run --locked -p qeaf-cli -- validate "D:\Projects\MyApp\build\releases\my-app.vqg"
```

`vqeaf package` đóng gói một project **đã có module** `.qen` tại `entry` của
`manifest.json` thành `build/releases/<name>.vqg` (`--config debug` → `build/debug/`);
nó không biên dịch C/Rust và không thay `qeaf.py build` khi bạn vừa sửa `src/`.
Với gói lớn/số entry nhiều hơn giới hạn mặc định của công cụ Rust, thêm `--unlimited`.
Golden fixture của workspace sinh từ
Python SDK, nên Python vẫn là oracle cho đến khi có bằng chứng byte-equal.
`cargo test --offline` có thể lỗi nếu cache registry thiếu crate đúng version
trong `Cargo.lock`; dùng `--locked` hoặc `cargo fetch` rồi thử lại.
Xem [crates/README.md](crates/README.md).

## Máy ảo VQEAF

**Run Máy ảo VQEAF** build `.vqg` bản release rồi mở simulator `qeaf-sim`
trong khung **Redmi Note 7 Pro** (profile `violet`, canvas 720×1560). Cửa sổ
không viền, không bezel: framebuffer của simulator được nhúng vào khung thiết bị
và chạm/kéo trên đó được chuyển thành chuột trái cho ứng dụng đang chạy. Thanh
công cụ bên phải cho chạy/dừng, nạp `.vqg` khác, chụp màn hình, quay video
(10 FPS, cần ffmpeg) và toàn màn hình; ảnh/video lưu ở
`Pictures\Máy ảo VQEAF`. Trước khi framebuffer sẵn sàng, khung hiển thị shell
QEAF OS (boot → khoá → home/apps/control/settings) và chạy được các `.vqg`
mẫu đi kèm. Xem [docs/VM.md](docs/VM.md).

## Thiết kế giao diện

Mỗi dự án QEAPP có tab **Thiết kế UI** (`Ctrl+Shift+D`): kéo-thả thành phần,
đổi tỉ lệ màn hình theo preset (9:19.5, 9:16, 3:4, 16:9, 1:1, iPad 5:3…),
co giãn bố cục theo tỉ lệ mới và sinh `design/ui.json` + `src/ui_design.c/h`.
Bảng thành phần có nhóm **DI ĐỘNG** (Status Bar, Nav Bar, Search, Section, List Row,
Tab Bar, Home Bar) cùng nút **Mẫu di động** tạo nhanh màn hình Settings; thiết kế
được thu phóng đồng nhất, căn giữa trên canvas runtime 720×1560 nên không bị
méo khi tỉ lệ khác. IDE chỉ dùng dark theme thống nhất; màu app trong canvas và
runtime preview vẫn theo `design/ui.json` của nhà phát triển. Đây chỉ là bộ
giao diện, không thay đổi core/API/SDK QEAF.
Xem [docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

## Engine game — `qeaf_game.h`

Một lớp engine 2D **header-only** nằm cạnh `qeaf_material.h` trong
`framework/application_api/`. Không thêm ABI mới, không sửa OS: game build ra
là `.vqg` bình thường (bản `x86_64` chạy trên `qeaf-sim`, bản `arm64` cài trên máy thật).

Có sẵn: fixed-point Q16.16, va chạm rect/circle, tile map + di chuyển từng
pixel, sprite atlas và lật hình, animation theo `dt_ms`, entity/scene, camera
có kẹp biên, D-pad ảo, RNG tất định.

```c
qeaf_g_begin(&game, api, 720, 1560);
qeaf_g_set_viewport(&game, qeaf_g_rect(0, 140, 720, 1160));
qeaf_g_tick(&game, 16);          /* 16 ms mỗi lần có input */
```

> **Ràng buộc thật:** ABI v6 không có đồng hồ và không có callback mỗi frame —
> chỉ có `on_input`, nên engine chạy theo `dt_ms` do app tự đếm. **ABI v7** thêm
> `now_ms` và export `on_tick`; LinuxViolet gọi nó khoảng 60 Hz, còn
> `qeaf-sim.exe` vẫn là v6. Game cần tự chuyển động trên simulator v6 vẫn phải
> gửi sự kiện định kỳ; xem [docs/ABI_V7.md](docs/ABI_V7.md).

Dự án mẫu chạy được: [examples/game-qeapp-native](examples/game-qeapp-native) —
platformer 48×24 tile, trọng lực, nhảy, coin, D-pad ảo, vẽ toàn bộ sprite bằng
code (không cần file ảnh). Lớp 2.5D/3D nằm trong `qeaf_game3d.h` với camera,
depth buffer, mesh và billboard; xem
[docs/GAME_3D.md](docs/GAME_3D.md) và
[examples/game3d-qeapp-native](examples/game3d-qeapp-native).
Xem [docs/GAME_ENGINE.md](docs/GAME_ENGINE.md).

## Hộp VQEAF Container Format v1.0

Ngoài gói ZIP `.vqg`, SDK còn ghi được **hộp nhị phân v1.0** cho `.vqg`/`.vqe`:
header 64 B + manifest JSON/CBOR + payload + trailer 64 B chứa `archive_sha256`,
kèm chữ ký **Ed25519** trên digest đó, **delta patch** `copy-range/1` dựng bản mới
từ base đã xác thực, và asset theo `profile`/`stream`.

```powershell
# Ghi hộp v1.0 từ package đã build (kèm chữ ký publisher)
python sdk\cli\qeaf.py container build\releases\demo.vqg --sign-key keys\dev.json -o demo-vqg1.vqg
# Delta từ bản trước (4 KB thay vì gửi lại cả gói)
python sdk\cli\qeaf.py container build\releases\demo.vqg --delta-from old\demo.vqg --sign-key keys\dev.json -o demo-delta.vqg
python sdk\cli\qeaf.py inspect demo-vqg1.vqg
```

- Rust: `crates/qeaf-format` (`Container::parse`, `signature()`, `delta()`,
  `apply_delta()`), `crates/qeaf-sign` (`sha256`, `hmac_sha256`, `ed25519`).
- Python: `sdk/qeapp/container.py` (writer/reader/validator, patch builder),
  `sdk/qeapp/publisher.py` (Ed25519 + key store).
- Hằng số layout dùng chung với thiết bị:
  [framework/application_api/qeaf_container.h](framework/application_api/qeaf_container.h),
  mirror byte-identical ở LinuxViolet `tools/qeaf/include/`; test
  `cargo test -p qeaf-format --test header_parity` giữ hai bản khớp nhau.
- Writer vẫn **opt-in** (`--container v1`, `qeaf container`): mặc định đóng gói
  ZIP như cũ để máy chưa cập nhật loader vẫn cài được.

## Định dạng gói `.vqg`

`.vqg` là định dạng gói **duy nhất** của VQEAFEngine/QEAF OS; `.qeapp` và
`.vqea` đã bị loại bỏ. Gói là ZIP đã ký với các entry:

- `manifest.json` — `format: "qeapp"`, `format_version: 2`, `runtime: "native"`,
  `abi_version` trong khoảng 2..11;
- `native/<arch>/app.qen` — module QEN1 cho `arm64` (điện thoại) hoặc
  `x86_64` (simulator host);
- `assets/icon.rgba` — biểu tượng 64×64 BGRA;
- `SIGNATURE` — HMAC-SHA256 phát hiện sửa gói;
- `PUBLISHER.SIG` (tùy chọn) — chữ ký Ed25519 của nhà phát hành.

```powershell
python sdk\cli\qeaf.py build "D:\Projects\Demo" --config release
python sdk\cli\qeaf.py validate "D:\Projects\Demo\build\releases\demo.vqg" --device violet
python sdk\cli\qeaf.py inspect "D:\Projects\Demo\build\releases\demo.vqg"
```

Bộ cài `nova-package` trên QEAF OS và `qeaf-verify` kiểm chữ ký, kiến trúc và
module trước khi cài. Chi tiết bố cục ZIP, manifest, giới hạn và chữ ký ở
[docs/VQG_FORMAT.md](docs/VQG_FORMAT.md).

## Font giao diện

IDE đóng gói sẵn sáu family từ `fonts/`: Google Sans Flex, Roboto, Ubuntu,
Kanit, Prompt và Bitcount Single. Font ứng dụng mặc định là **Roboto**; font
giao diện IDE mặc định là font hệ thống, chọn tại **Cài đặt → Font giao diện**
và lưu trong `QSettings` khóa `ui/font_family`.

`app/font_manager.py` đăng ký font bằng Qt; `product/vqeafengine/prepare_app.py`
chép 17 mặt chữ + 6 giấy phép vào `resources/fonts` khi đóng gói. Xem
[docs/FONTS.md](docs/FONTS.md).

> **Giới hạn host + thiết bị:** cả `qeaf-sim` và LinuxViolet hiện không đọc
> `manifest.font`; runtime vẽ face 8×8 ASCII. Đổi font app chỉ có tác dụng
> trong IDE/designer hoặc khi app tự mang TTF và tự render (VQGraphies). Python
> SDK vẫn validate id và từ chối font lạ. Xem
> [docs/OS_ALIGNMENT.md](docs/OS_ALIGNMENT.md).

## Bố cục kho

```text
sdk/cli/                     qeaf.py (create/build/validate/preview/simulate/sign), vqea.py
sdk/compiler/                qecompile.py, qen.py, qenlink.py, qenrust.py, toolchain.py
sdk/qeapp/                   đọc/kiểm gói .vqg, chữ ký HMAC, publisher
sdk/simulator/, sdk/rust/, sdk/templates/   scanout, API Rust no_std, scaffold
sdk/toolchain/               zig (tải bằng `qeaf toolchain install`, KHÔNG commit)
crates/                      Rust tooling: qeaf-format/zip/sign/pack/vqea/cli
framework/application_api/   header ABI v2–v8 + qeaf_material.h + qeaf_game*.h
build/qeapp-simulator/       qeaf-sim.exe đóng sẵn (runtime host)
app/                         IDE PySide6, font manager, runner
template_qeapp_native/       scaffold QEAPP C ABI v6
template_qeapp_rust/         scaffold QEAPP Rust no_std
examples/game-qeapp-native/  game mẫu dùng qeaf_game.h
examples/gamepad-qeapp-native/ game mẫu full-screen, joystick analog, không HUD
examples/gamepad-landscape-qeapp-native/ game mẫu landscape 1560x720, joystick, visual SFX
examples/flappy-bird-qeapp-native/ Flappy Bird 720x1560: flap, pipe, score, retry
examples/abi7-timer-storage-qeapp-native/ ABI v7 on_tick + app-private storage probe
examples/abi8-os-services-qeapp-native/  ABI v8 clipboard/IME/font-scale probe
examples/codeeditor-qeapp/   CodeEditor ABI v8: OS keyboard, shared clipboard, long-press handles
examples/notifications-qeapp-native/ notification manager + badges, filter, mark/clear
examples/furry-guardian-qeapp-native/ native 3D vertical slice port (qeaf_game3d)
examples/game3d-qeapp-native/ game mẫu 2.5D/3D/FPS dùng qeaf_game3d.h
examples/fps-shooter-qeapp-native/ FPS ABI v8: joystick, bắn, map streaming 360x780
examples/terminal-qeapp-native/ terminal mẫu: nhập lệnh, bàn phím ảo, lệnh nội bộ
product/vqeafengine/         overlay, build MSI, vqea.py, verify
product/vqeafengine/api/     qeaf_game*.h (nguồn gốc; copy sang framework khi build)
fonts/                       nguồn font và giấy phép
docs/                        tài liệu kỹ thuật
dist-vqeafengine/            MSI và checksum đã phát hành
```

## Kiểm tra và đóng gói

```powershell
# Toàn bộ kiểm tra như lệnh `run_windows.bat test` chạy:
# vqea, sdk, ui_design, net, label_fit, game, game3d, sim_arena,
# examples/game3d, codeeditor, template C/Rust và project_create
& ".\run_windows.bat" test

# Rust app API (no_std) và Rust tooling workspace
cargo test --manifest-path sdk\rust\Cargo.toml
cargo test --locked

# Riêng hợp đồng SDK: sdk/ + framework/ là hạng nhất, không còn đường dẫn chết,
# build C native chạy end-to-end trên cả x86_64 và arm64,
# biến toàn cục xuyên translation unit không sinh GOT,
# và mọi suite đều được nối vào lệnh test ở trên
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_sdk.py

# Kiểm thử tương thích đọc gói cũ
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_vqea.py

# VQEAF Container Format v1.0: reader Rust, hằng số header, writer golden
cargo test -p qeaf-format && cargo test -p qeaf-sign
python crates/qeaf-format/tests/test_container_writer.py

# Kiểm thử engine game (biên dịch header + 260 assertion trên host)
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_game.py

# Kiểm tra overlay (font, branding, mục tiêu build)
& ".venv\Scripts\python.exe" product\vqeafengine\prepare_app.py

# Đóng gói MSI (cần WiX 3.14, SDK QEAF và Zig)
& product\vqeafengine\build_release.ps1
```

## Tài liệu

- [Máy ảo VQEAF](docs/VM.md)
- [ABI v8: dịch vụ hệ thống dùng chung](docs/ABI_V8.md) — clipboard 4 loại, bàn phím hệ thống, cỡ chữ 85–150%
- [ABI v7: timer + storage](docs/ABI_V7.md)
- [Bàn phím hệ thống](docs/KEYBOARD.md) — `qeaf_ime_*`, không tự vẽ bàn phím, chọn văn bản + handle
- [Dịch vụ OS](docs/OS_SERVICES.md) — shared clipboard, font scale, menu nhấn giữ
- [Ví dụ CodeEditor ABI v8](examples/codeeditor-qeapp/README.md)
- [Đối chiếu với LinuxViolet](docs/OS_ALIGNMENT.md)
- [Thiết kế giao diện QEAPP](docs/UI_DESIGNER.md)
- [Engine game `qeaf_game.h`](docs/GAME_ENGINE.md)
- [Thư viện đồ họa 2D / 3D](docs/GRAPHICS_LIBRARY.md)
- [Engine game 2.5D/3D `qeaf_game3d.h`](docs/GAME_3D.md)
- [Terminal QEAPP mẫu](examples/terminal-qeapp-native/README.md)
- [Công cụ Rust `crates/`](crates/README.md)
- [Mục tiêu build arm64 và ràng buộc GOT](docs/ARM64.md)
- [Định dạng `.vqg`](docs/VQG_FORMAT.md)
- [Font giao diện](docs/FONTS.md)
- [Scaffold QEAPP native](template_qeapp_native/README.md)
- [Audit chuyển đổi Rust](docs/RUST_MIGRATION_AUDIT.md)

Kho mã không còn `engine/coremre`, `template_blank`, `third_party`, gói core
VXP, công cụ `.vxp` hay tài liệu VXP. Chỉ các tệp trong danh sách trên là đặc
tả hiện hành của VQEAFEngine.
