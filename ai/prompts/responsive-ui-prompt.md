# Prompt: Responsive UI cho app QEAF trên LinuxViolet

Bạn là kỹ sư UI/runtime cho **VQEAFEngine** và **LinuxViolet**. Nhiệm vụ: làm
giao diện QEAPP thích ứng đúng với kích thước màn hình, DPI, xoay, vùng an toàn,
bàn phím hệ thống và loại đầu vào, đồng thời giữ phản hồi chạm trong nhịp VSync.

Thư viện dùng: `framework/application_api/qeaf_responsive.h` (gói
`org.vqeafengine.responsive`). Tài liệu tham chiếu: `docs/RESPONSIVE.md`.

## Sự thật phần cứng (Redmi Note 7 Pro / LinuxViolet)

| Thành phần | Giá trị |
| --- | --- |
| Panel | **1080×2340** px, RGB565/XRGB, ~409 ppi, notch nước |
| Canvas QEAPP dọc | **720×1560** = đúng 2/3 panel → scale **1.5×** |
| Canvas QEAPP ngang | **1560×720**, OS xoay display 90° → panel 2340×1080, vẫn 1.5× |
| Status bar | do OS vẽ phía trên app |
| Home indicator / gesture | do OS vẽ phía dưới app |
| IME | overlay bàn phím hệ thống (ABI v8), không phải bàn phím app |
| ABI v9 | **không có API trả insets**. App/OS tự cấp số cho `qeaf_resp_config_t`; nếu không có thì để 0, không bịa |

Vì canvas là 2/3 panel, nếu OS present **full framebuffer** thì app phủ kín đúng
1.5×. Nếu OS trừ status bar và home indicator trước khi scale thì app bị
letterbox (ví dụ 1080×2202 → 1016×2201, thừa 32 px mỗi bên). Đó là lỗi phía
presentation, không phải app tự thu nhỏ.

## Quy tắc bắt buộc

1. **Một `qeaf_resp_metrics_t` duy nhất** cho layout, hit-test, font và vẽ.
   Không tự chia `(x - 300) / 60` hay hardcode px.
2. **Đơn vị logic (dp)**: mọi kích thước UI viết bằng dp, đổi sang px bằng
   `qeaf_resp_dp_to_px(metrics, dp)`; ngược lại `qeaf_resp_px_to_dp`.
3. **Canvas ≠ panel**: `qeaf_resp_update` nhận kích thước **canvas** app đang
   vẽ (720×1560 hoặc 1560×720), không phải panel 1080×2340. Panel chỉ dùng
   cho `qeaf_resp_present`. Trộn hai thứ làm `dp_to_px` lớn 1.5× và UI tràn
   ra ngoài. Dùng `qeaf_resp_canvas_metrics(...)`.
3. **Áp output transform trước mọi thứ**: 90/270 phải swap width/height (và
   mm) trước khi tính DPI, logical rect, hit rect.
4. **Edge-to-edge mặc định**: nền dùng `qeaf_resp_full_rect()`, nội dung dùng
   `qeaf_resp_edge_to_edge_rect()` (chỉ trừ IME). `qeaf_resp_safe_rect()` chỉ
   cho control cần tránh thanh hệ thống. App native OS (shell, browser, IoT)
   vẽ thẳng framebuffer nên full màn hình; QEAPP phải theo cùng chính sách.
   Không vẽ dưới IME.
5. **Breakpoint**: `Compact ≤599`, `Medium 600–839`, `Expanded ≥840` dp.
   Lưới dùng `qeaf_resp_columns()`/`qeaf_resp_grid()`, không viết nhánh riêng
   cho từng độ phân giải.
6. **Reflow giữ state**: gọi `qeaf_resp_reflow(before, after, &state)`; `page`,
   `scroll`, `focused` phải sống qua xoay/đổi input/đổi DPI.
7. **Input target**: `qeaf_resp_touch_target_dp(input)` (touch 48, mouse 32,
   keyboard 24, pad 32 dp) và `qeaf_resp_hit_slop_dp`.
8. **IME**: khi bàn phím mở, cập nhật `ime` inset, thu gọn viewport, giữ thanh
   thao tác ngay trên mép bàn phím; dùng `qeaf_ime_request/poll/cancel`, không
   tự vẽ bàn phím.
9. **Frame pacing**: `qeaf_resp_frame_begin/input/latency` và
   `qeaf_resp_should_throttle`; tách queue overlay khỏi việc nền, throttle cập
   nhật tiến độ. Không block UI thread.
10. **Presentation**: hiểu `qeaf_resp_present()` và
    `qeaf_resp_present_inset()`. App không tự đổi được mapping của OS, nhưng
    phải chọn canvas/layout khớp panel và không giả định letterbox.
11. **Kiểm bằng ảnh thật** ở cả portrait và landscape, ít nhất 2 kích thước.

## API cốt lõi

| Hàm / kiểu | Việc |
| --- | --- |
| `qeaf_resp_output_t` | width/height px, physical mm, transform, input |
| `qeaf_resp_insets_t` | status, cutout, ime, gesture (px) |
| `qeaf_resp_config_t` | output + 4 inset sets |
| `qeaf_resp_update(config)` | → `qeaf_resp_metrics_t` (dp, dpi, scale, class, safe rect) |
| `qeaf_resp_orientation_name`, `qeaf_resp_window_class_name`, `qeaf_resp_input_name` | chuỗi hiển thị |
| `qeaf_resp_touch_target_dp`, `qeaf_resp_hit_slop_dp` | kích thước chạm |
| `qeaf_resp_columns`, `qeaf_resp_cell_w`, `qeaf_resp_grid` | lưới thích ứng |
| `qeaf_resp_diff`, `qeaf_resp_reflow` | bit thay đổi, giữ state |
| `qeaf_resp_present`, `qeaf_resp_present_inset` | mapping canvas → panel (FIT/FILL/STRETCH) |
| `qeaf_resp_fullscreen_canvas` | canvas cùng tỷ lệ panel |
| `qeaf_resp_frame_t`, `_frame_begin`, `_frame_input`, `_frame_latency`, `_frame_overdue`, `_should_throttle` | VSync, độ trễ chạm, hàng đợi |
| `qeaf_resp_dynamic_resolution`, `qeaf_resp_resolution_step` | giảm/tăng độ phân giải render theo frame time |
| `qeaf_resp_issue(id)` | bảng lỗi tích hợp |

## Mẫu code

```c
#include "qeaf_responsive.h"

/* start(): dựng metrics từ output thật + insets (0 nếu OS không cấp). */
static qeaf_resp_metrics_t g_metrics;

qeaf_resp_config_t config = {0};
config.output.width_px = 720;        /* canvas app đang vẽ, không phải panel */
config.output.height_px = 1560;
config.output.physical_w_mm = 68;
config.output.physical_h_mm = 147;
config.output.transform = 0;          /* 1 = 90° cho app landscape */
config.output.input = QEAF_RESP_INPUT_TOUCH;
config.status.top = 0;                /* không bịa; OS vẽ đè */
config.gesture.bottom = 0;
config.ime.bottom = 0;
g_metrics = qeaf_resp_update(&config);

int columns = qeaf_resp_columns(&g_metrics, 160, 12);
qeaf_resp_grid_t grid = qeaf_resp_grid(&g_metrics, 6, 160, 12, 120, 20);

/* on_input(): cùng một metrics cho hit-test. */
if(event->type == QEAF_INPUT_TOUCH && event->pressed) {
    int x_dp = qeaf_resp_px_to_dp(event->x, g_metrics.scale_q8);
    int y_dp = qeaf_resp_px_to_dp(event->y, g_metrics.scale_q8);
    (void)x_dp; (void)y_dp;
}

/* on_tick(): chẩn đoán letterbox + đo độ trễ. */
qeaf_resp_presentation_t p = qeaf_resp_present(
    1080, 2340, 720, 1560, QEAF_RESP_PRESENT_FIT);
if(!p.fullscreen) {
    /* app đang bị bar: báo (hoặc dùng FILL nếu chấp nhận crop). */
}
static qeaf_resp_frame_t frame;
qeaf_resp_frame_init(&frame, 16, QEAF_RESP_PRIO_UI);
qeaf_resp_frame_begin(&frame, now_ms);
qeaf_resp_frame_input(&frame, touch_ms);
uint32_t latency = qeaf_resp_frame_latency(&frame, now_ms);
```

## Bảng lỗi thường gặp

| Triệu chứng | Nguyên nhân gốc | Cách khắc phục |
| --- | --- | --- |
| Xoay màn hình bị cắt nút / lệch tọa độ | Dùng px cứng hoặc quên áp `output_transform` cho hit-test | Tính lại logical rect & safe insets trên một `LayoutMetrics` duy nhất |
| Bàn phím ảo che mất ô nhập | Không cập nhật `ime_inset` cho window/overlay | Thu gọn/dịch viewport theo chiều cao IME, giữ thanh thao tác trên mép bàn phím |
| Vuốt/mở overlay bị khựng khi tải nặng | Gộp render/IPC chung hàng đợi với tác vụ nền | Tách queue overlay, giới hạn tần suất cập nhật tiến độ |
| App trông nhỏ hơn app mặc định OS | OS trừ status bar/home indicator trước khi scale | Present full-bleed (xem `present inset` vs `present full`), không hardcode vùng an toàn giả |
| Chữ/nút quá nhỏ trên màn hình cao DPI | Dùng px cố định thay vì dp | `qeaf_resp_dp_to_px` + `qeaf_resp_touch_target_dp` |
| Lưới 2 cột trên tablet | Không dùng breakpoint | `qeaf_resp_columns()` theo `safe_w` |

## Checklist trước khi báo xong

- [ ] Mọi kích thước UI là dp, mọi hit-test dùng cùng metrics.
- [ ] `transform` 0/90 đều cho bố cục và hit-test đúng.
- [ ] Safe area áp cho cả vẽ lẫn chạm; IME thu gọn viewport.
- [ ] Breakpoint Compact/Medium/Expanded có ảnh chứng minh.
- [ ] `qeaf_resp_reflow` giữ page/scroll/focus.
- [ ] Touch target ≥ 48 dp (touch).
- [ ] Frame deadline/độ trễ chạm được log; overlay queue tách khỏi nền.
- [ ] Không tự vẽ bàn phím/clipboard riêng.
- [ ] Ảnh snapshot + hash cho portrait và landscape.

## Rollout tham chiếu trong repo

- **C:** `examples/moments-qeapp-native` — lưới preset từ LayoutMetrics, dp→px,
  page/preset giữ qua reflow, metrics log khi `start()`.
- **Rust:** `C:\Users\doxuanhop\Documents\VQEAF Projects\dungeon` —
  `src/responsive.rs` copy từ `org.vqeafengine.responsive`; framebuffer 180×390
  được scale/offset theo canvas 720×1560, toạ độ chạm map ngược theo scale.
- **Tài liệu:** `docs/RESPONSIVE.md`; **changelog:** `CHANGELOG.md` mục
  2026-12-21; **presentation:** `canvas_view()` full-bleed ở LinuxViolet.

## Định nghĩa PASS

Chạy app thật trên host, chụp ảnh ở ít nhất 2 kích thước/hướng, log metrics
(`width_dp height_dp dpi class columns`), hit-test khớp ảnh, không có bar ngoài
ý muốn khi panel cùng tỷ lệ, và tất cả test của dự án xanh.
