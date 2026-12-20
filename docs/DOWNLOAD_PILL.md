# Floating Download Notification (pill / toast)

Thư viện `.vqe` `org.vqeafengine.download-pill`:
`framework/application_api/qeaf_download_pill.h`, header-only C11 freestanding.

Mục tiêu: báo tiến độ tải file mà **không ngắt quãng** app/game bên dưới.
Lưu ý trung thực: từ ABI v10, runtime có thể đặt pill trong **system overlay**
do OS sở hữu (`qeaf_app_api_v10.overlay_show/update/hide/poll`, quyền
`ui.overlay`) — pill nằm trên canvas app và dưới bàn phím, app khác trong cùng
tiến trình runtime thấy được nhưng app không vẽ pixel. Khi runtime không có
bảng v10, thư viện vẫn là **overlay trong app**: app gọi `qeaf_dp_draw()` sau
khung hình của mình.

## 1. Lớp dựng hình

`qeaf_dp_draw(api, pill, theme)` vẽ qua bảng ABI v6:

- pill bo tròn, icon trạng thái, tên file, phần trăm, dòng dung lượng, thanh tiến
  trình;
- khi mở rộng: thêm speed/ETA và nút **Cancel**;
- trả về `qeaf_dp_rect_t` (dirty rect) để app chỉ vẽ lại vùng đó;
- job không có `total` → thanh tiến trình chạy đoạn 25% (indeterminate);
- done/failed/cancelled đổi icon và màu.

Theme có sẵn `qeaf_dp_theme_dark()` / `qeaf_dp_theme_light()`.

## 2. Hình thái / nội dung

- `qeaf_dp_job_t`: id, tên, `done`, `total`, `speed_bps`, state.
- State: `QUEUED`, `RUNNING`, `PAUSED`, `DONE`, `FAILED`, `CANCELLED`.
- Hàng đợi tối đa 8 job; `active` là job đang hiện.
- Thu gọn cao 72 px, mở rộng 132 px.
- Sau khi job xong, pill tự ẩn sau 2,2 s; nếu còn job chờ thì chuyển sang job đó.

## 3. Nhịp cập nhật tiến độ

- App cập nhật `done`/`speed` bao nhiêu lần cũng được: `qeaf_dp_update_job()`
  chỉ đổi `target_q8`.
- `qeaf_dp_tick(now_ms)` mới là nơi tiến trình hiển thị nhích dần về target,
  **tối đa một lần mỗi 16 ms**, và chỉ trả `1` khi phần trăm nguyên hoặc trạng
  thái hiển thị đổi → app chỉ repaint khi cần.
- Vì vậy cập nhật từng byte không làm rung hình hay tốn GPU.

## 4. Tương tác chạm

| Cử chỉ | Kết quả |
| --- | --- |
| Chạm thân pill | mở rộng / thu gọn (`QEAF_DP_HIT_BODY`) |
| Chạm **Cancel** khi mở rộng | huỷ job đang chạy (`QEAF_DP_HIT_CANCEL`) |
| Kéo dọc ≥ 48 px | ẩn pill (`QEAF_DP_HIT_DISMISS`) |
| Chạm ra ngoài | không làm gì (`QEAF_DP_HIT_NONE`) |

API: `qeaf_dp_touch_down`, `qeaf_dp_touch_move`, `qeaf_dp_touch_up`,
`qeaf_dp_hit`.

## API đầy đủ

| Nhóm | Hàm |
| --- | --- |
| Khởi tạo | `qeaf_dp_init`, `qeaf_dp_theme_dark/light` |
| Job | `qeaf_dp_add_job`, `_update_job`, `_finish_job`, `_cancel_job`, `_remove_job`, `_find`, `_active_job` |
| Tiến độ | `qeaf_dp_job_progress_q8`, `_overall_q8`, `_eta_ms`, `_indeterminate`, `_tick` |
| Định dạng | `qeaf_dp_format_bytes`, `qeaf_dp_format_eta` |
| Chạm | `qeaf_dp_touch_down/move/up`, `qeaf_dp_hit` |
| Vẽ | `qeaf_dp_draw`, `qeaf_dp_state_name` |

## Ví dụ

```c
#include "qeaf_download_pill.h"

static qeaf_dp_pill_t g_download;

/* start() */
qeaf_dp_init(&g_download, 80, 40, 560, 1);
qeaf_dp_add_job(&g_download, 1, "firmware.bin", 1000000);

/* khi nhận byte */
qeaf_dp_update_job(&g_download, 1, done, speed_bps);

/* on_tick(), sau khi app vẽ khung của nó */
if(qeaf_dp_tick(&g_download, now_ms))
    (void)qeaf_dp_draw(api, &g_download, &theme);

/* on_input() */
if(event->type == QEAF_INPUT_TOUCH) {
    if(event->pressed) qeaf_dp_touch_down(&g_download, event->x, event->y, now);
    else               qeaf_dp_touch_up(&g_download, event->x, event->y, now);
}
```

## Giới hạn

- Overlay trong app khi runtime không hỗ trợ v10; có v10 thì pill do OS vẽ,
  app khác không tự chèn pixel vào đó.
- Không tải file: app/OS mở socket/file và đẩy số liệu vào.
- Không có animation theo từng khung ngoài nhịp 16 ms; app phải gọi `tick`.
- Không đọc được framebuffer nên pill tự vẽ nền của nó (không trong suốt thật).
- Chữ dùng font 8×8 của ABI; app muốn font đẹp phải tự vẽ lại.

## Kiểm thử

`product/vqeafengine/test_download_pill.py`: probe C kiểm format byte/ETA,
target/eased progress và cadence 16 ms, mở rộng/huỷ/swipe, auto-hide sang job
kế, indeterminate, và số lệnh vẽ trên ABI giả. Header compile freestanding cho
`x86_64-linux-gnu` và `aarch64-linux-musl` với `-Werror`.
