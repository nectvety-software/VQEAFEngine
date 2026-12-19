# Prompt: sửa lỗi dịch vụ cửa hàng không chạy ở địa chỉ app đang gọi

## Bối cảnh

- Repo: `D:\desktop-webapps\VQEAFEngine`.
- App: `examples/VQEAFStore` (QEAPP native, **ABI v9**, quyền `ui.display`,
  `input.receive`, `net.internet`).
- App là **client**: `src/main.c` mở TCP tới `STORE_NET_HOST:STORE_NET_PORT`,
  mặc định `127.0.0.1:8099`, gửi HTTP thuần (`GET /catalog.txt`,
  `/installed`, `POST /install`, `/status`, `/uninstall`).
- Dịch vụ: `examples/VQEAFStore/tools/catalog_server.py` (Python 3 HTTP server).
- Triệu chứng: app mở được, duyệt catalog nhúng được, nhưng snackbar báo
  “Không kết nối được dịch vụ cửa hàng (mã …)”; cài/gỡ thật không chạy.

## Nguyên nhân (không phải lỗi UI)

1. Không có process nào lắng nghe `127.0.0.1:8099` tại thời điểm app gọi →
   `ECONNREFUSED` hoặc timeout.
2. Địa chỉ bị hardcode; không có cách cấu hình nếu dịch vụ ở máy khác.
3. Trên điện thoại LinuxViolet, `127.0.0.1` là **chính điện thoại**, còn
   `catalog_server.py` là Python 3 và không có trong ảnh Alpine → dịch vụ không
   thể chạy ở đó trừ khi OS cung cấp.
4. Trên PC, socket của ABI v9 do host broker, nên `127.0.0.1` trỏ về PC; chỉ
   cần chạy server trước. Nếu server chạy ở máy khác phải đổi host.
5. Không có health check hay thông báo cho biết đang gọi địa chỉ nào.
6. Có thể bị firewall, khác mạng Wi-Fi, hoặc phân giải `localhost` ra IPv6.

## Mục tiêu

- App không bao giờ âm thầm gọi một địa chỉ không tồn tại: địa chỉ cấu hình
  được, hiển thị được và có chẩn đoán rõ.
- Trên PC: một lệnh chạy dịch vụ là app kết nối được.
- Trên điện thoại: app giải thích rõ dịch vụ phải chạy ở đâu, hoặc trỏ được
  tới PC trong cùng mạng mà không phải sửa code.
- Giữ nguyên các ràng buộc ABI v9: không TLS, không syscall, không thêm hàm ABI
  mới; catalog nhúng vẫn là fallback.

## Việc phải làm

1. **Tách cấu hình địa chỉ khỏi code**
   - Đọc `host`/`port` từ file cấu hình trong package (ví dụ
     `assets/store.conf` hoặc `data/store.json`) qua `read_file`, với giá trị
     mặc định `127.0.0.1:8099` khi thiếu.
   - Cho phép override lúc build bằng `-DSTORE_NET_HOST=\"...\"` và
     `-DSTORE_NET_PORT=...`; trên host có thể đọc env `VQEAF_STORE_ADDR`.
   - Validate: host không rỗng, port 1..65535; báo lỗi rõ nếu sai.

2. **Dịch vụ `catalog_server.py`**
   - Giữ `--host` / `--port`, in URL thực tế khi khởi động.
   - Thêm endpoint `GET /health` trả JSON ngắn (`{"ok":true,"version":...,
     "apps":N}`) để app phân biệt “không có server” với “server sai phiên bản”.
   - `--host 0.0.0.0` để điện thoại truy cập được; in IP LAN gợi ý.

3. **App `VQEAFStore`**
   - Khi mở app (hoặc khi vào tab Cài đặt): thử `/health` với timeout ngắn
     (2–3 s), không chặn UI.
   - Snackbar/banner khi lỗi phải nêu: địa chỉ đang gọi, mã lỗi
     (`refused`, `timeout`, `bad-response`), và gợi ý sửa.
   - Thêm nút **Thử lại**; mỗi lần đổi cấu hình thì đóng socket cũ và mở lại.
   - Hiển thị địa chỉ hiện tại ở màn Cài đặt/Chi tiết dịch vụ.
   - Không log token hay nội dung nhạy cảm.

4. **Trải nghiệm trên điện thoại**
   - Tài liệu hoá: chạy `catalog_server.py --host 0.0.0.0` trên PC, đặt địa chỉ
     PC trong cấu hình app, cùng Wi-Fi, mở firewall port.
   - Nếu OS sau này có service trên máy, giữ `127.0.0.1` làm mặc định.

5. **Kiểm thử**
   - Unit: parse/validate địa chỉ (`127.0.0.1:8099`, IPv4, port sai, rỗng).
   - Integration: chạy `catalog_server.py` ở port tạm, cấu hình app trỏ vào,
     chạy headless, assert catalog tải được và `/health` OK.
   - Lỗi: không có server → snackbar chứa địa chỉ + mã; app vẫn duyệt catalog
     nhúng; timeout có biên; không crash.
   - Sai host/port → phân loại đúng refused/timeout.
   - Build arm64 + x86_64, `qeaf validate` cả hai.

6. **Tài liệu**
   - Cập nhật `examples/VQEAFStore/README.md`: địa chỉ, cách chạy server, cách
     trỏ điện thoại, phân loại lỗi.
   - Ghi rõ giới hạn: không TLS, không có dịch vụ Python trên điện thoại.

## Ràng buộc

- Chỉ ABI v9; không thêm entry vào bảng ABI.
- Không hardcode đường dẫn tuyệt đối của máy dev.
- Giữ fallback catalog nhúng và luồng cài/gỡ hiện có.
- Manifest vẫn arm64 cho thiết bị; host build `--target x86_64`.
- Không phá các test hiện có của `VQEAFStore`, `test_sdk`, `test_vqe_packages`.
- Không commit/push trừ khi được yêu cầu.

## Định nghĩa hoàn thành

- Có thể chỉ định địa chỉ dịch vụ mà không sửa mã nguồn.
- Lỗi kết nối hiển thị đúng địa chỉ + mã + gợi ý; app không treo.
- Integration test chứng minh kết nối và cài đặt qua server thật ở port tạm.
- Tài liệu có lệnh chạy trên PC và cách trỏ từ điện thoại.
- Báo cáo: file sửa, lệnh chạy, log/hash thật, giới hạn còn lại.
