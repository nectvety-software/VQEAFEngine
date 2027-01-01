# Multi-touch API — `qeaf_multitouch.h`

Thư viện **header-only** theo dõi nhiều ngón tay cùng lúc và nhận diện cử chỉ
từ các sự kiện `qeaf_input_event_t` hiện có:

```c
#include "qeaf_multitouch.h"

qeaf_mt_t mt;
qeaf_mt_init(&mt);

/* trong on_input(): mỗi sự kiện QEAF_INPUT_TOUCH mang pointer id ở `code` */
qeaf_mt_feed(&mt, event, now_ms);

/* đọc cử chỉ */
int32_t pan_x = qeaf_mt_pan_x(&mt);            /* Q16.16, pixel canvas */
int32_t scale = qeaf_mt_scale(&mt);            /* Q16.16, 65536 = 1.0 */
int32_t rot   = qeaf_mt_rotation_mdeg(&mt);    /* millidegrees */
int count     = qeaf_mt_count(&mt);            /* số ngón đang chạm */
const qeaf_mt_pointer_t *p = qeaf_mt_at(&mt, 0);
int32_t tap_x, tap_y;
if (qeaf_mt_take_tap(&mt, &tap_x, &tap_y)) { /* chạm một ngón */ }
```

Không libc, không heap, không syscall; dùng được từ ABI v6 trở lên, gói
`.qen` arm64/x86_64 đều biên dịch được.

## Sự kiện

- `QEAF_INPUT_TOUCH` với `pressed = 1`: ngón `code` đi xuống (hoặc di chuyển nếu
  `code` đã hoạt động).
- `pressed = 0`: ngón `code` nhấc lên.
- Toạ độ `x`, `y` là canvas (720×1560, hoặc 1560×720 khi landscape).
- Tối đa `QEAF_MT_MAX_POINTERS` (10) ngón; pointer id thứ 11 trở lên bị bỏ qua.

## Cử chỉ

| Hàm | Ý nghĩa |
|---|---|
| `qeaf_mt_count` | Số pointer đang hoạt động |
| `qeaf_mt_is_multi` | `1` khi có từ 2 ngón trở lên |
| `qeaf_mt_at` / `qeaf_mt_find` | Pointer theo chỉ số / theo `id` |
| `qeaf_mt_centroid_x/y` | Trọng tâm nhóm ngón (Q16.16) |
| `qeaf_mt_pan_x/y` | Dịch chuyển trọng tâm tích luỹ từ lúc bắt đầu cử chỉ |
| `qeaf_mt_scale` | Tỉ lệ pinch (Q16.16, 100% = `QEAF_MT_ONE`) |
| `qeaf_mt_rotation_mdeg` | Góc xoay hai ngón (millidegrees, dương = ngược chiều kim đồng hồ) |
| `qeaf_mt_take_tap` | Lấy toạ độ một cú chạm một ngón (≤ 400 ms, ≤ 24 px) |
| `qeaf_mt_reset_transform` | Đặt lại pan/scale/rotation mà vẫn theo dõi ngón |

Khi số ngón thay đổi (có ngón mới chạm/rời), baseline hình học được đặt lại nên
không sinh bước nhảy giả trong pan/scale/rotation; cử chỉ nhiều ngón không bao
giờ bị báo nhầm là tap.

## Chạy thử: `examples/multitouch-qeapp-native`

```powershell
python sdk\cli\qeaf.py build examples\multitouch-qeapp-native --config release --target x86_64

# Kịch bản nhiều ngón: x,y,pressed[,pointer]; các ngón tách nhau bằng dấu ;
.\build\qeapp-simulator\qeaf-sim.exe `
  examples\multitouch-qeapp-native\build\releases\vqeaf-multitouch-x86_64.vqg `
  --device violet `
  --touches "300,900,1,1;780,900,1,2;900,900,1,2;900,1500,1,2;900,900,0,2;300,900,0,1"
```

Simulator và `QEAF_TEST_TOUCHES` của `qeaf-run-host` nhận trường thứ tư tuỳ chọn
là pointer id (`0..255`); bỏ trống thì mặc định là `0`.

## Kiểm thử

```powershell
.\.venv\Scripts\python.exe -m unittest -v product\vqeafengine\test_multitouch.py
```

Kiểm tra: header freestanding, package arm64 qua `validate --device violet`,
và chạy thật app mẫu trên `qeaf-sim` với hai pointer (pinch scale > 100%, xoay,
pan một ngón, tap đúng một lần).
