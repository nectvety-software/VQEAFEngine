# ShoreUI: model core cho QEAF

Thư viện `.vqe` `org.vqeafengine.shore-ui`:
`framework/application_api/qeaf_shore.h` + bản Rust `no_std`
`libs/shore-ui/rust/shore_ui.rs`.

Nguồn: [ShoreUI](https://github.com/terry65536/ShoreUI) (terry65536, **MIT**) —
bộ component LVGL 9.6 cho ESP32-S3: cảnh bờ biển, meter, light, picker, keypad,
ruler, time wheel, compare, feed, desk, palette…

## Đã port gì

QEN module không có LVGL, nên thư viện chỉ port phần **logic thuần**:

| Module | Nội dung |
| --- | --- |
| `tide` | Thuỷ triều hư cấu 2 chu kỳ/ngày cho 3 vịnh, mực nước 0..1000, dự báo đỉnh/đáy kế tiếp |
| `timeline` | 2..97 mẫu cách đều, chuẩn hoá 0..1000, cursor, seek, giá trị tại cursor |
| `feed` | Chuỗi cảm biến: chèn theo thứ tự, bỏ trùng, đếm khoảng thiếu, backfill |
| `light` | Độ sáng 0..100, nhiệt độ màu, bật/tắt, output warm/cool 0..1000 |
| `keypad` | Nhập số dạng text với min/max/step/số thập phân, validate và commit |
| `layout` | Chính sách responsive: split/stack, compact, clock-center cho màn tròn, touch target |
| `palette` | RGB565 quantize, luma, contrast và 4 theme (sand/deep/oled/amber) |

**Không port:** phần vẽ LVGL, font, simulator HTML, TraceKit, calibration,
ruler/picker/time-wheel widget rendering. App QEAF tự vẽ giao diện.

## Thuỷ triều

```c
int32_t level = qeaf_shore_tide_level(bay, minute);   /* 0..1000 */
qeaf_shore_tide_t tide = qeaf_shore_tide(bay, minute);
/* tide.level, tide.next_high, tide.next_minute */
```

Một ngày có hai lần triều lên/xuống; mỗi vịnh lệch pha 170/1024 vòng.
`qeaf_shore_sin()` là xấp xỉ parabol số nguyên, không dùng libm.

## Timeline

```c
qeaf_shore_timeline_t tl;
qeaf_shore_timeline_init(&tl, samples, count);  /* 2..97 mẫu */
qeaf_shore_timeline_seek(&tl, 500);             /* 0..1000 */
int32_t v = qeaf_shore_timeline_value(&tl);
```

## Feed cảm biến

```c
qeaf_shore_feed_t feed;
qeaf_shore_feed_init(&feed);
qeaf_shore_feed_push(&feed, seq, value, valid);
/* 1 = nhận, 0 = trùng, -1 = đầy */
```

Record đến trễ được chèn đúng thứ tự nên lấp được khoảng thiếu;
`feed.missing` được tính lại từ khoảng sequence đã lưu.

## Đèn

```c
qeaf_shore_light_t light = qeaf_shore_light_init();
qeaf_shore_light_brightness(&light, 80);
qeaf_shore_light_temperature(&light, 30);
int32_t warm = qeaf_shore_light_warm(&light);   /* 560 */
int32_t cool = qeaf_shore_light_cool(&light);   /* 240 */
```

## Keypad

Giá trị được scale theo `10^decimals`, cùng đơn vị với min/max/step:

```c
qeaf_shore_keypad_t kp;
qeaf_shore_keypad_init(&kp, -2000, 0, 5, 2, -1230);  /* -12.30 dB */
qeaf_shore_keypad_digit(&kp, 5);
qeaf_shore_keypad_backspace(&kp);
int32_t out;
if(qeaf_shore_keypad_commit(&kp, &out) == 1) { /* out hợp lệ */ }
```

## Layout

```c
qeaf_shore_layout_t l = qeaf_shore_layout(width, height, QEAF_SHORE_SHAPE_ROUND);
/* l.columns, l.pad, l.touch_target, l.flags */
```

- split khi `width >= 256` và tỷ lệ ≥ 1.9;
- compact khi cạnh ngắn ≤ 160;
- clock-center khi màn tròn;
- text khi cạnh ngắn ≥ 200, large touch ≥ 240;
- touch target = cạnh ngắn/6, kẹp 24..64.

## Palette

```c
qeaf_shore_theme_t theme = qeaf_shore_theme(1);  /* deep */
uint16_t c = qeaf_shore_rgb565(84, 225, 206);
int32_t contrast = qeaf_shore_contrast(theme.text, theme.bg);
```

## Rust reference

`shore_ui.rs` mirror toàn bộ 7 module (không dùng std/alloc/panic). Test
`product/vqeafengine/test_shore.py` biên dịch probe C và harness Rust, so
từng dòng trace (sin, tide, timeline, feed, light, keypad, layout, theme) và
compile header freestanding cho `x86_64-linux-gnu` + `aarch64-linux-musl`.

## Giới hạn

- Không phải widget LVGL; không vẽ, không quản lý object tree.
- Số nguyên; không float.
- Thuỷ triều là dữ liệu hư cấu cho demo, không dùng để ra khơi.
- `feed` giữ tối đa 96 record; sequence rất lớn vẫn có thể tràn span u32.

## Ví dụ

```c
#include "qeaf_shore.h"

static void draw_curve(const uint16_t *samples, int count)
{
    qeaf_shore_timeline_t tl;
    if(qeaf_shore_timeline_init(&tl, samples, count) != 0) return;
    qeaf_shore_timeline_seek(&tl, 500);
    int value = qeaf_shore_timeline_value(&tl);
    (void)value;  /* app vẽ điểm theo value/1000 */
}
```
