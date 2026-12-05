# VQEAFEngine

IDE PySide6 để phát triển ứng dụng **QEAPP native** chạy trên QEAF OS và
**Máy ảo VQEAF**. SDK QEAF biên dịch C/C++17 freestanding thành module `.qen`
(ABI v6), đóng gói thành `.qeapp` có chữ ký, rồi chạy thử trên máy ảo host.

> **VQEAFEngine và VXPEngine là hai dự án khác nhau.**
> Chúng chỉ dùng chung vỏ giao diện người dùng/installer. VQEAFEngine không dùng
> SDK MRE, `.vxp`, VXPEmu hay quy trình đóng gói của VXPEngine. Engine coremre,
> template VXP, các gói core và tài liệu VXP đã được **loại bỏ khỏi kho mã này**;
> khi làm việc với QEAPP, hãy dùng `qeaf.py`, `.qeapp`, `.qen` và QEAF OS.

## Thành phần

- **IDE**: trình soạn thảo, quản lý dự án, build/run, Máy ảo VQEAF, công cụ
  thiết kế UI và kiểm tra gói.
- **QEAPP native**: `manifest.json` format version 2, `runtime = "native"`,
  module `.qen` kiến trúc `x86_64` hoặc `arm64`.
- **SDK QEAF**: `qeaf.py` (build/validate/preview/simulate), compiler C/C++,
  `qenlink`, simulator `qeaf-sim.exe`.
- **QEAF OS**: giao diện thiết bị, launcher và runtime ứng dụng.
- **`.vqea`**: gói phân phối nâng cao, bọc một `.qeapp` đã ký cùng font/tài
  nguyên phụ trợ. Xem [đặc tả `.vqea`](docs/VQEA_FORMAT.md).

## Chạy từ mã nguồn

```bat
run_windows.bat
```

Script tự tạo/sửa `.venv`, cài dependency còn thiếu và mở IDE. Có thể chạy trực tiếp:

```powershell
& ".venv\Scripts\python.exe" app\main.py
```

Yêu cầu: Windows x64, Python 3.11+, PySide6. Build QEAPP cần SDK QEAF và Zig
theo hướng dẫn của SDK.

## Dự án QEAPP

Scaffold native nằm trong `template_qeapp_native/`. Cấu trúc tối thiểu:

```text
<project>/
  manifest.json
  src/main.c
  native/x86_64/app.qen
  assets/icon.png
  assets/icon.rgba
  packaging/package.json
  build/releases/<ten>.qeapp
  build/debug/<ten>.qeapp
```

Trong IDE: **Tạo dự án → QEAPP native**, sau đó dùng thanh build:

- **Build .qeapp** — biên dịch và đóng gói bản release;
- **Run Máy ảo VQEAF** — build bản release rồi mở máy ảo;
- **Build .vqea** — build `.qeapp` rồi đóng gói bản nâng cao;
- **Validate .qeapp** — kiểm tra manifest, module và chữ ký.

Tab **Thiết kế UI** xem trước trực tiếp trong IDE và, khi Máy ảo VQEAF đang
chạy đúng dự án, tự build lại và nạp lại `.qeapp` sau mỗi lần tự lưu thiết kế
(giống chu trình sửa giao diện trong Android Studio). Xem
[docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

Lệnh SDK tương đương:

```powershell
& ".venv\Scripts\python.exe" "D:\QEAFIVELS-Os\sdk\cli\qeaf.py" build "D:\Projects\Demo" --config release
& ".venv\Scripts\python.exe" "D:\QEAFIVELS-Os\sdk\cli\qeaf.py" preview "D:\Projects\Demo\build\releases\demo.qeapp"
& ".venv\Scripts\python.exe" "D:\QEAFIVELS-Os\sdk\cli\qeaf.py" simulate "D:\Projects\Demo\build\releases\demo.qeapp"
```

IDE tìm SDK theo thứ tự: biến `VQEAF_SDK`, `sdk/cli/qeaf.py` trong cây dự án,
trong cây engine, rồi `D:\QEAFIVELS-Os\sdk\cli\qeaf.py`. Bản cài đặt dùng
`C:\Program Files\VQEAFEngine\sdk\cli\qeaf.py`.

## Máy ảo VQEAF

**Run Máy ảo VQEAF** build `.qeapp` bản release rồi mở simulator `qeaf-sim`
trong khung **Redmi Note 7 Pro** (profile `violet`, canvas 720×1560). Cửa sổ
không viền, không bezel: framebuffer của simulator được nhúng vào khung thiết bị
và chạm/kéo trên đó được chuyển thành chuột trái cho ứng dụng đang chạy. Thanh
công cụ bên phải cho chạy/dừng, nạp `.qeapp` khác, chụp màn hình, quay video
(10 FPS, cần ffmpeg) và toàn màn hình; ảnh/video lưu ở
`Pictures\Máy ảo VQEAF`. Trước khi framebuffer sẵn sàng, khung hiển thị shell
QEAF OS (boot → khoá → home/apps/control/settings) và chạy được các `.qeapp`
mẫu đi kèm. Xem [docs/VM.md](docs/VM.md).

## Thiết kế giao diện

Mỗi dự án QEAPP có tab **Thiết kế UI** (`Ctrl+Shift+D`): kéo-thả thành phần,
đổi tỉ lệ màn hình theo preset (9:19.5, 9:16, 3:4, 16:9, 1:1, iPad 5:3…),
co giãn bố cục theo tỉ lệ mới và sinh `design/ui.json` + `src/ui_design.c/h`.
Bảng thành phần có nhóm **DI ĐỘNG** (Status Bar, Nav Bar, Search, Section, List Row,
Tab Bar, Home Bar) cùng nút **Mẫu di động** tạo nhanh màn hình Settings; thiết kế
được thu phóng đồng nhất, căn giữa trên canvas runtime 720×1560 nên không bị
méo khi tỉ lệ khác. IDE chỉ dùng dark theme thống nhất; màu app trong canvas và
runtime preview vẫn theo `design/ui.json` của nhà phát triển. Đây chỉ là bộ
giao diện, không thay đổi core/API/SDK QEAF.
Xem [docs/UI_DESIGNER.md](docs/UI_DESIGNER.md).

## Engine game — `qeaf_game.h`

Một lớp engine 2D **header-only** nằm cạnh `qeaf_material.h` trong
`framework/application_api/`. Không thêm ABI mới, không sửa OS: game build ra
là `.qeapp` bình thường, chạy được ngay trên `qeaf-sim` và trên máy thật.

Có sẵn: fixed-point Q16.16, va chạm rect/circle, tile map + di chuyển từng
pixel, sprite atlas và lật hình, animation theo `dt_ms`, entity/scene, camera
có kẹp biên, D-pad ảo, RNG tất định.

```c
qeaf_g_begin(&game, api, 720, 1560);
qeaf_g_set_viewport(&game, qeaf_g_rect(0, 140, 720, 1160));
qeaf_g_tick(&game, 16);          /* 16 ms mỗi lần có input */
```

> **Ràng buộc thật:** ABI v6 **không có đồng hồ** và không có callback mỗi
> frame — chỉ có `on_input`. Vì vậy engine chạy theo `dt_ms` do app tự đếm, và
> mỗi sự kiện touch là một tick. Game cần tự chuyển động khi người dùng không
> chạm sẽ cần app gửi sự kiện định kỳ. Đây là giới hạn của ABI, không phải của
> engine.

Dự án mẫu chạy được: [examples/game-qeapp-native](examples/game-qeapp-native) —
platformer 48×24 tile, trọng lực, nhảy, coin, D-pad ảo, vẽ toàn bộ sprite bằng
code (không cần file ảnh).
Xem [docs/GAME_ENGINE.md](docs/GAME_ENGINE.md).

## Gói nâng cao `.vqea`

`.vqea` là định dạng **do dự án này định nghĩa**, không phải chuẩn công khai và
không liên quan đến `.vxp`. Gói chứa:

- `manifest.vqea.json`;
- payload `.qeapp` nguyên bản;
- font TTF/OTF và giấy phép tùy chọn;
- thư mục `advanced/` tùy chọn;
- thư viện hình ảnh dưới `assets/` (tùy chọn);
- `SIGNATURE` HMAC-SHA256 trên toàn bộ entry.

```powershell
python product\vqeafengine\vqea.py build "D:\Projects\Demo" --config release
python product\vqeafengine\vqea.py validate "D:\Projects\Demo\build\releases\demo.vqea"
python product\vqeafengine\vqea.py library   # xem thư viện ảnh sẽ được gắn
```

### Kích thước lớn, không giới hạn

Trần mặc định (16 MiB / 96 entry) mô tả **thiết bị**, nơi gói được nạp vào RAM.
Trên máy tính `.vqea` được giải nén ra đĩa trước khi chạy, nên một dự án kèm thư
viện hình ảnh vượt trần đó một cách hợp lý. Bật `--unlimited` để nới mọi trần
(cờ `--max-bundle` / `--max-entry` / `--max-entries`, hoặc biến `VQEAF_VQEA_MAX_*`
và `VQEAF_QEAPP_MAX_*`, cho phép chỉnh từng cái). Trần cứng chống zip bomb
(4 GiB gói / 2 GiB entry) **không bao giờ** bị nới.

Nút **Build .vqea** trong IDE đã đặt sẵn `--unlimited` và tự gắn thư viện ảnh của
VQEAFOS (`VQEAFOS\assets\imported`) khi tìm thấy. Gói vượt quá mức trình đọc của OS
sẽ in cảnh báo, không chặn build.

Trong bản cài, trình biên dịch nằm tại `sdk/cli/vqea.py`. `.vqea` hiện là lớp
phân phối: QEAF OS vẫn cài/chạy payload `.qeapp`; dùng `vqea.py extract` để lấy
payload khi cần. Chi tiết bố cục, giới hạn và thuật toán chữ ký ở
[docs/VQEA_FORMAT.md](docs/VQEA_FORMAT.md).

## Font giao diện

IDE đóng gói sẵn sáu family từ `fonts/`: Google Sans Flex, Roboto, Ubuntu,
Kanit, Prompt và Bitcount Single. Chọn tại **Cài đặt → Font giao diện**. Mặc
định là font hệ thống; lựa chọn lưu trong `QSettings` khóa `ui/font_family`.

`app/font_manager.py` đăng ký font bằng Qt; `product/vqeafengine/prepare_app.py`
chép 17 mặt chữ + 6 giấy phép vào `resources/fonts` khi đóng gói. Xem
[docs/FONTS.md](docs/FONTS.md).

## Bố cục kho

```text
app/                         IDE PySide6, font manager, runner
template_qeapp_native/       scaffold QEAPP ABI v6
examples/game-qeapp-native/  game mẫu dùng qeaf_game.h
product/vqeafengine/         overlay, build MSI, vqea.py, verify
product/vqeafengine/api/     qeaf_game.h (engine game, header-only)
fonts/                       nguồn font và giấy phép
docs/                        tài liệu kỹ thuật
dist-vqeafengine/            MSI và checksum đã phát hành
```

## Kiểm tra và đóng gói

```powershell
# Kiểm thử container .vqea
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_vqea.py

# Kiểm thử engine game (biên dịch header + 260 assertion trên host)
& ".venv\Scripts\python.exe" -m unittest -v product\vqeafengine\test_game.py

# Kiểm tra overlay (font, branding, mục tiêu build)
& ".venv\Scripts\python.exe" product\vqeafengine\prepare_app.py

# Đóng gói MSI (cần WiX 3.14, SDK QEAF và Zig)
& product\vqeafengine\build_release.ps1
```

## Tài liệu

- [Máy ảo VQEAF](docs/VM.md)
- [Thiết kế giao diện QEAPP](docs/UI_DESIGNER.md)
- [Engine game `qeaf_game.h`](docs/GAME_ENGINE.md)
- [Định dạng `.vqea`](docs/VQEA_FORMAT.md)
- [Font giao diện](docs/FONTS.md)
- [Scaffold QEAPP native](template_qeapp_native/README.md)

Kho mã không còn `engine/coremre`, `template_blank`, `third_party`, gói core
VXP, công cụ `.vxp` hay tài liệu VXP. Chỉ các tệp trong danh sách trên là đặc
tả hiện hành của VQEAFEngine.
