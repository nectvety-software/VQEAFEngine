# Button Effects

Thư viện hiệu ứng button Material 3 của VQEAFEngine, đóng gói chuẩn `.vqe`
(`org.vqeafengine.button-effects`, `kind: header`, phiên bản `0.1.0`).

Gói chứa hai bản cài đặt cùng một API:

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_button_effects.h` | C11 header-only | QEAPP native C (ABI v6..v9) |
| `src/effects.rs` | Rust `no_std` | QEAPP native Rust (ABI v7 cho `on_tick`) |
| `docs/BUTTON_EFFECTS.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf` (bảng gọi ABI + helper inline).

## Hiệu ứng

- **State layer** theo Material 3: hover 8 %, nhấn 12 %, toggle 12 %, chuyển
  mượt trong 120 ms.
- **Ripple giọt nước**: vòng lan rộng + đầu giọt co lại và tắt dần từ điểm chạm
  khi giữ tay.
- **Splash**: vòng nhanh + 3 giọt vệ tinh khi nhấc tay.
- **Elevation**: Filled có bóng; hover nâng 1 bậc, nhấn hạ 1 bậc.
- **Press inset**: button thu nhỏ 2 px khi nhấn.

## C: `qeaf_button_effects.h`

Header-only, freestanding: không libc, không allocator, không widget tree.
Chỉ dùng các callback vẽ của bảng ABI nên chạy trên ABI v6..v9. Hoạt ảnh do
người gọi cấp `dt_ms` (từ `on_tick` ở ABI v7+ hoặc từ vòng lặp input).

```c
#include "qeaf_button_effects.h"

static qeaf_bx_button_t button;

static void ui_init(void)
{
    qeaf_bx_button_init(&button, 64, 320, 592, 96);
}

/* touch: pressed != 0 là chạm xuống, 0 là nhấc tay */
static void ui_touch(const qeaf_app_api_v6 *api, int x, int y, int pressed)
{
    if(pressed) {
        if(qeaf_bx_button_hit(&button, x, y))
            qeaf_bx_button_down(&button, x, y);
    } else {
        (void)qeaf_bx_button_up(&button, x, y);
        qeaf_bx_button_hover(&button, x, y);
    }
    qeaf_bx_draw_button(api, &button, QEAF_BX_FILLED, "SAVE", 24,
                        QEAF_BX_BACKGROUND, NULL);
}

/* on_tick(handle, now_ms, dt_ms) hoặc vòng lặp input của ABI v6 */
static void ui_tick(const qeaf_app_api_v6 *api, uint32_t dt_ms)
{
    qeaf_bx_button_tick(&button, dt_ms);
    qeaf_bx_draw_button(api, &button, QEAF_BX_FILLED, "SAVE", 24,
                        QEAF_BX_BACKGROUND, NULL);
}
```

Các style: `QEAF_BX_FILLED`, `QEAF_BX_TONAL`, `QEAF_BX_OUTLINED`,
`QEAF_BX_TEXT`.

### Font chữ

Mặc định nhãn được vẽ bằng font 8×8 có sẵn của runtime
(`draw_text_ex`). Muốn font thật, truyền hook `qeaf_bx_text_t`:

- App C liên kết **VQGraphies** (cài đặt qua `libraries: ["vqgraphies"]`) sẽ có
  sẵn **Montserrat** nhúng từ Google Fonts; hook gọi API text của VQE/VQGraphies.
- Cùng một hook cho phép app tự vẽ font bitmap riêng.

`ctx` là con trỏ tuỳ ý của người gọi (ví dụ con trỏ tới state của app), được
truyền nguyên vẹn vào hook.

```c
static int my_text(void *ctx, int x, int y, const char *text,
                   uint32_t size_px, int bold, uint16_t fg, uint16_t bg)
{
    (void)ctx; (void)bold;
    /* ví dụ: gọi bộ vẽ VQGraphies với Montserrat, nền bg, chữ fg */
    return 0;
}
...
qeaf_bx_text_t text = { my_text, NULL };
qeaf_bx_draw_button(api, &button, QEAF_BX_FILLED, "SAVE", 24,
                    QEAF_BX_BACKGROUND, &text);
```

## Rust: `src/effects.rs`

Chép file vào `src/effects.rs` của dự án QEAPP Rust (cùng `main.rs` khai báo
`mod effects;`). API chính:

```rust
let mut fx = ButtonFx::new(Rect { x: 40, y: 40, w: 240, h: 80 });
fx.down(x, y);                 // chạm xuống: bắt đầu ripple
let clicked = fx.up(x, y);     // nhấc tay: splash, true nếu nhấc trong nút
fx.set_hover(x, y);            // hover mô phỏng theo vị trí cuối
fx.tick(dt_ms);               // từ on_tick
draw_button(&gfx, &fx, Style::Filled, "SAVE", 24, backdrop);
```

Ngoài ra: `Drop::new(kind, x, y)`, `Drop::with_age(ms)`,
`fx.push_drop(drop)` cho gallery tĩnh và `fx.settle()` để bỏ qua animation.

Ví dụ đầy đủ: `examples/button-effects-qeapp-rust/`.

## Ghi chú thiết kế

- Canvas là RGB565, không có alpha: mọi lớp "trong suốt" là blend số nguyên
  giữa màu nền và màu nội dung (`qeaf_bx_blend` / `blend`).
- Rust không dùng indexing có thể panic: mảng drop cố định `MAX_DROPS` truy cập
  bằng `get_unchecked` trong phạm vi bất biến, vì module native không có libc
  để resolve `panic_bounds_check`.
- Ring vẽ bằng đĩa ngoài trừ đĩa trong (overdraw màu nền) nên hàm vẽ ring cần
  biết màu nền.
- Hover trên màn hình cảm ứng không có thật; thư viện mô phỏng bằng vị trí chạm
  cuối cùng, đúng hành vi desktop preview.

## Đóng gói

Gói được dựng bởi `sdk/tools/vqe.py`:

```sh
python sdk/tools/vqe.py pack                # ghi dist/vqe/*.vqe
python sdk/tools/vqe.py list dist/vqe/vqeafengine-button-effects-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-button-effects-0.1.0.vqe
python sdk/tools/vqe.py resolve dist/vqe/vqeafengine-button-effects-0.1.0.vqe build/button-effects --repo dist/vqe
```
