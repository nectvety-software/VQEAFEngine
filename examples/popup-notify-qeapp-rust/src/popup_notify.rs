//! `popup_notify` - Material-style pop-up notifications for QEAPP native Rust
//! apps (ABI v7).
//!
//! A `NoticeCenter` owns a fixed-capacity stack of pop-up cards. Each card
//! slides in from the screen edge, holds for its duration (0 = sticky until
//! dismissed), shows a subtle countdown bar and slides out when it expires or
//! is dismissed / tapped. Four kinds are colour-coded: info, success, warning
//! and error.
//!
//! The canvas is RGB565 with no alpha channel, so every tint is an explicit
//! integer blend against the surface painted underneath. Everything is
//! fixed-capacity and allocation-free: strings are copied into inline buffers
//! (`TITLE_CAP` / `BODY_CAP` bytes), and the state is owned by the caller.
//!
//! Text is drawn through `TextHook`. Without a hook the library falls back to
//! the runtime's own `draw_text_ex` (the fixed 8x8 face); an app that wants a
//! real typeface supplies its own hook drawing glyphs from Google Fonts (for
//! example Roboto baked offline, or VQGraphies' Montserrat). The library
//! itself embeds no font and never treats a bitmap face as its own UI font.
//!
//! Usage:
//!
//! ```ignore
//! let mut center = NoticeCenter::new();
//! let cfg = Config::new(Placement::Top);
//! let gfx = Gfx::with_text(&api, my_hook);
//!
//! // push (duration_ms = 0 keeps it on screen until dismissed)
//! center.push(Kind::Success, "Saved", "notes.txt written to storage", 2800);
//!
//! // on_tick
//! center.tick(dt_ms);
//!
//! // on_input (touch down)
//! center.tap(&gfx, &cfg, x, y);
//!
//! // draw, after the page content
//! center.draw(&gfx, &cfg);
//! ```
//!
//! This file is the Rust counterpart of `qeaf_popup_notify.h` in the same
//! .vqe package. Copy it into a project as `src/popup_notify.rs` (declared
//! with `mod popup_notify;`).

use core::ffi::c_void;

use crate::qeapp_sdk::api::{ApiV7, Rect, TEXT_WEIGHT_BOLD, TEXT_WEIGHT_REGULAR};

/// Canvas width in app coordinates.
pub const CANVAS_W: i32 = 720;
/// Canvas height in app coordinates.
pub const CANVAS_H: i32 = 1560;

/// Maximum simultaneously live notices.
pub const MAX_NOTICES: usize = 4;
/// Maximum body lines drawn per notice.
pub const MAX_LINES: usize = 4;

/// Title buffer capacity in bytes (UTF-8, truncated on a char boundary).
pub const TITLE_CAP: usize = 64;
/// Body buffer capacity in bytes (UTF-8, truncated on a char boundary).
pub const BODY_CAP: usize = 200;

/// Slide-in duration.
pub const ENTER_MS: u32 = 220;
/// Slide-out duration.
pub const EXIT_MS: u32 = 180;
/// Suggested visible duration for informational notices.
pub const DEFAULT_DURATION_MS: u32 = 2800;

const PAD: i32 = 16;
const ICON: i32 = 40;
const ICON_GAP: i32 = 12;
const CLOSE: i32 = 32;
const MIN_CARD_H: i32 = 72;

/// Colours mirrored from `framework/application_api/qeaf_material.h` plus the
/// four tonal notification containers.
pub mod palette {
    use super::rgb;

    pub const PRIMARY: u16 = rgb(11, 87, 208);
    pub const ON_PRIMARY: u16 = rgb(255, 255, 255);
    pub const SURFACE: u16 = rgb(255, 255, 255);
    pub const SURFACE_VARIANT: u16 = rgb(242, 246, 252);
    pub const BACKGROUND: u16 = rgb(248, 250, 253);
    pub const ON_SURFACE: u16 = rgb(27, 27, 31);
    pub const ON_VARIANT: u16 = rgb(95, 99, 104);
    pub const OUTLINE: u16 = rgb(218, 220, 224);

    /// Info tonal container / content / accent.
    pub const INFO_CONTAINER: u16 = rgb(222, 235, 255);
    pub const INFO_CONTENT: u16 = rgb(13, 54, 120);
    pub const INFO_ACCENT: u16 = rgb(11, 87, 208);

    /// Success tonal container / content / accent.
    pub const SUCCESS_CONTAINER: u16 = rgb(196, 238, 208);
    pub const SUCCESS_CONTENT: u16 = rgb(7, 39, 17);
    pub const SUCCESS_ACCENT: u16 = rgb(20, 108, 46);

    /// Warning tonal container / content / accent.
    pub const WARNING_CONTAINER: u16 = rgb(255, 220, 194);
    pub const WARNING_CONTENT: u16 = rgb(46, 21, 0);
    pub const WARNING_ACCENT: u16 = rgb(143, 76, 0);

    /// Error tonal container / content / accent.
    pub const ERROR_CONTAINER: u16 = rgb(255, 218, 214);
    pub const ERROR_CONTENT: u16 = rgb(65, 14, 11);
    pub const ERROR_ACCENT: u16 = rgb(179, 38, 30);
}

/// RGB565 from 8-bit channels (same maths as `QEAF_MD_RGB565`).
pub const fn rgb(r: u8, g: u8, b: u8) -> u16 {
    ((((r as u16) * 31 / 255) & 0x1F) << 11)
        | ((((g as u16) * 63 / 255) & 0x3F) << 5)
        | (((b as u16) * 31 / 255) & 0x1F)
}

fn expand5(value: u16) -> i32 {
    let v = value as i32;
    (v << 3) | (v >> 2)
}

fn expand6(value: u16) -> i32 {
    let v = value as i32;
    (v << 2) | (v >> 4)
}

/// Splits RGB565 into 8-bit channels.
pub fn channels(colour: u16) -> (u8, u8, u8) {
    (
        expand5((colour >> 11) & 0x1F) as u8,
        expand6((colour >> 5) & 0x3F) as u8,
        expand5(colour & 0x1F) as u8,
    )
}

/// Linear blend `a -> b` by `num/den` (integer maths, no floats).
pub fn blend(a: u16, b: u16, num: u32, den: u32) -> u16 {
    if den == 0 {
        return a;
    }
    let num = if num > den { den } else { num };
    let (ar, ag, ab) = channels(a);
    let (br, bg, bb) = channels(b);
    // Signed maths: `b` can be darker than `a` (e.g. content over container).
    let mix = |x: u8, y: u8| -> u16 {
        let x = x as i64;
        let y = y as i64;
        let v = x + (y - x) * (num as i64) / (den as i64);
        let v = if v < 0 {
            0
        } else if v > 255 {
            255
        } else {
            v
        };
        v as u16
    };
    let r = mix(ar, br) as u8;
    let g = mix(ag, bg) as u8;
    let b = mix(ab, bb) as u8;
    rgb(r, g, b)
}

/// Cubic ease-out on a 0..=255 progress value.
pub fn ease_out(t: u8) -> u8 {
    let t = t as i32;
    let inv = 255 - t;
    (255 - inv * inv * inv / (255 * 255)) as u8
}

/// Quadratic ease-in on a 0..=255 progress value (used when sliding out).
pub fn ease_in(t: u8) -> u8 {
    let t = t as u32;
    (t * t / 255) as u8
}

// ---------------------------------------------------------------- graphics

/// Text renderer hook.
///
/// `draw` must return 0 on success (like `draw_text_ex`) and paint `text`
/// with its line box starting at `(x, y)`; `bold` selects a bold face when
/// the renderer provides one; `bg` must match the surface behind the glyphs.
/// `measure` returns the pixel advance width of `text`; when it is `None`
/// the library measures with the runtime's `measure_text`.
#[derive(Clone, Copy)]
pub struct TextHook {
    pub draw: unsafe fn(*mut c_void, i32, i32, &str, u32, bool, u16, u16) -> i32,
    pub measure: Option<unsafe fn(*mut c_void, &str, u32, bool) -> i32>,
    pub ctx: *mut c_void,
}

/// Thin wrapper over the ABI v7 drawing calls used by the library plus the
/// optional text hook.
pub struct Gfx<'a> {
    pub api: &'a ApiV7,
    hook: Option<TextHook>,
}

impl<'a> Gfx<'a> {
    /// Wrapper using the runtime's own text calls for drawing and measuring.
    pub fn new(api: &'a ApiV7) -> Self {
        Self { api, hook: None }
    }

    /// Wrapper whose text goes through `hook` (real fonts from Google Fonts).
    pub fn with_text(api: &'a ApiV7, hook: TextHook) -> Self {
        Self { api, hook: Some(hook) }
    }

    /// Filled rounded rectangle; radius 0 draws a plain rectangle.
    pub fn rect(&self, x: i32, y: i32, w: i32, h: i32, radius: i32, colour: u16) {
        if w <= 0 || h <= 0 {
            return;
        }
        let radius = radius.min(w / 2).min(h / 2).max(0);
        unsafe {
            let _ = self.api.fill_rounded_rect(x, y, w, h, radius, colour);
        }
    }

    /// Filled circle built from a rounded rectangle with a square box.
    pub fn circle(&self, cx: i32, cy: i32, radius: i32, colour: u16) {
        if radius <= 0 {
            return;
        }
        self.rect(cx - radius, cy - radius, radius * 2, radius * 2, radius, colour);
    }

    /// Thick straight segment approximated by overlapping circles.
    pub fn line(&self, x0: i32, y0: i32, x1: i32, y1: i32, thickness: i32, colour: u16) {
        let dx = x1 - x0;
        let dy = y1 - y0;
        let dist = if dx < 0 { -dx } else { dx }.max(if dy < 0 { -dy } else { dy });
        let radius = (thickness / 2).max(1);
        if dist <= 0 {
            self.circle(x0, y0, radius, colour);
            return;
        }
        let steps = (dist / 2).max(1);
        let mut i = 0;
        while i <= steps {
            let x = x0 + dx * i / steps;
            let y = y0 + dy * i / steps;
            self.circle(x, y, radius, colour);
            i += 1;
        }
    }

    /// Draws one line of text (no wrapping).
    pub fn text(
        &self,
        x: i32,
        y: i32,
        text: &str,
        size_px: u32,
        bold: bool,
        fg: u16,
        bg: u16,
    ) {
        if text.is_empty() {
            return;
        }
        if let Some(hook) = self.hook {
            unsafe {
                let _ = (hook.draw)(hook.ctx, x, y, text, size_px, bold, fg, bg);
            }
            return;
        }
        let weight = if bold { TEXT_WEIGHT_BOLD } else { TEXT_WEIGHT_REGULAR };
        unsafe {
            let _ = self.api.draw_text_ex(x, y, text, size_px, weight, fg, bg);
        }
    }

    /// Pixel advance width of `text` through the active renderer.
    pub fn text_width(&self, text: &str, size_px: u32, bold: bool) -> i32 {
        if text.is_empty() {
            return 0;
        }
        if let Some(hook) = self.hook {
            if let Some(measure) = hook.measure {
                return unsafe { measure(hook.ctx, text, size_px, bold) };
            }
        }
        unsafe {
            self.api
                .measure_text(text, size_px)
                .map(|metrics| metrics.width)
                .unwrap_or(0)
        }
    }
}

// ------------------------------------------------------------------ kinds

/// Notification kind: selects the card colours and the icon glyph.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Kind {
    Info,
    Success,
    Warning,
    Error,
}

impl Kind {
    /// Tonal card background.
    pub fn container(self) -> u16 {
        match self {
            Kind::Info => palette::INFO_CONTAINER,
            Kind::Success => palette::SUCCESS_CONTAINER,
            Kind::Warning => palette::WARNING_CONTAINER,
            Kind::Error => palette::ERROR_CONTAINER,
        }
    }

    /// Text colour on the tonal container.
    pub fn content(self) -> u16 {
        match self {
            Kind::Info => palette::INFO_CONTENT,
            Kind::Success => palette::SUCCESS_CONTENT,
            Kind::Warning => palette::WARNING_CONTENT,
            Kind::Error => palette::ERROR_CONTENT,
        }
    }

    /// Saturated accent for the icon badge and the countdown bar.
    pub fn accent(self) -> u16 {
        match self {
            Kind::Info => palette::INFO_ACCENT,
            Kind::Success => palette::SUCCESS_ACCENT,
            Kind::Warning => palette::WARNING_ACCENT,
            Kind::Error => palette::ERROR_ACCENT,
        }
    }
}

/// Every kind in declaration order (useful for galleries and tests).
pub const KINDS: [Kind; 4] = [Kind::Info, Kind::Success, Kind::Warning, Kind::Error];

/// Which screen edge cards slide in from and stack against.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Placement {
    Top,
    Bottom,
}

/// Layout and typography of the pop-up stack.
#[derive(Clone, Copy)]
pub struct Config {
    pub placement: Placement,
    /// Card width in px (centred horizontally).
    pub width: i32,
    /// Distance from the chosen screen edge to the stack.
    pub margin: i32,
    /// Vertical gap between stacked cards.
    pub gap: i32,
    /// Card corner radius.
    pub corner: i32,
    /// Title point size.
    pub title_size: u32,
    /// Body point size.
    pub body_size: u32,
    /// Title line box height.
    pub title_line_h: i32,
    /// Body line height.
    pub body_line_h: i32,
    /// Maximum wrapped body lines (clamped to `MAX_LINES`).
    pub max_lines: usize,
    /// Elevation level passed to `draw_elevation`; 0 skips the shadow.
    pub shadow: u32,
}

impl Config {
    /// Defaults tuned for Roboto 24/16 (controls use the runtime face when
    /// no `TextHook` is installed).
    pub const fn new(placement: Placement) -> Self {
        Self {
            placement,
            width: 672,
            margin: 32,
            gap: 12,
            corner: 24,
            title_size: 24,
            body_size: 16,
            title_line_h: 30,
            body_line_h: 22,
            max_lines: 3,
            shadow: 3,
        }
    }
}

// ---------------------------------------------------------------- notices

/// Lifecycle phase of one notice.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Phase {
    /// Sliding in from the edge.
    Entering,
    /// Fully visible; countdown running when the duration is non-zero.
    Showing,
    /// Sliding out before removal.
    Leaving,
}

/// Copy `src` into `dst`, truncating to `dst.len()` bytes on a UTF-8 char
/// boundary. Returns the number of bytes written.
fn copy_into<const N: usize>(dst: &mut [u8; N], src: &str) -> usize {
    let bytes = src.as_bytes();
    let cap = dst.len();
    let mut n = if bytes.len() < cap { bytes.len() } else { cap };
    if n < bytes.len() {
        // Back off to the start of the code point so the slice stays valid.
        while n > 0 {
            let b = unsafe { *bytes.get_unchecked(n) };
            if (b & 0xC0) == 0x80 {
                n -= 1;
            } else {
                break;
            }
        }
    }
    if n > 0 {
        unsafe {
            core::ptr::copy_nonoverlapping(bytes.as_ptr(), dst.as_mut_ptr(), n);
        }
    }
    n
}

/// Borrow `text[start..end]` without emitting a bounds-check panic. Callers
/// pass offsets that came from `char_indices` or ASCII word scanning.
unsafe fn sub(text: &str, start: usize, end: usize) -> &str {
    core::str::from_utf8_unchecked(core::slice::from_raw_parts(
        text.as_ptr().add(start),
        end - start,
    ))
}

fn ratio_255(ms: u32, total: u32) -> u8 {
    if total == 0 {
        return 255;
    }
    let clamped = if ms < total { ms } else { total };
    let value = (clamped as u64) * 255 / (total as u64);
    if value > 255 {
        255
    } else {
        value as u8
    }
}

/// One live notice. Strings live in inline buffers so the app can pass
/// borrowed or stack-built text to `push` without keeping it alive.
#[derive(Clone, Copy)]
pub struct Notice {
    pub kind: Kind,
    pub id: u32,
    duration_ms: u32,
    hold_ms: u32,
    phase: Phase,
    phase_ms: u32,
    title: [u8; TITLE_CAP],
    title_len: usize,
    body: [u8; BODY_CAP],
    body_len: usize,
}

impl Notice {
    const fn empty() -> Self {
        Self {
            kind: Kind::Info,
            id: 0,
            duration_ms: 0,
            hold_ms: 0,
            phase: Phase::Entering,
            phase_ms: 0,
            title: [0; TITLE_CAP],
            title_len: 0,
            body: [0; BODY_CAP],
            body_len: 0,
        }
    }

    pub fn title(&self) -> &str {
        unsafe {
            core::str::from_utf8_unchecked(core::slice::from_raw_parts(
                self.title.as_ptr(),
                self.title_len,
            ))
        }
    }

    pub fn body(&self) -> &str {
        unsafe {
            core::str::from_utf8_unchecked(core::slice::from_raw_parts(
                self.body.as_ptr(),
                self.body_len,
            ))
        }
    }

    pub fn phase(&self) -> Phase {
        self.phase
    }

    /// Visible duration in ms as configured at push time (0 = sticky).
    pub fn duration_ms(&self) -> u32 {
        self.duration_ms
    }

    /// Remaining visible time in ms (0 while sticky or leaving).
    pub fn remaining_ms(&self) -> u32 {
        self.hold_ms
    }

    /// 0..=255 progress of the current phase: slide-in, countdown or slide-out.
    pub fn progress(&self) -> u8 {
        match self.phase {
            Phase::Entering => ratio_255(self.phase_ms, ENTER_MS),
            Phase::Leaving => ratio_255(self.phase_ms, EXIT_MS),
            Phase::Showing => {
                if self.duration_ms == 0 {
                    255
                } else {
                    let done = ratio_255(self.duration_ms - self.hold_ms, self.duration_ms);
                    255 - done
                }
            }
        }
    }

    /// Advances the notice by `dt_ms`; returns false once the exit finished
    /// and the notice should be dropped.
    fn advance(&mut self, dt_ms: u32) -> bool {
        match self.phase {
            Phase::Entering => {
                let next = self.phase_ms.saturating_add(dt_ms);
                self.phase_ms = if next < ENTER_MS { next } else { ENTER_MS };
                if self.phase_ms >= ENTER_MS {
                    self.phase = Phase::Showing;
                    self.phase_ms = 0;
                }
                true
            }
            Phase::Showing => {
                if self.hold_ms > 0 {
                    self.hold_ms = self.hold_ms.saturating_sub(dt_ms);
                    if self.hold_ms == 0 {
                        self.phase = Phase::Leaving;
                        self.phase_ms = 0;
                    }
                }
                true
            }
            Phase::Leaving => {
                let next = self.phase_ms.saturating_add(dt_ms);
                self.phase_ms = if next < EXIT_MS { next } else { EXIT_MS };
                self.phase_ms < EXIT_MS
            }
        }
    }

    fn dismiss(&mut self) -> bool {
        if self.phase == Phase::Leaving {
            return false;
        }
        self.phase = Phase::Leaving;
        self.phase_ms = 0;
        true
    }
}

/// Fixed-capacity stack of pop-up notices.
#[derive(Clone, Copy)]
pub struct NoticeCenter {
    notices: [Notice; MAX_NOTICES],
    count: usize,
    next_id: u32,
}

impl NoticeCenter {
    pub const fn new() -> Self {
        Self {
            notices: [Notice::empty(); MAX_NOTICES],
            count: 0,
            next_id: 1,
        }
    }

    /// Number of live notices (including ones sliding out).
    pub fn len(&self) -> usize {
        self.count
    }

    pub fn is_empty(&self) -> bool {
        self.count == 0
    }

    /// Live notices in stacking order (oldest first).
    pub fn notices(&self) -> &[Notice] {
        unsafe { core::slice::from_raw_parts(self.notices.as_ptr(), self.count) }
    }

    /// Finds a live notice by id.
    pub fn get(&self, id: u32) -> Option<&Notice> {
        let mut i = 0;
        while i < self.count {
            let notice = unsafe { self.notices.get_unchecked(i) };
            if notice.id == id {
                return Some(notice);
            }
            i += 1;
        }
        None
    }

    /// Pushes a notice. `duration_ms` is the visible hold time (0 = sticky);
    /// returns `None` when `MAX_NOTICES` are already live. Every id starts at
    /// 1 and only increases.
    pub fn push(
        &mut self,
        kind: Kind,
        title: &str,
        body: &str,
        duration_ms: u32,
    ) -> Option<u32> {
        if self.count >= MAX_NOTICES {
            return None;
        }
        let id = self.next_id;
        self.next_id = self.next_id.wrapping_add(1);
        if self.next_id == 0 {
            self.next_id = 1;
        }
        let mut notice = Notice::empty();
        notice.kind = kind;
        notice.id = id;
        notice.duration_ms = duration_ms;
        notice.hold_ms = duration_ms;
        notice.title_len = copy_into(&mut notice.title, title);
        notice.body_len = copy_into(&mut notice.body, body);
        unsafe {
            *self.notices.get_unchecked_mut(self.count) = notice;
        }
        self.count += 1;
        Some(id)
    }

    /// Advances every notice by `dt_ms`, removing the ones whose exit ended.
    pub fn tick(&mut self, dt_ms: u32) {
        let mut write = 0usize;
        let mut read = 0usize;
        while read < self.count {
            // `read` and `write` are both <= count <= MAX_NOTICES.
            unsafe {
                let mut notice = *self.notices.get_unchecked(read);
                if notice.advance(dt_ms) {
                    *self.notices.get_unchecked_mut(write) = notice;
                    write += 1;
                }
            }
            read += 1;
        }
        self.count = write;
    }

    /// Starts the exit animation of the notice `id`. Returns true when the
    /// notice exists and was not already leaving.
    pub fn dismiss(&mut self, id: u32) -> bool {
        let mut i = 0;
        while i < self.count {
            unsafe {
                let notice = self.notices.get_unchecked_mut(i);
                if notice.id == id {
                    return notice.dismiss();
                }
            }
            i += 1;
        }
        false
    }

    /// Starts the exit animation of the oldest notice that is not leaving.
    pub fn dismiss_oldest(&mut self) -> bool {
        let mut i = 0;
        while i < self.count {
            unsafe {
                let notice = self.notices.get_unchecked_mut(i);
                if notice.dismiss() {
                    return true;
                }
            }
            i += 1;
        }
        false
    }

    /// Starts the exit animation of every live notice.
    pub fn dismiss_all(&mut self) {
        let mut i = 0;
        while i < self.count {
            unsafe {
                let _ = self.notices.get_unchecked_mut(i).dismiss();
            }
            i += 1;
        }
    }

    fn card_rect(&self, gfx: &Gfx, cfg: &Config, index: usize) -> Option<Rect> {
        if index >= self.count {
            return None;
        }
        let width = card_width(cfg);
        let x = (CANVAS_W - width) / 2;
        let mut offset = 0i32;
        let mut i = 0usize;
        let mut target = Rect { x, y: 0, w: width, h: 0 };
        while i <= index {
            let notice = unsafe { self.notices.get_unchecked(i) };
            let metrics = measure_card(gfx, cfg, notice);
            if i == index {
                let y = match cfg.placement {
                    Placement::Top => cfg.margin + offset,
                    Placement::Bottom => CANVAS_H - cfg.margin - metrics.height - offset,
                };
                target.y = y;
                target.h = metrics.height;
            }
            offset += metrics.height + cfg.gap;
            i += 1;
        }
        Some(target)
    }

    /// Handles a touch at `(x, y)`: the top-most card under the point starts
    /// its exit animation and its id is returned. Cards already leaving keep
    /// the tap for themselves (returns `None` so nothing behind is dismissed).
    pub fn tap(&mut self, gfx: &Gfx, cfg: &Config, x: i32, y: i32) -> Option<u32> {
        let mut i = self.count;
        while i > 0 {
            i -= 1;
            let rect = match self.card_rect(gfx, cfg, i) {
                Some(rect) => rect,
                None => continue,
            };
            if x >= rect.x && x < rect.x + rect.w && y >= rect.y && y < rect.y + rect.h {
                let id = unsafe { self.notices.get_unchecked(i).id };
                if self.dismiss(id) {
                    return Some(id);
                }
                return None;
            }
        }
        None
    }

    /// Draws the whole stack. Call after the page content so cards paint on
    /// top of it.
    pub fn draw(&self, gfx: &Gfx, cfg: &Config) {
        let width = card_width(cfg);
        let x = (CANVAS_W - width) / 2;
        let mut offset = 0i32;
        let mut i = 0usize;
        while i < self.count {
            let notice = unsafe { self.notices.get_unchecked(i) };
            let metrics = measure_card(gfx, cfg, notice);
            let y_final = match cfg.placement {
                Placement::Top => cfg.margin + offset,
                Placement::Bottom => CANVAS_H - cfg.margin - metrics.height - offset,
            };
            offset += metrics.height + cfg.gap;
            let dy = slide_offset(notice, cfg, metrics.height);
            draw_card(gfx, cfg, notice, x, y_final + dy, &metrics);
            i += 1;
        }
    }
}

impl Default for NoticeCenter {
    fn default() -> Self {
        Self::new()
    }
}

// ----------------------------------------------------------------- layout

struct Wrapped<'a> {
    lines: [&'a str; MAX_LINES],
    count: usize,
}

/// ASCII whitespace between words. Checking bytes (instead of
/// `char::is_whitespace`) keeps core's Unicode tables out of the module,
/// which has no libc to resolve them.
fn is_space(b: u8) -> bool {
    b == b' ' || b == b'\t' || b == b'\r' || b == 0x0B || b == 0x0C
}

/// Greedy word wrap with explicit `\n` breaks. Words wider than `max_width`
/// are split on character boundaries; at most `max_lines` lines are kept.
fn wrap_body<'a>(
    gfx: &Gfx,
    text: &'a str,
    size_px: u32,
    bold: bool,
    max_width: i32,
    max_lines: usize,
) -> Wrapped<'a> {
    let mut out = Wrapped { lines: [""; MAX_LINES], count: 0 };
    let limit = if max_lines > MAX_LINES { MAX_LINES } else { max_lines };
    if limit == 0 || max_width <= 0 || text.is_empty() {
        return out;
    }
    let all = text.as_bytes();
    let mut para_start = 0usize;
    let mut para_end = 0usize;
    loop {
        while para_end < all.len() {
            let c = unsafe { *all.get_unchecked(para_end) };
            if c == b'\n' {
                break;
            }
            para_end += 1;
        }
        if out.count >= limit {
            break;
        }
        if para_end > para_start {
            let para = unsafe { sub(text, para_start, para_end) };
            let bytes = para.as_bytes();
            let mut line_start: Option<usize> = None;
            let mut line_end = 0usize;
            let mut cursor = 0usize;
            while cursor < bytes.len() {
                if out.count >= limit {
                    break;
                }
                // Skip ASCII separators; a separator byte is always a char
                // boundary, so the word span below stays valid UTF-8.
                let b = unsafe { *bytes.get_unchecked(cursor) };
                if is_space(b) {
                    cursor += 1;
                    continue;
                }
                let ws = cursor;
                while cursor < bytes.len() {
                    let b = unsafe { *bytes.get_unchecked(cursor) };
                    if is_space(b) {
                        break;
                    }
                    cursor += 1;
                }
                let we = cursor;
                let word = unsafe { sub(para, ws, we) };
                if let Some(s) = line_start {
                    let candidate = unsafe { sub(para, s, we) };
                    if gfx.text_width(candidate, size_px, bold) <= max_width {
                        line_end = we;
                        continue;
                    }
                    unsafe {
                        *out.lines.get_unchecked_mut(out.count) = sub(para, s, line_end);
                    }
                    out.count += 1;
                    if out.count >= limit {
                        return out;
                    }
                    line_start = None;
                }
                if gfx.text_width(word, size_px, bold) <= max_width {
                    line_start = Some(ws);
                    line_end = we;
                    continue;
                }
                // A single word wider than the line: break it by characters.
                let mut wpos = ws;
                while wpos < we {
                    if out.count >= limit {
                        return out;
                    }
                    let mut fit = wpos;
                    let tail = unsafe { sub(para, wpos, we) };
                    for (off, ch) in tail.char_indices() {
                        let cend = wpos + off + ch.len_utf8();
                        let candidate = unsafe { sub(para, wpos, cend) };
                        if gfx.text_width(candidate, size_px, bold) <= max_width {
                            fit = cend;
                        } else {
                            break;
                        }
                    }
                    if fit == wpos {
                        // Not even one character fits: place one anyway and move
                        // on so the loop always makes progress.
                        fit = match tail.chars().next() {
                            Some(ch) => wpos + ch.len_utf8(),
                            None => break,
                        };
                    }
                    if fit >= we {
                        line_start = Some(wpos);
                        line_end = we;
                        wpos = we;
                    } else {
                        unsafe {
                            *out.lines.get_unchecked_mut(out.count) = sub(para, wpos, fit);
                        }
                        out.count += 1;
                        wpos = fit;
                        line_start = None;
                    }
                }
            }
            if let Some(s) = line_start {
                if out.count < limit && line_end > s {
                    unsafe {
                        *out.lines.get_unchecked_mut(out.count) = sub(para, s, line_end);
                    }
                    out.count += 1;
                }
            }
        }
        if para_end >= all.len() {
            break;
        }
        para_start = para_end + 1;
        para_end = para_start;
    }
    out
}

fn card_width(cfg: &Config) -> i32 {
    if cfg.width > CANVAS_W - 8 {
        CANVAS_W - 8
    } else if cfg.width < 120 {
        120
    } else {
        cfg.width
    }
}

struct CardMetrics<'a> {
    width: i32,
    height: i32,
    wrapped: Wrapped<'a>,
}

fn measure_card<'a>(gfx: &Gfx, cfg: &Config, notice: &'a Notice) -> CardMetrics<'a> {
    let width = card_width(cfg);
    let x = (CANVAS_W - width) / 2;
    let text_left = x + PAD + ICON + ICON_GAP;
    let close_x = x + width - PAD - CLOSE;
    let mut text_w = close_x - 8 - text_left;
    if text_w < 40 {
        text_w = 40;
    }
    let wrapped = wrap_body(gfx, notice.body(), cfg.body_size, false, text_w, cfg.max_lines);
    let content_h = cfg.title_line_h + (wrapped.count as i32) * cfg.body_line_h;
    let mut height = PAD * 2 + content_h;
    if height < MIN_CARD_H {
        height = MIN_CARD_H;
    }
    CardMetrics { width, height, wrapped }
}

fn slide_offset(notice: &Notice, cfg: &Config, height: i32) -> i32 {
    let hidden = height + cfg.margin + 24;
    let sign = match cfg.placement {
        Placement::Top => -1,
        Placement::Bottom => 1,
    };
    match notice.phase {
        Phase::Entering => {
            let eased = ease_out(ratio_255(notice.phase_ms, ENTER_MS)) as i32;
            sign * hidden * (255 - eased) / 255
        }
        Phase::Showing => 0,
        Phase::Leaving => {
            let eased = ease_in(ratio_255(notice.phase_ms, EXIT_MS)) as i32;
            sign * hidden * eased / 255
        }
    }
}

// ------------------------------------------------------------------- paint

fn draw_icon(gfx: &Gfx, kind: Kind, cx: i32, cy: i32, ink: u16) {
    match kind {
        Kind::Info => {
            gfx.circle(cx, cy - 8, 3, ink);
            gfx.line(cx, cy - 2, cx, cy + 9, 5, ink);
        }
        Kind::Success => {
            gfx.line(cx - 9, cy - 1, cx - 3, cy + 6, 4, ink);
            gfx.line(cx - 3, cy + 6, cx + 9, cy - 7, 4, ink);
        }
        Kind::Warning => {
            gfx.circle(cx, cy + 9, 3, ink);
            gfx.line(cx, cy - 10, cx, cy + 3, 5, ink);
        }
        Kind::Error => {
            gfx.line(cx - 6, cy - 6, cx + 6, cy + 6, 4, ink);
            gfx.line(cx + 6, cy - 6, cx - 6, cy + 6, 4, ink);
        }
    }
}

fn draw_card(
    gfx: &Gfx,
    cfg: &Config,
    notice: &Notice,
    x: i32,
    y: i32,
    metrics: &CardMetrics,
) {
    let w = metrics.width;
    let h = metrics.height;
    let container = notice.kind.container();
    let content = notice.kind.content();
    let accent = notice.kind.accent();

    if cfg.shadow > 0 {
        unsafe {
            let _ = gfx
                .api
                .draw_elevation(x, y, w, h, cfg.corner, cfg.shadow);
        }
    }
    gfx.rect(x, y, w, h, cfg.corner, container);

    // Icon badge: accent disc with a white glyph.
    let ix = x + PAD + ICON / 2;
    let iy = y + (h - ICON) / 2 + ICON / 2;
    gfx.circle(ix, iy, ICON / 2, accent);
    draw_icon(gfx, notice.kind, ix, iy, palette::ON_PRIMARY);

    // Title and wrapped body, left aligned next to the badge.
    let tx = x + PAD + ICON + ICON_GAP;
    gfx.text(tx, y + PAD, notice.title(), cfg.title_size, true, content, container);
    let body_colour = blend(container, content, 82, 100);
    let mut by = y + PAD + cfg.title_line_h;
    let mut line_i = 0usize;
    while line_i < metrics.wrapped.count {
        let line = unsafe { *metrics.wrapped.lines.get_unchecked(line_i) };
        gfx.text(tx, by, line, cfg.body_size, false, body_colour, container);
        by += cfg.body_line_h;
        line_i += 1;
    }

    // Close button: soft tinted disc with a cross.
    let cx = x + w - PAD - CLOSE + CLOSE / 2;
    let cy = y + (h - CLOSE) / 2 + CLOSE / 2;
    gfx.circle(cx, cy, CLOSE / 2, blend(container, content, 10, 100));
    gfx.line(cx - 5, cy - 5, cx + 5, cy + 5, 3, content);
    gfx.line(cx + 5, cy - 5, cx - 5, cy + 5, 3, content);

    // Countdown bar while the notice is holding for a finite duration.
    if notice.phase == Phase::Showing && notice.duration_ms > 0 {
        let bar_x = tx;
        let bar_w = x + w - PAD - bar_x;
        let bar_y = y + h - 10;
        let track = blend(container, content, 16, 100);
        gfx.rect(bar_x, bar_y, bar_w, 4, 2, track);
        let fill = (bar_w as u64) * (notice.hold_ms as u64) / (notice.duration_ms as u64);
        if fill > 0 {
            gfx.rect(bar_x, bar_y, fill as i32, 4, 2, accent);
        }
    }
}
