//! `volume` - system volume HUD model for QEAPP native Rust apps.
//!
//! Rust counterpart of `qeaf_volume.h` in the same `.vqe` package, a port of
//! LinuxViolet's OS volume overlay (`tools/ui-kit/nova-ui.c`: `nv_volume_*`
//! and `rootfs-overlay/usr/bin/volume-set`).
//!
//! Kept from the original:
//!
//! - three streams: media (0), ring/call (1) and alarm (2), each 0..100;
//! - persisted state keys under `/opt/state`: `volume`, `volume_call`,
//!   `volume_alarm`, `volume_muted`, `dnd`, `volume_prev`, `volume_call_prev`,
//!   plus `call_active`;
//! - defaults: media 50, alarm 50, call falls back to media;
//! - volume keys 114 (down) / 115 (up): +/-10 per press, 400 ms hold delay,
//!   then 80 ms repeats; press applies to hardware, repeats persist only and
//!   the release applies once; while a call is live the keys drive the call
//!   stream, otherwise the focused stream when expanded, else media;
//! - mute saves the previous media/call levels in `volume_prev` /
//!   `volume_call_prev`, zeroes both streams and restores them on unmute;
//! - do-not-disturb saves the call level in `volume_call_prev`, zeroes the
//!   call stream and restores it when turned off;
//! - HUD timers: collapsed 1600 ms, expanded 4000 ms after every change,
//!   [`Volume::tick`] returns `true` when the app should redraw;
//! - geometry and hit-testing: collapsed pill (56x212 u) with a 48x48 u round
//!   mute button below, expanded panel (300x232 u) with three 30x156 u bars
//!   and a 52 u tall mute / do-not-disturb button row;
//! - drawing of both HUD states through [`Renderer`], with the tiny primitive
//!   glyphs (speaker, note, bell, alarm clock, moon) ported from nova-ui.
//!
//! Replaced: reading/writing files and forking `/usr/bin/volume-set` are host
//! hooks ([`Host`]); painting goes through [`Renderer`]. The library embeds no
//! font: labels are UTF-8 strings passed to [`Renderer::text`], which should
//! draw a real typeface from Google Fonts (VQEAFEngine ships Roboto, OFL).
//! Geometry is in canvas pixels; `u = min(w, h) / 360` (at least 1), matching
//! nova-ui's `vol_unit()`.
//!
//! This file is self-contained (`no_std`, no allocator, no SDK dependency):
//! copy it into a project as `src/volume.rs` (`mod volume;`).

#![allow(dead_code)]

use core::ffi::c_void;

// ---------------------------------------------------------------- streams

/// Media playback stream (default 50).
pub const STREAM_MEDIA: i32 = 0;
/// Ring / call stream (defaults to the media level).
pub const STREAM_CALL: i32 = 1;
/// Alarm preset stream (default 50).
pub const STREAM_ALARM: i32 = 2;
/// Number of streams.
pub const STREAM_COUNT: usize = 3;

// ---------------------------------------------------------------- limits

/// Lowest stream level.
pub const LEVEL_MIN: i32 = 0;
/// Highest stream level.
pub const LEVEL_MAX: i32 = 100;
/// Fallback level for media and alarm when nothing is persisted.
pub const DEFAULT_LEVEL: i32 = 50;
/// Level change of one volume key press or hold repeat.
pub const KEY_STEP: i32 = 10;

/// Delay before a held volume key starts repeating.
pub const HOLD_DELAY_MS: u32 = 400;
/// Interval between hold repeats.
pub const HOLD_REPEAT_MS: u32 = 80;
/// HUD hide timeout while collapsed.
pub const HIDE_MS: u32 = 1600;
/// HUD hide timeout while expanded.
pub const HIDE_EXPANDED_MS: u32 = 4000;

/// Linux input event code `KEY_VOLUMEDOWN`.
pub const KEY_VOLUME_DOWN: i32 = 114;
/// Linux input event code `KEY_VOLUMEUP`.
pub const KEY_VOLUME_UP: i32 = 115;

/// Button label font size in pixels (nova-ui scale 2 = 16 * 2).
pub const LABEL_SIZE: u32 = 32;
/// Height of the label line box used to centre the button text.
pub const LABEL_BOX: i32 = 32;
/// Base pixel size of the "..." expand affordance (`16 * (u - 1)`).
pub const DOTS_SIZE: u32 = 16;

// ------------------------------------------------------------ state keys

/// Persisted media level (`/opt/state/volume`).
pub const STATE_VOLUME: i32 = 0;
/// Persisted call level (`/opt/state/volume_call`).
pub const STATE_VOLUME_CALL: i32 = 1;
/// Persisted alarm level (`/opt/state/volume_alarm`).
pub const STATE_VOLUME_ALARM: i32 = 2;
/// Mute flag (`/opt/state/volume_muted`).
pub const STATE_MUTED: i32 = 3;
/// Do-not-disturb flag (`/opt/state/dnd`).
pub const STATE_DND: i32 = 4;
/// Media level saved before muting (`/opt/state/volume_prev`).
pub const STATE_PREV_MEDIA: i32 = 5;
/// Call level saved before muting or DND (`/opt/state/volume_call_prev`).
pub const STATE_PREV_CALL: i32 = 6;
/// Number of persisted state keys.
pub const STATE_COUNT: usize = 7;

/// Labels drawn through [`Renderer::text`].
pub const LABEL_MUTE: &str = "Im lặng";
/// Second button label (do-not-disturb).
pub const LABEL_DND: &str = "Không làm phiền";
/// Expand affordance under the collapsed pill.
pub const LABEL_MORE: &str = "...";

// --------------------------------------------------------------- palette

/// RGB565 from 8-bit channels.
pub const fn rgb(r: u8, g: u8, b: u8) -> u16 {
    (((r as u16 * 31 / 255) & 0x1F) << 11)
        | (((g as u16 * 63 / 255) & 0x3F) << 5)
        | ((b as u16 * 31 / 255) & 0x1F)
}

/// Colours mirrored from LinuxViolet's dark theme (`theme_dark`).
pub mod palette {
    use super::rgb;

    /// Panel surface (`NV_PANEL`).
    pub const PANEL: u16 = rgb(23, 28, 34);
    /// Raised track surface (`NV_PANEL2`).
    pub const PANEL2: u16 = rgb(32, 38, 46);
    /// Outline (`NV_BORDER`).
    pub const BORDER: u16 = rgb(44, 53, 63);
    /// Button row divider (`NV_DIVIDER`).
    pub const DIVIDER: u16 = rgb(35, 43, 52);
    /// Primary text (`NV_TEXT`).
    pub const TEXT: u16 = rgb(242, 245, 247);
    /// Secondary text / unfilled glyphs (`NV_DIM`).
    pub const DIM: u16 = rgb(167, 179, 190);
    /// Accent fill (`NV_ACCENT`).
    pub const ACCENT: u16 = rgb(43, 176, 149);
    /// Active toggle highlight (`NV_ACCENT_SOFT`).
    pub const ACCENT_SOFT: u16 = rgb(20, 53, 47);
    /// Ink on accent (`NV_ON_ACCENT`).
    pub const ON_ACCENT: u16 = rgb(3, 32, 25);
}

// ---------------------------------------------------------------- helpers

/// Clamp a level to 0..=100.
pub fn clamp_level(level: i32) -> i32 {
    if level < 0 {
        0
    } else if level > 100 {
        100
    } else {
        level
    }
}

/// State-key basename under `/opt/state`, or `""` for an invalid key.
pub fn state_name(key: i32) -> &'static str {
    match key {
        STATE_VOLUME => "volume",
        STATE_VOLUME_CALL => "volume_call",
        STATE_VOLUME_ALARM => "volume_alarm",
        STATE_MUTED => "volume_muted",
        STATE_DND => "dnd",
        STATE_PREV_MEDIA => "volume_prev",
        STATE_PREV_CALL => "volume_call_prev",
        _ => "",
    }
}

/// `volume-set` argument name of a stream (`media`, `call`, `alarm`).
pub fn stream_name(stream: i32) -> &'static str {
    if stream == STREAM_CALL {
        "call"
    } else if stream == STREAM_ALARM {
        "alarm"
    } else {
        "media"
    }
}

/// State key holding a stream's persisted level.
pub fn stream_key(stream: i32) -> i32 {
    if stream == STREAM_CALL {
        STATE_VOLUME_CALL
    } else if stream == STREAM_ALARM {
        STATE_VOLUME_ALARM
    } else {
        STATE_VOLUME
    }
}

/// Host hooks. Every function pointer may be `None`: the library then keeps
/// the state in memory and never touches hardware.
#[derive(Clone, Copy)]
pub struct Host {
    /// Opaque context passed to every callback.
    pub ctx: *mut c_void,
    /// Read a persisted key ([`STATE_VOLUME`]..[`STATE_PREV_CALL`]); return
    /// `fallback` when the file is absent.
    pub read_state: Option<unsafe fn(*mut c_void, i32, i32) -> i32>,
    /// Persist a key.
    pub write_state: Option<unsafe fn(*mut c_void, i32, i32)>,
    /// Apply a stream level, e.g. run `volume-set [call|alarm] N`.
    pub apply: Option<unsafe fn(*mut c_void, i32, i32)>,
    /// Return non-zero while a voice call is live (`/opt/state/call_active`).
    pub call_active: Option<unsafe fn(*mut c_void) -> i32>,
    /// Monotonic milliseconds (ABI v7 `now_ms` or an `on_tick` counter).
    pub now_ms: Option<unsafe fn(*mut c_void) -> u32>,
}

impl Host {
    /// Host with no callbacks: pure in-memory state.
    pub const fn none() -> Self {
        Self {
            ctx: core::ptr::null_mut(),
            read_state: None,
            write_state: None,
            apply: None,
            call_active: None,
            now_ms: None,
        }
    }
}

impl Default for Host {
    fn default() -> Self {
        Self::none()
    }
}

/// Axis-aligned canvas rectangle.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Rect {
    pub x: i32,
    pub y: i32,
    pub w: i32,
    pub h: i32,
}

impl Rect {
    /// Point-in-rectangle test (half-open on the right and bottom edges).
    pub fn contains(&self, x: i32, y: i32) -> bool {
        x >= self.x && x < self.x + self.w && y >= self.y && y < self.y + self.h
    }
}

/// HUD state machine plus the in-memory fallback store.
pub struct Volume {
    host: Host,
    level: [i32; STREAM_COUNT],
    state: [i32; STATE_COUNT],
    focus: i32,
    hold_key: i32,
    hold_stream: i32,
    next_repeat_ms: u32,
    hide_at_ms: u32,
    clock_ms: u32,
    expanded: bool,
    changed: bool,
    dragging: bool,
    shown: bool,
}

impl Volume {
    /// New volume model backed by in-memory state only.
    pub fn new() -> Self {
        Self::with_host(Host::none())
    }

    /// New volume model with host hooks.
    pub fn with_host(host: Host) -> Self {
        Self {
            host,
            level: [-1; STREAM_COUNT],
            state: [-1; STATE_COUNT],
            focus: STREAM_MEDIA,
            hold_key: 0,
            hold_stream: STREAM_MEDIA,
            next_repeat_ms: 0,
            hide_at_ms: 0,
            clock_ms: 0,
            expanded: false,
            changed: false,
            dragging: false,
            shown: false,
        }
    }

    /// Clock used when [`Host::now_ms`] is `None`: set it from `on_tick` or
    /// an input loop.
    pub fn set_clock(&mut self, now_ms: u32) {
        self.clock_ms = now_ms;
    }

    fn now(&self) -> u32 {
        match self.host.now_ms {
            Some(f) => unsafe { f(self.host.ctx) },
            None => self.clock_ms,
        }
    }

    fn mem_read(&self, key: i32, fallback: i32) -> i32 {
        if let Some(f) = self.host.read_state {
            return unsafe { f(self.host.ctx, key, fallback) };
        }
        if key >= 0 && (key as usize) < STATE_COUNT {
            let value = unsafe { *self.state.get_unchecked(key as usize) };
            if value >= 0 {
                return value;
            }
        }
        fallback
    }

    fn mem_write(&mut self, key: i32, value: i32) {
        if key >= 0 && (key as usize) < STATE_COUNT {
            unsafe {
                *self.state.get_unchecked_mut(key as usize) = value;
            }
        }
        if let Some(f) = self.host.write_state {
            unsafe { f(self.host.ctx, key, value) };
        }
    }

    fn apply(&self, stream: i32, level: i32) {
        if let Some(f) = self.host.apply {
            unsafe { f(self.host.ctx, stream, level) };
        }
    }

    /// True while a voice call is live ([`Host::call_active`]).
    pub fn call_active(&self) -> bool {
        match self.host.call_active {
            Some(f) => unsafe { f(self.host.ctx) != 0 },
            None => false,
        }
    }

    // ------------------------------------------------------------ levels

    /// Media level (: persisted `volume`, cached value, else 50).
    pub fn level(&self) -> i32 {
        let raw = self.mem_read(STATE_VOLUME, -1);
        if raw >= 0 {
            return if raw > 100 { 100 } else { raw };
        }
        let cached = unsafe { *self.level.get_unchecked(STREAM_MEDIA as usize) };
        if cached < 0 {
            DEFAULT_LEVEL
        } else {
            clamp_level(cached)
        }
    }

    /// Call level: persisted `volume_call`, cached value, else the media level.
    pub fn call_level(&self) -> i32 {
        let raw = self.mem_read(STATE_VOLUME_CALL, -1);
        if raw >= 0 {
            return if raw > 100 { 100 } else { raw };
        }
        let cached = unsafe { *self.level.get_unchecked(STREAM_CALL as usize) };
        if cached < 0 {
            self.level()
        } else {
            clamp_level(cached)
        }
    }

    /// Alarm level: persisted `volume_alarm`, cached value, else 50.
    pub fn alarm_level(&self) -> i32 {
        let raw = self.mem_read(STATE_VOLUME_ALARM, -1);
        if raw >= 0 {
            return if raw > 100 { 100 } else { raw };
        }
        let cached = unsafe { *self.level.get_unchecked(STREAM_ALARM as usize) };
        if cached < 0 {
            DEFAULT_LEVEL
        } else {
            clamp_level(cached)
        }
    }

    /// Level of any stream (unknown stream ids read media).
    pub fn stream_level(&self, stream: i32) -> i32 {
        if stream == STREAM_CALL {
            self.call_level()
        } else if stream == STREAM_ALARM {
            self.alarm_level()
        } else {
            self.level()
        }
    }

    /// Mute flag (`volume_muted`).
    pub fn muted(&self) -> bool {
        self.mem_read(STATE_MUTED, 0) != 0
    }

    /// Do-not-disturb flag (`dnd`).
    pub fn dnd(&self) -> bool {
        self.mem_read(STATE_DND, 0) != 0
    }

    // --------------------------------------------------------- mutations

    /// Persist one stream level and extend the HUD timers. Applying to
    /// hardware forks `volume-set` on the OS, so hold repeats and slider
    /// drags persist with `apply = false` and apply once on release.
    pub fn set_stream(&mut self, stream: i32, level: i32, apply: bool) {
        let stream = if stream < 0 || (stream as usize) >= STREAM_COUNT {
            STREAM_MEDIA
        } else {
            stream
        };
        let level = clamp_level(level);
        self.mem_write(stream_key(stream), level);
        unsafe {
            *self.level.get_unchecked_mut(stream as usize) = level;
        }
        self.focus = stream;
        let timeout = if self.expanded {
            HIDE_EXPANDED_MS
        } else {
            HIDE_MS
        };
        self.hide_at_ms = self.now().wrapping_add(timeout);
        self.shown = true;
        self.changed = true;
        if apply {
            self.apply(stream, level);
        }
    }

    fn move_stream(&mut self, stream: i32, delta: i32, apply: bool) -> i32 {
        let next = self.stream_level(stream) + delta;
        self.set_stream(stream, next, apply);
        self.stream_level(stream)
    }

    /// Change the media stream by `delta`, persist and apply. Returns the new
    /// media level.
    pub fn step(&mut self, delta: i32) -> i32 {
        self.move_stream(STREAM_MEDIA, delta, true)
    }

    /// Volume key press (`down = true`) or release. Codes other than
    /// [`KEY_VOLUME_DOWN`] / [`KEY_VOLUME_UP`] are ignored. While a call is
    /// live the keys drive the call stream; otherwise the focused stream when
    /// the panel is expanded, else media.
    pub fn key(&mut self, code: i32, down: bool) {
        if code != KEY_VOLUME_DOWN && code != KEY_VOLUME_UP {
            return;
        }
        if down {
            let stream = if self.call_active() {
                STREAM_CALL
            } else if self.expanded {
                self.focus
            } else {
                STREAM_MEDIA
            };
            self.hold_stream = stream;
            let delta = if code == KEY_VOLUME_UP {
                KEY_STEP
            } else {
                -KEY_STEP
            };
            self.move_stream(stream, delta, true);
            self.hold_key = code;
            self.next_repeat_ms = self.now().wrapping_add(HOLD_DELAY_MS);
        } else {
            if self.hold_key != 0 {
                let level = self.stream_level(self.hold_stream);
                self.apply(self.hold_stream, level);
            }
            self.hold_key = 0;
        }
    }

    /// Call every frame. Returns `true` when the HUD changed (the app should
    /// redraw): a hold repeat happened, the expanded panel timed out, or
    /// something else marked the state dirty.
    pub fn tick(&mut self) -> bool {
        let now = self.now();
        if self.hold_key != 0 && now >= self.next_repeat_ms {
            let delta = if self.hold_key == KEY_VOLUME_UP {
                KEY_STEP
            } else {
                -KEY_STEP
            };
            self.move_stream(self.hold_stream, delta, false);
            self.next_repeat_ms = now.wrapping_add(HOLD_REPEAT_MS);
            return true;
        }
        if self.expanded && now > self.hide_at_ms {
            self.expanded = false;
            self.changed = true;
        }
        if self.changed {
            self.changed = false;
            return true;
        }
        false
    }

    /// True while a volume key is held.
    pub fn holding(&self) -> bool {
        self.hold_key != 0
    }

    /// True while the HUD is on screen (within its hide timeout).
    pub fn active(&self) -> bool {
        self.shown && self.now() <= self.hide_at_ms
    }

    /// True when the expanded three-stream panel is shown.
    pub fn expanded(&self) -> bool {
        self.expanded
    }

    /// Stream focused by the expanded panel.
    pub fn focus(&self) -> i32 {
        self.focus
    }

    /// True while a slider drag is in progress.
    pub fn dragging(&self) -> bool {
        self.dragging
    }

    /// Toggle mute. Muting saves the previous media/call levels (`volume_prev`
    /// / `volume_call_prev`), writes `volume_muted = 1` and zeroes both
    /// streams; unmuting restores them (50 and the media level when absent).
    pub fn toggle_mute(&mut self) {
        if !self.muted() {
            let ml = self.level();
            let cl = self.call_level();
            if ml > 0 {
                self.mem_write(STATE_PREV_MEDIA, ml);
            }
            if cl > 0 {
                self.mem_write(STATE_PREV_CALL, cl);
            }
            self.mem_write(STATE_MUTED, 1);
            self.set_stream(STREAM_MEDIA, 0, false);
            self.set_stream(STREAM_CALL, 0, false);
            self.apply(STREAM_MEDIA, 0);
            self.apply(STREAM_CALL, 0);
        } else {
            let pm = self.mem_read(STATE_PREV_MEDIA, -1);
            let pc = self.mem_read(STATE_PREV_CALL, -1);
            self.mem_write(STATE_MUTED, 0);
            self.set_stream(
                STREAM_MEDIA,
                if pm >= 0 { pm } else { DEFAULT_LEVEL },
                true,
            );
            let fallback = self.level();
            self.set_stream(STREAM_CALL, if pc >= 0 { pc } else { fallback }, true);
        }
        self.changed = true;
        let timeout = if self.expanded {
            HIDE_EXPANDED_MS
        } else {
            HIDE_MS
        };
        self.hide_at_ms = self.now().wrapping_add(timeout);
        self.shown = true;
    }

    /// Toggle do-not-disturb. Turning it on saves the call level in
    /// `volume_call_prev` and zeroes the call stream; turning it off restores
    /// the saved level (or the media level when absent).
    pub fn toggle_dnd(&mut self) {
        if !self.dnd() {
            let cl = self.call_level();
            if cl > 0 {
                self.mem_write(STATE_PREV_CALL, cl);
            }
            self.mem_write(STATE_DND, 1);
            self.set_stream(STREAM_CALL, 0, true);
        } else {
            let pc = self.mem_read(STATE_PREV_CALL, -1);
            self.mem_write(STATE_DND, 0);
            let fallback = self.level();
            self.set_stream(STREAM_CALL, if pc >= 0 { pc } else { fallback }, true);
        }
        self.changed = true;
        self.hide_at_ms = self.now().wrapping_add(HIDE_EXPANDED_MS);
        self.shown = true;
    }

    /// Open the expanded panel programmatically (the pill tap reaches the
    /// same state).
    pub fn expand(&mut self) {
        self.expanded = true;
        self.hide_at_ms = self.now().wrapping_add(HIDE_EXPANDED_MS);
        self.shown = true;
        self.changed = true;
    }

    /// Tap at canvas coordinates. Returns `true` when the HUD consumed it.
    pub fn tap(&mut self, canvas_w: i32, canvas_h: i32, x: i32, y: i32) -> bool {
        if !self.active() {
            return false;
        }
        if self.expanded {
            let (card, bars, btns) = panel_rect(canvas_w, canvas_h);
            let s = hit_stream(canvas_w, canvas_h, x, y);
            if s >= 0 {
                self.dragging = true;
                let bar = unsafe { *bars.get_unchecked(s as usize) };
                self.set_stream(s, level_at(&bar, y), true);
                return true;
            }
            if btns.contains(x, y) {
                if x < btns.x + btns.w / 2 {
                    self.toggle_mute();
                } else {
                    self.toggle_dnd();
                }
                return true;
            }
            if card.contains(x, y) {
                self.hide_at_ms = self.now().wrapping_add(HIDE_EXPANDED_MS);
                return true;
            }
            self.expanded = false;
            self.hide_at_ms = self.now().wrapping_add(HIDE_MS);
            self.changed = true;
            return true;
        }
        let (pill, mute) = pill_rect(canvas_w, canvas_h);
        if mute.contains(x, y) {
            self.toggle_mute();
            return true;
        }
        if pill.contains(x, y) {
            self.expanded = true;
            self.hide_at_ms = self.now().wrapping_add(HIDE_EXPANDED_MS);
            self.changed = true;
            return true;
        }
        false
    }

    /// Slider drag in the expanded panel: persist now, apply on drop.
    /// Returns `true` when the drag was consumed.
    pub fn drag(&mut self, canvas_w: i32, canvas_h: i32, x: i32, y: i32) -> bool {
        if !self.expanded {
            return false;
        }
        let (_card, bars, _btns) = panel_rect(canvas_w, canvas_h);
        let s = hit_stream(canvas_w, canvas_h, x, y);
        if s >= 0 {
            self.dragging = true;
            let bar = unsafe { *bars.get_unchecked(s as usize) };
            self.set_stream(s, level_at(&bar, y), false);
            return true;
        }
        self.dragging
    }

    /// End a slider drag: apply the focused stream once.
    pub fn drop_drag(&mut self) {
        if self.dragging {
            let focus = self.focus;
            let level = self.stream_level(focus);
            self.apply(focus, level);
            self.dragging = false;
        }
    }

    /// Draw the HUD only while it is active: expanded panel or collapsed
    /// pill.
    pub fn draw<R: Renderer + ?Sized>(&self, canvas_w: i32, canvas_h: i32, r: &mut R) {
        if !self.active() {
            return;
        }
        if self.expanded {
            self.draw_expanded(canvas_w, canvas_h, r);
        } else {
            self.draw_collapsed(canvas_w, canvas_h, r);
        }
    }

    fn draw_collapsed<R: Renderer + ?Sized>(&self, canvas_w: i32, canvas_h: i32, r: &mut R) {
        let u = unit(canvas_w, canvas_h);
        let (pill, mute) = pill_rect(canvas_w, canvas_h);
        let cx = pill.x + pill.w / 2;
        let s = if self.call_active() {
            STREAM_CALL
        } else {
            STREAM_MEDIA
        };
        let lvl = self.stream_level(s);

        outline_rect(
            r,
            pill.x,
            pill.y,
            pill.w,
            pill.h,
            pill.w / 2,
            1,
            palette::BORDER,
            palette::PANEL,
        );

        let capr = 19 * u;
        disc(r, cx, pill.y + 40 * u, capr, palette::ACCENT);
        glyph_speaker(
            r,
            cx,
            pill.y + 40 * u,
            22 * u,
            palette::ON_ACCENT,
            lvl == 0,
        );

        let tw = 20 * u;
        let ty0 = pill.y + 68 * u;
        let ty1 = pill.y + pill.h - 52 * u;
        fill_rect(r, cx - tw / 2, ty0, tw, ty1 - ty0, tw / 2, palette::PANEL2);
        let fh = (ty1 - ty0) * lvl / 100;
        if fh > 6 * u {
            fill_rect(r, cx - tw / 2, ty1 - fh, tw, fh, tw / 2, palette::ACCENT);
        }
        let gc = if fh > 44 * u {
            palette::ON_ACCENT
        } else {
            palette::DIM
        };
        glyph_stream(r, s, cx, ty1 - 24 * u, 22 * u, gc, palette::PANEL2);

        let ds = if u > 1 { u - 1 } else { 1 };
        let dots_size = DOTS_SIZE * ds as u32;
        let dots_w = text_width(r, LABEL_MORE, dots_size);
        text(
            r,
            cx - dots_w / 2,
            pill.y + pill.h - 38 * u,
            LABEL_MORE,
            dots_size,
            palette::DIM,
        );

        let mcx = mute.x + mute.w / 2;
        let mcy = mute.y + mute.h / 2;
        let mr = mute.w / 2;
        let muted = self.muted();
        if muted {
            disc(r, mcx, mcy, mr, palette::ACCENT);
        } else {
            outline_rect(
                r,
                mute.x,
                mute.y,
                mute.w,
                mute.h,
                mr,
                1,
                palette::BORDER,
                palette::PANEL,
            );
        }
        let ink = if muted {
            palette::ON_ACCENT
        } else {
            palette::TEXT
        };
        glyph_speaker(r, mcx, mcy, 20 * u, ink, true);
    }

    fn draw_expanded<R: Renderer + ?Sized>(&self, canvas_w: i32, canvas_h: i32, r: &mut R) {
        let u = unit(canvas_w, canvas_h);
        let (card, bars, btns) = panel_rect(canvas_w, canvas_h);

        outline_rect(
            r,
            card.x,
            card.y,
            card.w,
            card.h,
            28 * u,
            1,
            palette::BORDER,
            palette::PANEL,
        );
        for s in 0..STREAM_COUNT {
            let t = unsafe { *bars.get_unchecked(s) };
            let stream = s as i32;
            let lvl = self.stream_level(stream);
            let fh = t.h * lvl / 100;
            let cx = t.x + t.w / 2;
            let gc = if fh > 44 * u {
                palette::ON_ACCENT
            } else {
                palette::DIM
            };
            let face = if fh > 44 * u {
                palette::ACCENT
            } else {
                palette::PANEL2
            };
            if stream == self.focus {
                outline_rect(
                    r,
                    t.x - 3 * u,
                    t.y - 3 * u,
                    t.w + 6 * u,
                    t.h + 6 * u,
                    t.w / 2 + 3 * u,
                    2,
                    palette::ACCENT,
                    palette::PANEL,
                );
            }
            fill_rect(r, t.x, t.y, t.w, t.h, t.w / 2, palette::PANEL2);
            if fh > 4 * u {
                fill_rect(
                    r,
                    t.x,
                    t.y + t.h - fh,
                    t.w,
                    fh,
                    t.w / 2,
                    palette::ACCENT,
                );
            }
            glyph_stream(r, stream, cx, t.y + t.h - 26 * u, 22 * u, gc, face);
        }

        outline_rect(
            r,
            btns.x,
            btns.y,
            btns.w,
            btns.h,
            btns.h / 2,
            1,
            palette::BORDER,
            palette::PANEL,
        );
        let midx = btns.x + btns.w / 2;
        fill_rect(
            r,
            midx,
            btns.y + 10 * u,
            1,
            btns.h - 20 * u,
            0,
            palette::DIVIDER,
        );
        let muted = self.muted();
        let dnd = self.dnd();
        if muted {
            fill_rect(
                r,
                btns.x + 4 * u,
                btns.y + 4 * u,
                btns.w / 2 - 8 * u,
                btns.h - 8 * u,
                btns.h / 2 - 4 * u,
                palette::ACCENT_SOFT,
            );
        }
        if dnd {
            fill_rect(
                r,
                midx + 4 * u,
                btns.y + 4 * u,
                btns.w / 2 - 8 * u,
                btns.h - 8 * u,
                btns.h / 2 - 4 * u,
                palette::ACCENT_SOFT,
            );
        }

        let ty = btns.y + (btns.h - LABEL_BOX) / 2;
        let lw = text_width(r, LABEL_MUTE, LABEL_SIZE);
        let cx = btns.x + btns.w / 4;
        let tc = if muted {
            palette::ACCENT
        } else {
            palette::TEXT
        };
        glyph_speaker(r, cx - lw / 2 - 16 * u, btns.y + btns.h / 2, 16 * u, tc, true);
        text(r, cx - lw / 2 + 18 * u, ty, LABEL_MUTE, LABEL_SIZE, tc);

        let lw = text_width(r, LABEL_DND, LABEL_SIZE);
        let cx = midx + btns.w / 4;
        let tc = if dnd {
            palette::ACCENT
        } else {
            palette::TEXT
        };
        glyph_moon(
            r,
            cx - lw / 2 - 16 * u,
            btns.y + btns.h / 2,
            16 * u,
            tc,
            palette::PANEL,
        );
        text(r, cx - lw / 2 + 18 * u, ty, LABEL_DND, LABEL_SIZE, tc);
    }
}

impl Default for Volume {
    fn default() -> Self {
        Self::new()
    }
}

/// Scale unit from the canvas size: `min(w, h) / 360`, at least 1.
pub fn unit(canvas_w: i32, canvas_h: i32) -> i32 {
    let s = if canvas_w < canvas_h {
        canvas_w
    } else {
        canvas_h
    };
    let u = s / 360;
    if u < 1 {
        1
    } else {
        u
    }
}

/// Collapsed HUD geometry: pill and the round mute button below it.
pub fn pill_rect(canvas_w: i32, canvas_h: i32) -> (Rect, Rect) {
    let u = unit(canvas_w, canvas_h);
    let pw = 56 * u;
    let ph = 212 * u;
    let x = canvas_w - pw - 12 * u;
    let total = ph + 14 * u + 48 * u;
    let mut y = (canvas_h - total) / 2;
    if y < 0 {
        y = 0;
    }
    let pill = Rect {
        x,
        y,
        w: pw,
        h: ph,
    };
    let mute = Rect {
        x: x + (pw - 48 * u) / 2,
        y: y + ph + 14 * u,
        w: 48 * u,
        h: 48 * u,
    };
    (pill, mute)
}

/// Expanded HUD geometry: card, three stream bars and the button row below.
pub fn panel_rect(canvas_w: i32, canvas_h: i32) -> (Rect, [Rect; STREAM_COUNT], Rect) {
    let u = unit(canvas_w, canvas_h);
    let cw = 300 * u;
    let ch = 232 * u;
    let x = canvas_w - cw - 12 * u;
    let mut y = (canvas_h - ch - 64 * u) / 2;
    if y < 0 {
        y = 0;
    }
    let card = Rect {
        x,
        y,
        w: cw,
        h: ch,
    };
    let slot = (cw - 4 * 16 * u) / 3;
    let mut bars = [Rect {
        x: 0,
        y: 0,
        w: 0,
        h: 0,
    }; STREAM_COUNT];
    for i in 0..STREAM_COUNT {
        let w = 30 * u;
        let h = 156 * u;
        let bx = x + 16 * u + (i as i32) * (slot + 16 * u) + (slot - w) / 2;
        let by = y + 22 * u;
        unsafe {
            *bars.get_unchecked_mut(i) = Rect {
                x: bx,
                y: by,
                w,
                h,
            };
        }
    }
    let btns = Rect {
        x,
        y: y + ch + 12 * u,
        w: cw,
        h: 52 * u,
    };
    (card, bars, btns)
}

/// Level (0..=100) for a bar at vertical position `y`.
pub fn level_at(track: &Rect, y: i32) -> i32 {
    if track.h <= 0 {
        return 0;
    }
    let v = (track.y + track.h - y) * 100 / track.h;
    if v < 0 {
        0
    } else if v > 100 {
        100
    } else {
        v
    }
}

/// Stream whose (padded) bar contains the point, or -1.
pub fn hit_stream(canvas_w: i32, canvas_h: i32, x: i32, y: i32) -> i32 {
    let u = unit(canvas_w, canvas_h);
    let (_card, bars, _btns) = panel_rect(canvas_w, canvas_h);
    for s in 0..STREAM_COUNT {
        let b = unsafe { *bars.get_unchecked(s) };
        let t = Rect {
            x: b.x - 8 * u,
            y: b.y - 6 * u,
            w: b.w + 16 * u,
            h: b.h + 12 * u,
        };
        if t.contains(x, y) {
            return s as i32;
        }
    }
    -1
}

// ---------------------------------------------------------------- drawing

/// Drawing adapter supplied by the app. `rect` draws a filled rounded
/// rectangle (radius is already clamped to half the smaller side); `text`
/// draws at the top-left of the line box in pixel size; `text_width` is the
/// advance width (default 0 when not implemented).
pub trait Renderer {
    /// Filled rounded rectangle; radius 0 draws a plain rectangle.
    fn rect(&mut self, x: i32, y: i32, w: i32, h: i32, radius: i32, colour: u16);
    /// Text at the top-left of the line box; `size` is the font size in px.
    fn text(&mut self, x: i32, y: i32, text: &str, size: u32, colour: u16);
    /// Advance width in pixels; the default 0 centres icons around the button.
    fn text_width(&mut self, _text: &str, _size: u32) -> i32 {
        0
    }
}

fn fill_rect<R: Renderer + ?Sized>(
    r: &mut R,
    x: i32,
    y: i32,
    w: i32,
    h: i32,
    mut radius: i32,
    colour: u16,
) {
    if w <= 0 || h <= 0 {
        return;
    }
    if radius < 0 {
        radius = 0;
    }
    if radius * 2 > w {
        radius = w / 2;
    }
    if radius * 2 > h {
        radius = h / 2;
    }
    r.rect(x, y, w, h, radius, colour);
}

/// Outline without alpha: outer rect in the border colour, inset fill in the
/// surface colour behind it (QEAF canvas is RGB565 with no alpha channel).
fn outline_rect<R: Renderer + ?Sized>(
    r: &mut R,
    x: i32,
    y: i32,
    w: i32,
    h: i32,
    mut radius: i32,
    t: i32,
    colour: u16,
    fill: u16,
) {
    if t <= 0 || w <= 0 || h <= 0 {
        return;
    }
    if radius < 0 {
        radius = 0;
    }
    if radius * 2 > w {
        radius = w / 2;
    }
    if radius * 2 > h {
        radius = h / 2;
    }
    fill_rect(r, x, y, w, h, radius, colour);
    let iw = w - 2 * t;
    let ih = h - 2 * t;
    if iw <= 0 || ih <= 0 {
        return;
    }
    let ir = if radius - t < 0 { 0 } else { radius - t };
    fill_rect(r, x + t, y + t, iw, ih, ir, fill);
}

fn disc<R: Renderer + ?Sized>(r: &mut R, cx: i32, cy: i32, radius: i32, colour: u16) {
    if radius <= 0 {
        return;
    }
    fill_rect(
        r,
        cx - radius,
        cy - radius,
        2 * radius,
        2 * radius,
        radius,
        colour,
    );
}

/// Thick segment stamped with `t x t` rects along a Bresenham line, like
/// nova-ui's `vol_line()`.
fn line<R: Renderer + ?Sized>(
    r: &mut R,
    mut x0: i32,
    mut y0: i32,
    x1: i32,
    y1: i32,
    colour: u16,
    mut t: i32,
) {
    let dx = if x1 > x0 { x1 - x0 } else { x0 - x1 };
    let sx = if x0 < x1 { 1 } else { -1 };
    let dy = if y1 > y0 { y0 - y1 } else { y1 - y0 };
    let sy = if y0 < y1 { 1 } else { -1 };
    let mut err = dx + dy;
    if t < 1 {
        t = 1;
    }
    loop {
        fill_rect(r, x0 - t / 2, y0 - t / 2, t, t, 0, colour);
        if x0 == x1 && y0 == y1 {
            break;
        }
        let e2 = 2 * err;
        if e2 >= dy {
            err += dy;
            x0 += sx;
        }
        if e2 <= dx {
            err += dx;
            y0 += sy;
        }
    }
}

fn text<R: Renderer + ?Sized>(r: &mut R, x: i32, y: i32, s: &str, size: u32, colour: u16) {
    r.text(x, y, s, size, colour);
}

fn text_width<R: Renderer + ?Sized>(r: &mut R, s: &str, size: u32) -> i32 {
    r.text_width(s, size)
}

fn glyph_speaker<R: Renderer + ?Sized>(
    r: &mut R,
    cx: i32,
    cy: i32,
    s: i32,
    colour: u16,
    muted: bool,
) {
    fill_rect(
        r,
        cx - s * 55 / 100,
        cy - s * 20 / 100,
        s * 26 / 100,
        s * 40 / 100,
        s * 8 / 100,
        colour,
    );
    for i in 0..10 {
        let yy = cy - s * 46 / 100 + i * s * 9 / 100;
        let k = if i < 5 { i } else { 9 - i };
        let wdt = s * (18 + k * 4) / 100;
        fill_rect(
            r,
            cx - s * 29 / 100,
            yy,
            wdt + 1,
            s * 9 / 100 + 1,
            0,
            colour,
        );
    }
    if muted {
        line(
            r,
            cx + s * 34 / 100,
            cy - s * 48 / 100,
            cx + s * 78 / 100,
            cy + s * 48 / 100,
            colour,
            s * 10 / 100 + 1,
        );
    } else {
        line(
            r,
            cx + s * 40 / 100,
            cy - s * 30 / 100,
            cx + s * 62 / 100,
            cy,
            colour,
            s * 9 / 100 + 1,
        );
        line(
            r,
            cx + s * 40 / 100,
            cy + s * 30 / 100,
            cx + s * 62 / 100,
            cy,
            colour,
            s * 9 / 100 + 1,
        );
    }
}

fn glyph_note<R: Renderer + ?Sized>(r: &mut R, cx: i32, cy: i32, s: i32, colour: u16) {
    fill_rect(
        r,
        cx + s * 8 / 100,
        cy - s * 56 / 100,
        s * 15 / 100,
        s * 84 / 100,
        s * 6 / 100,
        colour,
    );
    fill_rect(
        r,
        cx - s * 44 / 100,
        cy + s * 10 / 100,
        s * 54 / 100,
        s * 36 / 100,
        s * 17 / 100,
        colour,
    );
    line(
        r,
        cx + s * 10 / 100,
        cy - s * 56 / 100,
        cx + s * 50 / 100,
        cy - s * 36 / 100,
        colour,
        s * 15 / 100,
    );
}

fn glyph_bell<R: Renderer + ?Sized>(r: &mut R, cx: i32, cy: i32, s: i32, colour: u16) {
    for i in 0..8 {
        let yy = cy - s * 52 / 100 + i * s * 11 / 100;
        let wdt = s * (30 + i * 8) / 100;
        fill_rect(
            r,
            cx - wdt / 2,
            yy,
            wdt,
            s * 12 / 100,
            s * 5 / 100,
            colour,
        );
    }
    fill_rect(
        r,
        cx - s * 52 / 100,
        cy + s * 36 / 100,
        s * 104 / 100,
        s * 15 / 100,
        s * 7 / 100,
        colour,
    );
    disc(r, cx, cy + s * 62 / 100, s * 11 / 100, colour);
}

fn glyph_alarm<R: Renderer + ?Sized>(
    r: &mut R,
    cx: i32,
    cy: i32,
    s: i32,
    colour: u16,
    face: u16,
) {
    disc(r, cx - s * 40 / 100, cy - s * 44 / 100, s * 15 / 100, colour);
    disc(r, cx + s * 40 / 100, cy - s * 44 / 100, s * 15 / 100, colour);
    disc(r, cx, cy, s * 42 / 100, colour);
    disc(r, cx, cy, s * 32 / 100, face);
    line(r, cx, cy, cx, cy - s * 22 / 100, colour, s * 8 / 100 + 1);
    line(
        r,
        cx,
        cy,
        cx + s * 16 / 100,
        cy + s * 10 / 100,
        colour,
        s * 8 / 100 + 1,
    );
}

fn glyph_moon<R: Renderer + ?Sized>(
    r: &mut R,
    cx: i32,
    cy: i32,
    s: i32,
    colour: u16,
    bg: u16,
) {
    disc(r, cx, cy, s * 40 / 100, colour);
    disc(r, cx + s * 18 / 100, cy - s * 10 / 100, s * 34 / 100, bg);
}

fn glyph_stream<R: Renderer + ?Sized>(
    r: &mut R,
    stream: i32,
    cx: i32,
    cy: i32,
    s: i32,
    colour: u16,
    face: u16,
) {
    if stream == STREAM_CALL {
        glyph_bell(r, cx, cy, s, colour);
    } else if stream == STREAM_ALARM {
        glyph_alarm(r, cx, cy, s, colour, face);
    } else {
        glyph_note(r, cx, cy, s, colour);
    }
}
