# FPS / frame-time metrics

Thư viện `.vqe` `org.vqeafengine.fps`: `framework/application_api/qeaf_fps.h`,
header-only C11 freestanding, không cấp phát.

## API

| Hàm | Việc |
| --- | --- |
| `qeaf_fps(budget_ms)` | Khởi tạo cửa sổ 120 frame, ngân sách mặc định 16 ms |
| `qeaf_fps_push(&fps, now_ms)` | Ghi frame từ timestamp monotonic (lần đầu trả 0) |
| `qeaf_fps_sample(&fps, frame_ms)` | Ghi trực tiếp thời lượng một frame |
| `qeaf_fps_min_ms`, `_avg_ms`, `_max_ms` | Thống kê cửa sổ |
| `qeaf_fps_percentile(&fps, p)` | p50/p95/p99, nearest-rank làm tròn |
| `qeaf_fps_jank`, `qeaf_fps_q16` | Số frame vượt ngân sách; FPS Q16.16 |
| `qeaf_fps_lifetime_avg_ms` | Trung bình từ lúc bắt đầu |
| `qeaf_fps_pass(&fps, max_avg, max_p99)` | Điều kiện PASS cho test hiệu năng |
| `qeaf_fps_format(out, cap, &fps)` | Chuỗi HUD `"60.1fps 16.6ms p95=18 max=24 jank=0"` |

Vòng đệm cố định 120 frame; `qeaf_fps_at()` trả mẫu cũ nhất trước.

## Tích hợp Night Racer

`examples/night-racer-qeapp-native`:

- `g_fps = qeaf_fps(16)` trong `start()`;
- mỗi frame: `qeaf_fps_sample(&g_fps, now - t0)`;
- HUD hiện FPS và ms trung bình;
- `stop()` log:
  `racer fps avg`, `racer fps p95`, `racer fps max`, `racer fps jank`,
  `racer fps pass`.
- Test `test_project.py` bắt `racer fps pass 1` và `p95 <= 16`.

## Giới hạn

- Đơn vị mili-giây nguyên; timestamp do app/OS cấp.
- Cửa sổ 120 frame; percentile chỉ trên cửa sổ đó.
- Không tách thời gian GPU/CPU; chỉ đo frame tổng.
- `jank` là frame > `budget_ms`, không phải thuật toán jank chống rung.
