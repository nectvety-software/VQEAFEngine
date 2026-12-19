# Moments Lab (QEAF animation demo)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560,
manifest **arm64**) dùng hai thư viện:

- `vqeafengine-moments` (`qeaf_moments.h`) — engine animation: easing, spring,
  tween timeline và catalog **36 UI Moments**;
- `vqeafengine-responsive` (`qeaf_responsive.h`) — một `LayoutMetrics` cho
  DPI/xoay/safe area/input, breakpoint và lưới thích ứng.

Chữ UI dùng `qeaf_fonts.h` (Inter, fallback Roboto).

## Màn hình

- **Stage**: vòng 12 điểm chạy theo phase, glyph riêng cho từng preset (tim,
  play/pause, checkbox, ring, arrow, slider, sun/moon, cube, cart, bell, lock,
  grid, constellation, pin, …), thanh phase và glow.
- **Lưới preset**: 6×3 mỗi trang, chuyển trang bằng nút Prev/Next; chạm chip để
  chọn, chạm stage để replay.
- **Info panel**: preset, kind, easing, duration, phase/eased, loop/ping-pong,
  elapsed, spring demo, stagger và metrics responsive.

## Responsive

Mọi kích thước lưới tính từ `qeaf_resp_metrics_t` (không hardcode px):

- output 720×1560, panel 68×147 mm → **428×928 dp, 269 dpi, scale 430**;
- portrait, **compact/tall**, input touch;
- số cột = `qeaf_resp_columns(..., 56 dp, 8 dp)` → **6 cột**;
- chip = `100×80 px`, margin 16 dp (26 px), gap 8 dp (13 px);
- page và preset đang chọn được giữ qua `qeaf_resp_state_t` khi
  `qeaf_resp_reflow()` chạy lại (xoay/đổi input/đổi DPI);
- touch target lấy từ `qeaf_resp_touch_target_dp(input)`.

Metrics được log khi `start()`:
`moments-lab: metrics 428x928 dp dpi=269 scale=430 cols=6 chip=100x80 margin=26 gap=13`

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\moments-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\moments-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "30"
$env:QEAF_TICK_MS = "16"
$env:QEAF_SNAPSHOT = "$env:TEMP\moments.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\moments-qeapp-native\build\releases\moments-lab-x86_64.qeapp
```

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\moments-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, nguồn dùng đúng API moments +
responsive, và snapshot headless: loop animation theo tick, chọn preset, paging,
replay reset phase. Test đọc dòng metrics từ log để tính toạ độ chạm thay vì
hardcode.
