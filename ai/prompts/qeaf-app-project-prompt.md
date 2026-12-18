# Prompt: tạo ứng dụng QEAPP native

Tạo hoặc cập nhật một dự án ứng dụng cho **VQEAFEngine / QEAF**. Trước khi viết
mã, đọc template, luồng build, API runtime và mã hiện có. Giữ đúng canvas
720×1560, đúng ABI v6 và đúng cơ chế Material Design.

Không dùng MRE, `.vxp`, VXPEmu, `coremre`, ARM GCC hay S30+. Định dạng đầu ra là
`.qeapp`, entry là `.qen` đúng kiến trúc đích: **x86_64 cho host simulator**,
**arm64 cho điện thoại thật** (xem mục chọn kiến trúc bên dưới).

OS đích duy nhất là **LinuxViolet** (`D:\os-system\LinuxViolet` hoặc
`$env:VQEAF_OS_ROOT`). Không dùng image OS cũ hay đường dẫn tuyệt đối của nó.

## Hợp đồng gói

Mọi dự án phải có:

```text
manifest.json     format=qeapp, format_version=2, runtime=native, abi_version=6
entry             native/<arch>/app.qen  (x86_64 cho host, arm64 cho thiết bị)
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

Không khai báo quyền không dùng.

## Chọn kiến trúc `.qeapp`: x86_64 hay arm64

Kiến trúc phải khớp **nơi chạy**, không phải nơi dev:

| Đích chạy | `architecture` | `entry` | Lệnh build |
|---|---|---|---|
| Host Windows: `qeaf-run-host.exe`, `qeaf-sim` | `x86_64` | `native/x86_64/app.qen` | `qeaf.py build <project> --target x86_64` |
| Điện thoại LinuxViolet (Redmi Note 7 Pro, arm64/aarch64) | `arm64` | `native/arm64/app.qen` | `qeaf.py build <project> --target arm64` |

Quy tắc:

- Dev/test trên máy Windows dùng `x86_64`; muốn cài lên điện thoại phải build
  `arm64`.
- `--target` chỉ đổi manifest **bên trong gói**, không sửa `manifest.json` trên
  đĩa. Khi target khác kiến trúc manifest nguồn, tên file có hậu tố
  `-arm64`/`-x86_64`; **manifest trong `.qeapp` là nguồn sự thật**, không đoán
  theo tên file.
- Không cài gói `x86_64` lên máy `arm64`: loader báo `ARCH_UNSUPPORTED`
  ("Ứng dụng chỉ hỗ trợ kiến trúc x86_64; thiết bị này cần arm64").
- Không chạy module `arm64` trên `qeaf-sim`/host `x86_64`.
- Cần cả hai đích thì build hai lần, `qeaf validate` từng gói, và ghi rõ gói nào
  dùng cho host, gói nào cho thiết bị.
- Không tuyên bố hỗ trợ `arm64` khi chỉ build `x86_64` (và ngược lại).
- Prebuilt `native/<arch>/app.qen` phải đúng kiến trúc; nếu không, xoá để SDK
  build lại từ `src/`.
- Kiểm tra nhanh manifest trong gói:

  ```powershell
  python -c "import zipfile,json; m=json.loads(zipfile.ZipFile(r'app.qeapp').read('manifest.json')); print(m['architecture'], m['entry'])"
  ```

## Khởi động và vẽ chia lát

`start()` chỉ vẽ splash rẻ rồi trả về; việc nặng chia thành job nhỏ trong
`on_tick` (ABI v7+) với ngân sách mỗi tick. Không decode font/asset lớn, không
dựng toàn bộ UI đồng bộ trước khung đầu. Cache độ đo/dữ liệu đã parse và chỉ vẽ
lại vùng dirty. Chi tiết, mẫu code và quy trình phát triển:
`ai/prompts/app-splash-incremental-render-prompt.md`.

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

`qeaf.py simulate` chạy trên host `x86_64`, nên chỉ dùng gói `x86_64`. Gói
`arm64` kiểm bằng `qeaf validate` rồi cài trên thiết bị arm64; không chạy nó
trên simulator `x86_64`.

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
