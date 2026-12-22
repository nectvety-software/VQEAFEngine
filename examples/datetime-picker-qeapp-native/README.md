# Schedule (date + time picker sample)

Ứng dụng mẫu QEAPP native (C freestanding, **ABI v8**, canvas 720×1560,
manifest **arm64**) dùng đồng thời:

- `vqeafengine-date-picker` (`qeaf_date_picker.h`)
- `vqeafengine-time-picker` (`qeaf_time_picker.h`)

Chữ dùng `qeaf_fonts.h` (Inter outline); phản hồi chạm dùng
`qeaf_visual_feedback.h`.

## Màn hình

- Thẻ **Team sync** với hai dòng:
  - **Date** → mở dialog lịch (chọn ngày, đổi tháng, dropdown tháng).
  - **Time** → mở dialog giờ/phút (mặt đồng hồ hoặc bánh xe).
- **Starts** tóm tắt `Mon, Aug 17 2026 at 07:00 AM`.
- Nút bút chì trong dialog mở system IME (ABI v8). Nếu host không có IME,
  dialog vẫn vào chế độ nhập và nhận phím cứng qua `qeaf_cal_edit_key()` /
  `qeaf_tp_edit_key()` (số, `-`, `/`, `:`, `A/P/M`, backspace, enter, escape).
- **OK** lưu lựa chọn, **Cancel** đóng mà không đổi.

## Build và chạy

```powershell
# Thiết bị LinuxViolet (arm64 - mặc định manifest)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\datetime-picker-qeapp-native --config release

# Host simulator (x86_64)
.\.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\datetime-picker-qeapp-native --config release --target x86_64
$env:QEAF_HEADLESS = "1"
$env:QEAF_TEST_TICKS = "30"
$env:QEAF_TICK_MS = "16"
$env:QEAF_SNAPSHOT = "$env:TEMP\schedule.ppm"
.\sdk\simulator\win32\build\qeaf-run-host.exe examples\datetime-picker-qeapp-native\build\releases\schedule-x86_64.qeapp
```

## Kiểm chứng

```powershell
.\.venv\Scripts\python.exe examples\datetime-picker-qeapp-native\tests\test_project.py
```

Test: manifest/module arm64, gói release/debug, source dùng cả hai thư viện, và
snapshot headless: mở date dialog, chọn ngày, bút chì, OK, Cancel (trở lại
baseline), mở time dialog, chọn phút trên dial, OK.

## Giới hạn

- Không có timezone/đồng hồ thật: ngày “hôm nay” cố định 2026-12-21, giờ do
  người dùng chọn.
- Không lưu lịch sử cuộc hẹn; state nằm trong bộ nhớ phiên chạy.
- IME trên host headless là no-op; phím cứng thay thế.
