# Dịch vụ hệ thống cho ứng dụng QEAF (ABI v8)

ABI v8 bổ sung ba dịch vụ dùng chung của NovaLinux cho ứng dụng native:
bàn phím hệ thống, clipboard nhiều mục và cỡ chữ hệ thống. ABI v2–v7 giữ
nguyên từng byte; chỉ module khai báo `abi_version: 8` mới nhận bảng
`qeaf_app_api_v8` (224 byte trên arm64).

Header wrapper: `framework/application_api/qeaf_os_services.h`.
Bảng chi tiết: [ABI_V8.md](ABI_V8.md). Bàn phím: [KEYBOARD.md](KEYBOARD.md).

## 1. Clipboard dùng chung

```c
int  qeaf_clip_set_text(const qeaf_app_api_v6 *api, const char *utf8);
int  qeaf_clip_set_uri(const qeaf_app_api_v6 *api, const char *uri);
int  qeaf_clip_set_file(const qeaf_app_api_v6 *api, const char *path);
int  qeaf_clip_peek(const qeaf_app_api_v6 *api, int want_kind,
                    char *out, size_t cap);
int  qeaf_clip_count(const qeaf_app_api_v6 *api);
void qeaf_clip_clear(const qeaf_app_api_v6 *api);
```

- Kho: `/opt/state/clipboard.d` (đổi bằng `NOVA_STATE_DIR` khi test), tối đa
  **24 mục** mới nhất, trùng nội dung thì đẩy lên đầu, đồng bộ file legacy
  `/opt/state/clipboard`. Bốn loại: `QEAF_CLIP_TEXT=1`, `FILE=2`, `IMAGE=3`,
  `URI=4`.
- `clip_set_text/uri`: trả `0` khi lưu, `-1` nếu rỗng/lỗi.
- `clip_set_file`: cần quyền `storage.read`; đường dẫn tương đối resolve
  trong app, đường dẫn tuyệt đối phải là file thường; đuôi ảnh → IMAGE.
- `clip_peek`: trả kind `>0` và payload (text/URI hoặc đường dẫn đầu tiên
  của FILE/IMAGE), `0` = trống/không khớp kind, `-1` = lỗi. `want_kind=0`
  lấy mục mới nhất bất kỳ.
- `clip_clear`: chỉ dành cho UI quản lý clipboard của người dùng; app không
  gọi để “dọn dẹp”.
- Runtime LinuxViolet dùng cùng thư viện `nova-clipboard` với Files,
  browser, launcher và bàn phím hệ thống, nên copy ở app này dán được ở app
  kia và tồn tại qua reboot. Trên `qeaf-sim.exe` (ABI v9) module v8 chạy được
  nhưng clipboard chỉ nằm trong bộ nhớ tiến trình, IME headless.
- **Không bao giờ** đưa mật khẩu/PIN vào clipboard; không tự giữ clipboard
  RAM thay thế.

Ví dụ Sao chép/Dán trong menu nhấn giữ:

```c
static void copy_selection(const char *text, int lo, int hi)
{
    char buf[512];
    int n = hi - lo;
    if(n <= 0 || n >= (int)sizeof(buf)) return;
    memcpy(buf, text + lo, (size_t)n);
    buf[n] = '\0';
    qeaf_clip_set_text(g_api, buf);
}

static void paste_at_caret(void)
{
    char buf[1024];
    int kind = qeaf_clip_peek(g_api, QEAF_CLIP_TEXT, buf, sizeof(buf));
    if(kind <= 0)
        kind = qeaf_clip_peek(g_api, QEAF_CLIP_URI, buf, sizeof(buf));
    if(kind > 0) insert_text(buf);
}
```

## 2. Bàn phím hệ thống

`qeaf_ime_request` / `qeaf_ime_poll` / `qeaf_ime_cancel` — xem chi tiết,
vòng đời và ví dụ ở [KEYBOARD.md](KEYBOARD.md). Tóm tắt:

- Runtime vẽ overlay `nova-kb` ở đáy màn hình; không nằm trong cây UI app.
- `poll`: `0` chờ, `1` xong (UTF-8), `-1` huỷ/lỗi.
- `QEAF_IME_TEXT` bật Telex VI; `NUMERIC` trang số; `PASSWORD` không Telex,
  không log, không có nút Paste/Copy.
- Host preview không có IME: `request` trả `-1`; app degrade, không vẽ phím giả.

## 3. Cỡ chữ hệ thống

```c
int percent = qeaf_font_scale_percent(api); /* 85..150, mặc định 100 */
```

- Đọc một lần lúc khởi động, nhân mọi cỡ chữ Material trước khi gọi
  `draw_text_ex` / `qeaf_md_text*`. Runtime làm tròn xuống bội số 8 px; nên
  quy đổi theo ô 8 px (ví dụ `cells = base/8; cells = (cells*percent+50)/100`).
  Nếu dùng `org.vqeafengine.fonts`, dùng
  `qeaf_fonts_scaled_size(logical, percent)` / `fonts::scaled_size` (xem
  [FONTS_LIBRARY.md](FONTS_LIBRARY.md)).
- Giá trị lưu ở `/opt/state/font_scale` (Cài đặt → Trợ năng và Cài đặt →
  Hiển thị → Tùy chỉnh hiển thị; 5 preset 85/100/115/130/150, file chấp nhận
  70..200). Runtime LinuxViolet đọc và kẹp **85–150**; trên ABI v6/v7 hoặc
  runtime không có bảng v8 wrapper trả `100`. Đổi mức có hiệu lực lần chạy app
  sau; không poll giữa chừng. Không hard-code hệ số zoom khác.
- **Giới hạn phạm vi:** ABI v8/v9 chỉ ánh xạ **cỡ chữ** xuống QEAF. Các cài
  đặt `font_family`, `font_weight`, `font_italic` và zoom bố cục
  `display_scale` của shell chỉ dành cho native OS (`nv_text`/`nv_textw`,
  `shell_font`, `SDP()`); `.qeapp` không có API cho chúng, không được đọc trực
  tiếp `/opt/state/font_*` và không được tuyên bố đã theo cài đặt đó. Nguồn sự
  thật đầy đủ: `D:\os-system\LinuxViolet\docs\fonts.md`.

Ví dụ:

```c
static uint32_t scaled_px(uint32_t base, int percent)
{
    uint32_t cells = base / 8u;
    if(cells == 0u) cells = 1u;
    cells = (cells * (uint32_t)percent + 50u) / 100u;
    if(cells == 0u) cells = 1u;
    return cells * 8u;
}
```

## 4. Menu nhấn giữ + chọn văn bản (UX chuẩn)

1. Nhấn giữ trên văn bản/ô nhập: chọn từ hoặc cả dòng, vẽ highlight và hai
   handle kéo được ở hai đầu vùng chọn.
2. Menu ngữ cảnh tại điểm chạm: `CUT`, `COPY`, `PASTE`, `ALL`.
3. `COPY`/`CUT` → `qeaf_clip_set_text`; `PASTE` → `qeaf_clip_peek` rồi chèn
   thay vùng chọn. Không dùng clipboard nội bộ app.
4. Trong lúc gõ, nút clipboard trên thanh công cụ bàn phím hệ thống mở lịch
   sử clipboard và chèn mục được chọn vào bộ đệm IME (chỉ TEXT).
5. Trường mật khẩu/PIN không có Copy, không hiện lịch sử clipboard.

## 5. Runtime & kiểm chứng

| Runtime | ABI v6 | v7 | v8 |
|---|---|---|---|
| LinuxViolet `qeaf-run` (device / host) | có | có | **có** |
| `qeaf-sim.exe` prebuilt | có | không | không |
| Simulator build từ source | có | có | không |

```powershell
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --config release
python examples\codeeditor-qeapp\tests\test_project.py
```

```bash
# Linux/WSL: runtime host + kiểm tra headless
tools/qeaf/test-host.sh
NOVA_STATE_DIR=/tmp/clip QEAF_HEADLESS=1 tools/qeaf/qeaf-run-host examples/codeeditor-qeapp
```

## 6. Checklist review app QEAF

- [ ] Không có bảng phím/layout/Telex hay file `*_keyboard.h` trong `src/`.
- [ ] Không có clipboard riêng trong RAM; mọi copy/paste qua `qeaf_clip_*`.
- [ ] Mọi cỡ chữ nhân theo `qeaf_font_scale_percent()`.
- [ ] Password/PIN không đi vào clipboard, log hay lịch sử.
- [ ] Module khai báo `abi_version: 8`, import `qeaf_app_api_v8`, và test
      host/runtime cập nhật tương ứng.
