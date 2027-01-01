# Máy ảo VQEAF

Máy ảo VQEAF chạy ứng dụng **QEAPP native** trên host Windows bằng `qeaf-sim`,
rồi nhúng cửa sổ framebuffer của simulator vào một khung thiết bị trong IDE.
Đây là runtime duy nhất của sản phẩm; `.vxp`, VXPEmu và MRE không thuộc
VQEAFEngine.

## Thiết bị và canvas

- Profile cố định `violet` — **Redmi Note 7 Pro**, canvas **720×1560**.
- `qeaf-sim` **không** hỗ trợ canvas landscape 1560×720. Sample
  `gamepad-landscape-qeapp-native` phải test bằng `qeaf-run-host` của
  LinuxViolet hoặc trên máy thật; host simulator vẫn là nguồn kiểm portrait.
- Cửa sổ máy ảo luôn ở hướng dọc; `set_orientation()` chỉ còn để tương thích
  với lời gọi cũ và không xoay thiết bị.
- Khung máy ảo cao khoảng 78% chiều cao khả dụng của desktop và rộng tối đa 25%
  chiều rộng, đặt sát mép phải; ảnh nền được raster ở `devicePixelRatio` của
  monitor nên không bị mờ khi cửa sổ nhỏ hơn canvas.

## Chạy máy ảo

Trong IDE, chọn **Run Máy ảo VQEAF** ở thanh build của dự án QEAPP. Mục tiêu này
build `.vqg` bản release trước, sau đó mở simulator với gói vừa tạo. Nút play
trong cửa sổ máy ảo chạy lại hoặc dừng ứng dụng hiện tại.

Lệnh SDK tương đương:

```powershell
# Bản cài: simulator đóng gói sẵn
& "C:\Program Files\VQEAFEngine\build\qeapp-simulator\qeaf-sim.exe" `
    "D:\Projects\Demo\build\releases\demo.vqg" --device violet --ui

# Bản mã nguồn: SDK tự dựng simulator nếu có mã nguồn, không thì dùng bản có sẵn
python sdk\cli\qeaf.py simulate `
    "D:\Projects\Demo\build\releases\demo.vqg" --device violet --ui
```

> **Simulator dựng từ mã nguồn trong kho này** (`sdk/simulator/win32/`): bản
> port Windows của runtime LinuxViolet, hỗ trợ **ABI v2..v9** và giữ nguyên
> CLI, báo cáo, `--ui`/`--fb`/`--panel-fb`/`--touches`/`--keys` của
> `qeaf-sim` cũ. `qeaf.py simulate` dùng zig dựng lại
> `build/qeapp-simulator/qeaf-sim.exe` khi binary thiếu hoặc cũ hơn nguồn, rồi
> nâng trần module arena lên 256 MiB bằng `sdk/tools/sim_arena_bound.py`. Nếu mã
> nguồn vắng mặt (payload IDE đã cài) nhưng còn `qeaf-sim.exe`, SDK in cảnh
> báo ra **stderr** và dùng bản có sẵn; thiếu cả hai thì báo lỗi rõ ràng thay
> vì `FileNotFound` khó hiểu.
> Binary kèm sẵn là **ABI v9** (chọn bảng theo `abi_version` của module):
> package v6, v7, v8 và v9 (x86_64) chạy headless trên simulator; gói arm64
> chạy bằng LinuxViolet `qeaf-run-host`/thiết bị. Socket ABI v9 trên simulator
> dùng Winsock thật nên `connect` tới cổng đóng có thể chậm ~2 s.

`--ui` là bắt buộc: chỉ ở chế độ này simulator mới tạo cửa sổ framebuffer nhúng
được. Gói QEAPP `format_version` 1 không chạy trên máy ảo host; IDE báo lỗi và
gợi ý dùng **Build/Validate** hoặc tạo dự án QEAPP native.

Simulator là công cụ **x86_64**: đưa gói `arm64` vào sẽ báo
`host simulator executes x86_64 modules only`. Gói arm64 được kiểm bằng
`qeaf validate` và bằng cách chạy trên thiết bị thật — xem
[Mục tiêu build arm64](ARM64.md).

## Chụp màn hình thiết bị không cần cửa sổ

`qeaf simulate` chạy headless, in pixel hash, và có thể ghi **ảnh panel thật**
của thiết bị. Nhờ vậy kiểm tra giao diện trên CI hoặc trên máy không có màn
hình mà không cần mở cửa sổ:

```powershell
python sdk\cli\qeaf.py simulate "...\demo.vqg" --screenshot out.png
python sdk\cli\qeaf.py simulate "...\demo.vqg" --screenshot out.bmp
```

Ảnh có kích thước **panel** (1080×2340 với `violet`), không phải canvas
720×1560. Đuôi tệp quyết định định dạng: `.png` hoặc `.bmp`. Không truyền
`--device` thì CLI tự chọn profile đầu tiên, vì simulator chỉ ghi scanout khi
có `--device` — thiếu cờ đó trước đây cho ra tệp rỗng mà không báo lỗi.

## Framebuffer thô và toạ độ chạm

`qeaf simulate --screenshot` ghi ảnh **panel** để xem bố cục. Khi cần
framebuffer **canvas** để assert pixel/màu, chạy simulator trực tiếp:

```powershell
.\build\qeapp-simulator\qeaf-sim.exe "...\demo.vqg" --device violet --fb out.raw
```

`--fb` ghi XRGB8888 canvas 720×1560 theo thứ tự byte **B, G, R, X**. `--panel-fb`
ghi scanout panel 1080×2340. Không dùng `--screenshot` để kiểm kênh màu: đường
đó ghi B,G,R vào PNG RGB và làm sai màu.

`--touches` của `qeaf-sim` nhận **toạ độ panel 1080×2340**, rồi tự quy về canvas
qua `panel_scale.c`. App `on_input()` chỉ thấy **canvas 720×1560**. Panel của
profile `violet` là 1.5× canvas, nên một điểm canvas `(560, 1300)` tương ứng
panel `(840, 1950)`. Trường thứ tư tuỳ chọn là pointer id (0..255, mặc định 0)
để script nhiều ngón cùng lúc; `code` của sự kiện touch chính là pointer id:

```powershell
& "...\qeaf-sim.exe" "...\demo.vqg" --device violet --touches "840,1950,1"
& "...\qeaf-sim.exe" "...\demo.vqg" --device violet `
  --touches "300,900,1,1;780,900,1,2;900,900,1,2;900,900,0,2;300,900,0,1"
```

Xem [MULTITOUCH.md](MULTITOUCH.md) cho thư viện nhận diện đa chạm.

Hai toạ độ này không thay thế nhau được. Nếu chạm bằng số canvas cho `qeaf-sim`,
điểm rơi vào nửa trên màn hình và `on_input` không bao giờ thấy vùng chuyển trang.

## Cửa sổ máy ảo

Cửa sổ không có thanh tiêu đề và không có dòng chữ quanh thiết bị. Một khung
**QPainter** bao quanh màn hình: thân máy bo tròn có gradient nhẹ, viền sáng 1 px
và bóng lõm quanh mặt kính. Khung vẽ trong phần đệm `FRAME_PAD` (12 px) quanh
màn hình, vì cửa sổ `qeaf-sim` là cửa sổ con native nên Qt không vẽ đè lên nó
được; phần kính giữ đúng `SCREEN_W x SCREEN_H`, không co giãn. Thanh công cụ dọc
bên phải gồm:

| Nút | Tác dụng |
| --- | --- |
| Chạy / dừng | Chạy lại hoặc dừng QEAPP đang mở |
| Nạp `.vqg` | Chọn một gói khác và nạp vào máy ảo |
| Chụp màn hình | Lưu PNG vào `Pictures\Máy ảo VQEAF` |
| Mở thư mục | Mở thư mục ảnh/video đã chụp |
| Quay video | Ghi 10 FPS rồi mã hoá MP4 bằng ffmpeg |
| Toàn màn hình | Phóng toàn màn hình / trở lại |

## Nhúng framebuffer và chạm

Sau khi tiến trình `qeaf-sim` chạy, IDE dò cửa sổ chính của nó
(`native_window.find_main_window(pid)`) rồi nhúng vào khung thiết bị bằng
`SetParent`, và giữ kích thước client khớp với canvas 720×1560 đã thu nhỏ.
IDE thử lại mỗi 300 ms, tối đa 50 lần; hết lượt, thanh trạng thái báo
`Không tìm thấy cửa sổ Máy ảo VQEAF`.

Chạm chuột trên khung thiết bị được chuyển thành sự kiện chuột trái của
simulator bằng `PostMessage(WM_LBUTTONDOWN/WM_LBUTTONUP)` tại toạ độ client đã
nhân `devicePixelRatio` (`vqeaf_touch.send_touch`). Vì vậy kéo, vuốt và bấm đa
điểm trên màn hình IDE tác động đúng vào ứng dụng đang chạy trong máy ảo.

## QEAF OS trên màn hình máy ảo

Trước khi cửa sổ simulator được nhúng, khung thiết bị hiển thị shell VQE của
LinuxViolet (giao diện chính hiện tại, `tools/shell-vq/*`) đóng gói trong
`app_overlay/os_assets` (ảnh PNG gốc 720×1560, chuyển từ ảnh render
`out/vqg-demo/shell-*.ppm` của `tools/shell/preview.sh`):

1. Màn hình khoá (`lock`) — chạm để mở khoá. ROM không có hoạt cảnh khởi động
   nên shell vào thẳng màn hình khoá.
2. Home (`home`): thanh tìm kiếm mở ngăn ứng dụng (`apps`); ô cuối của dock mở
   `settings`; chạm icon trên lưới (4 cột × 2 hàng dưới ba widget) chạy
   `.vqg`; vuốt lên từ dock mở ngăn ứng dụng; vuốt xuống từ thanh trạng thái
   mở trung tâm điều khiển (`control`).
3. Ngăn ứng dụng (`apps`, 4 cột): chạm icon chạy `.vqg` thật đi kèm
   (`hello`, `inputprobe`, `layout`, `probe`, `weight`, `hello-x86_64`); vuốt
   xuống trả về Home.
4. Trung tâm điều khiển (`control`): bánh răng hoặc nút **Cài đặt** mở
   `settings`; vòng tròn/nút **Gần đây** mở `recents`; nút **Nguồn** mở `power`;
   chạm chỗ khác hoặc vuốt lên đóng về Home.
5. Các trang `recents`, `settings`, `power`: chạm để về Home (như BACK của shell).

Toạ độ chạm của shell được quy đổi về canvas 720×1560 trước khi so với vùng
icon, nên bố cục đúng ở mọi kích thước cửa sổ. Vùng chạm suy trực tiếp từ
`tools/shell-vq/screens_home.c` và `screens_system.c` (`SDP(n) = 2n`,
`vq_hw(v) = vq_hh(v) = v*720/390`) rồi nhân 2/3 — shell vẽ ở 1080×2340. Ảnh
render host có ba widget (thời tiết, lịch, đồng hồ) nên trang 0 chỉ còn hai
hàng icon và thanh tìm kiếm nằm chồng lên mép dưới hàng 2; shell vẽ thanh tìm
kiếm sau nên nó nhận chạm trước (đúng thứ tự node của shell).

## Ảnh và video

- Ảnh chụp và video nằm trong `Pictures\Máy ảo VQEAF`
  (`<Tên thiết bị>-<yyyyMMdd-HHmmss>.png|.mp4`).
- Quay video ghi từng khung 100 ms vào thư mục tạm rồi mã hoá
  `libx264 -pix_fmt yuv420p`; cần `ffmpeg` (đóng gói sẵn hoặc có trong `PATH`).
  Thiếu ffmpeg, IDE báo `Không tìm thấy ffmpeg để quay video` và không tạo tệp.
- Video chỉ quay được khi framebuffer đã nhúng; nếu chưa chạy QEAPP, IDE báo
  `Hãy chạy QEAPP trước khi quay`.

## Đồng bộ với Thiết kế UI

Khi máy ảo đang chạy đúng dự án đang mở, mỗi lần designer tự lưu
`design/ui.json` + `src/ui_design.c/h`, IDE chờ 250 ms rồi dừng simulator,
build lại `.vqg` và mở lại máy ảo. Chi tiết luồng và giới hạn ở
[Thiết kế giao diện QEAPP](UI_DESIGNER.md#đồng-bộ-thời-gian-thực).

## Xử lý sự cố

| Hiện tượng | Nguyên nhân thường gặp |
| --- | --- |
| `Không tìm thấy cửa sổ Máy ảo VQEAF` | Thiếu `--ui`, simulator thoát sớm, hoặc cửa sổ không xuất hiện trong 15 s |
| `Không tìm thấy ffmpeg để quay video` | `ffmpeg.exe` không có trong bản cài và không có trong `PATH` |
| `Máy ảo đã đóng (mã …)` | Ứng dụng thoát hoặc simulator bị dừng; xem log console của dự án |
| Cửa sổ trắng/đen, không có giao diện | Gói `.vqg` sai ABI hoặc thiếu tài nguyên; chạy **Validate .vqg** |

## Tệp liên quan

- `product/vqeafengine/app_overlay/vqeaf_vm_window.py` — khung thiết bị, shell
  QEAF OS, công cụ chụp/quay.
- `product/vqeafengine/app_overlay/vqeaf_touch.py` — cầu chạm Win32.
- `product/vqeafengine/app_overlay/os_assets/` — 7 màn hình shell VQE
  LinuxViolet (`apps`, `control`, `home`, `lock`, `power`, `recents`,
  `settings`) và các `.vqg` mẫu. `prepare_app.py` chặn mọi ảnh không phải PNG
  720×1560 và đối chiếu danh sách đã stage với `OS_SCREENS`.
- `app/native_window.py` — tìm, nhúng và căn cửa sổ simulator.
- `app/qeapp_runner.py` — build, chạy và tải lại máy ảo.
