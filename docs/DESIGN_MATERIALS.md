# Design Materials — bộ token & thành phần UI từ ảnh tham khảo

Thư viện `org.vqeafengine.design-materials` (`kind: header`, phiên bản `0.1.0`)
tổng hợp **bộ token thiết kế + primitive thành phần UI** từ bộ ảnh tham khảo
trong `C:\Users\doxuanhop\Downloads\design-materials` (typography, button
types/states/sizes, FAB, search bar, navbar, chat list, radio, toggle, segmented
control, progress, snackbar/toast, delete modal, chip/badge, soft/neumorphism,
pagination). Thư viện dùng chung cho QEAPP C (header-only) và QEAPP Rust
(`no_std`), đóng gói đúng chuẩn VQE format 1 bằng `sdk/tools/vqe.py pack`.

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_design_materials.h` | C11 header-only | QEAPP native C |
| `src/design_materials.rs` | Rust `no_std` | QEAPP native Rust |
| `docs/DESIGN_MATERIALS.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf` và `org.vqeafengine.responsive` (`=0.1.0`).
Header dùng các lời gọi vẽ của ABI v6 (`fill_rounded_rect`, `draw_elevation`,
`measure_text`, `draw_text_ex`) nên chạy được trên ABI v6–v10. Nguồn Rust nằm ở
`libs/design-materials/rust/design_materials.rs`; bản Rust của responsive nằm
trong gói `org.vqeafengine.responsive` (`src/responsive.rs`).

> **Quy tắc font (2026-12-20):** thư viện **không nhúng và không vẽ font
> pixel/bitmap**. Chữ được vẽ qua `qeaf_dm_text_t` (C) / `TextHook` (Rust) do
> app truyền vào — dùng font outline thật như `org.vqeafengine.fonts`
> (`qeaf_fonts.h`) hoặc VQGraphies (Roboto/Inter/Be Vietnam Pro...). Khi
> không có hook, thư viện fallback về `draw_text_ex` của runtime (face 8×8 chỉ
> là fallback kỹ thuật, không phải thiết kế). Đọc `qeaf_font_scale_percent()`
> một lần lúc khởi động rồi dùng `qeaf_dm_type_scaled(percent)` để cỡ chữ theo
> cài đặt OS LinuxViolet (85–150%). ABI v8/v9 **không** truyền
> `font_family`/`font_weight`/`font_italic`; thư viện dùng family outline của
> app. Xem `ai/prompts/font-no-pixel-prompt.md` và
> `D:\os-system\LinuxViolet\docs\fonts.md`.

## Token

### Màu & theme

- `qeaf_dm_theme_light()` — nền `#F7F8FC`, surface trắng, primary tím
  `#5C2BE0` (theo bảng màu tím trong ảnh Buttons/Radio/Progress), các cặp
  info/success/warning/error kèm nền `*_soft` (theo ảnh Snackbar).
- `qeaf_dm_theme_dark()` — nền tối, primary sáng hơn, giữ nguyên vai trò ngữ
  nghĩa.
- `qeaf_dm_theme_neutral()` — palette xám mềm cho phong cách neumorphism
  (`highlight`/`shadow` dùng cho viền nổi).

Các trường: `background`, `surface`, `surface_alt`, `surface_inverse`, `text`,
`text_muted`, `text_inverse`, `outline`, `primary`, `on_primary`,
`primary_soft`, `primary_dark`, `info`/`info_soft`, `success`/`success_soft`,
`warning`/`warning_soft`, `error`/`error_soft`, `highlight`, `shadow`, `dark`.

### Typography

`qeaf_dm_type_default()` trả thang cỡ cho canvas 720×1560 (nhân đôi từ ảnh
"Bad vs Good Typography" trên màn 360 dp):

| Vai trò | Cỡ (px) | Nguồn tham khảo |
| --- | --- | --- |
| `display` | 64 | tiêu đề lớn / hero |
| `headline` | 48 | headline 24 px (Good side) |
| `title` | 32 | subheadline 16 px, tiêu đề mục |
| `body` | 28 | body 14 px |
| `label` | 32 | chữ nút 16 px |
| `caption` | 24 | nav label / timestamp 12 px |
| `micro` | 20 | badge/chip 10 px |

`qeaf_dm_type_scaled(percent)` nhân cả thang theo `font_scale` của OS
(`qeaf_dm_scale_px` kẹp 50–200, mặc định 100). Không trộn quá nhiều cỡ trong
một màn hình: dùng hierarchy rõ ràng (headline → body → caption), giữ tỉ lệ
nhất quán và chữ nút đủ lớn (16 dp).

### Spacing, radius, touch

- `QEAF_DM_SPACE_1..8` = 4, 8, 12, 16, 24, 32, 48, 64 px.
- `QEAF_DM_RADIUS_SM/MD/LG/PILL` = 12, 20, 32, 999.
- `QEAF_DM_TOUCH_MIN` = 88 px (44 dp); `qeaf_dm_hit_target()` mở rộng vùng
  chạm nhỏ lên tối thiểu 88 px mà vẫn giữ tâm điều khiển.

## Thành phần

| Thành phần | API C | API Rust | Tham khảo |
| --- | --- | --- | --- |
| Button | `qeaf_dm_draw_button`, `qeaf_dm_draw_icon_button`, `qeaf_dm_button_metrics`, `qeaf_dm_button_width`, `qeaf_dm_hit_target` | `draw_button`, `draw_icon_button`, `button_metrics`, `button_width`, `hit_target` | `Buttons Types`, `Material Buttons Ui design`, `Buttons Style II`, `Responsive Button`, `Types of Button` |
| FAB | `qeaf_dm_draw_fab`, `qeaf_dm_fab_metrics`, `qeaf_dm_fab_width` | `draw_fab`, `fab_metrics`, `fab_width` | `fab button` |
| Checkbox | `qeaf_dm_draw_checkbox` | `draw_checkbox` | `Clean Design Layout` |
| Radio | `qeaf_dm_draw_radio` (Classic/Background/Contained) | `draw_radio`, `RadioVariant` | `Radio Buttons` |
| Toggle | `qeaf_dm_draw_toggle` (Material/Soft) | `draw_toggle`, `ToggleStyle` | `Toggle Switch`, `Style Guides AI inspiration` |
| Segmented control | `qeaf_dm_draw_segmented`, `qeaf_dm_segmented_hit` | `draw_segmented`, `segmented_hit` | `Clean Design Layout`, `Types of Button` |
| Search bar | `qeaf_dm_draw_search_bar`, `qeaf_dm_search_hit` | `draw_search_bar`, `search_hit` | `Search bar size` |
| Bottom navigation | `qeaf_dm_draw_navbar`, `qeaf_dm_navbar_height`, `qeaf_dm_navbar_hit` | `draw_navbar`, `navbar_height`, `navbar_hit` | `navbar size`, `Navbar Ui tmp1` |
| Navigation rail (responsive) | `qeaf_dm_draw_nav_rail`, `qeaf_dm_nav_rail_hit` | `draw_nav_rail`, `nav_rail_hit` | medium/expanded policy |
| Responsive layout | `qeaf_dm_responsive_from_metrics`, `qeaf_dm_responsive_from_canvas`, `_columns`, `_cell_rect`, `_dialog_rect`, `_nav_rect`, `_responsive_button_metrics`, `qeaf_dm_draw_button_metrics`, `qeaf_dm_draw_icon_button_metrics` | `Responsive::{from_classes, from_canvas, columns, cell_rect, dialog_rect, nav_rect, button_metrics}`, `draw_button_metrics`, `draw_icon_button_metrics` | `qeaf_responsive.h` + design sheets |
| Chat row + badge | `qeaf_dm_draw_chat_row`, `qeaf_dm_draw_badge` | `draw_chat_row`, `draw_badge` | `chat list size` |
| Chip | `qeaf_dm_draw_chip`, `qeaf_dm_chip_width` | `draw_chip`, `chip_width` | 2 ảnh hash chip hành trình |
| Linear/slider/segmented progress | `qeaf_dm_draw_linear_progress`, `qeaf_dm_draw_slider`, `qeaf_dm_draw_segmented_progress` | `draw_linear_progress`, `draw_slider`, `draw_segmented_progress` | `Progress` (1–4, 7–8) |
| Ring/dots/stepper/inline progress | `qeaf_dm_draw_ring_progress`, `qeaf_dm_draw_dots_progress`, `qeaf_dm_draw_stepper`, `qeaf_dm_draw_inline_progress` | `draw_ring_progress`, `draw_dots_progress`, `draw_stepper`, `draw_inline_progress` | `Progress` (5–8) |
| Snackbar/toast | `qeaf_dm_draw_snackbar` (Info/Success/Warning/Error/Action/Timeout × Tonal/Filled/Outlined) | `draw_snackbar`, `SnackKind`, `SnackVariant` | `Snackbar & Toast`, `Snackbars` |
| Dialog xác nhận xoá | `qeaf_dm_draw_dialog`, `qeaf_dm_dialog_hit` | `draw_dialog`, `dialog_hit`, `DialogAction` | `Delete Modal` |
| Soft/neumorphic card | `qeaf_dm_draw_soft_card` | `draw_soft_card` | `Neumorphism`, `Style Guides AI inspiration` |
| Pagination | `qeaf_dm_draw_pagination` | `draw_pagination` | 2 ảnh hash pagination/rows |
| Icon vector | `qeaf_dm_draw_icon` | `Gfx::icon` | các ảnh nút/thanh điều hướng |

### Kích thước chính (đã nhân 2× cho canvas 720×1560)

- **Button** (`Buttons Types`): `Small` cao 64 (pad 32, gap 8, icon 32, chữ
  24), `Medium` cao 88 (pad 48, gap 16, icon 40, chữ 32), `Large` cao 104
  (pad 64, gap 16, icon 48, chữ 32). Style: `Filled`, `Tonal`, `Outlined`,
  `Text`, `Elevated`, `Destructive`, `Inverse`; state: `Default`, `Hover`,
  `Pressed`, `Disabled`.
- **FAB** (`fab button`): standard 112px, mini 80px, extended cao 96px (pad
  ngang 24, gap 16, icon 48, chữ 28, bo tròn pill).
- **Search bar** (`Search bar size`): cao tối thiểu 96, icon 48, chữ 32,
  avatar 64, lề 20; hit-test chia vùng `Button/Field/Mic/Avatar`.
- **Navbar**: standard 112px (icon 48, label 24, indicator 4px); center-FAB
  variant 144px với nút tròn nhô lên 104px (đúng bố cục 5 mục ở
  `Navbar Ui tmp1`).
- **Chat row**: avatar 88px, hàng tối thiểu 120px, title 32, preview 28, time
  24, badge 48px; hỗ trợ dấu tích xanh và badge chưa đọc.
- **Toggle**: mặc định 104×56 (`QEAF_DM_TOGGLE_W/H`); bản `Soft` dùng highlight
  + shadow để mô phỏng nổi.
- **Radio**: vòng 40px, hàng 96px; biến thể `Background` (pill nền),
  `Contained` (card viền + icon phải).
- **Snackbar**: tối thiểu 96px cao, icon 40, chữ 26, action pill nếu có.
- **Dialog**: card bo 32px, icon 64, title 36, message 28, hai nút cao 84
  (Cancel nền `surface_alt`, Confirm nền primary/error theo `destructive`).

## Cách dùng

### C (`qeaf_design_materials.h`)

```c
#include "qeaf_design_materials.h"
#include "qeaf_os_services.h"   /* qeaf_font_scale_percent */

static int draw_text_cb(void *ctx, int32_t x, int32_t y, const char *s,
                        uint32_t size, int bold, uint16_t fg, uint16_t bg)
{
    /* Vẽ bằng org.vqeafengine.fonts/VQGraphies; trả 0 nếu thành công. */
    return app_font_draw((app_font_t *)ctx, x, y, s, size, bold, fg, bg);
}

void app_init(const qeaf_app_api_v6 *api, app_font_t *font)
{
    int pct = qeaf_font_scale_percent(api);       /* 85..150, mặc định 100 */
    qeaf_dm_type_t type = qeaf_dm_type_scaled(pct);
    qeaf_dm_theme_t theme = qeaf_dm_theme_light();
    qeaf_dm_text_t hook = { font, draw_text_cb, app_font_measure };
    qeaf_rect_t r = { 48, 240, 624, 88 };
    qeaf_dm_draw_button(api, &theme, r, QEAF_DM_BTN_FILLED, QEAF_DM_STATE_DEFAULT,
                        "Tiep tuc", QEAF_DM_ICON_ARROW_RIGHT,
                        QEAF_DM_BTN_MEDIUM, theme.background, &hook);
    (void)type;
}
```

`qeaf_dm_text_t { ctx, draw, measure }`: `draw` vẽ line box bắt đầu tại
`(x, y)` theo metric của `org.vqeafengine.fonts`: baseline = `round(1.19 *
size_px)`, cap height = `round(0.70 * size_px)`, line height = `round(1.50 *
size_px)`. Các helper căn giữa (`qeaf_dm_text_center`, nút, chip, badge,
navbar, dialog, progress...) căn theo **cap-height box** để chữ nằm đúng quang
học giữa hộp, không bị tụt xuống dưới. `measure` trả advance width (có thể đặt
`NULL` để dùng `api->measure_text`). Nếu `draw == NULL` thư viện dùng
`draw_text_ex` (fallback runtime).

### Rust (`design_materials.rs`)

```rust
use crate::design_materials::*;

let scale = TypeScale::scaled(percent); // percent từ qeaf_font_scale_percent
let theme = Theme::light();
let gfx = Gfx::with_text(&api, text_hook); // hoặc Gfx::new(&api)
let r = Rect { x: 48, y: 240, w: 624, h: 88 };
draw_button(&gfx, &theme, r, ButtonStyle::Filled, State::Default,
            Some("Tiếp tục"), Icon::ArrowRight, ButtonSize::Medium,
            theme.background);
```

## Responsive UI (tích hợp `qeaf_responsive.h`)

`qeaf_dm_responsive_t` (C) / `Responsive` (Rust) chuyển metrics của
`qeaf_resp_update()` + kích thước canvas thành bố cục canvas cụ thể:

- **Window class** lấy từ responsive (`compact/medium/expanded`); nếu không có
  metrics thì suy ra từ canvas: compact < 900 px, medium < 1300 px, expanded.
- **Margin / gutter** (canvas px): compact 32/16, medium 48/24, expanded 64/32.
- **Content column** `r.content` căn giữa, có max width (medium 1040 px,
  expanded 1240 px) và tự trừ bottom bar (compact) hoặc nav rail 112 px + gutter
  (medium/expanded).
- **Grid** `qeaf_dm_responsive_columns(r, min_item_w, gap)` (1–6 cột) và
  `qeaf_dm_responsive_cell_rect(r, index, count, min_item_w, gap, item_h,
  origin_y)` trả rect từng ô trong content column.
- **Navigation** `r.nav_mode`: compact = bottom bar (`qeaf_dm_draw_navbar`, cao
  112 px), medium/expanded = `QEAF_DM_NAV_RAIL`; vẽ bằng
  `qeaf_dm_draw_nav_rail(api, theme, rect, items, count, hook)` và hit-test
  `qeaf_dm_nav_rail_hit(rect, count, x, y)`. `qeaf_dm_responsive_nav_rect(r)`
  trả rect tương ứng (rail `{safe.x, safe.y, 112, safe.h}` hoặc bottom
  `{0, height-112, width, 112}`).
- **Dialog** `qeaf_dm_responsive_dialog_rect(r, height)`: compact full content
  width, medium cap 640 px, expanded cap 760 px, căn giữa trong content.
- **Button metrics** `qeaf_dm_responsive_button_metrics(r, size)`: compact dùng
  target 48 dp (medium 96 px cao, pad 40, gap 12, icon 40, chữ 28; small
  64/24/32; large 104/48/48/32), medium giữ ramp tablet 88/48/40/32, expanded
  medium 96/48/40/32. Vẽ rect với metrics này qua
  `qeaf_dm_draw_button_metrics` / `qeaf_dm_draw_icon_button_metrics` (Rust:
  `draw_button_metrics` / `draw_icon_button_metrics`).
- **IME**: app đọc `qeaf_resp_ime_visible(&metrics)` để thu layout; lớp
  responsive chỉ tính vùng canvas, không tự vẽ bàn phím.

Ví dụ C:

```c
qeaf_resp_metrics_t m = qeaf_resp_update(&cfg);
qeaf_dm_responsive_t r = qeaf_dm_responsive_from_metrics(&m, 720, 1560);
qeaf_rect_t btn = { r.content.x, r.content.y, r.content.w,
                    qeaf_dm_responsive_button_metrics(&r, QEAF_DM_BTN_MEDIUM).height };
qeaf_dm_button_metrics_t bm = qeaf_dm_responsive_button_metrics(&r, QEAF_DM_BTN_MEDIUM);
qeaf_dm_draw_button_metrics(api, &theme, btn, QEAF_DM_BTN_FILLED,
                            QEAF_DM_STATE_DEFAULT, "Next", QEAF_DM_ICON_ARROW_RIGHT,
                            &bm, theme.background, &hook);
if(r.nav_mode == QEAF_DM_NAV_RAIL) {
    qeaf_rect_t nav = qeaf_dm_responsive_nav_rect(&r);
    qeaf_dm_draw_nav_rail(api, &theme, nav, items, count, &hook);
}
```

Ví dụ Rust: `let r = Responsive::from_canvas(720, 1560); let m =
r.button_metrics(ButtonSize::Medium); draw_button_metrics(&gfx, &theme, rect,
ButtonStyle::Filled, State::Default, Some("Next"), Icon::ArrowRight, &m,
theme.background);`.

## Đóng gói & kiểm chứng

```powershell
$py = ".\.venv\Scripts\python.exe"
& $py sdk\tools\vqe.py pack
& $py sdk\tools\vqe.py list   dist\vqe\vqeafengine-design-materials-0.1.0.vqe
& $py sdk\tools\vqe.py verify dist\vqe\vqeafengine-design-materials-0.1.0.vqe
& $py sdk\tools\vqe.py resolve dist\vqe\vqeafengine-design-materials-0.1.0.vqe build\design-materials --repo dist\vqe
& $py product\vqeafengine\test_vqe_packages.py
```

Gói chứa `manifest.vqe.json`, `checksums.sha256`,
`include/qeaf_design_materials.h`, `src/design_materials.rs`,
`docs/DESIGN_MATERIALS.md`; `src/design_materials.rs` trùng byte với
`libs/design-materials/rust/design_materials.rs`. Bundle
`vqeafengine-libraries-0.1.0.vqe` tự chứa thêm payload của gói này.

## Giới hạn đã biết

- Canvas RGB565 không có alpha/blur: mọi lớp mờ là blend số nguyên; neumorphism
  chỉ mô phỏng bằng rim sáng/tối (không blur thật); shadow phụ thuộc
  `draw_elevation` của runtime.
- Icon là hình học vector đơn giản bằng `fill_rounded_rect` (không nhúng SVG);
  một số glyph phức tạp (refresh, mic, home...) được giản lược so với ảnh gốc.
- Chữ không tự động wrap/ellipsis; app dùng `measure`/`text_width` để cắt hoặc
  xuống dòng. Các chuỗi trong hàm chỉ cần đủ chỗ trong rect.
- `qeaf_dm_draw_ring_progress` xấp xỉ vòng cung bằng 16 đoạn thẳng (bảng điểm
  nguyên, không dùng float), đủ mượt cho vòng 80–160 px.
- Chưa hỗ trợ animation (dùng `button-effects`/`moments`/`flubber` cho hiệu
  ứng); dialog/snackbar chỉ vẽ tĩnh, app tự quản lý thời gian và state.
- Thư viện responsive (`org.vqeafengine.responsive`) phụ thuộc bắt buộc: header
  này `#include "qeaf_responsive.h"`; app có thể dùng trực tiếp
  `qeaf_dm_responsive_from_canvas()` nếu chưa có metrics OS.
- Chữ bị lệch dọc khi dùng hook font outline: hook phải vẽ đúng metric
  `org.vqeafengine.fonts` (baseline 1.19×size, cap 0.70×size) và không tự cộng
  thêm offset; `qeaf_dm_text_top_center()` / `Gfx::text_top_center()` đã tính
  sẵn vị trí y để **cap-height** nằm giữa hộp. Không hard-code offset riêng.
- ABI v8/v9 chỉ truyền cỡ chữ xuống QEAF; family/weight/italic của OS là cài
  đặt native OS, không có trong thư viện này (font outline do hook của app
  quyết định).
