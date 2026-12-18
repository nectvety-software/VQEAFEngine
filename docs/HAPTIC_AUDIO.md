# Haptic & audio feedback: phản hồi phi thị giác

Thư viện `.vqe` `org.vqeafengine.haptic`:
`framework/application_api/qeaf_haptic.h`, header-only C11 freestanding.

## Vì sao là model + hook

ABI v9 **không có** vibrator hay audio sink cho app. Trên Redmi Note 7 Pro phần
cứng nằm ở driver stack (`drv-power::vibrator` cho PM6150 haptics,
`drv-audio` cho WCD9375/LPASS/TAS2563), nhưng QEN module không truy cập trực
tiếp. Vì vậy thư viện lo **policy + pattern**, còn app (hoặc OS service tương
lai) gắn emitter:

```c
typedef void (*qeaf_haptic_emit_fn)(void *user, const qeaf_haptic_pattern_t *);
typedef void (*qeaf_audio_emit_fn)(void *user, const qeaf_audio_click_t *);
```

Không có emitter thì không có gì xảy ra, không crash.

## Pattern rung

| Pattern | Thời lượng | Biên độ | Ghi chú |
| --- | --- | --- | --- |
| `TICK` | 8 ms | 90 (~35%) | `ACTION_DOWN` |
| `LIGHT` | 12 ms | 128 (50%) | chạm nhẹ |
| `HEAVY` | 25 ms | 204 (80%) | xác nhận mạnh |
| `TOGGLE` | 10 ms | 115 (45%) | đổi trạng thái tile |
| `DOUBLE` | 8 ms ×2, cách 20 ms | 90 | hai xung |
| `LONG_PRESS` | 18 ms | 153 (60%) | giữ mở menu phụ |
| `SUCCESS` | 8 ms ×2, cách 40 ms | 128 | hoàn tất |
| `ERROR` | 30 ms | 230 (90%) | từ chối |

`qeaf_haptic_envelope(pattern, elapsed_ms)` trả biên độ motor 0..255 tại thời
điểm bất kỳ: tấn công 2 ms rồi giảm tuyến tính. Driver có thể lấy mẫu để điều
khiển LDO haptics.

## Mẫu âm thanh chạm (tuỳ chọn)

| Mẫu | Thời lượng | Gain mặc định |
| --- | --- | --- |
| `CLICK` | 12 ms | 64 |
| `TOGGLE` | 18 ms | 56 |
| `POP` | 10 ms | 48 |
| `ERROR` | 40 ms | 96 |

Gain cuối = `gain mẫu × settings.sound_gain / 255`. Mặc định touch sounds
**tắt** (`qeaf_feedback_default_settings`), đúng như phần cài đặt âm thanh hệ
thống; app chỉ bật khi người dùng cho phép.

## Gating và chống dội

`qeaf_feedback_play()` quyết định từng kênh:

- Haptics: chỉ khi `settings.haptics`, có emitter, và ngoài cooldown.
- Audio: chỉ khi `settings.touch_sounds`, `sound_gain > 0`, không ở chế độ
  reduced, có emitter, và ngoài cooldown.
- `settings.reduced` (battery saver): biên độ rung chia đôi, tắt tiếng click.
- Cooldown **30 ms mỗi kênh**: lần bấm quá gần bị đếm vào `suppressed`.

Hàm trả `0` nếu ít nhất một kênh phát, `-1` nếu tất cả bị tắt/chặn.

## API

| Hàm | Việc |
| --- | --- |
| `qeaf_feedback_default_settings()` | haptics on, touch sounds off, gain 64 |
| `qeaf_feedback_init(fb, settings)` | reset state |
| `qeaf_feedback_set_emitters(fb, user, haptic, audio)` | gắn hook |
| `qeaf_feedback_set_settings(fb, settings)` | đổi cài đặt |
| `qeaf_haptic_pattern(kind)` / `qeaf_audio_click(kind)` | bản ghi pattern |
| `qeaf_haptic_name(kind)` / `qeaf_audio_click_name(kind)` | tên cho log/UI |
| `qeaf_feedback_amplitude(fb, pattern)` | biên độ sau chính sách reduced |
| `qeaf_haptic_envelope(pattern, elapsed_ms)` | biên độ motor theo thời gian |
| `qeaf_feedback_should_long_press(held_ms)` | ngưỡng 500 ms |
| `qeaf_feedback_play(fb, haptic, audio, now_ms)` | phát có gating |
| `qeaf_feedback_press/toggle/long_press/success/error(fb, now_ms)` | các cue dựng sẵn |

## Ví dụ

```c
#include "qeaf_haptic.h"

static void on_haptic(void *user, const qeaf_haptic_pattern_t *pattern)
{
    /* Gọi OS service: pattern->duration_ms, pattern->amplitude, ... */
    (void)user;
    (void)pattern;
}

static qeaf_feedback_t g_feedback;

/* start() */
qeaf_feedback_init(&g_feedback, qeaf_feedback_default_settings());
qeaf_feedback_set_emitters(&g_feedback, NULL, on_haptic, NULL);

/* ACTION_DOWN */
qeaf_feedback_press(&g_feedback, now_ms);

/* toggle Wi-Fi */
qeaf_feedback_toggle(&g_feedback, now_ms);

/* giữ 500 ms */
if(qeaf_feedback_should_long_press(held_ms))
    qeaf_feedback_long_press(&g_feedback, now_ms);
```

## Kiểm thử

`product/vqeafengine/test_haptic.py` dựng emitter giả và kiểm: pattern tick
8 ms/90, cooldown chặn lần bấm thứ hai, audio chỉ phát khi bật và gain được
nhân theo cài đặt, reduced chia đôi biên độ và tắt audio, toggle/long-press
đúng pattern, envelope tấn công–giảm, và không emitter/NULL thì trả `-1`.
Header cũng compile freestanding cho `x86_64-linux-gnu` và
`aarch64-linux-musl` với `-Werror`.
