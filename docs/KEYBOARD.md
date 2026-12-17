# Bàn phím hệ thống cho ứng dụng QEAF (ABI v8)

NovaLinux chỉ có **một** bàn phím nhập liệu: bàn phím hệ thống `nova-kb`
(`tools/ui-kit/nova-kb.{c,h}`). Mọi ứng dụng QEAF phải nhập văn bản qua
runtime ABI v8; ứng dụng **không được** tự vẽ bàn phím, tự định nghĩa bảng
phím chữ/số hay tự viết Telex.

## 1. API (C và Rust)

Header wrapper: `framework/application_api/qeaf_os_services.h`. Mọi hàm nhận
con trỏ bảng API mà `create()` được truyền vào:

```c
int  qeaf_ime_request(const qeaf_app_api_v6 *api,
                      qeaf_ime_kind_t kind, const char *initial_utf8);
int  qeaf_ime_poll(const qeaf_app_api_v6 *api, char *out, size_t cap);
void qeaf_ime_cancel(const qeaf_app_api_v6 *api);
```

- `kind`: `QEAF_IME_TEXT` (trang chữ, Telex tiếng Việt khi bật VI),
  `QEAF_IME_NUMERIC` (trang số/ký tự cho PIN/IP), `QEAF_IME_PASSWORD`
  (trang chữ, **không** Telex, không ghi log).
- `qeaf_ime_request`: mở bàn phím với nội dung ban đầu (tối đa 159 byte
  trong runtime LinuxViolet). Trả id dương khi đã mở; `-1` khi không có bàn
  phím hệ thống, thiếu quyền `input.receive`, hoặc đang có yêu cầu khác.
- `qeaf_ime_poll`: gọi mỗi khung hình (hoặc trong `on_tick`) khi đang có yêu
  cầu. `0` = đang chờ, `1` = người dùng xác nhận (UTF-8 trong `out`),
  `-1` = huỷ/lỗi.
- `qeaf_ime_cancel`: đóng bàn phím và huỷ yêu cầu hiện tại.

Trên thiết bị, `qeaf-run` vẽ bàn phím OS dưới dạng **overlay** sau khung hình
app (dùng đúng `kb_rows`/`kb_layout`/`kb_hit`/`kb_telex_*`), chiếm khoảng
564 px canvas ở đáy 720×1560. Runtime ăn các chạm nằm trong vùng bàn phím;
app chỉ nhận chạm phía trên. Bàn phím có nút Paste tích hợp lịch sử clipboard
hệ thống cho trường TEXT.

## 2. Vòng đời một yêu cầu

```c
/* 1. Người dùng chạm vào trường nhập: mở bàn phím */
if(qeaf_ime_request(api, QEAF_IME_TEXT, current_text) > 0)
    g_ime_open = 1;

/* 2. Mỗi tick (v8 có on_tick) hoặc mỗi khung hình: poll */
if(g_ime_open) {
    char out[160];
    int r = qeaf_ime_poll(api, out, sizeof(out));
    if(r == 1) {
        g_ime_open = 0;
        set_field_text(out);      /* thay nội dung trường */
    } else if(r < 0) {
        g_ime_open = 0;           /* người dùng huỷ: giữ nội dung cũ */
    }
}
```

- Chỉ một trường sở hữu bàn phím tại một thời điểm.
- Khi rời màn hình/pause/destroy, gọi `qeaf_ime_cancel`.
- Nút Enter/✓ của bàn phím là điểm kết thúc nhập. Không đặt nút submit
  chính trong vùng bàn phím (564 px cuối canvas 720×1560).
- **Host preview không có bàn phím hệ thống**: `qeaf_ime_request` trả `-1`.
  App phải degrade nhẹ nhàng (hiện thông báo, tiếp tục dùng phím cứng nếu
  có) và tuyệt đối không vẽ bàn phím thay thế.

## 3. Ví dụ tối thiểu (trường tên file)

```c
#include "qeaf_os_services.h"

static const qeaf_app_api_v6 *g_api;
static char g_name[32];
static int g_ime;

static void name_tapped(void)
{
    if(qeaf_ime_request(g_api, QEAF_IME_TEXT, g_name) > 0)
        g_ime = 1;
    else
        g_api->log_utf8("OS keyboard unavailable");
}

int on_tick(void *h, uint64_t now_ms, uint32_t dt_ms)
{
    (void)h; (void)now_ms; (void)dt_ms;
    if(g_ime) {
        char out[160];
        int r = qeaf_ime_poll(g_api, out, sizeof(out));
        if(r == 1) { copy_name(out); g_ime = 0; redraw(); }
        else if(r < 0) { g_ime = 0; redraw(); }
    }
    return 0;
}
```

## 4. Chọn văn bản, con trỏ và Sao chép/Dán (trách nhiệm của app)

- Nhấn giữ trên văn bản: app tự bôi đen từ/dòng, vẽ **hai handle** ở hai
  đầu vùng chọn (kéo được để đổi `sel_a`/`sel_b`), và vẽ menu ngữ cảnh tại
  điểm chạm: `CUT`, `COPY`, `PASTE`, `ALL`.
- `COPY`/`CUT` phải ghi qua `qeaf_clip_set_text`; `PASTE` phải đọc qua
  `qeaf_clip_peek` (TEXT/URI hoặc payload đường dẫn) — xem
  [OS_SERVICES.md](OS_SERVICES.md).
- Vùng bàn phím hệ thống (564 px cuối canvas) chỉ dùng cho nội dung không
  tương tác; mọi toolbar soạn thảo riêng của app (Tab, mũi tên, Undo, Run…)
  phải nằm phía trên vùng đó.
- Trường PASSWORD/PIN không có Copy, không đưa vào clipboard, không ghi log.

## 5. Quy tắc bắt buộc cho AI agent / lập trình viên app

1. **KHÔNG** vẽ bàn phím, không định nghĩa layout phím chữ/số, không viết
   Telex trong app. Chỉ dùng `qeaf_ime_*`.
2. **KHÔNG** giữ clipboard riêng trong RAM; chỉ dùng `qeaf_clip_*`.
3. **KHÔNG** hard-code hệ số phóng chữ; đọc `qeaf_font_scale_percent()` một
   lần lúc khởi động và nhân mọi cỡ chữ Material theo nó.
4. Trên host preview thiếu IME: báo trạng thái và giữ nhập liệu bằng phím
   cứng/danh sách chọn nếu có; không dựng bàn phím giả.
5. Ví dụ chuẩn: `examples/codeeditor-qeapp` (ABI v8). File bàn phím cũ của
   nó đã chuyển vào `legacy/` và bị test chặn không cho quay lại `src/`.

## 6. Kiểm chứng

```powershell
python sdk\cli\qeaf.py build examples\codeeditor-qeapp --config release
python examples\codeeditor-qeapp\tests\test_project.py
```

Trên Linux/WSL (runtime LinuxViolet, với overlay `nova-kb` thật; trên
`qeaf-sim` IME chỉ chạy headless):

```bash
tools/qeaf/test-host.sh                      # runtime host + ABI v7 probe
QEAF_HEADLESS=1 tools/qeaf/qeaf-run-host examples/codeeditor-qeapp
```
