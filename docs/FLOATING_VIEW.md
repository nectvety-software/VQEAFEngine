# Floating View

Thư viện "floating view" của VQEAFEngine: port
[FloatingViewAIX](https://github.com/jarlisson2/FloatingViewAIX) (MIT,
extension Java cho MIT App Inventor 2) sang mô hình floating layer trên
canvas QEAF, đóng gói chuẩn `.vqe`
(`org.vqeafengine.floating-view`, `kind: header`, phiên bản `0.1.0`).

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_floating_view.h` | C11 header-only | QEAPP native C |
| `src/floating_view.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/FLOATING_VIEW.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Bản gốc và bản port

Bản gốc đưa một Android View vào cửa sổ overlay của WindowManager
(`SYSTEM_ALERT_WINDOW`). QEAF không có window manager hay overlay xuyên app:
mỗi app sở hữu canvas của mình. Bản port giữ nguyên **hành vi** của logic gốc:

| Bản gốc (Android) | Bản port (QEAF) |
| --- | --- |
| overlay window + quyền hệ thống | cờ `permission` do app cung cấp |
| `SetupView` / `ShowFloatingView` / `DismissViewFloating` / `RestoreFloatingView` | `setup` / `show` / `dismiss` / `restore` |
| kéo bằng `OnTouchListener` (ngưỡng 5 px, 1 ngón) | state machine `touch` |
| `PositionMoved`, `ClickView` | hàng đợi `Event` + `next_event` |
| `RequestFocusFloatingView` / `LoseFocusFloatingView` | `request_focus` / `lose_focus` |
| `OverlapView` gravity 0..8 + margins | `overlap` với `Gravity` |
| `GetPositionX/Y`, `SetPosition` | `position`, `set_position` |

Không map được: cửa sổ Android thật, intent mở cài đặt hệ thống, cờ REPL.

## Hành vi touch

Giống listener gốc:

- ngưỡng kéo **5 px**, đo từ vị trí trước đó tới điểm bắt đầu chạm;
- chỉ kéo khi **một ngón**; đa chạm không bao giờ kéo;
- mỗi lần kéo hợp lệ dịch vị trí đúng delta của lần di chuyển đó và phát
  `PositionMoved`;
- nhấc tay không kéo + `clickable` → phát `ClickView`.

```rust
let mut fv = FloatingView::new();
fv.setup(true, 100, 100);          // clickable, x, y
fv.set_permission(true);          // app tự quyết định (không có UI hệ thống)
fv.show();
fv.touch(Touch { phase: TouchPhase::Down, point: Point { x: 100, y: 100 }, pointers: 1 });
fv.touch(Touch { phase: TouchPhase::Move, point: Point { x: 110, y: 110 }, pointers: 1 });
let consumed = fv.touch(Touch { phase: TouchPhase::Up, point: Point { x: 110, y: 110 }, pointers: 1 });
while let Some(event) = fv.next_event() { /* PositionMoved, ClickView, PermissionResult */ }
```

C:

```c
#include "qeaf_floating_view.h"

qeaf_fv_t fv;
qeaf_fv_init(&fv);
qeaf_fv_setup(&fv, 1, 100, 100);
qeaf_fv_set_permission(&fv, 1);
qeaf_fv_show(&fv);
qeaf_fv_touch_t down = { QEAF_FV_TOUCH_DOWN, { 100, 100 }, 1 };
qeaf_fv_touch(&fv, down);

qeaf_fv_event_t event;
while(qeaf_fv_next_event(&fv, &event)) { /* event.kind, event.point */ }
```

## Overlap

`OverlapView` gốc đặt một component con vào trong component cha theo 9 gravity
và 4 margin (left, top, right, bottom). Bản port tính hình chữ nhật kết quả:

```text
gravity: 0 1 2 / 3 4 5 / 6 7 8  (trên → dưới, trái → phải)
margins list: [left, top, right, bottom], thiếu thì 0
```

Với gravity căn giữa, margin trái/phải (trên/dưới) dịch nửa hiệu của chúng;
đây là xấp xỉ số học của FrameLayout.

## Kiểm chứng

C probe (`-Wall -Wextra -Werror`) và Rust host test chạy cùng bộ ca: permission
gate, focus, set position + event, kéo đúng ngưỡng 5 px, đa chạm không kéo,
click không kéo, kéo không click, không clickable, 9 gravity + margins,
restore về vị trí gốc, bounds, close. Kết quả: C **ALL PASS**, Rust
**ALL PASS**.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-floating-view-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-floating-view-0.1.0.vqe
```
