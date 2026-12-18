# Popup Notify

Thư viện thông báo dạng pop-up theo phong cách Material viết bằng Rust (`no_std`,
không allocator) cho QEAPP, kèm màn hình demo 720×1560. Cần **ABI v7** vì thẻ
thông báo trượt vào / đếm ngược / trượt ra bằng `on_tick` và `now_ms`.

Thư viện nằm trong gói `.vqe` `org.vqeafengine.popup-notify` (xem
[`docs/POPUP_NOTIFY.md`](../../docs/POPUP_NOTIFY.md) và
[`docs/RUST_LIBRARIES.md`](../../docs/RUST_LIBRARIES.md)).

## Cấu trúc

```text
src/
  popup_notify.rs      thư viện thông báo (chép từ libs/popup-notify/rust/)
  popup_font.rs        renderer Roboto nhúng (nối vào TextHook)
  popup_font_data.rs   glyph Roboto 16/24 px do tools/gen_font.py sinh
  main.rs              màn hình demo: 4 loại thông báo, sticky, đổi vị trí, show all
tools/
  gen_font.py          nướng Roboto Regular/Bold từ fonts/Roboto/ (Google Fonts, OFL)
  make_icon.py         sinh assets/icon.rgba (64×64 BGRA) + icon.png
tests/test_project.py  build release/debug + arm64, kiểm manifest và .qen
```

## Tính năng

| Tính năng | Mô tả |
| --- | --- |
| 4 loại `Kind` | Info / Success / Warning / Error, mỗi loại bộ màu tonal container/content/accent |
| Xếp chồng | Tối đa `MAX_NOTICES = 4` thẻ cùng lúc, `push` trả `None` khi đầy |
| Vòng đời | `Entering` (220 ms ease-out) → `Showing` (thanh đếm ngược) → `Leaving` (180 ms ease-in) |
| Sticky | `duration_ms = 0`: ở lại tới khi chạm để đóng |
| Vị trí | `Placement::Top` / `Placement::Bottom`, căn giữa theo `Config::width` |
| Chữ | Word-wrap tham lam tối đa 3 dòng; `\n` xuống đoạn; đo bằng `TextHook` hoặc runtime |
| Chạm | `tap()` nhắm thẻ trên cùng dưới điểm chạm (trả `id`), không xuyên qua trang |
| Màu | RGB565 không alpha → `blend(a,b,num,den)` số nguyên có dấu cho mọi lớp tint |

## Dùng thư viện

```rust
use popup_notify::{
    Config, Gfx, Kind, NoticeCenter, Placement, TextHook,
};

let mut center = NoticeCenter::new();
let cfg = Config::new(Placement::Top);

// Trong start / nút bấm: duration_ms = 0 là sticky
let _ = center.push(Kind::Success, "Saved", "notes.txt was written to storage.", 2800);

// Trong on_tick
center.tick(dt_ms);

// Trong on_input (chạm xuống)
let gfx = Gfx::with_text(&api, hook);       // hoặc Gfx::new(&api)
center.tap(&gfx, &cfg, event.x, event.y);   // Some(id) nếu vừa đóng một thẻ

// Trong draw, vẽ SAU nội dung trang
center.draw(&gfx, &cfg);
```

`TextHook` cho phép app tự vẽ chữ bằng font thật:

```rust
TextHook {
    draw: my_draw,        // unsafe fn(*mut c_void, i32, i32, &str, u32, bool, u16, u16) -> i32
    measure: Some(my_measure), // unsafe fn(*mut c_void, &str, u32, bool) -> i32
    ctx: my_context,      // ví dụ con trỏ tới ApiV7
}
```

App nào không cài hook sẽ fallback sang `draw_text_ex` của runtime (face 8×8);
đó chỉ là phương án tạm, không phải font UI.

## Font chữ

Demo **không dùng font dạng pixel**. `tools/gen_font.py` raster hoá glyph ASCII
32..126 từ `fonts/Roboto/static/Roboto-Regular.ttf` và `Roboto-Bold.ttf`
(Google Fonts, SIL OFL 1.1 — `tools/fonts/OFL.txt`) ở 16 và 24 px, lượng tử hoá
alpha 4-bit (2 pixel/byte, nibble thấp trước) thành `src/popup_font_data.rs`.
`src/popup_font.rs` ghép từng đoạn chữ vào một dải RGB565 tĩnh (LUT 16 mức blend
fg/bg) rồi gọi `blit_pixels` một lần cho cả đoạn. Đây là raster anti-alias của
TTF gốc, không phải bitmap font kiểu pixel.

Tạo lại dữ liệu font khi đổi cỡ/face:

```powershell
.venv\Scripts\python.exe examples\popup-notify-qeapp-rust\tools\gen_font.py
```

## Ghi chú thiết kế

- Canvas RGB565 không có alpha: mọi màu chữ/track/nền pill đều là `blend` số
  nguyên có dấu (tránh underflow `u32` khi màu đích tối hơn màu nguồn).
- Không có đường panic: mảng cố định truy cập bằng `get_unchecked` trong phạm vi
  đã kiểm; chuỗi `push` được cắt theo biên ký tự UTF-8 vào buffer inline
  (`TITLE_CAP = 64`, `BODY_CAP = 200`).
- Tách từ bằng byte ASCII (space/tab/CR/VT/FF) thay vì `split_whitespace()` để
  không kéo bảng Unicode của `core` (module không có libc để resolve).
- Icon vẽ bằng hình học (đĩa + đoạn thẳng) nên không cần asset; bóng thẻ dùng
  `draw_elevation` và có thể tắt bằng `Config::shadow = 0`.
- Toạ độ theo canvas 720×1560; simulator nhận đúng toạ độ canvas.

## Build và chạy

Từ thư mục dự án này (SDK nằm trong repo VQEAFEngine):

```powershell
$QEAF = "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe"
$SDK  = "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py"

& $QEAF $SDK build . --config release
# Host simulator chỉ chạy module x86_64 (manifest mặc định là arm64 cho thiết bị)
& $QEAF $SDK build . --config release --target x86_64
& $QEAF $SDK validate build\releases\popup-notify-x86_64.qeapp
& $QEAF $SDK simulate build\releases\popup-notify-x86_64.qeapp --device violet --screenshot preview.png
```

Giao diện tương tác trong qeaf-sim:

```powershell
D:\desktop-webapps\VQEAFEngine\build\qeapp-simulator\qeaf-sim.exe `
    build\releases\popup-notify-x86_64.qeapp --device violet --ui
```

Chạy test dự án (release, debug, arm64):

```powershell
& $QEAF -m unittest examples.popup-notify-qeapp-rust.tests.test_project -v
```
