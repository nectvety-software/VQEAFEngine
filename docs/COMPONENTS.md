# Danh mục thành phần

Tài liệu tham chiếu cho **20 thành phần** và **7 khối dựng sẵn** của UI Designer.

> Tệp này được **sinh tự động** từ `app/widgets/ui_design_model.py` và `app/widgets/ui_design_tokens.py`. Đừng sửa tay — sửa model rồi chạy:
>
> ```powershell
> python product\vqeafengine\generate_component_docs.py
> ```
>
> `ComponentDocTests` trong `product/vqeafengine/test_ui_design.py` sẽ báo lỗi nếu tệp lệch với model.

## Toạ độ

Mọi số đo tính bằng **pixel logic trên màn hình thiết kế** (mặc định 360×780). Canvas runtime QEAPP luôn là 720×1560; model dùng **một hệ số thu phóng chung** `min(720/width, 1560/height)` rồi căn giữa, nên hình tròn và bo góc không méo khi đổi tỉ lệ.

Vì vậy `SPACE_LG = 16` nghĩa là **32 px thật** trên canvas 720.

## Hai nhóm thành phần

| Nhóm | Số lượng | Thành phần |
| --- | --- | --- |
| DI ĐỘNG | 8 | `NavigationBar`, `ActionBar`, `SearchBar`, `SectionHeader`, `ListRow`, `CartButton`, `TabBar`, `HomeIndicator` |
| CƠ BẢN | 12 | `AppBar`, `Label`, `Button`, `TextBox`, `CheckBox`, `Switch`, `Slider`, `Card`, `Divider`, `Progress`, `Image`, `Spacer` |

## Thang token

| Nhóm | Giá trị |
| --- | --- |
| Khoảng cách | 0, 2, 4, 8, 12, 16, 20, 24, 32, 40, 48, 56, 64 |
| Bo góc | 0, 4, 8, 12, 16, 20, 24, 32, 40 |
| Cỡ chữ | 11, 12, 14, 16, 18, 20, 24, 28, 34, 40 |
| Nút (cao) | xs=28, sm=32, md=44, lg=52, xl=56 |
| Action Bar | vẽ 56, nội dung 48, icon 24 |
| Vùng chạm tối thiểu | 44 |

`ACTION_BAR_HEIGHT` và `ACTION_BAR_TOUCH_HEIGHT` là **hai số khác nhau** một cách có chủ ý: dải vẽ 56 px chứa hàng nội dung 48 px, và vùng chạm được tách khỏi chiều cao vẽ. Gộp chúng làm một là nguyên nhân khiến thanh trông "chết" ở hai đầu.

## Thành phần

Bảng dưới liệt kê **mọi trường** của từng thành phần, kèm giá trị mặc định lấy trực tiếp từ registry.

### `NavigationBar`

- **Tên hiển thị:** Nav Bar
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.chevron-left`
- **Số trường:** 12

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `bold` | bool | `true` | Chữ |
| `font_size` | int | `20` | Chữ |
| `subtitle` | str | `Back` | Chữ |
| `text` | str | `Settings` | Chữ |
| `h` | int | `52` | Hình học |
| `w` | int | `360` | Hình học |
| `x` | int | `0` | Hình học |
| `y` | int | `28` | Hình học |
| `bg` | str | `#F2F2F7` | Màu |
| `color` | str | `#007AFF` | Màu |
| `fg` | str | `#111114` | Màu |
| `badge` | str | `Edit` | Nội dung |

### `SearchBar`

- **Tên hiển thị:** Search
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.search`
- **Số trường:** 10

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `font_size` | int | `14` | Chữ |
| `text` | str | `Search` | Chữ |
| `h` | int | `38` | Hình học |
| `radius` | int | `10` | Hình học |
| `w` | int | `328` | Hình học |
| `x` | int | `16` | Hình học |
| `y` | int | `92` | Hình học |
| `bg` | str | `#E3E3E8` | Màu |
| `color` | str | `#8E8E93` | Màu |
| `fg` | str | `#8E8E93` | Màu |

### `SectionHeader`

- **Tên hiển thị:** Section
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.header`
- **Số trường:** 8

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `bold` | bool | `true` | Chữ |
| `font_size` | int | `12` | Chữ |
| `text` | str | `GENERAL` | Chữ |
| `h` | int | `22` | Hình học |
| `w` | int | `320` | Hình học |
| `x` | int | `20` | Hình học |
| `y` | int | `140` | Hình học |
| `color` | str | `#6C6C70` | Màu |

### `ListRow`

- **Tên hiển thị:** List Row
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.list`
- **Số trường:** 17

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `font_size` | int | `16` | Chữ |
| `subtitle` | str | `HomeNet` | Chữ |
| `text` | str | `Wi-Fi` | Chữ |
| `h` | int | `56` | Hình học |
| `radius` | int | `14` | Hình học |
| `w` | int | `328` | Hình học |
| `x` | int | `16` | Hình học |
| `y` | int | `168` | Hình học |
| `badge_color` | str | `#007AFF` | Màu |
| `bg` | str | `#FFFFFF` | Màu |
| `color` | str | `#34C759` | Màu |
| `fg` | str | `#111114` | Màu |
| `badge` | str | `W` | Nội dung |
| `checked` | bool | `false` | Trạng thái |
| `chevron` | bool | `true` | Trạng thái |
| `divider` | bool | `true` | Trạng thái |
| `toggle` | bool | `false` | Trạng thái |

### `TabBar`

- **Tên hiển thị:** Tab Bar
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.window-maximize`
- **Số trường:** 10

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `font_size` | int | `10` | Chữ |
| `text` | str | `General|Display|Sound|Privacy` | Chữ |
| `h` | int | `62` | Hình học |
| `w` | int | `360` | Hình học |
| `x` | int | `0` | Hình học |
| `y` | int | `718` | Hình học |
| `bg` | str | `#F9F9FB` | Màu |
| `color` | str | `#007AFF` | Màu |
| `fg` | str | `#8E8E93` | Màu |
| `value` | int | `0` | Nội dung |

### `HomeIndicator`

- **Tên hiển thị:** Home Bar
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.minus`
- **Số trường:** 6

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `5` | Hình học |
| `radius` | int | `3` | Hình học |
| `w` | int | `120` | Hình học |
| `x` | int | `120` | Hình học |
| `y` | int | `766` | Hình học |
| `bg` | str | `#111114` | Màu |

### `AppBar`

- **Tên hiển thị:** App Bar
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.bars`
- **Số trường:** 8

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `subtitle` | str | `Thiết kế bằng VQEAFEngine` | Chữ |
| `text` | str | `Ứng dụng` | Chữ |
| `h` | int | `72` | Hình học |
| `w` | int | `360` | Hình học |
| `x` | int | `0` | Hình học |
| `y` | int | `0` | Hình học |
| `bg` | str | `#0B57D0` | Màu |
| `fg` | str | `#FFFFFF` | Màu |

### `Label`

- **Tên hiển thị:** Label
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.font`
- **Số trường:** 9

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `align` | str | `left` | Chữ |
| `bold` | bool | `false` | Chữ |
| `font_size` | int | `22` | Chữ |
| `text` | str | `Label` | Chữ |
| `h` | int | `36` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `112` | Hình học |
| `color` | str | `#1B1B1F` | Màu |

### `Button`

- **Tên hiển thị:** Button
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.mouse-pointer`
- **Số trường:** 9

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `text` | str | `Button` | Chữ |
| `h` | int | `50` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `200` | Hình học |
| `bg` | str | `#0B57D0` | Màu |
| `fg` | str | `#FFFFFF` | Màu |
| `filled` | bool | `true` | Trạng thái |
| `size` | str | `custom` | Trạng thái |

### `TextBox`

- **Tên hiển thị:** Text Box
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.i-cursor`
- **Số trường:** 7

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `text` | str | `Nhập văn bản…` | Chữ |
| `h` | int | `52` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `270` | Hình học |
| `bg` | str | `#FFFFFF` | Màu |
| `fg` | str | `#5F6368` | Màu |

### `CheckBox`

- **Tên hiển thị:** Check Box
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.check-square`
- **Số trường:** 7

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `text` | str | `Tùy chọn` | Chữ |
| `h` | int | `32` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `344` | Hình học |
| `color` | str | `#1B1B1F` | Màu |
| `checked` | bool | `true` | Trạng thái |

### `Switch`

- **Tên hiển thị:** Switch
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.toggle-on`
- **Số trường:** 7

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `32` | Hình học |
| `w` | int | `56` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `392` | Hình học |
| `bg` | str | `#0B57D0` | Màu |
| `fg` | str | `#FFFFFF` | Màu |
| `checked` | bool | `true` | Trạng thái |

### `Slider`

- **Tên hiển thị:** Slider
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.sliders-h`
- **Số trường:** 7

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `32` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `440` | Hình học |
| `bg` | str | `#D9DDE4` | Màu |
| `color` | str | `#0B57D0` | Màu |
| `value` | int | `60` | Nội dung |

### `Card`

- **Tên hiển thị:** Card
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.square`
- **Số trường:** 7

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `164` | Hình học |
| `radius` | int | `18` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `104` | Hình học |
| `bg` | str | `#FFFFFF` | Màu |
| `elevation` | int | `1` | Trạng thái |

### `Divider`

- **Tên hiển thị:** Divider
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.minus`
- **Số trường:** 5

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `2` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `500` | Hình học |
| `bg` | str | `#DADCE0` | Màu |

### `Progress`

- **Tên hiển thị:** Progress
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.tasks`
- **Số trường:** 7

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `8` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `520` | Hình học |
| `bg` | str | `#E3E8EF` | Màu |
| `color` | str | `#0B57D0` | Màu |
| `value` | int | `45` | Nội dung |

### `Image`

- **Tên hiển thị:** Image
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.image`
- **Số trường:** 9

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `text` | str | `Image` | Chữ |
| `h` | int | `132` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `552` | Hình học |
| `bg` | str | `#EEF2F7` | Màu |
| `color` | str | `#8A95AD` | Màu |
| `image_src` | str | *(rỗng)* | Nội dung |
| `image_style` | str | `fade` | Nội dung |

### `CartButton`

- **Tên hiển thị:** Cart Button
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.shopping-cart`
- **Số trường:** 13

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `bold` | bool | `false` | Chữ |
| `font_size` | int | `13` | Chữ |
| `text` | str | `Giỏ hàng` | Chữ |
| `h` | int | `44` | Hình học |
| `radius` | int | `22` | Hình học |
| `w` | int | `68` | Hình học |
| `x` | int | `268` | Hình học |
| `y` | int | `96` | Hình học |
| `bg` | str | `#0B57D0` | Màu |
| `color` | str | `#FFFFFF` | Màu |
| `fg` | str | `#FFFFFF` | Màu |
| `layout` | str | `compact` | Nội dung |
| `value` | int | `0` | Nội dung |

### `Spacer`

- **Tên hiển thị:** Spacer
- **Nhóm:** CƠ BẢN
- **Biểu tượng:** `fa5s.arrows-alt-v`
- **Số trường:** 4

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `h` | int | `24` | Hình học |
| `w` | int | `312` | Hình học |
| `x` | int | `24` | Hình học |
| `y` | int | `700` | Hình học |

### `ActionBar`

- **Tên hiển thị:** Action Bar
- **Nhóm:** DI ĐỘNG
- **Biểu tượng:** `fa5s.window-maximize`
- **Số trường:** 13

| Trường | Kiểu | Mặc định | Nhóm |
| --- | --- | --- | --- |
| `bold` | bool | `true` | Chữ |
| `font_size` | int | `18` | Chữ |
| `text` | str | `Home` | Chữ |
| `h` | int | `56` | Hình học |
| `w` | int | `360` | Hình học |
| `x` | int | `0` | Hình học |
| `y` | int | `28` | Hình học |
| `bg` | str | `#017AFF` | Màu |
| `color` | str | `#FFFFFF` | Màu |
| `fg` | str | `#FFFFFF` | Màu |
| `items` | str | `<|H|S|` | Nội dung |
| `value` | int | `0` | Nội dung |
| `touch` | bool | `true` | Trạng thái |

## Thư viện khối dựng sẵn

Khối là **công thức**, không phải một loại thành phần mới: chèn xong nó thành các thành phần thường, chọn/sửa/xoá từng cái được, và `Ctrl+Z` hoàn tác cả khối trong một bước. Chèn bằng mục **THƯ VIỆN KHỐI** ở cột trái của Designer (nháy đúp hoặc nút *Chèn khối vào màn hình*).

| Khối | Nhóm | Số thành phần | Mô tả |
| --- | --- | --- | --- |
| `product-list` — Danh sách sản phẩm | List | 18 | Mỗi dòng: ảnh thu nhỏ, tiêu đề, mô tả, giá, nút giỏ hàng. |
| `settings-list` — Danh sách cài đặt | List | 5 | Nhóm cài đặt kiểu iOS: tiêu đề mục và các dòng bật/tắt hoặc mũi tên. |
| `detail-header` — Đầu trang chi tiết | Detail | 4 | Nav bar có nút lùi, ảnh lớn, tiêu đề và mô tả. |
| `detail-header-alt` — Đầu trang có Action Bar | Detail | 4 | Như đầu trang chi tiết nhưng dùng Action Bar 56 px có vùng chạm riêng. |
| `search-results` — Kết quả tìm kiếm | Compose | 5 | Ô tìm kiếm, tiêu đề mục và danh sách kết quả có mũi tên chuyển trang. |
| `empty-state` — Trạng thái rỗng | Feedback | 3 | Khối giữa màn hình: ảnh, tiêu đề và gợi ý khi chưa có dữ liệu. |
| `screen-chrome` — Khung màn hình | Chrome | 2 | Tab bar 4 mục và home indicator — khung cho mọi màn hình. |

### Tham số từng khối

- **`product-list`**: `rows=3`, `thumb=72`, `gap=12`
- **`settings-list`**: `rows=4`
- **`detail-header`**: `hero=180`
- **`detail-header-alt`**: `hero=160`
- **`search-results`**: `rows=3`
- **`empty-state`**: `width=360`
- **`screen-chrome`**: `width=360`, `height=780`

Gọi bằng mã: `insert_block(screen, "settings-list", (0, 0), rows=4)` — tên thành phần được làm duy nhất và toạ độ được kẹp vào màn hình.

## Mã C sinh ra

Designer không vẽ bằng widget tree. `generate_c()` phát ra C thuần trên `qeaf_app_api_v6`, chỉ dùng `draw_round_rect`, `draw_text_ex`, `blit_pixels` và `measure_text`. Với mỗi thành phần:

| Thành phần | Hàm vẽ |
| --- | --- |
| `Card` | `draw_round_rect` + đổ bóng theo `elevation` |
| `Image` | `ui_image()` — blit **từng hàng** để có bo góc thật |
| `CartButton` | pill + glyph giỏ + badge có guard `count > 0` |
| `ActionBar` | dải 56 px + hàng nội dung 48 px |
| `Label / SectionHeader` | `draw_text_ex` với màu fg/bg tường minh |
| `TabBar` | pill nền + chỉ báo tab đang chọn |
| `HomeIndicator` | `draw_round_rect` bo pill |

Ảnh thu nhỏ chỉ dùng **số nguyên**: `ui_isqrt` là căn bậc hai bằng dịch bit, `ui_mix565` trộn RGB565 với `t` 0..255. Không có `float`, không có phép chia — `qenlink` không link helper chia trên cổng arm64.

`CartButton` lấy số lượng từ mảng `vqeaf_cart_count[]` của module, **khởi tạo đúng bằng giá trị trong thiết kế**. Để mảng khởi tạo 0 sẽ làm badge hiện trong IDE nhưng biến mất trên máy.

