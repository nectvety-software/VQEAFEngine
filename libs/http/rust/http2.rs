//! `http2` - HTTP/2 (h2c, cleartext) client for QEAPP native Rust apps.
//!
//! `no_std`, no allocator. One active stream per client. Implements the
//! RFC 9113 framing subset a client needs (preface, SETTINGS, PING, HEADERS,
//! CONTINUATION, DATA, WINDOW_UPDATE, RST_STREAM, GOAWAY) and RFC 7541 HPACK
//! (static + dynamic tables, Huffman decode). This file is the Rust
//! counterpart of `qeaf_http2.h` in the same .vqe package.
//!
//! Copy into a project as `src/http2.rs` (`mod http2;`) next to `http.rs`;
//! the transport is [`crate::http::Transport`].

#![allow(dead_code)]

use crate::http::Transport;

pub const TX_BUFFER: usize = 4096;
pub const RX_BUFFER: usize = 16384;
pub const HPACK_TX: usize = 2048;
pub const HPACK_RX: usize = 8192;
pub const RECV_WINDOW: u32 = 1024 * 1024;
pub const DYN_ENTRIES: usize = 64;
pub const FIELD_MAX: usize = 512;
pub const DEFAULT_WINDOW: i32 = 65535;
pub const DEFAULT_FRAME: u32 = 16384;
pub const MAX_WINDOW: i32 = 0x7FFF_FFFF;

pub const OK: i32 = 0;
pub const ERR_ARG: i32 = -1;
pub const ERR_IO: i32 = -2;
pub const ERR_PROTOCOL: i32 = -3;
pub const ERR_HPACK: i32 = -4;
pub const ERR_OVERFLOW: i32 = -5;
pub const ERR_STATE: i32 = -6;
pub const ERR_STREAM: i32 = -7;

pub const DATA: u8 = 0x00;
pub const HEADERS: u8 = 0x01;
pub const RST_STREAM: u8 = 0x03;
pub const SETTINGS: u8 = 0x04;
pub const PUSH_PROMISE: u8 = 0x05;
pub const PING: u8 = 0x06;
pub const GOAWAY: u8 = 0x07;
pub const WINDOW_UPDATE: u8 = 0x08;
pub const CONTINUATION: u8 = 0x09;

pub const FLAG_END_STREAM: u8 = 0x01;
pub const FLAG_ACK: u8 = 0x01;
pub const FLAG_END_HEADERS: u8 = 0x04;
pub const FLAG_PADDED: u8 = 0x08;
pub const FLAG_PRIORITY: u8 = 0x20;

pub const SETTINGS_HEADER_TABLE_SIZE: u16 = 0x01;
pub const SETTINGS_ENABLE_PUSH: u16 = 0x02;
pub const SETTINGS_MAX_CONCURRENT_STREAMS: u16 = 0x03;
pub const SETTINGS_INITIAL_WINDOW_SIZE: u16 = 0x04;
pub const SETTINGS_MAX_FRAME_SIZE: u16 = 0x05;
pub const SETTINGS_MAX_HEADER_LIST_SIZE: u16 = 0x06;

#[derive(Clone, Copy)]
pub struct HuffmanCode {
    pub code: u32,
    pub bits: u8,
}

#[derive(Clone, Copy, Default)]
struct TrieNode {
    child: [i16; 2],
    symbol: i16,
}

#[derive(Clone, Copy, Default)]
struct DynEntry {
    name_off: u16,
    name_len: u16,
    value_off: u16,
    value_len: u16,
}

#[derive(Clone, Copy, Default)]
pub struct Response {
    pub status: u16,
    pub complete: bool,
    pub body_len: u32,
    pub header_count: u32,
    pub error_code: u32,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum State {
    Idle,
    Connecting,
    Working,
    Done,
    Failed,
}

/// One HTTP/2 request.
pub struct Request<'a> {
    pub host: &'a str,
    pub port: u16,
    pub path: &'a str,
    pub method: &'a str,
    pub headers: &'a [(&'a str, &'a str)],
    pub body: &'a [u8],
}

// @generated hpack begin
pub static HPACK_STATIC: [(&str, &str); 61] = [
    (":authority", ""),
    (":method", "GET"),
    (":method", "POST"),
    (":path", "/"),
    (":path", "/index.html"),
    (":scheme", "http"),
    (":scheme", "https"),
    (":status", "200"),
    (":status", "204"),
    (":status", "206"),
    (":status", "304"),
    (":status", "400"),
    (":status", "404"),
    (":status", "500"),
    ("accept-charset", ""),
    ("accept-encoding", "gzip, deflate"),
    ("accept-language", ""),
    ("accept-ranges", ""),
    ("accept", ""),
    ("access-control-allow-origin", ""),
    ("age", ""),
    ("allow", ""),
    ("authorization", ""),
    ("cache-control", ""),
    ("content-disposition", ""),
    ("content-encoding", ""),
    ("content-language", ""),
    ("content-length", ""),
    ("content-location", ""),
    ("content-range", ""),
    ("content-type", ""),
    ("cookie", ""),
    ("date", ""),
    ("etag", ""),
    ("expect", ""),
    ("expires", ""),
    ("from", ""),
    ("host", ""),
    ("if-match", ""),
    ("if-modified-since", ""),
    ("if-none-match", ""),
    ("if-range", ""),
    ("if-unmodified-since", ""),
    ("last-modified", ""),
    ("link", ""),
    ("location", ""),
    ("max-forwards", ""),
    ("proxy-authenticate", ""),
    ("proxy-authorization", ""),
    ("range", ""),
    ("referer", ""),
    ("refresh", ""),
    ("retry-after", ""),
    ("server", ""),
    ("set-cookie", ""),
    ("strict-transport-security", ""),
    ("transfer-encoding", ""),
    ("user-agent", ""),
    ("vary", ""),
    ("via", ""),
    ("www-authenticate", ""),
];

pub static HPACK_HUFFMAN: [HuffmanCode; 257] = [
    HuffmanCode { code: 0x00001FF8, bits: 13 },
    HuffmanCode { code: 0x007FFFD8, bits: 23 },
    HuffmanCode { code: 0x0FFFFFE2, bits: 28 },
    HuffmanCode { code: 0x0FFFFFE3, bits: 28 },
    HuffmanCode { code: 0x0FFFFFE4, bits: 28 },
    HuffmanCode { code: 0x0FFFFFE5, bits: 28 },
    HuffmanCode { code: 0x0FFFFFE6, bits: 28 },
    HuffmanCode { code: 0x0FFFFFE7, bits: 28 },
    HuffmanCode { code: 0x0FFFFFE8, bits: 28 },
    HuffmanCode { code: 0x00FFFFEA, bits: 24 },
    HuffmanCode { code: 0x3FFFFFFC, bits: 30 },
    HuffmanCode { code: 0x0FFFFFE9, bits: 28 },
    HuffmanCode { code: 0x0FFFFFEA, bits: 28 },
    HuffmanCode { code: 0x3FFFFFFD, bits: 30 },
    HuffmanCode { code: 0x0FFFFFEB, bits: 28 },
    HuffmanCode { code: 0x0FFFFFEC, bits: 28 },
    HuffmanCode { code: 0x0FFFFFED, bits: 28 },
    HuffmanCode { code: 0x0FFFFFEE, bits: 28 },
    HuffmanCode { code: 0x0FFFFFEF, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF0, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF1, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF2, bits: 28 },
    HuffmanCode { code: 0x3FFFFFFE, bits: 30 },
    HuffmanCode { code: 0x0FFFFFF3, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF4, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF5, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF6, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF7, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF8, bits: 28 },
    HuffmanCode { code: 0x0FFFFFF9, bits: 28 },
    HuffmanCode { code: 0x0FFFFFFA, bits: 28 },
    HuffmanCode { code: 0x0FFFFFFB, bits: 28 },
    HuffmanCode { code: 0x00000014, bits: 6 },
    HuffmanCode { code: 0x000003F8, bits: 10 },
    HuffmanCode { code: 0x000003F9, bits: 10 },
    HuffmanCode { code: 0x00000FFA, bits: 12 },
    HuffmanCode { code: 0x00001FF9, bits: 13 },
    HuffmanCode { code: 0x00000015, bits: 6 },
    HuffmanCode { code: 0x000000F8, bits: 8 },
    HuffmanCode { code: 0x000007FA, bits: 11 },
    HuffmanCode { code: 0x000003FA, bits: 10 },
    HuffmanCode { code: 0x000003FB, bits: 10 },
    HuffmanCode { code: 0x000000F9, bits: 8 },
    HuffmanCode { code: 0x000007FB, bits: 11 },
    HuffmanCode { code: 0x000000FA, bits: 8 },
    HuffmanCode { code: 0x00000016, bits: 6 },
    HuffmanCode { code: 0x00000017, bits: 6 },
    HuffmanCode { code: 0x00000018, bits: 6 },
    HuffmanCode { code: 0x00000000, bits: 5 },
    HuffmanCode { code: 0x00000001, bits: 5 },
    HuffmanCode { code: 0x00000002, bits: 5 },
    HuffmanCode { code: 0x00000019, bits: 6 },
    HuffmanCode { code: 0x0000001A, bits: 6 },
    HuffmanCode { code: 0x0000001B, bits: 6 },
    HuffmanCode { code: 0x0000001C, bits: 6 },
    HuffmanCode { code: 0x0000001D, bits: 6 },
    HuffmanCode { code: 0x0000001E, bits: 6 },
    HuffmanCode { code: 0x0000001F, bits: 6 },
    HuffmanCode { code: 0x0000005C, bits: 7 },
    HuffmanCode { code: 0x000000FB, bits: 8 },
    HuffmanCode { code: 0x00007FFC, bits: 15 },
    HuffmanCode { code: 0x00000020, bits: 6 },
    HuffmanCode { code: 0x00000FFB, bits: 12 },
    HuffmanCode { code: 0x000003FC, bits: 10 },
    HuffmanCode { code: 0x00001FFA, bits: 13 },
    HuffmanCode { code: 0x00000021, bits: 6 },
    HuffmanCode { code: 0x0000005D, bits: 7 },
    HuffmanCode { code: 0x0000005E, bits: 7 },
    HuffmanCode { code: 0x0000005F, bits: 7 },
    HuffmanCode { code: 0x00000060, bits: 7 },
    HuffmanCode { code: 0x00000061, bits: 7 },
    HuffmanCode { code: 0x00000062, bits: 7 },
    HuffmanCode { code: 0x00000063, bits: 7 },
    HuffmanCode { code: 0x00000064, bits: 7 },
    HuffmanCode { code: 0x00000065, bits: 7 },
    HuffmanCode { code: 0x00000066, bits: 7 },
    HuffmanCode { code: 0x00000067, bits: 7 },
    HuffmanCode { code: 0x00000068, bits: 7 },
    HuffmanCode { code: 0x00000069, bits: 7 },
    HuffmanCode { code: 0x0000006A, bits: 7 },
    HuffmanCode { code: 0x0000006B, bits: 7 },
    HuffmanCode { code: 0x0000006C, bits: 7 },
    HuffmanCode { code: 0x0000006D, bits: 7 },
    HuffmanCode { code: 0x0000006E, bits: 7 },
    HuffmanCode { code: 0x0000006F, bits: 7 },
    HuffmanCode { code: 0x00000070, bits: 7 },
    HuffmanCode { code: 0x00000071, bits: 7 },
    HuffmanCode { code: 0x00000072, bits: 7 },
    HuffmanCode { code: 0x000000FC, bits: 8 },
    HuffmanCode { code: 0x00000073, bits: 7 },
    HuffmanCode { code: 0x000000FD, bits: 8 },
    HuffmanCode { code: 0x00001FFB, bits: 13 },
    HuffmanCode { code: 0x0007FFF0, bits: 19 },
    HuffmanCode { code: 0x00001FFC, bits: 13 },
    HuffmanCode { code: 0x00003FFC, bits: 14 },
    HuffmanCode { code: 0x00000022, bits: 6 },
    HuffmanCode { code: 0x00007FFD, bits: 15 },
    HuffmanCode { code: 0x00000003, bits: 5 },
    HuffmanCode { code: 0x00000023, bits: 6 },
    HuffmanCode { code: 0x00000004, bits: 5 },
    HuffmanCode { code: 0x00000024, bits: 6 },
    HuffmanCode { code: 0x00000005, bits: 5 },
    HuffmanCode { code: 0x00000025, bits: 6 },
    HuffmanCode { code: 0x00000026, bits: 6 },
    HuffmanCode { code: 0x00000027, bits: 6 },
    HuffmanCode { code: 0x00000006, bits: 5 },
    HuffmanCode { code: 0x00000074, bits: 7 },
    HuffmanCode { code: 0x00000075, bits: 7 },
    HuffmanCode { code: 0x00000028, bits: 6 },
    HuffmanCode { code: 0x00000029, bits: 6 },
    HuffmanCode { code: 0x0000002A, bits: 6 },
    HuffmanCode { code: 0x00000007, bits: 5 },
    HuffmanCode { code: 0x0000002B, bits: 6 },
    HuffmanCode { code: 0x00000076, bits: 7 },
    HuffmanCode { code: 0x0000002C, bits: 6 },
    HuffmanCode { code: 0x00000008, bits: 5 },
    HuffmanCode { code: 0x00000009, bits: 5 },
    HuffmanCode { code: 0x0000002D, bits: 6 },
    HuffmanCode { code: 0x00000077, bits: 7 },
    HuffmanCode { code: 0x00000078, bits: 7 },
    HuffmanCode { code: 0x00000079, bits: 7 },
    HuffmanCode { code: 0x0000007A, bits: 7 },
    HuffmanCode { code: 0x0000007B, bits: 7 },
    HuffmanCode { code: 0x00007FFE, bits: 15 },
    HuffmanCode { code: 0x000007FC, bits: 11 },
    HuffmanCode { code: 0x00003FFD, bits: 14 },
    HuffmanCode { code: 0x00001FFD, bits: 13 },
    HuffmanCode { code: 0x0FFFFFFC, bits: 28 },
    HuffmanCode { code: 0x000FFFE6, bits: 20 },
    HuffmanCode { code: 0x003FFFD2, bits: 22 },
    HuffmanCode { code: 0x000FFFE7, bits: 20 },
    HuffmanCode { code: 0x000FFFE8, bits: 20 },
    HuffmanCode { code: 0x003FFFD3, bits: 22 },
    HuffmanCode { code: 0x003FFFD4, bits: 22 },
    HuffmanCode { code: 0x003FFFD5, bits: 22 },
    HuffmanCode { code: 0x007FFFD9, bits: 23 },
    HuffmanCode { code: 0x003FFFD6, bits: 22 },
    HuffmanCode { code: 0x007FFFDA, bits: 23 },
    HuffmanCode { code: 0x007FFFDB, bits: 23 },
    HuffmanCode { code: 0x007FFFDC, bits: 23 },
    HuffmanCode { code: 0x007FFFDD, bits: 23 },
    HuffmanCode { code: 0x007FFFDE, bits: 23 },
    HuffmanCode { code: 0x00FFFFEB, bits: 24 },
    HuffmanCode { code: 0x007FFFDF, bits: 23 },
    HuffmanCode { code: 0x00FFFFEC, bits: 24 },
    HuffmanCode { code: 0x00FFFFED, bits: 24 },
    HuffmanCode { code: 0x003FFFD7, bits: 22 },
    HuffmanCode { code: 0x007FFFE0, bits: 23 },
    HuffmanCode { code: 0x00FFFFEE, bits: 24 },
    HuffmanCode { code: 0x007FFFE1, bits: 23 },
    HuffmanCode { code: 0x007FFFE2, bits: 23 },
    HuffmanCode { code: 0x007FFFE3, bits: 23 },
    HuffmanCode { code: 0x007FFFE4, bits: 23 },
    HuffmanCode { code: 0x001FFFDC, bits: 21 },
    HuffmanCode { code: 0x003FFFD8, bits: 22 },
    HuffmanCode { code: 0x007FFFE5, bits: 23 },
    HuffmanCode { code: 0x003FFFD9, bits: 22 },
    HuffmanCode { code: 0x007FFFE6, bits: 23 },
    HuffmanCode { code: 0x007FFFE7, bits: 23 },
    HuffmanCode { code: 0x00FFFFEF, bits: 24 },
    HuffmanCode { code: 0x003FFFDA, bits: 22 },
    HuffmanCode { code: 0x001FFFDD, bits: 21 },
    HuffmanCode { code: 0x000FFFE9, bits: 20 },
    HuffmanCode { code: 0x003FFFDB, bits: 22 },
    HuffmanCode { code: 0x003FFFDC, bits: 22 },
    HuffmanCode { code: 0x007FFFE8, bits: 23 },
    HuffmanCode { code: 0x007FFFE9, bits: 23 },
    HuffmanCode { code: 0x001FFFDE, bits: 21 },
    HuffmanCode { code: 0x007FFFEA, bits: 23 },
    HuffmanCode { code: 0x003FFFDD, bits: 22 },
    HuffmanCode { code: 0x003FFFDE, bits: 22 },
    HuffmanCode { code: 0x00FFFFF0, bits: 24 },
    HuffmanCode { code: 0x001FFFDF, bits: 21 },
    HuffmanCode { code: 0x003FFFDF, bits: 22 },
    HuffmanCode { code: 0x007FFFEB, bits: 23 },
    HuffmanCode { code: 0x007FFFEC, bits: 23 },
    HuffmanCode { code: 0x001FFFE0, bits: 21 },
    HuffmanCode { code: 0x001FFFE1, bits: 21 },
    HuffmanCode { code: 0x003FFFE0, bits: 22 },
    HuffmanCode { code: 0x001FFFE2, bits: 21 },
    HuffmanCode { code: 0x007FFFED, bits: 23 },
    HuffmanCode { code: 0x003FFFE1, bits: 22 },
    HuffmanCode { code: 0x007FFFEE, bits: 23 },
    HuffmanCode { code: 0x007FFFEF, bits: 23 },
    HuffmanCode { code: 0x000FFFEA, bits: 20 },
    HuffmanCode { code: 0x003FFFE2, bits: 22 },
    HuffmanCode { code: 0x003FFFE3, bits: 22 },
    HuffmanCode { code: 0x003FFFE4, bits: 22 },
    HuffmanCode { code: 0x007FFFF0, bits: 23 },
    HuffmanCode { code: 0x003FFFE5, bits: 22 },
    HuffmanCode { code: 0x003FFFE6, bits: 22 },
    HuffmanCode { code: 0x007FFFF1, bits: 23 },
    HuffmanCode { code: 0x03FFFFE0, bits: 26 },
    HuffmanCode { code: 0x03FFFFE1, bits: 26 },
    HuffmanCode { code: 0x000FFFEB, bits: 20 },
    HuffmanCode { code: 0x0007FFF1, bits: 19 },
    HuffmanCode { code: 0x003FFFE7, bits: 22 },
    HuffmanCode { code: 0x007FFFF2, bits: 23 },
    HuffmanCode { code: 0x003FFFE8, bits: 22 },
    HuffmanCode { code: 0x01FFFFEC, bits: 25 },
    HuffmanCode { code: 0x03FFFFE2, bits: 26 },
    HuffmanCode { code: 0x03FFFFE3, bits: 26 },
    HuffmanCode { code: 0x03FFFFE4, bits: 26 },
    HuffmanCode { code: 0x07FFFFDE, bits: 27 },
    HuffmanCode { code: 0x07FFFFDF, bits: 27 },
    HuffmanCode { code: 0x03FFFFE5, bits: 26 },
    HuffmanCode { code: 0x00FFFFF1, bits: 24 },
    HuffmanCode { code: 0x01FFFFED, bits: 25 },
    HuffmanCode { code: 0x0007FFF2, bits: 19 },
    HuffmanCode { code: 0x001FFFE3, bits: 21 },
    HuffmanCode { code: 0x03FFFFE6, bits: 26 },
    HuffmanCode { code: 0x07FFFFE0, bits: 27 },
    HuffmanCode { code: 0x07FFFFE1, bits: 27 },
    HuffmanCode { code: 0x03FFFFE7, bits: 26 },
    HuffmanCode { code: 0x07FFFFE2, bits: 27 },
    HuffmanCode { code: 0x00FFFFF2, bits: 24 },
    HuffmanCode { code: 0x001FFFE4, bits: 21 },
    HuffmanCode { code: 0x001FFFE5, bits: 21 },
    HuffmanCode { code: 0x03FFFFE8, bits: 26 },
    HuffmanCode { code: 0x03FFFFE9, bits: 26 },
    HuffmanCode { code: 0x0FFFFFFD, bits: 28 },
    HuffmanCode { code: 0x07FFFFE3, bits: 27 },
    HuffmanCode { code: 0x07FFFFE4, bits: 27 },
    HuffmanCode { code: 0x07FFFFE5, bits: 27 },
    HuffmanCode { code: 0x000FFFEC, bits: 20 },
    HuffmanCode { code: 0x00FFFFF3, bits: 24 },
    HuffmanCode { code: 0x000FFFED, bits: 20 },
    HuffmanCode { code: 0x001FFFE6, bits: 21 },
    HuffmanCode { code: 0x003FFFE9, bits: 22 },
    HuffmanCode { code: 0x001FFFE7, bits: 21 },
    HuffmanCode { code: 0x001FFFE8, bits: 21 },
    HuffmanCode { code: 0x007FFFF3, bits: 23 },
    HuffmanCode { code: 0x003FFFEA, bits: 22 },
    HuffmanCode { code: 0x003FFFEB, bits: 22 },
    HuffmanCode { code: 0x01FFFFEE, bits: 25 },
    HuffmanCode { code: 0x01FFFFEF, bits: 25 },
    HuffmanCode { code: 0x00FFFFF4, bits: 24 },
    HuffmanCode { code: 0x00FFFFF5, bits: 24 },
    HuffmanCode { code: 0x03FFFFEA, bits: 26 },
    HuffmanCode { code: 0x007FFFF4, bits: 23 },
    HuffmanCode { code: 0x03FFFFEB, bits: 26 },
    HuffmanCode { code: 0x07FFFFE6, bits: 27 },
    HuffmanCode { code: 0x03FFFFEC, bits: 26 },
    HuffmanCode { code: 0x03FFFFED, bits: 26 },
    HuffmanCode { code: 0x07FFFFE7, bits: 27 },
    HuffmanCode { code: 0x07FFFFE8, bits: 27 },
    HuffmanCode { code: 0x07FFFFE9, bits: 27 },
    HuffmanCode { code: 0x07FFFFEA, bits: 27 },
    HuffmanCode { code: 0x07FFFFEB, bits: 27 },
    HuffmanCode { code: 0x0FFFFFFE, bits: 28 },
    HuffmanCode { code: 0x07FFFFEC, bits: 27 },
    HuffmanCode { code: 0x07FFFFED, bits: 27 },
    HuffmanCode { code: 0x07FFFFEE, bits: 27 },
    HuffmanCode { code: 0x07FFFFEF, bits: 27 },
    HuffmanCode { code: 0x07FFFFF0, bits: 27 },
    HuffmanCode { code: 0x03FFFFEE, bits: 26 },
    HuffmanCode { code: 0x3FFFFFFF, bits: 30 },
];
// @generated hpack end

const STATIC_COUNT: usize = 61;
const HUFFMAN_COUNT: usize = 257;
const TRIE_NODES: usize = 513;
const DYN_BYTES: usize = 4096;
const MAX_HEADERS: usize = 32;
const HEADER_STORE: usize = 2048;

fn be16(p: &[u8]) -> u16 {
    ((p[0] as u16) << 8) | p[1] as u16
}

fn be24(p: &[u8]) -> u32 {
    ((p[0] as u32) << 16) | ((p[1] as u32) << 8) | p[2] as u32
}

fn be32(p: &[u8]) -> u32 {
    ((p[0] as u32) << 24) | ((p[1] as u32) << 16) | ((p[2] as u32) << 8) | p[3] as u32
}

fn put32(p: &mut [u8], v: u32) {
    p[0] = (v >> 24) as u8;
    p[1] = (v >> 16) as u8;
    p[2] = (v >> 8) as u8;
    p[3] = v as u8;
}

/// HTTP/2 client state machine.
pub struct Client<'a> {
    socket: i32,
    state: State,
    error: i32,

    tx: [u8; TX_BUFFER],
    tx_len: usize,
    tx_sent: usize,

    rx: [u8; RX_BUFFER],
    rx_len: usize,
    frame_header: [u8; 9],
    frame_have: usize,
    frame_need: usize,
    frame_type: u8,
    frame_flags: u8,
    frame_stream: u32,

    peer_max_frame: u32,
    conn_window: i32,
    stream_window: i32,
    stream_id: u32,

    req_body: &'a [u8],
    req_body_sent: usize,
    end_stream_sent: bool,

    hpack_tx: [u8; HPACK_TX],
    hpack_tx_len: usize,
    hpack_rx: [u8; HPACK_RX],
    hpack_rx_len: usize,
    hpack_pending: bool,

    dyn_arena: [u8; DYN_BYTES],
    dyn_used: usize,
    dyn_max: usize,
    dyn_entries: [DynEntry; DYN_ENTRIES],
    dyn_count: usize,

    trie: [TrieNode; TRIE_NODES],
    trie_nodes: usize,

    headers: [DynEntry; MAX_HEADERS],
    header_store: [u8; HEADER_STORE],
    header_store_len: usize,
    header_count: usize,

    body_len: u32,
    body_cap: u32,

    pub response: Response,
}

impl<'a> Client<'a> {
    pub fn new() -> Self {
        Self {
            socket: -1,
            state: State::Idle,
            error: OK,
            tx: [0; TX_BUFFER],
            tx_len: 0,
            tx_sent: 0,
            rx: [0; RX_BUFFER],
            rx_len: 0,
            frame_header: [0; 9],
            frame_have: 0,
            frame_need: 0,
            frame_type: 0,
            frame_flags: 0,
            frame_stream: 0,
            peer_max_frame: DEFAULT_FRAME,
            conn_window: DEFAULT_WINDOW,
            stream_window: DEFAULT_WINDOW,
            stream_id: 1,
            req_body: &[],
            req_body_sent: 0,
            end_stream_sent: false,
            hpack_tx: [0; HPACK_TX],
            hpack_tx_len: 0,
            hpack_rx: [0; HPACK_RX],
            hpack_rx_len: 0,
            hpack_pending: false,
            dyn_arena: [0; DYN_BYTES],
            dyn_used: 0,
            dyn_max: 4096,
            dyn_entries: [DynEntry::default(); DYN_ENTRIES],
            dyn_count: 0,
            trie: [TrieNode::default(); TRIE_NODES],
            trie_nodes: 0,
            headers: [DynEntry::default(); MAX_HEADERS],
            header_store: [0; HEADER_STORE],
            header_store_len: 0,
            header_count: 0,
            body_len: 0,
            body_cap: 0,
            response: Response::default(),
        }
    }

    pub fn state(&self) -> State {
        self.state
    }

    pub fn error(&self) -> i32 {
        self.error
    }

    pub fn header(&self, index: usize) -> Option<(&str, &str)> {
        let h = *self.headers.get(index)?;
        if index >= self.header_count {
            return None;
        }
        let name = core::str::from_utf8(
            &self.header_store[h.name_off as usize..(h.name_off + h.name_len) as usize],
        ).ok()?;
        let value = core::str::from_utf8(
            &self.header_store[h.value_off as usize..(h.value_off + h.value_len) as usize],
        ).ok()?;
        Some((name, value))
    }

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

    // ------------------------------------------------------------ huffman

    fn trie_build(&mut self) -> i32 {
        self.trie_nodes = 1;
        self.trie[0] = TrieNode { child: [-1, -1], symbol: -1 };
        for i in 0..HUFFMAN_COUNT {
            let code = HPACK_HUFFMAN[i].code;
            let bits = HPACK_HUFFMAN[i].bits;
            let mut node = 0usize;
            for bit in 0..bits {
                let b = ((code >> (bits - 1 - bit)) & 1) as usize;
                let mut next = self.trie[node].child[b];
                if next < 0 {
                    if self.trie_nodes >= TRIE_NODES {
                        return ERR_HPACK;
                    }
                    next = self.trie_nodes as i16;
                    self.trie_nodes += 1;
                    self.trie[next as usize] = TrieNode { child: [-1, -1], symbol: -1 };
                    self.trie[node].child[b] = next;
                }
                node = next as usize;
            }
            self.trie[node].symbol = i as i16;
        }
        OK
    }

    fn huffman_decode(&self, data: &[u8], out: &mut [u8]) -> i32 {
        let mut node = 0usize;
        let mut produced = 0usize;
        let mut pending_bits = 0usize;
        let mut pending_ones = true;
        for &byte in data {
            for bit in 0..8 {
                let b = ((byte >> (7 - bit)) & 1) as usize;
                let next = self.trie[node].child[b];
                if next < 0 {
                    return ERR_HPACK;
                }
                node = next as usize;
                pending_bits += 1;
                if b == 0 {
                    pending_ones = false;
                }
                let symbol = self.trie[node].symbol;
                if symbol >= 0 {
                    if symbol != 256 {
                        if produced >= out.len() {
                            return ERR_OVERFLOW;
                        }
                        out[produced] = symbol as u8;
                        produced += 1;
                    }
                    node = 0;
                    pending_bits = 0;
                    pending_ones = true;
                }
            }
        }
        if pending_bits > 7 || !pending_ones {
            return ERR_HPACK;
        }
        produced as i32
    }

    // -------------------------------------------------------------- hpack

    fn dyn_insert(&mut self, name: &[u8], value: &[u8]) -> i32 {
        let entry_size = name.len() + value.len() + 32;
        if entry_size > self.dyn_max {
            self.dyn_used = 0;
            self.dyn_count = 0;
            return OK;
        }
        while self.dyn_used + entry_size > self.dyn_max && self.dyn_count > 0 {
            let last = self.dyn_count - 1;
            let e = self.dyn_entries[last];
            self.dyn_used -= e.name_len as usize + e.value_len as usize + 32;
            self.dyn_count -= 1;
        }
        if self.dyn_count >= DYN_ENTRIES {
            let last = self.dyn_count - 1;
            let e = self.dyn_entries[last];
            self.dyn_used -= e.name_len as usize + e.value_len as usize + 32;
            self.dyn_count -= 1;
        }
        for i in (1..=self.dyn_count).rev() {
            let prev = self.dyn_entries[i - 1];
            self.dyn_entries[i] = DynEntry {
                name_off: prev.name_off + entry_size as u16,
                name_len: prev.name_len,
                value_off: prev.value_off + entry_size as u16,
                value_len: prev.value_len,
            };
        }
        let mut i = self.dyn_used;
        while i > 0 {
            self.dyn_arena[i - 1 + entry_size] = self.dyn_arena[i - 1];
            i -= 1;
        }
        self.dyn_arena[..name.len()].copy_from_slice(name);
        self.dyn_arena[name.len()..name.len() + value.len()].copy_from_slice(value);
        self.dyn_entries[0] = DynEntry {
            name_off: 0,
            name_len: name.len() as u16,
            value_off: name.len() as u16,
            value_len: value.len() as u16,
        };
        self.dyn_count += 1;
        self.dyn_used += entry_size;
        OK
    }

    /// Copies the name/value of an HPACK index into the caller buffers.
    fn index_lookup(&self, index: u32, name: &mut [u8], name_len: &mut usize,
                    value: &mut [u8], value_len: &mut usize) -> bool {
        if index == 0 {
            return false;
        }
        if index <= STATIC_COUNT as u32 {
            let (n, v) = HPACK_STATIC[(index - 1) as usize];
            let nb = n.as_bytes();
            let vb = v.as_bytes();
            if nb.len() > name.len() || vb.len() > value.len() {
                return false;
            }
            name[..nb.len()].copy_from_slice(nb);
            value[..vb.len()].copy_from_slice(vb);
            *name_len = nb.len();
            *value_len = vb.len();
            return true;
        }
        let di = (index - STATIC_COUNT as u32 - 1) as usize;
        if di >= self.dyn_count {
            return false;
        }
        let e = self.dyn_entries[di];
        let nl = e.name_len as usize;
        let vl = e.value_len as usize;
        if nl > name.len() || vl > value.len() {
            return false;
        }
        name[..nl].copy_from_slice(&self.dyn_arena[e.name_off as usize..(e.name_off as usize + nl)]);
        value[..vl].copy_from_slice(&self.dyn_arena[e.value_off as usize..(e.value_off as usize + vl)]);
        *name_len = nl;
        *value_len = vl;
        true
    }

    fn store_header(&mut self, name: &[u8], value: &[u8]) -> i32 {
        let need = name.len() + 1 + value.len() + 1;
        if self.header_count >= MAX_HEADERS {
            return OK;
        }
        if self.header_store_len + need > HEADER_STORE {
            return ERR_OVERFLOW;
        }
        let base = self.header_store_len;
        self.header_store[base..base + name.len()].copy_from_slice(name);
        self.header_store[base + name.len()] = 0;
        self.header_store[base + name.len() + 1..base + name.len() + 1 + value.len()]
            .copy_from_slice(value);
        self.header_store[base + name.len() + 1 + value.len()] = 0;
        self.headers[self.header_count] = DynEntry {
            name_off: base as u16,
            name_len: name.len() as u16,
            value_off: (base + name.len() + 1) as u16,
            value_len: value.len() as u16,
        };
        self.header_count += 1;
        self.header_store_len += need;
        if name == b":status" {
            let mut status = 0u16;
            for &c in value {
                if !c.is_ascii_digit() {
                    break;
                }
                status = status.wrapping_mul(10).wrapping_add((c - b'0') as u16);
            }
            self.response.status = status;
        }
        OK
    }

    fn hpack_decode(&mut self) -> i32 {
        let length = self.hpack_rx_len;
        let mut pos = 0usize;
        let mut name = [0u8; FIELD_MAX];
        let mut value = [0u8; FIELD_MAX];
        let mut name_len = 0usize;
        let mut value_len = 0usize;
        while pos < length {
            let first = self.hpack_rx[pos];
            if first & 0x80 != 0 {
                let mut index = 0u32;
                let used = hpack_int(&self.hpack_rx[..length], pos, 0x7F, &mut index);
                if used < 0 {
                    return used;
                }
                pos += used as usize;
                if !self.index_lookup(index, &mut name, &mut name_len, &mut value, &mut value_len) {
                    return ERR_HPACK;
                }
                let rc = self.store_header(&name[..name_len], &value[..value_len]);
                if rc != OK {
                    return rc;
                }
            } else if first & 0xC0 == 0x40 {
                let mut index = 0u32;
                let used = hpack_int(&self.hpack_rx[..length], pos, 0x3F, &mut index);
                if used < 0 {
                    return used;
                }
                pos += used as usize;
                let rc = self.read_field(pos, length, index, &mut name, &mut name_len,
                                         &mut value, &mut value_len);
                if rc < 0 {
                    return rc;
                }
                pos = rc as usize;
                if self.store_header(&name[..name_len], &value[..value_len]) != OK {
                    return ERR_OVERFLOW;
                }
                if self.dyn_insert(&name[..name_len], &value[..value_len]) != OK {
                    return ERR_HPACK;
                }
            } else if first & 0xE0 == 0x20 {
                let mut size = 0u32;
                let used = hpack_int(&self.hpack_rx[..length], pos, 0x1F, &mut size);
                if used < 0 {
                    return used;
                }
                self.dyn_max = if size as usize > DYN_BYTES { DYN_BYTES } else { size as usize };
                while self.dyn_count > 0 && self.dyn_used > self.dyn_max {
                    let last = self.dyn_count - 1;
                    let e = self.dyn_entries[last];
                    self.dyn_used -= e.name_len as usize + e.value_len as usize + 32;
                    self.dyn_count -= 1;
                }
                pos += used as usize;
            } else {
                let mut index = 0u32;
                let used = hpack_int(&self.hpack_rx[..length], pos, 0x0F, &mut index);
                if used < 0 {
                    return used;
                }
                pos += used as usize;
                let rc = self.read_field(pos, length, index, &mut name, &mut name_len,
                                         &mut value, &mut value_len);
                if rc < 0 {
                    return rc;
                }
                pos = rc as usize;
                if self.store_header(&name[..name_len], &value[..value_len]) != OK {
                    return ERR_OVERFLOW;
                }
            }
        }
        OK
    }

    /// Decodes a name (indexed or literal) and a value at `pos`.
    fn read_field(&mut self, mut pos: usize, length: usize, index: u32,
                  name: &mut [u8], name_len: &mut usize,
                  value: &mut [u8], value_len: &mut usize) -> i32 {
        if index > 0 {
            if !self.index_lookup(index, name, name_len, value, value_len) {
                return ERR_HPACK;
            }
        } else {
            let used = hpack_string(&self.trie, &self.hpack_rx[..length], pos, name, name_len);
            if used < 0 {
                return used;
            }
            pos += used as usize;
        }
        let used = hpack_string(&self.trie, &self.hpack_rx[..length], pos, value, value_len);
        if used < 0 {
            return used;
        }
        pos += used as usize;
        pos as i32
    }

    // ------------------------------------------------------------ encoding

    fn emit(&mut self, data: &[u8]) -> i32 {
        if self.hpack_tx_len + data.len() > HPACK_TX {
            return ERR_OVERFLOW;
        }
        self.hpack_tx[self.hpack_tx_len..self.hpack_tx_len + data.len()].copy_from_slice(data);
        self.hpack_tx_len += data.len();
        OK
    }

    fn emit_int(&mut self, prefix_bits: u32, pattern: u8, mut value: u32) -> i32 {
        let mask = (1u32 << prefix_bits) - 1;
        let mut buffer = [0u8; 8];
        let mut length = 0;
        if value < mask {
            buffer[length] = pattern | value as u8;
            length += 1;
        } else {
            buffer[length] = pattern | mask as u8;
            length += 1;
            value -= mask;
            while value >= 128 {
                buffer[length] = ((value & 0x7F) | 0x80) as u8;
                length += 1;
                value >>= 7;
            }
            buffer[length] = value as u8;
            length += 1;
        }
        self.emit(&buffer[..length])
    }

    fn emit_field(&mut self, name: &str, value: &str) -> i32 {
        let mut index = 0u32;
        for (i, (n, _)) in HPACK_STATIC.iter().enumerate() {
            if *n == name {
                index = i as u32 + 1;
                break;
            }
        }
        let mut rc = self.emit_int(4, 0x00, index);
        if rc != OK {
            return rc;
        }
        if index == 0 {
            rc = self.emit_int(7, 0x00, name.len() as u32);
            if rc == OK {
                rc = self.emit(name.as_bytes());
            }
            if rc != OK {
                return rc;
            }
        }
        rc = self.emit_int(7, 0x00, value.len() as u32);
        if rc == OK {
            rc = self.emit(value.as_bytes());
        }
        rc
    }

    // ------------------------------------------------------------ framing

    fn frame(&mut self, ftype: u8, flags: u8, stream: u32, payload: &[u8]) -> i32 {
        let length = payload.len();
        if self.tx_len + 9 + length > TX_BUFFER {
            return ERR_OVERFLOW;
        }
        self.tx[self.tx_len] = (length >> 16) as u8;
        self.tx[self.tx_len + 1] = (length >> 8) as u8;
        self.tx[self.tx_len + 2] = length as u8;
        self.tx[self.tx_len + 3] = ftype;
        self.tx[self.tx_len + 4] = flags;
        put32(&mut self.tx[self.tx_len + 5..self.tx_len + 9], stream & 0x7FFF_FFFF);
        self.tx_len += 9;
        self.tx[self.tx_len..self.tx_len + length].copy_from_slice(payload);
        self.tx_len += length;
        OK
    }

    fn queue_settings(&mut self) -> i32 {
        let mut payload = [0u8; 18];
        payload[1] = SETTINGS_ENABLE_PUSH as u8;
        put32(&mut payload[2..6], 0);
        payload[7] = SETTINGS_INITIAL_WINDOW_SIZE as u8;
        put32(&mut payload[8..12], RECV_WINDOW);
        payload[13] = SETTINGS_MAX_FRAME_SIZE as u8;
        put32(&mut payload[14..18], DEFAULT_FRAME);
        self.frame(SETTINGS, 0, 0, &payload)
    }

    fn queue_headers(&mut self, end_stream: bool) -> i32 {
        let max_frame = if self.peer_max_frame < 1024 { 1024 } else { self.peer_max_frame as usize };
        let mut flags = if end_stream { FLAG_END_STREAM } else { 0 };
        let mut off = 0usize;
        if self.hpack_tx_len == 0 {
            return OK;
        }
        while off < self.hpack_tx_len {
            let mut take = self.hpack_tx_len - off;
            if take > max_frame {
                take = max_frame;
            }
            if off + take >= self.hpack_tx_len {
                flags |= FLAG_END_HEADERS;
            }
            let ftype = if off == 0 { HEADERS } else { CONTINUATION };
            if self.tx_len + 9 + take > TX_BUFFER {
                return ERR_OVERFLOW;
            }
            // Write the frame header, then copy from the HPACK buffer: two
            // disjoint fields, so no aliasing borrow.
            self.tx[self.tx_len] = (take >> 16) as u8;
            self.tx[self.tx_len + 1] = (take >> 8) as u8;
            self.tx[self.tx_len + 2] = take as u8;
            self.tx[self.tx_len + 3] = ftype;
            self.tx[self.tx_len + 4] = flags;
            let stream = self.stream_id;
            put32(&mut self.tx[self.tx_len + 5..self.tx_len + 9], stream & 0x7FFF_FFFF);
            for i in 0..take {
                self.tx[self.tx_len + 9 + i] = self.hpack_tx[off + i];
            }
            self.tx_len += 9 + take;
            flags &= !FLAG_END_STREAM;
            off += take;
        }
        OK
    }

    fn queue_data(&mut self) -> i32 {
        let body = self.req_body; // copy the borrow out of self
        while self.req_body_sent < body.len() {
            let left = body.len() - self.req_body_sent;
            let window = if self.conn_window < self.stream_window { self.conn_window } else { self.stream_window };
            if window <= 0 {
                return OK;
            }
            let mut take = left;
            if take > window as usize {
                take = window as usize;
            }
            if take > self.peer_max_frame as usize {
                take = self.peer_max_frame as usize;
            }
            let end = self.req_body_sent + take >= body.len();
            let payload = &body[self.req_body_sent..self.req_body_sent + take];
            if self.frame(DATA, if end { FLAG_END_STREAM } else { 0 }, self.stream_id, payload) != OK {
                return ERR_OVERFLOW;
            }
            self.conn_window -= take as i32;
            self.stream_window -= take as i32;
            self.req_body_sent += take;
            if end {
                self.end_stream_sent = true;
            }
        }
        OK
    }

    // ------------------------------------------------------------- client

    /// Starts a request. The response body is appended to `body_out`.
    pub fn begin(&mut self, transport: &mut dyn Transport, request: &Request<'a>,
                 body_out: &mut [u8]) -> i32 {
        self.reset();
        self.req_body = request.body;
        self.body_cap = body_out.len() as u32;
        if self.trie_build() != OK {
            return ERR_HPACK;
        }
        let mut authority = [0u8; 256];
        let mut authority_len = 0usize;
        for &c in request.host.as_bytes() {
            if authority_len + 1 >= authority.len() {
                break;
            }
            authority[authority_len] = c;
            authority_len += 1;
        }
        if request.port != 0 && request.port != 80 && authority_len + 8 < authority.len() {
            authority[authority_len] = b':';
            authority_len += 1;
            let mut digits = [0u8; 5];
            let mut count = 0;
            let mut value = request.port as u32;
            while value > 0 {
                digits[count] = b'0' + (value % 10) as u8;
                value /= 10;
                count += 1;
            }
            while count > 0 {
                authority[authority_len] = digits[count - 1];
                authority_len += 1;
                count -= 1;
            }
        }
        let authority = core::str::from_utf8(&authority[..authority_len]).unwrap_or("");

        self.hpack_tx_len = 0;
        let path = if request.path.is_empty() { "/" } else { request.path };
        let mut rc = self.emit_field(":method", request.method);
        if rc == OK {
            rc = self.emit_field(":scheme", "http");
        }
        if rc == OK {
            rc = self.emit_field(":authority", authority);
        }
        if rc == OK {
            rc = self.emit_field(":path", path);
        }
        for &(name, value) in request.headers {
            if rc != OK {
                break;
            }
            let lower = name.eq_ignore_ascii_case("host")
                || name.eq_ignore_ascii_case("connection")
                || name.eq_ignore_ascii_case("keep-alive")
                || name.eq_ignore_ascii_case("transfer-encoding")
                || name.eq_ignore_ascii_case("upgrade");
            if lower {
                continue;
            }
            rc = self.emit_field(name, value);
        }
        if rc == OK && !self.req_body.is_empty() {
            let mut digits = [0u8; 10];
            let mut count = 0;
            let mut value = self.req_body.len() as u32;
            while value > 0 {
                digits[count] = b'0' + (value % 10) as u8;
                value /= 10;
                count += 1;
            }
            for i in 0..count / 2 {
                digits.swap(i, count - 1 - i);
            }
            let len = core::str::from_utf8(&digits[..count]).unwrap_or("0");
            rc = self.emit_field("content-length", len);
        }
        if rc != OK {
            return rc;
        }

        let socket = transport.open(request.host, if request.port != 0 { request.port } else { 80 });
        if socket < 0 {
            return ERR_IO;
        }
        self.socket = socket;
        self.state = State::Connecting;

        let preface = b"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
        if self.tx_len + preface.len() > TX_BUFFER {
            return ERR_OVERFLOW;
        }
        self.tx[self.tx_len..self.tx_len + preface.len()].copy_from_slice(preface);
        self.tx_len += preface.len();
        if self.frame(SETTINGS, 0, 0, &[]) != OK {
            return ERR_OVERFLOW;
        }
        if self.queue_settings() != OK {
            return ERR_OVERFLOW;
        }
        if RECV_WINDOW > DEFAULT_WINDOW as u32 {
            let mut update = [0u8; 4];
            put32(&mut update, RECV_WINDOW - DEFAULT_WINDOW as u32);
            if self.frame(WINDOW_UPDATE, 0, 0, &update) != OK {
                return ERR_OVERFLOW;
            }
        }
        if self.queue_headers(self.req_body.is_empty()) != OK {
            return ERR_OVERFLOW;
        }
        if self.req_body.is_empty() {
            self.end_stream_sent = true;
        }
        OK
    }

    fn reset(&mut self) {
        self.socket = -1;
        self.state = State::Idle;
        self.error = OK;
        self.tx_len = 0;
        self.tx_sent = 0;
        self.rx_len = 0;
        self.frame_have = 0;
        self.frame_need = 0;
        self.peer_max_frame = DEFAULT_FRAME;
        self.conn_window = DEFAULT_WINDOW;
        self.stream_window = DEFAULT_WINDOW;
        self.stream_id = 1;
        self.req_body = &[];
        self.req_body_sent = 0;
        self.end_stream_sent = false;
        self.hpack_rx_len = 0;
        self.hpack_pending = false;
        self.dyn_used = 0;
        self.dyn_max = 4096;
        self.dyn_count = 0;
        self.trie_nodes = 0;
        self.header_store_len = 0;
        self.header_count = 0;
        self.body_len = 0;
        self.body_cap = 0;
        self.response = Response::default();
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
        self.response.body_len = self.body_len;
        self.response.header_count = self.header_count as u32;
        self.state = State::Done;
        if self.socket >= 0 {
            transport.close(self.socket);
        }
        self.socket = -1;
    }

    fn dispatch(&mut self, length: usize, body_out: &mut [u8]) -> i32 {
        let ftype = self.frame_type;
        let flags = self.frame_flags;
        let stream = self.frame_stream;
        if ftype == SETTINGS {
            if flags & FLAG_ACK == 0 {
                let mut p = 0usize;
                while p + 6 <= length {
                    let id = be16(&self.rx[p..p + 2]);
                    let value = be32(&self.rx[p + 2..p + 6]);
                    if id == SETTINGS_MAX_FRAME_SIZE && (16384..=16777215).contains(&value) {
                        self.peer_max_frame = value;
                    } else if id == SETTINGS_INITIAL_WINDOW_SIZE {
                        let delta = value as i32 - DEFAULT_WINDOW;
                        let mut window = self.stream_window + delta;
                        if window > MAX_WINDOW {
                            window = MAX_WINDOW;
                        }
                        self.stream_window = window;
                    }
                    p += 6;
                }
                if self.frame(SETTINGS, FLAG_ACK, 0, &[]) != OK {
                    return ERR_OVERFLOW;
                }
            }
            return OK;
        }
        if ftype == PING {
            if flags & FLAG_ACK == 0 && length >= 8 {
                let mut payload = [0u8; 8];
                payload.copy_from_slice(&self.rx[..8]);
                if self.frame(PING, FLAG_ACK, 0, &payload) != OK {
                    return ERR_OVERFLOW;
                }
            }
            return OK;
        }
        if ftype == WINDOW_UPDATE {
            if length < 4 {
                return ERR_PROTOCOL;
            }
            let delta = (be32(&self.rx[..4]) & 0x7FFF_FFFF) as i32;
            if stream == 0 {
                self.conn_window = self.conn_window.saturating_add(delta).min(MAX_WINDOW);
            } else if stream == self.stream_id {
                self.stream_window = self.stream_window.saturating_add(delta).min(MAX_WINDOW);
            }
            return OK;
        }
        if ftype == HEADERS || ftype == CONTINUATION {
            if stream != self.stream_id {
                return OK;
            }
            let mut off = 0usize;
            let mut len = length;
            if ftype == HEADERS {
                if flags & FLAG_END_STREAM != 0 {
                    self.response.complete = true;
                }
                if flags & FLAG_PADDED != 0 {
                    if len == 0 {
                        return ERR_PROTOCOL;
                    }
                    let pad = self.rx[0] as usize;
                    off = 1;
                    if pad + off > len {
                        return ERR_PROTOCOL;
                    }
                    len -= pad;
                }
                if flags & FLAG_PRIORITY != 0 {
                    off += 5;
                }
                self.hpack_rx_len = 0;
                self.hpack_pending = true;
            }
            if self.hpack_rx_len + (len - off) > HPACK_RX {
                return ERR_OVERFLOW;
            }
            for i in off..len {
                self.hpack_rx[self.hpack_rx_len] = self.rx[i];
                self.hpack_rx_len += 1;
            }
            if flags & FLAG_END_HEADERS != 0 {
                let rc = self.hpack_decode();
                self.hpack_pending = false;
                self.hpack_rx_len = 0;
                if rc != OK {
                    return rc;
                }
            }
            return OK;
        }
        if ftype == DATA {
            if stream != self.stream_id {
                return OK;
            }
            let mut off = 0usize;
            let mut len = length;
            if flags & FLAG_PADDED != 0 {
                if len == 0 {
                    return ERR_PROTOCOL;
                }
                let pad = self.rx[0] as usize;
                off = 1;
                if pad + off > len {
                    return ERR_PROTOCOL;
                }
                len -= pad;
            }
            if len > 0 {
                if !body_out.is_empty() {
                    if self.body_len as usize + len > self.body_cap as usize {
                        return ERR_OVERFLOW;
                    }
                    let start = self.body_len as usize;
                    for i in 0..len {
                        body_out[start + i] = self.rx[off + i];
                    }
                }
                self.body_len += len as u32;
            }
            if length > 0 {
                let mut update = [0u8; 4];
                put32(&mut update, length as u32);
                if self.frame(WINDOW_UPDATE, 0, 0, &update) != OK {
                    return ERR_OVERFLOW;
                }
                if self.frame(WINDOW_UPDATE, 0, self.stream_id, &update) != OK {
                    return ERR_OVERFLOW;
                }
            }
            if flags & FLAG_END_STREAM != 0 {
                self.response.complete = true;
            }
            return OK;
        }
        if ftype == RST_STREAM {
            if stream == self.stream_id {
                self.response.error_code = if length >= 4 { be32(&self.rx[..4]) } else { 2 };
                self.state = State::Failed;
                self.error = ERR_STREAM;
            }
            return OK;
        }
        if ftype == GOAWAY {
            if length >= 8 {
                self.response.error_code = be32(&self.rx[4..8]);
            }
            if self.state != State::Failed {
                self.error = ERR_STREAM;
                self.state = State::Failed;
            }
            return OK;
        }
        if ftype == PUSH_PROMISE {
            return ERR_PROTOCOL;
        }
        OK
    }

    fn parse(&mut self, transport: &mut dyn Transport, body_out: &mut [u8]) -> i32 {
        loop {
            if self.frame_have < 9 {
                let take = (9 - self.frame_have).min(self.rx_len);
                for i in 0..take {
                    self.frame_header[self.frame_have + i] = self.rx[i];
                }
                self.rx.copy_within(take..self.rx_len, 0);
                self.rx_len -= take;
                self.frame_have += take;
                if self.frame_have < 9 {
                    return OK;
                }
                self.frame_need = be24(&self.frame_header[..3]) as usize;
                self.frame_type = self.frame_header[3];
                self.frame_flags = self.frame_header[4];
                self.frame_stream = be32(&self.frame_header[5..9]) & 0x7FFF_FFFF;
                if self.frame_need > RX_BUFFER {
                    return ERR_OVERFLOW;
                }
            }
            if self.rx_len < self.frame_need {
                return OK;
            }
            let rc = self.dispatch(self.frame_need, body_out);
            if rc != OK {
                return rc;
            }
            self.rx.copy_within(self.frame_need..self.rx_len, 0);
            self.rx_len -= self.frame_need;
            self.frame_have = 0;
            self.frame_need = 0;
            if self.response.complete && !self.hpack_pending {
                self.finish(transport);
                return OK;
            }
            if self.state == State::Failed {
                return self.error;
            }
        }
    }

    /// Drives the connection: 0 while working, 1 when complete, negative on
    /// error. The request body lives in the client; the response body is
    /// appended to `body_out`.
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
            self.state = State::Working;
        }
        if !self.end_stream_sent {
            let rc = self.queue_data();
            if rc != OK {
                return self.fail(transport, ERR_OVERFLOW);
            }
        }
        while self.tx_sent < self.tx_len {
            let sent = transport.send(self.socket, &self.tx[self.tx_sent..self.tx_len]);
            if sent <= 0 {
                break;
            }
            self.tx_sent += sent as usize;
        }
        if self.tx_sent == self.tx_len {
            self.tx_sent = 0;
            self.tx_len = 0;
        } else {
            return 0;
        }
        let rc = self.parse(transport, body_out);
        if rc != OK {
            if self.state == State::Failed {
                return self.error;
            }
            return self.fail(transport, ERR_PROTOCOL);
        }
        if self.state == State::Done {
            return 1;
        }
        while self.state == State::Working {
            if self.rx_len >= RX_BUFFER {
                return self.fail(transport, ERR_OVERFLOW);
            }
            let got = transport.recv(self.socket, &mut self.rx[self.rx_len..]);
            if got == 0 {
                return 0;
            }
            if got < 0 {
                return self.fail(transport, ERR_IO);
            }
            self.rx_len += got as usize;
            let rc = self.parse(transport, body_out);
            if rc != OK {
                if self.state == State::Failed {
                    return self.error;
                }
                return self.fail(transport, ERR_PROTOCOL);
            }
            if self.state == State::Done {
                return 1;
            }
        }
        0
    }

    pub fn close(&mut self, transport: &mut dyn Transport) {
        if self.socket >= 0 {
            transport.close(self.socket);
        }
        self.socket = -1;
        self.state = State::Idle;
    }
}

/// Decodes an HPACK integer with a `mask` prefix at `pos`.
fn hpack_int(data: &[u8], pos: usize, mask: u32, out: &mut u32) -> i32 {
    if pos >= data.len() {
        return ERR_HPACK;
    }
    let mut value = (data[pos] & mask as u8) as u32;
    let mut index = pos + 1;
    if value < mask {
        *out = value;
        return 1;
    }
    let mut shift = 0;
    while index < data.len() {
        let byte = data[index];
        index += 1;
        if shift > 21 {
            return ERR_HPACK;
        }
        value = value.wrapping_add(((byte & 0x7F) as u32) << shift);
        shift += 7;
        if byte & 0x80 == 0 {
            *out = value;
            return (index - pos) as i32;
        }
    }
    ERR_HPACK
}

/// Decodes an HPACK string at `pos` into `out`.
fn hpack_string(trie: &[TrieNode], data: &[u8], pos: usize, out: &mut [u8], out_len: &mut usize) -> i32 {
    if pos >= data.len() {
        return ERR_HPACK;
    }
    let huffman = data[pos] & 0x80 != 0;
    let mut str_len = 0u32;
    let used = hpack_int(data, pos, 0x7F, &mut str_len);
    if used < 0 {
        return used;
    }
    let start = pos + used as usize;
    if start + str_len as usize > data.len() {
        return ERR_HPACK;
    }
    let raw = &data[start..start + str_len as usize];
    if huffman {
        // Decode with a local walk of the shared trie.
        let mut node = 0usize;
        let mut produced = 0usize;
        let mut pending_bits = 0usize;
        let mut pending_ones = true;
        for &byte in raw {
            for bit in 0..8 {
                let b = ((byte >> (7 - bit)) & 1) as usize;
                let next = trie[node].child[b];
                if next < 0 {
                    return ERR_HPACK;
                }
                node = next as usize;
                pending_bits += 1;
                if b == 0 {
                    pending_ones = false;
                }
                let symbol = trie[node].symbol;
                if symbol >= 0 {
                    if symbol != 256 {
                        if produced >= out.len() {
                            return ERR_OVERFLOW;
                        }
                        out[produced] = symbol as u8;
                        produced += 1;
                    }
                    node = 0;
                    pending_bits = 0;
                    pending_ones = true;
                }
            }
        }
        if pending_bits > 7 || !pending_ones {
            return ERR_HPACK;
        }
        *out_len = produced;
    } else {
        if str_len as usize > out.len() {
            return ERR_OVERFLOW;
        }
        out[..str_len as usize].copy_from_slice(raw);
        *out_len = str_len as usize;
    }
    used + str_len as i32
}
