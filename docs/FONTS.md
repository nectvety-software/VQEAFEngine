# Font trong VQEAFEngine

> **Quy tắc font mới (2026-12-20) — bắt buộc cho AI Agent và mọi thiết kế UI:**
> mặc định dùng **font outline/TrueType** (Roboto, Be Vietnam Pro, Inter,
> Ubuntu, Google Sans Flex, ...) cho giao diện ứng dụng. **Không dùng font
> pixel/bitmap/dot-matrix/8×8/8×16 khi thiết kế**, kể cả face 8×8 mặc định của
> runtime hay `bitcount-single`, **trừ khi nhà phát triển yêu cầu rõ ràng**
> (khi đó ghi phạm vi ngoại lệ vào README/changelog app). Chỉ đổi
> `manifest.font` **không** đủ vì runtime không đọc trường này; app phải thực
> sự render outline qua `org.vqeafengine.fonts` (`qeaf_fonts.h`,
> [FONTS_LIBRARY.md](FONTS_LIBRARY.md)) hoặc VQGraphies. **UI cũng phải theo
> cài đặt font của OS LinuxViolet:** app QEAF chỉ nhận cỡ chữ qua
> `qeaf_font_scale_percent()` (ABI v8, kẹp 85–150, v6/v7 trả 100) và nhân mọi
> cỡ chữ theo giá trị đó; `font_family`/`font_weight`/`font_italic` là cài đặt
> native OS, chưa có trong ABI v8/v9. Prompt đầy đủ:
> [`ai/prompts/font-no-pixel-prompt.md`](../ai/prompts/font-no-pixel-prompt.md);
> rule rút gọn cho skill: `.agents/skills/qeafengine-agent/references/font-rule.md`;
> nguồn sự thật cài đặt OS: `D:\os-system\LinuxViolet\docs\fonts.md`.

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

Muốn chữ thật (15 family, 3 weight, tiếng Việt và Cuneiform, tự raster hoá)
ngay trong app mà không phụ thuộc `manifest.font`: dùng thư viện
`org.vqeafengine.fonts` — [FONTS_LIBRARY.md](FONTS_LIBRARY.md). Thư viện đó là
ngoại lệ có chủ ý của quy tắc "không nhúng font": dữ liệu glyph trích từ chính
các TTF trong `fonts/`.

Font của IDE **không** ảnh hưởng tới chữ bên trong ứng dụng QEAPP. Muốn đổi chữ
của ứng dụng thì đổi font của **dự án**, không phải font của IDE.

## Cài đặt font của OS LinuxViolet (nguồn: `LinuxViolet/docs/fonts.md`)

Cài đặt → Hiển thị → **Tùy chỉnh hiển thị** và Cài đặt → Trợ năng → **Kích
thước chữ** ghi vào `/opt/state/`:

| File | Giá trị | Mặc định | Ý nghĩa |
| --- | --- | --- | --- |
| `font_family` | `0..3` | `0` Roboto | Roboto / Montserrat / Ubuntu / DejaVu Mono |
| `font_scale` | `70..200`, preset `85/100/115/130/150` | `100` | Cỡ chữ toàn hệ thống |
| `font_weight` | `0..2` | `0` | Chuẩn / Đậm vừa / Đậm (synthetic ink) |
| `font_italic` | `0/1` | `0` | Chữ nghiêng (synthetic shear ~22%) |
| `display_scale` | `85..130`, preset `100/110/120` | `100` | Zoom bố cục chỉ của shell, không phải cỡ chữ app |

- **App native OS (nova-ui/shell VQE):** `nv_text`/`nv_textw`/`shell_font` tự
  áp dụng cả bốn cài đặt family/scale/weight/italic; app truyền cỡ `s` gốc và
  không tự nhân thêm hay áp `display_scale`.
- **App QEAF:** ABI v8 chỉ ánh xạ **cỡ chữ**: `qeaf_font_scale_percent(api)`
  đọc `/opt/state/font_scale`, kẹp **85–150**, mặc định 100 (v6/v7 cũng trả
  100). Đọc một lần lúc khởi động, nhân mọi cỡ chữ theo
  `qeaf_fonts_scaled_size()`/`fonts::scaled_size`; đổi cài đặt có hiệu lực ở
  lần chạy app sau.
- **Chưa có API QEAF cho `font_family`/`font_weight`/`font_italic`** trong ABI
  v8/v9: `.qeapp` không đọc trực tiếp `/opt/state/font_*`, không tuyên bố đã
  theo family/weight/italic của OS; font UI vẫn do app chọn theo thiết kế
  (outline/TrueType, không pixel font).
- “Đặt lại mặc định” xoá `font_family`/`font_weight`/`font_italic` và trả
  `font_scale` về 100%; `display_scale` của shell không bị đặt lại.

## Nguồn sự thật duy nhất: `fonts/font_catalog.json`

```json
{
  "version": 1,
  "default": "ubuntu",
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

## 15 family được đóng gói

`ubuntu` là **mặc định của dự án** (IDE, trình thiết kế, template, manifest
mới). Ubuntu thiếu phần lớn glyph tiếng Việt có dấu nên preview/thiết kế nên
đặt `fallback` sang `roboto` khi cần hiển thị tiếng Việt đầy đủ.

| id | Nhãn | Mặt chữ | Vai trò / ghi chú |
| --- | --- | --- | --- |
| `google-sans-flex` | Google Sans Flex | Regular / SemiBold / Bold | Material 3, thân/title/appbar/button |
| `roboto` | Roboto | Regular / SemiBold / Bold | **fallback mặc định**, thân/tiêu đề/appbar/nút, danh sách, bảng dữ liệu, caption |
| `ubuntu` | Ubuntu | Regular / SemiBold (= Bold) / Bold | **mặc định của dự án**; thiếu nhiều glyph tiếng Việt |
| `kanit` | Kanit | Regular / SemiBold / Bold | tiêu đề, nhãn nút, badge |
| `prompt` | Prompt | Regular / SemiBold / Bold | nội dung dài, phụ đề |
| `bitcount-single` | Bitcount Single | Regular / SemiBold / Bold | **pixel-style, không dùng cho UI mặc định**; chỉ tiêu đề/trang trí khi developer yêu cầu tường minh; dưới 20 px rất khó đọc |
| `montserrat` | Montserrat | Regular / SemiBold / Bold | sans hình học, tiêu đề/thương hiệu |
| `tiktok-sans` | TikTok Sans | Regular / SemiBold / Bold | sans hiện đại, tiêu đề/nút |
| `noto-sans-cuneiform` | Noto Sans Cuneiform | Regular (cả 3 weight) | chữ hình nêm `U+12000..U+1254F`; không có tiếng Việt |
| `be-vietnam-pro` | Be Vietnam Pro | Regular / SemiBold / Bold | thiết kế cho tiếng Việt |
| `inter` | Inter | Regular / SemiBold / Bold | giao diện màn hình, số liệu |
| `open-sans` | Open Sans | Regular / SemiBold / Bold | thân văn bản dễ đọc |
| `noto-sans` | Noto Sans | Regular / SemiBold / Bold | phủ rộng, trung tính |
| `oswald` | Oswald | Regular / SemiBold / Bold | tiêu đề condensed |
| `playfair-display` | Playfair Display | Regular / SemiBold / Bold | serif tiêu đề |

45 mặt chữ từ 42 file TTF khác nhau (Noto Sans Cuneiform dùng chung một file cho
cả 3 weight, Ubuntu SemiBold dùng chung file Bold) + 21 tệp giấy phép trong
`fonts/` (`OFL.txt`, riêng Ubuntu là `UFL.txt`). Nhiều
family có cả file variable gốc trong `fonts/<Family>/variable/` bên cạnh static
trong `fonts/<Family>/static/`.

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

Bỏ trống hoặc `null` → dự án dùng mặc định `ubuntu` trong IDE/design. SDK chỉ
kiểm tra khi manifest có trường `font`; id lạ bị **Python SDK** từ chối khi
build/validate:

```text
ERROR: font must be one of: google-sans-flex, roboto, ubuntu, kanit, prompt, bitcount-single, montserrat, tiktok-sans, noto-sans-cuneiform, be-vietnam-pro, inter, open-sans, noto-sans, oswald, playfair-display
```

Không dựa vào fallback im lặng: gói có font sai không được build.

## Kiểm chứng

```powershell
# IDE thấy đủ 15 family, không thiếu mặt chữ nào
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

Kết quả mong đợi: `missing = []`, `ids` có đủ 15, build/validate OK, ảnh mở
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
**Cài đặt → Font giao diện** có **Theo hệ thống** (mặc định) và 15 family.
Đổi font IDE không làm đổi font ứng dụng QEAPP.

## Giấy phép

Tệp giấy phép nằm cạnh font trong `resources/fonts/<family>/`. Không xóa hoặc đổi
tên khi phân phối lại.
