# Radio styles

Thư viện style radio của VQEAFEngine: port **33 mẫu radio CSS** từ
[getcssscan.com/css-radios-examples](https://getcssscan.com/css-radios-examples)
sang C header-only và Rust, đóng gói chuẩn `.vqe`
(`org.vqeafengine.radio`, `kind: header`, phiên bản `0.1.0`).

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_radio.h` | C11 header-only | QEAPP native C |
| `src/radio.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/RADIO.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Dữ liệu style

Mỗi mẫu CSS được rút thành một descriptor nhỏ, vẽ được bằng hình chữ nhật bo
tròn:

| Trường | Ý nghĩa |
| --- | --- |
| `credits` | tác giả/trang gốc của mẫu |
| `size` | đường kính ngoài (px) |
| `border`, `border_colour` | viền |
| `fill` | nền trong khi chưa chọn |
| `checked_border`, `checked_fill` | màu khi chọn |
| `dot`, `dot_colour` | chấm trong khi chọn |
| `halo` | vòng focus/khi chọn (0 = không) |
| `label_colour` | màu nhãn |

Dữ liệu gốc: `libs/radio/radios.json` (trích từ `index.js` của trang, giữ
credit từng mẫu). Sinh lại bảng C + Rust:

```sh
python libs/radio/generate.py
```

Bảng được ghi vào block `@generated radios` trong `qeaf_radio.h` và
`radio.rs`.

## Xấp xỉ và giới hạn

- CSS gốc dùng transform, animation, SVG background và pseudo-element; bản
  port chỉ tái tạo trạng thái thường và trạng thái chọn bằng primitive của
  QEAF (chữ nhật bo tròn).
- Màu giữ nguyên từ CSS (rgb/hsl/hex/var), quy về RGB565; alpha không có
  trên canvas nên halo được blend với nền.
- Không có nhãn tiếng Việt đặc biệt: text do renderer của app vẽ.

## C: `qeaf_radio.h`

```c
#include "qeaf_radio.h"

/* renderer do app cài (QEAF canvas, VQGraphies, mock) */
static const qeaf_radio_renderer_t renderer = { user, my_rect, my_text, my_width };

const qeaf_radio_style_t *style = qeaf_radio_style(0);   /* 0..32 */
qeaf_radio_draw(&renderer, style, x, y, checked, "Option A", backdrop);
if(qeaf_radio_hit(style, x, y, touch_x, touch_y, label_width)) { /* chọn */ }
```

Renderer:

```c
typedef struct {
    void *user;
    void (*rect)(void *user, int32_t x, int32_t y, int32_t w, int32_t h,
                 int32_t radius, uint16_t colour);
    void (*text)(void *user, int32_t x, int32_t y, const char *text, uint32_t size,
                 int bold, uint16_t fg, uint16_t bg);
    int32_t (*text_width)(void *user, const char *text, uint32_t size);
} qeaf_radio_renderer_t;
```

## Rust: `src/radio.rs`

```rust
use radio::{draw, hit, style, Renderer};

let style = style(0).unwrap();
draw(&mut renderer, style, x, y, checked, "Option A", backdrop);
if hit(style, x, y, touch_x, touch_y, label_width) { /* chọn */ }
```

## Kiểm chứng

- C probe (`-Wall -Wextra -Werror`) và Rust host test chạy cùng bộ ca: mỗi
  style hợp lệ, vẽ được cả checked lẫn unchecked, đếm lời gọi vẽ khớp nhau
  giữa hai bản (147 rect / 66 text cho 33 style), blend đúng
  (`blend(0, 0xFFFF, 50, 100) = 0x7BEF`), chỉ số ngoài phạm vi trả NULL/None.
- Kết quả: C **ALL PASS**, Rust **ALL PASS**.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-radio-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-radio-0.1.0.vqe
```
