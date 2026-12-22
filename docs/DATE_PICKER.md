# Select date: component lịch chọn ngày

Thư viện `.vqe` `org.vqeafengine.date-picker`:
`framework/application_api/qeaf_date_picker.h`, header-only C11 freestanding.

Component theo phong cách dialog Material “Select date”:

- tiêu đề nhỏ, dòng ngày lớn `Mon, Aug 17` + icon bút chì;
- hàng tháng/năm có dropdown và `‹ ›`;
- header thứ `S M T W T F S`;
- lưới 6×7, ngày hôm nay có chấm nhỏ, ngày focused có viền tròn, ngày đã chọn
  là hình tròn tô đậm;
- nút **Cancel** / **OK**.

Chữ được vẽ bằng **qeaf_fonts.h** (Inter outline), không dùng font pixel 8×8.

## Hai theme

```c
qeaf_cal_theme_t soft = qeaf_cal_theme_soft();   /* nền tím xám, accent tím */
qeaf_cal_theme_t light = qeaf_cal_theme_light(); /* nền trắng, accent xanh */
```

Theme chỉ là bảng màu; bố cục giống nhau.

## Date maths

| Hàm | Việc |
| --- | --- |
| `qeaf_date_leap(year)` | năm nhuận (chia 4, trừ 100, cộng 400) |
| `qeaf_date_days_in_month(year, month)` | 28..31 |
| `qeaf_date_weekday(year, month, day)` | 0=Chủ nhật .. 6=Thứ bảy (Sakamoto) |
| `qeaf_date_valid(date)` | kiểm tra ngày hợp lệ |
| `qeaf_date_equal/compare` | so sánh |
| `qeaf_date_add_months(&date, delta)` | chuyển tháng, kẹp ngày (31/1 + 1 → 28/2) |
| `qeaf_date_format_short(out, cap, date)` | `Mon, Aug 17` |
| `qeaf_date_format_month(out, cap, date)` | `August 2026` |

## Layout

`qeaf_cal_layout(picker)` suy ra mọi kích thước từ rect dialog:

```
pad, header_y, title_y/title_size, divider_y,
month_y/month_size, weekday_y, grid_y, cell_w/cell_h,
footer_y, menu_y/menu_h/menu_cell_w/h
```

`qeaf_cal_cell(picker, index, &cx, &cy)` trả tâm ô lưới; `qeaf_cal_day_at()`
trả ngày (hoặc 0 cho ô trống đầu/cuối tháng).

## Tương tác

`qeaf_cal_hit_test(picker, x, y)` trả `qeaf_cal_hit_t`:

| Region | Vùng |
| --- | --- |
| `QEAF_DPICK_DAY` | ô ngày (kèm số ngày) |
| `QEAF_DPICK_PREV/NEXT` | chuyển tháng |
| `QEAF_DPICK_DROPDOWN` | mở/đóng menu tháng |
| `QEAF_DPICK_MONTH` | chọn tháng trong menu |
| `QEAF_DPICK_EDIT` | bút chì |
| `QEAF_DPICK_CANCEL/OK` | nút cuối |

`qeaf_cal_touch(picker, x, y, pressed)` chỉ commit khi nhấn và nhả trên **cùng**
vùng; trả action tương ứng (`DAY`, `PREV`, `NEXT`, `DROPDOWN`, `MONTH`, `EDIT`,
`CANCEL`, `OK`, `NONE`). Chọn ngày cập nhật `picker->selected`; chuyển tháng cập
nhật `picker->shown`.

## Ví dụ

```c
#include "qeaf_date_picker.h"

static qeaf_date_picker_t g_picker;

/* start() */
qeaf_cal_init(&g_picker, 24, 280, 672, 960,
             qeaf_date_make(2026, 8, 17),
             qeaf_date_make(2026, 12, 20),
             qeaf_cal_theme_light());
g_picker.focused = qeaf_date_make(2026, 8, 5);

/* on_input() */
int action = qeaf_cal_touch(&g_picker, event->x, event->y, event->pressed);
if(action == QEAF_DPICK_OK) { /* dùng g_picker.selected */ }
if(action == QEAF_DPICK_CANCEL) { /* đóng dialog */ }

/* draw() */
qeaf_cal_draw(g_api, &g_picker);
```

## Nhập bằng bàn phím hệ thống

Nút bút chì mở **system IME** (ABI v8):

```c
if(qeaf_cal_touch_api(api, &picker, event->x, event->y, event->pressed)
   == QEAF_DPICK_EDIT) { /* IME đã mở */ }

/* on_tick */
qeaf_cal_edit_poll(api, &picker);
```

- `qeaf_cal_edit_begin()` mở IME với text `YYYY-MM-DD`, lưu vào
  `picker->edit_text` và bật `picker->editing`.
- `qeaf_cal_edit_poll()` trả `0` đang chờ, `1` đã nhập xong, `-1` bị huỷ. Text
  chấp nhận `YYYY-MM-DD`, `YYYY/MM/DD`, `DD-MM-YYYY`, `YYYYMMDD` (và prefix
  ISO datetime); ngày hợp lệ cập nhật `selected`, `shown`, `focused`.
- `qeaf_cal_edit_cancel()` đóng IME.
- Nếu IME không có (host headless), dialog vẫn vào chế độ nhập. App có thể đổ
  text bằng `qeaf_cal_edit_set_text()` rồi gọi `qeaf_cal_edit_key()` cho từng
  ký tự (`0-9`, `-`, `/`, `.`), `8` = backspace, `13` = enter, `27` = escape.
- Trong lúc nhập, tiêu đề hiển thị text đang gõ + con trỏ `_`, bút chì đổi màu
  accent.

## Giới hạn

- Component tự vẽ dialog; app quyết định vị trí/kích thước và vòng đời.
- Không có text input để gõ ngày; bút chì chỉ trả action `EDIT`.
- Không có animation chuyển tháng; app có thể tự thêm.
- Không đọc được framebuffer nên nền dialog là màu theme, không trong suốt thật.
- Ngày hợp lệ theo lịch Gregory; không có timezone/giờ.

## Kiểm thử

`product/vqeafengine/test_date_picker.py`: probe C kiểm năm nhuận, số ngày
tháng 2, weekday các mốc đã biết, cộng tháng kẹp ngày, format chuỗi, offset lưới
tháng 8/2025, layout, hit-test từng vùng, chuỗi nhấn/nhả (ngày, prev, dropdown,
chọn tháng, Cancel, OK) và vẽ trên ABI giả (đếm lệnh fill/blit). Header compile
freestanding cho `x86_64-linux-gnu` và `aarch64-linux-musl` với `-Werror`.
