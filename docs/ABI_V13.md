# ABI v13 — HTTP/HTTPS, REST và gRPC do host mở

ABI v13 là superset tương thích ngược của v12. Prefix v2–v12 giữ nguyên từng
byte; module cũ không bị ảnh hưởng. Bảng v13 dài **472 byte** trên arm64
(2×u32 + 58 con trỏ). Module v13 khai báo `abi_version: 13`, `min_api == 13`
và import `qeaf_app_api_v13`.

## 1. Vì sao cần ABI mới

Module freestanding không có libc, không có TLS, không có thread. Vì vậy
không thể gọi OkHttp, Retrofit, HttpURLConnection hay gRPC client bên trong
module. ABI v13 đưa các khả năng đó về phía **host**: host giữ kết nối
HTTP/HTTPS, kết thúc TLS bằng trust store hệ thống, tự theo redirect và đóng
khung gRPC. App chỉ gửi yêu cầu và thăm dò kết quả trong `on_tick()`.

| API quen thuộc | Tương đương QEAF | Header |
| --- | --- | --- |
| `OkHttpClient` (request/response, header, body) | `qeaf_http_start/poll/status/header/read/close` | `qeaf_web.h` |
| `HttpURLConnection` (GET/POST, status code, stream body) | cùng bộ hàm `qeaf_web_*` | `qeaf_web.h` |
| `Retrofit` (base URL + path + query + Bearer token) | `qeaf_rest_start` + `qeaf_web_*` | `qeaf_rest.h` |
| gRPC unary (`Stub.newBlockingStub`) | `qeaf_grpc_call/poll/status/message/close` | `qeaf_grpc.h` |

## 2. Bảng hàm thêm mới

Giữ 48 con trỏ của v12 rồi thêm 11 hàm:

```c
/* HTTP/HTTPS: host giữ tối đa 4 handle mỗi app */
int (*http_start)(int method, const char *url, const char *headers,
                  const void *body, size_t body_len);
int (*http_poll)(int handle);          /* 0 đang chạy, 1 xong, <0 lỗi */
int (*http_status)(int handle);        /* 100..599 hoặc <0 */
int (*http_header)(int handle, const char *name, char *out, size_t cap);
int (*http_read)(int handle, void *buffer, size_t cap);
int (*http_close)(int handle);

/* gRPC unary: host giữ tối đa 4 call mỗi app */
int (*grpc_call)(const char *url, const void *request, size_t request_len,
                 const char *metadata, void *response, size_t response_cap);
int (*grpc_poll)(int handle);          /* -5 chờ, >=0 độ dài response, <0 lỗi */
int (*grpc_status)(int handle);        /* grpc-status: 0 = OK */
int (*grpc_message)(int handle, char *out, size_t cap);
int (*grpc_close)(int handle);
```

Hằng số:

- `QEAF_HTTP_SVC_GET..QEAF_HTTP_SVC_OPTIONS` (1..7).
- `QEAF_HTTP_SERVICE_MAX = 4`, `QEAF_HTTP_SERVICE_MAX_IO = 1048576`.
- `QEAF_GRPC_MAX_CALLS = 4`, `QEAF_GRPC_MAX_IO = 1048576`.
- Lỗi HTTP: `QEAF_HTTP_SVC_ERR_GENERIC(-1)`, `PERM(-2)`, `ARG(-3)`,
  `LIMIT(-4)`, `AGAIN(-5)`, `STATE(-6)`, `NET(-7)`, `TLS(-8)`, `HTTP(-9)`,
  `TOO_LARGE(-10)`.
- Lỗi gRPC: `QEAF_GRPC_ERR_GENERIC(-1)`, `PERM(-2)`, `ARG(-3)`, `LIMIT(-4)`,
  `AGAIN(-5)`, `STATE(-6)`, `NET(-7)`, `TLS(-8)`, `PROTO(-9)`,
  `TOO_LARGE(-10)`.

## 3. Hành vi

- Mọi lời gọi HTTP/gRPC cần quyền `net.internet` (bit 5); thiếu quyền trả
  `-2` và host ghi log từ chối.
- `http_start` chỉ nhận `http://` hoặc `https://`; URL, method, body sai trả
  `-3` ngay. Handle trả về ngay (1..4), worker của host chạy nền.
- `http_poll` trả 0 khi chờ, 1 khi xong, hoặc lỗi âm dính. Sau khi xong,
  `http_status` trả mã HTTP (4xx/5xx vẫn là dữ liệu, không phải lỗi),
  `http_header` tìm header không phân biệt hoa thường, `http_read` đọc body
  từng khối (0 = hết body).
- Host theo redirect, xác thực TLS mặc định; lỗi chứng chỉ trả `-8`.
- `grpc_call` yêu cầu `https://` và URL dạng
  `https://host:port/package.Service/Method`; `http://` trả `-3`. Host thêm
  khung 5 byte `[0][len big-endian]` và gửi HTTP/2 với
  `Content-Type: application/grpc`, `TE: trailers`. `grpc_poll` trả
  `QEAF_GRPC_ERR_AGAIN (-5)` khi chờ, độ dài message (`>= 0`, kể cả `0` cho
  message rỗng) khi xong, hoặc lỗi âm khác. `grpc_status`/`grpc_message` đọc
  trailer `grpc-status`, `grpc-message`. Response HTTP khác 200 được ánh xạ
  sang grpc-status (404→12, 401→16, 403→7, 429/502/503/504→14, khác→2) và
  body không bị parse như khung gRPC.

## 4. Wrapper C

- `framework/application_api/qeaf_web.h` — `qeaf_web_start/get/post/poll/status/
  header/read/close` (OkHttp/HttpURLConnection).
- `framework/application_api/qeaf_rest.h` — `qeaf_rest_start(api, method,
  base_url, path, query, bearer, body, body_len)`, `qeaf_rest_ok`,
  `qeaf_rest_client_error` (Retrofit). Dựng URL + `Accept`,
  `Content-Type`, `Authorization: Bearer` trong bộ đệm tĩnh 768/384 byte.
- `framework/application_api/qeaf_grpc.h` — `qeaf_grpc_call/poll/status/
  message/close`.

Trên host v12 trở xuống wrapper trả `-1`.

## 5. Hiện thực

- Windows host port (`sdk/simulator/win32/src/qeaf_services.inc`): WinHTTP
  cho cả HTTP/HTTPS và gRPC (HTTP/2 qua TLS), mỗi request một worker thread
  Win32; slot tĩnh, không cấp phát trên đường module. Liên kết thêm
  `-lwinhttp`.
- LinuxViolet `qeaf-run`/`qeaf-run-host` chưa có bảng v13; module v13 cần
  runtime có bảng này.

## 6. Giới hạn

- Không có WebSocket, HTTP/3, proxy do app chọn, cookie jar, cache hay
  multipart builder; app tự ghép header/body.
- gRPC chỉ hỗ trợ unary; không streaming, không nén, không load-balancing.
- Không có JSON parser trong ABI; app tự parse body (hoặc dùng thư viện).
- Response body bị giới hạn 1 MiB mỗi handle.

## 7. Kiểm chứng

`examples/abi13-http-qeapp-native` chạy trên `qeaf-run-host.exe` với HTTP
server loopback ở `127.0.0.1:47830`:

```
V13-CREATE abi=13
V13-GET 200 hello-abi13
V13-HEADER 10 text/plain
V13-CLOSE 0
V13-REST 200
V13-BADURL -3
V13-BADMETHOD -3
V13-REFUSED -7
V13-GRPC-HTTP -3
V13-GRPC-NET -7
```

Chạy lại cùng module với manifest bỏ `net.internet`: mọi dòng là `-2`
(`V13-GET -2`, `V13-GRPC-NET -2`, ...).

Kiểm chứng thêm với internet thật trên `qeaf-run-host.exe` (probe tạm):

```
NET-HTTPS-HDR 24 text/html; charset=utf-8
NET-HTTPS-BODY 200 <!doctype html>...
NET-SELFSIGNED -8
```

- `https://example.com/` trả 200, đọc được header và body qua TLS.
- Server HTTPS tự ký bị từ chối với `-8` (`QEAF_HTTP_SVC_ERR_TLS`).
- `grpc_call` tới endpoint HTTPS trả HTTP 404 (`www.google.com`) hoàn tất
  với `grpc-status 12` (không còn lỗi `-9`); endpoint trả HTTP 403
  (`grpcbin.test.k6.io`) cho `grpc-status 7`. Chưa kiểm chứng được parse
  khung/trailer với server gRPC thật (endpoint công khai bị chặn hoặc lỗi TLS).
- `sdk/rust`: `ApiV11`–`ApiV14` (`ApiV11Raw` 368, `ApiV12Raw` 384,
  `ApiV13Raw` 472, `ApiV14Raw` 544 byte) kèm `audio_*`, `gpu_*`, `http_*`,
  `grpc_*`, `bt_*` và hằng lỗi tương ứng.
