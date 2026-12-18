# VPN X-95

Ứng dụng QEAPP native (ABI v9) làm giao diện khách SSTP / VPN Gate cho QEAF OS,
dựng theo cấu trúc dự án mẫu của VQEAFEngine.

## Thực tế trên QEAF OS

App **làm được**:

- Hiển thị danh sách máy chủ miễn phí của mạng VPN Gate (đồng bộ lúc build từ
  `https://www.vpngate.net/api/iphone/`).
- Mở kết nối **TCP thật tới máy chủ ở cổng 443** qua socket do host mở (ABI v9,
  quyền `net.internet`), đo **độ trễ kết nối** bằng đồng hồ `now_ms`.
- **Tự động** thử máy chủ kế tiếp khi kết nối lỗi; nhật ký sự kiện; bật/tắt
  trong phiên.

App **không làm được** (giới hạn nền tảng, hiển thị trong màn hình Thông tin):

- **Đường hầm SSTP**: SSTP là PPP bọc trong TLS; ABI v9 chỉ có TCP/UDP thô,
  không có TLS, không có giao diện mạng/định tuyến.
- **Dịch vụ nền + thông báo**: sandbox QEAPP không có dịch vụ nền.
- **Tự kết nối theo ứng dụng**: không có quyền truy cập sử dụng.
- **Chặn DNS quảng cáo/nội dung người lớn**: app không nhận được truy vấn DNS
  của hệ thống.
- **Chặn IPv6**: ABI v9 vốn chỉ IPv4, nên IPv6 đã bị nền tảng chặn sẵn.

## Cấu trúc

```text
manifest.json               ABI v9, quyền ui.display/input.receive/net.internet
src/main.c                  giao diện + state machine kết nối (on_tick)
src/vpn_data.h              interface danh sách máy chủ
src/vpn_data.c              SINH TỰ ĐỘNG bởi tools/vpngate_sync.py
src/font_data.c/h           bitmap Roboto (font LinuxViolet)
tools/vpngate_sync.py       tải CSV VPN Gate qua sdk/net -> JSON + C
tools/build_vm.ps1          build biến thể ABI v6 để chạy Máy ảo VQEAF (-Run)
data/vpngate.json           cache lần đồng bộ gần nhất
tests/                      test build gói thật + test bộ đồng bộ
```

## Build và chạy

```powershell
$env:VQEAF_SDK = "D:\desktop-webapps\VQEAFEngine\sdk\cli\qeaf.py"
python tools\vpngate_sync.py pull        # cập nhật danh sách máy chủ
python build.py --config release        # -> build\releases\vpnx95.qeapp
python -m unittest discover -s tests -v
```

Máy ảo VQEAF (ABI v6) để xem giao diện:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\build_vm.ps1 -Run
```

## Cảnh báo bảo mật (như màn hình Thông tin)

- Bạn đang tin tưởng người vận hành máy chủ: máy chủ VPN Gate do tình nguyện viên
  không rõ danh tính vận hành. Họ thấy được IP và tên miền bạn kết nối; nội dung
  HTTPS họ không đọc được, nhưng trang HTTP thì có thể bị theo dõi.
- Chứng chỉ máy chủ không được xác minh mặc định; thông tin đăng nhập công khai
  (vpn/vpn).
