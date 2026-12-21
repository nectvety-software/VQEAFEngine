# Shore Lab (QEAF ShoreUI demo)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560,
manifest **arm64**) dùng `vqeafengine-shore-ui-0.1.0.vqe`
(`framework/application_api/qeaf_shore.h` + Rust `shore_ui.rs`).

Ba trang:

- **Coast** — đường thuỷ triều 24 giờ (kéo để chọn phút), chuyển 3 vịnh,
  play/pause; timeline mẫu 7 điểm kéo để seek; feed cảm biến có gap/duplicate
  và nút thêm mẫu; thông tin layout responsive + palette.
- **Light** — bật/tắt, slider độ sáng và nhiệt độ màu, thanh output warm/cool.
- **Input** — keypad nhập số với range −20.00..0.00, step 0.05, 2 chữ số thập
  phân; DEL / Cancel / OK, thông báo chấp nhận hoặc từ chối.

Bốn theme Sand / Deep / Oled / Amber đổi toàn bộ palette qua
`qeaf_shore_theme()`.

Chữ dùng `qeaf_fonts.h` (Inter outline); nút dùng `qeaf_visual_feedback.h`.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\shore-ui-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\shore-ui-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "2"
$env:QEAF_TICK_MS = "16"
$env:QEAF_SNAPSHOT = "$env:TEMP\shore.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\shore-ui-qeapp-native\build\releases\shore-lab-x86_64.qeapp
```

Điều khiển: bottom nav `Coast / Light / Input`; chip theme ở header; kéo trực
tiếp trên đường triều, timeline và slider.

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\shore-ui-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, source dùng đúng API
`qeaf_shore_*`, snapshot headless cho đổi tab, scrub tide, seek timeline, thêm
feed, đổi brightness/temperature/power/theme, keypad gõ số, giá trị không hợp lệ
(`shore: reject`) và commit (`shore: commit -1230`).
