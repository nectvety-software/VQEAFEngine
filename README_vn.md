# VQEAFEngine

[English](README.md) | **Tiếng Việt**

VQEAFEngine là IDE PySide6 và bộ công cụ cho ứng dụng **QEAPP native** chạy
trên **QEAF OS** và **Máy ảo VQEAF**. SDK QEAF (**VQEAF SDK 0.1.0**) biên dịch
mã C/C++17 hoặc Rust `no_std` freestanding thành module `.qen` và đóng gói
thành **`.vqg`** có chữ ký để bộ cài `nova-package` của QEAF OS cài trực tiếp.
**`.vqg` là định dạng gói duy nhất**; `.qeapp` và `.vqea` đã bị loại bỏ (SDK chỉ
còn đọc `.qeapp` cũ để chuyển bằng `qeaf vqg`). Lịch sử ABI/SDK xem
[CHANGELOG.md](CHANGELOG.md).

> **VQEAFEngine và VXPEngine là hai dự án khác nhau.** Chúng chỉ dùng chung vỏ
> giao diện/installer. VQEAFEngine không dùng SDK MRE, `.vxp`, VXPEmu hay quy
> trình đóng gói của VXPEngine. Engine coremre, template VXP, các gói core và
> tài liệu VXP đã được **loại bỏ khỏi kho mã này**; khi làm việc với QEAPP, hãy
> dùng `qeaf.py`, `.vqg`, `.qen` và QEAF OS.

OS đích duy nhất của SDK/runtime trong kho mã này là **LinuxViolet**
(`D:\os-system\LinuxViolet`, hoặc `$env:VQEAF_OS_ROOT` khi cần ghim cây khác).

## Điểm nổi bật

- **Một định dạng gói duy nhất** — `.vqg`: ZIP đã ký chứa `manifest.json`
  (`format_version` 2, `runtime: "native"`), module `.qen` cho `arm64` hoặc
  `x86_64`, `assets/icon.rgba`, `SIGNATURE` HMAC và `PUBLISHER.SIG` Ed25519 tùy
  chọn.
- **Header ABI và trình biên dịch native** — ABI v2–v14 (template mặc định:
  v6), bảng API chỉ nối thêm và tương thích byte với các phiên bản trước. Các
  bổ sung gần đây: system overlay (v10), HTTP/HTTPS + REST + gRPC (v13) và
  Bluetooth (v14). Quy tắc manifest/cài đặt xem
  [docs/VQG_FORMAT.md](docs/VQG_FORMAT.md).
- **Hai ngôn ngữ app native** — C/C++17 freestanding (`qeaf.py build`) và Rust
  `no_std` (`qeaf.py create --rust`), cùng tạo ra `.vqg` cho `arm64` (thiết bị)
  và `x86_64` (simulator host).
- **Hệ sinh thái thư viện `.vqe`** — các lớp VQGraphies, thư viện framework C11
  + Rust `no_std` (Design Materials, Responsive, fonts, media, game engine,
  networking, game…), component OS NovaLinux; `sdk/tools/vqe.py pack` đóng gói
  vào `dist/vqe/` và bundle `vqeafengine-libraries`.
- **Đồ họa và game** — `qeaf_game.h` (2D), `qeaf_game3d.h` (2.5D/3D),
  `qeaf_gfx.h`, `vqg3d` (bản port Rust + C thuật toán three.js/PlayCanvas/
  Babylon.js/LittleJS/q1k3/WaveFunctionCollapse), gamepad UI, multi-touch, SFX,
  FPS metrics và anti-aliasing.
- **Tích hợp thiết bị** — bàn phím/IME hệ thống, lịch sử clipboard dùng chung,
  cỡ chữ OS, system overlay, quyền ứng dụng và runtime LinuxViolet.
- **IDE** — quản lý dự án, build/run, Máy ảo VQEAF, Thiết kế UI và kiểm tra gói
  trong một ứng dụng PySide6.

## Thành phần

- **IDE** — trình soạn thảo, quản lý dự án, build/run, Máy ảo VQEAF, Thiết kế
  UI và kiểm tra gói.
- **QEAPP native** — `manifest.json` format version 2, `runtime = "native"`,
  module `.qen` kiến trúc `x86_64` hoặc `arm64`. Template và `qeaf create` mặc
  định **arm64** cho điện thoại LinuxViolet; `x86_64` dùng cho `qeaf-sim` trên
  host. `architecture` và `entry` phải khớp nhau; kiến trúc thiết bị thật là
  `aarch64`. Manifest có thể đặt `"orientation": "landscape"` để runtime OS cấp
  canvas 1560×720 (simulator host vẫn giữ portrait). Xem
  [docs/ARM64.md](docs/ARM64.md) và [docs/OS_ALIGNMENT.md](docs/OS_ALIGNMENT.md).
- **SDK QEAF** — `sdk/cli/qeaf.py` (create/build/inspect/validate/preview/
  simulate/sign, publisher keys, container writer và công cụ `.vqe`), trình
  biên dịch C/C++ và Rust, `qenlink` và simulator host `qeaf-sim.exe`. SDK nằm
  ngay trong kho mã tại `sdk/`; header ABI ở `framework/application_api/`.
- **Công cụ Rust** — workspace `crates/` (std) port các công cụ desktop
  `.qen`/`.vqg` sang Rust, binary `vqeaf`. Đây là công cụ kiểm tra/đóng gói,
  không phải runtime; `qeaf-sim` vẫn là runtime host.
- **QEAF OS** — giao diện thiết bị, launcher và runtime ứng dụng (LinuxViolet).
- **`.vqg`** — định dạng gói cài đặt duy nhất: ZIP đã ký gồm manifest, module
  `.qen`, icon, HMAC và chữ ký publisher Ed25519 tùy chọn. Xem
  [docs/VQG_FORMAT.md](docs/VQG_FORMAT.md).

## Yêu cầu

- Windows x64 (IDE và `run_windows.bat` hướng tới Windows).
- Python 3.11+ và PySide6 trong `.venv` (được `run_windows.bat` tự tạo/sửa).
- **Build C/C++ native:** Zig 0.13.0 cài qua `qeaf toolchain install` (hoặc
  `ZIG` / `PATH`).
- **Build Rust native:** Rust với target `aarch64-unknown-none` và
  `x86_64-unknown-none`; `cargo`/`rustc` chỉ cần cho dự án Rust và workspace
  công cụ Rust.
- **Đóng gói MSI:** WiX Toolset 3.14 (hoặc bản giải nén đặt qua `WIX314_BIN`).

## Chạy nhanh

```bat
run_windows.bat
```

Script tự tạo/sửa `.venv`, cài dependency còn thiếu và mở IDE đã đóng gói
branding (`product\vqeafengine\build\app\main.py`). Có thể chạy trực tiếp IDE
từ mã nguồn:

```powershell
& ".venv\Scripts\python.exe" app\main.py
```

## Dự án QEAPP

Scaffold nằm ở `template_qeapp_native/` (C) và `template_qeapp_rust/` (Rust
`no_std`, dùng `sdk/rust/`). Cấu trúc tối thiểu:

```text
<project>/
  manifest.json
  src/main.c              # hoặc src/main.rs với dự án Rust
  native/arm64/app.qen    # module sau khi build
  assets/icon.png
  assets/icon.rgba        # 64x64 BGRA, 16384 byte
  packaging/package.json
  build/releases/<name>.vqg
  build/debug/<name>.vqg
```

Dự án mới mặc định **arm64 cho QEAF OS (violet)**. Trong IDE, chọn
**Tạo dự án → QEAPP native**, rồi dùng thanh build:

- **Build .vqg** — biên dịch và đóng gói bản release arm64 thành `<name>.vqg`
  để cài trên QEAF OS.
- **Run máy ảo QEAPP** — build bản `x86_64` từ cùng mã nguồn rồi mở Máy ảo
  VQEAF.
- **Validate .vqg** — kiểm tra manifest, module `.qen`, chữ ký và điều kiện cài
  trên violet (`validate --device violet`).

Cùng một dự án build được cho cả hai kiến trúc từ CLI:

```powershell
python sdk\cli\qeaf.py build <project> --config release
python sdk\cli\qeaf.py build <project> --target x86_64 --config release
python sdk\cli\qeaf.py validate <project>\build\releases\<name>.vqg --device violet
python sdk\cli\qeaf.py inspect <project>\build\releases\<name>.vqg
```

### Tạo và build từ đầu

```powershell
# 1. Kiểm tra toolchain (Zig 0.13.0 cho C, Rust bare-metal target cho Rust)
python sdk\cli\qeaf.py doctor
python sdk\cli\qeaf.py toolchain install
# Rust: rustup target add aarch64-unknown-none x86_64-unknown-none

# 2. Tạo dự án — mặc định native C, ABI v6, arm64, đầu ra .vqg
python sdk\cli\qeaf.py create MyApp --id org.example.myapp --package-name my-app
#    hoặc dự án Rust no_std:
python sdk\cli\qeaf.py create MyRustApp --rust --id org.example.myrust --package-name my-rust

# 3. Sửa src/main.c hoặc src/main.rs, sau đó build:
python sdk\cli\qeaf.py build MyApp --config release
#    Kết quả: MyApp\build\releases\my-app.vqg

# 4. Validate và inspect trước khi chép lên thiết bị:
python sdk\cli\qeaf.py validate MyApp\build\releases\my-app.vqg --device violet
python sdk\cli\qeaf.py inspect MyApp\build\releases\my-app.vqg
```

Tùy chọn hữu ích của `build` / `package`:

- `--config release|debug|all` (mặc định: `release`): bản debug có thêm
  `debug/source-map.json` và bản sao mã nguồn trong `build/debug/<name>.vqg`.
- `--target arm64|aarch64|x86_64`: build kiến trúc khác mà không sửa
  `manifest.json`; kiến trúc khác mặc định sẽ thêm hậu tố `-x86_64.vqg` /
  `-arm64.vqg`.
- `-o <path>` / `--output <path>`: ghi gói vào đúng đường dẫn (tự tạo thư mục
  cha, thay tệp nguyên tử). `--config` phải là một giá trị (`release` hoặc
  `debug`, không dùng `all`) và đầu ra native phải có đuôi `.vqg`. Ví dụ:
  `python sdk\cli\qeaf.py build MyApp -o D:\dist\my-app-1.0.0.vqg`.
- `--protect` / `--no-protect`: bật/tắt mã hóa code/data trong `.qen` (cũng có
  thể đặt qua `"protect": true` trong `packaging/package.json` hoặc
  `VQEAF_PROTECT=1`).

**Script `.qe` v1 cũ (`--script`):** chỉ còn cho công cụ cũ; script build ra
`.qeapp` kèm thông báo chuyển đổi. Để cài trên QEAF OS (`nova-package`, Nova
Files, `qeaf-install`), hãy tạo dự án native (mặc định) hoặc dùng `--rust`.

### Ký publisher và cài lên điện thoại

```powershell
# Tạo cặp khóa publisher Ed25519 (giữ publisher.key bí mật)
python sdk\cli\qeaf.py publisher init --name "TenBan" --out keys

# Build kèm khóa publisher rồi validate:
$env:VQEAF_PUBLISHER_KEY = "keys\publisher.key"
python sdk\cli\qeaf.py build MyApp --config release
python sdk\cli\qeaf.py validate MyApp\build\releases\my-app.vqg --device violet
# Tùy chọn: thêm khóa công khai vào kho tin cậy cục bộ rồi yêu cầu trust:
# python sdk\cli\qeaf.py trust add keys\publisher.pub
```

Chép tệp `.vqg` sang điện thoại rồi cài bằng **Nova Files** (chạm tệp `.vqg`)
hoặc `qeaf-install` trên QEAF OS. Nếu thiết bị yêu cầu publisher tin cậy, hãy
thêm khóa công khai của publisher vào danh sách tin cậy của máy trước. Để xem
nhanh trên PC, build bản `x86_64` rồi chạy
`python sdk\cli\qeaf.py simulate <tệp>-x86_64.vqg`.

Tab **Thiết kế UI** xem trước trực tiếp trong IDE và, khi Máy ảo VQEAF đang
chạy đúng dự án, tự build lại và nạp lại `.vqg` sau mỗi lần lưu thiết kế. Xem
[docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

IDE tìm SDK theo thứ tự: `VQEAF_SDK`, `sdk/cli/qeaf.py` trong cây dự án, rồi
`sdk/cli/qeaf.py` của chính kho mã này. SDK, header ABI và engine game là thành
phần hạng nhất của kho mã (`sdk/`, `framework/application_api/`), không phụ
thuộc checkout OS bên ngoài. Bản cài đặt dùng
`C:\Program Files\VQEAFEngine\sdk\cli\qeaf.py`.

### Hợp đồng gói `.vqg`

`.vqg` được `nova-package` trên QEAF OS chấp nhận là **ZIP đã ký** (không phải
container nhị phân VQFA) với các ràng buộc:

- `manifest.json` có `"format": "qeapp"`, `"format_version": 2`,
  `"runtime": "native"` và `abi_version` được SDK/installer chấp nhận;
- `entry` là đường dẫn tương đối tới module `.qen` (ví dụ
  `native/arm64/app.qen`) và `architecture` là mảng đúng một phần tử
  (`["arm64"]` cho điện thoại);
- `assets/icon.rgba` đúng **64×64 BGRA = 16.384 byte**;
- `SIGNATURE` là HMAC-SHA256 hợp lệ (khóa phát triển);
- cài trên máy thật qua Nova Files / `qeaf-install` cần thêm chữ ký publisher
  Ed25519 tin cậy (`PUBLISHER.SIG`).

Xem [docs/VQG_FORMAT.md](docs/VQG_FORMAT.md) để biết đầy đủ bố cục ZIP, trường
manifest, giới hạn dung lượng và quy tắc chữ ký.

## CLI SDK

`python sdk\cli\qeaf.py <command>` cung cấp:

| Lệnh | Mục đích |
|---|---|
| `create` | Tạo dự án QEAPP native C hoặc `--rust`. |
| `build`, `package` | Biên dịch và đóng gói `.vqg` (`--config`, `--target`, `-o`, `--protect`). |
| `validate`, `inspect`, `preview` | Kiểm tra chữ ký/quy tắc gói và module; xem manifest và header; preview không thực thi. |
| `simulate` | Chạy `.vqg` `x86_64` trên simulator host (`qeaf-sim`). |
| `vqg` | Chuyển `.qeapp` cũ đã ký thành `.vqg`. |
| `publisher`, `trust`, `sign` | Quản lý khóa publisher Ed25519, danh sách tin cậy và chữ ký. |
| `container` | Ghi tệp VQEAF Container Format v1.0 từ `.vqg`/`.qeapp` (tùy chọn). |
| `vqe` | Pack, list, verify, extract và resolve gói thư viện `.vqe`. |
| `net` | HTTP/HTTPS client và dịch vụ framework phía host. |
| `doctor`, `toolchain` | Kiểm tra toolchain; cài/trạng thái/đường dẫn Zig. |
| `version` | In phiên bản SDK. |

SDK cũng có thể gọi qua lệnh `qeaf` do MSI cài hoặc
`& ".venv\Scripts\python.exe" sdk\cli\qeaf.py ...`.

## Toolchain Zig

`zig.exe` là trình biên dịch C duy nhất trong pipeline native và **không nằm
trong kho mã** (~321 MB). Lần đầu, cài bản pin `0.13.0`:

```powershell
python sdk\cli\qeaf.py toolchain install   # tải, kiểm SHA-256, giải nén
python sdk\cli\qeaf.py toolchain status
python sdk\cli\qeaf.py toolchain path      # in đường dẫn cho script
```

Bản cài nằm ở `%LOCALAPPDATA%\VQEAFEngine\toolchain\zig-0.13.0`. Thứ tự tìm:
`ZIG` → `sdk/toolchain/zig` → cache người dùng → `QEAFDROPOS` → `zig` trên
`PATH`. `qeaf doctor` báo thiếu toolchain nhưng **không** tự tải.

## Công cụ Rust — `vqeaf`

Workspace `crates/` là bản port std sang Rust của công cụ desktop, tách biệt
với `sdk/rust/` (API `no_std` chạy trong `.qen`). Gồm sáu crate:
`qeaf-format` (`.qen` + manifest), `qeaf-zip`, `qeaf-sign`, `qeaf-pack`
(`.vqg`), `qeaf-vqea` (bundle đời cũ) và `qeaf-cli` (binary `vqeaf`).

```powershell
cargo test --locked
cargo run --locked -p qeaf-cli -- version
cargo run --locked -p qeaf-cli -- package  "D:\Projects\MyApp" --config release
cargo run --locked -p qeaf-cli -- inspect  "D:\Projects\MyApp\build\releases\my-app.vqg" --json
cargo run --locked -p qeaf-cli -- validate "D:\Projects\MyApp\build\releases\my-app.vqg"
```

`vqeaf package` đóng gói dự án đã có module `.qen` tại `entry` của
`manifest.json` thành `build/releases/<name>.vqg` (`--config debug` →
`build/debug/`); nó không biên dịch C/Rust và không thay `qeaf.py build` khi
bạn vừa sửa mã nguồn. Thêm `--unlimited` cho gói lớn hoặc nhiều entry. Golden
fixture sinh từ Python SDK nên Python vẫn là oracle cho đến khi có bằng chứng
byte-equal. `cargo test --offline` có thể lỗi nếu cache registry thiếu crate
đúng version trong `Cargo.lock`; dùng `--locked` hoặc `cargo fetch` trước. Xem
[crates/README.md](crates/README.md).

## Máy ảo VQEAF

**Run máy ảo QEAPP** build `.vqg` bản release rồi mở simulator `qeaf-sim`
trong khung **Redmi Note 7 Pro** (profile `violet`, canvas 720×1560). Cửa sổ
không viền, không bezel: framebuffer của simulator được nhúng vào khung thiết
bị và chạm/kéo trên đó được chuyển thành chuột trái cho ứng dụng đang chạy.
Thanh công cụ bên phải cho chạy/dừng, nạp `.vqg` khác, chụp màn hình, quay video
(10 FPS, cần ffmpeg) và toàn màn hình; ảnh/video lưu tại
`Pictures\Máy ảo VQEAF`. Trước khi framebuffer sẵn sàng, khung hiển thị shell
QEAF OS (boot → khoá → home/apps/control/settings) và chạy được các `.vqg`
mẫu đi kèm. Xem [docs/VM.md](docs/VM.md).

## Thiết kế giao diện

Mỗi dự án QEAPP có tab **Thiết kế UI** (`Ctrl+Shift+D`): kéo-thả thành phần,
đổi tỉ lệ màn hình theo preset (9:19.5, 9:16, 3:4, 16:9, 1:1, iPad 5:3…), co
giãn bố cục theo tỉ lệ mới và sinh `design/ui.json` + `src/ui_design.c/h`.
Bảng thành phần có nhóm **DI ĐỘNG** (Status Bar, Nav Bar, Search, Section, List
Row, Tab Bar, Home Bar) cùng nút **Mẫu di động** tạo nhanh màn hình Settings;
thiết kế được thu phóng đồng nhất, căn giữa trên canvas runtime 720×1560 nên
không bị méo khi tỉ lệ khác. IDE dùng dark theme thống nhất; màu app trong
canvas và runtime preview vẫn theo `design/ui.json` của nhà phát triển. Đây chỉ
là lớp giao diện, không thay đổi core/API/SDK QEAF. Xem
[docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

## Đồ họa và engine game

- **Engine 2D** — header-only `framework/application_api/qeaf_game.h`: số học
  Q16.16, va chạm rect/circle, tile map và di chuyển từng pixel, sprite atlas
  và lật hình, animation `dt_ms`, entity/scene, camera có kẹp biên, D-pad ảo và
  RNG tất định.

  ```c
  qeaf_g_begin(&game, api, 720, 1560);
  qeaf_g_set_viewport(&game, qeaf_g_rect(0, 140, 720, 1160));
  qeaf_g_tick(&game, 16);          /* 16 ms cho mỗi bước input */
  ```

  > **Ràng buộc runtime:** ABI v6 không có đồng hồ và không có callback mỗi
  > frame — chỉ có `on_input` — nên engine tiến theo `dt_ms` do app tự đếm.
  > **ABI v7** thêm `now_ms` và export `on_tick` (LinuxViolet gọi khoảng 60 Hz;
  > `qeaf-sim.exe` vẫn là v6). Game cần tự chuyển động trên simulator v6 vẫn
  > phải gửi sự kiện định kỳ; xem [docs/ABI_V7.md](docs/ABI_V7.md).

- **Engine 2.5D/3D** — `qeaf_game3d.h`: camera, depth buffer, mesh, billboard,
  helper isometric, hook SFX; xem [docs/GAME_3D.md](docs/GAME_3D.md) và
  [docs/GRAPHICS_LIBRARY.md](docs/GRAPHICS_LIBRARY.md).
- **VQG3D** — bản port Rust và C thuật toán lõi từ three.js, PlayCanvas,
  Babylon.js, LittleJS, q1k3 và WaveFunctionCollapse trong `crates/vqg3d` và
  `framework/application_api/qeaf_gfx.h`; xem [docs/VQG3D.md](docs/VQG3D.md).
- **Gamepad UI** — `qeaf_gamepad_ui.h`: joystick đa chạm và cụm nút A/B/X/Y có
  hiệu ứng glow/ripple; dùng trong port DOOM và các mẫu gamepad.
- **Helper đồ họa khác** — `qeaf_aa.h` (primitive RGB565 khử răng cưa),
  `qeaf_render.h` + render backend phần mềm/GPU, `qeaf_fps.h` (metrics thời
  gian frame) và `qeaf_sfx.h` (mô hình tổng hợp hiệu ứng âm thanh/hình ảnh). Xem
  [docs/AA_GRAPHICS.md](docs/AA_GRAPHICS.md), [docs/RENDER_BACKEND.md](docs/RENDER_BACKEND.md),
  [docs/FPS.md](docs/FPS.md) và [docs/SFX.md](docs/SFX.md).
- **Mẫu** — `examples/` gồm `game-qeapp-native`, `game3d-qeapp-native`,
  `fps-shooter-qeapp-native`, `flappy-bird-qeapp-native`, `gamepad-*`,
  `doom-qeapp-native`, `multitouch-qeapp-native`, `vqg-forge-game`,
  `vqg-city-drive`, các demo `design-materials`, ABI probe và nhiều showcase
  thư viện. Danh mục đầy đủ ở [docs/README.md](docs/README.md).

## Thư viện runtime (`.vqe`)

`.vqe` là định dạng gói thư viện chuẩn của họ QEAF (VQE format 1, do
VQGraphies định nghĩa) — tương đương `.aar`/`.jar` của Android. Một gói mang
manifest, header công khai, archive tĩnh dựng sẵn (tùy loại), mã nguồn, tài
nguyên và tài liệu. `dist/vqe/` được sinh bởi `vqe.py pack` (không sửa hoặc
commit trực tiếp các file đã sinh ở đó):

```powershell
python sdk\tools\vqe.py pack
python sdk\cli\qeaf.py vqe list    dist\vqe\vqeafengine-libraries-0.1.0.vqe
python sdk\cli\qeaf.py vqe verify  dist\vqe\vqeafengine-libraries-0.1.0.vqe
python sdk\cli\qeaf.py vqe resolve dist\vqe\vqeafengine-libraries-0.1.0.vqe build\libs --repo dist\vqe
```

Các nhóm thư viện:

- **VQGraphies 0.2.0** — `org.vqgraphies.{engine,vqg,qeaf,amber,vqeabi}`:
  engine `libvqe.a`, bộ UI toolkit, cầu nối QEAF, widget Amber và runtime
  VQEABI.
- **Thư viện framework** — `org.vqeafengine.*` (header C11 + nguồn Rust
  `no_std`), gồm `qeaf` ABI, `material`, `button-effects`, `box-shadow`,
  `popup-notify`, `radio`, `design-materials`, `responsive`, `floating-view`,
  `plyr`, `flubber`, `http`, `dynamic-components`, `game2d`, `game3d`,
  `render`, `gamepad-ui`, `media`, `audiofy`, `cellular`, `net`, `os-services`,
  `permissions`, `json`, `volume`, `fonts`, `visual-feedback`, `haptic`,
  `download-pill`, `moments`, `motion`, `date-picker`, `time-picker`, `menus`,
  `shore-ui`, `sfx`, `fps`, `anti-aliasing` và các gói khác đăng ký trong
  `sdk/tools/vqe.py`.
- **Component OS NovaLinux** — `org.novalinux.{home-indicator,clipboard,gesture,volume,alert,media-volume,ui,statusbar,keyboard,scrolling,flashlight}`
  với archive tĩnh arm64, source, header và bundle `org.novalinux.osui`.
- **Bundle** — `vqeafengine-libraries-0.1.0.vqe` chứa toàn bộ lớp framework và
  thư viện dưới dạng `payload/*.vqe`, kèm `examples/smoke.c`, `README.md` và
  `docs/VQE.md`.

Xem [docs/VQE.md](docs/VQE.md) cho chi tiết định dạng, lệnh và quy tắc kiểm
chứng; [docs/RUST_LIBRARIES.md](docs/RUST_LIBRARIES.md) hướng dẫn thêm/cập nhật
thư viện.

## Hộp VQEAF Container Format v1.0

Ngoài gói ZIP `.vqg`, SDK còn ghi được **hộp nhị phân v1.0** cho `.vqg`/`.vqe`:
header 64 B, manifest JSON/CBOR, payload và trailer 64 B chứa `archive_sha256`,
kèm chữ ký **Ed25519** trên digest đó, **delta patch** `copy-range/1` dựng từ
base đã xác thực và asset theo `profile`/`stream`.

```powershell
# Ghi hộp v1.0 từ package đã build (kèm chữ ký publisher)
python sdk\cli\qeaf.py container build\releases\demo.vqg --sign-key keys\dev.json -o demo-vq1.vqg
# Delta từ bản trước (4 KB thay vì gửi lại cả gói)
python sdk\cli\qeaf.py container build\releases\demo.vqg --delta-from old\demo.vqg --sign-key keys\dev.json -o demo-delta.vqg
python sdk\cli\qeaf.py inspect demo-vq1.vqg
```

- Rust: `crates/qeaf-format` (`Container::parse`, `signature()`, `delta()`,
  `apply_delta()`), `crates/qeaf-sign` (`sha256`, `hmac_sha256`, `ed25519`).
- Python: `sdk/qeapp/container.py` (writer/reader/validator và patch builder),
  `sdk/qeapp/publisher.py` (Ed25519 và key store).
- Hằng số bố cục dùng chung: `framework/application_api/qeaf_container.h`,
  mirror byte-identical ở LinuxViolet `tools/qeaf/include/`; test
  `cargo test -p qeaf-format --test header_parity` giữ hai bản khớp nhau.
- Writer vẫn **opt-in** (`--container v1`, `qeaf container`): mặc định đóng gói
  ZIP như cũ để máy chưa cập nhật loader vẫn cài được.

## Font và chữ hiển thị

IDE đóng gói 15 family font outline trong `fonts/font_catalog.json`:
Google Sans Flex, Roboto, Ubuntu, Kanit, Prompt, Bitcount Single, Montserrat,
TikTok Sans, Noto Sans Cuneiform, Be Vietnam Pro, Inter, Open Sans, Noto Sans,
Oswald và Playfair Display. Mặc định dự án là Ubuntu với fallback Roboto cho
tiếng Việt đầy đủ; `manifest.font` chọn family cho thiết kế/IDE preview và được
SDK validate.

> **Quy tắc font:** giao diện phải dùng **font outline/TrueType** (Roboto,
> Be Vietnam Pro, Inter, Ubuntu, Google Sans Flex, …). Không thiết kế bằng
> font pixel/bitmap/dot-matrix/8×8/8×16 (kể cả `bitcount-single` và face 8×8
> của runtime) trừ khi nhà phát triển yêu cầu rõ ràng. `manifest.font` chỉ là
> metadata thiết kế/SDK: cả `qeaf-sim` và LinuxViolet đều bỏ qua khi chạy, nên
> app muốn chữ thật phải tự mang/render outline font qua
> `org.vqeafengine.fonts` (`qeaf_fonts.h`) hoặc VQGraphies. Trên LinuxViolet,
> chữ UI cũng phải theo cài đặt font của OS; app QEAF nhận cỡ chữ OS qua
> `qeaf_font_scale_percent()` (ABI v8, 85–150%).

Xem [docs/FONTS.md](docs/FONTS.md), [docs/FONTS_LIBRARY.md](docs/FONTS_LIBRARY.md)
và [ai/prompts/font-no-pixel-prompt.md](ai/prompts/font-no-pixel-prompt.md).

## Bố cục kho mã

```text
sdk/cli/                     qeaf.py (create/build/validate/preview/simulate/sign, vqe, container)
sdk/compiler/                qecompile.py, qen.py, qenlink.py, qenrust.py, toolchain.py
sdk/qeapp/                   đọc/kiểm .vqg, HMAC, publisher/container
sdk/simulator/, sdk/rust/    nguồn simulator host Windows, SDK Rust no_std
sdk/tools/                   vqe.py (pack/list/verify/extract/resolve) và smoke
sdk/toolchain/               zig 0.13.0 (tải qua `qeaf toolchain install`; không commit)
crates/                      công cụ Rust: qeaf-format/zip/sign/pack/vqea/cli + vqg3d
framework/application_api/   header ABI và thư viện header-only (game/graphics/UI/net/OS services)
framework/render/            header render backend
libs/                        nguồn thư viện (VQGraphies, fonts, UI, vqg3d, webgl đang phát triển)
app/                         vỏ PySide6 gốc và font manager
product/vqeafengine/         overlay branding, script build/verify MSI, probe
template_qeapp_native/       scaffold QEAPP C native (ABI v6)
template_qeapp_rust/         scaffold QEAPP Rust no_std
examples/                    ví dụ native/QEAPP, ABI probe, game và showcase thư viện
simulator/                   frame simulator độc lập
fonts/                       font và giấy phép
docs/                        tài liệu kỹ thuật (xem docs/README.md)
dist-vqeafengine/            MSI, checksum và biên lai build đã phát hành
dist/vqe/                    gói .vqe sinh tự động và SHA256SUMS.txt
ai/, .agents/                hướng dẫn AI agent, prompt và skill
```

## Kiểm thử và đóng gói

```powershell
# Chạy toàn bộ bộ kiểm thử như lệnh `run_windows.bat test`
& ".\run_windows.bat" test

# Rust app API (no_std) và workspace công cụ Rust
cargo test --manifest-path sdk\rust\Cargo.toml
cargo test --locked

# Bộ kiểm hợp đồng SDK
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_sdk.py

# Bộ kiểm gói .vqe (gồm smoke bundle)
& ".venv\Scripts\python.exe" product\vqeafengine\test_vqe_packages.py

# Bộ kiểm responsive, multi-touch và engine game
& ".venv\Scripts\python.exe" product\vqeafengine\test_responsive.py
& ".venv\Scripts\python.exe" product\vqeafengine\test_multitouch.py
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_game.py

# Container Format v1.0
cargo test -p qeaf-format && cargo test -p qeaf-sign
python crates/qeaf-format/tests/test_container_writer.py

# Chuẩn bị overlay (branding, font, mục tiêu build)
& ".venv\Scripts\python.exe" product\vqeafengine\prepare_app.py

# Đóng gói MSI (cần WiX 3.14, QEAF SDK và Zig)
powershell -ExecutionPolicy Bypass -File product\vqeafengine\build_release.ps1
```

## Tài liệu

- [Nhật ký thay đổi](CHANGELOG.md) — lịch sử ABI/SDK và các bản phát hành gần đây.
- [Chỉ mục tài liệu](docs/README.md) — danh sách đầy đủ các hướng dẫn.
- [Máy ảo VQEAF](docs/VM.md).
- [Multi-touch API](docs/MULTITOUCH.md) — `qeaf_multitouch.h`: pan, pinch, xoay
  và tap đa ngón.
- [Responsive UI](docs/RESPONSIVE.md) — `qeaf_responsive.h` và `responsive.rs`.
- [Design Materials](docs/DESIGN_MATERIALS.md) — token, thành phần và responsive
  policy từ bộ ảnh tham khảo.
- [ABI v8: dịch vụ OS dùng chung](docs/ABI_V8.md) — clipboard, bàn phím hệ
  thống, cỡ chữ.
- [ABI v7: timer + storage](docs/ABI_V7.md).
- [ABI v13: HTTP/HTTPS, REST, gRPC](docs/ABI_V13.md) và
  [ABI v14: Bluetooth](docs/ABI_V14.md).
- [System overlay ABI v10](docs/OVERLAY.md).
- [Bàn phím hệ thống](docs/KEYBOARD.md) và [Dịch vụ OS](docs/OS_SERVICES.md).
- [Thiết kế giao diện QEAPP](docs/UI_DESIGNER.md).
- [Engine game 2D](docs/GAME_ENGINE.md), [engine 2.5D/3D](docs/GAME_3D.md),
  [thư viện đồ họa](docs/GRAPHICS_LIBRARY.md) và [VQG3D](docs/VQG3D.md).
- [Định dạng `.vqg`](docs/VQG_FORMAT.md), [định dạng `.vqe`](docs/VQE.md) và
  [thư viện Rust](docs/RUST_LIBRARIES.md).
- [Font](docs/FONTS.md) và [thư viện font](docs/FONTS_LIBRARY.md).
- [Công cụ Rust `crates/`](crates/README.md) và [SDK Python](sdk/cli/README.md).
- [Đối chiếu LinuxViolet](docs/OS_ALIGNMENT.md) và
  [ràng buộc build arm64](docs/ARM64.md).
- [Template QEAPP native](template_qeapp_native/README.md) và
  [template QEAPP Rust](template_qeapp_rust/README.md).

Kho mã không còn `engine/coremre`, `template_blank`, `third_party`, các gói
core VXP, công cụ `.vxp` hay tài liệu VXP. Chỉ các thành phần và tài liệu được
liên kết ở trên là đặc tả hiện hành của VQEAFEngine.
