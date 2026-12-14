# Mạng & Dịch vụ hệ thống (host-side)

Tài liệu này mô tả hai tầng **chạy trong tiến trình host**:

| Tầng | Vị trí | Nội dung |
| --- | --- | --- |
| **Hạ tầng phát triển ứng dụng** (App Development Stack / SDK & Tooling) | `sdk/net/` | HTTP/HTTPS, REST/JSON, CLI `qeaf net` |
| **Khung giao diện & Dịch vụ hệ thống** (Application Framework & Runtime) | `sdk/net/services.py` | window, activity, connectivity, content, location |

## Giới hạn phải biết trước

Đây **không** phải Android. Ứng dụng `.qeapp` chạy trong một sandbox rất hẹp:

- Bảng ABI v6 (`framework/application_api/qeaf_api.h`) có **đúng 15 hàm**, toàn
  bộ là vẽ, đọc file và cấp quyền:
  `log_utf8`, `draw_text`, `request_permission`, `read_file`, `free`,
  `blit_pixels`, `read_file_part`, `draw_text_weighted`, `layout_split_weighted`,
  `measure_text`, `draw_text_ex`, `fill_rounded_rect`, `draw_elevation`.
- Quyền (`qeaf_native_abi.h`) chỉ có 5: `ui.display`, `storage.read`,
  `storage.write.app`, `input.receive`, `media.read`. **Không có quyền mạng.**
- Module biên dịch `-target x86_64-freestanding-none`: **không libc, không
  malloc, không float, không syscall**, không đồng hồ, không thread.

Vì vậy một app **không thể** tự mở socket. Mọi truy cập mạng phải do host làm
thay. Các API Android/Java sau **không tồn tại và không thể tồn tại** trong mô
hình này:

`OkHttp`, `Retrofit`, `HttpURLConnection`, `gRPC`, `WebSocket` (phía app),
`BluetoothAdapter`, `UsbManager`/ADB, `ActivityManager`, `WindowManager`,
`LocationManager`, `ConnectivityManager`, `ContentProvider` — dưới dạng API
**cho app gọi**.

Bảng ABI nằm trong `qeaf-sim.exe` mà IDE dùng; **source của binary này không còn**
(đi cùng `D:\QEAFIVELS-Os`), nên hiện tại không thể thêm hàm vào ABI cho đường
simulator. Xem [Tương lai](#tương-lai-abi-v7) để biết điều kiện mở lại.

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

## Tương lai: ABI v7

Để app tự gọi mạng, cần một hàm broker trong bảng ABI, ví dụ:

```c
/* Trả 0 và ghi con trỏ + kích thước phản hồi; caller giải phóng bằng free(). */
int (QEAF_APP_CALL *service_call)(const char *service,      /* "net.http" */
                                  const char *request_utf8, /* JSON */
                                  void **out, size_t *out_size);
```

Điều kiện để làm được:

1. **Source runtime.** `D:\os-system\LinuxViolet\tools\qeaf\src\qeaf_host.c`
   dựng `static const qeaf_app_api_v6 g_api` — sửa được cho đường **thiết bị**
   (aarch64). Đường **simulator của IDE** cần source `qeaf-sim.exe` mà hiện
   không còn.
2. **Quyền mới** `net.http` trong `qeaf_native_abi.h` + bit tương ứng.
3. **Đồng hồ.** Broker bất đồng bộ cần thời gian; ABI v6 không có `now_ms`, và
   app chỉ được gọi lại qua `on_input` (mỗi lần chạm). Nếu không thêm tick,
   mọi thiết kế bất đồng bộ đều phải đồng bộ hoá — tức là chặn UI.

### Bluetooth và USB/ADB — mục tiêu tương lai, chưa triển khai

Không triển khai được ở thời điểm này vì thiếu **cả ba**: không có quyền trong
`qeaf_native_abi.h`, không có syscall (module freestanding), và không có source
simulator để mở rộng ABI. Khi ABI v7 tồn tại, hướng khả thi là broker cùng cơ
chế với `net.http`:

- `bt.scan` / `bt.connect` / `bt.send` — host dùng Win32 Bluetooth API;
- `usb.list` / `usb.open` / `usb.transfer` — host dùng WinUSB;
- `adb.*` chỉ có nghĩa khi host thật sự chạy adb server, không phải trên thiết bị.

Cho tới lúc đó, các dịch vụ này **không** xuất hiện trong registry, và
`registry.require("bluetooth")` ném `ServiceUnavailable` thay vì trả về một
đối tượng rỗng.
