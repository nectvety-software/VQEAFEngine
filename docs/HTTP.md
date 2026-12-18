# HTTP client libraries

Thư viện HTTP client của VQEAFEngine: **HTTP/1.1** và **HTTP/2 (h2c)** trên nền
socket của QEAF ABI v9, viết dạng C header-only kèm bản Rust tương đương, đóng
gói chuẩn `.vqe` (`org.vqeafengine.http`, `kind: header`, phiên bản `0.1.0`).

Trong LinuxViolet **chưa có** thư viện HTTP/HTTP2 client dùng lại được: chỉ có
HTTP *server* tĩnh (Python trên PC, `tools/serve.py`) và một helper HTTP/1.1
nội bộ cho Chrome DevTools trong `tools/browser-rs`. Vì vậy thư viện này là bản
đầu tiên của hệ.

## Nội dung gói

| File trong gói | Ngôn ngữ | Dùng cho |
| --- | --- | --- |
| `include/qeaf_http.h` | C11 header-only | HTTP/1.1 client (ABI v6..v9) |
| `include/qeaf_http2.h` | C11 header-only | HTTP/2 client h2c (ABI v6..v9) |
| `src/http.rs` | Rust `no_std` | HTTP/1.1 client |
| `src/http2.rs` | Rust `no_std` | HTTP/2 client |
| `docs/HTTP.md` | — | tài liệu này |

Phụ thuộc: `org.vqeafengine.qeaf` (và `org.vqeafengine.net` khi app cần socket
QEAF; quyền `net.internet` vẫn do app khai báo).

## Kiến trúc

Cả hai client là state machine không chặn, không cấp phát, làm việc trên một
**vtable transport** `qeaf_http_io_t` (C) / trait `Transport` (Rust):

```c
typedef struct {
    void *user;
    int (*open)(void *user, const char *host, uint16_t port);
    int (*state)(void *user, int socket);

    int (*send)(void *user, int socket, const void *data, uint32_t length);
    int (*recv)(void *user, int socket, void *data, uint32_t capacity);
    void (*close)(void *user, int socket);
} qeaf_http_io_t;
```

Hợp đồng: `open` trả socket (hoặc < 0), `state` 0 = đang kết nối / 1 = xong /
< 0 lỗi, `send` số byte nhận được hoặc < 0 khi chưa gửi được, `recv` số byte đọc
được, 0 khi chưa có dữ liệu, < 0 khi đóng.

Nhờ vậy cùng một mã chạy trong `.qen` (socket QEAF) và trên host (Winsock/POSIX)
để test thật.

### Adapter cho QEAF ABI v9

```c
#include "qeaf_net.h"

static int net_open(void *user, const char *host, uint16_t port)
{
    return qeaf_net_open((const qeaf_app_api_v6 *)user, QEAF_NET_TCP, host, port);
}

static int net_state(void *user, int sock)
{
    int state = qeaf_net_state((const qeaf_app_api_v6 *)user, sock);
    if(state == QEAF_NET_OPEN) return 1;
    if(state == QEAF_NET_CONNECTING) return 0;
    return -1;
}

static int net_send(void *user, int sock, const void *data, uint32_t len)
{
    int sent = qeaf_net_send((const qeaf_app_api_v6 *)user, sock, data, len);
    return sent > 0 ? sent : -1;
}

static int net_recv(void *user, int sock, void *data, uint32_t cap)
{
    int got = qeaf_net_recv((const qeaf_app_api_v6 *)user, sock, data, cap);
    if(got > 0) return got;
    if(got == QEAF_NET_ERR_AGAIN) return 0;   /* nothing yet */
    return -1;                                /* closed or error */
}

static void net_close(void *user, int sock)
{
    (void)qeaf_net_close((const qeaf_app_api_v6 *)user, sock);
}
```

Không có TLS trên ABI hiện tại: chỉ `http://` và h2c cleartext.

## HTTP/1.1: `qeaf_http.h`

```c
#include "qeaf_http.h"

qeaf_http_client_t client;
qeaf_http_request_t request = {0};
uint8_t body[4096];

request.host = "192.168.42.2";
request.port = 8000;
request.path = "/apps/index.txt";
request.method = QEAF_HTTP_GET;

if(qeaf_http_begin(&client, &io, &request, body, sizeof(body)) == QEAF_HTTP_OK) {
    int status;
    while((status = qeaf_http_poll(&client)) == 0) {
        /* chờ tick kế tiếp */
    }
    if(status > 0) {
        client.response.status;       /* 200 */
        client.response.body_len;     /* bytes trong body */
        qeaf_http_header(&client, "content-type");
    }
}
qeaf_http_close(&client);
```

Hỗ trợ: request builder (GET/POST/PUT/DELETE/HEAD/PATCH/OPTIONS, header phụ,
body), `Content-Length`, `Transfer-Encoding: chunked`, body tới khi đóng
kết nối, 1xx/204/304, HEAD, lưu header và tra cứu không phân biệt hoa thường.
Buffer cấu hình bằng `QEAF_HTTP_TX_BUFFER`, `QEAF_HTTP_RX_BUFFER`,
`QEAF_HTTP_MAX_HEADERS`, `QEAF_HTTP_HEADER_STORE`.

## HTTP/2: `qeaf_http2.h`

h2c prior knowledge (không TLS/ALPN), một stream hoạt động mỗi client.

```c
#include "qeaf_http2.h"

qeaf_h2_client_t client;
qeaf_h2_request_t request = {0};
uint8_t body[4096];

request.host = "127.0.0.1";
request.port = 8080;
request.path = "/api/status";
request.method = QEAF_HTTP_GET;

if(qeaf_h2_begin(&client, &io, &request, body, sizeof(body)) == QEAF_H2_OK) {
    int status;
    while((status = qeaf_h2_poll(&client)) == 0) {
        /* chờ tick kế tiếp */
    }
    if(status > 0) {
        client.response.status;      /* :status */
        client.response.body_len;
        qeaf_h2_header(&client, "content-type");
    }
}
qeaf_h2_close(&client);
```

Đã cài theo RFC 9113 / RFC 7541:

- preface, trao đổi SETTINGS + ACK, PING + ACK;
- HEADERS/CONTINUATION, HPACK encode (indexed static + literal, không
  Huffman) và decode (static + dynamic table, size update, **Huffman**);
- DATA với flow control connection/stream và WINDOW_UPDATE;
- RST_STREAM / GOAWAY trả lỗi (`QEAF_H2_ERR_STREAM`).

Buffer: `QEAF_H2_TX_BUFFER`, `QEAF_H2_RX_BUFFER`, `QEAF_H2_HPACK_TX/RX`,
`QEAF_H2_RECV_WINDOW`.

## Rust

`src/http.rs` và `src/http2.rs` chép vào `src/` của dự án Rust, khai báo
`mod http; mod http2;`. API giữ nguyên tên khái niệm:

```rust
let mut client = http::Client::new();
client.begin(&mut transport, &request, &mut body)?;
while client.poll(&mut transport, &mut body)? == 0 {}

let mut client = http2::Client::new();
client.begin(&mut transport, &request, &mut body)?;
while client.poll(&mut transport, &mut body)? == 0 {}
```

Transport là trait `http::Transport`; app cài đặt nó bằng `qeaf_net_*` (ABI v9).
Lưu ý: bản Rust là bản tham chiếu chạy trên host; khi build vào `.qen` module
native, tránh các đường panic (bounds check) hoặc dùng bản C cho đường QEAPP.

## Bảng HPACK

Static table và Huffman code sinh từ RFC 7541 bằng:

```sh
python libs/http/hpack_tables.py tmp/h2/rfc7541.txt
```

Script ghi đè block `@generated hpack` trong `qeaf_http2.h` và
`http2.rs` từ Appendix A/B của RFC.

## Kiểm chứng

- `qeaf_http.h`: probe host (Winsock) chạy với HTTP server Python thật - 10
  ca: plain, chunked, close-delimited, 204, HEAD, POST echo, 404, header tuỳ
  biến, redirect 302 + Location, tra cứu header.
- `qeaf_http2.h`: probe host với h2c server Python (framing + HPACK viết tay,
  Huffman encode từ RFC) - 7 ca: GET, header Huffman, dynamic table, body
  100 000 byte có flow control, POST echo, 404, RST_STREAM; PING ACK và
  SETTINGS ACK xác nhận ở phía server.
- HPACK: vector chuẩn RFC 7541 C.4.1, C.6.1, C.3.1/C.3.2 (Huffman + dynamic
  table) chạy qua `qeaf_h2_hpack_decode`.
- Rust: cùng bộ ca chạy qua `cargo` với `std::net::TcpStream` - ALL PASS.

## Đóng gói

```sh
python sdk/tools/vqe.py pack
python sdk/tools/vqe.py list  dist/vqe/vqeafengine-http-0.1.0.vqe
python sdk/tools/vqe.py verify dist/vqe/vqeafengine-http-0.1.0.vqe
python sdk/tools/vqe.py resolve dist/vqe/vqeafengine-http-0.1.0.vqe build/http --repo dist/vqe
```
