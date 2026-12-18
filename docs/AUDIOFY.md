# Audiofy: mô hình media player cho QEAF

Thư viện `.vqe` `org.vqeafengine.audiofy` port phần **model** của
[Audiofy](https://github.com/googol-apps/Audiofy) (Apache-2.0, Copyright 2021
Zakir Sheikh) sang môi trường QEAF: `framework/application_api/qeaf_audiofy.h`,
header-only C11 freestanding.

Audiofy gốc là app Android dùng Media3/ExoPlayer, Jetpack Compose và Room. QEN
module không có Android runtime, không libc, không cấp phát động, nên thư viện
giữ những gì portable:

| Audiofy | Trong `qeaf_audiofy.h` |
| --- | --- |
| Room playlist / media item | `qeaf_afy_item_t` + queue cố định 64 phần tử |
| ExoPlayer transport | state machine play/pause/stop, seek, next/prev, speed, repeat, shuffle |
| Track selection | `qeaf_afy_track_t`, chọn audio/video/subtitle |
| Post-playback action | `QEAF_AFY_POST_NONE/DELETE/NEXT` |
| Resize, touch lock, equalizer | `qeaf_afy_set_resize`, `_toggle_touch_lock`, `_set_eq` |
| Media session / audio focus | `qeaf_afy_set_focus` (mất focus thì pause) |
| Format support | catalog đầy đủ + content type HLS/DASH/SmoothStreaming |

## Giới hạn quan trọng

ABI v9 **không có audio sink hay decoder**. Header không phát âm thanh:
`QEAF_AFY_HAS_AUDIO` là `0`, và `qeaf_afy_advance()` chỉ tiến đồng hồ theo thời
gian thực nhân tốc độ. App có thể dựng UI, quản lý playlist và trạng thái
transport; muốn có tiếng phải chờ ABI/runtime có audio service.

Điều này giống `qeaf_musicplayer.h` và `qeaf_plyr.h` trong cùng framework.

## API chính

| Nhóm | Hàm |
| --- | --- |
| Format | `qeaf_afy_format_from_path`, `_format_name`, `_kind_for_format`, `_content_type` |
| Item | `qeaf_afy_item_init` |
| Queue | `qeaf_afy_enqueue`, `_remove`, `_move`, `_current` |
| Transport | `qeaf_afy_play`, `_pause`, `_toggle`, `_stop`, `_next`, `_prev`, `_seek`, `_advance`, `_complete` |
| Cài đặt | `qeaf_afy_set_speed`, `_set_repeat`, `_set_shuffle`, `_set_resize`, `_set_post_action`, `_set_eq`, `_set_focus`, `_toggle_touch_lock` |
| Track | `qeaf_afy_add_track`, `_select_track`, `_disable_subtitles` |
| Lỗi | `qeaf_afy_fail` |
| Tên cho UI | `qeaf_afy_state_name`, `_repeat_name`, `_resize_name`, `_post_action_name`, `_focus_name`, `_eq_name`, `_kind_name` |

## Định dạng hỗ trợ

- **Âm thanh:** MP3, AAC/M4A, FLAC, ALAC, WAV, Vorbis, Opus, AMR, AC-3, E-AC-3,
  DTS, TrueHD.
- **Video:** MP4, Matroska, WebM, MPEG-TS.
- **Phụ đề:** SRT, WebVTT, ASS/SSA, TTML.
- **Streaming:** HLS (`.m3u8`), DASH (`.mpd`), SmoothStreaming (`.ism`).

`qeaf_afy_content_type()` trả về `PROGRESSIVE`, `HLS`, `DASH` hoặc `SMOOTH`,
tương ứng content type của ExoPlayer.

## Ví dụ

```c
#include "qeaf_audiofy.h"

qeaf_afy_player_t player;
qeaf_afy_init(&player);

qeaf_afy_item_t song;
qeaf_afy_item_init(&song, 1, "Tên bài", "Nghệ sĩ", "assets/clip.mp3", 214000);
qeaf_afy_enqueue(&player, &song);
qeaf_afy_play(&player);

/* Trong on_tick: dt_ms là thời gian thực. */
qeaf_afy_advance(&player, dt_ms);

qeaf_afy_set_speed(&player, 150);      /* 1.5x, kẹp 25..400 */
qeaf_afy_set_repeat(&player, QEAF_AFY_REPEAT_ALL);
qeaf_afy_set_resize(&player, QEAF_AFY_RESIZE_CROP);
```

## Kiểm thử

Ứng dụng mẫu: `examples/audiofy-qeapp-native` (ABI v8, arm64) dùng toàn bộ API
trên với UI hàng đợi, transport, track chip và setting chip; chữ UI vẽ bằng
`qeaf_fonts.h` (Inter, fallback Roboto) thay vì font pixel 8×8 của ABI.

`product/vqeafengine/test_audiofy.py` biên dịch probe C với
`-Wall -Wextra -Werror`, chạy trace xác định (format, queue, transport, repeat,
shuffle, post action, track, focus, tên UI) và compile header freestanding cho cả
`x86_64-linux-gnu` lẫn `aarch64-linux-musl`. Chạy trong `run_windows.bat test`.
