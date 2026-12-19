# UI Moments: animation engine cho micro-interaction

Thư viện `.vqe` `org.vqeafengine.moments`:
`framework/application_api/qeaf_moments.h` + bản Rust `no_std`
`libs/moments/rust/moments.rs`. Ý tưởng lấy từ bộ **UI Moments** (Episode 11,
github.com/guanno-ai/ui-moments): 36 tương tác nhỏ trong lưới 6×6.

## Thư viện làm gì (và không làm gì)

Đây là **phần toán animation + catalog preset**, không phải 36 hàm vẽ:
- app tự vẽ hình (vòng, dấu tích, trái tim, switch, …) bằng primitive của mình;
- thư viện cho easing số nguyên, spring fixed-point, timeline lặp/ping-pong,
  stagger và một giá trị phase 0..256 cho mỗi preset.

Nhờ vậy cùng một engine dùng được cho C, Rust, hay renderer trong `qeaf-sim`.

## Easing

8 đường cong, tất cả trả 0..256 (`QEAF_MOMENT_ONE = 256`):

| Id | Tên | Ghi chú |
| --- | --- | --- |
| 0 | `linear` | |
| 1 | `out-quad` | giảm tốc |
| 2 | `in-out-quad` | |
| 3 | `out-cubic` | mượt hơn quad |
| 4 | `in-out-cubic` | |
| 5 | `out-back` | overshoot nhẹ, hợp bật nút |
| 6 | `out-sine` | |
| 7 | `in-out-sine` | dùng cho chuyển động lắc/lò xo nhẹ |

Không có `libm`: sine xấp xỉ bằng parabola `4u(1-u)`, đủ mượt cho animation 60 fps.

## Spring

```c
qeaf_moment_spring_t spring;
qeaf_moment_spring_init(&spring, 0, 120, 20);   /* value, stiffness, damping */
qeaf_moment_spring_target(&spring, 256);
int32_t value = qeaf_moment_spring_step(&spring, 16);
```

Tích phân semi-implicit Euler số nguyên, `dt` kẹp ≤ 50 ms để một frame dài
không làm nổ giá trị. Dùng cho cảm giác “đã tay” thay vì easing tuyến tính.

## Timeline

```c
qeaf_moment_tween_t tween;
qeaf_moment_tween_init(&tween, 400, 100, QEAF_EASE_OUT_BACK, 0, 1);
uint32_t value = qeaf_moment_tween_step(&tween, 16);
```

- `duration_ms`, `delay_ms`, `easing`;
- `loop`: lặp vô hạn;
- `ping_pong`: đi tới rồi quay lại;
- `qeaf_moment_stagger(i, step_ms)`: delay cho danh sách nhiều phần tử.

## 36 preset

Mỗi preset có `name`, `duration_ms`, `easing`, `loop`, `ping_pong`, `kind`
(`toggle`, `momentary`, `loop`):

```text
Orbit Pair     Switch        Like          Play/Pause    Checkbox      Dash Ring
Send           Segmented     Bookmark      Search        Submit        Menu
Copy           Slider        Dark Mode     Wire Cube     Add to Cart   Follow
Pendulum       Download      Twist Lines   Favorite      Dot Ring      Mute
Stepper        Page Dots     Star Trace    Notify        Refresh       Lock
Dot Grid       Add           Constellation Pin           Thumbs Up     Square Trace
```

```c
uint32_t p = qeaf_moment_phase(QEAF_MOMENT_ORBIT_PAIR_INDEX, elapsed_ms);
uint32_t v = qeaf_moment_phase_value(index, elapsed_ms);   /* đã easing */
const char *name = qeaf_moment_name(index);
const qeaf_moment_preset_t *preset = qeaf_moment_preset(index);
```

- Preset `loop`: phase quay vòng (ping-pong thì phản chiếu).
- Preset `toggle`/`momentary`: phase kẹp ở 256 khi hết thời lượng.
- Preset thứ tự đúng như lưới 6×6 trong video (index 0..35).

## Ví dụ vẽ

```c
#include "qeaf_moments.h"

uint32_t phase = qeaf_moment_phase(4 /* Checkbox */, elapsed_ms);
uint32_t eased = qeaf_moment_ease(QEAF_EASE_OUT_BACK, phase);
int size = 16 + (int)(eased * 12 / 256);   /* 16 -> 28 px */
/* app vẽ dấu tích theo size của mình */
```

## Giới hạn

- Số nguyên Q8; không float, không libm.
- Không vẽ, không biết màu hay hình dạng.
- Không có state riêng: app giữ `elapsed_ms` và gọi lại.
- Spring có thể overshoot; app tự clamp khi cần.

## Về Lottie JSON (lottiefiles.com)

Không dùng Lottie JSON trực tiếp trong QEN module:

- Lottie là vector path + bezier + transform + alpha; ABI chỉ có
  `fill_rounded_rect` và `blit_pixels`, không có path rasterizer.
- RGB565 không có alpha thật; mọi lớp mờ phải blend với màu nền biết trước.
- Cần JSON parser (`qeaf_json.h` có), nhưng phần khó là tessellate path và
  composite layer.

Cách đúng: dùng animation Lottie làm **tham chiếu thiết kế**, rồi vẽ lại bằng
primitive (như `examples/moments-qeapp-native`) hoặc viết converter build-time
chỉ hỗ trợ shape đơn giản (ellipse/rect + transform), không hứa hỗ trợ toàn bộ
Lottie.

## Kiểm thử

`product/vqeafengine/test_moments.py` so trace C ↔ Rust: mẫu easing, 8 bước
spring, phase tween, metadata của cả 36 preset và phase tại nhiều mốc thời
gian. Header cũng compile freestanding cho `x86_64-linux-gnu` và
`aarch64-linux-musl` với `-Werror`.
