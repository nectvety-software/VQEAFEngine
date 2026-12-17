# Mạng & Dịch vụ hệ thống (host-side)

Tài liệu này mô tả hai tầng **chạy trong tiến trình host**:

| Tầng | Vị trí | Nội dung |
| --- | --- | --- |
| **Hạ tầng phát triển ứng dụng** (App Development Stack / SDK & Tooling) | `sdk/net/` | HTTP/HTTPS, REST/JSON, CLI `qeaf net` |
| **Khung giao diện & Dịch vụ hệ thống** (Application Framework & Runtime) | `sdk/net/services.py` | window, activity, connectivity, content, location |

## Giới hạn phải biết trước

Đây **không** phải Android. Ứng dụng `.qeapp` chạy trong một sandbox rất hẹp:

- Bảng ABI v6 (`framework/application_api/qeaf_api.h`) có **15 hàm** vẽ/đọc
  file/quyền; ABI v7 thêm `write_file`, `list_dir`, `remove_file`, `now_ms`;
  ABI v8 thêm clipboard/IME/font scale; ABI v6–v8 **không có hàm mạng**.
  **ABI v9** thêm 6 hàm socket TCP/UDP không chặn do host mở
  (`qeaf_net_resolve/open/state/send/recv/close`, xem
  [ABI_V9.md](ABI_V9.md)) — vẫn không có `socket`, HTTP client hay DNS trực
  tiếp trong module.
- Quyền (`qeaf_native_abi.h`) có 6: `ui.display`, `storage.read`,
  `storage.write.app`, `input.receive`, `media.read`, `net.internet` (bit 5,
  chỉ dùng từ ABI v9).
- Module biên dịch `-target x86_64-freestanding-none`: **không libc, không
  malloc, không float, không syscall**, không đồng hồ, không thread.

Vì vậy một app **không thể** tự mở socket. Mọi truy cập mạng phải do host làm
thay (ABI v9: host giữ fd và kiểm tra quyền `net.internet` ở từng lời gọi).
Các API Android/Java sau **không tồn tại và không thể tồn tại** trong mô hình
này:

`OkHttp`, `Retrofit`, `HttpURLConnection`, `gRPC`, `WebSocket` (phía app),
`BluetoothAdapter`, `UsbManager`/ADB, `ActivityManager`, `WindowManager`,
`LocationManager`, `ConnectivityManager`, `ContentProvider` — dưới dạng API
**cho app gọi**.

Bảng ABI nằm trong `qeaf-sim.exe` mà IDE dùng; **source của binary này không còn**
(đi cùng `D:\QEAFIVELS-Os`), nên hiện tại không thể thêm hàm vào ABI cho đường
simulator. Xem [ABI_V9.md](ABI_V9.md) để biết broker mạng đã mở lại ở ABI v9.

## Hạ tầng phát triển ứng dụng — `sdk/net/`

Chỉ dùng thư viện chuẩn. Không thêm `requests` vì host Python đóng gói sẵn chỉ
mang theo stdlib.

### `HttpClient`

```python
import sys
sys.path.insert(0, "sdk")
import net

client = net.HttpClient(timeout=10.0, retries=2, max_bytes=4 * 1024 * 1024)
response = client.get("https://api.example.com/v1/items",
                      headers={"Accept": "application/json"})
if response.ok:
    data = response.json()
else:
    print(response.status, response.reason, response.text())
```

Hành vi được bảo đảm:

- **Chỉ nhận `http`/`https`.** `file:` và `ftp:` bị từ chối (`UnsupportedScheme`)
  vì `urllib` chấp nhận chúng — đó sẽ là một đường đọc file cục bộ trá hình.
- **Trần kích thước** `max_bytes` (mặc định 8 MiB). Vượt → `ResponseTooLarge`;
  body được đọc theo từng khối 64 KiB nên không bao giờ nạp cả trang vào RAM.
- **4xx/5xx là dữ liệu**, không phải exception. Gọi `response.raise_for_status()`
  nếu muốn ném `HttpStatusError`.
- **Retry** chỉ áp cho lỗi transport (`TransportError`) và 5xx, backoff lũy thừa;
  **không** retry 4xx.
- **TLS** xác thực mặc định. `verify_tls=False` chỉ dành cho kiểm thử.

`Response` có: `status`, `reason`, `headers`, `body`, `elapsed_ms`, `url` (URL
cuối sau redirect), `ok`, `header(name)`, `text()`, `json()`, `raise_for_status()`.

### `RestClient`

```python
api = net.RestClient("https://api.example.com", headers={"X-Key": "..."})
items = api.get_json("/v1/items", params={"page": 2})   # ném nếu không 2xx
created = api.post_json("/v1/items", {"name": "Bàn"})
```

`get_json` / `post_json` / `put_json` / `delete_json` coi mọi mã ngoài 2xx là
thất bại và trả JSON đã parse. Cần phản hồi thô thì dùng `api.request(...)`.

### CLI

```bat
qeaf net services
qeaf net status
qeaf net fetch https://example.com/ --output tmp/page.html
qeaf net json https://api.example.com/v1/items
qeaf net fetch https://example.com/ --method POST --data "{}" --header "X-Key: abc"
```

Mã trả về: `0` thành công, `1` lỗi mạng/HTTP, `2` tham số sai.

## Dịch vụ hệ thống — `sdk/net/services.py`

```python
registry = net.default_registry()          # hoặc default_registry(content_root=...)
registry.report()                          # list[ServiceInfo]
registry.require("window").metrics()
```

| Dịch vụ | Trạng thái | Thật hay không |
| --- | --- | --- |
| `window` | có sẵn | Thật — 720×1560, 360×780 dp, orientation, status bar/nav bar/home indicator |
| `activity` | có sẵn | Thật — sáu sự kiện lifecycle, **từ chối chuyển trạng thái sai** |
| `connectivity` | có sẵn | Thật — TCP connect tới `1.1.1.1:53` / `8.8.8.8:53`, cache TTL |
| `content` | có sẵn | Thật — JSON store, ghi nguyên tử, chặn path traversal |
| `location` | **không có sẵn** | Không có GPS/Wi-Fi scan/cell info sau runtime này |

`LocationService` cố ý báo **unavailable** thay vì trả toạ độ bịa. Muốn dùng thì
cắm provider thật:

```python
registry.get("location").set_provider(lambda: {"lat": 21.03, "lon": 105.85,
                                              "accuracy_m": 100, "source": "usb-gps"})
```

`ContentService` lưu một file JSON cho mỗi collection dưới
`%LOCALAPPDATA%\VQEAFEngine\content`; tên collection và key phải khớp
`[A-Za-z0-9][A-Za-z0-9._-]{0,63}`, nếu không sẽ bị từ chối.

## Kiểm thử

`product/vqeafengine/test_net.py` — **29 test**, chạy hoàn toàn offline trên một
HTTP server tạm ở `127.0.0.1`:

```bat
.venv\Scripts\python.exe -m unittest product/vqeafengine/test_net.py -v
```

Đã ghim: mã trạng thái + body, header không phân biệt hoa thường, redirect,
trần kích thước, từ chối `file:`, retry 5xx (và không retry khi hết lượt),
`TransportError` khi cổng đóng, REST join/query, năm dịch vụ, chuyển trạng thái
activity sai bị từ chối, path traversal bị chặn, và location báo thiếu.

## Broker mạng — đã triển khai ở ABI v9

ABI v9 thêm 6 hàm vào `qeaf_app_api_v9` (272 byte) và quyền `net.internet`
(bit 5). App vẫn không tự mở socket: host LinuxViolet giữ tối đa 8 socket IPv4
không chặn mỗi app và kiểm tra quyền ở từng lời gọi.

```c
int (*net_resolve)(const char *host, char *out, size_t cap); /* IPv4 text */
int (*net_open)(int kind, const char *host, uint16_t port);  /* handle 1..8 */
int (*net_state)(int sock);                                  /* CONNECTING/OPEN/<0 */
int (*net_send)(int sock, const void *data, size_t len);
int (*net_recv)(int sock, void *buffer, size_t cap);
int (*net_close)(int sock);
```

- App thăm dò `qeaf_net_state()` trong `on_tick` (ABI v7) nên không chặn UI;
  lỗi kết nối dính tới khi `net_close`, connect quá 10 s báo `-6`.
- Wrapper C ở `framework/application_api/qeaf_net.h`; Rust `ApiV9` trong
  `sdk/rust/src/api.rs`; probe ở
  `examples/abi9-internet-qeapp-native`; test host ở LinuxViolet
  `tools/qeaf/test-host.sh` (`ABI9_OK`, `ABI9_PERMISSION_OK`).
- Vẫn **không có**: TLS/HTTPS, WebSocket, socket lắng nghe, IPv6, proxy,
  quyền theo domain. App muốn HTTP thì tự cài trên TCP; host không kết thúc
  TLS. Simulator IDE (`qeaf-sim.exe` ABI v9, dựng từ `sdk/simulator/win32`)
  chạy được module v9 x86_64 qua Winsock thật (xem
  `examples/abi9-internet-qeapp-native`); module arm64 dùng
  `qeaf-run-host` hoặc thiết bị.

### Bluetooth và USB/ADB — mục tiêu tương lai, chưa triển khai

Không triển khai được ở thời điểm này vì thiếu **cả ba**: không có quyền trong
`qeaf_native_abi.h`, không có syscall (module freestanding), và không có source
simulator để mở rộng ABI. Khi có broker socket ABI v9, hướng khả thi là mở
rộng cùng cơ chế (thêm quyền + hàm bảng mới):

- `bt.scan` / `bt.connect` / `bt.send` — host dùng Win32 Bluetooth API;
- `usb.list` / `usb.open` / `usb.transfer` — host dùng WinUSB;
- `adb.*` chỉ có nghĩa khi host thật sự chạy adb server, không phải trên thiết bị.

Cho tới lúc đó, các dịch vụ này **không** xuất hiện trong registry, và
`registry.require("bluetooth")` ném `ServiceUnavailable` thay vì trả về một
đối tượng rỗng.
