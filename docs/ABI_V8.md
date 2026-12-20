# ABI v8 — Dịch vụ hệ thống dùng chung (clipboard, IME, cỡ chữ)

ABI v8 là phần bổ sung tương thích ngược của bảng ABI v7. Prefix v2–v7 giữ
nguyên từng byte; module ABI cũ không bị ảnh hưởng. Bảng v8 dài **224 byte**
trên arm64 (2×u32 header + 27 con trỏ), được kiểm tra bằng hằng số kích thước
trong `sdk/rust/src/api.rs` và `qeaf_api_supports_v8()`.

## 1. Bố cục bảng

`qeaf_app_api_v8` giữ 19 field của v7 rồi thêm:

```c
/* Clipboard hệ thống dùng chung (4 loại) */
int  (*clip_set_text)(const char *utf8);
int  (*clip_set_uri)(const char *uri);
int  (*clip_set_file)(const char *sandbox_or_abs_path);
int  (*clip_peek)(int want_kind, char *out, size_t cap);
int  (*clip_count)(void);
void (*clip_clear)(void);

/* Bàn phím hệ thống (IME overlay) */
int  (*ime_request)(qeaf_ime_kind_t kind, const char *initial_utf8);
int  (*ime_poll)(char *out, size_t cap);      /* 0 chờ, 1 xong, -1 huỷ/lỗi */
void (*ime_cancel)(void);

/* Cỡ chữ hệ thống, 85..150 */
int  (*font_scale_percent)(void);
```

Enums:

```c
typedef enum { QEAF_CLIP_TEXT=1, QEAF_CLIP_FILE=2,
               QEAF_CLIP_IMAGE=3, QEAF_CLIP_URI=4 } qeaf_clip_kind_t;
typedef enum { QEAF_IME_TEXT=0, QEAF_IME_NUMERIC=1,
               QEAF_IME_PASSWORD=2 } qeaf_ime_kind_t;
```

## 2. Runtime chọn bảng

| Module `abi_version` | Bảng truyền vào `create()` |
|---|---|
| 2–6 | `qeaf_app_api_v6` (đóng băng, `abi_version = 6`) |
| 7 | `qeaf_app_api_v7` |
| 8 | `qeaf_app_api_v8` |

Module v8 phải import `qeaf_app_api_v8` và đặt `min_api == 8`. Runtime
LinuxViolet chọn bảng theo `abi_version` trong `qeaf-run.c`; `qeaf-sim.exe`
(ABI v2..v9, dựng từ `sdk/simulator/win32`) cũng chọn bảng theo `abi_version`
nên module v8 chạy được cả trên simulator (x86_64) lẫn LinuxViolet.

## 3. Clipboard

- Kho dùng chung của OS: `/opt/state/clipboard.d` (LinuxViolet
  `nova-clipboard`; đổi bằng `NOVA_STATE_DIR` khi test), tối đa **24 mục**
  mới nhất, cùng loại thì đẩy lên đầu; đồng bộ file legacy
  `/opt/state/clipboard`.
- `clip_set_text` / `clip_set_uri`: trả `0` khi lưu, `-1` nếu rỗng/lỗi.
- `clip_set_file`: cần quyền `storage.read`; đường dẫn tương đối được resolve
  trong sandbox app, đường dẫn tuyệt đối phải là file thường.
- `clip_peek(want_kind, out, cap)`: trả `kind > 0` và payload (text/URI hoặc
  đường dẫn đầu tiên của FILE/IMAGE); `0` = trống/không khớp; `-1` = lỗi.
  `want_kind = 0` lấy mục mới nhất bất kỳ.
- `clip_count`: số mục hiện có (0–24).
- `clip_clear`: chỉ dùng cho UI quản lý clipboard của người dùng, không dùng
  như thao tác dọn dẹp trong app.

## 4. Bàn phím hệ thống (IME)

- `ime_request(kind, initial_utf8)` cần quyền `input.receive`; trả request id
  dương, `-1` nếu hệ thống không có IME/đang có request khác.
- LinuxViolet mở bàn phím OS duy nhất (`nova-kb`) dưới dạng **overlay cục bộ
  trong tiến trình `qeaf-run`** (không dùng Unix socket): `qeaf_host.c` giữ
  bộ đệm trường, vẽ `kb_draw_toolbar`/`kb_draw` hoặc panel clipboard
  (`kb_clip_*`) sau khung hình app, và `qeaf-run.c` chuyển các chạm trong
  vùng bàn phím cho overlay thay vì cho app.
  - TEXT: trang chữ, Telex VI khi `/opt/state/kb_vi` bật; toolbar clipboard
    chỉ mở cho TEXT.
  - NUMERIC: trang số; PASSWORD: trang chữ, không Telex, không clipboard,
    không ghi log.
  - `ime_poll`: `0` chờ, `1` xong (UTF-8 trong `out`), `-1` huỷ/lỗi.
  - `ime_cancel`: đóng overlay, huỷ yêu cầu.
- Không cung cấp bàn phím tự vẽ trong app; wrapper C nằm ở
  `framework/application_api/qeaf_os_services.h`.
- Host preview headless (`QEAF_HEADLESS=1`) không bật overlay nên
  `ime_request` trả `-1`; app phải degrade mà không vẽ phím giả.

## 5. Cỡ chữ hệ thống

- `font_scale_percent()` đọc `/opt/state/font_scale` (Cài đặt → Trợ năng và
  Cài đặt → Hiển thị → Tùy chỉnh hiển thị), kẹp **85–150**; mặc định `100`.
- Trên host/runtime không có bảng v8 (v6/v7), wrapper trả `100` và các thao
  tác khác suy giảm rõ ràng (`-1`/0).
- **Không thuộc phạm vi API:** các cài đặt `font_family`, `font_weight`,
  `font_italic` (và zoom bố cục `display_scale` của shell) chưa được truyền
  xuống QEAF ở ABI v8/v9. Chúng do native OS (`nv_text`/`nv_textw`,
  `shell_font`) áp dụng; app QEAF dùng font outline riêng và chỉ nhân cỡ theo
  `font_scale_percent()`. Không đọc trực tiếp `/opt/state/font_*` từ `.qeapp`.
  Nguồn: `D:\os-system\LinuxViolet\docs\fonts.md`.

## 6. Wrapper C / Rust

- C: `qeaf_os_services.h` cung cấp `qeaf_clip_*`, `qeaf_ime_*`,
  `qeaf_font_scale_percent`; gọi được trên mọi `qeaf_app_api_v6 *` nhờ
  `qeaf_api_v8()` kiểm tra size + version.
- Rust: `sdk/rust/src/api.rs` thêm `ApiV8Raw`, `ApiV8` (layout 224 byte) với
  `clip_set_text`, `clip_set_uri`, `clip_set_file`, `clip_peek`, `clip_count`,
  `clip_clear`, `ime_request`, `ime_poll`, `ime_cancel`,
  `font_scale_percent`, cùng toàn bộ API v7.
- Hướng dẫn sử dụng: [KEYBOARD.md](KEYBOARD.md) và
  [OS_SERVICES.md](OS_SERVICES.md).

## 7. Khả dụng runtime

| Runtime | v6 | v7 | v8 | v9 |
|---|---|---|---|---|
| LinuxViolet `qeaf-run` (device/host) | có | có | **có** | có |
| `qeaf-sim.exe` (ABI v2..v9, `sdk/simulator/win32`) | có | có | **có** | có |

Trên simulator, clipboard v8 nằm trong bộ nhớ tiến trình (không dùng chung
`/opt/state/clipboard.d`), IME chạy headless; bản LinuxViolet dùng
`nova-clipboard` thật.

## 8. Không thuộc ABI v8

Audio, mạng/socket tự do, GPU, quyền theo site và sandbox kernel vẫn không có
trong bảng hàm. App vẫn là module native chạy trong tiến trình `qeaf-run`.
