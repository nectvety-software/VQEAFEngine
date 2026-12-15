# Font trong VQEAFEngine

Có **hai** nơi dùng font, không được lẫn:

| Nơi | Font | Ai quản lý |
| --- | --- | --- |
| Giao diện IDE (VQEAFEngine) | font hệ thống hoặc family trong danh mục | `app/font_manager.py` + `QSettings` khóa `ui/font_family` |
| Ứng dụng QEAPP (trong Máy ảo và trong preview thiết kế) | family chọn theo từng dự án | `fonts/font_catalog.json` → `manifest.json` cho IDE/thiết kế và SDK validation; **OS không đọc `manifest.font`** |

> **LinuxViolet hiện không dùng `manifest.font`.** `qeaf_host.c` vẽ chữ bằng
> bảng `font8x8` ASCII (scale theo kích thước), không mở TTF. `qeaf-sim` cũng
> bỏ qua trường này. Vì vậy đổi `manifest.font` chỉ đổi preview/validation của
> IDE, không đổi font trên máy. App muốn có TTF phải tự mang font và tự render
> (ví dụ VQGraphies), hoặc chấp nhận face 8×8 của runtime. Xem
> [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

Font của IDE **không** ảnh hưởng tới chữ bên trong ứng dụng QEAPP. Muốn đổi chữ
của ứng dụng thì đổi font của **dự án**, không phải font của IDE.

## Nguồn sự thật duy nhất: `fonts/font_catalog.json`

```json
{
  "version": 1,
  "default": "roboto",
  "families": [
    {
      "id": "kanit",
      "label": "Kanit",
      "regular": "Kanit/Kanit-Regular.ttf",
      "semibold": "Kanit/Kanit-SemiBold.ttf",
      "bold": "Kanit/Kanit-Bold.ttf",
      "license": "Kanit/OFL.txt",
      "use": "Hình học, đậm chất Thái. Hợp tiêu đề và nhãn nút.",
      "roles": ["title", "button", "badge"]
    }
  ]
}
```

Hai nơi đọc cùng file này và **phải khớp**:

1. `app/font_manager.py` — IDE và preview thiết kế.
2. `sdk/cli/qeaf.py` — `KNOWN_FONTS` + `validate_manifest`, chặn font sai khi
   build/validate.

LinuxViolet **không đọc** `manifest.font`; runtime chỉ vẽ face 8×8 ASCII.
`fonts/` trong `.vqea` được installer chép vào app dir nhưng `qeaf-run` không
tự dùng. Vì vậy host và thiết bị đều không phải nguồn kiểm font theo
`manifest.font`; chỉ IDE/designer và app tự render TTF mới đổi được chữ.

Đổi `id` là thay đổi phá vỡ tương thích: gói `.qeapp` đã phát hành sẽ mất font.
Thêm family mới thì **thêm**, không sửa id cũ.

## Sáu family được đóng gói

| id | Nhãn | Mặt chữ | Vai trò |
| --- | --- | --- | --- |
| `google-sans-flex` | Google Sans Flex | Regular / SemiBold / Bold | Material 3, thân/title/appbar/button |
| `roboto` | Roboto | Regular / SemiBold / Bold | **mặc định**, thân/tiêu đề/appbar/nút, danh sách, bảng dữ liệu, caption |
| `ubuntu` | Ubuntu | Regular / Bold | tương thích gói cũ (không có SemiBold riêng) |
| `kanit` | Kanit | Regular / SemiBold / Bold | tiêu đề, nhãn nút, badge |
| `prompt` | Prompt | Regular / SemiBold / Bold | nội dung dài, phụ đề |
| `bitcount-single` | Bitcount Single | Regular / SemiBold / Bold | **chỉ** tiêu đề/trang trí; dưới 20 px rất khó đọc |

17 mặt chữ + 6 tệp giấy phép (`OFL.txt`, riêng Ubuntu là `UFL.txt`).

## Chọn font cho dự án

### Trong UI Designer

Header của designer có combo **Font**. Chọn family → ghi ngay vào ba chỗ:

```
design/ui.json      → "font": "kanit"
manifest.json       → "font": "kanit"
src/ui_design.h     → #define VQEAF_DESIGN_FONT "kanit"
```

Preview canvas đổi font ngay lập tức (không cần lưu). Nếu máy ảo đang chạy đúng
dự án đó, live sync sẽ build lại `.qeapp` và nạp lại. Lưu ý: cả `qeaf-sim` và
LinuxViolet hiện chưa render theo `manifest.font`, nên khung máy ảo/thiết bị có
thể vẫn dùng face 8×8 mặc định dù designer đã đổi; chỉ preview/IDE và app tự
render TTF mới đổi được chữ. Xem [OS_ALIGNMENT.md](OS_ALIGNMENT.md).

### Bằng tay

Thêm một dòng vào `manifest.json`:

```json
{ "font": "kanit" }
```

Bỏ trống hoặc `null` → dự án dùng mặc định `roboto` trong IDE/design. SDK chỉ
kiểm tra khi manifest có trường `font`; id lạ bị **Python SDK** từ chối khi
build/validate:

```text
ERROR: font must be one of: roboto, google-sans-flex, ubuntu, kanit, prompt, bitcount-single
```

Không dựa vào fallback im lặng: gói có font sai không được build.

## Kiểm chứng

```powershell
# IDE thấy đủ 6 family, không thiếu mặt chữ nào
$env:QT_QPA_PLATFORM = "offscreen"
& ".venv\Scripts\python.exe" -c "import sys; sys.path.insert(0, r'app');
from PySide6.QtWidgets import QApplication; app = QApplication([]);
from font_manager import load_bundled_fonts; print(load_bundled_fonts())"

# SDK: build một gói với font hợp lệ rồi validate
$py = ".\.venv\Scripts\python.exe"
$d = "tmp\font-proof\kanit"
if (Test-Path $d) { cmd /c rmdir /s /q $d }
& $py sdk\cli\qeaf.py create $d --native --arch x86_64 `
    --id org.example.fontkanit --package-name font-kanit
# thêm "font": "kanit" vào $d\manifest.json
& $py sdk\cli\qeaf.py build $d --config release
& $py sdk\cli\qeaf.py validate "$d\build\releases\font-kanit.qeapp"
& $py sdk\cli\qeaf.py simulate "$d\build\releases\font-kanit.qeapp" `
    --device violet --screenshot tmp\font-kanit.png
```

Kết quả mong đợi: `missing = []`, `ids` có đủ 6, build/validate OK, ảnh mở
được. **Trên host `qeaf-sim`, đổi font không đổi `framebuffer ... hash`** — đã
kiểm với `kanit` và `bitcount-single` (cùng hash). Đây là giới hạn của runtime
host, không phải bằng chứng font đã áp dụng; font render thật phải kiểm trên
thiết bị/runtime hỗ trợ. Font sai bị `qeaf.py build/validate` từ chối với
`font must be one of: …`.

## Đường dẫn tìm font

`font_roots()` tìm theo thứ tự:

1. `app/resources/fonts` — bản đóng gói (`_MEIPASS/resources`);
2. `<engine>/fonts` — chạy từ mã nguồn;
3. `<thư mục VQEAFEngine.exe>/fonts` — bản cài đặt.

`product/vqeafengine/prepare_app.py` gọi `stage_fonts()` để chép đúng danh mục
vào `resources/fonts`, giữ cấu trúc thư mục và giấy phép. Không cần cài font vào
Windows.

## Font của IDE

`app/main.py` gọi `load_bundled_fonts()` sau khi tạo `QApplication` rồi áp
`QSettings["ui/font_family"]` trước khi dựng `MainWindow`. Menu
**Cài đặt → Font giao diện** có **Theo hệ thống** (mặc định) và sáu family.
Đổi font IDE không làm đổi font ứng dụng QEAPP.

## Giấy phép

Tệp giấy phép nằm cạnh font trong `resources/fonts/<family>/`. Không xóa hoặc đổi
tên khi phân phối lại.
