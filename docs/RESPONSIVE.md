# Dimensions responsive: bố cục và tương tác thích ứng

Thư viện `.vqe` `org.vqeafengine.responsive`:
`framework/application_api/qeaf_responsive.h`, header-only C11 freestanding.

## Hai tầng responsive

| Tầng | Việc | API |
| --- | --- | --- |
| Layout / Adaptive | Cùng hệ UI nhưng đổi cách sắp xếp theo độ phân giải, xoay, màn hình ngoài, split window | `qeaf_resp_update`, `_window_class`, `_grid`, `_reflow` |
| Latency / Frame pacing | Phản hồi chạm trong nhịp VSync, không để tác vụ nền làm đơ thanh trạng thái/Control Center | `qeaf_resp_frame_*`, `_should_throttle` |

## Chuẩn hoá output & DPI

`qeaf_resp_update(config)` nhận output của compositor:

- `width_px`, `height_px`, `physical_w_mm`, `physical_h_mm`, `transform`,
  `input`;
- insets (status, cutout, IME, gesture) theo **physical pixel**.

Nó làm lần lượt:

1. Áp `transform` (90/270 đổi chỗ width/height và mm).
2. `dpi = px × 25.4 / mm` (làm tròn, kẹp 72..640).
3. `scale_q8 = dpi × 256 / 160` (256 = mdpi; Q8 để không dùng float).
4. `width_dp = width_px × 256 / scale_q8` (tương tự height).
5. Gộp insets (max từng cạnh), đổi sang dp, tính `safe_x/y/w/h`.
6. Phân loại orientation, window class, size class, input.

Vì mọi thứ đi qua **một `qeaf_resp_metrics_t`**, hit-test và clip rect không
thể lệch nhau khi xoay màn hình.

## Breakpoint & lưới

| Window class | Width (dp) | Dùng cho |
| --- | --- | --- |
| Compact | ≤ 599 | điện thoại dọc |
| Medium | 600–839 | xoay ngang / split |
| Expanded | ≥ 840 | tablet / desktop |

`size_class` (short/tall) chia theo chiều cao ≤ 479 dp. `qeaf_resp_columns()`
và `qeaf_resp_grid()` tự tính số cột từ `safe_w`, item tối thiểu và gap:
2 cột ↔ nhiều cột mà không cần code riêng cho từng màn.

## Reflow giữ state

`qeaf_resp_reflow(before, after, state)` trả bit thay đổi
(`SIZE`, `ORIENTATION`, `DENSITY`, `INSETS`, `INPUT`, `CLASS`) nhưng **không
đụng** `page`, `scroll`, `focused`. Control Center đang ở trang 2 vẫn ở trang 2
sau khi xoay.

## Input arbitration

- `qeaf_resp_touch_target_dp(input)`: touch 48, mouse 32, keyboard 24,
  gamepad 32 dp.
- `qeaf_resp_hit_slop_dp(input)`: touch 8, mouse 4, còn lại 0.
- App dùng chung metrics cho hit-test, nên đổi input chỉ đổi kích thước target.

## Frame pacing

`qeaf_resp_frame_t` mô hình luồng UI:

```c
qeaf_resp_frame_init(&frame, 16, QEAF_RESP_PRIO_UI);
qeaf_resp_frame_begin(&frame, now_ms);
qeaf_resp_frame_input(&frame, touch_ms);
uint32_t latency = qeaf_resp_frame_latency(&frame, now_ms);
if(qeaf_resp_should_throttle(&frame)) { /* nhường việc nền */ }
```

- `qeaf_resp_next_deadline()` = frame start + VSync.
- `qeaf_resp_frame_overdue()` phát hiện frame trượt nhịp.
- `qeaf_resp_should_throttle()` khi overlay queue > 2 hoặc background > 8.
- `dropped` đếm frame trượt.

## Bảng lỗi thường gặp

| Triệu chứng | Nguyên nhân gốc | Cách khắc phục |
| --- | --- | --- |
| Xoay màn hình bị cắt nút / lệch tọa độ | Dùng px cứng hoặc quên áp `output_transform` cho hit-test | Tính lại logical rect & safe insets trên một `LayoutMetrics` duy nhất |
| Bàn phím ảo che mất ô nhập | Không cập nhật `ime_inset` cho window/overlay | Thu gọn/dịch viewport theo chiều cao IME, giữ thanh thao tác trên mép bàn phím |
| Vuốt/mở overlay bị khựng khi tải nặng | Gộp render/IPC chung hàng đợi với tác vụ nền | Tách queue overlay, throttle cập nhật tiến độ |

Ba mục này có trong code dưới dạng `qeaf_resp_issue(id)`.

## Giới hạn

- Không đọc DRM/KMS hay Wayland/X11 thật: output do OS đưa vào.
- Không phải compositor/window manager; chỉ là metrics + policy.
- Không đo latency phần cứng; frame model dùng timestamp do app/OS cấp.
- Số nguyên; không float. Insets đầu vào là px, kết quả là dp.

## Kiểm thử

`product/vqeafengine/test_responsive.py`: probe C kiểm DPI 403/scale 644,
portrait 429×930 + insets 25/357, landscape 927×427, breakpoint 599/600/839/840,
touch target theo input, lưới 2 cột cell 208, reflow bit 47 giữ page/scroll/focus,
VSync deadline/latency/overdue/throttle/dropped và issue catalog. Header compile
freestanding cho `x86_64-linux-gnu` và `aarch64-linux-musl` với `-Werror`.
