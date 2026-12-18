# Flubber

Thư viện animation của VQEAFEngine: port
[Flubber](https://github.com/Appolica/Flubber) (Apache-2.0, thư viện animation
Android lấy cảm hứng từ Spring của iOS) sang mô hình animation `no_std`, đóng
gói chuẩn `.vqe` (`org.vqeafengine.flubber`, `kind: header`, phiên bản `0.1.0`).

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_flubber.h` | C11 header-only | QEAPP native C |
| `src/flubber.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/FLUBBER.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Bản gốc và bản port

Bản gốc animate Android `View` qua `ObjectAnimator`/`AnimatorSet`. Bản port
không có view: nó trả về một [`Transform`] (alpha, rotation, rotationX/Y,
translation X/Y, scale X/Y) để app áp lên widget của mình.

| Bản gốc (Flubber) | Bản port (QEAF) |
| --- | --- |
| `Flubber.AnimationPreset` (41 giá trị) | `Preset` / `qeaf_fl_preset_t` |
| `Flubber.Curve` (31 giá trị) | `Curve` / `qeaf_fl_curve_t` |
| `PathInterpolatorCompat.create(x1,y1,x2,y2)` | giải bezier bậc ba bằng Newton |
| `SpringInterpolator` | `1 - e^(-damping*x*10) * cos(velocity*x*10)` |
| `AnimationBody` + `Builder` | `Body` (builder tiêu thụ) / `qeaf_fl_body_t` + hàm set |
| `Animator` + `AnimatorListener` | `Animator` / `qeaf_fl_animator_t` + event queue |
| `View.ALPHA/ROTATION/...` | `Transform` |
| `KeyFrameUtil.getKeyFrames` | nội suy tuyến tính giữa 6 keyframe |

Không map được: view Android, `ObjectAnimator`, listener vòng đời của hệ điều
hành, dp thật của thiết bị (bản port dùng `density` do app đặt, mặc định 1.0).

## Preset và curve

- **41 preset**: slide in/out 4 hướng, squeeze 4 hướng, fade in/out + fade
  theo hướng, zoom, fall, shake, pop, flip X/Y, morph, squeeze, flash,
  wobble, swing, alpha, rotation, translation X/Y, scale X/Y.
- **31 curve**: 29 cubic-bezier (ease in/out/in-out, sine, quad, cubic,
  quart, quint, expo, circ, back), `SPRING` và `LINEAR`.
- Mỗi preset có curve mặc định như bản gốc (`SPRING` cho slide/squeeze/fade,
  `LINEAR` cho rotation, còn lại `BZR_EASE_IN`).

## Sử dụng

Rust:

```rust
use flubber::{Body, Preset, Curve, RepeatMode};

let mut animator = Body::new(Preset::ZoomIn)
    .curve(Curve::BzrEaseOutBack)
    .duration(700)
    .repeat(2, RepeatMode::Reverse)
    .create();
animator.start();
loop {
    let transform = animator.advance(16);
    // áp transform.alpha / scale_x / translation_x ... lên widget
    if !animator.is_running() { break; }
}
while let Some(event) = animator.next_event() { /* Start, Repeat, End, Cancel */ }
```

C:

```c
#include "qeaf_flubber.h"

qeaf_fl_body_t body;
qeaf_fl_animator_t animator;
qeaf_fl_body_init(&body, QEAF_FL_PRESET_ZOOM_IN);
qeaf_fl_body_set_curve(&body, QEAF_FL_CURVE_BZR_EASE_OUT_BACK);
qeaf_fl_body_set_duration(&body, 700);
qeaf_fl_animator_init(&animator, &body);
qeaf_fl_start(&animator);
qeaf_fl_transform_t value = qeaf_fl_advance(&animator, 16);
```

## Ghi chú kỹ thuật

- `no_std` không có `cos`/`exp`, nên cả hai bản tự cài xấp xỉ đa thức
  (`cos` với range reduction, `e^-x` bằng chuỗi Taylor nhân bình phương).
- Bezier dùng Newton 8 bước như `PathInterpolator` của Android; curve `back`
  có thể vượt ngoài 0..1 (overshoot) đúng như bản gốc.
- `SPRING` không kết thúc đúng 1.0 (dao động tắt dần) - đúng hành vi gốc.
- `FADE_OUT_IN` và `FLASH` tự đổi repeat count/mode như provider gốc.
- Repeat event chỉ phát ở ranh giới giữa các vòng; ranh giới cuối là `End`.

## Kiểm chứng

C probe (`-Wall -Wextra -Werror`) và Rust host test chạy cùng bộ ca: xấp xỉ
cos/exp, 31 curve (điểm đầu/cuối, ease-in/out, spring overshoot, tra cứu
tên, bảng control point), 41 preset (tra cứu, slide, fade, zoom, morph,
density, translation), repeat override, timeline animator (start/half/end,
repeat, reverse, delay, cancel, final value). Kết quả: C **ALL PASS**, Rust
**ALL PASS**.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-flubber-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-flubber-0.1.0.vqe
```
