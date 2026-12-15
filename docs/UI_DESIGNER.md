# Thiết kế giao diện QEAPP

Trang **Thiết kế UI** là trình kéo-thả trực tiếp cho giao diện QEAPP native.
Mở bằng tab cạnh mã nguồn trong dự án QEAPP hoặc `Ctrl+Shift+D`.

## Toạ độ và tỉ lệ màn hình

- Màn hình thiết kế dùng toạ độ logic, mặc định 360×780.
- Canvas runtime QEAPP luôn là 720×1560.
- Khi tỉ lệ thiết kế khác 720:1560, model dùng **một hệ số thu phóng chung**
  `min(720/width, 1560/height)`, căn giữa theo cả hai trục và tô nền màn hình
  cho phần letterbox. Không kéo giãn riêng trục X/Y, nên hình tròn, bo góc và
  chữ không bị méo.
- Preset có sẵn: 9:19.5, 9:16, 9:21, 3:4, 4:3, 1:1, 16:9, iPad 5:3 (800×480)
  và QEAF gốc 720×1560.
- Đổi kích thước hoặc xoay ngang/dọc sẽ co giãn bố cục nếu bật
  **Co giãn bố cục khi đổi tỉ lệ** (mặc định bật). Tắt để giữ kích thước tuyệt đối.

## Thao tác

- Kéo thành phần từ cột trái vào canvas; thả để đặt tâm thành phần tại con trỏ.
- Kéo thân để di chuyển, kéo tay nắm góc dưới-phải để đổi kích thước.
- Giữ `Shift` khi kéo cạnh để giữ tỉ lệ; giữ `Alt` để tắt bắt dính lưới.
- Phím mũi tên dịch 1 px, `Shift` + mũi tên dịch 8 px; `Delete` để xoá.
- Nút lưới, zoom, “Vừa khung” nằm trên thanh thiết bị.
- Danh sách **Lớp** chọn theo thứ tự vẽ; panel phải sửa thuộc tính, nhân bản, xoá.
- `Ctrl+Z` / `Ctrl+Y` hoàn tác, làm lại.
- Nút **Mẫu di động** (biểu tượng đũa thần) tạo nhanh một màn hình Settings
  theo giao diện di động, gồm nav bar, search, các nhóm list row,
  tab bar và home indicator. Thao tác này thay thế thành phần đang có sau khi
  xác nhận và vẫn hoàn tác được bằng `Ctrl+Z`.

## Chọn font cho ứng dụng

Header có combo **Font**, liệt kê sáu family trong `fonts/font_catalog.json`.
Mặc định cho dự án mới là **Roboto**. Chọn xong là áp ngay cho preview và ghi
vào ba nơi:

| Nơi | Nội dung |
|---|---|
| `design/ui.json` | `"font": "kanit"` |
| `manifest.json` | `"font": "kanit"` (trường SDK đọc khi build) |
| `src/ui_design.h` | `#define VQEAF_DESIGN_FONT "kanit"` |

Combo ghi `manifest.json` ngay khi chọn (không đợi autosave) để build lại là
đúng font. Nếu máy ảo đang chạy dự án đó, live sync build lại `.qeapp` và nạp
lại, nên thấy đổi font thật trong máy ảo sau ~250 ms cộng thời gian build.

Font IDE (menu **Cài đặt → Font giao diện**) là chuyện khác, không ảnh hưởng
font ứng dụng. Chi tiết danh mục: `docs/FONTS.md`.

## Lưu và sinh mã

- Tự lưu sau 600 ms kể từ thay đổi cuối vào `design/ui.json`.
- Nút **Lưu & sinh C** (hoặc đóng tab/dự án) ghi thêm:
  - `src/ui_design.c`
  - `src/ui_design.h`
- Nút **Xem ở khung runtime 720×1560** mô phỏng đúng vùng letterbox trước khi chạy.
- Mã sinh ra vẽ nền toàn canvas 720×1560, sau đó vẽ màn hình đã căn giữa.

### Run trong máy ảo = đúng thiết kế này

`template_qeapp_native/src/main.c` **không** vẽ màn hình mẫu nào cả. Nó chỉ gọi
`vqeaf_design_draw()`, nên khung trong máy ảo chính là `design/ui.json` đã được
biên dịch thành `src/ui_design.c`. Sửa thiết kế rồi build lại là khung đổi theo;
không có bản vẽ tay nào có thể lệch với canvas.

```c
#include "ui_design.h"

static void redraw(void) { vqeaf_design_draw(g_app.api, g_app.screen); }
```

`on_input()` vẽ lại sau mỗi lần chạm: canvas là immediate-mode, không có
callback redraw, và framebuffer không giữ gì giữa các lần gọi. Chạm nửa dưới
canvas (`y >= 1040`) để chuyển màn hình — nửa trái lùi, nửa phải tiến, quay vòng
theo `vqeaf_design_screen_count()`. Manifest của template phải có
`input.receive`, nếu không runtime không gọi `on_input` và chạm không có tác dụng.

### Ba chi tiết dễ làm khung bị lệch

- **Cỡ chữ**: `size_px` trong `design/ui.json` là em size giống
  `QFont::setPixelSize()`. Engine nhân với `height/units_per_em` của chính face
  (khoảng 1,25) trước khi rasterise; dùng thẳng số đó sẽ nhỏ hơn bản xem trước 20%.
- **Căn dọc**: căn theo `metrics.height` (đã đo) chứ không theo `size`, vì hai
  giá trị này khác nhau.
- **Lề chữ**: designer chừa 8 px theo toạ độ logic (360 rộng), nên mã sinh ra
  phải nhân lề đó với tỉ lệ màn hình. In cứng `8` sẽ lệch trái đúng 8 px trên
  canvas 720.

Kiểm chứng cả ba bằng một lệnh:
`python sdk\cli\qeaf.py simulate <pkg> --device violet --screenshot out.png`
rồi so ảnh panel với khung xem trước của designer. Trong repo,
`product/vqeafengine/test_ui_design.py` khoá các tính chất này bằng test.

`int vqeaf_design_screen_count(void)` và
`const char *vqeaf_design_screen_name(int)` cho phép chuyển màn hình.
Lưu ý: `names[]` là bảng con trỏ trong `.rodata`, nên linker QEN phải phân giải
relocation PC-relative theo địa chỉ image chứ không theo offset blob — xem
`product/vqeafengine/patch_sdk_qenlink.py`.

## Đồng bộ thời gian thực

VQEAFEngine giữ hai lớp xem trước luôn khớp với canvas thiết kế:

- **Trong IDE**: khung **XEM TRỰC TIẾP** trong panel thuộc tính và cửa sổ
  **Xem ở khung runtime 720×1560** vẽ lại ngay khi kéo/thay đổi thành phần,
  kể cả trong lúc kéo (`geometryLive`). Không cần nhấn Lưu.
- **Trong Máy ảo VQEAF**: sau khi tự lưu xong (`design/ui.json` +
  `src/ui_design.c/h`), IDE chờ thêm 250 ms rồi dừng simulator đang chạy,
  build lại `.qeapp` và mở lại đúng cửa sổ máy ảo đang dùng. Thanh trạng thái
  của designer báo `đã đồng bộ máy ảo · <tên màn hình>`.

Chi tiết khung máy ảo, cầu chạm và giới hạn của simulator ở [Máy ảo VQEAF](VM.md).

Đây là hot-reload trung thực của QEAPP native: giao diện được biên dịch vào
module `.qen`, nên máy ảo không thể đổi mã mà không build lại. Vì vậy luồng này
chỉ kích hoạt khi máy ảo đang chạy đúng dự án đang thiết kế; nếu bạn đã dừng
máy ảo, thay đổi thiết kế chỉ cập nhật bản xem trước trong IDE.

Kiểm chứng luồng này bằng harness:

```powershell
$env:VQEAFENGINE_LIVE_SYNC_HARNESS = "1"
python product\vqeafengine\verify.py
```

PASS khi in `LIVE_SYNC_OK embedded_preview=1 runtime_dialog=1 vm_reload=1 stopped_vm_guard=1`.

## Phạm vi thành phần

Bảng thành phần chia hai nhóm, **20 thành phần**, trong đó **8** thuộc nhóm di
động. Danh sách đầy đủ kèm từng trường, kiểu và giá trị mặc định nằm ở
[COMPONENTS.md](COMPONENTS.md) — tài liệu đó sinh tự động từ registry nên không
thể lệch; mục này chỉ tóm tắt.

- **DI ĐỘNG (8)**: `NavigationBar`, `ActionBar`, `SearchBar`,
  `SectionHeader`, `ListRow`, `CartButton`, `TabBar`, `HomeIndicator`.
- **Cơ bản (12)**: `AppBar`, `Label`, `Button`, `TextBox`, `Card`, `Slider`,
  `CheckBox`, `Switch`, `Progress`, `Image`, `Divider`, `Spacer`.

Nhóm DI ĐỘNG bám theo ngôn ngữ thị giác của ứng dụng di động: nền nhóm `#F2F2F7`,
card trắng, xanh `#007AFF`, công tắc xanh `#34C759`, đường chia `#D1D1D6`,
badge icon bo tròn, mũi tên chuyển trang và tab bar có chỉ báo. Mỗi thành phần
đều có thuộc tính riêng trong panel phải (badge, màu icon, công tắc, mũi tên,
đường chia, số tab đang chọn…).

**`StatusBar` đã bị tắt.** Hệ điều hành LinuxViolet vẽ thanh trạng thái và
cho ứng dụng/game ẩn hoặc hiện nó như trên Android, nên designer không còn
thành phần `StatusBar`. Thiết kế cũ chứa thành phần này sẽ bị bỏ khi mở.
Dải **24 px** ở đầu màn hình vẫn được chừa cho thanh của hệ điều hành
(`STATUS_BAR_HEIGHT`), và các khối vẫn xếp nội dung dưới dải đó.

Giá trị mặc định dùng chữ ASCII (`Settings`, `Wi-Fi`, `General|Display|Sound|Privacy`)
để chắc chắn hiển thị trên font runtime QEAF. Người dùng vẫn có thể nhập chữ
khác nếu font của thiết bị/máy ảo hỗ trợ. Tên mặc định không kèm tiền tố riêng
(ví dụ `NavigationBar`, `ListRow2`); khóa kỹ thuật trong JSON dùng
đúng các tên này.

Hai thành phần riêng của mẫu Danh sách sản phẩm:

- **`Image`** — bốn kiểu hoa văn (chuyển sắc ngang/dọc, sọc chéo, chấm lưới).
  ABI không có bộ giải mã ảnh nên ảnh được sinh bằng RGB565 rồi blit từng hàng.
- **`CartButton`** — badge đếm lấy từ mảng trạng thái của module, không từ thiết
  kế; có hai dạng `compact`/`labelled`.

### THƯ VIỆN KHỐI

Dưới bảng thành phần là mục **THƯ VIỆN KHỐI** — **7 khối dựng sẵn** chia 5
nhóm (`List`, `Detail`, `Compose`, `Feedback`, `Chrome`). Nháy đúp hoặc bấm
*Chèn khối vào màn hình* để chèn; khối được đặt dưới thành phần thấp nhất đang
có, và `Ctrl+Z` hoàn tác cả khối trong một bước.

Khối là **công thức**, không phải loại thành phần mới: chèn xong nó thành các
thành phần thường, chọn/sửa/xoá từng cái được. Không có node group, vì model
QEAPP là phẳng — một group thật sẽ cần thêm model, generator, canvas, inspector
và undo cùng lúc.

Designer xuất C thuần trên `qeaf_api_v6`; không phụ thuộc LVGL, MRE hay VXP.
Đây là bộ thành phần giao diện, không thay đổi core/API/SDK của QEAF.

Toàn bộ IDE chỉ dùng dark theme thống nhất (Fusion + QSS). Màu nền màn hình, màu
thành phần và màu chữ trong canvas/runtime preview lấy trực tiếp từ
`design/ui.json`; theme IDE không ghi đè thiết kế của nhà phát triển.
