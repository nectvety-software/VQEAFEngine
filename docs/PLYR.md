# Plyr

Thư viện media player của VQEAFEngine: port
[Plyrio](https://github.com/zainulhassan815/plyrio) (GPL-3.0, extension Java
cho MIT App Inventor 2 bọc Plyr.io trong WebView) sang mô hình player
`no_std`, đóng gói chuẩn `.vqe` (`org.vqeafengine.plyr`, `kind: header`,
phiên bản `0.1.0`).

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_plyr.h` | C11 header-only | QEAPP native C |
| `src/plyr.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/PLYR.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf`.

## Bản gốc và bản port

Bản gốc là lớp Java gắn WebView chạy Plyr.js/plyr.css (kèm hls.js) vào layout,
rồi điều khiển player bằng `window.player.*` qua JS. WebView, JS bridge và
fullscreen chrome của Android không tồn tại trên QEAF, nên bản port giữ mô
hình mà các block phơi ra:

| Bản gốc (Plyr.java) | Bản port (QEAF) |
| --- | --- |
| `Initialize(layout, path, thumbnail, subtitle, subtitlesLang, mediaType, controls)` | `initialize(path, thumbnail, subtitle, subtitles_lang, media_type, controls)` |
| `MediaTypeVideo/Audio/Hls/Vimeo/YouTube` | `MediaType` (5 giá trị) |
| `Controls*` (12 property) | `Control` + bitmask (`ALL_CONTROLS`) |
| `Play` / `Pause` / `Stop` / `Loop` | `play` / `pause` / `stop` / `set_loop` |
| `SetSource` / `Thumbnail` | `set_source` / `set_thumbnail` |
| `AddSubtitle` / `RemoveSubtitles` / `CurrentTrack` | `add_subtitle` / `remove_subtitles` / `set_current_track` |
| `SeekTo` / `Forward` / `Rewind` (chia 1000) | `seek_to` / `forward` / `rewind` (giữ truncation về giây) |
| `CurrentQuality` (`--index`) | `add_quality` / `set_quality` (1-based) |
| `Speed` | `set_speed_milli` (1000 = 1x) |
| `ControlsVisible` / `CaptionsVisible` | `set_controls_visible` / `set_captions_visible` |
| `GetMetadata` | `get_metadata` |
| `Format(ms)` | `format_time(ms)` -> `hh:mm:ss` |
| `OnError`, `OnPause`, `OnPlay`, `OnReady`, `OnComplete`, `OnFullScreenChanged`, `GotMetadata`, `TimeUpdated`, `GotText`, `TrackAdded`, `LoadingState` | `Event` cùng tên trong hàng đợi `next_event` |

Không map được: WebView/Plyr.js, cầu JS `Interface`, `MyChrome` fullscreen,
và việc giải mã/phát video. App tự giải mã (ví dụ bằng thư viện media của QEAF)
và nuôi lại model qua `set_duration`, `update_position`, `ended`,
`caption_text`, `set_fullscreen`, `fail`.

## Sử dụng

Rust:

```rust
use plyr::{Control, MediaType, Player};

let mut player = Player::new();
player.initialize("https://example/a.m3u8", "poster.jpg", "vi.srt", "vi-VN",
                  "hls", Control::Play.bit() | Control::Progress.bit())?;
player.ready();
player.play();
player.update_position(12_000);
while let Some(event) = player.next_event() { /* ... */ }
```

C:

```c
#include "qeaf_plyr.h"

qeaf_plyr_t player;
qeaf_plyr_init(&player);
qeaf_plyr_initialize(&player, "https://example/a.m3u8", "poster.jpg", "vi.srt",
                     "vi-VN", "hls", QEAF_PLYR_ALL_CONTROLS);
qeaf_plyr_ready(&player);
qeaf_plyr_play(&player);

qeaf_plyr_event_t event;
while(qeaf_plyr_next_event(&player, &event)) { /* event.kind, event.text */ }
```

## Ứng dụng mẫu

`examples/plyr-playlist-qeapp-native` — **Playlist Player**: QEAPP C freestanding
(ABI v7) dùng gói này (`qeaf_plyr.h`) làm máy trạng thái phát cho 3 clip QVF
(giải mã bằng `qeaf_videoplayer.h`): danh sách phát tự chuyển clip khi `COMPLETE`,
thanh tiến trình, tua ±10 s, lặp lại, tốc độ 0.5×–2×, phụ đề `vi`/`en` (VTT
side-car + bảng cue), chất lượng 360p/480p/720p, toàn màn hình, thẻ lỗi trung thực
khi clip thiếu/hỏng. Build `qeaf build examples/plyr-playlist-qeapp-native --config
release --target x86_64` (hoặc `--target arm64`); test `tests/test_project.py`; chi
tiết trong `README.md` của ví dụ.

## Ghi chú

- Không cấp phát: track/quality tối đa 8 mỗi loại, event 24, text 96 byte.
- `seek_to`, `forward`, `rewind` giữ đúng hành vi gốc: chia nguyên cho 1000
  (tức làm tròn xuống về giây).
- `set_quality` và `set_current_track` dùng chỉ số 1-based như block gốc.
- Speed là số nguyên phần nghìn (`1500` = 1.5x) thay cho `double` của bản gốc.
- Bản port tái hiện phần "glue" của extension, không kèm Plyr.io (GPL-3.0) hay
  hls.js.

## Kiểm chứng

C probe (`-Wall -Wextra -Werror`) và Rust host test chạy cùng bộ ca: media
type/control, validate initialize, loading/ready event, play/pause/stop, seek
truncation, forward/rewind, subtitle track + event, 1-based index, quality,
speed, visibility, metadata, ended/loop, fullscreen, caption, error, format.
Kết quả: C **ALL PASS**, Rust **ALL PASS**.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list dist/vqe/vqeafengine-plyr-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-plyr-0.1.0.vqe
```
