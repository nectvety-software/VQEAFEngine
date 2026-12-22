# Select time: component chọn giờ/phút

Thư viện `.vqe` `org.vqeafengine.time-picker`:
`framework/application_api/qeaf_time_picker.h`, header-only C11 freestanding.

Component dialog Material “Select time” với **hai cách hiển thị cùng một model**:

| Chế độ | Mô tả |
| --- | --- |
| `QEAF_TP_DIAL` | Mặt đồng hồ 12 số, kim chỉ giờ/phút, bubble tô đậm số đang chọn, ô giờ/phút và pill AM/PM |
| `QEAF_TP_WHEEL` | Cột giờ/phút dạng bánh xe (trước / hiện tại / sau), kéo để snap, pill AM/PM, nút đổi bàn phím ↔ đồng hồ |

Chữ dùng **qeaf_fonts.h** (Inter outline), không dùng font pixel 8×8.

## Time maths

| Hàm | Việc |
| --- | --- |
| `qeaf_time_normalize(&hour, &minute)` | chuẩn hoá 0..23 / 0..59 (25:70 → 2:10) |
| `qeaf_time_hour12(hour)` | 0→12, 7→7, 12→12, 23→11 |
| `qeaf_time_is_pm(hour)` | `hour >= 12` |
| `qeaf_tp_unit(index, &x, &y)` | điểm trên vòng tròn đơn vị cho 0..59 phút (index 0 = 12 giờ), nội suy từ bảng 12 điểm |
| `qeaf_tp_hand_index(picker)` | vị trí kim: đúng số giờ khi chọn giờ, đúng phút khi chọn phút |
| `qeaf_tp_format(picker, out, cap)` | `7:00 AM` |

## Layout

`qeaf_tp_layout(picker)` suy ra từ rect dialog:

```
pad, header_y, field_y/field_h, hour_x/hour_w, colon_x,
minute_x/minute_w, ampm_x/ampm_w/ampm_h,
dial_cx/dial_cy/dial_r, number_r, footer_y,
wheel_y/wheel_h/wheel_row_h
```

Mọi toạ độ hit-test và vẽ dùng cùng layout này.

## Tương tác

`qeaf_tp_hit_test(picker, x, y)` trả `qeaf_tp_hit_t`:

| Region | Vùng |
| --- | --- |
| `QEAF_TP_HOUR_BOX` / `MINUTE_BOX` | chọn chế độ kim |
| `QEAF_TP_AM` / `PM` | đổi buổi (12-hour ↔ 24-hour) |
| `QEAF_TP_DIAL_NUMBER` | số trên mặt đồng hồ (kèm `value`) |
| `QEAF_TP_WHEEL_HOUR/MINUTE` | cột bánh xe (kèm `value` −1/0/+1) |
| `QEAF_TP_KEYBOARD` | đổi dial ↔ wheel |
| `QEAF_TP_CANCEL` / `OK` | nút cuối |

`qeaf_tp_touch(picker, x, y, pressed)` commit khi nhấn–nhả cùng vùng; với cột
bánh xe, `qeaf_tp_touch_move()` ghi offset kéo và `touch(..., 0)` snap theo số
hàng đã kéo.

## Theme

```c
qeaf_tp_theme_t soft = qeaf_tp_theme_soft();   /* nền sáng, accent tím */
qeaf_tp_theme_t light = qeaf_tp_theme_light(); /* nền trắng, accent xanh */
```

## Ví dụ

```c
#include "qeaf_time_picker.h"

static qeaf_time_picker_t g_time;

/* start() */
qeaf_tp_init(&g_time, 24, 280, 672, 960, 7, 0, qeaf_tp_theme_soft());

/* on_input() */
qeaf_tp_touch_move(&g_time, event->x, event->y);
int action = qeaf_tp_touch(&g_time, event->x, event->y, event->pressed);
if(action == QEAF_TP_OK) { /* g_time.hour / g_time.minute */ }
if(action == QEAF_TP_CANCEL) { /* đóng */ }

/* draw() */
qeaf_tp_draw(g_api, &g_time);
```

## Nhập bằng bàn phím hệ thống

Nút bút chì mở **system IME** (ABI v8):

```c
if(qeaf_tp_touch_api(api, &picker, event->x, event->y, event->pressed)
   == QEAF_TP_EDIT) { /* IME đã mở */ }

/* on_tick */
qeaf_tp_edit_poll(api, &picker);
```

- `qeaf_tp_edit_begin()` mở IME với text `HH:MM`, lưu vào `picker->edit_text`
  và bật `picker->editing`.
- `qeaf_tp_edit_poll()` trả `0` đang chờ, `1` đã nhập xong, `-1` bị huỷ. Text
  chấp nhận `HH:MM`, `H:MM`, `HHMM`, có thể kèm `AM`/`PM`.
- `qeaf_tp_edit_cancel()` đóng IME.
- Nếu IME không có (host headless), dialog vẫn vào chế độ nhập. App có thể đổ
  text bằng `qeaf_tp_edit_set_text()` rồi gọi `qeaf_tp_edit_key()` cho từng ký
  tự (`0-9`, `:`, space, `A/P/M`), `8` = backspace, `13` = enter, `27` = escape.
- Trong lúc nhập, vùng giờ/phút hiển thị text đang gõ + con trỏ `_`, bút chì
  đổi màu accent.

## Giới hạn

- Không có nhập bàn phím số thật: nút bàn phím chỉ đổi dial ↔ wheel.
- Dial chọn phút theo đúng 60 điểm; kéo kim chưa hỗ trợ liên tục ngoài chạm.
- Không có animation chuyển giữa dial/wheel; app có thể tự thêm.
- Không đọc framebuffer: nền dialog là màu theme, không trong suốt thật.
- Không múi giờ/đồng hồ hệ thống; app tự cấp giờ ban đầu.

## Kiểm thử

`product/vqeafengine/test_time_picker.py`: probe C kiểm chuẩn hoá giờ, 12-hour,
điểm vòng tròn, layout, hit-test từng vùng, chọn chế độ, chọn phút trên dial,
AM/PM, đổi keyboard sang wheel và kéo bánh xe; vẽ cả hai chế độ trên ABI giả.
Header compile freestanding cho `x86_64-linux-gnu` và `aarch64-linux-musl`
với `-Werror`.
