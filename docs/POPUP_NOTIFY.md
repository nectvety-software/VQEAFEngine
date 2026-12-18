# Popup Notify — thư viện thông báo dạng pop-up

Thư viện thông báo dạng pop-up (toast/snackbar card) của VQEAFEngine: viết
bằng Rust `no_std`, kèm header C11 header-only, đóng gói chuẩn `.vqe`
(`org.vqeafengine.popup-notify`, `kind: header`, phiên bản `0.1.0`).

Mỗi thông báo là một thẻ nổi (card) trượt vào từ mép trên/dưới màn hình, giữ
trong thời gian cấu hình (hoặc treo tới khi bị đóng nếu `duration_ms = 0`),
có thanh đếm ngược mảnh và trượt ra khi hết hạn / bị chạm / bị gọi
`dismiss`. Bốn loại được mã hoá màu: **info**, **success**, **warning**,
**error** — mỗi loại có nền tonal, màu chữ, huy hiệu tròn có biểu tượng và
thanh tiến trình riêng.

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_popup_notify.h` | C11 header-only | QEAPP native C (ABI v6..v9) |
| `src/popup_notify.rs` | Rust `no_std` | QEAPP native Rust (ABI v7) |
| `docs/POPUP_NOTIFY.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Tính năng

| Thành phần | Mô tả |
| --- | --- |
| `NoticeCenter` | Ngăn xếp cố định `MAX_NOTICES = 4` thẻ đang sống; không allocator, không global mutable |
| `Kind` | `Info`, `Success`, `Warning`, `Error`: nền tonal, màu chữ, accent, biểu tượng (`i`, dấu kiểm, `!`, `×`) |
| Vòng đời | `Entering` (220 ms, trượt vào + ease-out) → `Showing` (đếm ngược) → `Leaving` (180 ms, trượt ra + ease-in) → tự xoá |
| Vị trí | `Placement::Top` hoặc `Placement::Bottom`; nhiều thẻ xếp chồng theo thứ tự cũ → mới, cách nhau `gap` |
| Nội dung | Tiêu đề (1 dòng, đậm) + thân tự xuống dòng theo từ (tối đa `max_lines`, mặc định 3; từ quá dài bị cắt theo ký tự); chuỗi được chép vào bộ đệm cố định `TITLE_CAP = 64` / `BODY_CAP = 200` byte UTF-8, cắt đúng biên ký tự |
| Thanh đếm ngược | Vẽ trong `Showing` khi `duration_ms > 0`, tỉ lệ theo `remaining_ms()/duration_ms()` |
| Tương tác | `tap(x, y)` tìm thẻ trên cùng theo thứ tự mới → cũ, chạm vào thẻ nào thì bắt đầu đóng thẻ đó và trả về id |
| Bóng đổ | `draw_elevation` mức `shadow` (mặc định 3) trước khi vẽ thẻ; đặt 0 để tắt |
| Chữ | Hook `TextHook` / `qeaf_pn_text_t`: `draw` + `measure` (tuỳ chọn). Không truyền hook → fallback `draw_text_ex`/`measure_text` của runtime (face 8×8) |

Màu mặc định:

| Loại | Nền (container) | Chữ (content) | Accent (huy hiệu + thanh) |
| --- | --- | --- | --- |
| Info | `#DEEBFF` | `#0D3678` | `#0B57D0` |
| Success | `#C4EED0` | `#072711` | `#146C2E` |
| Warning | `#FFDCC2` | `#2E1500` | `#8F4C00` |
| Error | `#FFDAD6` | `#410E0B` | `#B3261E` |

## C: `qeaf_popup_notify.h`

Header-only, freestanding, chỉ gọi `fill_rounded_rect`, `draw_elevation`,
`measure_text`, `draw_text_ex` nên chạy trên ABI v6..v9. Animation do người
gọi điều khiển: truyền delta frame vào `qeaf_pn_tick()` từ `on_tick` (ABI
v7+) hay từ vòng lặp theo input.

```c
#include "qeaf_popup_notify.h"

static qeaf_pn_center_t g_toasts;

static void toast_init(void)
{
    qeaf_pn_center_init(&g_toasts);
}

/* on_tick(now_ms, dt_ms) */
static void toast_tick(uint32_t dt_ms)
{
    qeaf_pn_tick(&g_toasts, dt_ms);
}

/* touch down */
static void toast_touch(const qeaf_app_api_v6 *api, const qeaf_pn_text_t *text,
                        int32_t x, int32_t y)
{
    qeaf_pn_config_t cfg = qeaf_pn_config(QEAF_PN_BOTTOM);
    uint32_t id = qeaf_pn_tap(&g_toasts, api, &cfg, text, x, y);
    (void)id; /* id != 0: thẻ đang trượt ra */
}

static void toast_push(void)
{
    /* duration_ms = 0: treo tới khi bị đóng */
    (void)qeaf_pn_push(&g_toasts, QEAF_PN_SUCCESS, "Đã lưu",
                       "notes.txt written to storage",
                       QEAF_PN_DEFAULT_DURATION_MS);
}

/* draw, sau nội dung trang */
static void toast_draw(const qeaf_app_api_v6 *api, const qeaf_pn_text_t *text)
{
    qeaf_pn_config_t cfg = qeaf_pn_config(QEAF_PN_BOTTOM);
    qeaf_pn_draw(api, &g_toasts, &cfg, text);
}
```

API:

| Hàm / kiểu | Công dụng |
| --- | --- |
| `qeaf_pn_center_init(c)` | khởi tạo ngăn xếp rỗng, id bắt đầu từ 1 |
| `qeaf_pn_push(c, kind, title, body, duration_ms)` | thêm thẻ; trả về id (≥ 1) hoặc `0` nếu đầy (`MAX_NOTICES` thẻ đang sống) |
| `qeaf_pn_tick(c, dt_ms)` | tiến mọi thẻ, xoá thẻ đã trượt ra xong |
| `qeaf_pn_dismiss(c, id)` / `qeaf_pn_dismiss_oldest(c)` / `qeaf_pn_dismiss_all(c)` | bắt đầu trượt ra |
| `qeaf_pn_tap(c, api, cfg, text, x, y)` | chạm: đóng thẻ trên cùng bị chạm, trả về id hoặc `0` |
| `qeaf_pn_draw(api, c, cfg, text)` | vẽ toàn bộ ngăn xếp (gọi sau cùng để nổi lên trên) |
| `qeaf_pn_center_count(c)` | số thẻ đang sống (kể cả đang trượt ra) |
| `qeaf_pn_notice_progress(n)` | tiến độ 0..=255 của pha hiện tại |
| `qeaf_pn_config(placement)` | cấu hình mặc định (672 px, lề 32, gap 12, bo 24, chữ 24/16, dòng 30/22, 3 dòng, bóng 3) |
| `qeaf_pn_kind_container/content/accent(kind)` | màu của từng loại |
| `qeaf_pn_blend(a, b, num, den)` | blend RGB565 số nguyên |
| `qeaf_pn_text_t` | hook chữ `{ draw, measure, ctx }`; `NULL` = face 8×8 của runtime |

Ghi chú: `qeaf_pn_copy()` cắt chuỗi theo byte nhưng lùi về biên code point
UTF-8; `qeaf_pn_wrap()` đo bằng `measure` của hook nếu có, nên xuống dòng khớp
với font thật của app.

## Rust: `src/popup_notify.rs`

Chép file vào `src/popup_notify.rs` của dự án QEAPP Rust (khai báo
`mod popup_notify;`). Thư viện dùng `crate::qeapp_sdk::api::{ApiV7, Rect}`
nên dự án cần ABI v7 (animation chạy bằng `on_tick`).

```rust
use popup_notify::{Config, Gfx, Kind, NoticeCenter, Placement, TextHook};

let mut center = NoticeCenter::new();
let cfg = Config::new(Placement::Top);

// Gfx::new(&self.api) dùng chữ mặc định của runtime;
// Gfx::with_text(&self.api, hook) dùng font thật (hook tự cài đặt).
let api = /* ApiV7 của app */;
let gfx = Gfx::new(&api);

// Thêm thông báo: duration_ms = 0 -> treo tới khi bị đóng
center.push(Kind::Info, "Đồng bộ", "3 tệp đã được tải lên", 2800);

// on_tick(now_ms, dt_ms)
center.tick(dt_ms);

// on_input (touch down)
if let Some(id) = center.tap(&gfx, &cfg, event.x, event.y) {
    let _ = id;
}

// draw, sau nội dung trang
center.draw(&gfx, &cfg);
```

API chính:

| Mục | Công dụng |
| --- | --- |
| `NoticeCenter::new()` / `Default` | ngăn xếp rỗng; `Clone`, `Copy` |
| `push(kind, title, body, duration_ms) -> Option<u32>` | thêm thẻ, `None` khi đầy; id bắt đầu từ 1, tăng dần |
| `tick(dt_ms)` | tiến vòng đời mọi thẻ, xoá thẻ đã xong `Leaving` |
| `dismiss(id) -> bool`, `dismiss_oldest() -> bool`, `dismiss_all()` | bắt đầu trượt ra |
| `tap(&gfx, &cfg, x, y) -> Option<u32>` | chạm: đóng thẻ trên cùng bị chạm (thẻ đang `Leaving` giữ chạm cho riêng nó) |
| `draw(&gfx, &cfg)` | vẽ toàn bộ ngăn xếp |
| `len()`, `is_empty()`, `notices() -> &[Notice]`, `get(id)` | đọc trạng thái |
| `Notice`: `kind`, `id`, `title()`, `body()`, `phase() -> Phase`, `duration_ms()`, `remaining_ms()`, `progress() -> u8` | thông tin một thẻ |
| `Config::new(placement)` | mặc định như trên; mọi trường `pub` để chỉnh |
| `Kind::{Info,Success,Warning,Error}` + `container()/content()/accent()`, `KINDS` | màu & biểu tượng |
| `Gfx::new(api)` / `Gfx::with_text(api, hook)` | bọc vẽ: `rect`, `circle`, `line`, `text`, `text_width`, `api` |
| `TextHook { draw, measure, ctx }` | hook chữ; `measure: Option<fn>` — `None` thì đo bằng `measure_text` |
| `blend`, `channels`, `rgb`, `ease_out`, `ease_in`, hằng `*_MS`, `*_CAP` | tiện ích |

## Font chữ

Thư viện **không nhúng font** và không dùng face 8×8 làm UI font của nó.
Cách dùng font thật từ [Google Fonts](https://fonts.google.com/) (Roboto,
Inter, Montserrat… kèm license OFL):

1. **Rust**: cài `TextHook` với `draw` vẽ glyph (ví dụ bộ glyph Roboto nhúng
   nướng offline bằng Pillow/FreeType rồi blit qua `blit_pixels`, hoặc
   VQGraphies + Montserrat) và `measure` trả về advance width. Truyền
   `Gfx::with_text(&api, hook)`; mọi chữ của thẻ (tiêu đề, thân, xuống dòng)
   đi qua hook đó. Ví dụ mẫu `examples/popup-notify-qeapp-rust/` làm đúng
   cách này với Roboto Regular/Bold 16/24 (OFL 1.1).
2. **C**: điền `qeaf_pn_text_t` (`draw`, `measure`, `ctx`) và truyền vào
   `qeaf_pn_draw` / `qeaf_pn_tap`. Bỏ `NULL` chỉ là fallback tiện lợi khi
   chưa có font — khi đó chữ là face 8×8 của runtime.

Khi dùng font của app, chỉnh `Config::{title_size, body_size, title_line_h,
body_line_h}` cho khớp số đo thật (mặc định 24/16 px, dòng 30/22 px).

## Ghi chú thiết kế và giới hạn

- Canvas RGB565 **không có alpha**: mọi lớp mờ (viền nút đóng, track thanh
  đếm ngược, màu thân dịu hơn tiêu đề) là blend số nguyên giữa nền tonal và
  màu nội dung. Hoạt ảnh chỉ trượt + đổi vị trí, không fade alpha.
- Không có indexing có thể panic: mảng cố định truy cập bằng `get_unchecked`
  trong phạm vi bất biến; chuỗi cắt theo biên UTF-8; không `unwrap`, không
  float, không allocator.
- `push` khi đã có `MAX_NOTICES` thẻ đang sống trả về `None` (không tự đè thẻ
  cũ); app có thể gọi `dismiss_oldest()` rồi `push` lại.
- Thân văn bản được xuống dòng tham lam theo từ, tối đa `max_lines` dòng;
  phần dư bị bỏ (không có dấu ba chấm). Từ đơn dài hơn bề ngang bị cắt theo
  ký tự.
- `\n` trong thân là ngắt dòng tường minh; dòng trống bị bỏ qua.
- Icon vẽ bằng hình (đường tròn, đoạn thẳng bo tròn), không dùng font ký tự.
- Toạ độ là toạ độ canvas 720×1560; chạm ở mép ngoài thẻ không làm gì.
- Bóng dùng `draw_elevation` của runtime (ABI v6+); nếu runtime không có hàm
  này thì bỏ qua bóng, thẻ vẫn vẽ.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-popup-notify-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-popup-notify-0.1.0.vqe
python sdk/tools/vqe.py resolve dist/vqe/vqeafengine-popup-notify-0.1.0.vqe build/popup-notify --repo dist/vqe
```

Gói nằm trong bundle `vqeafengine-libraries-0.1.0.vqe` như mọi thư viện khác.
Quy ước chung khi tạo/cập nhật: xem [`RUST_LIBRARIES.md`](RUST_LIBRARIES.md).
