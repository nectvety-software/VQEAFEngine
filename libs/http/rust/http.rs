//! `http` - HTTP/1.1 client for QEAPP native Rust apps.
//!
//! `no_std`, no allocator. Transport is abstracted by [`Transport`], so the
//! same state machine runs on the QEAF ABI v9 sockets inside a `.qen` module
//! and on `std::net::TcpStream` in a host test. This file is the Rust
//! counterpart of `qeaf_http.h` in the same .vqe package.
//!
//! Copy into a project as `src/http.rs` (`mod http;`).
//!
//! ```ignore
//! let mut client = http::Client::new();
//! client.begin(&mut transport, &request, &mut body)?;
//! while client.poll(&mut transport)? == 0 { /* wait a tick */ }
//! ```

#![allow(dead_code)]

pub const LEN_UNKNOWN: u32 = 0xFFFF_FFFF;

pub const OK: i32 = 0;
pub const ERR_ARG: i32 = -1;
pub const ERR_IO: i32 = -2;
pub const ERR_PROTOCOL: i32 = -3;
pub const ERR_OVERFLOW: i32 = -4;
pub const ERR_STATE: i32 = -5;

pub const TX_BUFFER: usize = 1024;
pub const RX_BUFFER: usize = 2048;
pub const MAX_HEADERS: usize = 32;
pub const HEADER_STORE: usize = 2048;

/// Socket abstraction. Semantics:
/// - `open`: socket handle, negative on failure.
/// - `state`: 0 connecting, 1 connected, negative on error.
/// - `send`: bytes accepted, negative when nothing can be sent now.
/// - `recv`: bytes read, 0 when nothing is available, negative when closed.
/// - `close`: releases the socket.
pub trait Transport {
    fn open(&mut self, host: &str, port: u16) -> i32;
    fn state(&mut self, socket: i32) -> i32;
    fn send(&mut self, socket: i32, data: &[u8]) -> i32;
    fn recv(&mut self, socket: i32, data: &mut [u8]) -> i32;
    fn close(&mut self, socket: i32);
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Method {
    Get,
    Post,
    Put,
    Delete,
    Head,
    Patch,
    Options,
}

impl Method {
    pub fn name(self) -> &'static str {
        match self {
            Method::Get => "GET",
            Method::Post => "POST",
            Method::Put => "PUT",
            Method::Delete => "DELETE",
            Method::Head => "HEAD",
            Method::Patch => "PATCH",
            Method::Options => "OPTIONS",
        }
    }
}

/// One request. `extra_headers` are raw lines each ending in CRLF.
pub struct Request<'a> {
    pub host: &'a str,
    pub port: u16,
    pub path: &'a str,
    pub method: Method,
    pub extra_headers: &'a str,
    pub body: &'a [u8],
}

#[derive(Clone, Copy, Default)]
pub struct Response {
    pub status: u16,
    pub http_minor: u8,
    pub chunked: bool,
    pub keep_alive: bool,
    pub complete: bool,
    pub content_length: u32,
    pub body_len: u32,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum State {
    Idle,
    Connecting,
    Sending,
    Receiving,
    Done,
    Failed,
}

#[derive(Clone, Copy, Default)]
struct HeaderRef {
    name: u32,
    name_len: u32,
    value: u32,
    value_len: u32,
}

/// HTTP/1.1 client state machine.
pub struct Client<'a> {
    socket: i32,
    state: State,
    error: i32,
    head: bool,
    headers_done: bool,
    body_mode: u8, // 0 none, 1 content-length, 2 chunked, 3 until close
    chunk_state: u8,
    chunk_left: u32,
    tx: [u8; TX_BUFFER],
    tx_len: usize,
    tx_sent: usize,
    req_body: &'a [u8],
    req_body_sent: usize,
    rx: [u8; RX_BUFFER],
    rx_len: usize,
    body_out_len: u32,
    body_cap: u32,
    header_store: [u8; HEADER_STORE],
    header_store_len: usize,
    headers: [HeaderRef; MAX_HEADERS],
    header_count: usize,
    pub response: Response,
}

impl<'a> Client<'a> {
    pub fn new() -> Self {
        Self {
            socket: -1,
            state: State::Idle,
            error: OK,
            head: false,
            headers_done: false,
            body_mode: 0,
            chunk_state: 0,
            chunk_left: 0,
            tx: [0; TX_BUFFER],
            tx_len: 0,
            tx_sent: 0,
            req_body: &[],
            req_body_sent: 0,
            rx: [0; RX_BUFFER],
            rx_len: 0,
            body_out_len: 0,
            body_cap: 0,
            header_store: [0; HEADER_STORE],
            header_store_len: 0,
            headers: [HeaderRef::default(); MAX_HEADERS],
            header_count: 0,
            response: Response {
                content_length: LEN_UNKNOWN,
                http_minor: 1,
                ..Response::default()
            },
        }
    }

    pub fn state(&self) -> State {
        self.state
    }

    pub fn error(&self) -> i32 {
        self.error
    }

    /// Header by index: (name, value) or None.
    pub fn header(&self, index: usize) -> Option<(&str, &str)> {
        if index >= self.header_count {
            return None;
        }
        let h = self.headers[index];
        let name = core::str::from_utf8(
            &self.header_store[h.name as usize..(h.name + h.name_len) as usize],
        )
        .ok()?;
        let value = core::str::from_utf8(
            &self.header_store[h.value as usize..(h.value + h.value_len) as usize],
        )
        .ok()?;
        Some((name, value))
    }

    /// First header matching `name` (case-insensitive).
    pub fn header_value(&self, name: &str) -> Option<&str> {
        for i in 0..self.header_count {
            if let Some((n, v)) = self.header(i) {
                if n.eq_ignore_ascii_case(name) {
                    return Some(v);
                }
            }
        }
        None
    }

    fn append_lit(&mut self, literal: &[u8]) -> Result<(), i32> {
        if self.tx_len + literal.len() > TX_BUFFER {
            return Err(ERR_OVERFLOW);
        }
        self.tx[self.tx_len..self.tx_len + literal.len()].copy_from_slice(literal);
        self.tx_len += literal.len();
        Ok(())
    }

    fn build(&mut self, request: &Request) -> Result<(), i32> {
        let path = if request.path.is_empty() { "/" } else { request.path };
        self.append_lit(request.method.name().as_bytes())?;
        self.append_lit(b" ")?;
        self.append_lit(path.as_bytes())?;
        self.append_lit(b" HTTP/1.1\r\nHost: ")?;
        self.append_lit(request.host.as_bytes())?;
        if request.port != 0 && request.port != 80 {
            let mut digits = [0u8; 5];
            let mut value = request.port as u32;
            let mut count = 0;
            while value > 0 {
                digits[count] = b'0' + (value % 10) as u8;
                value /= 10;
                count += 1;
            }
            self.append_lit(b":")?;
            for i in 0..count {
                let ch = [digits[count - 1 - i]];
                self.append_lit(&ch)?;
            }
        }
        self.append_lit(b"\r\nConnection: close\r\n")?;
        if !request.extra_headers.is_empty() {
            self.append_lit(request.extra_headers.as_bytes())?;
        }
        if !request.body.is_empty() {
            self.append_lit(b"Content-Length: ")?;
            let mut digits = [0u8; 10];
            let mut value = request.body.len() as u32;
            let mut count = 0;
            if value == 0 {
                digits[0] = b'0';
                count = 1;
            }
            while value > 0 {
                digits[count] = b'0' + (value % 10) as u8;
                value /= 10;
                count += 1;
            }
            for i in 0..count {
                let ch = [digits[count - 1 - i]];
                self.append_lit(&ch)?;
            }
            self.append_lit(b"\r\n")?;
        }
        self.append_lit(b"\r\n")?;
        Ok(())
    }

    /// Starts a request. The response body is appended to `body_out`
    /// (capacity `body_out.len()`; pass an empty slice to discard it).
    pub fn begin(
        &mut self,
        transport: &mut dyn Transport,
        request: &Request<'a>,
        body_out: &mut [u8],
    ) -> i32 {
        self.reset();
        self.head = request.method == Method::Head;
        self.req_body = request.body;
        self.body_cap = body_out.len() as u32;
        if self.build(request).is_err() {
            return ERR_OVERFLOW;
        }
        let socket = transport.open(request.host, if request.port != 0 { request.port } else { 80 });
        if socket < 0 {
            return ERR_IO;
        }
        self.socket = socket;
        self.state = State::Connecting;
        OK
    }

    fn reset(&mut self) {
        self.socket = -1;
        self.state = State::Idle;
        self.error = OK;
        self.headers_done = false;
        self.body_mode = 0;
        self.chunk_state = 0;
        self.chunk_left = 0;
        self.tx_len = 0;
        self.tx_sent = 0;
        self.req_body = &[];
        self.req_body_sent = 0;
        self.rx_len = 0;
        self.body_out_len = 0;
        self.body_cap = 0;
        self.header_store_len = 0;
        self.header_count = 0;
        self.response = Response { content_length: LEN_UNKNOWN, http_minor: 1, ..Response::default() };
    }

    fn fail(&mut self, transport: &mut dyn Transport, error: i32) -> i32 {
        if self.state != State::Failed {
            self.error = error;
            self.state = State::Failed;
            if self.socket >= 0 {
                transport.close(self.socket);
            }
            self.socket = -1;
        }
        self.error
    }

    fn finish(&mut self, transport: &mut dyn Transport) {
        self.response.complete = true;
        self.response.body_len = self.body_out_len;
        self.state = State::Done;
        if self.socket >= 0 {
            transport.close(self.socket);
        }
        self.socket = -1;
    }

    fn consume(&mut self, count: usize) {
        let count = count.min(self.rx_len);
        self.rx.copy_within(count..self.rx_len, 0);
        self.rx_len -= count;
    }

    fn store(&mut self, start: usize, count: usize, body_out: &mut [u8]) -> Result<(), i32> {
        if body_out.is_empty() {
            return Ok(());
        }
        if self.body_out_len + count as u32 > self.body_cap {
            return Err(ERR_OVERFLOW);
        }
        let dst = self.body_out_len as usize;
        for k in 0..count {
            body_out[dst + k] = self.rx[start + k];
        }
        self.body_out_len += count as u32;
        Ok(())
    }

    /// Parses status line + headers at rx[0..rx_len]; returns bytes consumed
    /// (0 when incomplete).
    fn parse_headers(&mut self) -> usize {
        let mut end = 0;
        let mut found = false;
        let mut i = 0;
        while i + 3 < self.rx_len {
            if self.rx[i] == b'\r' && self.rx[i + 1] == b'\n' && self.rx[i + 2] == b'\r' && self.rx[i + 3] == b'\n' {
                end = i;
                found = true;
                break;
            }
            if self.rx[i] == b'\n' && self.rx[i + 1] == b'\n' {
                end = i;
                found = true;
                break;
            }
            i += 1;
        }
        if !found {
            return 0;
        }

        let mut line_end = 0;
        while line_end < end && self.rx[line_end] != b'\n' {
            line_end += 1;
        }
        if line_end < 12 || &self.rx[0..5] != b"HTTP/" || self.rx[5] != b'1' || self.rx[6] != b'.' {
            self.error = ERR_PROTOCOL;
            self.state = State::Failed;
            return end + 4;
        }
        self.response.http_minor = self.rx[7].wrapping_sub(b'0');
        let mut p = 8;
        while p < line_end && self.rx[p] == b' ' {
            p += 1;
        }
        let mut status = 0u16;
        while p < line_end && self.rx[p].is_ascii_digit() {
            status = status.wrapping_mul(10).wrapping_add((self.rx[p] - b'0') as u16);
            p += 1;
        }
        self.response.status = status;

        let mut p = 0;
        while p < end && self.rx[p] != b'\n' {
            p += 1;
        }
        if p < end {
            p += 1;
        }
        while p < end {
            let line_start = p;
            let mut line_end = p;
            while line_end < end && self.rx[line_end] != b'\n' {
                line_end += 1;
            }
            let mut stop = line_end;
            if stop > line_start && self.rx[stop - 1] == b'\r' {
                stop -= 1;
            }
            let mut colon = line_start;
            while colon < stop && self.rx[colon] != b':' {
                colon += 1;
            }
            if colon < stop {
                let mut name_end = colon;
                while name_end > line_start && (self.rx[name_end - 1] == b' ' || self.rx[name_end - 1] == b'\t') {
                    name_end -= 1;
                }
                let mut value_start = colon + 1;
                while value_start < stop && (self.rx[value_start] == b' ' || self.rx[value_start] == b'\t') {
                    value_start += 1;
                }
                let name_len = name_end - line_start;
                let value_len = stop - value_start;
                if self.header_count < MAX_HEADERS && self.header_store_len + name_len + value_len + 2 <= HEADER_STORE {
                    let name_off = self.header_store_len;
                    for k in 0..name_len {
                        self.header_store[name_off + k] = self.rx[line_start + k];
                    }
                    let value_off = name_off + name_len + 1;
                    self.header_store[name_off + name_len] = 0;
                    for k in 0..value_len {
                        self.header_store[value_off + k] = self.rx[value_start + k];
                    }
                    self.header_store[value_off + value_len] = 0;
                    self.header_store_len += name_len + value_len + 2;
                    self.headers[self.header_count] = HeaderRef {
                        name: name_off as u32,
                        name_len: name_len as u32,
                        value: value_off as u32,
                        value_len: value_len as u32,
                    };
                    self.header_count += 1;
                }
                // Semantic headers (name/value ranges inside rx).
                let name_is = |wanted: &str| -> bool {
                    let name = &self.rx[line_start..name_end];
                    wanted.len() == name.len()
                        && wanted.bytes().zip(name.iter()).all(|(a, b)| a.eq_ignore_ascii_case(b))
                };
                if name_is("Content-Length") {
                    let mut v = 0u32;
                    for &c in &self.rx[value_start..stop] {
                        if c.is_ascii_digit() {
                            v = v.wrapping_mul(10).wrapping_add((c - b'0') as u32);
                        }
                    }
                    self.response.content_length = v;
                } else if name_is("Transfer-Encoding") {
                    let value = &self.rx[value_start..stop];
                    if value.eq_ignore_ascii_case(b"chunked") {
                        self.response.chunked = true;
                        self.response.content_length = LEN_UNKNOWN;
                    }
                } else if name_is("Connection") {
                    let value = &self.rx[value_start..stop];
                    if value.eq_ignore_ascii_case(b"keep-alive") {
                        self.response.keep_alive = true;
                    }
                }
            }
            p = line_end + 1;
        }

        self.headers_done = true;
        if self.response.chunked {
            self.body_mode = 2;
        } else if self.response.content_length != LEN_UNKNOWN {
            self.body_mode = 1;
        } else {
            self.body_mode = 3;
        }
        let status = self.response.status;
        if self.head || (100..200).contains(&status) || status == 204 || status == 304 {
            self.body_mode = 0;
        }
        if self.rx.get(end) == Some(&b'\n') {
            end + 2
        } else {
            end + 4
        }
    }

    /// Consumes buffered bytes: headers first, then the body.
    fn parse(&mut self, transport: &mut dyn Transport, body_out: &mut [u8]) -> Result<(), i32> {
        loop {
            if !self.headers_done {
                let used = self.parse_headers();
                if used == 0 {
                    return Ok(());
                }
                self.consume(used);
                if self.state == State::Failed {
                    return Err(self.error);
                }
                if self.body_mode == 0 {
                    self.finish(transport);
                    return Ok(());
                }
                continue;
            }
            match self.body_mode {
                1 => {
                    let want = self.response.content_length;
                    if self.body_out_len >= want {
                        self.finish(transport);
                        return Ok(());
                    }
                    if self.rx_len == 0 {
                        return Ok(());
                    }
                    let take = (want - self.body_out_len).min(self.rx_len as u32) as usize;
                    self.store(0, take, body_out)?;
                    self.consume(take);
                }
                2 => {
                    if self.chunk_state == 0 {
                        let mut p = 0;
                        while p < self.rx_len && self.rx[p] != b'\n' {
                            p += 1;
                        }
                        if p == self.rx_len {
                            return Ok(());
                        }
                        let mut size = 0u32;
                        let mut q = 0;
                        while q < p && self.rx[q] != b' ' && self.rx[q] != b';' {
                            let c = self.rx[q];
                            let digit = if c.is_ascii_digit() {
                                (c - b'0') as u32
                            } else if (b'a'..=b'f').contains(&c) {
                                (c - b'a' + 10) as u32
                            } else if (b'A'..=b'F').contains(&c) {
                                (c - b'A' + 10) as u32
                            } else {
                                break;
                            };
                            size = size.wrapping_mul(16).wrapping_add(digit);
                            q += 1;
                        }
                        self.consume(p + 1);
                        self.chunk_left = size;
                        self.chunk_state = if size == 0 { 3 } else { 1 };
                    } else if self.chunk_state == 1 {
                        if self.rx_len == 0 {
                            return Ok(());
                        }
                        let take = (self.chunk_left as usize).min(self.rx_len);
                        self.store(0, take, body_out)?;
                        self.consume(take);
                        self.chunk_left -= take as u32;
                        if self.chunk_left == 0 {
                            self.chunk_state = 2;
                        }
                    } else if self.chunk_state == 2 {
                        let mut p = 0;
                        while p < self.rx_len && self.rx[p] != b'\n' {
                            p += 1;
                        }
                        if p == self.rx_len {
                            return Ok(());
                        }
                        self.consume(p + 1);
                        self.chunk_state = 0;
                    } else {
                        let mut p = 0;
                        while p + 1 < self.rx_len && !(self.rx[p] == b'\r' && self.rx[p + 1] == b'\n') {
                            p += 1;
                        }
                        if p + 1 >= self.rx_len {
                            return Ok(());
                        }
                        if p == 0 {
                            self.consume(2);
                            self.finish(transport);
                            return Ok(());
                        }
                        self.consume(p + 2);
                    }
                }
                _ => {
                    if self.rx_len > 0 {
                        let take = self.rx_len;
                        self.store(0, take, body_out)?;
                        self.consume(take);
                    }
                    return Ok(());
                }
            }
        }
    }

    /// Drives the request: 0 while working, 1 when complete, negative on error.
    pub fn poll(&mut self, transport: &mut dyn Transport, body_out: &mut [u8]) -> i32 {
        match self.state {
            State::Done => return 1,
            State::Failed => return self.error,
            State::Idle => return ERR_STATE,
            _ => {}
        }
        if self.state == State::Connecting {
            let status = transport.state(self.socket);
            if status == 0 {
                return 0;
            }
            if status < 0 {
                return self.fail(transport, ERR_IO);
            }
            self.state = State::Sending;
        }
        if self.state == State::Sending {
            while self.tx_sent < self.tx_len {
                let sent = transport.send(self.socket, &self.tx[self.tx_sent..self.tx_len]);
                if sent <= 0 {
                    return 0;
                }
                self.tx_sent += sent as usize;
            }
            while self.req_body_sent < self.req_body.len() {
                let sent = transport.send(self.socket, &self.req_body[self.req_body_sent..]);
                if sent <= 0 {
                    return 0;
                }
                self.req_body_sent += sent as usize;
            }
            self.state = State::Receiving;
        }
        if let Err(error) = self.parse(transport, body_out) {
            return self.fail(transport, error);
        }
        while self.state == State::Receiving {
            if self.rx_len >= RX_BUFFER {
                return self.fail(transport, ERR_OVERFLOW);
            }
            let got = transport.recv(self.socket, &mut self.rx[self.rx_len..]);
            if got == 0 {
                return 0;
            }
            if got < 0 {
                if self.headers_done && self.body_mode == 3 {
                    self.finish(transport);
                    return 1;
                }
                return self.fail(transport, ERR_IO);
            }
            self.rx_len += got as usize;
            if let Err(error) = self.parse(transport, body_out) {
                return self.fail(transport, error);
            }
        }
        if self.state == State::Done {
            1
        } else {
            0
        }
    }

    pub fn close(&mut self, transport: &mut dyn Transport) {
        if self.socket >= 0 {
            transport.close(self.socket);
        }
        self.socket = -1;
        self.state = State::Idle;
    }
}
