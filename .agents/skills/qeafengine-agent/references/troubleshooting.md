# Troubleshooting — QEAF / VQEAFEngine

Chẩn đoán theo thứ tự: toolchain → build → validate → runtime → input → giao
diện. Không sửa code trước khi biết lỗi ở tầng nào.

Không có MRE, `.vxp`, VXPEmu trong bất kỳ bước nào dưới đây.

## 0. Thu thập bằng chứng trước khi sửa

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py doctor
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "...\app.qeapp"
.\.venv\Scripts\python.exe sdk\cli\qeaf.py preview  "...\app.qeapp"
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate "...\app.qeapp" --device violet --screenshot out.png
```

Bốn output này trả lời phần lớn câu hỏi. Không sửa gì trước khi có chúng.
Không có `qeaf-engine.exe` hay `qeaf-sdk.exe` trong repo này; nếu tài liệu cũ
nhắc tới chúng, bỏ qua.

## 1. Toolchain và build

| Triệu chứng | Kiểm tra / sửa |
|---|---|
| `SDK not found` | đặt `VQEAF_SDK` trỏ `sdk\cli\qeaf.py`, hoặc truyền `--sdk` |
| `Zig: missing` | `python sdk\cli\qeaf.py toolchain install` rồi `doctor` lại |
| `Rust: unavailable (...)` | cài `rustc`/`cargo`; đặt `RUSTC` nếu cần |
| `Rust target ...: missing` | `rustup target add x86_64-unknown-none aarch64-unknown-none` |
| Build C lỗi `qeaf_material.h` not found | SDK stage thiếu `framework/application_api`; kiểm `Test-Path` |
| Build Rust báo undefined symbol | app dùng libc/float helper hoặc symbol ngoài API table; `qenlink` từ chối |
| Thiếu source + thiếu `.qen` | build báo lỗi thay vì tạo module rỗng; không tạo stub thủ công |
| `cargo` lỗi resolution khi `--offline` | cache registry thiếu crate trong `Cargo.lock`; dùng `cargo test --locked` hoặc `cargo fetch` |

## 2. Manifest / gói

| Lỗi | Nguyên nhân |
|---|---|
| `MANIFEST_INVALID` | sai `format`, `format_version`, `runtime`, `abi_version`, `entry`, `architecture` hoặc `font` |
| `font must be one of: …` | `manifest.font` không thuộc catalog; sửa id hoặc bỏ trống |
| `SIGNATURE_INVALID` | gói bị sửa sau khi ký; ký lại bằng `qeaf.py sign` (không có publisher auth) |
| `entry file missing` / `entry is missing` | `entry` trong manifest không khớp tên file trong ZIP |
| `MODULE_INVALID` | QEN magic `QEAF-QEN1`, header 64 byte, payload hash FNV-1a, import/min_api/export |
| `duplicate ZIP paths` | gói có entry trùng tên |
| `unsafe package path` | entry tuyệt đối, `..` hoặc backslash |
| `symbolic links are not allowed` | ZIP chứa symlink |
| icon sai | `assets/icon.rgba` phải đúng 64×64 BGRA = 16384 byte |
| `PACKAGE_TOO_LARGE` | chỉ khi `VQEAF_QEAPP_MAX_BYTES` được đặt nhỏ hơn gói, hoặc vượt trần cứng 4 GiB |
| `TOO_MANY_ENTRIES` | chỉ khi `VQEAF_QEAPP_MAX_ENTRIES` được đặt nhỏ hơn số entry, hoặc vượt trần cứng 4 GiB |

Manifest v2 yêu cầu đúng **một** kiến trúc. Muốn đổi arch, dùng
`qeaf.py build --target arm64|x86_64`; manifest trên đĩa không bị sửa, manifest
trong gói được viết lại.

## 3. Runtime `qeaf-sim`

| Triệu chứng | Kiểm tra / sửa |
|---|---|
| `the host simulator cannot be built` | thiếu `build\qeapp-simulator\qeaf-sim.exe`; source simulator không còn trong repo, phải stage binary |
| `host simulator executes x86_64 modules only` | gói arm64; build `--target x86_64` để chạy host |
| `package not found` | đường dẫn `.qeapp` sai hoặc chưa build |
| Ảnh trắng | thiếu `ui.display`, `start` trả lỗi sớm, hoặc app không vẽ |
| Ảnh đen | app không gọi `fill_rounded_rect`/`draw_*` nào |
| Crash ngay sau `start` | callback sai ABI, relocation tuyệt đối, hoặc module không PIC |
| Crash khi chuyển màn hình | relocation `.rodata`; chạy `product\vqeafengine\patch_sdk_qenlink.py` cho SDK stage |
| `outstanding allocs` khác 0 | app cấp phát hoặc rò rỉ; `.qen` không có allocator, thường là lỗi logic |
| `call timeout` khác 0 | callback vượt ngân sách 3 ms; giảm vẽ/không lặp lớn |

Simulator in `lifecycle`, `log`, `draws`, `input delivered`, `framebuffer ...
hash`. Dùng các dòng này làm bằng chứng, không chỉ nhìn ảnh.

## 4. Input / toạ độ

| Triệu chứng | Kiểm tra |
|---|---|
| `input delivered: 0` | thiếu `input.receive`; hoặc `--touches` không được truyền |
| `input delivered` tăng nhưng hash không đổi | app không xử lý event, hit-test sai, hoặc template chỉ có một screen |
| Chạm không trúng | `qeaf-sim --touches` là **panel 1080×2340**; app là **canvas 720×1560**; nhân/chia 1.5 |
| Chạm đúng nhưng không chuyển trang | `on_input` không `redraw()`; thiếu `input.receive`; `vqeaf_design_screen_count() == 0` |
| So màu sai | đọc `--fb` (XRGB8888, byte B,G,R,X), không dùng `--screenshot` để assert màu |

## 5. Font

| Triệu chứng | Kiểm tra |
|---|---|
| Build/validate báo `font must be one of: …` | id không có trong `fonts/font_catalog.json` hoặc `KNOWN_FONTS` |
| Font không đổi trên `qeaf-sim` hoặc máy | cả hai runtime không đọc `manifest.font` và vẽ face 8×8 ASCII; app muốn TTF phải tự mang font và tự render |
| Font đúng nhưng chữ nhỏ hơn preview | truyền line height thay vì em size; runtime tự nhân `height/units_per_em` |
| Font đúng nhưng lệch trái 8 px | quên nhân lề thiết kế 8 px logic với tỉ lệ canvas |
| Thêm family mới không thấy | chưa thêm vào `font_catalog.json` **và** `KNOWN_FONTS`; OS không đọc `manifest.font` nên không có bước runtime |

Hai nơi phải khớp: `app/font_manager.py` và `sdk/cli/qeaf.py`.
LinuxViolet và `qeaf-sim` đều dùng face 8×8, nên không dùng hash host/thiết bị
để xác nhận đổi font. Font không nằm trong gói `.qeapp`; muốn TTF phải tự render.

**Quy tắc font mới (2026-12-20):** mặc định dùng font **outline/TrueType** cho
UI; **không dùng font pixel/bitmap/8×8/8×16 khi thiết kế**, trừ khi developer
yêu cầu rõ ràng (ghi phạm vi ngoại lệ). Dùng `org.vqeafengine.fonts`
(`qeaf_fonts.h`) hoặc VQGraphies; xem `ai/prompts/font-no-pixel-prompt.md` và
`references/font-rule.md`.

**Cỡ chữ theo OS LinuxViolet:** `qeaf_font_scale_percent(api)` (ABI v8) đọc
`/opt/state/font_scale`, kẹp 85–150, trả 100 trên v6/v7; đọc một lần lúc khởi
động và nhân mọi cỡ chữ (`qeaf_fonts_scaled_size`/`fonts::scaled_size`). Nếu
cỡ chữ không đổi: kiểm app có gọi hàm này không, app đã chạy lại sau khi đổi
Cài đặt chưa, và có hard-code hệ số zoom khác không. ABI v8/v9 **không** cung
cấp `font_family`/`font_weight`/`font_italic` cho `.qeapp` — đừng tìm cách đọc
`/opt/state/font_*`; đó là cài đặt native OS (`nv_text`/`nv_textw`).

## 6. Thiết kế → Run

| Triệu chứng | Nguyên nhân |
|---|---|
| Run hiện màn hình khác design | `main.c` vẽ mẫu cứng thay vì `vqeaf_design_draw()`; `src/ui_design.c` chưa sinh lại |
| `No screen in design/ui.json` | `design/ui.json` rỗng hoặc chưa sinh code |
| Designer đổi nhưng máy ảo không đổi | live sync không chạy; build fail; VM đang chạy gói cũ |
| Build fail `unused function 'ui_text'` | helper trong `ui_design.c` cần `static QEAF_UNUSED inline` |

Quy tắc: sau mỗi lần sửa design phải build lại và so ảnh panel với khung
designer. Test `product\vqeafengine\test_ui_design.py` khoá các tính chất này.

## 7. Game header

| Triệu chứng | Kiểm tra |
|---|---|
| `undefined symbol` khi link header | dùng `float`/`double`, `sin`, `sqrt`, `malloc` hoặc hàm ngoài ABI |
| Game không chạy khi người dùng không chạm | ABI v6 không có clock; app phải gửi event định kỳ hoặc tick theo input. ABI v7 có `on_tick` trên LinuxViolet, nhưng qeaf-sim vẫn là v6 |
| 3D báo module quá lớn / arena | `python sdk\tools\sim_arena_bound.py --show build\qeapp-simulator\qeaf-sim.exe`; giảm viewport |
| Ảnh 3D gần như trống | kiểm tra depth/projection; chạy `test_game3d.py` và test demo trên frame thật |
| Màu 3D sai | `--fb` là B,G,R,X; `--screenshot` không dùng để assert màu |

## 8. IDE / MSI

| Triệu chứng | Kiểm tra |
|---|---|
| `VQEAF SDK not found` khi đóng gói | đặt `VQEAF_OS_ROOT` trỏ stage có `sdk\cli\qeaf.py`, `framework\application_api\qeaf_api.h`, `build\qeapp-simulator\qeaf-sim.exe` |
| `light.exe` hết đĩa (`LGHT0001`) | link lại từ `.wixobj` đã stage bằng `tmp\link_vqeaf_msi.ps1` |
| msiexec exit 1622 | đường dẫn trong `ArgumentList` bị bọc nháy kép |
| Bản đóng băng thiếu font | `prepare_app.py` không copy `font_catalog.json`/fonts vào overlay |
| Bản đóng băng lỗi import | thiếu module trong `hiddenimports` của `VQEAFEngine.spec` |

Khi thất bại, báo rõ: lệnh đã chạy, mã lỗi, file/log liên quan, và bước tiếp
theo. Không che lỗi bằng cách hạ cấp im lặng.
