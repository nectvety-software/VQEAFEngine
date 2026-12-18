# Playlist Player

QEAPP native mẫu (C freestanding, ABI v7) phát video theo danh sách, dùng thư viện
`vqeafengine-plyr-0.1.0.vqe` (`org.vqeafengine.plyr`, header `qeaf_plyr.h`) làm
máy trạng thái phát và `qeaf_videoplayer.h` làm đầu ra giải mã QVF.

## Thư viện dùng trong app

| API của `qeaf_plyr.h` | Dùng ở đâu trong app |
| --- | --- |
| `init`, `initialize`, `add_subtitle`, `ready`, `set_duration` | `load_item()`: mở clip QVF, đăng ký 2 track phụ đề `vi`/`en`, đặt thời lượng từ header QVF |
| `play`, `pause`, `stop` | nút Phát lớn, chạm vùng video; `pause()`/`stop()` của vòng đời app |
| `seek_to`, `forward`, `rewind` | thanh tiến trình (chạm/kéo), hai nút tua ±10 giây |
| `set_loop` | chip "Lặp lại" |
| `set_speed_milli` | chip "Tốc độ" (0.5× / 1× / 1.5× / 2×) |
| `remove_subtitles`, `set_current_track`, `set_captions_visible`, `caption_text` | chip "Phụ đề" (Tắt → vi → en) và pill phụ đề vẽ trên video |
| `add_quality`, `set_quality`, `get_metadata` | chip "Chất lượng" (360p / 480p / 720p) |
| `update_position`, `ended`, `fail`, `next_event` | `tick_advance()`/`pump_events()`: `TIME_UPDATED` mỗi 250 ms, `COMPLETE` tự chuyển clip kế tiếp, hết danh sách → `ENDED`, lỗi → `ERROR` |
| `set_fullscreen` | nút toàn màn hình trong góc video |
| `format` | mọi thời gian `hh:mm:ss` trên UI (tiến trình, tổng thời lượng, metadata) |

`COMPLETE` được xử lý trong `pump_events()`: còn clip thì `load_item(index + 1, 1)`,
hết clip cuối thì giữ `ENDED`; nhấn Phát lúc này sẽ phát lại danh sách từ clip 1.
Nhãn nguồn/thư viện và chuỗi sự kiện gần nhất (`READY • PLAY • TIME_UPDATED • …`)
hiển thị ở footer.

## Giao diện

- Thanh ứng dụng: "Playlist Player" + `vqeafengine-plyr 0.1.0 • danh sách phát`.
- Thẻ video 672×378: khung QVF đã giải mã (nearest-neighbour), nút toàn màn hình ở góc,
  badge Phát khi tạm dừng/kết thúc, pill phụ đề ở đáy video.
- Thanh tiến trình + thời gian `hiện tại / tổng` + pill trạng thái
  (Đang phát / Tạm dừng / Sẵn sàng / Đã kết thúc / Lỗi).
- Hàng nút vận chuyển: Trước · lùi 10 giây · Phát/Pause · tiến 10 giây · Tiếp.
- 4 chip: Lặp lại · Tốc độ · Phụ đề · Chất lượng.
- Danh sách 3 clip (thumbnail khung 0, tiêu đề, mô tả, thời lượng, `240×135 • 12 fps`).
- Thẻ sự kiện + trạng thái; dòng phiên bản.
- Toàn màn hình: video 720×405, tiêu đề + pill trạng thái, nút "Thoát toàn màn hình",
  thanh tiến trình lớn, cùng bộ nút và chip ở vị trí mới.

## Điều khiển (toạ độ canvas 720×1560)

| Vùng | Toạ độ | Tác dụng |
| --- | --- | --- |
| Nút Phát | (360, 828) | Play / Pause; khi `ENDED` phát lại từ clip 1 |
| Trước / Tiếp | (178, 828) / (542, 828) | clip trước / kế (vòng danh sách) |
| Lùi / Tiến 10 giây | (262, 828) / (458, 828) | `qeaf_plyr_rewind` / `forward` |
| Thanh tiến trình | y 690–736, x 24–696 | `seek_to` theo vị trí chạm/kéo |
| Vùng video | x 24–696, y 162–540 | chạm để Play/Pause |
| Toàn màn hình | (646, 208) | bật; nút thoát (424–688, 148–200) để tắt |
| Chip Lặp lại / Tốc độ / Phụ đề / Chất lượng | y 904–960; x 90 / 243 / 410 / 599 | đổi cài đặt qua setter của thư viện |
| Hàng danh sách 1/2/3 | y 1074 / 1192 / 1310, x 24–696 | chọn clip (đang chọn thì Play/Pause) |

## Tài nguyên trong gói

| File | Sinh bởi | Ghi chú |
| --- | --- | --- |
| `assets/media/clip1.qvf`, `clip2.qvf`, `clip3.qvf` | `tools/make_clips.py` | QVF1, 240×135 RGB565 @ 12 fps, LZ4 block; 96 / 108 / 84 khung = 8 / 9 / 7 giây |
| `assets/media/clipN.vi.vtt`, `clipN.en.vtt` | `tools/make_subtitles.py` | WebVTT side-car 4 cue/clip, đúng đường dẫn truyền vào `qeaf_plyr_add_subtitle()` |
| `assets/icon.rgba` (64×64 BGRA), `assets/icon.png` (256×256) | `tools/make_icon.py` | icon bảng điều khiển phát + 3 dòng danh sách |
| `src/font_data.c/.h` | `tools/make_font.py` | Roboto (Google Fonts, OFL) raster 4-bit phủ đủ tiếng Việt, vẽ qua `blit_pixels` |

Bố cục QVF là 32 byte header `QVF1` rồi **từng cặp `[entry 8 byte][khối LZ4]`**
liên tiếp cho mỗi khung — đúng thứ tự `qeaf_videoplayer_open()` duyệt; `make_clips.py`
tự kiểm lại layout này sau khi ghi.

Runtime QEAF không có bộ giải mã WebVTT/TTF: bảng cue trong `src/main.c` khớp thời
gian với file `.vtt` đóng gói, app đẩy chữ qua `qeaf_plyr_caption_text()` để thư viện
phát `GOT_TEXT`. Video QVF không có âm thanh và ABI v7 không có đầu ra tiếng nên app
không có điều khiển âm lượng.

## Build

```powershell
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "examples\plyr-playlist-qeapp-native" --config release --target x86_64
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "examples\plyr-playlist-qeapp-native\build\releases\plyr-playlist-x86_64.qeapp"

# arm64 cho thiết bị LinuxViolet (mặc định manifest) -> build\releases\plyr-playlist.qeapp
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "examples\plyr-playlist-qeapp-native" --config release
```

Chạy tương tác trong simulator:

```powershell
build\qeapp-simulator\qeaf-sim.exe examples\plyr-playlist-qeapp-native\build\releases\plyr-playlist-x86_64.qeapp --device violet --ui
```

Chụp headless có tick và touch xác định (toạ độ canvas):

```powershell
$env:QEAF_HEADLESS = "1"
$env:QEAF_TICK_MS = "100"
$env:QEAF_TEST_TICKS = "95"                       # 9,5 giây: clip1 (8 s) COMPLETE -> clip2
$env:QEAF_SNAPSHOT = "tmp\ply2.ppm"
build\qeapp-host\qeaf-run-host.exe examples\plyr-playlist-qeapp-native\build\releases\plyr-playlist-x86_64.qeapp
```

Ví dụ kịch bản touch (chèn ngay sau `start()`, trước vòng tick):

| Kịch bản | `QEAF_TEST_TOUCHES` | `QEAF_TEST_TICKS` kỳ vọng |
| --- | --- | --- |
| Tạm dừng | `360,828,1;360,828,0` | 50 → `state=PAUSED pos=0` |
| Phụ đề `vi` | `410,932,1;410,932,0` | 40 → `cap=1`, log `caption …` theo cue 2 |
| Chuyển clip kế | `542,828,1;542,828,0` | 20 → `load clip=1 … clip2.qvf frames=108` |
| Lặp lại | `90,932,1;90,932,0` | 95 → `loop=1`, không có `COMPLETE`, vẫn clip 1 |
| Tốc độ 1.5× | `243,932,1;243,932,0` | 40 → 6,0 s (trùng khung với 60 tick ở 1×) |
| Toàn màn hình | `646,208,1;646,208,0` | 30 → `fs=1`, snapshot bố cục fullscreen |
| Chọn hàng 2 | `300,1180,1;300,1180,0` | 10 → `load clip=1 …` |
| Tua 50% | `360,712,1;360,712,0` | 10 → `pos=4000` |

Nếu `qeaf-run-host.exe` báo `cannot run …` khi truyền thẳng file `.qeapp` (bước giải
nén bằng `tar.exe` qua `system()` hỏng trong một số shell), giải nén gói ra thư mục
rồi truyền thư mục đó:

```powershell
tar.exe -xf examples\plyr-playlist-qeapp-native\build\releases\plyr-playlist.qeapp -C tmp\plyr-extract
```

## Kiểm thử

```powershell
.\.venv\Scripts\python.exe examples\plyr-playlist-qeapp-native\tests\test_project.py -v
```

Test kiểm tra: manifest/module (ABI v7, `qeaf_app_api_v7`, 8 export gồm `on_tick` +
`on_input`, marker thư viện), nguồn gọi đủ API `qeaf_plyr_*`, layout QVF của 3 clip
theo đúng vòng duyệt của `qeaf_videoplayer_open()`, gói release/debug (asset, icon,
VTT, không lọt `tools/`/`tests/`), rebuild khi thiếu module, `.vqe` trong `dist/vqe`
khớp header framework (`include/qeaf_plyr.h` == `framework/application_api/qeaf_plyr.h`),
và chạy headless thật qua `qeaf-run-host` (tự chuyển clip khi `COMPLETE`, pause, phụ đề,
fullscreen, loop).

## Cấu trúc

```text
src/main.c            toàn bộ app: playlist, tick, input, vẽ UI, cầu nối plyr + QVF
src/libc.c            memcpy/memset tối thiểu (bản sao struct event 212 byte hạ xuống memcpy)
src/font_data.c/.h    atlas Roboto 4-bit (sinh bởi tools/make_font.py)
assets/               icon + 3 clip QVF + 6 file .vtt
tools/make_clips.py   sinh clip*.qvf (numpy + LZ4 block encoder tự kiểm)
tools/make_subtitles.py sinh clip*.vtt
tools/make_icon.py    sinh icon.rgba + icon.png
manifest.json         ABI v7, quyền ui.display + input.receive + storage.read
packaging/package.json tên gói "plyr-playlist"
tests/test_project.py bộ test ở trên
```
