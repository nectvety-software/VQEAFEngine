# Visual feedback: hiệu ứng chạm cho nút QEAF

Thư viện `.vqe` `org.vqeafengine.visual-feedback`:
`framework/application_api/qeaf_visual_feedback.h`, header-only C11 freestanding.

Khung hình QEAF là immediate-mode, không có callback animation và
`blit_pixels` chỉ ghi (không đọc lại được framebuffer). Vì vậy thư viện giữ
**state do app sở hữu**, tính giá trị animation bằng số nguyên từ `now_ms`, và
khi vẽ thì trộn màu dựa trên màu nền app báo là đang nằm dưới nút.

## Năm hiệu ứng

| Hiệu ứng | Cơ chế | Thời gian |
| --- | --- | --- |
| Scale down / Bounce | Thu nhỏ quanh tâm nút khi giữ, bật lại có overshoot khi nhả | 80 ms nhấn (256 → 238 ≈ 0.93), 220 ms nhả |
| Ripple / Ink Wave | Vòng tròn bán trong suốt lan từ điểm chạm, **clip theo rounded rect** của nút | 360 ms, alpha 72 → 0 |
| Highlight / Overlay Dim | Phủ trắng/đen mờ lên nền khi giữ | vào 60 ms tới alpha 38 (15%), ra 120 ms |
| State Morph | Nội suy màu nền base ↔ active, icon xoay 1/4 vòng và nảy khi toggle | 160 ms |
| Elevation / Shadow Shift | Khi nhấn giảm 1 mức bóng, nhả thì nâng lại | theo trạng thái |

Mọi chuyển động là hàm thuần của `now_ms`, không có bộ đếm ẩn, nên cùng input
cho cùng khung hình (test so hash được).

## Nhóm mở rộng

### Ánh sáng & bề mặt

| Hiệu ứng | Cơ chế | Hằng số |
| --- | --- | --- |
| Glow / Bloom theo tâm chạm | Đốm sáng radial dưới ngón tay, bám theo `qeaf_vf_move()` nhưng bị kẹp trong nút | `QEAF_VF_GLOW_MS` 180, alpha 48 |
| Shimmer / Sheen Sweep | Dải sáng chéo quét qua mặt nút khi toggle sang Active | `QEAF_VF_SHIMMER_MS` 300 |
| Rim Light | Viền 1 px sáng dần khi chạm (tối đa ~44% opacity) | `QEAF_VF_RIM_MS` 120, alpha 112 |

### Vi tương tác vật lý

| Hiệu ứng | Cơ chế | Hằng số |
| --- | --- | --- |
| Tilt / 3D Press | Rect nghiêng nhẹ về phía ngón tay theo `drag_x/y` | `QEAF_VF_TILT_MAX` 6 |
| Magnetic / Parallax Icon | Icon dịch 2–4 px theo hướng kéo, nền đứng yên | `QEAF_VF_MAGNETIC_MAX` 4 |
| Jelly / Squash & Stretch | Nhả tay: ngang giãn tới +10 Q8, dọc co lại giữ nguyên diện tích, tắt dần | `QEAF_VF_JELLY_MS` 260 |

### Smart states

| Hiệu ứng | Cơ chế | API |
| --- | --- | --- |
| Icon micro-animation | Wi-Fi sáng vạch dần; Bluetooth/rotate lắc; đèn pin halo; lock/mute lắc khi bị từ chối | `qeaf_vf_icon_begin`, `_wifi_bars`, `_shake_x`, `_halo_alpha` |
| Morph → Loading → Tick | Spinner 8 chấm xoay khi tác vụ chạy, xong biến thành dấu tích nảy | `qeaf_vf_task_begin`, `_task_complete`, `_spinner_turn`, `_check_scale_q8`, `qeaf_vf_draw_spinner`, `qeaf_vf_draw_check` |
| Progressive Ring | Vòng tiến trình chạy quanh nút khi giữ để mở menu phụ | `qeaf_vf_hold_progress`, `qeaf_vf_draw_progress_ring` |

## API

| Hàm | Việc |
| --- | --- |
| `qeaf_vf_style(...)` | Khung nút, màu base/active/ink/shadow, elevation, bo góc |
| `qeaf_vf_init(state)` | Reset state |
| `qeaf_vf_down(state, x, y, now)` | Bắt đầu giữ: ghi điểm chạm, bật ripple |
| `qeaf_vf_up(state, now)` | Nhả: chốt scale hiện tại để bật lại mượt |
| `qeaf_vf_toggle(state, now)` | Đổi active và bắt đầu morph |
| `qeaf_vf_scale_q8(state, now)` | Scale Q8 (256 = 1.0) |
| `qeaf_vf_highlight_alpha(state, now)` | 0..38 |
| `qeaf_vf_ripple_radius/alpha(state, now, max)` | Bán kính + độ mờ ripple |
| `qeaf_vf_morph`, `qeaf_vf_surface_color` | Tiến trình và màu nền |
| `qeaf_vf_icon_turn`, `qeaf_vf_icon_scale_q8` | Xoay/nảy icon |
| `qeaf_vf_elevation(state, style)` | Mức bóng hiện tại |
| `qeaf_vf_scaled_rect(...)`, `qeaf_vf_scaled_rect_xy(...)` | Rect đã thu nhỏ (đều / squash-stretch) |
| `qeaf_vf_paint(api, state, style, bg, now)` | Vẽ shadow + nền + glow + sheen + highlight + ripple + rim |
| `qeaf_vf_move(state, x, y)` | Cập nhật vị trí ngón tay khi giữ (tilt/glow/magnetic) |
| `qeaf_vf_tilt_x/y`, `qeaf_vf_icon_dx/dy` | Độ nghiêng và dịch icon |
| `qeaf_vf_glow_x/y/alpha`, `qeaf_vf_draw_glow` | Đốm sáng theo tâm chạm |
| `qeaf_vf_shimmer_progress/x`, `qeaf_vf_draw_shimmer` | Ánh quét |
| `qeaf_vf_rim_alpha`, `qeaf_vf_draw_rim` | Viền sáng |
| `qeaf_vf_jelly_x_q8/y_q8` | Squash & stretch khi nhả |
| `qeaf_vf_icon_begin/progress/wifi_bars/shake_x/halo_alpha` | Icon micro-animation |
| `qeaf_vf_task_begin/complete/spinner_turn/check_scale_q8` | Morph loading → tick |
| `qeaf_vf_draw_spinner`, `qeaf_vf_draw_check` | Vẽ spinner 8 chấm và dấu tích |
| `qeaf_vf_hold_progress`, `qeaf_vf_draw_progress_ring` | Vòng tiến trình nhấn giữ |
| `qeaf_vf_touch_begin/end/cancel/update` | Tích hợp một control: bắt đầu, kết thúc, huỷ, cập nhật giờ |
| `qeaf_vf_animating`, `qeaf_vf_touch_animating` | Còn animation để quyết định redraw |
| `qeaf_vf_touch_paint`, `qeaf_vf_touch_paint_static` | Overlay glow/sheen/highlight/ripple/rim (động, hoặc tĩnh cho ABI v6) |

Helper thuần: `qeaf_vf_mix565`, `qeaf_vf_isqrt`, `qeaf_vf_ease_out`.

## Ví dụ

```c
#include "qeaf_visual_feedback.h"

static qeaf_vf_state_t g_state;
static qeaf_vf_style_t g_style;

/* start() */
qeaf_vf_init(&g_state);
g_style = qeaf_vf_style(24, 120, 672, 96, 24,
                       0x18E3, 0x0A7E, 0xFFFF, 0x0000, 3);

/* on_input() */
if(event->pressed) qeaf_vf_down(&g_state, event->x, event->y, now);
else              qeaf_vf_up(&g_state, now);

/* on_tick(): vẽ lại khi đang animation */
qeaf_vf_paint(g_api, &g_state, &g_style, COL_BG, now);
```

Với nút toggle, gọi `qeaf_vf_toggle()` sau khi nhả và dùng
`qeaf_vf_surface_color()` cho nền, `qeaf_vf_icon_turn()` cho icon.

## Giới hạn

- Không đọc được pixel nền: ripple/highlight trộn với màu `base` app truyền vào,
  nên nút có gradient phải tự tính màu nền tại điểm chạm.
- Chưa có blur/alpha thật; RGB565 không có alpha.
- Ripple vẽ từng dòng 1 px qua `fill_rounded_rect`; nút rất cao nên giới hạn
  tần suất vẽ lại.
- Không có animation callback: app phải gọi lại `qeaf_vf_paint` trong `on_tick`
  khi state còn animation.

## Kiểm thử

`product/vqeafengine/test_visual_feedback.py`: probe C kiểm đường cong scale
(238 khi nhấn, overshoot 259 khi nhả, về 256), highlight, ripple, elevation,
morph, isqrt/mix/scaled rect; vẽ ripple vào framebuffer giả để chứng minh clip
bo góc (góc ngoài = 0, tâm = ink). Header cũng được compile freestanding cho
`x86_64-linux-gnu` và `aarch64-linux-musl` với `-Werror`.
