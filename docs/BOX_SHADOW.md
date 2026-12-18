# Box Shadow

Thư viện box-shadow của VQEAFEngine: port **96 preset CSS** từ
[getcssscan.com/css-box-shadow-examples](https://getcssscan.com/css-box-shadow-examples)
sang C header-only và Rust, đóng gói chuẩn `.vqe`
(`org.vqeafengine.box-shadow`, `kind: header`, phiên bản `0.1.0`).

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_box_shadow.h` | C11 header-only | QEAPP native C (ABI v6..v9) |
| `src/box_shadow.rs` | Rust `no_std` | QEAPP native Rust (ABI v7) |
| `docs/BOX_SHADOW.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Dữ liệu preset

Mỗi preset là một danh sách layer theo đúng ngữ nghĩa CSS:

```text
dx dy blur spread colour opacity [inset]
```

- `dx`, `dy`: lệch theo px CSS.
- `blur`: bán kính mờ.
- `spread`: nở/co (có thể âm).
- `colour`: RGB565; alpha CSS nằm riêng ở `opacity` (0..255).
- `inset`: bóng trong.

Bảng preset được **sinh tự động**, không sửa tay:

```text
libs/box-shadow/presets.json       dữ liệu gốc (trích từ trang getcssscan)
libs/box-shadow/generate.py        sinh bảng C + Rust từ presets.json
framework/application_api/qeaf_box_shadow.h   (block @generated presets)
libs/box-shadow/rust/box_shadow.rs             (block @generated presets)
```

Chạy lại sau khi đổi dữ liệu:

```sh
python libs/box-shadow/generate.py
```

## C: `qeaf_box_shadow.h`

Header-only, freestanding, chỉ dùng callback vẽ của bảng ABI nên chạy trên
ABI v6..v9.

```c
#include "qeaf_box_shadow.h"

static void draw_card(const qeaf_app_api_v6 *api, qeaf_rect_t card)
{
    const qeaf_sh_preset_t *shadow = qeaf_sh_preset(9);  /* 0..95 */
    uint16_t backdrop = QEAF_MD_BACKGROUND;
    uint16_t surface  = QEAF_MD_SURFACE;

    /* 1. bóng ngoài (vẽ trước, nền biết trước màu phía sau) */
    qeaf_sh_draw(api, card, 24, shadow, backdrop);
    /* 2. nền của element */
    (void)api->fill_rounded_rect(card.x, card.y, card.w, card.h, 24, surface);
    /* 3. bóng inset (vẽ sau nền) */
    qeaf_sh_draw_inset(api, card, 24, shadow, surface);
    /* 4. nội dung */
}
```

API:

| Hàm / kiểu | Công dụng |
| --- | --- |
| `qeaf_sh_count()` | số preset (96) |
| `qeaf_sh_preset(i)` | preset theo chỉ số, `NULL` nếu ngoài phạm vi |
| `qeaf_sh_draw(api, rect, radius, preset, backdrop)` | bóng ngoài dưới element |
| `qeaf_sh_draw_inset(api, rect, radius, preset, fill)` | bóng inset trên element |
| `qeaf_sh_bounds(rect, preset)` | rect mở rộng tối đa bóng có thể chạm |
| `qeaf_sh_blend(a, b, num, den)` | blend RGB565 số nguyên |
| `qeaf_sh_layer_t`, `qeaf_sh_preset_t` | dữ liệu layer/preset |

`QEAF_SH_BLUR_STEPS` (mặc định 6) là số hình chữ nhật lồng nhau để xấp xỉ một
lần mờ: định nghĩa trước khi include để tăng chất lượng hoặc giảm chi phí.
`QEAF_SH_MAX_LAYERS` = 9 (preset nhiều layer nhất).

## Rust: `src/box_shadow.rs`

Chép file vào `src/box_shadow.rs` của dự án QEAPP Rust (khai báo
`mod box_shadow;`):

```rust
use box_shadow::{draw, draw_inset, preset};

let shadow = preset(9).unwrap();
draw(&self.api, card, 24, shadow, backdrop);
// ... vẽ nền card ...
draw_inset(&self.api, card, 24, shadow, surface);
```

Ngoài ra: `PRESETS`, `PRESET_COUNT`, `MAX_LAYERS`, `BLUR_STEPS`,
`blend()`, `bounds()`.

## Xấp xỉ và giới hạn

- Canvas RGB565 **không có alpha**: bóng được vẽ bằng các hình chữ nhật bo tròn
  lồng nhau, màu đã blend sẵn với `backdrop`/`fill`. Vì vậy caller phải biết
  màu phía sau.
- Blur là xấp xỉ bậc hai bằng `QEAF_SH_BLUR_STEPS` lớp, không phải gaussian
  thật.
- Bóng inset được xấp xỉ bằng vành trong theo `dx`/`dy`; đủ để gợi chiều sâu
  nhưng không chính xác từng pixel như CSS.
- Spread âm làm rect co lại; layer có kích thước <= 0 bị bỏ qua.
- Preset rất lớn (blur 100 px) có thể tràn ra ngoài vùng element trên canvas
  720×1560; dùng `qeaf_sh_bounds()` nếu cần vùng vẽ/clear.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-box-shadow-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-box-shadow-0.1.0.vqe
python sdk/tools/vqe.py resolve dist/vqe/vqeafengine-box-shadow-0.1.0.vqe build/box-shadow --repo dist/vqe
```
