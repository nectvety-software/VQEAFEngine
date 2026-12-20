# ABI v9 — Kết nối internet (socket TCP/UDP do host mở)

> ABI v10 (system overlay) là superset của bảng này; xem
> [OVERLAY.md](OVERLAY.md).

ABI v9 là phần bổ sung tương thích ngược của bảng ABI v8. Prefix v2–v8 giữ
nguyên từng byte; module ABI cũ không bị ảnh hưởng. Bảng v9 dài **272 byte**
trên arm64 (2×u32 header + 33 con trỏ), được kiểm tra bằng hằng số kích thước
trong `sdk/rust/src/api.rs` (`ApiV9Raw`) và `qeaf_api_supports_v9()`.

## 1. Bố cục bảng

`qeaf_app_api_v9` giữ 27 con trỏ của v8 rồi thêm 6 hàm:

```c
/* Kết nối internet: socket không chặn, host giữ socket thật */
int (*net_resolve)(const char *host, char *out, size_t cap);
int (*net_open)(int kind, const char *host, uint16_t port);
int (*net_state)(int sock);
int (*net_send)(int sock, const void *data, size_t len);
int (*net_recv)(int sock, void *buffer, size_t cap);
int (*net_close)(int sock);
```

Enums và giới hạn:

```c
typedef enum { QEAF_NET_TCP=1, QEAF_NET_UDP=2 } qeaf_net_kind_t;
typedef enum { QEAF_NET_CLOSED=0, QEAF_NET_CONNECTING=1,
               QEAF_NET_OPEN=2 } qeaf_net_state_t;
#define QEAF_NET_MAX_SOCKETS 8u        /* socket mở đồng thời mỗi app */
#define QEAF_NET_MAX_IO 1048576u       /* byte tối đa mỗi lần send/recv */
```

Mã lỗi âm dùng chung cho các hàm v9:

| Hằng | Giá trị | Nghĩa |
|---|---|---|
| `QEAF_NET_ERR_GENERIC` | -1 | lỗi chung, hoặc host không có bảng v9 (wrapper C) |
| `QEAF_NET_ERR_PERM` | -2 | thiếu quyền `net.internet` |
| `QEAF_NET_ERR_ARG` | -3 | tham số hoặc handle sai |
| `QEAF_NET_ERR_LIMIT` | -4 | đã mở đủ 8 socket |
| `QEAF_NET_ERR_RESOLVE` | -5 | không phân giải được host |
| `QEAF_NET_ERR_TIMEOUT` | -6 | kết nối quá 10 s |
| `QEAF_NET_ERR_REFUSED` | -7 | peer từ chối kết nối |
| `QEAF_NET_ERR_UNREACH` | -8 | mạng/host không tới được |
| `QEAF_NET_ERR_AGAIN` | -9 | chưa sẵn sàng, thử lại ở tick sau |
| `QEAF_NET_ERR_STATE` | -10 | sai trạng thái (gửi/nhận khi chưa OPEN) |
| `QEAF_NET_ERR_CLOSED` | -11 | peer đóng/đặt lại kết nối |

## 2. Runtime chọn bảng

| Module `abi_version` | Bảng truyền vào `create()` |
|---|---|
| 2–6 | `qeaf_app_api_v6` (đóng băng, `abi_version = 6`) |
| 7 | `qeaf_app_api_v7` |
| 8 | `qeaf_app_api_v8` |
| 9 | `qeaf_app_api_v9` |

Module v9 phải import `qeaf_app_api_v9` và đặt `min_api == 9`. Runtime
LinuxViolet chọn bảng theo `abi_version` trong `qeaf-run.c`; `qen_loader.c`
chỉ chấp nhận đúng import của ABI đã khai báo.

## 3. Quyền `net.internet`

- Bit `QEAF_PERM_NET_INTERNET = 1u << 5` (32) trong `qeaf_native_abi.h`;
  `qeaf_permission_bit("net.internet")` trả bit này.
- Manifest phải khai báo `"permissions": [..., "net.internet"]`; host kiểm
  tra ở **từng lời gọi** `net_resolve`/`net_open`/`net_state`/`net_send`/
  `net_recv` và trả `-2` khi thiếu.
- `net_close` chỉ kiểm tra handle: không mở được socket thì cũng không có
  handle để đóng.
- Quyền là toàn bộ hay không, **không** theo domain/host/cổng.

## 4. Vòng đời socket (không chặn)

1. `net_resolve(host, out, cap)` — `host` là IPv4 dạng chuỗi hoặc tên DNS.
   Literal IPv4 trả ngay (không DNS); hostname gọi resolver của host. Ghi
   chuỗi IPv4 NUL-terminated vào `out` (`cap` ≥ 16) và trả độ dài (> 0), hoặc
   lỗi âm (`-3` tham số, `-5` không phân giải được).
2. `net_open(kind, host, port)` — trả handle `1..8` ngay lập tức. TCP bắt đầu
   connect không chặn (`QEAF_NET_CONNECTING`); UDP `connect` socket datagram
   (`QEAF_NET_OPEN` nếu xong ngay). `port == 0`, `kind` lạ, host rỗng/quá 255
   ký tự → `-3`; đã đủ 8 socket → `-4`.
3. `net_state(sock)` — trả `QEAF_NET_CONNECTING`/`QEAF_NET_OPEN` (≥ 0) hoặc
   lỗi âm. Lỗi **dính** tới khi `net_close`. TCP quá 10 s báo `-6` và host
   đóng fd. App thăm dò hàm này trong `on_tick`.
4. `net_send(sock, data, len)` — trả số byte đã nhận (> 0, tối đa 1 MiB mỗi
   lần), `0` khi `len == 0`, `-9` khi buffer gửi đầy (gửi phần còn lại ở tick
   sau), `-10` nếu socket chưa OPEN.
5. `net_recv(sock, buf, cap)` — trả số byte đọc được (> 0), `0` khi peer đóng
   thứ tự, `-9` khi chưa có dữ liệu, `-11` khi bị reset, `-10` nếu chưa OPEN.
6. `net_close(sock)` — đóng fd, giải phóng slot; trả `0` hoặc `-3` nếu handle
   sai.

Module vẫn là ảnh freestanding một luồng: không libc, không syscall, không
thread. Mọi lời gọi trên đều đi qua host; chỉ `net_resolve`/`net_open` với
hostname mới có thể chặn ngắn theo resolver của host, literal IPv4 thì không.

## 5. Host LinuxViolet (`tools/qeaf/src/qeaf_host.c`)

- 8 slot `{used, fd, kind, state, opened_ms}`; handle = slot + 1;
  `qeaf_host_init()` đóng toàn bộ slot cũ.
- Socket IPv4 `SOCK_STREAM`/`SOCK_DGRAM`, đặt `O_NONBLOCK` + `FD_CLOEXEC`;
  `connect()` ngay: `0` → OPEN, `EINPROGRESS` → CONNECTING.
- `net_state` khi CONNECTING: quá 10 s theo `CLOCK_MONOTONIC` → đóng fd, lưu
  `-6`; `poll(POLLOUT, 0)` + `getsockopt(SO_ERROR)` → OPEN hoặc ánh xạ lỗi
  (`ECONNREFUSED`→-7, `ETIMEDOUT`→-6, unreachable→-8, reset→-11).
- `net_send` dùng `MSG_NOSIGNAL` (không phát SIGPIPE) và kẹp 1 MiB.
- `net_recv`: `EAGAIN`/`EWOULDBLOCK`/`EINTR` → `-9`.
- `net_resolve`: `inet_pton` trước (không DNS), sau đó `getaddrinfo(AF_INET)`
  rồi `inet_ntop`.

## 6. Wrapper C / Rust

- C: `framework/application_api/qeaf_net.h` cung cấp `qeaf_net_resolve`,
  `qeaf_net_open`, `qeaf_net_state`, `qeaf_net_send`, `qeaf_net_recv`,
  `qeaf_net_close` trên `const qeaf_app_api_v6 *api`; dùng `qeaf_api_v9()`
  kiểm tra size + version. Host v6–v8 không có bảng v9 nên wrapper trả `-1`
  (`QEAF_NET_ERR_GENERIC`).
- Rust: `sdk/rust/src/api.rs` thêm `ApiV9Raw`, `ApiV9` (layout 272 byte, có
  assert `size_of`), các phương thức `net_resolve`/`net_open`/`net_state`/
  `net_send`/`net_recv`/`net_close`, hằng `NET_*`/`NET_ERR_*`,
  `PERM_NET_INTERNET` và `permission_bit("net.internet")`, cùng toàn bộ API
  v8. `ApiV8Raw`/`ApiV9Raw` liệt kê đủ từng field (không lồng struct con) để
  macro `impl_media_api!` truy cập trực tiếp.

## 7. Khả dụng runtime

| Runtime | v6 | v7 | v8 | v9 |
|---|---|---|---|---|
| LinuxViolet `qeaf-run` (device/host) | có | có | có | **có** |
| `qeaf-sim.exe` (ABI v2..v9, `sdk/simulator/win32`) | có | có | có | **có** |

Trên simulator, socket đi qua Winsock thật nên mọi lời gọi chặn có thể lâu hơn
Linux (ví dụ `connect` tới cổng đóng trên Windows mất ~2 s mới báo từ chối);
vẫn nên gọi `qeaf_net_state()`/`qeaf_net_recv()` theo kiểu không chặn trong
`frame()`/`on_tick` thay vì chờ trong một callback.

## 8. Không thuộc ABI v9

TLS/HTTPS (app tự cài HTTP/1.1 trên TCP nếu cần; host không kết thúc TLS),
helper WebSocket, socket lắng nghe (server), IPv6, multicast/broadcast, raw
packet, proxy, truy vấn DNS khác bản ghi A, quyền theo domain/host, audio, GPU
và sandbox kernel. UDP là socket đã `connect` tới đúng một host:port, không có
`sendto`/`recvfrom` tới địa chỉ tuỳ ý.

## 9. Kiểm chứng

- Probe: `examples/abi9-internet-qeapp-native` (manifest `abi_version: 9`,
  quyền `net.internet`). Chạy `qeaf-run-host` với echo server loopback:
  `V9-ECHO 9 pong:ping`, `V9-CONNECT-REFUSED -7`, `V9-LIMIT -4`; chạy lại
  cùng module với manifest không có `net.internet`: `V9-RESOLVE -2`,
  `V9-OPEN -2`.
- LinuxViolet `tools/qeaf/test-host.sh` khối ABI9 in ra `ABI9_OK` và
  `ABI9_PERMISSION_OK`.
- SDK: `product/vqeafengine/test_sdk.py` (gói abi 9 + quyền `net.internet`),
  `cargo test --manifest-path sdk/rust/Cargo.toml`,
  `cargo test --locked -p qeaf-format -p qeaf-pack`.
