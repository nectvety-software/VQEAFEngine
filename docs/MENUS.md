# Menus: select field, popup và context menu

Thư viện `.vqe` `org.vqeafengine.menu`: `framework/application_api/qeaf_menu.h`,
header-only C11 freestanding.

Component gồm:

- **Select field** có floating label cắt vào viền, giá trị đang chọn và caret
  lên/xuống;
- **Popup menu** danh sách item với row highlight, dấu check, separator,
  item disabled và mũi tên submenu;
- **Context menu** với icon đầu hoặc cuối dòng (app cung cấp icon callback);
- **2 theme**: soft pink và light blue/grey, giống bộ ảnh tham chiếu.

Chữ dùng **qeaf_fonts.h** (Inter outline), không dùng font pixel 8×8.

## Select field

```c
qeaf_select_t field = qeaf_select(100, 100, 300, 56, "Label", "Item 2");
field.open = 1;
qeaf_select_draw(api, &field, &theme);
if(qeaf_select_hit(&field, event->x, event->y)) { /* mở menu */ }
```

Label được vẽ đè lên viền với nền `theme.canvas` để tạo khoảng hở đúng kiểu
Material outlined field.

## Popup / context menu

```c
qeaf_menu_t menu;
qeaf_menu_init(&menu);
qeaf_menu_add(&menu, "Item 1", 0, QEAF_MENU_FLAG_ENABLED);
qeaf_menu_add(&menu, "Item 2", 0, QEAF_MENU_FLAG_ENABLED | QEAF_MENU_FLAG_CHECKED);
qeaf_menu_add(&menu, "Create", 3, QEAF_MENU_FLAG_ENABLED | QEAF_MENU_FLAG_SUBMENU);
qeaf_menu_add(&menu, "", 0, QEAF_MENU_FLAG_SEPARATOR);
menu.open = 1;
qeaf_menu_layout(&menu, field.x, field.y, field.w, field.h, field.w,
                 SCREEN_W, SCREEN_H);
qeaf_menu_draw(api, &menu, &theme, icon_cb, user);
```

- `qeaf_menu_layout()` đặt panel dưới anchor; nếu tràn đáy thì lật lên trên,
  kẹp hai biên, và giới hạn chiều cao theo màn hình (scroll khi quá dài).
- `qeaf_menu_hit()` trả index item hoặc `-1`.
- `qeaf_menu_touch()`: nhấn/nhả cùng item → `SELECT`; item có
  `QEAF_MENU_FLAG_SUBMENU` → `SUBMENU`; nhấn ra ngoài rồi nhả → `CLOSE`.
- `qeaf_menu_key()`: `UP/DOWN` di chuyển (bỏ qua separator/disabled),
  `ENTER` chọn, `ESCAPE` đóng.
- `qeaf_menu.chosen` là item vừa chọn.

## Icon callback

```c
typedef void (*qeaf_menu_icon_fn)(const qeaf_app_api_v6 *api, int32_t icon,
                                  int32_t cx, int32_t cy, int32_t size,
                                  uint16_t fg, uint16_t bg, void *user);
```

App tự vẽ icon (Material, bitmap, …) tại vị trí component chỉ định. Với
`theme.icon_right = 1` icon nằm cuối dòng (context menu), ngược lại nằm đầu
dòng.

## Theme

```c
qeaf_menu_theme_t soft = qeaf_menu_theme_soft();   /* row hồng, icon phải */
qeaf_menu_theme_t light = qeaf_menu_theme_light(); /* row xám, icon trái */
```

## API

| Nhóm | Hàm |
| --- | --- |
| Field | `qeaf_select`, `qeaf_select_hit`, `qeaf_select_draw` |
| Item | `qeaf_menu_init`, `_clear`, `_add`, `_item`, `_set_item` |
| Layout | `qeaf_menu_layout`, `_rect`, `_row_y`, `_hit` |
| Input | `qeaf_menu_touch`, `_key` |
| Draw | `qeaf_menu_draw`, `_triangle`, `_check` |
| Theme | `qeaf_menu_theme_soft`, `_light` |

## Giới hạn

- Một panel một lúc; app tự mở panel submenu thứ hai khi nhận `SUBMENU`.
- Không có scrollbar kéo tay; scroll do bàn phím/lập trình.
- Icon không nằm trong thư viện: app cung cấp callback.
- Không đọc framebuffer: shadow là màu theme, không alpha thật.
- Không tự đóng khi app mất focus; app gọi `menu.open = 0`.

## Kiểm thử

`product/vqeafengine/test_menu.py`: probe C kiểm select hit/draw, layout
`100,162 300×336`, hit row, chọn bằng touch, phím di chuyển/chọn submenu,
disabled, bỏ qua separator, đóng khi chạm ngoài, lật panel lên và kẹp ngang,
đếm lệnh vẽ + số icon callback, so hai theme. Header compile freestanding cho
`x86_64-linux-gnu` và `aarch64-linux-musl` với `-Werror`.
