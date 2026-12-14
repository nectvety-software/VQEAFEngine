# Prompt: tạo ứng dụng QEAPP native

Tạo hoặc cập nhật một dự án ứng dụng cho **VQEAFEngine / QEAF**. Trước khi viết
mã, đọc template, luồng build, API runtime và mã hiện có. Giữ đúng canvas
720×1560, đúng ABI v6 và đúng cơ chế Material Design.

Không dùng MRE, `.vxp`, VXPEmu, `coremre`, ARM GCC hay S30+. Định dạng đầu ra là
`.qeapp`, entry là `.qen` x86_64.

## Hợp đồng gói

Mọi dự án phải có:

```text
manifest.json     format=qeapp, format_version=2, runtime=native, abi_version=6
entry             native/x86_64/app.qen
icon              assets/icon.rgba, 64x64 BGRA, 16384 byte
packaging/        package.json với format=qeapp-packaging, format_version=1
```

`permissions` phải khai báo đúng nhu cầu thật:

| Quyền | Cần cho |
|---|---|
| `ui.display` | mọi app có vẽ |
| `input.receive` | nhận touch |
| `storage.read` | đọc file qua `read_file` |
| `storage.write` | ghi file |
| `system.log` | `log_utf8` |

Không khai báo quyền không dùng. Không tuyên bố hỗ trợ arm64 khi chỉ build
x86_64.

## Cấu trúc mã native

App C là **freestanding PIC**: không libc, không syscall, không widget tree.

```c
void *create(const qeaf_app_api_v6 *api);  // bắt buộc, trả handle
int   start(void *handle);                 // vẽ khung đầu tiên
int   pause(void *handle);
int   resume(void *handle);
int   stop(void *handle);
int   destroy(void *handle);
int   on_input(void *handle, const qeaf_input_event *event);
```

Quy tắc:

- Trạng thái đặt trong static, `create` trả con trỏ tới đó.
- `create` trả `NULL` nếu `api == NULL` hoặc `api->abi_version` sai.
- Chuỗi dùng literal; không dựng chuỗi bằng bảng con trỏ (gây relocation tuyệt đối).
- Mọi truy cập OS đi qua API table, không tự mở file hay cấp phát.
- Trả `-1` khi lỗi thật. Không nuốt lỗi.

## Giao diện: Material Design

Dùng hằng số trong `qeaf_material.h`, không hardcode màu.

- Thang chữ: `CAPTION 16`, `LABEL 20`, `BODY 24`, `TITLE 32`, `HEADLINE 48`,
  `DISPLAY 64`. Nội dung chính không nhỏ hơn `BODY`.
- Màu: `QEAF_MD_PRIMARY`, `QEAF_MD_BACKGROUND`, `QEAF_MD_SURFACE`,
  `QEAF_MD_ON_SURFACE`, `QEAF_MD_ON_VARIANT`, `QEAF_MD_OUTLINE`,
  `QEAF_MD_ERROR`.
- Bán kính: `RADIUS_SM 8`, `RADIUS_MD 16`, `RADIUS_LG 28`, `RADIUS_PILL 999`.
- Khoảng cách: `SPACE_1..SPACE_5` = 4, 8, 16, 24, 32.
- Elevation: `NONE`, `LOW`, `MEDIUM`, `HIGH`.

Thứ tự vẽ: nền → elevation → card → text → button. Vẽ card sau text sẽ che chữ.

Chữ phải dùng `draw_text_ex` (có foreground và background rõ ràng) hoặc helper
`qeaf_md_text`. `draw_text` cũ dùng màu mặc định và có thể cho chữ trắng trên
nền trắng.

Bố cục chuẩn: app bar cao 132 px, nội dung bắt đầu từ y≈180, lề ngang 48 px,
vùng nội dung rộng 624 px.

## Danh sách dài và cuộn

Nếu màn hình có danh sách:

```c
static qeaf_md_list_view_t g_list = { 0, VIEW_H, 0 };
```

- Cập nhật `content_h = row_count * ROW_H`.
- Cuộn bằng `qeaf_md_list_scroll(&g_list, dy)`; hàm đã clamp.
- Chỉ vẽ dòng trong `[first, last)` lấy từ `qeaf_md_list_visible`.
- Vẽ scrollbar bằng `qeaf_md_scrollbar` khi `content_h > view_h`.
- Load-more khi gần cuối; log rõ `loaded more`, không tăng vô hạn.
- Không cấp phát theo từng khung hình.

## Input

`on_input` chỉ được gọi khi manifest có `input.receive`.

- Toạ độ là **canvas 720×1560**.
- Chỉ xử lý khi `event.pressed != 0` nếu app cần tap.
- Mỗi tap phải tạo đúng **một** thay đổi trạng thái, và phải log thay đổi đó.
- Hit-test theo vùng chữ nhật rõ ràng; không dựa vào thứ tự vẽ.

## Lưu trữ

Nếu cần dữ liệu tồn tại qua lần chạy sau:

- Dùng `storage.read` / `storage.write`.
- Ghi vào file tạm, commit, rồi đổi tên — không ghi đè trực tiếp file đang dùng.
- Header có phiên bản và kiểm tra độ dài payload chính xác.
- Nếu ghi thất bại, app vẫn chạy với trạng thái trong bộ nhớ; không crash.
- Lưu ở mốc chuyển màn hình hoặc theo khoảng đo, không mỗi khung hình.

## Kiểm chứng bắt buộc

Không báo xong nếu chưa chạy gói thật.

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "...\build\releases\app.qeapp"
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate "...\app.qeapp" `
    --device violet --screenshot out.png
```

Điều kiện PASS:

1. `validate` in `QEAPP package valid`.
2. Lifecycle đủ `create start pause resume stop destroy`.
3. `framebuffer ... hash` khác `0x00000000` và khác canvas trắng.
4. Ảnh panel `out.png` mở được, đúng bố cục yêu cầu.
5. `log` có dòng do app tự phát.

Với tính năng touch, `qeaf.py simulate` không có cờ touch — chạy `qeaf-sim`
trực tiếp với **toạ độ panel** (canvas × 1.5):

```powershell
# trước
.\build\qeapp-simulator\qeaf-sim.exe "...\app.qeapp" --device violet --fb before.raw

# chạm canvas (360,1162) -> panel (540,1743)
.\build\qeapp-simulator\qeaf-sim.exe "...\app.qeapp" --device violet `
    --touches "540,1743,1;540,1743,0" --fb after.raw
```

Hai `framebuffer ... hash` phải khác nhau và có đúng một dòng log chuyển trạng
thái. `--fb` ghi XRGB8888 canvas theo thứ tự byte B, G, R, X.

Với thay đổi ABI hoặc Rust app SDK, chạy thêm:

```powershell
cargo test --manifest-path sdk\rust\Cargo.toml
cargo test --locked
```

Không có `rust/bin/qeaf-engine.exe` hay `qeaf-sdk.exe` trong repo này; đừng dùng
chúng làm bằng chứng.

## Báo cáo

Nêu: file đã sửa, lệnh đã chạy, output thật (lifecycle, hash, log), kích thước
gói, và giới hạn còn lại. Không dán toàn bộ log; chỉ trích dòng quyết định.

Không được: tuyên bố PASS dựa trên `cargo check`, dựa trên ảnh không có hash,
hoặc dựa trên việc "code trông đúng".
