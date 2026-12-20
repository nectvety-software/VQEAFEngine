//! NAT Router — QEAPP controller for the OS-native `nova-router` daemon.
//!
//! ABI v9 sandbox note: this app cannot open Wi-Fi AP/NAT itself. The native
//! daemon listens on 127.0.0.1:8099; this UI uses the ABI v9 outbound TCP
//! client (`net.internet`) to read status and send START/STOP commands.
//!
//! Hardware path on LinuxViolet: wlan0 (Wi-Fi STA uplink) + usb0 (USB RNDIS
//! downstream), kernel netfilter MASQUERADE + ip_forward + BusyBox udhcpd.

#![cfg_attr(not(qeapp_combined_crate), no_std)]

#[cfg(qeapp_combined_crate)]
use crate::qeapp as qeapp_sdk;

#[cfg(not(qeapp_combined_crate))]
extern crate qeapp_sdk;

use qeapp_sdk::prelude::*;

#[cfg(not(qeapp_combined_crate))]
#[panic_handler]
fn panic(_info: &core::panic::PanicInfo<'_>) -> ! {
    loop {}
}

const W: i32 = 720;
const H: i32 = 1560;

const fn rgb(r: u8, g: u8, b: u8) -> u16 {
    ((((r as u16) * 31 / 255) & 0x1f) << 11)
        | ((((g as u16) * 63 / 255) & 0x3f) << 5)
        | (((b as u16) * 31 / 255) & 0x1f)
}

const BG: u16 = rgb(13, 16, 20);
const CARD: u16 = rgb(28, 32, 38);
const CARD2: u16 = rgb(36, 42, 50);
const INK: u16 = rgb(242, 245, 248);
const SUB: u16 = rgb(170, 178, 188);
const DIM: u16 = rgb(120, 128, 138);
const ACCENT: u16 = rgb(33, 190, 165);
const GREEN: u16 = rgb(46, 213, 115);
const RED: u16 = rgb(224, 90, 90);
const AMBER: u16 = rgb(240, 180, 60);

#[derive(Clone, Copy, PartialEq)]
enum Phase {
    Idle,
    Connecting,
    Sending,
    Reading,
}

unsafe fn as_str(buf: &[u8], n: usize) -> &str {
    core::str::from_utf8_unchecked(core::slice::from_raw_parts(buf.as_ptr(), n))
}

unsafe fn as_slice(buf: &[u8], n: usize) -> &[u8] {
    core::slice::from_raw_parts(buf.as_ptr(), n)
}

unsafe fn copy_n(dst: &mut [u8], src: &[u8]) -> usize {
    let n = src.len().min(dst.len().saturating_sub(1));
    if n > 0 {
        core::ptr::copy_nonoverlapping(src.as_ptr(), dst.as_mut_ptr(), n);
    }
    *dst.get_unchecked_mut(n) = 0;
    n
}

unsafe fn copy_fixed(dst: &mut [u8], src: &[u8]) {
    let n = src.len().min(dst.len());
    if n > 0 {
        core::ptr::copy_nonoverlapping(src.as_ptr(), dst.as_mut_ptr(), n);
    }
}

fn next_line<'a>(data: &'a [u8], pos: &mut usize) -> Option<&'a [u8]> {
    if *pos >= data.len() {
        return None;
    }
    let start = *pos;
    let mut end = start;
    while end < data.len() {
        let c = unsafe { *data.get_unchecked(end) };
        if c == b'\n' {
            break;
        }
        end += 1;
    }
    *pos = if end < data.len() { end + 1 } else { end };
    Some(unsafe { core::slice::from_raw_parts(data.as_ptr().add(start), end - start) })
}

struct RouterApp {
    api: ApiV9,
    phase: Phase,
    sock: i32,
    pending: [u8; 16],
    pending_len: usize,
    resp: [u8; 2048],
    resp_len: usize,
    online: bool,
    notice: [u8; 64],
    notice_len: usize,
    next_at: u64,
    deadline: u64,
    dirty: bool,
    now: u64,
}

impl RouterApp {
    fn set_notice(&mut self, s: &str) {
        let b = s.as_bytes();
        let n = if b.len() > self.notice.len() - 1 {
            self.notice.len() - 1
        } else {
            b.len()
        };
        unsafe {
            copy_fixed(&mut self.notice, b);
            *self.notice.get_unchecked_mut(n) = 0;
        }
        self.notice_len = n;
    }

    fn notice_str(&self) -> &str {
        unsafe { as_str(&self.notice, self.notice_len) }
    }

    unsafe fn text(&self, x: i32, y: i32, s: &str, size: u32, weight: u32, fg: u16, bg: u16) {
        let _ = self.api.draw_text_ex(x, y, s, size, weight, fg, bg);
    }

    unsafe fn text_center(
        &self,
        cx: i32,
        y: i32,
        s: &str,
        size: u32,
        weight: u32,
        fg: u16,
        bg: u16,
    ) {
        let w = self
            .api
            .measure_text(s, size)
            .map(|m| m.width)
            .unwrap_or((s.len() as i32) * (size as i32) / 2);
        let _ = self
            .api
            .draw_text_ex(cx - w / 2, y, s, size, weight, fg, bg);
    }

    fn resp_bytes(&self) -> &[u8] {
        unsafe { as_slice(&self.resp, self.resp_len) }
    }

    fn value<'a>(&'a self, key: &str) -> Option<&'a str> {
        let data = self.resp_bytes();
        let kb = key.as_bytes();
        let mut pos = 0usize;
        while let Some(line) = next_line(data, &mut pos) {
            if line.starts_with(kb) && line.len() > kb.len() {
                let eq = unsafe { *line.get_unchecked(kb.len()) };
                if eq == b'=' {
                    let mut v = unsafe {
                        core::slice::from_raw_parts(
                            line.as_ptr().add(kb.len() + 1),
                            line.len() - kb.len() - 1,
                        )
                    };
                    while let Some(first) = v.first() {
                        if first.is_ascii_whitespace() {
                            v = unsafe {
                                core::slice::from_raw_parts(v.as_ptr().add(1), v.len() - 1)
                            };
                        } else {
                            break;
                        }
                    }
                    while let Some(last) = v.last() {
                        if last.is_ascii_whitespace() {
                            v = unsafe { core::slice::from_raw_parts(v.as_ptr(), v.len() - 1) };
                        } else {
                            break;
                        }
                    }
                    return Some(unsafe { as_str(v, v.len()) });
                }
            }
        }
        None
    }

    fn enabled(&self) -> bool {
        self.value("enabled") == Some("1")
    }

    fn line_buf<'a>(&self, out: &'a mut [u8], key: &str) -> &'a str {
        if let Some(v) = self.value(key) {
            let b = v.as_bytes();
            let n = if b.len() > out.len() - 1 {
                out.len() - 1
            } else {
                b.len()
            };
            unsafe {
                copy_fixed(out, b);
                *out.get_unchecked_mut(n) = 0;
                as_str(out, n)
            }
        } else {
            ""
        }
    }

    fn close_socket(&mut self) {
        if self.sock > 0 {
            unsafe {
                let _ = self.api.net_close(self.sock);
            }
            self.sock = 0;
        }
    }

    fn begin_connect(&mut self, now: u64) {
        self.close_socket();
        self.resp_len = 0;
        match unsafe { self.api.net_open(NET_TCP, "127.0.0.1", 8099) } {
            Ok(h) => {
                self.sock = h;
                self.phase = Phase::Connecting;
                self.deadline = now + 1800;
                self.set_notice("Connecting to nova-router...");
            }
            Err(_) => {
                self.phase = Phase::Idle;
                self.online = false;
                self.resp_len = 0;
                self.set_notice("nova-router daemon offline");
                self.next_at = now + 1200;
            }
        }
        self.dirty = true;
    }

    fn send_pending(&mut self, now: u64) {
        let mut buf = [0u8; 16];
        let n = self.pending_len;
        unsafe {
            copy_fixed(&mut buf, as_slice(&self.pending, n));
        }
        match unsafe { self.api.net_send(self.sock, as_slice(&buf, n)) } {
            Ok(sent) if sent == n => {
                self.phase = Phase::Reading;
                self.deadline = now + 1500;
            }
            Err(ApiError::Runtime(-9)) | Ok(_) => {
                // Would block / partial accepted: retry on next tick.
                self.phase = Phase::Sending;
                self.deadline = now + 1500;
            }
            Err(_) => {
                self.fail(now);
            }
        }
    }

    fn fail(&mut self, now: u64) {
        self.close_socket();
        self.phase = Phase::Idle;
        self.online = false;
        self.pending_len = 0;
        self.set_notice("nova-router daemon offline");
        self.next_at = now + 1200;
        self.dirty = true;
    }

    fn finish_response(&mut self, now: u64) {
        self.close_socket();
        self.phase = Phase::Idle;
        self.online = self.resp_len >= 8;
        if self.online {
            self.set_notice("");
        }
        self.pending_len = 0;
        self.next_at = now + 900;
        self.dirty = true;
    }

    fn tick_net(&mut self, now: u64) {
        match self.phase {
            Phase::Idle => {
                if now >= self.next_at {
                    // Queue a STATUS read unless a command is already pending.
                    if self.pending_len == 0 {
                        let cmd = b"STATUS\n";
                        unsafe {
                            copy_fixed(&mut self.pending, cmd);
                        }
                        self.pending_len = cmd.len();
                    }
                    self.begin_connect(now);
                }
            }
            Phase::Connecting => {
                if now > self.deadline {
                    self.fail(now);
                    return;
                }
                match unsafe { self.api.net_state(self.sock) } {
                    Ok(s) if s == NET_OPEN => {
                        self.phase = Phase::Sending;
                        self.send_pending(now);
                    }
                    Ok(_) => {}
                    Err(_) => self.fail(now),
                }
            }
            Phase::Sending => {
                if now > self.deadline {
                    self.fail(now);
                    return;
                }
                self.send_pending(now);
            }
            Phase::Reading => {
                if now > self.deadline {
                    self.finish_response(now);
                    return;
                }
                let mut got = false;
                let mut closed = false;
                loop {
                    let mut buf = [0u8; 256];
                    match unsafe { self.api.net_recv(self.sock, &mut buf) } {
                        Ok(0) => {
                            closed = true;
                            break;
                        }
                        Ok(n) => {
                            let room = self.resp.len().saturating_sub(self.resp_len);
                            let n = n.min(room);
                            if n == 0 {
                                break;
                            }
                            unsafe {
                                core::ptr::copy_nonoverlapping(
                                    buf.as_ptr(),
                                    self.resp.as_mut_ptr().add(self.resp_len),
                                    n,
                                );
                            }
                            self.resp_len += n;
                            got = true;
                            let a = self.resp_len.saturating_sub(4);
                            let tail = unsafe {
                                core::slice::from_raw_parts(
                                    self.resp.as_ptr().add(a),
                                    self.resp_len - a,
                                )
                            };
                            if tail == b"END\n" {
                                closed = true;
                                break;
                            }
                        }
                        Err(ApiError::Runtime(-9)) => break,
                        Err(_) => {
                            closed = true;
                            break;
                        }
                    }
                }
                if closed || got {
                    if closed {
                        self.finish_response(now);
                    } else {
                        self.dirty = true;
                    }
                }
            }
        }
    }

    fn command(&mut self, cmd: &[u8], now: u64) {
        self.close_socket();
        let n = cmd.len().min(self.pending.len());
        unsafe {
            copy_fixed(&mut self.pending, as_slice(cmd, n));
        }
        self.pending_len = n;
        self.resp_len = 0;
        self.phase = Phase::Idle;
        self.next_at = 0;
        self.begin_connect(now);
    }

    fn draw(&mut self) {
        let api = self.api;
        unsafe {
            let _ = api.fill_rounded_rect(0, 0, W, H, 0, BG);
            // Header
            self.text(28, 22, "NAT Router", 44, TEXT_WEIGHT_BOLD, INK, BG);
            self.text(30, 78, "Wi-Fi STA  ->  USB RNDIS", 18, TEXT_WEIGHT_REGULAR, SUB, BG);

            // Connection pill
            let (pill_txt, pill_col) = if self.online {
                ("ONLINE", GREEN)
            } else {
                ("OFFLINE", AMBER)
            };
            let _ = api.fill_rounded_rect(516, 26, 178, 40, 20, if self.online { rgb(18, 48, 40) } else { rgb(52, 44, 24) });
            self.text_center(605, 36, pill_txt, 16, TEXT_WEIGHT_BOLD, pill_col, if self.online { rgb(18, 48, 40) } else { rgb(52, 44, 24) });

            // Hero card
            let _ = api.draw_elevation(24, 118, 672, 292, 20, 2);
            let _ = api.fill_rounded_rect(24, 118, 672, 292, 20, CARD);
            self.text(48, 140, "ROUTER STATUS", 17, TEXT_WEIGHT_BOLD, SUB, CARD);
            let enabled = self.enabled();
            let (state_txt, state_col) = if !self.online {
                ("CONNECTING...", AMBER)
            } else if enabled && self.value("applied") == Some("1") {
                ("ACTIVE", GREEN)
            } else if enabled {
                ("STARTING", AMBER)
            } else {
                ("STOPPED", RED)
            };
            self.text(48, 170, state_txt, 44, TEXT_WEIGHT_BOLD, state_col, CARD);
            let desc = if self.online {
                if enabled {
                    "Sharing the Wi-Fi uplink with USB tethered clients."
                } else {
                    "Router is stopped. Start to NAT USB clients to wlan0."
                }
            } else if self.notice_len > 0 {
                self.notice_str()
            } else {
                "Waiting for the OS nova-router daemon..."
            };
            self.text(48, 228, desc, 17, TEXT_WEIGHT_REGULAR, SUB, CARD);
            let mut ebuf = [0u8; 90];
            let err_txt = self.line_buf(&mut ebuf, "error");
            if self.online && !err_txt.is_empty() && err_txt != "-" {
                self.text(48, 256, "Error:", 16, TEXT_WEIGHT_BOLD, RED, CARD);
                let mut cut = err_txt;
                if cut.len() > 64 {
                    cut = unsafe { as_str(cut.as_bytes(), 64) };
                }
                self.text(112, 256, cut, 16, TEXT_WEIGHT_REGULAR, RED, CARD);
            }
            let (btn_txt, btn_bg, btn_fg) = if enabled {
                ("STOP ROUTER", RED, INK)
            } else {
                ("START ROUTER", GREEN, BG)
            };
            let _ = api.fill_rounded_rect(48, 318, 624, 64, 32, btn_bg);
            self.text_center(360, 336, btn_txt, 24, TEXT_WEIGHT_BOLD, btn_fg, btn_bg);

            // Upstream card
            self.draw_iface_card(430, "UPSTREAM / WI-FI", "upstream", "upstream_state", "upstream_ip");
            // Downstream card
            self.draw_iface_card(540, "DOWNSTREAM / USB", "downstream", "downstream_state", "downstream_ip");

            // Network card
            let _ = api.fill_rounded_rect(24, 650, 672, 96, 18, CARD);
            self.text(48, 666, "DNS", 17, TEXT_WEIGHT_BOLD, SUB, CARD);
            let mut eb = [0u8; 32];
            let dns = self.line_buf(&mut eb, "dns");
            self.text(160, 666, if dns.is_empty() { "-" } else { dns }, 17, TEXT_WEIGHT_REGULAR, INK, CARD);
            let mut eb2 = [0u8; 16];
            let fc = self.line_buf(&mut eb2, "forward_count");
            self.text(396, 666, "PORT FORWARDS", 17, TEXT_WEIGHT_BOLD, SUB, CARD);
            self.text(640, 666, if fc.is_empty() { "0" } else { fc }, 17, TEXT_WEIGHT_BOLD, ACCENT, CARD);
            self.text(48, 704, "Gateway", 17, TEXT_WEIGHT_BOLD, SUB, CARD);
            let mut ebg = [0u8; 24];
            let gw = self.line_buf(&mut ebg, "gateway");
            self.text(190, 704, if gw.is_empty() { "192.168.42.1" } else { gw }, 17, TEXT_WEIGHT_REGULAR, INK, CARD);

            // DHCP clients card
            let _ = api.fill_rounded_rect(24, 762, 672, 286, 18, CARD);
            let mut lcb = [0u8; 12];
            let lc = self.line_buf(&mut lcb, "lease_count");
            let title_l = "DHCP CLIENTS";
            self.text(48, 780, title_l, 19, TEXT_WEIGHT_BOLD, INK, CARD);
            self.text_center(390, 780, if lc.is_empty() { "0" } else { lc }, 19, TEXT_WEIGHT_BOLD, ACCENT, CARD);
            let mut leases_drawn = 0i32;
            if self.online {
                let data = self.resp_bytes();
                let mut pos = 0usize;
                while let Some(line) = next_line(data, &mut pos) {
                    if !line.starts_with(b"lease=") || line.len() <= 6 {
                        continue;
                    }
                    if leases_drawn >= 4 {
                        break;
                    }
                    let rest = unsafe {
                        core::slice::from_raw_parts(line.as_ptr().add(6), line.len() - 6)
                    };
                    let mut parts: [&[u8]; 3] = [b"", b"", b""];
                    let mut pi = 0usize;
                    let mut start = 0usize;
                    let mut k = 0usize;
                    while k < rest.len() && pi < 3 {
                        if unsafe { *rest.get_unchecked(k) } == b'|' {
                            parts[pi] = unsafe {
                                core::slice::from_raw_parts(rest.as_ptr().add(start), k - start)
                            };
                            pi += 1;
                            start = k + 1;
                        }
                        k += 1;
                    }
                    if pi < 3 {
                        parts[pi] = unsafe {
                            core::slice::from_raw_parts(rest.as_ptr().add(start), rest.len() - start)
                        };
                    }
                    let mac = unsafe { as_str(parts[0], parts[0].len()) };
                    let ip = unsafe { as_str(parts[1], parts[1].len()) };
                    let host = unsafe { as_str(parts[2], parts[2].len()) };
                    let y = 818 + leases_drawn * 48;
                    let mut ib = [0u8; 24];
                    unsafe {
                        copy_fixed(&mut ib, ip.as_bytes());
                    }
                    let ip_s = unsafe { as_str(&ib, ip.len().min(ib.len() - 1)) };
                    self.text(48, y, ip_s, 20, TEXT_WEIGHT_BOLD, INK, CARD);
                    let h = if host.is_empty() { mac } else { host };
                    let mut hb = [0u8; 64];
                    unsafe {
                        copy_fixed(&mut hb, h.as_bytes());
                    }
                    let h_s = unsafe { as_str(&hb, h.len().min(hb.len() - 1)) };
                    self.text(222, y, h_s, 17, TEXT_WEIGHT_REGULAR, SUB, CARD);
                    leases_drawn += 1;
                }
            }
            if leases_drawn == 0 {
                let msg = if self.online {
                    "No DHCP clients yet"
                } else {
                    "Waiting for daemon..."
                };
                self.text(48, 828, msg, 18, TEXT_WEIGHT_REGULAR, DIM, CARD);
            }

            // Port forwards card
            let _ = api.fill_rounded_rect(24, 1066, 672, 210, 18, CARD);
            self.text(48, 1084, "PORT FORWARDING", 19, TEXT_WEIGHT_BOLD, INK, CARD);
            let mut fwd_drawn = 0i32;
            if self.online {
                let data = self.resp_bytes();
                let mut pos = 0usize;
                while let Some(line) = next_line(data, &mut pos) {
                    if !line.starts_with(b"forward=") || line.len() <= 8 {
                        continue;
                    }
                    if fwd_drawn >= 4 {
                        break;
                    }
                    let rest = unsafe {
                        core::slice::from_raw_parts(line.as_ptr().add(8), line.len() - 8)
                    };
                    let y = 1122 + fwd_drawn * 34;
                    let mut fb = [0u8; 64];
                    unsafe {
                        copy_fixed(&mut fb, rest);
                    }
                    let fs = unsafe { as_str(&fb, rest.len().min(fb.len() - 1)) };
                    self.text(48, y, fs, 17, TEXT_WEIGHT_REGULAR, SUB, CARD);
                    fwd_drawn += 1;
                }
            }
            if fwd_drawn == 0 {
                self.text(48, 1128, "No port forwards configured", 17, TEXT_WEIGHT_REGULAR, DIM, CARD);
            }

            // Footer
            self.text_center(360, 1312, "OS daemon: nova-router  -  127.0.0.1:8099", 15, TEXT_WEIGHT_REGULAR, DIM, BG);
            self.text_center(360, 1340, "Upstream Wi-Fi STA + downstream USB RNDIS", 15, TEXT_WEIGHT_REGULAR, DIM, BG);
            self.text(48, 1480, "Tap the button to start / stop the router", 16, TEXT_WEIGHT_REGULAR, SUB, BG);
            self.text_center(360, 1516, "ABI v9 net.internet -> localhost control", 14, TEXT_WEIGHT_REGULAR, DIM, BG);
        }
        self.dirty = false;
    }

    unsafe fn draw_iface_card(
        &self,
        y: i32,
        title: &str,
        iface_key: &str,
        state_key: &str,
        ip_key: &str,
    ) {
        let _ = self.api.fill_rounded_rect(24, y, 672, 96, 18, CARD);
        let _ = self.api.fill_rounded_rect(48, y + 22, 52, 52, 16, CARD2);
        self.text(60, y + 34, if iface_key == "upstream" { "W" } else { "U" }, 24, TEXT_WEIGHT_BOLD, ACCENT, CARD2);
        self.text(116, y + 16, title, 16, TEXT_WEIGHT_BOLD, SUB, CARD);
        let mut ib = [0u8; 24];
        let iface = self.line_buf(&mut ib, iface_key);
        let mut sb = [0u8; 24];
        let st = self.line_buf(&mut sb, state_key);
        let mut pb = [0u8; 24];
        let ip = self.line_buf(&mut pb, ip_key);
        let name = if iface.is_empty() { "not found" } else { iface };
        self.text(116, y + 42, name, 22, TEXT_WEIGHT_BOLD, INK, CARD);
        let state_s = if st.is_empty() { "-" } else { st };
        let st_col = if state_s == "up" { GREEN } else { AMBER };
        self.text(116, y + 68, "state:", 15, TEXT_WEIGHT_REGULAR, DIM, CARD);
        self.text(170, y + 68, state_s, 15, TEXT_WEIGHT_BOLD, st_col, CARD);
        if !ip.is_empty() {
            self.text(300, y + 68, ip, 16, TEXT_WEIGHT_REGULAR, SUB, CARD);
        }
    }
}

impl QeappApp for RouterApp {
    type Api = ApiV9;

    fn new(api: &ApiV9) -> Self {
        Self {
            api: *api,
            phase: Phase::Idle,
            sock: 0,
            pending: [0u8; 16],
            pending_len: 0,
            resp: [0u8; 2048],
            resp_len: 0,
            online: false,
            notice: [0u8; 64],
            notice_len: 0,
            next_at: 0,
            deadline: 0,
            dirty: true,
            now: 0,
        }
    }

    fn start(&mut self) -> i32 {
        unsafe {
            let _ = self.api.request_permission("net.internet");
        }
        self.dirty = true;
        self.draw();
        0
    }

    fn stop(&mut self) -> i32 {
        self.close_socket();
        0
    }

    fn on_tick(&mut self, now_ms: u64, _dt_ms: u32) -> i32 {
        let was = self.phase;
        self.now = now_ms;
        self.tick_net(now_ms);
        if self.dirty || was != self.phase {
            self.draw();
        }
        0
    }

    fn on_input(&mut self, event: &InputEvent) {
        if event.kind != INPUT_TOUCH || event.pressed == 0 {
            return;
        }
        let x = event.x;
        let y = event.y;
        if x >= 48 && x < 672 && y >= 318 && y < 382 {
            let cmd: &[u8] = if self.enabled() {
                b"STOP\n"
            } else {
                b"START\n"
            };
            let now = self.now;
            self.command(cmd, now);
            self.draw();
        } else if self.phase == Phase::Idle {
            // Tap anywhere else for an immediate status refresh.
            self.next_at = 0;
        }
    }
}

qeapp_sdk::qeapp_app!(RouterApp);
