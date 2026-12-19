# Motion graphics: hiệu ứng dựng video cho QEAF

Thư viện `.vqe` `org.vqeafengine.motion`:
`framework/application_api/qeaf_motion.h`, header-only C11 freestanding.

Đây là **model hiệu ứng của một app dựng video ngắn** (kiểu CapCut/TikTok
editor), không phải bộ render video: nó giữ keyframe, nội suy, tham số hiệu ứng
và đường bám đối tượng. App tự vẽ/composite bằng primitive của mình.

## Năm nhóm hiệu ứng

| Nhóm | Ví dụ | Thư viện cung cấp |
| --- | --- | --- |
| Transform | Slide, Zoom, Rotate, Flip, Fade In/Out/Combo | `qeaf_motion_transform_t`, `qeaf_motion_clip_t` |
| Transitions | Cross Dissolve, Push, Whip Pan, Page Flip, Glitch, Zoom Blur | `qeaf_motion_transition_sample()` |
| Text | Typewriter, Bounce từng chữ, Karaoke/word-by-word | `qeaf_motion_typewriter`, `_char_phase`, `_karaoke_word` |
| Time/Speed | Speed Ramp, Reverse, Freeze Frame | `qeaf_motion_time_t`, `_time_step` |
| VFX/Tracking | Camera Shake, Motion Blur, Motion Tracking, Ken Burns/3D Zoom | `qeaf_motion_shake`, `_path_*`, `_ken_burns`, `_frame_blend` |

Catalog tên hiệu ứng nằm ở `qeaf_motion_effects[]`
(`qeaf_motion_effect(i)`, `QEAF_MOTION_EFFECT_COUNT`), nhóm đọc bằng
`qeaf_motion_group_name()`.

## Cơ chế cốt lõi

### Keyframe & nội suy

Mỗi track là mảng keyframe có thời điểm + giá trị Q16.16 + easing:

```c
qeaf_motion_track_t scale;
qeaf_motion_track_init(&scale, QEAF_MOTION_ONE);
qeaf_motion_track_add(&scale, 0,    QEAF_MOTION_ONE,       QEAF_MOTION_EASE_OUT);
qeaf_motion_track_add(&scale, 1000, QEAF_MOTION_ONE * 3/2, QEAF_MOTION_EASE_IN_OUT);
int32_t s = qeaf_motion_track_sample(&scale, 500);   /* value at 0.5 s */
```

Một clip gom 5 track (`x`, `y`, `scale`, `rotate`, `opacity`), lặp được theo
`duration_ms`; `qeaf_motion_clip_sample()` trả `qeaf_motion_transform_t`.

### Easing / Bézier

- `qeaf_motion_ease()`: linear, ease-in, ease-out, ease-in-out, spring
  (overshoot nhẹ).
- `qeaf_motion_bezier(t, x1, y1, x2, y2)`: cubic Bézier kiểu CSS, giải `u` bằng
  8 bước chia đôi trên trục x rồi lấy `y(u)`. Toàn bộ là số nguyên Q8.

### GPU shader & compositing

Trong một editor thật, blur/glitch/vignette/blend là fragment shader chạy trên
GPU và các layer được ghép theo thứ tự track. **ABI v9 không có lệnh GPU**, nên
thư viện chỉ sinh **tham số** (`offset`, `scale`, `opacity`, `blur`, `glitch`)
để renderer phần mềm quyết định vẽ. Không giả vờ đã chạy shader.

### Nội suy khung hình (frame blending / optical flow)

`qeaf_motion_frame_blend(mode, progress)`:

- `NONE` → 0;
- `FRAMES` → trọng số 0..256 của frame kế (trộn tuyến tính);
- `OPTICAL` → **-1**: cần phân tích vectơ chuyển động giữa hai frame, không có
  trong ABI này. Trả -1 thay vì bịa frame.

### Bám theo đối tượng (motion tracking)

```c
qeaf_motion_path_t path;
qeaf_motion_path_init(&path);
qeaf_motion_path_add(&path, 0,    100, 200);
qeaf_motion_path_add(&path, 1000, 140, 190);
int32_t x, y;
qeaf_motion_path_sample(&path, 500, &x, &y);   /* nội suy tuyến tính */
qeaf_motion_path_smooth(&path, 1);              /* lọc trung bình cửa sổ */
```

App (hoặc OS tracker) đẩy toạ độ đã nhận diện vào path; thư viện nội suy và làm
mượt để gắn chữ/sticker.

### Time / speed

```c
qeaf_motion_time_t time;
qeaf_motion_time_init(&time, 256, 512, 1000, 0);  /* 1x -> 2x trong 1 s */
int64_t source_ms = qeaf_motion_time_step(&time, 16);
```

Tích phân tốc độ theo thời gian clip; hỗ trợ `reverse`, `freeze`, `paused`.

## Giới hạn

- Không phải bộ giải mã/encode video, không đọc media.
- Không chạy shader; các hiệu ứng VFX chỉ là tham số.
- Optical flow không được triển khai (trả -1).
- Rect transform bỏ qua xoay (chỉ scale/flip/dịch); xoay do renderer xử lý.
- Số nguyên Q16.16; không float, không libm.

## Kiểm thử

`product/vqeafengine/test_motion.py`: probe C kiểm easing, Bézier, keyframe
nội suy, clip lặp, transform lerp/apply, catalog, tham số transition, text,
speed ramp/reverse/freeze, tracking + smooth, shake tất định, Ken Burns và
frame blend. Header compile freestanding cho `x86_64-linux-gnu` và
`aarch64-linux-musl` với `-Werror`.
