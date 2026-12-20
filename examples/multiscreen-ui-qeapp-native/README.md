# Multi-Screen UI (QEAF sample)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560,
manifest **arm64**) với ba màn hình trong một app:

| App | Nội dung |
| --- | --- |
| **Phone** | bàn phím quay số 3×4 (phím có hoạt ảnh co/bật khi nhấn), hiển thị số, nút gọi xanh, DEL, danh sách gần đây, thanh Calls/Contacts |
| **VPN** | dashboard 3 tab Home / Config / More: thẻ Outbound Mode, Proxy, Rules, Modules; profile có progress bar; lưới công cụ; danh sách cài đặt; bottom nav |
| **Calculator** | bàn phím tròn 4×5, engine số nguyên Q8 hai chữ số thập phân, nút `=` cam |

Dùng `qeaf_fonts.h` (Inter, fallback Roboto) cho chữ và
`qeaf_visual_feedback.h` cho overlay phản hồi chạm. Icon lấy từ **Material Icons**
(Google Fonts) và được bake sẵn vào module dưới dạng bitmap.

## Bố cục

- `src/main.c` — toàn bộ UI + input + state; `src/libc.c` cho memcpy/memset.
- `src/icons.c/.h` — 41 glyph **Material Icons** (Google Fonts, Apache-2.0) bake
  thành bitmap 32×32; `draw_icon()` scale và blit một lần qua `blit_pixels`.
- `manifest.json` — `org.vqeaf.multiscreen-ui`, ABI v8, quyền `ui.display` +
  `input.receive`.
- `build.py`, `compiler/qecompile.py` — build qua SDK chung.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\multiscreen-ui-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\multiscreen-ui-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "2"
$env:QEAF_TICK_MS = "16"
$env:QEAF_SNAPSHOT = "$env:TEMP\multiscreen.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\multiscreen-ui-qeapp-native\build\releases\multiscreen-ui-x86_64.qeapp
```

Chuyển app bằng 3 chip trên cùng (`Phone`, `VPN`, `Calculator`). Trong VPN,
bottom nav đổi Home/Config/More; chạm các dòng Outbound để đổi Global/Rule/Direct.
Calculator hỗ trợ số thập phân, `%`, `DEL`, `AC` và 4 phép tính.

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\multiscreen-ui-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, nguồn dùng fonts + visual
feedback, và snapshot headless: nhập số đổi dialer, gọi log đúng số, đổi tab
VPN và outbound đổi ảnh, calculator `7 + 5 = 12` (log `calc: result 12`).
