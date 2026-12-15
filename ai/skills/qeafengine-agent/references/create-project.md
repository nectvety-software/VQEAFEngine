# Tạo dự án QEAPP mới

Mục tiêu: từ một thư mục trống ra `.qeapp` chạy được trên `qeaf-sim`, với bằng
chứng framebuffer.

Không dùng MRE, `.vxp`, VXPEmu. Định dạng đích là `.qeapp`, entry là `.qen`.
Không có `rust/`, `qeaf-engine.exe` hay `qeaf-sdk.exe` trong repo này.

## Cách 1 — QEAPP C native (khuyến nghị cho app native)

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create "C:\Users\doxuanhop\Documents\VQEAF Projects\MyApp" `
    --native --arch x86_64 --id org.example.myapp --package-name myapp
```

Hoặc copy `template_qeapp_native/` rồi sửa ba file dưới.

### 1. `manifest.json`

```json
{
  "format": "qeapp",
  "format_version": 2,
  "abi_version": 6,
  "runtime": "native",
  "id": "org.example.myapp",
  "name": "My App",
  "version": "1.0.0",
  "description": "short description",
  "publisher": "Qeafivels Software",
  "author": "you",
  "entry": "native/x86_64/app.qen",
  "icon": "assets/icon.rgba",
  "font": "roboto",
  "min_os": "0.2.0",
  "architecture": ["x86_64"],
  "permissions": ["ui.display"],
  "dependencies": [],
  "signature": null
}
```

Ràng buộc validator:

| Trường | Ràng buộc | Lỗi khi sai |
|---|---|---|
| `format` | `qeapp` | `MANIFEST_INVALID` |
| `format_version` | `2` | `MANIFEST_INVALID` |
| `runtime` | `native` | `MANIFEST_INVALID` |
| `abi_version` | 2–7 (mặc định 6; v7 cho timer/storage) | `MANIFEST_INVALID` |
| `architecture` | đúng 1 phần tử | `MANIFEST_INVALID` |
| `id` | reverse-DNS, `[a-z0-9._-]` | `MANIFEST_INVALID` |
| `version` | `MAJOR.MINOR.PATCH` | `MANIFEST_INVALID` |
| `entry` | an toàn, `.qen` | `MANIFEST_INVALID` |
| `font` | id trong `fonts/font_catalog.json`, hoặc bỏ trống | `font must be one of: …` |

`font` chọn family cho **IDE/designer** và được SDK validate. Sáu id:
`roboto` (mặc định), `google-sans-flex`, `ubuntu`, `kanit`, `prompt`,
`bitcount-single`. Không khai báo thì dùng mặc định. Đổi font = đổi preview,
không đổi runtime: cả `qeaf-sim` và LinuxViolet đều không đọc `manifest.font`
và vẽ face 8×8 ASCII. App muốn TTF phải tự mang font và tự render.

`permissions` phải khai báo đúng thứ app dùng:

| Quyền | Cần cho |
|---|---|
| `ui.display` | mọi app có vẽ |
| `input.receive` | nhận touch |
| `storage.read` / `storage.write` | đọc/ghi file qua API |
| `system.log` | gọi `log_utf8` |

Thiếu `input.receive` thì `on_input` không được gọi dù runtime vẫn gửi sự kiện.

### 2. `packaging/package.json`

```json
{
  "format": "qeapp-packaging",
  "format_version": 1,
  "name": "myapp"
}
```

`name` là tên file gói đầu ra (`build/releases/myapp.qeapp`). Chỉ dùng chữ
thường, số, `-` và `_`.

### 3. `src/main.c`

Khung tối thiểu, freestanding PIC:

```c
#include "qeaf_material.h"

static struct {
    const qeaf_app_api_v6 *api;
    int started;
} g_app;

void *create(const qeaf_app_api_v6 *api)
{
    if (api == NULL || api->abi_version != VQEAF_APP_API_V6_VERSION) return NULL;
    g_app.api = api;
    g_app.started = 0;
    api->log_utf8("myapp: create");
    return &g_app;
}

int start(void *handle)
{
    (void)handle;
    if (g_app.api == NULL) return -1;
    g_app.started = 1;
    g_app.api->log_utf8("myapp: start");
    (void)g_app.api->fill_rounded_rect(0, 0, 720, 1560, 0, QEAF_MD_BACKGROUND);
    qeaf_md_app_bar(g_app.api, 132, "My App", "Material Design");
    return 0;
}

int stop(void *handle)
{
    (void)handle;
    g_app.started = 0;
    if (g_app.api != NULL) g_app.api->log_utf8("myapp: stop");
    return 0;
}
```

Quy tắc bắt buộc của mã native:

- Không `#include <stdio.h>`, không `malloc`, không syscall. Chỉ API table.
- Export `create` là bắt buộc; thiếu → `MODULE_INVALID`.
- Trạng thái đặt trong static, `create` trả con trỏ tới đó.
- Chuỗi là literal, không dựng bằng con trỏ bảng (gây relocation tuyệt đối).
- Trả `-1` khi lỗi thật, không im lặng trả 0.

## Cách 2 — QEAPP Rust native (no_std)

App Rust dùng `sdk/rust/` và scaffold `template_qeapp_rust/`; **không** dùng
`cargo new` và không có crate `qeaf-api` trong repo hiện tại.

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py create "C:\Users\doxuanhop\Documents\VQEAF Projects\MyRustApp" `
    --rust --arch x86_64 --id org.example.rustapp --package-name my-rust-app
```

Lệnh này copy template, bao gồm bản private của `sdk/rust` vào
`MyRustApp/sdk/rust`, và sinh stub `.qen` x86_64.

`src/main.rs` dùng `#![no_std]` ngoài combined crate, `panic = "abort"`,
`QeappApp` và macro `qeapp_app!(YourApp)` để export lifecycle C ABI. `Cargo.toml`
chỉ là metadata cho editor; `cargo build` không tạo `.qen`.

Build:

```powershell
cd "C:\Users\doxuanhop\Documents\VQEAF Projects\MyRustApp"
& "D:\desktop-webapps\VQEAFEngine\.venv\Scripts\python.exe" build.py --config release
```

`qeaf.py build` gọi `sdk/compiler/qenrust.py` (rustc + `qenlink.py`), không dùng
Cargo để đóng gói. Test host cho API Rust:

```powershell
cargo test --manifest-path sdk\rust\Cargo.toml
```

Chọn arm64 cho thiết bị thật bằng `--target arm64`; host `qeaf-sim` chỉ chạy
x86_64.

## Icon

`assets/icon.rgba` phải là **64×64 BGRA, 16384 byte**, không header. PNG cùng
tên chỉ để xem trước; SDK không đọc PNG khi đóng gói.

Kiểm tra nhanh:

```powershell
(Get-Item .\assets\icon.rgba).Length   # 16384
```

Sai kích thước → `MANIFEST_INVALID` hoặc lỗi icon khi pack.

## Build

```powershell
python build.py --config release
```

Kết quả mong đợi:

```text
build\releases\myapp.qeapp
```

`build.py` là shim mỏng gọi `compiler/qecompile.py`, file này resolve SDK:

1. `--sdk PATH/TO/sdk/cli/qeaf.py`
2. `VQEAF_SDK`
3. dò `../sdk/cli/qeaf.py` ngược lên

Nếu báo `SDK not found`, đặt biến:

```powershell
$env:VQEAF_SDK = "C:\Program Files\VQEAFEngine\sdk\cli\qeaf.py"
python build.py --config release
```

## Kiểm tra và chạy

```powershell
cd D:\desktop-webapps\VQEAFEngine
.\.venv\Scripts\python.exe sdk\cli\qeaf.py validate "...\build\releases\myapp.qeapp"
.\.venv\Scripts\python.exe sdk\cli\qeaf.py simulate "...\build\releases\myapp.qeapp" `
    --device violet --screenshot myapp.png
```

PASS khi `lifecycle` có đủ `create start pause resume stop destroy`, `framebuffer
... hash` khác 0, và ảnh panel 1080×2340 mở được đúng bố cục. Không có
`qeaf-engine.exe` để chạy `--bmp`; dùng `qeaf.py simulate --screenshot` hoặc
`qeaf-sim --fb` cho framebuffer thô.

Muốn kiểm touch, chạy `qeaf-sim` trực tiếp với **toạ độ panel**:

```powershell
.\build\qeapp-simulator\qeaf-sim.exe "...\myapp.qeapp" --device violet `
    --touches "840,1950,1;840,1950,0" --fb tap.raw
```

## Mở bằng IDE

Mở VQEAFEngine → **New Project** trỏ tới thư mục dự án, hoặc copy vào
`C:\Users\doxuanhop\Documents\VQEAF Projects\` để IDE tự thấy. Nhấn **Run** để
IDE build và mở máy ảo.

## Checklist trước khi báo xong

- [ ] `manifest.json` đúng format/version/runtime/abi/entry/architecture
- [ ] `font` là id hợp lệ hoặc bỏ trống (không phải đường dẫn `.ttf`)
- [ ] `id` không trùng dự án khác
- [ ] `icon.rgba` đúng 16384 byte
- [ ] `src/main.c` export `create`, không dùng libc (hoặc Rust dùng `sdk/rust`)
- [ ] `qeaf.py validate` in `QEAPP package valid`
- [ ] `qeaf.py simulate` có lifecycle đầy đủ
- [ ] `framebuffer ... hash` khác 0, ảnh panel mở được
- [ ] Nếu có touch: hash/log đổi đúng một trạng thái với toạ độ panel
