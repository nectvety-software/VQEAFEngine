# KEYBOARD_PROMPT — một bàn phím hệ điều hành cho mọi ứng dụng QEAF

> Đây là prompt đặc tả bàn phím hệ thống của NovaLinux dành cho việc phát
> triển VQEAFEngine. Mọi runtime, ví dụ và ứng dụng QEAF phải tuân theo văn
> bản này; khi có xung đột với mã cũ trong cây (ví dụ
> `examples/codeeditor-qeapp/src/qeaf_keyboard.h`), văn bản này thắng.

## Bối cảnh đã kiểm chứng trên máy thật

- NovaLinux (Redmi Note 7 Pro `violet`) là Linux thuần, không Android
  Framework. Bàn phím hệ thống duy nhất nằm ở `tools/ui-kit/nova-kb.c`
  (LinuxViolet): dữ liệu phím `kb_rows()` (trang 0 chữ, trang 1 số/ký tự),
  hình học `kb_layout()`/`kb_key_box()`/`kb_hit()`, bộ gõ Telex tiếng Việt
  `kb_telex_*`, và hai cách vẽ dùng chung một hình học: `kb_draw()` cho app
  dùng nova-ui, `vq_kb_draw_geo()` (shell-vq `screens_chrome.c`) cho shell VQE.
- Shell VQE đã dùng một bàn phím này cho mọi màn nhập liệu: Wi-Fi (mật khẩu,
  IP), thư mục (đổi tên trang chữ, PIN trang số). Launcher cũ và browser dùng
  `kb_draw()` với cùng `kb_rows`/`kb_layout`.
- Đường xin nhập văn bản cho app Linux native đã có từ thời launcher:
  Unix socket `/run/nova-ime.sock` — client gửi `TEXT\n`, đọc `OK <text>\n`
  hoặc `CANCEL\n` (`tools/launcher/launcher.c`, `ime_start`/`ime_poll`/
  `ime_finish`).
- Khoảng trống hiện tại: `framework/application_api/qeaf_api.h` **chưa có**
  API nhập văn bản, nên ví dụ Code Editor phải tự vẽ bàn phím riêng
  (`qeaf_keyboard.h`). Đây là điều phải chấm dứt.

## Mục tiêu

1. Mọi app QEAF nhập văn bản qua **bàn phím hệ thống** do runtime mở, không
   tự vẽ bàn phím, không tự định nghĩa layout phím, không tự viết Telex.
2. Thêm API IME vào VQEAFEngine theo đúng prompt dưới đây, ở lần tăng phiên
   bản ABI tiếp theo (không phá ABI v6 hiện tại).
3. Host preview (máy tính) vẫn hoạt động: không có bàn phím hệ thống thì
   runtime dùng nhập liệu của môi trường host.

## Prompt triển khai cho VQEAFEngine (dán nguyên văn khi giao việc)

```
Trong repo VQEAFEngine, hãy thêm hỗ trợ nhập văn bản bằng bàn phím hệ thống
của NovaLinux và cấm các ứng dụng tự vẽ bàn phím:

1. API công khai (framework/application_api/qeaf_api.h, chỉ cộng thêm,
   không đổi chữ ký cũ; tăng phiên bản ABI tối thiểu tương ứng):
     typedef enum { QEAF_IME_TEXT = 0, QEAF_IME_NUMERIC = 1,
                    QEAF_IME_PASSWORD = 2 } qeaf_ime_kind_t;
     /* Mở bàn phím hệ thống cho một trường nhập. Trả id > 0 khi đã mở,
      * -1 khi không mở được. Chỉ một yêu cầu tại một thời điểm. */
     int qeaf_ime_request(qeaf_ime_kind_t kind, const char *initial_utf8);
     /* 0 = đang chờ, 1 = xong (ghi UTF-8 vào out), -1 = người dùng huỷ. */
     int qeaf_ime_poll(char *out, size_t cap);
     /* Đóng bàn phím nếu đang mở; huỷ từ phía app. */
     void qeaf_ime_cancel(void);

2. Runtime Linux (qeaf-run chạy trên máy, cùng đường với host nova-ui):
   khi app gọi qeaf_ime_request, runtime vẽ bàn phím hệ thống dùng chung
   hình học của NovaLinux (kb_rows/kb_layout/kb_hit/kb_telex của nova-kb:
   trang chữ cho TEXT và PASSWORD, trang số cho NUMERIC; Telex VI chỉ áp
   dụng cho TEXT, tuyệt đối không áp cho PASSWORD và NUMERIC) và trả kết
   quả qua qeaf_ime_poll. Bàn phím chiếm phần đáy màn hình, vẽ sau cùng
   trên khung hình app (overlay), không nằm trong cây node của app.
   Trường PASSWORD: runtime không trả text qua log/chẩn đoán nào cả.

3. Host preview: qeaf_ime_request trả -1 (không có bàn phím hệ thống) để
   app tự xử lý trường hợp không có IME; không được âm thầm vẽ phím giả.

4. Cập nhật ví dụ Code Editor: nhập văn bản thường (tên file, tìm kiếm)
   bằng qeaf_ime_request; xoá việc tự vẽ hàng phím chữ/số. Hàng phím soạn
   thảo riêng của editor (mũi tên, Tab, Undo, Run) là thanh công cụ của
   ứng dụng, được giữ lại phía trên bàn phím hệ thống - đó không phải
   bàn phím nhập liệu.

5. Tài liệu: thêm docs/KEYBOARD.md mô tả API trên, quy ước obsrver/poll
   trong vòng lặp vẽ của app và ví dụ tối thiểu 30 dòng; thêm test host
   cho trạng thái chờ/xong/huỷ của qeaf_ime_poll bằng fake backend.

6. Ràng buộc: giữ nguyên ABI v6 cho mọi chữ ký cũ; mọi thay đổi API chỉ
   cộng thêm. Không thêm dependency ngoài những gì runtime đã dùng.
   Chạy test host sẵn có và báo kết quả trước khi coi là xong.
```

## Quy tắc cho người phát triển ứng dụng QEAF

- **Không tự vẽ bàn phím.** Không định nghĩa bảng phím chữ/số, không tự xử
  lý Telex, không tự đặt phím Enter/Backspace thành cơ chế nhập liệu chính.
  Thanh công cụ soạn thảo riêng của app (như hàng mũi tên của Code Editor)
  vẫn được phép, nhưng nằm ngoài vùng bàn phím hệ thống.
- Nhập liệu theo mô hình yêu cầu/kết quả: khi trường nhận focus gọi
  `qeaf_ime_request(kind, text_hiện_tại)`; mỗi khung hình gọi
  `qeaf_ime_poll()`; nhận `1` thì thay nội dung trường, nhận `-1` thì giữ
  nguyên. Chỉ một trường mở bàn phím tại một thời điểm.
- Chọn loại: `QEAF_IME_TEXT` cho trường thường (bật Telex tiếng Việt),
  `QEAF_IME_NUMERIC` cho PIN/IP/số, `QEAF_IME_PASSWORD` cho mật khẩu
  (trang chữ, không Telex, không ghi log).
- Tôn trọng vùng bàn phím hệ thống ở đáy màn hình: không đặt nút bấm gửi
  chính (submit) trong vùng đó; nút xác nhận của bàn phím (phím ✓/Enter)
  là điểm kết thúc nhập liệu.
- Khi runtime báo không mở được IME (host preview, desktop), app phải
  degrade nhẹ nhàng (ví dụ bỏ qua trường đó), không vẽ bàn phím thay thế.

## Nguồn sự thật (single source of truth)

| Thành phần | Vị trí |
|---|---|
| Layout phím, hình học, hit-test, Telex | LinuxViolet `tools/ui-kit/nova-kb.{c,h}` |
| Vẽ bàn phím cho shell VQE | LinuxViolet `tools/shell-vq/screens_chrome.c` (`vq_kb_draw_geo`) |
| Giao thức IME socket cho app Linux native | `/run/nova-ime.sock`: `TEXT\n` → `OK <text>\n` / `CANCEL\n` |
| API cho app QEAF | `qeaf_ime_*` trong VQEAFEngine (prompt ở trên) |
| Ví dụ cần chuyển đổi | VQEAFEngine `examples/codeeditor-qeapp` |
