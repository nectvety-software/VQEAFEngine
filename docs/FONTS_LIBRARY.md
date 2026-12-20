# Thư viện font Google Fonts `qeaf_fonts.h` / `fonts.rs`

Thư viện font thật cho ứng dụng QEAPP native, đóng gói `.vqe`
`org.vqeafengine.fonts` (`vqeafengine-fonts-0.1.0.vqe`, `kind: header`, phụ thuộc
`org.vqeafengine.qeaf`). Hai bản song song:

| Bản | Đường dẫn nguồn | Trong gói `.vqe` |
| --- | --- | --- |
| C11 header-only | `framework/application_api/qeaf_fonts.h` | `include/qeaf_fonts.h` |
| Rust `no_std` | `libs/fonts/rust/fonts.rs` | `src/fonts.rs` |
| Sinh dữ liệu | `libs/fonts/generate.py` | (nguồn, không nằm trong gói) |

## Vì sao thư viện này nhúng font

Runtime QEAF (cả `qeaf-sim` lẫn LinuxViolet) chỉ vẽ face 8×8 ASCII và **bỏ qua
`manifest.font`** (xem [FONTS.md](FONTS.md)). App muốn có kiểu chữ thật phải tự
mang glyph và tự vẽ. Quy ước repo không nhúng font vào thư viện — **thư viện font
này là ngoại lệ có chủ ý**: nó chính là gói font, và dữ liệu được trích trực tiếp
từ các file TTF Google Fonts trong `fonts/` (nguồn sự thật
`fonts/font_catalog.json`). Không có bitmap/pixel font tự chế; các outline được
raster hoá lúc chạy. Thư viện khác (ví dụ `volume`) vẫn phải dùng hook renderer
và không sao chép dữ liệu font từ đây.

Giấy phép: tất cả family (trừ Ubuntu) theo SIL Open Font License 1.1; Ubuntu theo
Ubuntu Font Licence 1.0. File giấy phép gốc nằm trong từng thư mục
`fonts/<Family>/OFL.txt` (xem thêm [FONTS.md](FONTS.md)). Phần lớn family mới
được tạo instance tĩnh 400/600/700 từ variable font gốc; file variable gốc được
giữ trong `fonts/<Family>/variable/`, static trong `fonts/<Family>/static/`.

## 15 family, ba weight

Thứ tự cố định — 6 family gốc giữ nguyên index `0..5`, family mới thêm từ `6`:

| # | id | Nhãn | Cap (đơn vị/em 1000) | Phủ / 1669 | Ghi chú |
| --- | --- | --- | --- | --- | --- |
| 1 | `google-sans-flex` | Google Sans Flex | 716 | 302 | Gốc |
| 2 | `roboto` | Roboto | 711 | 303 | **Fallback mặc định** (đủ tiếng Việt cũ) |
| 3 | `ubuntu` | Ubuntu | 693 | 214 | **Mặc định của dự án**; thiếu nhiều glyph tiếng Việt |
| 4 | `kanit` | Kanit | 644 | 303 | Gốc |
| 5 | `prompt` | Prompt | 714 | 302 | Gốc |
| 6 | `bitcount-single` | Bitcount Single | 600 / 640 / 660 | 209 | Gốc, font chấm điểm |
| 7 | `montserrat` | Montserrat | 700 | 302 | Variable `wght` → static 400/600/700 |
| 8 | `tiktok-sans` | TikTok Sans | 705 | 299 | Variable đa trục (pin `opsz=36, wdth=100, slnt=0`) |
| 9 | `noto-sans-cuneiform` | Noto Sans Cuneiform | 714 | 1428 | Chỉ 1 weight Regular; phủ 1234 glyph Cuneiform |
| 10 | `be-vietnam-pro` | Be Vietnam Pro | 740 | 303 | Static gốc |
| 11 | `inter` | Inter | 728 | 308 | Variable; phủ đủ 96/96 tiếng Việt |
| 12 | `open-sans` | Open Sans | 714 | 303 | Variable |
| 13 | `noto-sans` | Noto Sans | 714 | 309 | Variable; phủ đủ ASCII + Latin-1 + tiếng Việt |
| 14 | `oswald` | Oswald | 810 | 302 | Variable `wght` |
| 15 | `playfair-display` | Playfair Display | 708 | 301 | Variable `wght` |

- Weight: `REGULAR = 0`, `SEMIBOLD = 1`, `BOLD = 2`.
- `DEFAULT_FAMILY` = **Ubuntu (2)** — font mặc định khi phát triển ứng dụng QEAPP
  (IDE, trình thiết kế, template, manifest mới). `default` trong
  `fonts/font_catalog.json` là `"ubuntu"`.
- Vì Ubuntu thiếu phần lớn glyph tiếng Việt có dấu, `style.fallback` mặc định là
  **Roboto (1)** (`QEAF_FONTS_FALLBACK_FAMILY` / `DEFAULT_FALLBACK`). Các family
  tiếng Việt mới (trừ Noto Sans Cuneiform) cũng dùng Roboto làm fallback cho
  Cuneiform hoặc glyph còn thiếu. Đặt `fallback = -1` để bỏ qua glyph thiếu.
- Ubuntu không có face SemiBold riêng nên dùng lại dữ liệu Bold; Noto Sans
  Cuneiform chỉ có Regular nên cả ba weight dùng chung một file Regular (dữ liệu
  được dedup trong blob: 42 face logic ↔ 39 data face).
- Bitcount Single vẫn được lưu riêng dạng lưới điểm: glyph là tổ hợp các
  component `px`, mỗi ô là một chấm tròn bán kính 50/70/80 (Regular/SemiBold/Bold)
  đơn vị. Đây là cùng dữ liệu TTF gốc, không phải bitmap tự chế.
- Tiếng Việt: 10/15 family phủ 90/96 code point của khối `U+1EA0..U+1EFF` (thiếu
  6 code point cuối `U+1EFA..U+1EFF` trong file Google Fonts hiện hành); Inter và
  Noto Sans phủ đủ 96/96. Ubuntu và Bitcount Single chỉ có 2/96.

### Bộ ký tự (1669 code point)

- ASCII in được `U+0020..U+007E`, Latin-1 Supplement `U+00A0..U+00FF`.
- Tiếng Việt dựng sẵn `U+1EA0..U+1EFF`, và 22 dấu/tiền tệ bổ sung:
  `Ă ă Đ đ Ĩ ĩ Ũ ũ Ơ ơ Ư ư – — ‘ ’ “ ” • … ₫ €`.
- Cuneiform: `U+12000..U+1254F` (Cuneiform, Cuneiform Numbers and Punctuation,
  Early Dynastic Cuneiform). Chỉ Noto Sans Cuneiform có 1234 glyph này; mọi face
  khác trả về thiếu và dùng fallback/bỏ qua.

Ngân sách dữ liệu: 42 face logic (15 family × 3 weight), 39 data face (dedup),
1669 code point → **4 824 649 byte nhị phân**, mã hoá base64 **6 432 868 ký tự**
nhúng trong cả header C và `fonts.rs` (mỗi bản nguồn ~7 MB; `.vqe` nén ZIP nên
nhỏ hơn nhiều). Cấu trúc dữ liệu:

- Outline (14 family đầu, trừ Bitcount): mỗi glyph `kind=0`, advance, bbox, số
  contour, từng contour (số điểm + `x i16, y i16, on u8`), toạ độ chuẩn hoá em
  1000, đường cong bậc hai với điểm on-curve chèn giữa hai off-curve liên tiếp.
- Bitcount (3 weight): mỗi glyph `kind=1`, advance, `gx0/gy0`, số cột/hàng và
  bitmask từng hàng; 209 glyph mỗi weight.
- Bảng `glyph_offsets` được lập theo data face; `face_data[face]` ánh xạ từng
  face logic sang data face. Bảng offset là `39 × 1669`.

## Một thang kích thước, đồng bộ mọi family

Kích thước `size` là **logical px** và được chuẩn hoá theo **chiều cao chữ hoa
(cap height) = 70% size** cho mọi family/weight, nên đổi font không làm nhảy cỡ
chữ. Quy ước cứng, giống nhau cho mọi family:

| Đại lượng | Công thức | Ví dụ size 24 |
| --- | --- | --- |
| `line_height(size)` | `round(1.50 × size)` | 36 |
| `baseline(size)` | `round(1.19 × size)` (từ đỉnh hộp dòng) | 29 |
| `cap_height(size)` | `round(0.70 × size)` | 17 |

Cụ thể với em 1000 đơn vị: `em_q8 = round(size × 179200 / cap_units)` (đơn vị
em theo Q8 px), rồi `px_q4 = round(unit × em_q8 / 16000)` (Q4 px). Advance cộng
dồn theo Q4 nên sai số tích luỹ dưới 1 px; `measure` và giá trị trả về của
`draw_text` dùng cùng phép tính nên luôn bằng nhau.

Hằng kích thước chuẩn (trùng `QEAF_TEXT_SIZE_*` của `qeaf_api.h`):
`SIZE_CAPTION 16`, `SIZE_LABEL 20`, `SIZE_BODY 24`, `SIZE_TITLE 32`,
`SIZE_HEADLINE 48`, `SIZE_DISPLAY 64`. Kích thước được kẹp `1..256` (giá trị
ngoài bị kẹp, không lỗi).

**Font scale hệ thống (ABI v8):** thư viện không phụ thuộc
`qeaf_os_services.h`; app đọc `font_scale_percent` từ bảng v8 (hoặc
`qeaf_font_scale_percent`) rồi truyền qua helper
`qeaf_fonts_scaled_size(logical, percent)` / `fonts::scaled_size(logical, percent)`:
nhân `logical × percent / 100` làm tròn, `percent` kẹp `50..200`, kết quả kẹp
`1..256`.

> **Cài đặt font OS LinuxViolet (2026-12-20):** `font_scale_percent` là dịch vụ
> **duy nhất** về font mà ABI v8/v9 cung cấp cho `.qeapp`; runtime LinuxViolet
> đọc `/opt/state/font_scale`, kẹp **85–150**, mặc định 100, và app đọc một lần
> lúc khởi động (đổi trong Cài đặt có hiệu lực lần chạy sau). Các cài đặt
> `font_family`/`font_weight`/`font_italic` (và zoom bố cục `display_scale` của
> shell) chỉ áp dụng cho native OS (`nv_text`/`shell_font`), **không** truyền
> xuống QEAF; app vẫn chọn family outline của mình trong thư viện này. Nguồn sự
> thật: `D:\os-system\LinuxViolet\docs\fonts.md`;
> [OS_SERVICES_PROMPT.md](OS_SERVICES_PROMPT.md).

## API C (`qeaf_fonts.h`)

Header-only C11, `static inline`, chỉ cần `qeaf_api.h`; vẽ qua
`api->blit_pixels` (ABI v6+).

```c
#include "qeaf_fonts.h"

qeaf_fonts_style_t st = qeaf_fonts_style(
    QEAF_FONTS_FAMILY_UBUNTU, QEAF_FONTS_SEMIBOLD,
    32, 0xFFFF /* RGB565 fg */, 0x0841 /* RGB565 bg */);
/* st.fallback mặc định là QEAF_FONTS_FAMILY_ROBOTO; đặt -1 để tắt fallback */

int w = qeaf_fonts_measure(&st, "Xin chào QEAF");
int drawn = qeaf_fonts_draw_text(api, 24, 80, &st, "Xin chào QEAF");
```

Danh mục và kiểm tra:

- `qeaf_fonts_family_count()` → 21; `qeaf_fonts_weight_count()` → 3;
  `qeaf_fonts_default_family()` → 2 (Ubuntu).
- `qeaf_fonts_family_id(family)` → `"ubuntu"`, … hoặc `NULL`;
  `qeaf_fonts_family_label(family)` → `"Ubuntu"`, …;
  `qeaf_fonts_weight_name(weight)` → `"Regular"` / `"SemiBold"` / `"Bold"`;
  `qeaf_fonts_find_family(id)` → chỉ số hoặc `-1`.
- `qeaf_fonts_supports(family, weight, codepoint)` → 1 nếu mặt chính có glyph
  (không tính fallback); `qeaf_fonts_missing_count(family, weight, utf8)` → số
  code point mặt chính thiếu.
- `qeaf_fonts_glyph_advance(family, weight, size, codepoint)` → advance px của
  một code point ở mặt chính, `0` nếu thiếu.
- `qeaf_fonts_style(family, weight, size, color, background)` tạo style với
  `fallback = QEAF_FONTS_FAMILY_ROBOTO`.
- `qeaf_fonts_measure(&style, utf8)` → tổng advance (px), áp dụng fallback.
- `qeaf_fonts_draw_text(api, x, y, &style, utf8)` → advance (px). `(x, y)` là
  **góc trên-trái của hộp dòng**; baseline tại `y + baseline(size)`. Trả `-1`
  nếu `api`/`style`/`utf8` NULL hoặc `api->blit_pixels` NULL. `measure` trả `0`
  khi style/utf8 NULL.
- `qeaf_fonts_line_height(size)`, `qeaf_fonts_baseline(size)`,
  `qeaf_fonts_cap_height(size)`, `qeaf_fonts_scaled_size(logical, percent)`.
- Hằng family: `QEAF_FONTS_FAMILY_GOOGLE_SANS_FLEX` … `QEAF_FONTS_FAMILY_PLAYFAIR_DISPLAY`,
  `QEAF_FONTS_DEFAULT_FAMILY` (Ubuntu), `QEAF_FONTS_FALLBACK_FAMILY` (Roboto).

Family/weight ngoài phạm vi được kẹp/mặc định (family lạ → Ubuntu, weight kẹp
`0..2`). UTF-8 được giải mã nội bộ; byte hỏng thành `U+FFFD` và tiêu thụ 1 byte;
gặp NUL thì dừng.

## API Rust (`fonts.rs`)

Cùng hằng số, cùng thuật toán, cùng kết quả pixel với bản C. Module chỉ dùng
`crate::qeapp_sdk::api::ApiV6` và `core` (không `std`, không `alloc`, không
float/thread; đã kiểm IR `-C opt-level=2 -C panic=abort` không còn đường
panic).

```rust
use crate::qeapp_sdk::api::ApiV6;

let st = fonts::Style::new(fonts::FAMILY_UBUNTU, fonts::SEMIBOLD, 32, 0xFFFF, 0x0841);
let w = fonts::draw_text(&api, 24, 80, &st, "Xin chào QEAF");
let m = fonts::measure(&st, "Xin chào QEAF"); // == w
```

- Hằng: `FAMILY_COUNT` (21), `WEIGHT_COUNT`, `FAMILY_GOOGLE_SANS_FLEX`,
  `FAMILY_ROBOTO`, `FAMILY_UBUNTU`, `FAMILY_KANIT`, `FAMILY_PROMPT`,
  `FAMILY_BITCOUNT_SINGLE`, `FAMILY_MONTSERRAT`, `FAMILY_TIKTOK_SANS`,
  `FAMILY_NOTO_SANS_CUNEIFORM`, `FAMILY_BE_VIETNAM_PRO`, `FAMILY_INTER`,
  `FAMILY_OPEN_SANS`, `FAMILY_NOTO_SANS`, `FAMILY_OSWALD`,
  `FAMILY_PLAYFAIR_DISPLAY`,
  `DEFAULT_FAMILY` (Ubuntu), `DEFAULT_FALLBACK` (Roboto), `REGULAR`, `SEMIBOLD`,
  `BOLD`, `SIZE_CAPTION` … `SIZE_DISPLAY`, `MAX_SIZE`.
- `Style { family, weight, size, color, background, fallback }` với
  `Style::new(family, weight, size, color, background)` (fallback Roboto).
- Hàm: `family_count`, `weight_count`, `default_family`, `family_id`,
  `family_label`, `weight_name`, `find_family(&str) -> i32` (`-1` nếu không có),
  `line_height`, `baseline`, `cap_height`, `scaled_size`, `supports`,
  `glyph_advance`, `missing_count(&Style, &str)`, `measure(&Style, &str)`,
  `draw_text(&ApiV6, x, y, &Style, &str) -> i32`.

## Cách vẽ và giới hạn

- **Nền bắt buộc:** canvas RGB565 không có alpha và ABI không cho đọc lại
  framebuffer, chỉ có `blit_pixels` ghi đè. Vì vậy khử răng cưa được trộn giữa
  `color` và `background` (công thức số nguyên cho từng kênh R5/G6/B5:
  `(fg*a + bg*(255-a) + 127) / 255`), rồi blit từng run pixel có alpha > 0 theo
  từng hàng. **Truyền đúng màu mặt nền phía sau chữ vào `style.background`**;
  nền khác màu sẽ thấy viền hộp chữ.
- **Không có kerning, không shaping, không italic/medium.** Chỉ 3 weight; tiếng
  Việt dùng code point dựng sẵn (NFD combining marks không có glyph). Ngoài 1669
  code point → fallback hoặc bỏ qua. Cuneiform chỉ Noto Sans Cuneiform có glyph.
- **Biên:** chỉ kiểm tra biên dọc theo canvas 720×1560 (`CANVAS_H`); biên ngang
  và mọi cắt xén còn lại do runtime `blit_pixels` đảm bảo (ABI ghi rõ clip
  cột/hàng). Có thể vẽ `x` âm để trượt chữ khỏi mép trái.
- **Bộ đệm tĩnh:** tăng cho Cuneiform — tối đa 2048 edge (16 byte mỗi edge
  ở C), ~1280 pixel coverage + row buffer RGB565, 96 crossing. Glyph Cuneiform lớn
  nhất trong bộ ký tự đo được ~1982 edge, rộng ~1113 px, advance rộng nhất ~349 px
  ở size 256, nên `EDGE_CAP 2048`, `CROSS_CAP 96`, `ROW_CAP 1280` đủ. Các mảng
  scratch này là `static` (không nằm trên stack) vì callback QEN có thể chạy trên
  stack nhỏ; hệ quả là rasterizer không tái nhập/không thread-safe. Nếu vượt
  giới hạn (dữ liệu lạ) phần dư bị cắt an toàn.
- **Hiệu năng:** outline được flatten thành đoạn thẳng theo độ lệch control
  (1..12 đoạn mỗi cung bậc hai), fill nonzero với 4 hàng mẫu / pixel; Bitcount
  dùng 4×4 mẫu trên mỗi chấm. Không cấp phát heap. Probe đo trên PC chạy 90
  trường hợp vẽ (15 family × 3 weight × 2 size, chuỗi tiếng Việt ~95 ký tự) cộng
  kiểm Cuneiform/fallback/clamp/clip trong vài giây (chưa tối ưu cho thiết bị
  chậm).

## Rasterizer (giải thích ngắn)

- **Outline:** contour được chuẩn hoá bắt đầu bằng điểm on-curve; mọi cặp
  off-curve liên tiếp có điểm on-curve chèn giữa; toạ độ Q4 local (gốc tại
  baseline, y hướng lên bị đảo thành hướng xuống canvas). Mỗi hàng pixel có 4
  hàng mẫu con (`row*16 + 2 + 4k`), tìm giao cắt cạnh theo winding nonzero, sort
  chèn, quét span và cộng độ phủ ngang Q4 vào `cov`; alpha = `(cov*255 + 32) / 64`.
- **Bitcount:** mỗi chấm tròn tâm `(cell*100 + 50)`, bán kính `50 + dot_pad`
  (0/20/30). Với 4 hàng mẫu con, tính nửa dải ngang `isqrt(r² − dy²)` tại tâm
  hàng; mỗi pixel có 4 cột mẫu con, theo dõi bitmask 4 cột để hợp các chấm; alpha
  = `(cov*255 + 8) / 16`.
- **Blend:** `rowbuf` RGB565 chỉ chứa run từ pixel có phủ đầu tiên đến cuối
  cùng; phần còn lại của hàng không blit.

## Sinh dữ liệu lại

```powershell
.\.venv\Scripts\python.exe libs\fonts\generate.py
```

Script đọc `fonts/font_catalog.json`, trích TTF bằng `fontTools`, ghi đè khối
`@generated fonts data begin/end` trong cả `framework/application_api/qeaf_fonts.h`
và `libs/fonts/rust/fonts.rs`. Không sửa tay khối này. `--stats` in số glyph,
điểm, ô Bitcount, kích thước blob và thống kê lớn nhất. Face dùng lại cùng một
file TTF (Ubuntu SemiBold/Bold, Noto Sans Cuneiform 3 weight) được ánh xạ về cùng
data face qua `face_data` để không nhân đôi blob.

## Kiểm chứng

- **C:** `zig cc -target x86_64-windows-gnu -std=c11 -Wall -Wextra -Werror -I
  framework\application_api probe.c` — sạch cảnh báo.
- **C vs Rust:** cùng 90 trường hợp vẽ (15 family × 3 weight × size 24/48) trên
  chuỗi tiếng Việt có dấu, tiền ₫, em dash; `measure`, giá trị trả về, số lần
  blit, số pixel khác nền, bounding box và hash FNV-1a của toàn canvas **trùng
  khớp từng dòng** giữa C và Rust. Ngoài ra kiểm Cuneiform (`U+12000`, `U+12031`,
  `U+12400`) ở Noto Sans Cuneiform, fallback (Ubuntu thiếu glyph → Roboto),
  `supports`, kẹp size, kẹp weight/family, clip âm, và UTF-8.
- **Rust no_std:** biên dịch `fonts.rs` cùng `sdk/rust` (`#![no_std]`,
  `--crate-type rlib`, `-C panic=abort`), kiểm LLVM IR: 0 tham chiếu
  `panic_const/panic_bounds/unwrap_failed/expect_failed`.
- **Test cố định trong repo (`product/vqeafengine/test_fonts.py` +
  `fonts_probe/`):** biên dịch/chạy lại probe C (`-Wall -Wextra -Werror`) và
  harness Rust (`-D warnings`) theo cùng kịch bản, đòi trace 99 dòng trùng nhau
  từng dòng và kiểm tĩnh: header C11 header-only, Rust `no_std` không panic, blob
  base64 trong C và Rust giống hệt nhau (4 824 649 byte), tài liệu ghi rõ ngoại lệ
  nhúng font. Chạy trong `run_windows.bat test`.
- **Gói `.vqe`:** `vqeafengine-fonts-0.1.0.vqe` chứa `include/qeaf_fonts.h`,
  `src/fonts.rs`, `docs/FONTS_LIBRARY.md`; `test_vqe_packages.py` kiểm byte khớp
  nguồn, phụ thuộc `qeaf`, bundle có payload và resolve kèm `qeaf_fonts.h`.
- **Ứng dụng mẫu `examples/fonts-showcase-qeapp-native`:** QEAPP C freestanding
  ABI v8, các thẻ family cùng logical size 30, bản xem trước đổi family / weight /
  size bằng chạm, tiếng Việt + `₫`, hiển thị số glyph thiếu và fallback, đọc
  `qeaf_font_scale_percent()` rồi áp `qeaf_fonts_scaled_size()`. Manifest mặc
  định là arm64 cho điện thoại; build host/simulator x86_64 bằng
  `--target x86_64` (gói có hậu tố `-x86_64`).

## Giới hạn đã biết

- Không đọc được pixel nền nên không thể blend lên nền trong suốt/ảnh động nếu
  không biết màu nền; muốn vẽ trên gradient/ảnh phải tự vẽ nền phẳng trước hoặc
  cung cấp màu nền xấp xỉ.
- Không hỗ trợ RTL/shaping/combining mark, không kerning, không oblique, không
  variable-font optical sizing (mọi variable font được tạo instance tĩnh tại
  `wght` 400/600/700 trong catalogue).
- Ubuntu thiếu 1455/1669 code point (trong đó 1234 là Cuneiform, còn lại chủ yếu
  tiếng Việt có dấu); Bitcount Single thiếu 1460/1669. App nên đặt `fallback`
  (mặc định Roboto) hoặc kiểm tra `supports`/`missing_count`.
- Noto Sans Cuneiform chỉ có weight Regular nên SemiBold/Bold hiển thị giống
  Regular; font này không có tiếng Việt.
- Giới hạn phạm vi: Google Fonts hiện có 522 family hỗ trợ subset `vietnamese`,
  nhưng thư viện chỉ nhúng 15 family tuyển chọn. Lý do ban đầu là giới hạn module
  QEN 8 MiB của image cũ (`QEAPP_NATIVE_MAX`/`QEN_MAX_MODULE`); LinuxViolet đã bỏ
  trần ở loader, còn simulator trong repo này là 256 MiB. Nhúng đủ 522 family
  vẫn bất khả thi về kích thước. Thêm/đổi family bằng cách sửa `fonts/`,
  `fonts/font_catalog.json` rồi chạy lại `generate.py`; kiểm lại module vẫn dưới
  giới hạn của image đích.
- Font scale ABI v8 không được đọc tự động trong `draw_text`; app phải gọi
  `scaled_size` (hoặc truyền size đã nhân) để tránh phụ thuộc `qeaf_os_services.h`.
- Bitcount Single là font chấm điểm trang trí; ở cỡ nhỏ (< 20 px) rất khó đọc,
  đúng như khuyến cáo trong `font_catalog.json`.
- Mã nguồn C/Rust sau khi thêm Cuneiform nặng ~8 MB mỗi file; một số trình biên
  dịch/IDE có thể chậm hoặc tốn RAM khi mở file. Blob nằm trong mảng tĩnh
  `const`/`static` nên không tốn heap lúc chạy.
