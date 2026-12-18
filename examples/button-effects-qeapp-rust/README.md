# Button Effects

Thư viện hiệu ứng button theo Material 3 viết bằng Rust (`no_std`, không allocator)
cho QEAPP, kèm màn hình demo 720×1560. Cần **ABI v7** vì hiệu ứng giọt nước chạy
bằng `on_tick`.

## Cấu trúc

```text
src/
  effects.rs   thư viện hiệu ứng (dùng lại được cho app khác)
  main.rs      màn hình demo: app bar, hero card, 4 style, toggle, gallery
```

## Hiệu ứng

| Hiệu ứng | Mô tả |
| --- | --- |
| Hover | State layer 8 % + nâng elevation 1 bậc |
| Pressed | State layer 12 %, thu nhỏ 2 px, hạ elevation |
| Ripple (giọt nước) | Vòng lan rộng + đầu giọt co lại và tắt dần từ điểm chạm |
| Splash | Vòng nhanh + 3 giọt vệ tinh khi nhấc tay |
| Toggle | Giữ state layer 12 % sau khi chọn |
| Elevation | Filled có bóng, hover nâng, nhấn hạ |

## Dùng thư viện

```rust
use effects::{
    draw_button, ButtonFx, Drop, DropKind, Gfx, Rect, Style, CANVAS_W, CANVAS_H,
};

let mut fx = ButtonFx::new(Rect { x: 40, y: 40, w: 240, h: 80 });

// Trong on_input:
fx.down(event.x, event.y);            // chạm xuống: bắt đầu ripple
let clicked = fx.up(event.x, event.y); // nhấc tay: splash, true nếu nhấc trong nút
fx.set_hover(event.x, event.y);       // hover mô phỏng theo vị trí cuối

// Trong on_tick:
fx.tick(dt_ms);

// Trong draw:
draw_button(&Gfx::new(&self.api), &fx, Style::Filled, "SAVE", 24, 0xFFFF);
```

`Drop::new(DropKind::Ripple, x, y)` có thể đẩy thủ công qua `fx.push_drop(drop)`
(ví dụ gallery tĩnh dùng `Drop::with_age(ms)`).

## Ghi chú thiết kế

- Canvas là RGB565, không có alpha: mọi lớp "trong suốt" là phép blend số nguyên
  giữa màu nền và màu nội dung.
- Không dùng indexing có thể panic: mảng drop cố định `MAX_DROPS` được truy cập
  bằng `get_unchecked` trong phạm vi bất biến, vì module native không có libc để
  resolve `panic_bounds_check`.
- Màn hình cảm ứng không có hover thật: hover được mô phỏng bằng vị trí chạm
  cuối cùng (kể cả sau khi nhấc tay), đúng hành vi desktop preview.
- Ring vẽ bằng đĩa ngoài trừ đĩa trong (overdraw màu nền) nên cần biết màu nền.

## Build và chạy

Từ thư mục dự án này (SDK nằm trong repo VQEAFEngine):

```powershell
$QEAF = "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe"
$SDK  = "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py"

& $QEAF $SDK build . --config release
# Host simulator chỉ chạy module x86_64 (manifest mặc định là arm64 cho thiết bị)
& $QEAF $SDK build . --config release --target x86_64
& $QEAF $SDK validate build\releases\button-effects-x86_64.qeapp
& $QEAF $SDK simulate build\releases\button-effects-x86_64.qeapp --device violet --screenshot preview.png
```

Giao diện tương tác trong qeaf-sim:

```powershell
D:\desktop-webapps\VQEAFEngine\build\qeapp-simulator\qeaf-sim.exe `
    build\releases\button-effects-x86_64.qeapp --device violet --ui
```

## Kiểm thử hoạt ảnh headless

`qeaf-run-host` (host runtime) có tick xác định, nên có thể chụp đúng khung hình
giữa hiệu ứng:

```powershell
$env:QEAF_HEADLESS     = "1"
$env:QEAF_TEST_TOUCHES = "360,368,1;360,368,0"   # toạ độ canvas: nhấn giữ rồi nhấc
$env:QEAF_TEST_TICKS   = "6"                     # 6 × 16 ms = 96 ms sau khi nhấc
$env:QEAF_TICK_MS      = "16"
$env:QEAF_SNAPSHOT     = "anim.ppm"
D:\desktop-webapps\VQEAFEngine\sdk\simulator\win32\build\qeaf-run-host.exe `
    build\releases\button-effects-x86_64.qeapp
```

Dùng `QEAF_TEST_TICKS=120` không kèm touch để xem ripple tự động của hero.

## Test

```powershell
D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe -m unittest -v tests\test_project.py
```
