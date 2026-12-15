# Notification Badges — QEAPP native

Trình quản lý thông báo dạng **Notification Badges** trên ABI v6:

- badge số chưa đọc trên chuông;
- badge trên từng chip lọc `All / Unread / System`;
- chấm đỏ + nhãn category trên từng dòng;
- chạm dòng để bật/tắt unread;
- `Mark all read` và `Clear read`;
- scroll danh sách bằng kéo dọc;
- không có app bar phụ/title bar thừa; toàn bộ là canvas 720×1560.

Đây là badge **trong app**. ABI v6 không có API đặt badge lên icon ngoài
launcher/notification service, nên không thể biến nó thành badge hệ thống mà
không mở rộng OS/ABI.

## Build

```bat
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\notifications-qeapp-native --config release
.venv\Scripts\python.exe sdk\cli\qeaf.py build examples\notifications-qeapp-native --target x86_64 --config release
```

## Test

```bat
.venv\Scripts\python.exe -m unittest examples\notifications-qeapp-native\tests\test_project.py -v
```

Test chạm:

- tap dòng đầu → đổi unread và badge;
- `Mark all read` → unread 0;
- `Clear read` → chỉ còn unread;
- chip `Unread` / `System` lọc đúng;
- build arm64/x86, validate, badge pixels và framebuffer khác nhau.
