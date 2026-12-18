# FPS Shooter

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, **1560×720 landscape**)
phát triển đồ hoạ 3D qua `qeaf_render.h` với backend phần mềm `backend_soft.h`
(bọc `qeaf_game3d.h`): một màn bắn súng góc nhìn thứ nhất có joystick ảo, các
nút hành động, renderer 640×360 với depth `u16`, và hình học được stream từ
`assets/map.bin`.

Ảnh tham chiếu mục tiêu: HUD kiểu mobile FPS (minimap, thanh máu, đạn, nút bắn,
nạp đạn, lựu đạn, ngồi). Đây là bản demo chạy được trên runtime QEAF, không phải
bản sao pixel của ảnh.

## Điều khiển

| Vùng | Hành động |
| --- | --- |
| Joystick trái (tâm `180,560`) | di chuyển (tiến/lùi/ngang) |
| Kéo trên vùng nhìn | xoay camera (yaw) |
| Nút `FIRE` phải (`1400,560`) | bắn (giữ để bắn liên tục theo cooldown) |
| Nút `RELOAD` (`1190,470`) | nạp đạn (30 viên, 60 tick) |
| Nút `GRENADE` (`1190,640`) | lựu đạn diện rộng (3 quả) |
| Nút `CROUCH` (`1030,640`) | hạ thấp camera + giảm tốc độ |

## Kiến trúc

- **Render backend**: khung hình đi qua `qeaf_render.h`; `backend_soft.h` giữ
  nguyên rasterizer RGB565 của `qeaf_game3d.h`, cấp target màu + depth `u16`
  cho sector renderer của app và thực hiện upscale 2× + `blit_pixels` khi kết
  thúc frame. Test parity khoá SHA-256 của snapshot trước/sau refactor.
- **640×360 nội bộ (16:9)**: RGB565 + depth `u16` (1/z, lớn = gần) = 0,9 MB;
  upscale 2× thành 1280×720 và canh giữa canvas 1560×720 bằng `blit_pixels` từng
  hàng (`h=2`), hai dải 140 px hai bên dành cho HUD. Manifest khai báo
  `"orientation": "landscape"` để runtime đổi canvas sang 1560×720.
- **Textured walls + floor/ceiling** có z-test; enemy là sprite hoà theo depth.
- **Streaming**: `assets/map.bin` chứa index 4 sector. App đọc index một lần
  bằng `read_file_part`, rồi chỉ đọc sector chứa người chơi vào pool 3 slot LRU;
  sector rời đi bị evict. Log: `stream load N` / `stream evict N`.
- **Gameplay**: hitscan có kiểm tra line-of-sight với tường, enemy AI đuổi theo
  trong sector của nó, damage, kills, health, game over/restart.
- **Clock**: `on_tick` của ABI v8; mọi chuyển động/AI/vũ khí tính theo `dt`,
  không theo sự kiện chạm. `now_ms` được dùng để đo thời gian render.

## Tài nguyên

```powershell
.\.venv\Scripts\python.exe examples\fps-shooter-qeapp-native\tools\gen_map.py
```

Sinh lại `assets/map.bin` (định dạng QMAP/QSEC mô tả ở đầu script). Thêm sector
bằng cách sửa `SECTORS` trong script; app tự phát hiện sector chứa người chơi từ
index nên không cần bảng toạ độ trong code.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định theo manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\fps-shooter-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\fps-shooter-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "120"
$env:QEAF_TICK_MS = "16"
$env:QEAF_TEST_TOUCHES = "180,450,1;1400,560,1"
$env:QEAF_SNAPSHOT = "$env:TEMP\fps-shooter.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\fps-shooter-qeapp-native\build\releases\vqeaf-fps-shooter-x86_64.qeapp
```

`QEAF_TEST_TOUCHES` dùng toạ độ **canvas** 1560×720. Chạy `qeaf simulate` (qeaf-sim)
để có cửa sổ và điều khiển bằng chuột thật.

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\fps-shooter-qeapp-native\tests\test_project.py
```

7 test: manifest/module, index `map.bin` nhất quán, khung hình không rỗng và
upscale 2× (khối 2×2), parity SHA-256 với snapshot trước refactor, streaming
load/evict đủ 4 sector, bắn giết enemy, và đo thời gian frame. Đo trên máy phát
triển: **~0,7 ms/frame** cho phần render của app (host ~0,7 ms/frame), ngân sách
test là 16 ms/frame (60 fps) và 33 ms/frame cho host.

## Giới hạn

- Không GPU: raster hoá phần mềm; chi phí tăng theo số pixel và độ dài tường.
- HUD dùng font 8×8 của ABI (không dùng `qeaf_fonts.h`) để giữ module nhỏ.
- Enemy là sprite 16×24 thủ tục, không có animation/skeleton.
- Không có âm thanh (ABI v8 không có entry audio trong demo này).
