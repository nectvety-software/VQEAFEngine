# Night Racer (3D city racing)

Game đua xe ban đêm 3D cho QEAPP native (C freestanding, **ABI v8**, canvas
landscape **1560×720**, manifest **arm64**) trên `qeaf_game3d.h`.

## Chơi

- **Đường đua thành phố**: vòng đường kín có kerb, vạch tim đường, toà nhà có
  cửa sổ sáng, đèn đường glow, vạch xuất phát.
- **3 xe đối thủ** chạy theo tim đường, vượt được; HUD hiện vị trí `Px/4`.
- **Vật lý arcade**: ga, phanh, đánh lái theo tốc độ, ma sát, chậm khi ra lề.
- **HUD**: tốc độ km/h + thanh ga, lap, thời gian vòng, best lap, vị trí,
  **minimap** vẽ đường đua và vị trí các xe.
- **Điều khiển**: joystick analog dưới trái (kéo lên = ga, xuống = phanh,
  trái/phải = lái), nút `RESET`. Bàn phím host: mũi tên trái/phải/up/down.
- **Xe 3D** có thân, nắp ca-pô, cabin kính, cánh gió, 4 bánh và đèn pha; xe đối
  thủ dùng màu riêng.

Vòng được tính khi qua vạch xuất phát theo chiều tiến; best lap lưu trong phiên.

## Kiến trúc

- View 3D nội bộ **520×240** RGB565 + depth Q16.16, upscale 3× đúng 1560×720.
- Static mesh dựng một lần: mặt đất, đường, kerb, vạch, toà nhà, cửa sổ, cột đèn.
- Xe vẽ bằng box mesh + model matrix mỗi frame; đèn đường là billboard glow.
- Chase camera 14 đơn vị sau xe, cao 7, pitch −30°.
- Không dùng AA 3D trong game (4 mẫu/pixel quá đắt ở 60 fps trên điện thoại);
  thư viện `qeaf_aa.h` và `qeaf_g3_fill_triangle_aa` vẫn có cho app khác.
- Chữ HUD bằng `qeaf_fonts.h` (Inter); nút dùng `qeaf_visual_feedback.h`.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\night-racer-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\night-racer-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "120"
$env:QEAF_TICK_MS = "16"
$env:QEAF_TEST_TOUCHES = "1440,620,1"   # giữ ga
$env:QEAF_SNAPSHOT = "$env:TEMP\racer.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\night-racer-qeapp-native\build\releases\night-racer-x86_64.qeapp
```

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\night-racer-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, nguồn dùng đúng engine + fonts +
visual feedback, snapshot headless (ga đổi ảnh, lái đổi ảnh, phanh khác ga,
reset log) và ngân sách render < 8 ms/frame trên host.

## Giới hạn

- Không âm thanh (ABI v8 không có audio sink trong demo này).
- Xe đối thủ chạy theo tim đường, không AI tránh nhau.
- Va chạm chỉ là chậm khi ra lề, chưa có va chạm xe–xe.
- Đồ hoạ RGB565 phẳng, không texture; cửa sổ/đèn là box/billboard.
