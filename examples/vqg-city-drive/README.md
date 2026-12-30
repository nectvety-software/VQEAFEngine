# VQG City Drive — đồ họa kiểu OpenCity, đóng gói `.vqg`

Game lái xe phối cảnh 3D dùng **cùng bộ đồ họa OpenCity** (320×240 raycast:
sky gradient chiều muộn, sương mù, tòa nhà có kết cấu, xe `car2_mesh` +
`car2_texture`, người đi bộ `person_sprites`, ánh sáng ngày/đêm, HUD Material
Icons; phóng ×3 lên canvas ngang 1560×720), đóng gói theo định dạng `.vqg`
của QEAF Os (ABI v7).

Mã đồ họa `game/` và lớp QEAF `src/` được port từ OpenCity (MIT, © 2026 David
Montero Crespo) — xem `LICENSE-OpenCity.txt` và `THIRD_PARTY_NOTICES.md`.
Biểu tượng 64×64 BGRA (`assets/icon.rgba`) do **Rust `vqg-forge`** sinh từ
`specs/city-icon.pixelspec.json`.

## Sinh lại icon bằng Rust vqg-forge

```powershell
cd D:\desktop-webapps\VQEAFEngine
powershell -NoProfile -ExecutionPolicy Bypass -File examples\vqg-city-drive\scripts\generate_assets.ps1
```

## Build `.vqg`

`build.py` biên dịch C++ bằng `zig c++` + `qenlink` thành `native/<arch>/app.qen`
rồi gọi SDK compiler đóng gói `.vqg`:

```powershell
python examples/vqg-city-drive/build.py --target arm64 --config release
python examples/vqg-city-drive/build.py --target x86_64 --config release
python sdk/cli/qeaf.py validate examples/vqg-city-drive/build/releases/vqg-city-drive.vqg --device violet
python sdk/cli/qeaf.py simulate examples/vqg-city-drive/build/releases/vqg-city-drive-x86_64.vqg --device violet --screenshot out.png
```

Cài trên QEAF Os: chép `build/releases/vqg-city-drive.vqg` vào `/sdcard/Download`
rồi chạm trong Nova Files (`qeaf-install` → `INSTALL-OK org.vqeaf.vqg-city-drive`).

## Điều khiển (màn hình ngang 1560×720)

| Cảm ứng | Phím | Chức năng |
|---|---|---|
| Cần bên trái | Mũi tên / WASD | Đi, lái; lên/xuống = ga/phanh |
| Kéo cần vượt lên trên | Space, Shift | Chạy nhanh / ga |
| Phanh / bắn | X / Enter | Phanh, bắn |
| Xe / ngồi xe | E | Lên/xuống xe |
| Menu / bản đồ | Enter / Tab | Menu / bản đồ |
