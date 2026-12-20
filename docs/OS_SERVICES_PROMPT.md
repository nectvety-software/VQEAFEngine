# OS_SERVICES_PROMPT — clipboard, bàn phím hệ thống và cỡ chữ cho QEAF

>_prompt triển khai_ cho VQEAFEngine: ba dịch vụ hệ điều hành mà app QEAF
> phải dùng chung với NovaLinux thay vì tự làm riêng — bàn phím hệ thống
>(`docs/KEYBOARD_PROMPT.md`), clipboard dùng chung nhiều mục, và cỡ chữ hệ
> thống. Phần IME đã có đặc tả đầy đủ ở `KEYBOARD_PROMPT.md`; tài liệu này
> bổ sung clipboard + font scale và gom lại thành một prompt giao việc duy
> nhất. **Trạng thái: đã triển khai ở ABI v8 / SDK 0.1.0** —
> `qeaf_app_api_v8` (224 byte), `qeaf_os_services.h`, `ApiV8` trong Rust SDK
> và runtime LinuxViolet `qeaf-run`; ABI v2–v7 giữ nguyên. Chi tiết:
> [ABI_V8.md](ABI_V8.md). Phần dưới là đặc tả gốc để đối chiếu hành vi.

## Bối cảnh đã có trên NovaLinux (nguồn sự thật)

- Bàn phím hệ thống duy nhất: `nova-kb.c` (layout `kb_rows`, hình học
  `kb_layout`/`kb_hit`, Telex `kb_telex_*`). Shell VQE vẽ bằng
  `vq_kb_draw_geo` cùng hình học; app nova-ui dùng `kb_draw`.
- Clipboard hệ thống: `tools/ui-kit/nova-clipboard.{c,h}` lưu bền ở
  `/opt/state/clipboard.d` (index + payload, xem LinuxViolet
  `docs/clipboard.md`): 4 loại TEXT/FILE/IMAGE/URI, tối đa 24 mục mới
  nhất, trùng nội dung thì đẩy lên đầu, file legacy `/opt/state/clipboard`
  luôn đồng bộ mục mới nhất.
- Cỡ chữ hệ thống: Cài đặt → Trợ năng và Cài đặt → Hiển thị → **Tùy chỉnh
  hiển thị** (từ 2026-12-19) cho 5 mức 85–150%, lưu ở
  `/opt/state/font_scale` (kẹp 70..200). Cùng trang Tùy chỉnh hiển thị còn có
  phông chữ (`/opt/state/font_family`: Roboto/Montserrat/Ubuntu/DejaVu Mono),
  độ đậm (`/opt/state/font_weight` 0–2), chữ nghiêng (`/opt/state/font_italic`
  0/1) và thu phóng bố cục shell (`/opt/state/display_scale` 100/110/120).
  App nova-ui tự nhân cỡ và tự áp family/weight/italic trong
  `nv_text`/`nv_textw`; shell nhân trong `shell_font` và `SDP()`. Với QEAF,
  ABI v8 **chỉ** cung cấp `qeaf_font_scale_percent()` (kẹp 85–150) và app nhân
  cỡ chữ Material của mình theo giá trị đó trước khi gọi hàm vẽ chữ (xem mục
  3); `font_family`/`font_weight`/`font_italic` **không** có trong ABI v8/v9.
  Nguồn sự thật đầy đủ: `D:\os-system\LinuxViolet\docs\fonts.md`.

## Prompt triển khai cho VQEAFEngine (dán nguyên văn khi giao việc)

```
Trong repo VQEAFEngine, hãy thêm ba dịch vụ hệ thống cho app QEAF mà
không phá ABI v6 (chỉ cộng thêm API, bắt đầu ở lần tăng ABI tiếp theo),
và cấm app tự làm riêng các phần này:

1. Bàn phím hệ thống (đã đặc tả ở docs/KEYBOARD_PROMPT.md, làm đúng văn
   bản đó): qeaf_ime_request/qeaf_ime_poll/qeaf_ime_cancel với
   QEAF_IME_TEXT/NUMERIC/PASSWORD. Runtime Linux mở bàn phím NovaLinux
   (hình học nova-kb) dạng overlay sau khung hình app; Telex chỉ cho
   TEXT; host preview trả -1. Bàn phím hệ thống phải có nút Dán lấy từ
   clipboard hệ thống (mục 2) cho TEXT, không có cho PASSWORD/NUMERIC.

2. Clipboard dùng chung (framework/application_api/qeaf_api.h):
     typedef enum { QEAF_CLIP_TEXT = 1, QEAF_CLIP_FILE = 2,
                    QEAF_CLIP_IMAGE = 3, QEAF_CLIP_URI = 4 } qeaf_clip_kind_t;
     /* Ghi vào kho clipboard hệ thống dùng chung với NovaLinux
      * (/opt/state/clipboard.d trên máy và qeaf-run-host; đổi bằng
      * NOVA_STATE_DIR khi test). Trên qeaf-sim (ABI v9) clipboard chỉ
      * nằm trong bộ nhớ tiến trình.
      * Trả 0 khi đã lưu, -1 khi dữ liệu rỗng/sai loại. */
     int qeaf_clip_set_text(const char *utf8);
     int qeaf_clip_set_uri(const char *uri);
     int qeaf_clip_set_file(const char *sandbox_or_abs_path); /* FILE/IMAGE theo đuôi */
     /* Đọc mục mới nhất: trả kind (>0) và ghi payload vào out (text/URI)
      * hoặc đường dẫn đầu tiên (FILE/IMAGE). 0 = clipboard trống,
      * -1 = lỗi. Lọc theo want_kind khi want_kind != 0
      * (vd QEAF_CLIP_TEXT để chỉ lấy văn bản).
      * Lưu ý: FILE trả đường dẫn trong sandbox/dãn cách của app hoặc
      * đường dẫn tuyệt đối tuỳ quyền storage hiện hành. */
     int qeaf_clip_peek(int want_kind, char *out, size_t cap);
     int qeaf_clip_count(void);   /* số mục trong lịch sử, tối đa 24 */
     void qeaf_clip_clear(void);  /* chỉ thao tác của người dùng qua UI hệ thống */
   Quy tắc kho dùng chung: cùng định dạng với LinuxViolet
   /opt/state/clipboard.d (index "<seq>\t<kind>\t<label>", payload
   "<seq>.txt"/"<seq>.paths"), tối đa 24 mục, trùng nội dung đẩy lên đầu,
   đồng bộ file legacy /opt/state/clipboard. Runtime LinuxViolet `qeaf-run`
   (kể cả `qeaf-run-host`) dùng đúng thư viện nova-clipboard và
   `NOVA_STATE_DIR`/`/opt/state`; `qeaf-sim` (ABI v9) giữ clipboard trong bộ
   nhớ tiến trình và chạy IME headless. Nội dung từ trường
   PASSWORD/PIN tuyệt đối không được đưa vào clipboard hay lịch sử.

3. Cỡ chữ hệ thống:
     /* Phần trăm cỡ chữ hệ thống (85..150, mặc định 100). Đọc một lần
      * khi app khởi động; đổi trong Cài đặt có hiệu lực lần app chạy
      * sau. Host preview trả 100. */
     int qeaf_font_scale_percent(void);
   App dùng giá trị này để chọn mức chữ Material của mình (nhân mọi cỡ
   chữ theo phần trăm trước khi gọi các hàm vẽ chữ sẵn có), tuyệt đối
   không tự hard-code một hệ số phóng khác.

4. Menu nhấn giữ: app tự vẽ menu ngữ cảnh tại điểm chạm (Sao chép/Dán/
   Chia sẻ...) là được phép và được khuyến khích, nhưng Sao chép/Dán
   phải đi qua qeaf_clip_* và qeaf_ime_* ở trên. Không app nào được giữ
   clipboard riêng trong RAM thay cho kho hệ thống.

5. Chuyển đổi ví dụ: examples/codeeditor-qeapp bỏ qeaf_keyboard.h tự vẽ
   (theo KEYBOARD_PROMPT.md), nhập văn bản qua qeaf_ime_*; thêm lối
   tắt editor Sao chép/Dán gọi qeaf_clip_set_text/qeaf_clip_peek.
   Thanh công cụ soạn thảo riêng của editor (mũi tên, Tab, Undo, Run)
   giữ nguyên phía trên bàn phím hệ thống.

6. Tài liệu + test: thêm docs/OS_SERVICES.md mô tả API, vòng đời
   (clipboard sống qua app-switch/reboot vì nằm ở /opt/state; IME là
   yêu cầu bất đồng bộ poll theo khung hình) và ví dụ tối thiểu cho
   từng API; test host cho trạng thái trống/có dữ liệu/lọc loại của
   clipboard fake backend và chờ/xong/huỷ của IME. Chạy test host sẵn
   có và báo kết quả trước khi coi là xong. Không thêm dependency
   ngoài những gì runtime đã dùng.
```

## Quy tắc cho người phát triển ứng dụng QEAF

- **Không tự vẽ bàn phím** và không tự định nghĩa layout phím/Telex —
  xem `docs/KEYBOARD_PROMPT.md`. Nhập liệu qua `qeaf_ime_*`; host preview
  không có IME thì degrade nhẹ nhàng, không vẽ phím giả.
- **Không tự giữ clipboard riêng.** Mọi Sao chép/Dán qua `qeaf_clip_*` để
  nội dung dán được ở Files/browser và mọi app khác. Menu nhấn giữ tự vẽ
  được, nhưng hành động phải gọi API dùng chung.
- **Tôn trọng cài đặt font của OS**: đọc `qeaf_font_scale_percent()` một lần
  lúc khởi động và nhân cỡ chữ của app theo nó (ABI v8; runtime kẹp 85–150;
  v6/v7 trả 100); dùng `qeaf_fonts_scaled_size()`/`fonts::scaled_size` nếu
  render bằng `org.vqeafengine.fonts`. Đừng đoán một hệ số khác.
- **Không tuyên bố QEAF theo family/weight/italic của OS:** ABI v8/v9 chưa có
  API cho `font_family`, `font_weight`, `font_italic` và `.qeapp` không được
  đọc trực tiếp `/opt/state/font_*`. UI QEAF vẫn dùng font outline riêng theo
  quy tắc `font-no-pixel-prompt.md`; các cài đặt đó do app native OS
  (`nv_text`/`nv_textw`, `shell_font`) áp dụng. Xem
  `D:\os-system\LinuxViolet\docs\fonts.md`.
- **Không đưa dữ liệu mật vào clipboard**: trường PASSWORD/PIN không có
  nút Sao chép, và `qeaf_clip_set_*` không được gọi với mật khẩu/PIN của
  người dùng. Lịch sử clipboard được lưu bền trên đĩa — chỉ lưu nội dung
  người dùng chủ động sao chép.
- App chạy trên máy thật (và `qeaf-run-host` trên Linux) dùng kho
  `/opt/state/clipboard.d` (hoặc `NOVA_STATE_DIR`) dùng chung với hệ điều
  hành; đừng tạo kho riêng trong RAM hay file riêng của app.
- Tài liệu triển khai đầy đủ: [KEYBOARD.md](KEYBOARD.md),
  [OS_SERVICES.md](OS_SERVICES.md), [ABI_V8.md](ABI_V8.md); quy tắc font đầy
  đủ: [font-no-pixel-prompt.md](../ai/prompts/font-no-pixel-prompt.md).
