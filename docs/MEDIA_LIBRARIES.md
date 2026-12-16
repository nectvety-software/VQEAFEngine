# Thư viện media — videoplayer & musicplayer

Hai tầng, hai hợp đồng khác nhau:

| Tầng | Header | Phát video | Phát tiếng |
|---|---|---|---|
| QEAPP (ABI v3+/v6+) | `qeaf_videoplayer.h`, `qeaf_musicplayer.h` | QVF RGB565+LZ4 trong canvas app | **Không** — ABI v7/v8 không có audio output |
| OS native (LinuxViolet) | `tools/media/nova-music-player.h`, `nova-video-player.h` | MP4/WebM qua Chromium | MP3/WAV qua mpg123/aplay |

## 1. QEAF `qeaf_videoplayer.h`

Header-only, không libc, không malloc. App khai báo một biến
`qeaf_videoplayer_t` (khoảng 333 KiB) và gọi:

```c
qeaf_videoplayer_t vp;
qeaf_videoplayer_init(&vp, api);              /* cần bảng API v3+ */
qeaf_videoplayer_open(&vp, "media/clip.qvf");  /* path read_file_part đọc được */
qeaf_videoplayer_advance(&vp, dt_ms);
qeaf_videoplayer_draw(&vp, 0, 0, 720, 1560);
```

- QVF: `QVF1`, version 1, codec 1 (`LZ4_RGB565`), header 32 byte, bảng entry
  8 byte/frame; tối đa 240×426, 256 frame, block nén 128 KiB.
- `next`/`prev`/`seek` đổi frame; `set_loop(0)` giữ frame cuối.
- Lỗi được trả bằng `qeaf_videoplayer_note()` (`NO VIDEO FILE`,
  `BAD FRAME ENTRY`, `FRAME DECODE FAILED`, …); không vẽ ảnh giả.
- Không có âm thanh: QVF không có track audio và ABI v7/v8 không có audio output.

Test host: `gcc -I framework/application_api test.c` với một QVF tổng hợp;
bản mẫu đầy đủ vẫn ở `examples/videoplayer-qeapp`.

## 2. QEAF `qeaf_musicplayer.h`

Đây là **model + now-playing card**, không phải bộ phát nhạc:

```c
qeaf_musicplayer_t mp;
qeaf_musicplayer_init(&mp, api);              /* cần bảng API v6+ */
qeaf_musicplayer_set_queue(&mp, 0, 12);
qeaf_musicplayer_set_track(&mp, "Track", "Artist", 214000);
qeaf_musicplayer_play(&mp);
if (qeaf_musicplayer_tick(&mp, dt_ms)) { /* hết bài, app tự load bài kế */ }
qeaf_musicplayer_draw(&mp, 24, 200, 672, 220);
```

`QEAF_MUSICPLAYER_HAS_AUDIO` bằng `0` để app không thể vô tình quảng cáo
âm thanh. Muốn phát tiếng thật, dùng app OS native hoặc chờ một ABI có audio
sink.

## 3. OS native `nova-music-player`

Thư viện C `tools/media/nova-music-player.h` (trạng thái, playlist, poll) và
bản OS hiện hành: `tools/media-rs/crates/nova-music-player` (Rust UI YouTube
Music-style, Material Icons, cover/fallback màu). App `nova-music`
(`tools/music/main.c`) dùng backend `mpg123`/`aplay` và có thư viện +
now-playing full-bleed; `nova-gallery` là app ảnh Google Photos-style.

- MP3 qua `mpg123 -R` (remote): play/pause/stop, seek `JUMP`, vị trí và
  duration từ `@F`, title từ ID3v2.
- WAV PCM 16-bit qua `aplay`: parse RIFF, stream PCM, volume software,
  seek bằng restart tại offset, duration chính xác.
- API: `nv_music_play/pause/resume/toggle/stop/next/prev/seek`,
  `nv_music_set_playlist`, `nv_music_poll`, `nv_music_position/duration`,
  callback track/state.
- Giới hạn: MP3 volume đặt ở lần start kế tiếp (mpg123 không có lệnh volume
  runtime); WAV pause dùng SIGSTOP nên có thể underrun nhỏ khi resume.

Test host (không cần sound card, fake `mpg123`/`aplay`):

```sh
sh tools/media/test-music-player.sh
```

Test trên máy thật: `music-player-probe.c` phát MP3/WAV và in
`state/pos/dur`; PCM card0 chuyển `RUNNING`. App `nova-music-player` (UI) dùng
thư viện này.

## 4. OS native `nova-video-player`

`tools/media/nova-video-player.h` — fullscreen local video qua Chromium:

- Tạo page HTML5 tại `/opt/state/nova-video/page-<pid>.html`.
- **Stage media** vào `/opt/state/nova-video/media.<ext>` bằng hardlink (cùng
  ext4, không copy) vì Chromium chỉ thấy `/opt/state` trong chroot.
- `NOVA_URL=file:///opt/state/nova-video/page-...`, `NOVA_APP_MODE=youtube`
  (chromeless + bottom bar native), exec `/usr/bin/nova-browser`.
- Hỗ trợ MP4/H.264, WebM/VP9, audio AAC/Opus — đo trên máy: `readyState=4`,
  `1920×1080`, `currentTime` chạy hết 5.76 s.
- Không phải video surface nhúng; đây là app fullscreen. Không chạy đồng thời
  với một browser khác (cùng CDP port/profile).

Test page (không chạy Chromium): `sh tools/media/test-video-player.sh`.
Test máy thật: `nova-video /opt/music/sample.mp4`.

## 5. Giới hạn chung

- QEAPP không có audio/decoder: QVF là video native duy nhất trong app.
- OS video phụ thuộc Chromium; 1080p software decode có thể nặng, 360p/720p
  an toàn hơn. Không Widevine/DRM.
- OS music phụ thuộc `mpg123`/`aplay` có sẵn trong rootfs; không có FLAC/OGG
  cho đến khi thêm backend.
- Không commit/push nếu chưa được yêu cầu.
