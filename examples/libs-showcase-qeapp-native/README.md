# Libs Showcase

QEAPP native mẫu (C, ABI v7) dùng cùng lúc bảy thư viện mới của VQEAFEngine:

| Thư viện | Dùng ở đâu trong app |
| --- | --- |
| `qeaf_button_effects.h` | tab Buttons: 4 style Material + nút "WATER DROP" có ripple tự động |
| `qeaf_radio.h` | tab Radios: 6 mẫu radio mỗi trang (33 mẫu), chọn dòng để highlight |
| `qeaf_box_shadow.h` | tab Shadows: 8 card, chạm để đổi preset bóng |
| `qeaf_flubber.h` | tab Motion: 41 preset / 31 curve, animation lặp có progress |
| `qeaf_dynamic_components.h` | tab Dynamic: form tạo bằng schema JSON (Column + Label + Button + Checkbox + Slider) |
| `qeaf_floating_view.h` | card "Now playing" nổi, kéo thả được, nằm trên mọi tab |
| `qeaf_plyr.h` | model player nuôi card nổi: play/pause, thời gian, tiến trình |

## Chạy

Build từ repo VQEAFEngine:

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định theo manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "examples\libs-showcase-qeapp-native" --config release
# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build "examples\libs-showcase-qeapp-native" --config release --target x86_64
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "examples\libs-showcase-qeapp-native\build\releases\libs-showcase-x86_64.qeapp"
```

Giao diện tương tác:

```powershell
build\qeapp-simulator\qeaf-sim.exe examples\libs-showcase-qeapp-native\build\releases\libs-showcase-x86_64.qeapp --device violet --ui
```

Chụp headless có tick (animation) và touch xác định:

```powershell
$env:QEAF_HEADLESS = "1"
$env:QEAF_TICK_MS = "16"
$env:QEAF_TEST_TOUCHES = "508,82,1;508,82,0"   # mở tab Motion (toạ độ canvas)
$env:QEAF_TEST_TICKS = "30"
$env:QEAF_SNAPSHOT = "tmp\motion.ppm"
sdk\simulator\win32\build\qeaf-run-host.exe examples\libs-showcase-qeapp-native\build\releases\libs-showcase-x86_64.qeapp
```

## Cấu trúc

```text
src/main.c     toàn bộ app: tab bar, 5 tab, card nổi, tick animation
manifest.json  ABI v7, quyền ui.display + input.receive
tests/         test scaffold của template
```

Không có asset ngoài icon: mọi widget được vẽ bằng API QEAF và các thư viện
header-only ở trên (`framework/application_api` được trình biên dịch tự thêm
vào đường dẫn include).
