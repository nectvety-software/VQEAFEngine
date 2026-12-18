# Audiofy (QEAF model demo)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560) dùng
thư viện `vqeafengine-audiofy` (`framework/application_api/qeaf_audiofy.h`, gói
`org.vqeafengine.audiofy`): hàng đợi media, transport play/pause/next/prev/stop,
repeat/shuffle/speed, chọn track audio/video/subtitle, resize, equalizer,
touch lock và audio focus.

Thư viện port **model** của [Audiofy](https://github.com/googol-apps/Audiofy)
(Apache-2.0) sang QEAF. ABI v9 **không có audio sink/decoder**, nên app này
không phát âm thanh: nó vẽ và tiến đồng hồ của model. Dòng phụ đề trên header
ghi rõ điều đó.

Chữ trên UI dùng `qeaf_fonts.h` (family **Inter**, fallback **Roboto**) chứ không
dùng font pixel 8×8 của ABI; `manifest.font` chỉ là metadata thiết kế.

## Bố cục

- `src/main.c` — UI + touch + tick.
- `src/libc.c` — `memcpy`/`memset`/`strlen`/`strcmp` freestanding.
- `manifest.json` — khai báo arm64, ABI v8, quyền `ui.display` + `input.receive`.
- `build.py`, `compiler/qecompile.py` — build qua SDK chung (`qeaf build`).
- `tests/test_project.py` — test gói và snapshot headless.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\audiofy-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\audiofy-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "30"
$env:QEAF_TICK_MS = "16"
$env:QEAF_SNAPSHOT = "$env:TEMP\audiofy.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\audiofy-qeapp-native\build\releases\audiofy-qeapp-x86_64.qeapp
```

## Điều khiển (canvas 720×1560)

| Vùng | Hành động |
| --- | --- |
| Nút `<<` / `>` / `>>` / `[]` ở `y≈512` | prev / play-pause / next / stop |
| Dòng trong Queue (`y` từ 598, mỗi dòng 82 px) | chọn bài |
| Chip track (`y≈1012`) | đổi audio / subtitle / video |
| Chip cài đặt (`y` từ 1092) | repeat, shuffle, speed, resize, EQ, lock |

Khi `Lock: on`, chỉ chip lock nhận chạm; transport bị bỏ qua.

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\audiofy-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, nguồn dùng đúng API thư viện,
và snapshot headless: play đổi ảnh, play+pause trở lại baseline, next/queue/
track/setting đổi ảnh, lock bỏ qua transport.
