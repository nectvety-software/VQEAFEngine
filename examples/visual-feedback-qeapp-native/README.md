# Feedback Lab (QEAF visual feedback demo)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560,
manifest **arm64**) dùng thư viện `vqeafengine-visual-feedback`
(`framework/application_api/qeaf_visual_feedback.h`): minh hoạ 5 hiệu ứng chạm.

- **Scale + Bounce** — giữ để thu nhỏ, nhả để bật lại có overshoot.
- **Ripple / Ink** — gợn sóng lan từ điểm chạm, clip theo bo góc.
- **Highlight Dim** — phủ sáng mờ khi giữ.
- **Elevation FAB** — bóng hạ xuống khi nhấn.
- **Toggle tiles** — Wi-Fi / Bluetooth / Flashlight / Rotate đổi màu nền, icon
  xoay và nảy khi bật/tắt.
- **Haptic & audio** (`qeaf_haptic.h`) — rung ngắn khi chạm/toggle/long-press và
  click âm thanh tuỳ chọn; chip `Haptics / Sounds / Reduced`; panel hiện pattern,
  gain, bộ đếm và envelope motor. ABI v9 không có vibrator/audio sink nên
  emitter chỉ ghi nhận cue, không rung/phát thật.

Chữ UI dùng `qeaf_fonts.h` (Inter, fallback Roboto). `on_tick` chỉ vẽ lại khi
còn animation.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\visual-feedback-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\visual-feedback-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "6"
$env:QEAF_TICK_MS = "16"
$env:QEAF_TEST_TOUCHES = "360,174,1"   # giữ nút Scale
$env:QEAF_SNAPSHOT = "$env:TEMP\vf.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\visual-feedback-qeapp-native\build\releases\visual-feedback-lab-x86_64.qeapp
```

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\visual-feedback-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, nguồn dùng đúng API, và
snapshot headless: giữ nút đổi ảnh (scale/dim/elevation), ripple giữa chừng đổi
ảnh, sau animation trở lại baseline, toggle đổi màu và log `vf: toggle`.
