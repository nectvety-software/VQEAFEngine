# KEYBOARD_PROMPT — một bàn phím hệ điều hành cho mọi ứng dụng QEAF

> **Trạng thái: đã triển khai ở ABI v8 / SDK 0.1.0.** Đặc tả API và ví dụ
> đầy đủ: [KEYBOARD.md](KEYBOARD.md). Tài liệu này là prompt/ràng buộc cho
> AI agent và người phát triển khi tạo hoặc sửa ứng dụng QEAF: **không bao
> giờ tự vẽ thêm bàn phím ngoài bàn phím của hệ điều hành.**

## Nguồn sự thật trên NovaLinux (đã kiểm chứng)

- Người dùng chỉ có một bàn phím nhập liệu: `tools/ui-kit/nova-kb.{c,h}`
  — `kb_rows()` (trang 0 chữ, trang 1 số/ký tự), hình học
  `kb_layout()`/`kb_key_box()`/`kb_hit()`, Telex tiếng Việt `kb_telex_*`.
- Shell VQE vẽ bằng `vq_kb_draw_geo()` (`tools/shell-vq/screens_chrome.c`);
  launcher/browser/Files dùng `kb_draw()`/`kb_draw_toolbar()`; thanh công cụ
  có nút Clipboard mở lịch sử `nova-clipboard` dùng chung.
- Runtime QEAF LinuxViolet (`tools/qeaf/qeaf_host.c`, `qeaf-run.c`) vẽ cùng
  bàn phím đó dưới dạng **overlay** khi app gọi `qeaf_ime_request`, và chuyển
  chạm trong vùng bàn phím cho overlay thay vì cho app. Không còn đường Unix
  socket `/run/nova-ime.sock` cho app QEAF.
- Ứng dụng QEAF dùng wrapper trong `framework/application_api/qeaf_os_services.h`
  (`qeaf_ime_request/poll/cancel`, `qeaf_clip_*`, `qeaf_font_scale_percent`)
  trên bảng `qeaf_app_api_v8`.
- `examples/codeeditor-qeapp` đã chuyển sang ABI v8: không còn
  `src/qeaf_keyboard.*` (đã chuyển vào `legacy/` và bị test chặn), nhập liệu
  qua `qeaf_ime_*`, copy/paste qua `qeaf_clip_*`, cỡ chữ theo
  `qeaf_font_scale_percent()`, nhấn giữ có highlight + 2 handle kéo được +
  menu `CUT/COPY/PASTE/ALL`.

## Hợp đồng API (ABI v8)

```c
typedef enum { QEAF_IME_TEXT = 0, QEAF_IME_NUMERIC = 1,
               QEAF_IME_PASSWORD = 2 } qeaf_ime_kind_t;

int  qeaf_ime_request(const qeaf_app_api_v6 *api,
                      qeaf_ime_kind_t kind, const char *initial_utf8);
int  qeaf_ime_poll(const qeaf_app_api_v6 *api, char *out, size_t cap);
void qeaf_ime_cancel(const qeaf_app_api_v6 *api);
```

- `qeaf_ime_request`: trả id dương khi đã mở bàn phím, `-1` khi không có
  bàn phím hệ thống / thiếu quyền / đang có yêu cầu khác. Chỉ một trường mở
  bàn phím tại một thời điểm.
- `qeaf_ime_poll`: `0` đang chờ, `1` xong (text UTF-8 trong `out`),
  `-1` người dùng huỷ. Gọi mỗi tick (`on_tick`) hoặc mỗi khung hình.
- `qeaf_ime_cancel`: đóng bàn phím, huỷ yêu cầu.
- `QEAF_IME_TEXT`: trang chữ + Telex VI (khi bật VI). `NUMERIC`: trang số.
  `PASSWORD`: trang chữ, **không** Telex, không clipboard, không ghi log.
- Overlay chiếm khoảng **564 px cuối canvas 720×1560**. App không đặt nút
  submit chính trong vùng này; toolbar soạn thảo riêng (Tab, mũi tên, Undo,
  Delete, Return, Run) đặt phía trên vùng bàn phím.
- Host preview headless không có bàn phím hệ thống: `qeaf_ime_request` trả
  `-1`; app degrade nhẹ nhàng, **không vẽ bàn phím giả**.

## Quy tắc bắt buộc cho app QEAF

- **Không tự vẽ bàn phím.** Không định nghĩa bảng phím chữ/số, không tự xử
  lý Telex, không tự đặt phím Enter/Backspace làm nhập liệu chính.
- Chỉ dùng `qeaf_ime_*` cho nhập văn bản; nút Enter/✓ của bàn phím hệ thống
  là điểm kết thúc nhập.
- Mọi Sao chép/Cắt/Dán đi qua `qeaf_clip_*` (kho hệ thống dùng chung nhiều
  mục) — xem [OS_SERVICES_PROMPT.md](OS_SERVICES_PROMPT.md) và
  [OS_SERVICES.md](OS_SERVICES.md). Không giữ clipboard riêng.
- Cỡ chữ của app nhân theo `qeaf_font_scale_percent()` (85–150, mặc định
  100), đọc một lần lúc khởi động. ABI v8/v9 chỉ truyền cỡ chữ; family/weight/
  italic của OS là cài đặt native, không có API cho `.qeapp` (xem
  `ai/prompts/font-no-pixel-prompt.md`,
  `D:\os-system\LinuxViolet\docs\fonts.md`).
- Menu nhấn giữ do app vẽ được phép: bôi đen vùng chọn, vẽ hai handle ở hai
  đầu để kéo chỉnh, menu `CUT/COPY/PASTE/ALL` gọi `qeaf_clip_*`. Trường mật
  khẩu/PIN không có Copy và không đưa dữ liệu vào clipboard/lịch sử.

## Checklist review

1. Trong `src/` không có file `*keyboard*`, không có `kb_layout/kb_rows/kb_draw`,
   không có bảng phím hay xử lý Telex tự viết.
2. Có `qeaf_ime_request` + `qeaf_ime_poll` (+ `qeaf_ime_cancel` khi rời
   màn hình/pause/destroy) và degrade khi `request` trả `-1`.
3. Có xử lý nhấn giữ: highlight vùng chọn, handle hai đầu, menu Copy/Paste
   gọi `qeaf_clip_*`.
4. Mọi cỡ chữ đi qua `qeaf_font_scale_percent()`.
5. Test host/runtime cập nhật theo ABI v8; gói khai báo `abi_version: 8` và
   import `qeaf_app_api_v8`.

## Nguồn sự thật (single source of truth)

| Thành phần | Vị trí |
|---|---|
| Layout phím, hình học, hit-test, Telex | LinuxViolet `tools/ui-kit/nova-kb.{c,h}` |
| Vẽ bàn phím cho shell VQE | LinuxViolet `tools/shell-vq/screens_chrome.c` (`vq_kb_draw_geo`) |
| Overlay bàn phím cho app QEAF | LinuxViolet `tools/qeaf/src/qeaf_host.c` + `qeaf-run.c` |
| API cho app QEAF | VQEAFEngine `framework/application_api/qeaf_os_services.h`, `docs/KEYBOARD.md` |
| Ví dụ chuẩn ABI v8 | VQEAFEngine `examples/codeeditor-qeapp` |
| Quy tắc agent | `ai/skills/qeafengine-agent/SKILL.md` (luật 13) + `references/os-services.md` |
