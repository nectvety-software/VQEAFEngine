# Workflows — QEAF / VQEAFEngine

Chuỗi công việc chuẩn, dùng đúng lệnh đã kiểm chứng trên workspace này. Không
có MRE, `.vxp`, VXPEmu hay `coremre` trong bất kỳ luồng nào.

## 0. Điều kiện đầu

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py doctor
cargo test --locked
```

`doctor` phải thấy Python, Zig, `rustc` và hai target Rust. `cargo test
--locked` xanh (70 test ngày 14/12/2026). Runtime host là
`build\qeapp-simulator\qeaf-sim.exe`; không có `rust/`, `qeaf-engine.exe` hay
`qeaf-sdk.exe`.

## 1. Tạo dự án QEAPP mới

```powershell
# C native
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create "C:\Users\doxuanhop\Documents\VQEAF Projects\MyApp" `
    --native --arch x86_64 --id org.example.myapp --package-name myapp

# Rust native (no_std, dùng sdk/rust)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create "C:\Users\doxuanhop\Documents\VQEAF Projects\MyRustApp" `
    --rust --arch x86_64 --id org.example.rustapp --package-name my-rust-app
```

Sau đó sửa tối thiểu ba chỗ:

1. `manifest.json` — `id`, `name`, `version`, `entry`, và `font` nếu muốn
   family khác `google-sans-flex`.
2. `packaging/package.json` — tên gói đầu ra.
3. `src/main.c` hoặc `src/main.rs` — nội dung app.

Chi tiết: `references/create-project.md`. Danh mục font:
`fonts/font_catalog.json` (xem `docs/FONTS.md`).

## 2. Build gói

```powershell
cd "C:\Users\doxuanhop\Documents\VQEAF Projects\MyApp"
& "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe" build.py --config release
```

Hoặc từ repo:

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "C:\...\MyApp" --config release
```

Output: `build\releases\myapp.qeapp`.

`--config` nhận `release|debug|all`. `--target arm64|aarch64|x86_64` đổi kiến
trúc **cho gói**, không sửa `manifest.json` trên đĩa. `qeaf.py build` là đường
biên dịch C/Rust; `cargo build` không tạo `.qen`.

Compiler resolve SDK theo thứ tự:

1. `--sdk PATH/TO/sdk/cli/qeaf.py`
2. biến môi trường `VQEAF_SDK`
3. dò `../sdk/cli/qeaf.py` ngược lên các thư mục cha

Nếu không tìm thấy, lỗi là `SDK not found` — đặt `VQEAF_SDK` rồi chạy lại.

## 3. Kiểm tra gói trước khi chạy

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "...\myapp.qeapp"
.\.venv\Scripts\python.exe sdk\cli\qeaf.py preview  "...\myapp.qeapp"
```

`validate` in `QEAPP package valid` (thêm `--device violet` để kiểm luật cài
thiết bị). `preview` in JSON đầy đủ, gồm `package_sha256` — dùng làm bằng chứng.
Không chạy gói chưa qua bước này.

## 4. Chạy headless và chụp framebuffer

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate "...\myapp.qeapp" `
    --device violet --screenshot out.png
```

Output gồm `lifecycle`, `log`, `draws`, `input delivered`, `framebuffer ...
hash`, `outstanding allocs`, `screenshot`. Ảnh là **panel** 1080×2340.

Muốn framebuffer **canvas** thô:

```powershell
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet --fb out.raw
```

`--fb` ghi XRGB8888 theo thứ tự byte B, G, R, X. Dùng nó khi cần assert màu;
`--screenshot` không đáng tin cho kênh màu.

## 5. Kiểm tra input

`qeaf.py simulate` không có cờ touch. Dùng `qeaf-sim` trực tiếp với **toạ độ
panel**:

```powershell
# trước
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet --fb before.raw

# chạm canvas (560,1300) -> panel (840,1950)
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet `
    --touches "840,1950,1;840,1950,0" --fb after.raw
```

Hai `framebuffer ... hash` phải khác nhau, `input delivered` tăng, và `log` phải
có đúng một dòng chuyển trạng thái. App nhận toạ độ **canvas 720×1560**;
`qeaf-sim --touches` nhận **panel 1080×2340** (×1.5).

## 6. Chạy trong máy ảo (có cửa sổ)

Máy ảo nằm trong IDE:

1. Chọn dự án trong IDE.
2. Nhấn **Run** — IDE build `.qeapp`, sau đó mở `VqeafVmWindow`.
3. Runner gọi `qeaf-sim [artifact, "--device", "violet", "--ui"]`.

Hoặc chạy tay:

```powershell
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet --ui
```

Profile `violet` (Redmi Note 7 Pro): panel 1080×2340, canvas 720×1560,
XRGB8888, scale 1.5.

Chi tiết khung, gesture, ảnh OS: `docs/VM.md`.

## 7. Đồng bộ thiết kế trực tiếp

Designer phát `designSaved` → `live_design_sync.on_design_saved` → debounce
250 ms → dừng VM → build lại `.qeapp` → chạy lại.

Harness:

```powershell
$env:VQEAFENGINE_LIVE_SYNC_HARNESS = "1"
python product\vqeafengine\verify.py
```

PASS khi in `LIVE_SYNC_OK embedded_preview=1 runtime_dialog=1 vm_reload=1 stopped_vm_guard=1`.

Chi tiết: `docs/UI_DESIGNER.md`.

## 8. Rust tooling (`crates/`)

```powershell
cargo test --locked
cargo run --locked -p qeaf-cli -- version
cargo run --locked -p qeaf-cli -- inspect  "...\myapp.qeapp" --json
cargo run --locked -p qeaf-cli -- validate "...\myapp.qeapp"
cargo run --locked -p qeaf-cli -- doctor
```

`vqeaf package` chỉ đóng gói project đã có `.qen`; nó không thay
`qeaf.py build`. Golden fixture sinh từ Python; sửa format/pack/vqea phải giữ
byte-equal với oracle Python.

## 9. Đóng gói MSI và cài

```powershell
cd D:\desktop-webapps\VQEAFEngine
powershell -ExecutionPolicy Bypass -File product\vqeafengine\build_release.ps1
```

Output: `dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi`.

Cài im lặng:

```powershell
Start-Process msiexec -Verb RunAs -PassThru -Wait `
  -ArgumentList '/i','D:\desktop-webapps\VQEAFEngine\dist-vqeafengine\VQEAFEngine-1.0.0-x64.msi','/qn'
```

Xác nhận:

```powershell
Test-Path "C:\Program Files\VQEAFEngine\VQEAFEngine.exe"
Test-Path "C:\Users\Public\Desktop\VQEAFEngine.lnk"
```

Smoke test bản đóng băng (không cần hiển thị):

```powershell
$env:QT_QPA_PLATFORM = "offscreen"
$env:VQEAFENGINE_SMOKE_EXIT = "1"
& "C:\Program Files\VQEAFEngine\VQEAFEngine.exe"
$LASTEXITCODE   # 0
```

## 10. Kiểm thử

```powershell
cd D:\desktop-webapps\VQEAFEngine

# Toàn bộ test Python (như run_windows.bat test)
& ".\run_windows.bat" test

# SDK / .vqea
.\.venv\Scripts\python.exe -m unittest -v product\vqeafengine\test_sdk.py
.\.venv\Scripts\python.exe -m unittest -v product\vqeafengine\test_vqea.py

# Game header
.\.venv\Scripts\python.exe -m unittest -v product\vqeafengine\test_game.py
.\.venv\Scripts\python.exe -m unittest -v product\vqeafengine\test_game3d.py

# Rust app API (no_std)
cargo test --manifest-path sdk\rust\Cargo.toml

# Rust tooling workspace
cargo test --locked
```

## 11. Trình tự khi sửa một tầng

| Tầng | Sửa ở | Kiểm chứng tối thiểu |
|---|---|---|
| App C | `src/main.c` của dự án | build + validate + simulate + ảnh |
| App Rust | `src/main.rs` + `sdk/rust` | build + validate + simulate + ảnh |
| Python SDK | `sdk/cli`, `sdk/compiler`, `sdk/qeapp` | `test_sdk.py` + validate/preview |
| Rust tooling | `crates/qeaf-*` | `cargo test --locked` + so gói với Python |
| ABI | `framework/application_api/qeaf_api.h`, `sdk/rust/src/api.rs` | assert `size_of` + test SDK |
| Game header | `framework/application_api/qeaf_game*.h` | `test_game*.py` + test demo |
| IDE | `product/vqeafengine/app_overlay` | smoke test + ảnh chụp |
| Installer | `product/vqeafengine/*.wxs` | build MSI + cài + shortcut |

Không sửa `app/` cho hành vi riêng của VQEAFEngine — đặt trong overlay.
