//! `design_materials` - design tokens and UI component primitives for QEAPP
//! native Rust apps (ABI v6+).
//!
//! Derived from the reference sheets in the design-materials collection:
//! typography hierarchy, button styles/states/sizes, FAB sizes, search bar,
//! bottom navigation (with optional raised center FAB), chat rows, radios,
//! toggles, segmented controls, progress indicators, snackbars, destructive
//! dialogs, chips/badges, pagination and soft neumorphic surfaces.
//!
//! Font rule (2026-12-20): no bitmap/pixel font is embedded or drawn here.
//! Text goes through `TextHook` (for example `org.vqeafengine.fonts` or
//! VQGraphies rendering Roboto/Inter); without a hook the runtime's
//! `draw_text_ex` fallback is used. Apply the OS font scale once at startup:
//! `TypeScale::scaled(qeaf_font_scale_percent)` (85..150 on LinuxViolet).
//!
//! The canvas is RGB565 with no alpha; translucent layers are integer blends
//! against the surface painted underneath. All state is caller-owned and
//! fixed-capacity; no allocator, float, thread or libc.
//!
//! This file is the Rust counterpart of `qeaf_design_materials.h` in the same
//! .vqe package.

use core::ffi::c_void;

use crate::qeapp_sdk::api::{ApiV6, Rect, TEXT_WEIGHT_BOLD, TEXT_WEIGHT_REGULAR};

/// Library API version, matching `QEAF_DESIGN_MATERIALS_VERSION`.
pub const VERSION: u32 = 1;
/// QEAF canvas width in app coordinates.
pub const CANVAS_W: i32 = 720;
/// QEAF canvas height in app coordinates.
pub const CANVAS_H: i32 = 1560;
/// Minimum touch target (44 dp at the 2x QEAF canvas).
pub const TOUCH_MIN: i32 = 88;

/// 4/8 spacing scale from the reference style guides.
pub const SPACE_1: i32 = 4;
pub const SPACE_2: i32 = 8;
pub const SPACE_3: i32 = 12;
pub const SPACE_4: i32 = 16;
pub const SPACE_5: i32 = 24;
pub const SPACE_6: i32 = 32;
pub const SPACE_7: i32 = 48;
pub const SPACE_8: i32 = 64;

pub const RADIUS_SM: i32 = 12;
pub const RADIUS_MD: i32 = 20;
pub const RADIUS_LG: i32 = 32;

/// RGB565 from 8-bit channels (same maths as `QEAF_DM_RGB565`).
pub const fn rgb(r: u8, g: u8, b: u8) -> u16 {
    ((((r as u16) * 31 / 255) & 0x1F) << 11)
        | ((((g as u16) * 63 / 255) & 0x3F) << 5)
        | (((b as u16) * 31 / 255) & 0x1F)
}

/// Semantic palette matching `qeaf_dm_theme_light` / `_dark` / `_neutral`.
pub mod palette {
    use super::rgb;

    pub const BACKGROUND: u16 = rgb(247, 248, 252);
    pub const SURFACE: u16 = rgb(255, 255, 255);
    pub const SURFACE_ALT: u16 = rgb(241, 243, 248);
    pub const SURFACE_INVERSE: u16 = rgb(28, 29, 33);
    pub const TEXT: u16 = rgb(20, 22, 26);
    pub const TEXT_MUTED: u16 = rgb(95, 102, 115);
    pub const TEXT_INVERSE: u16 = rgb(255, 255, 255);
    pub const OUTLINE: u16 = rgb(217, 222, 232);
    pub const PRIMARY: u16 = rgb(92, 43, 224);
    pub const ON_PRIMARY: u16 = rgb(255, 255, 255);
    pub const PRIMARY_SOFT: u16 = rgb(237, 230, 255);
    pub const PRIMARY_DARK: u16 = rgb(69, 27, 184);
    pub const INFO: u16 = rgb(37, 99, 235);
    pub const INFO_SOFT: u16 = rgb(219, 234, 254);
    pub const SUCCESS: u16 = rgb(22, 163, 74);
    pub const SUCCESS_SOFT: u16 = rgb(220, 252, 231);
    pub const WARNING: u16 = rgb(202, 138, 4);
    pub const WARNING_SOFT: u16 = rgb(254, 243, 199);
    pub const ERROR: u16 = rgb(220, 38, 38);
    pub const ERROR_SOFT: u16 = rgb(254, 226, 226);
    pub const HIGHLIGHT: u16 = rgb(255, 255, 255);
    pub const SHADOW: u16 = rgb(201, 206, 216);
}

/// Type ramp: display/headline/title/body/label/caption/micro.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct TypeScale {
    pub display: u32,
    pub headline: u32,
    pub title: u32,
    pub body: u32,
    pub label: u32,
    pub caption: u32,
    pub micro: u32,
}

impl TypeScale {
    /// Reference scale at 100% for the 720x1560 canvas.
    pub const fn default() -> Self {
        Self {
            display: 64,
            headline: 48,
            title: 32,
            body: 28,
            label: 32,
            caption: 24,
            micro: 20,
        }
    }

    /// Applies a font-scale percentage (clamped 50..200; LinuxViolet QEAF
    /// passes 85..150 from `qeaf_font_scale_percent`).
    pub fn scaled(percent: i32) -> Self {
        let p = percent.max(50).min(200);
        let s = |v: u32| -> u32 {
            let x = ((v as i64) * (p as i64) + 50) / 100;
            if x < 1 { 1 } else { x as u32 }
        };
        Self {
            display: s(64),
            headline: s(48),
            title: s(32),
            body: s(28),
            label: s(32),
            caption: s(24),
            micro: s(20),
        }
    }
}

/// Semantic colour theme.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Theme {
    pub background: u16,
    pub surface: u16,
    pub surface_alt: u16,
    pub surface_inverse: u16,
    pub text: u16,
    pub text_muted: u16,
    pub text_inverse: u16,
    pub outline: u16,
    pub primary: u16,
    pub on_primary: u16,
    pub primary_soft: u16,
    pub primary_dark: u16,
    pub info: u16,
    pub info_soft: u16,
    pub success: u16,
    pub success_soft: u16,
    pub warning: u16,
    pub warning_soft: u16,
    pub error: u16,
    pub error_soft: u16,
    pub highlight: u16,
    pub shadow: u16,
    pub dark: bool,
}

impl Theme {
    pub const fn light() -> Self {
        Self {
            background: palette::BACKGROUND,
            surface: palette::SURFACE,
            surface_alt: palette::SURFACE_ALT,
            surface_inverse: palette::SURFACE_INVERSE,
            text: palette::TEXT,
            text_muted: palette::TEXT_MUTED,
            text_inverse: palette::TEXT_INVERSE,
            outline: palette::OUTLINE,
            primary: palette::PRIMARY,
            on_primary: palette::ON_PRIMARY,
            primary_soft: palette::PRIMARY_SOFT,
            primary_dark: palette::PRIMARY_DARK,
            info: palette::INFO,
            info_soft: palette::INFO_SOFT,
            success: palette::SUCCESS,
            success_soft: palette::SUCCESS_SOFT,
            warning: palette::WARNING,
            warning_soft: palette::WARNING_SOFT,
            error: palette::ERROR,
            error_soft: palette::ERROR_SOFT,
            highlight: palette::HIGHLIGHT,
            shadow: palette::SHADOW,
            dark: false,
        }
    }

    pub const fn dark() -> Self {
        Self {
            background: rgb(16, 17, 20),
            surface: rgb(27, 28, 32),
            surface_alt: rgb(38, 40, 46),
            surface_inverse: rgb(245, 246, 250),
            text: rgb(244, 246, 250),
            text_muted: rgb(167, 172, 184),
            text_inverse: rgb(20, 22, 26),
            outline: rgb(58, 61, 70),
            primary: rgb(155, 135, 255),
            on_primary: rgb(20, 15, 40),
            primary_soft: rgb(46, 37, 88),
            primary_dark: rgb(120, 99, 232),
            info: rgb(96, 165, 250),
            info_soft: rgb(30, 58, 108),
            success: rgb(74, 222, 128),
            success_soft: rgb(22, 74, 44),
            warning: rgb(251, 191, 36),
            warning_soft: rgb(84, 62, 14),
            error: rgb(248, 113, 113),
            error_soft: rgb(94, 30, 30),
            highlight: rgb(52, 55, 63),
            shadow: rgb(8, 9, 11),
            dark: true,
        }
    }

    pub const fn neutral() -> Self {
        Self {
            background: rgb(233, 235, 239),
            surface: rgb(238, 240, 244),
            surface_alt: rgb(226, 229, 234),
            surface_inverse: rgb(24, 25, 29),
            text: rgb(29, 31, 35),
            text_muted: rgb(107, 114, 128),
            text_inverse: rgb(255, 255, 255),
            outline: rgb(210, 214, 221),
            primary: palette::PRIMARY,
            on_primary: palette::ON_PRIMARY,
            primary_soft: palette::PRIMARY_SOFT,
            primary_dark: palette::PRIMARY_DARK,
            info: palette::INFO,
            info_soft: palette::INFO_SOFT,
            success: palette::SUCCESS,
            success_soft: palette::SUCCESS_SOFT,
            warning: palette::WARNING,
            warning_soft: palette::WARNING_SOFT,
            error: palette::ERROR,
            error_soft: palette::ERROR_SOFT,
            highlight: palette::HIGHLIGHT,
            shadow: rgb(195, 200, 209),
            dark: false,
        }
    }
}

fn expand5(v: u16) -> i32 {
    let x = v as i32;
    (x << 3) | (x >> 2)
}

fn expand6(v: u16) -> i32 {
    let x = v as i32;
    (x << 2) | (x >> 4)
}

/// Linear blend `a -> b` by `num/den`, integer only.
pub fn blend(a: u16, b: u16, num: u32, den: u32) -> u16 {
    if den == 0 {
        return a;
    }
    let n = if num > den { den } else { num } as i32;
    let ar = expand5((a >> 11) & 0x1F);
    let ag = expand6((a >> 5) & 0x3F);
    let ab = expand5(a & 0x1F);
    let br = expand5((b >> 11) & 0x1F);
    let bg = expand6((b >> 5) & 0x3F);
    let bb = expand5(b & 0x1F);
    let r = ar + (br - ar) * n / (den as i32);
    let g = ag + (bg - ag) * n / (den as i32);
    let b2 = ab + (bb - ab) * n / (den as i32);
    rgb(
        r.max(0).min(255) as u8,
        g.max(0).min(255) as u8,
        b2.max(0).min(255) as u8,
    )
}

pub fn darken(c: u16, pct: u32) -> u16 {
    blend(c, 0, pct, 100)
}

pub fn lighten(c: u16, pct: u32) -> u16 {
    blend(c, 0xFFFF, pct, 100)
}

/// Text renderer hook, same contract as `qeaf_dm_text_t` in the C header.
#[derive(Clone, Copy)]
pub struct TextHook {
    pub draw: unsafe fn(*mut c_void, i32, i32, &str, u32, bool, u16, u16) -> i32,
    pub measure: Option<unsafe fn(*mut c_void, &str, u32, bool) -> i32>,
    pub ctx: *mut c_void,
}

/// Drawing wrapper over ABI v6 calls plus the optional outline-text hook.
pub struct Gfx<'a> {
    pub api: &'a ApiV6,
    hook: Option<TextHook>,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Icon {
    None,
    Plus,
    Minus,
    Check,
    Close,
    ArrowRight,
    ArrowLeft,
    ChevronDown,
    ChevronRight,
    Search,
    Menu,
    Grid,
    More,
    Info,
    Warning,
    Error,
    Success,
    Mic,
    Home,
    User,
    Play,
    Refresh,
}

impl<'a> Gfx<'a> {
    pub fn new(api: &'a ApiV6) -> Self {
        Self { api, hook: None }
    }

    pub fn with_text(api: &'a ApiV6, hook: TextHook) -> Self {
        Self {
            api,
            hook: Some(hook),
        }
    }

    pub fn rect(&self, x: i32, y: i32, w: i32, h: i32, radius: i32, colour: u16) {
        if w <= 0 || h <= 0 {
            return;
        }
        let r = radius.max(0).min(w / 2).min(h / 2);
        unsafe {
            let _ = self.api.fill_rounded_rect(x, y, w, h, r, colour);
        }
    }

    pub fn circle(&self, cx: i32, cy: i32, r: i32, colour: u16) {
        if r > 0 {
            self.rect(cx - r, cy - r, r * 2, r * 2, r, colour);
        }
    }

    pub fn ring(&self, cx: i32, cy: i32, r: i32, thickness: i32, colour: u16, under: u16) {
        if r <= 1 || thickness <= 0 {
            return;
        }
        self.circle(cx, cy, r, colour);
        if r - thickness > 0 {
            self.circle(cx, cy, r - thickness, under);
        }
    }

    pub fn elevation(&self, x: i32, y: i32, w: i32, h: i32, radius: i32, level: u32) {
        if level == 0 {
            return;
        }
        unsafe {
            let _ = self.api.draw_elevation(x, y, w, h, radius, level);
        }
    }

    pub fn line(&self, x0: i32, y0: i32, x1: i32, y1: i32, thickness: i32, colour: u16) {
        let dx = (x1 - x0).abs();
        let dy = (y1 - y0).abs();
        let dist = dx.max(dy);
        let r = (thickness / 2).max(1);
        if dist == 0 {
            self.circle(x0, y0, r, colour);
            return;
        }
        let steps = (dist / 2).max(1);
        let mut i = 0;
        while i <= steps {
            self.circle(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, r, colour);
            i += 1;
        }
    }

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
                .map(|m| m.width)
                .unwrap_or(0)
        }
    }

    /// Top y for the text renderer so the visual cap-height box is centred on
    /// `center_y`. Outline hooks follow the org.vqeafengine.fonts metrics
    /// (baseline 1.19*size, cap 0.70*size); the runtime fallback draws a
    /// size_px-tall cell starting at y.
    pub fn text_top_center(&self, size_px: u32, center_y: i32) -> i32 {
        if self.hook.is_some() {
            let s = size_px as i64;
            let baseline = ((s * 119 + 50) / 100) as i32;
            let cap = ((s * 70 + 50) / 100) as i32;
            center_y - baseline + cap / 2
        } else {
            center_y - size_px as i32 / 2
        }
    }

    pub fn text_center(
        &self,
        x: i32,
        y: i32,
        w: i32,
        h: i32,
        text: &str,
        size_px: u32,
        bold: bool,
        fg: u16,
        bg: u16,
    ) {
        if text.is_empty() {
            return;
        }
        let tw = self.text_width(text, size_px, bold);
        self.text(
            x + (w - tw) / 2,
            self.text_top_center(size_px, y + h / 2),
            text,
            size_px,
            bold,
            fg,
            bg,
        );
    }

    pub fn text_left_center(
        &self,
        x: i32,
        y: i32,
        h: i32,
        text: &str,
        size_px: u32,
        bold: bool,
        fg: u16,
        bg: u16,
    ) {
        if text.is_empty() {
            return;
        }
        self.text(
            x,
            self.text_top_center(size_px, y + h / 2),
            text,
            size_px,
            bold,
            fg,
            bg,
        );
    }

    pub fn icon(&self, icon: Icon, cx: i32, cy: i32, size: i32, colour: u16, bg: u16) {
        let s = if size < 12 { 12 } else { size };
        let half = s / 2;
        let t = (s / 8).max(2);
        let r = s / 4;
        match icon {
            Icon::None => {}
            Icon::Plus => {
                self.rect(cx - half, cy - t / 2, s, t, t / 2, colour);
                self.rect(cx - t / 2, cy - half, t, s, t / 2, colour);
            }
            Icon::Minus => self.rect(cx - half, cy - t / 2, s, t, t / 2, colour),
            Icon::Check => {
                self.line(cx - half, cy, cx - half / 4, cy + half / 2, t, colour);
                self.line(cx - half / 4, cy + half / 2, cx + half, cy - half / 2, t, colour);
            }
            Icon::Close => {
                self.line(cx - half, cy - half, cx + half, cy + half, t, colour);
                self.line(cx + half, cy - half, cx - half, cy + half, t, colour);
            }
            Icon::ArrowRight => {
                self.line(cx - half, cy, cx + half, cy, t, colour);
                self.line(cx + half / 2, cy - half / 2, cx + half, cy, t, colour);
                self.line(cx + half / 2, cy + half / 2, cx + half, cy, t, colour);
            }
            Icon::ArrowLeft => {
                self.line(cx + half, cy, cx - half, cy, t, colour);
                self.line(cx - half / 2, cy - half / 2, cx - half, cy, t, colour);
                self.line(cx - half / 2, cy + half / 2, cx - half, cy, t, colour);
            }
            Icon::ChevronDown => {
                self.line(cx - half / 2, cy - half / 4, cx, cy + half / 4, t, colour);
                self.line(cx + half / 2, cy - half / 4, cx, cy + half / 4, t, colour);
            }
            Icon::ChevronRight => {
                self.line(cx - half / 4, cy - half / 2, cx + half / 4, cy, t, colour);
                self.line(cx - half / 4, cy + half / 2, cx + half / 4, cy, t, colour);
            }
            Icon::Search => {
                self.ring(cx - t / 2, cy - t / 2, r, t, colour, bg);
                self.line(cx + r / 2 - t / 2, cy + r / 2 - t / 2, cx + half, cy + half, t, colour);
            }
            Icon::Menu => {
                self.rect(cx - half, cy - half, s, t, t / 2, colour);
                self.rect(cx - half, cy - t / 2, s, t, t / 2, colour);
                self.rect(cx - half, cy + half - t, s, t, t / 2, colour);
            }
            Icon::Grid => {
                let g = (s / 2 - 2).max(4);
                let cr = (s / 5).max(2);
                self.rect(cx - half, cy - half, g, g, cr, colour);
                self.rect(cx + 2, cy - half, g, g, cr, colour);
                self.rect(cx - half, cy + 2, g, g, cr, colour);
                self.rect(cx + 2, cy + 2, g, g, cr, colour);
            }
            Icon::More => {
                let cr = (s / 10).max(2);
                self.circle(cx, cy - half / 2, cr, colour);
                self.circle(cx, cy, cr, colour);
                self.circle(cx, cy + half / 2, cr, colour);
            }
            Icon::Info | Icon::Warning | Icon::Error | Icon::Success => {
                self.circle(cx, cy, half, colour);
                if icon == Icon::Success {
                    self.line(cx - half / 2, cy, cx - half / 8, cy + half / 3, t, bg);
                    self.line(cx - half / 8, cy + half / 3, cx + half / 2, cy - half / 3, t, bg);
                } else if icon == Icon::Error {
                    self.line(cx - half / 3, cy - half / 3, cx + half / 3, cy + half / 3, t, bg);
                    self.line(cx + half / 3, cy - half / 3, cx - half / 3, cy + half / 3, t, bg);
                } else if icon == Icon::Warning {
                    self.line(cx, cy - half / 2, cx, cy + half / 8, t, bg);
                    self.circle(cx, cy + half / 2, t / 2 + 1, bg);
                } else {
                    self.circle(cx, cy - half / 2, t / 2 + 1, bg);
                    self.line(cx, cy - half / 8, cx, cy + half / 2, t, bg);
                }
            }
            Icon::Mic => {
                self.rect(cx - s / 6, cy - half, s / 3, s / 2, s / 6, colour);
                self.ring(cx, cy + s / 12, s / 3, t, colour, bg);
                self.line(cx, cy + s / 3, cx, cy + half, t, colour);
                self.line(cx - s / 6, cy + half, cx + s / 6, cy + half, t, colour);
            }
            Icon::Home => {
                self.rect(cx - half, cy - half, s, s, s / 8, colour);
                self.rect(cx - s / 6, cy + s / 8, s / 3, s / 3, s / 12, bg);
            }
            Icon::User => {
                self.circle(cx, cy - half / 2, s / 4, colour);
                self.rect(cx - half, cy + s / 6, s, s / 3, s / 3, colour);
            }
            Icon::Play => {
                self.line(cx - half / 2, cy - half, cx + half / 2, cy, t, colour);
                self.line(cx + half / 2, cy, cx - half / 2, cy + half, t, colour);
                self.line(cx - half / 2, cy + half, cx - half / 2, cy - half, t, colour);
            }
            Icon::Refresh => {
                self.ring(cx, cy, half, t, colour, bg);
                self.rect(cx + half / 4, cy - half, t * 2, half, 0, bg);
                self.line(cx + half / 2, cy - half, cx + half, cy - half / 2, t, colour);
            }
        }
    }
}

fn hit_rect(r: Rect, x: i32, y: i32) -> bool {
    x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h
}

/// Expand a small control to the 44 dp touch target around its centre.
pub fn hit_target(r: Rect, x: i32, y: i32, min_touch: i32) -> bool {
    let m = if min_touch < 1 { 1 } else { min_touch };
    if r.w >= m && r.h >= m {
        return hit_rect(r, x, y);
    }
    let cx = r.x + r.w / 2;
    let cy = r.y + r.h / 2;
    let hw = if r.w > m { r.w } else { m } / 2;
    let hh = if r.h > m { r.h } else { m } / 2;
    x >= cx - hw && x <= cx + hw && y >= cy - hh && y <= cy + hh
}

// ---------------------------------------------------------------- buttons

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum ButtonStyle {
    Filled,
    Tonal,
    Outlined,
    Text,
    Elevated,
    Destructive,
    Inverse,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum ButtonSize {
    Small,
    Medium,
    Large,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum State {
    Default,
    Hover,
    Pressed,
    Disabled,
}

#[derive(Clone, Copy, Debug)]
pub struct ButtonMetrics {
    pub height: i32,
    pub pad_x: i32,
    pub gap: i32,
    pub icon: i32,
    pub radius: i32,
    pub text_px: u32,
}

/// Reference "Buttons Types" sizes 32/44/52 dp -> 64/88/104 px.
pub const fn button_metrics(size: ButtonSize) -> ButtonMetrics {
    match size {
        ButtonSize::Small => ButtonMetrics { height: 64, pad_x: 32, gap: 8, icon: 32, radius: 32, text_px: 24 },
        ButtonSize::Medium => ButtonMetrics { height: 88, pad_x: 48, gap: 16, icon: 40, radius: 44, text_px: 32 },
        ButtonSize::Large => ButtonMetrics { height: 104, pad_x: 64, gap: 16, icon: 48, radius: 52, text_px: 32 },
    }
}

pub fn button_width(m: &ButtonMetrics, label_w: i32, has_icon: bool) -> i32 {
    if label_w <= 0 {
        return m.height;
    }
    let mut w = m.pad_x * 2 + label_w + if has_icon { m.icon + m.gap } else { 0 };
    if w < m.height {
        w = m.height;
    }
    w
}

fn button_colors(
    theme: &Theme,
    style: ButtonStyle,
    state: State,
    backdrop: u16,
) -> (u16, u16, bool) {
    let (mut base, mut text, border) = match style {
        ButtonStyle::Tonal => (theme.primary_soft, theme.primary, false),
        ButtonStyle::Outlined => (backdrop, theme.primary, true),
        ButtonStyle::Text => (backdrop, theme.primary, false),
        ButtonStyle::Elevated => (theme.surface, theme.text, false),
        ButtonStyle::Destructive => (theme.error, theme.on_primary, false),
        ButtonStyle::Inverse => (theme.surface_inverse, theme.text_inverse, false),
        ButtonStyle::Filled => (theme.primary, theme.on_primary, false),
    };
    match state {
        State::Disabled => {
            if matches!(style, ButtonStyle::Outlined | ButtonStyle::Text) {
                base = backdrop;
                text = theme.text_muted;
            } else {
                base = theme.surface_alt;
                text = theme.text_muted;
            }
        }
        State::Hover => match style {
            ButtonStyle::Filled | ButtonStyle::Destructive => base = blend(base, theme.on_primary, 10, 100),
            ButtonStyle::Text | ButtonStyle::Outlined => base = theme.primary_soft,
            ButtonStyle::Tonal => base = blend(base, theme.primary, 8, 100),
            _ => base = blend(base, theme.text, 6, 100),
        },
        State::Pressed => match style {
            ButtonStyle::Filled => base = theme.primary_dark,
            ButtonStyle::Destructive => base = darken(base, 16),
            ButtonStyle::Text | ButtonStyle::Outlined => base = blend(theme.primary_soft, theme.primary, 14, 100),
            ButtonStyle::Tonal => base = blend(base, theme.primary, 16, 100),
            _ => base = blend(base, theme.text, 12, 100),
        },
        State::Default => {}
    }
    (base, text, border)
}

#[allow(clippy::too_many_arguments)]
pub fn draw_button_metrics(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    style: ButtonStyle,
    state: State,
    label: Option<&str>,
    icon: Icon,
    metrics: &ButtonMetrics,
    backdrop: u16,
) {
    if rect.w <= 0 || rect.h <= 0 {
        return;
    }
    let m = *metrics;
    if rect.h < m.height { rect.h = m.height; }
    if rect.w < rect.h { rect.w = rect.h; }
    let (bg, fg, border) = button_colors(theme, style, state, backdrop);
    let label = label.unwrap_or("");
    let has_label = !label.is_empty();
    let label_w = if has_label { gfx.text_width(label, m.text_px, true) } else { 0 };
    let has_icon = icon != Icon::None;
    if state != State::Disabled && !border && matches!(style, ButtonStyle::Filled | ButtonStyle::Elevated | ButtonStyle::Destructive) {
        let level = if style == ButtonStyle::Elevated || state == State::Pressed { 1 } else { 2 };
        gfx.elevation(rect.x, rect.y, rect.w, rect.h, m.radius, level);
    }
    if border {
        gfx.rect(rect.x, rect.y, rect.w, rect.h, m.radius, theme.outline);
        gfx.rect(rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4, (m.radius - 2).max(0), bg);
    } else if style != ButtonStyle::Text || state != State::Default {
        gfx.rect(rect.x, rect.y, rect.w, rect.h, m.radius, bg);
    }
    let content_w = label_w + if has_icon { m.icon + if has_label { m.gap } else { 0 } } else { 0 };
    let mut tx = rect.x + (rect.w - content_w) / 2;
    let cy = rect.y + rect.h / 2;
    if has_icon {
        gfx.icon(icon, tx + m.icon / 2, cy, m.icon, fg, bg);
        tx += m.icon + if has_label { m.gap } else { 0 };
    }
    if has_label {
        gfx.text(tx, gfx.text_top_center(m.text_px, cy), label, m.text_px, true, fg, bg);
    }
}

/// Draws a full button using the compact/M3 metric ramp for `size`.
#[allow(clippy::too_many_arguments)]
pub fn draw_button(
    gfx: &Gfx,
    theme: &Theme,
    rect: Rect,
    style: ButtonStyle,
    state: State,
    label: Option<&str>,
    icon: Icon,
    size: ButtonSize,
    backdrop: u16,
) {
    let m = button_metrics(size);
    draw_button_metrics(gfx, theme, rect, style, state, label, icon, &m, backdrop);
}

#[allow(clippy::too_many_arguments)]
pub fn draw_icon_button(
    gfx: &Gfx,
    theme: &Theme,
    rect: Rect,
    style: ButtonStyle,
    state: State,
    icon: Icon,
    size: ButtonSize,
    backdrop: u16,
) {
    draw_button(gfx, theme, rect, style, state, None, icon, size, backdrop);
}

/// Icon-only button with explicit metrics.
#[allow(clippy::too_many_arguments)]
pub fn draw_icon_button_metrics(
    gfx: &Gfx,
    theme: &Theme,
    rect: Rect,
    style: ButtonStyle,
    state: State,
    icon: Icon,
    metrics: &ButtonMetrics,
    backdrop: u16,
) {
    draw_button_metrics(gfx, theme, rect, style, state, None, icon, metrics, backdrop);
}

// ------------------------------------------------------------------- FAB

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FabStyle {
    Standard,
    Mini,
    Extended,
}

#[derive(Clone, Copy, Debug)]
pub struct FabMetrics {
    pub height: i32,
    pub pad_x: i32,
    pub gap: i32,
    pub icon: i32,
    pub radius: i32,
    pub text_px: u32,
}

pub const fn fab_metrics(style: FabStyle) -> FabMetrics {
    match style {
        FabStyle::Mini => FabMetrics { height: 80, pad_x: 24, gap: 8, icon: 32, radius: 40, text_px: 24 },
        FabStyle::Extended => FabMetrics { height: 96, pad_x: 24, gap: 16, icon: 48, radius: 48, text_px: 28 },
        FabStyle::Standard => FabMetrics { height: 112, pad_x: 32, gap: 16, icon: 48, radius: 56, text_px: 28 },
    }
}

pub fn fab_width(style: FabStyle, label_w: i32) -> i32 {
    let m = fab_metrics(style);
    if style != FabStyle::Extended || label_w <= 0 {
        m.height
    } else {
        m.pad_x + m.icon + m.gap + label_w + m.pad_x
    }
}

pub fn draw_fab(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    style: FabStyle,
    icon: Icon,
    label: Option<&str>,
) {
    if rect.w <= 0 || rect.h <= 0 {
        return;
    }
    let m = fab_metrics(style);
    if rect.h < m.height { rect.h = m.height; }
    if style != FabStyle::Extended && rect.w < rect.h { rect.w = rect.h; }
    let label = label.unwrap_or("");
    let has_label = style == FabStyle::Extended && !label.is_empty();
    let label_w = if has_label { gfx.text_width(label, m.text_px, true) } else { 0 };
    gfx.elevation(rect.x, rect.y, rect.w, rect.h, m.radius, 2);
    gfx.rect(rect.x, rect.y, rect.w, rect.h, m.radius, theme.primary);
    let content_w = m.icon + if has_label { m.gap + label_w } else { 0 };
    let tx = rect.x + (rect.w - content_w) / 2;
    let cy = rect.y + rect.h / 2;
    gfx.icon(icon, tx + m.icon / 2, cy, m.icon, theme.on_primary, theme.primary);
    if has_label {
        gfx.text(tx + m.icon + m.gap, gfx.text_top_center(m.text_px, cy),
                 label, m.text_px, true, theme.on_primary, theme.primary);
    }
}

// --------------------------------------------------------------- checkbox

#[allow(clippy::too_many_arguments)]
pub fn draw_checkbox(
    gfx: &Gfx,
    theme: &Theme,
    x: i32,
    y: i32,
    size: i32,
    checked: bool,
    disabled: bool,
    label: &str,
    backdrop: u16,
) {
    let s = if size < 24 { 24 } else { size };
    let (box_c, ink, fg) = if disabled {
        (theme.surface_alt, theme.text_muted, theme.text_muted)
    } else if checked {
        (theme.primary, theme.on_primary, theme.text)
    } else {
        (backdrop, theme.outline, theme.text)
    };
    if checked && !disabled {
        gfx.rect(x, y, s, s, s / 5, box_c);
        gfx.icon(Icon::Check, x + s / 2, y + s / 2, s * 2 / 3, ink, box_c);
    } else {
        gfx.rect(x, y, s, s, s / 5, ink);
        gfx.rect(x + 2, y + 2, s - 4, s - 4, (s / 5 - 2).max(0), box_c);
    }
    if !label.is_empty() {
        gfx.text_left_center(x + s + SPACE_4, y, s, label, (s * 7 / 10) as u32, false, fg, backdrop);
    }
}

// ------------------------------------------------------------------ radio

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum RadioVariant {
    Classic,
    Background,
    Contained,
}

#[allow(clippy::too_many_arguments)]
pub fn draw_radio(
    gfx: &Gfx,
    theme: &Theme,
    x: i32,
    y: i32,
    checked: bool,
    disabled: bool,
    variant: RadioVariant,
    label: &str,
    trailing: Icon,
    backdrop: u16,
) {
    let d = 40;
    let cy = y + 48;
    let (ring_c, dot_c, fg) = if disabled {
        (theme.outline, theme.text_muted, theme.text_muted)
    } else if checked {
        (theme.primary, theme.primary, theme.text)
    } else {
        (theme.outline, theme.outline, theme.text)
    };
    let tw = if label.is_empty() { 0 } else { gfx.text_width(label, 28, false) };
    let fill = match variant {
        RadioVariant::Contained => {
            let card_w = (tw + if trailing != Icon::None { 72 } else { 0 } + 120).max(240);
            let border = if checked && !disabled { theme.primary } else { theme.outline };
            gfx.rect(x, y + 8, card_w, 80, RADIUS_MD, border);
            let inner = if disabled { theme.surface_alt } else { theme.surface };
            gfx.rect(x + 2, y + 10, card_w - 4, 76, RADIUS_MD - 2, inner);
            if trailing != Icon::None {
                gfx.icon(trailing, x + card_w - 48, cy, 36,
                         if disabled { theme.text_muted } else { theme.primary }, inner);
            }
            inner
        }
        RadioVariant::Background => {
            let bgw = (tw + 96).max(200);
            let fill = if disabled {
                theme.surface_alt
            } else if checked {
                theme.primary_soft
            } else {
                backdrop
            };
            gfx.rect(x, y + 12, bgw, 72, RADIUS_MD, fill);
            fill
        }
        RadioVariant::Classic => backdrop,
    };
    gfx.ring(x + SPACE_4 + d / 2, cy, d / 2, 4, ring_c, fill);
    if checked {
        gfx.circle(x + SPACE_4 + d / 2, cy, d / 4, dot_c);
    }
    if !label.is_empty() {
        gfx.text_left_center(x + SPACE_4 + d + SPACE_4, cy - 24, 48, label, 28, false, fg, fill);
    }
}

// ----------------------------------------------------------------- toggle

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum ToggleStyle {
    Material,
    Soft,
}

pub const TOGGLE_W: i32 = 104;
pub const TOGGLE_H: i32 = 56;

pub fn draw_toggle(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    on: bool,
    disabled: bool,
    style: ToggleStyle,
    show_check: bool,
) {
    if rect.w <= 0 || rect.h <= 0 {
        return;
    }
    if rect.w < rect.h * 2 {
        rect.w = rect.h * 2;
    }
    let pad = rect.h / 7;
    let thumb = rect.h - pad * 2;
    let (track, knob, ink) = if disabled {
        (theme.surface_alt, theme.surface, theme.text_muted)
    } else if style == ToggleStyle::Soft {
        (if on { theme.primary } else { theme.surface_alt },
         if on { theme.highlight } else { theme.surface },
         if on { theme.on_primary } else { theme.text_muted })
    } else {
        (if on { theme.primary } else { theme.outline },
         theme.on_primary,
         if on { theme.primary } else { theme.text_muted })
    };
    if style == ToggleStyle::Soft {
        gfx.rect(rect.x - 2, rect.y - 2, rect.w + 4, rect.h + 4, rect.h / 2 + 2, theme.highlight);
        gfx.rect(rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4, rect.h / 2, theme.shadow);
    }
    gfx.rect(rect.x, rect.y, rect.w, rect.h, rect.h / 2, track);
    let tx = if on { rect.x + rect.w - pad - thumb } else { rect.x + pad };
    let ty = rect.y + pad;
    if style == ToggleStyle::Soft {
        gfx.circle(tx + thumb / 2 + 2, ty + thumb / 2 + 2, thumb / 2, theme.shadow);
    }
    gfx.circle(tx + thumb / 2, ty + thumb / 2, thumb / 2, knob);
    if show_check && on {
        gfx.icon(Icon::Check, tx + thumb / 2, ty + thumb / 2, thumb / 2, ink, knob);
    }
}

// --------------------------------------------------------------- segmented

pub fn draw_segmented(gfx: &Gfx, theme: &Theme, mut rect: Rect, labels: &[&str], selected: usize) {
    if labels.is_empty() || rect.w <= 0 {
        return;
    }
    if rect.h < 72 {
        rect.h = 72;
    }
    let pad = 6;
    let count = labels.len();
    if count == 0 {
        return;
    }
    let n = if count > i32::MAX as usize { i32::MAX } else { count as i32 };
    if n <= 0 {
        return;
    }
    gfx.rect(rect.x, rect.y, rect.w, rect.h, rect.h / 2, theme.surface_alt);
    let sw = (rect.w - pad * 2) / n;
    for (i, label) in labels.iter().enumerate() {
        let sx = rect.x + pad + i as i32 * sw;
        let sel = i == selected;
        let cell = Rect { x: sx, y: rect.y + pad, w: sw, h: rect.h - pad * 2 };
        let bg = if sel { theme.surface_inverse } else { theme.surface_alt };
        let fg = if sel { theme.text_inverse } else { theme.text_muted };
        if sel {
            gfx.rect(cell.x, cell.y, cell.w, cell.h, cell.h / 2, bg);
        }
        gfx.text_center(cell.x, cell.y, cell.w, cell.h, label, 26, sel, fg, bg);
    }
}

pub fn segmented_hit(rect: Rect, count: usize, x: i32, y: i32) -> i32 {
    if count == 0 || !hit_rect(rect, x, y) {
        return -1;
    }
    let sw = rect.w / count as i32;
    if sw <= 0 {
        return -1;
    }
    let mut idx = (x - rect.x) / sw;
    if idx < 0 { idx = 0; }
    if idx >= count as i32 { idx = count as i32 - 1; }
    idx
}

// ------------------------------------------------------------- search bar

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum SearchPart {
    None,
    Field,
    Button,
    Mic,
    Avatar,
}

pub fn draw_search_bar(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    placeholder: &str,
    has_avatar: bool,
) {
    if rect.w <= 0 {
        return;
    }
    if rect.h < 96 {
        rect.h = 96;
    }
    let pad = 20;
    let icon = 48;
    let avatar = 64;
    gfx.rect(rect.x, rect.y, rect.w, rect.h, rect.h / 2, theme.surface);
    gfx.rect(rect.x, rect.y + rect.h - 2, rect.w, 2, 1, theme.outline);
    let mx = rect.x + pad;
    gfx.icon(Icon::Search, mx + icon / 2, rect.y + rect.h / 2, icon, theme.text_muted, theme.surface);
    let tx = mx + icon + 16;
    let right = rect.x + rect.w - pad - if has_avatar { avatar + 16 } else { 0 };
    gfx.text_left_center(tx, rect.y, rect.h, placeholder, 32, false, theme.text_muted, theme.surface);
    if has_avatar {
        let cx = rect.x + rect.w - pad - avatar / 2;
        gfx.circle(cx, rect.y + rect.h / 2, avatar / 2, theme.primary_soft);
        gfx.icon(Icon::User, cx, rect.y + rect.h / 2, 36, theme.primary, theme.primary_soft);
    }
    if right > tx {
        let mic_x = right - icon / 2;
        gfx.ring(mic_x, rect.y + rect.h / 2, icon / 2, 2, theme.outline, theme.surface);
        gfx.icon(Icon::Mic, mic_x, rect.y + rect.h / 2, 30, theme.text_muted, theme.surface);
    }
}

pub fn search_hit(rect: Rect, has_avatar: bool, x: i32, y: i32) -> SearchPart {
    if !hit_rect(rect, x, y) {
        return SearchPart::None;
    }
    let pad = 20;
    let icon = 48;
    let avatar = 64;
    let mx = rect.x + pad;
    if x < mx + icon + 16 {
        return SearchPart::Button;
    }
    if has_avatar {
        let avatar_cx = rect.x + rect.w - pad - avatar / 2;
        if x >= avatar_cx - avatar / 2 {
            return SearchPart::Avatar;
        }
    }
    let mic_cx = rect.x + rect.w - pad - if has_avatar { avatar + 16 } else { 0 } - icon / 2;
    if x >= mic_cx - icon / 2 && x <= mic_cx + icon / 2 {
        return SearchPart::Mic;
    }
    SearchPart::Field
}

// -------------------------------------------------------------- bottom nav

#[derive(Clone, Copy)]
pub struct NavItem<'a> {
    pub icon: Icon,
    pub label: &'a str,
    pub selected: bool,
}

pub fn navbar_height(center_fab: bool) -> i32 {
    if center_fab { 144 } else { 112 }
}

pub fn draw_navbar(gfx: &Gfx, theme: &Theme, mut rect: Rect, items: &[NavItem], center_fab: bool) {
    if items.is_empty() || rect.w <= 0 {
        return;
    }
    let h = navbar_height(center_fab);
    if rect.h < h {
        rect.h = h;
    }
    gfx.rect(rect.x, rect.y, rect.w, rect.h, 0, theme.surface);
    gfx.rect(rect.x, rect.y, rect.w, 2, 1, theme.outline);
    let count = items.len();
    if count == 0 {
        return;
    }
    let n = if count > i32::MAX as usize { i32::MAX } else { count as i32 };
    if n <= 0 {
        return;
    }
    let col_w = rect.w / n;
    for (i, item) in items.iter().enumerate() {
        let cx = rect.x + col_w * i as i32 + col_w / 2;
        let is_center = center_fab && items.len() == 5 && i == 2;
        let fg = if item.selected { theme.primary } else { theme.text_muted };
        if is_center {
            let d = 104;
            gfx.elevation(cx - d / 2, rect.y - 20, d, d, d / 2, 2);
            gfx.circle(cx, rect.y + 30, d / 2, theme.primary);
            gfx.icon(item.icon, cx, rect.y + 30, 48, theme.on_primary, theme.primary);
            continue;
        }
        if item.selected {
            gfx.rect(cx - 28, rect.y, 56, 4, 2, theme.primary);
        }
        gfx.icon(item.icon, cx, rect.y + 44, 48, fg, theme.surface);
        if !item.label.is_empty() {
            gfx.text_center(cx - col_w / 2, rect.y + 72, col_w, 32, item.label, 24, item.selected, fg, theme.surface);
        }
    }
}

pub fn navbar_hit(rect: Rect, count: usize, x: i32, y: i32) -> i32 {
    if count == 0 || !hit_rect(rect, x, y) {
        return -1;
    }
    let col_w = rect.w / count as i32;
    if col_w <= 0 {
        return -1;
    }
    let mut idx = (x - rect.x) / col_w;
    if idx < 0 { idx = 0; }
    if idx >= count as i32 { idx = count as i32 - 1; }
    idx
}

// ---------------------------------------------------------- responsive policy

pub const WINDOW_COMPACT: u8 = 0;
pub const WINDOW_MEDIUM: u8 = 1;
pub const WINDOW_EXPANDED: u8 = 2;
pub const ORIENT_PORTRAIT: u8 = 0;
pub const ORIENT_LANDSCAPE: u8 = 1;
pub const ORIENT_SQUARE: u8 = 2;
pub const SIZE_SHORT: u8 = 0;
pub const SIZE_TALL: u8 = 1;
pub const INPUT_TOUCH: u8 = 0;
pub const INPUT_MOUSE: u8 = 1;
pub const INPUT_KEYBOARD: u8 = 2;
pub const INPUT_GAMEPAD: u8 = 3;
pub const NAV_BOTTOM: u8 = 0;
pub const NAV_RAIL: u8 = 1;
pub const CONTENT_MAX_MEDIUM: i32 = 1040;
pub const CONTENT_MAX_EXPANDED: i32 = 1240;
pub const NAV_RAIL_W: i32 = 112;
pub const RESP_MODAL_MEDIUM: i32 = 640;
pub const RESP_MODAL_EXPANDED: i32 = 760;

/// Canvas layout derived from responsive metrics (mirrors
/// `qeaf_dm_responsive_t` and `qeaf_resp_metrics_t`).
#[derive(Clone, Copy)]
pub struct Responsive {
    pub width: i32,
    pub height: i32,
    pub margin: i32,
    pub gutter: i32,
    pub safe: Rect,
    pub content: Rect,
    pub window_class: u8,
    pub orientation: u8,
    pub size_class: u8,
    pub input: u8,
    pub nav_mode: u8,
}

fn orientation_of(w: i32, h: i32) -> u8 {
    if w <= 0 || h <= 0 {
        return ORIENT_PORTRAIT;
    }
    let longer = w.max(h);
    let diff = (w - h).abs();
    if (diff as i64) * 100 <= longer as i64 {
        return ORIENT_SQUARE;
    }
    if w > h { ORIENT_LANDSCAPE } else { ORIENT_PORTRAIT }
}

impl Responsive {
    /// Builds the canvas layout from explicit responsive classes.
    pub fn from_classes(
        window_class: u8,
        orientation: u8,
        size_class: u8,
        input: u8,
        canvas_w: i32,
        canvas_h: i32,
    ) -> Self {
        let width = canvas_w.max(0);
        let height = canvas_h.max(0);
        let (margin, gutter) = match window_class {
            WINDOW_EXPANDED => (64, 32),
            WINDOW_MEDIUM => (48, 24),
            _ => (32, 16),
        };
        let safe = Rect {
            x: margin,
            y: margin,
            w: (width - margin * 2).max(0),
            h: (height - margin * 2).max(0),
        };
        let nav_mode = if window_class == WINDOW_COMPACT { NAV_BOTTOM } else { NAV_RAIL };
        let mut avail_x = safe.x;
        let avail_y = safe.y;
        let mut avail_w = safe.w;
        let mut avail_h = safe.h;
        if nav_mode == NAV_RAIL {
            avail_x += NAV_RAIL_W + gutter;
            avail_w -= NAV_RAIL_W + gutter;
        } else {
            avail_h -= navbar_height(false) + gutter;
        }
        if avail_w < 0 { avail_w = 0; }
        if avail_h < 0 { avail_h = 0; }
        let max_w = match window_class {
            WINDOW_EXPANDED => avail_w.min(CONTENT_MAX_EXPANDED),
            WINDOW_MEDIUM => avail_w.min(CONTENT_MAX_MEDIUM),
            _ => avail_w,
        };
        let content = Rect {
            x: avail_x + (avail_w - max_w) / 2,
            y: avail_y,
            w: max_w,
            h: avail_h,
        };
        Self {
            width,
            height,
            margin,
            gutter,
            safe,
            content,
            window_class,
            orientation,
            size_class,
            input,
            nav_mode,
        }
    }

    /// Derives classes from the canvas dimensions (compact < 900 px,
    /// medium < 1300 px, expanded otherwise) and sets touch input.
    pub fn from_canvas(canvas_w: i32, canvas_h: i32) -> Self {
        let w = canvas_w.max(0);
        let h = canvas_h.max(0);
        let window_class = if w < 900 { WINDOW_COMPACT } else if w < 1300 { WINDOW_MEDIUM } else { WINDOW_EXPANDED };
        let size_class = if h <= 760 { SIZE_SHORT } else { SIZE_TALL };
        Self::from_classes(window_class, orientation_of(w, h), size_class, INPUT_TOUCH, w, h)
    }

    /// Number of grid columns fitting `content` with `min_item_w` and `gap`.
    pub fn columns(&self, min_item_w: i32, gap: i32) -> i32 {
        if min_item_w <= 0 || self.content.w <= 0 {
            return 1;
        }
        let g = gap.max(0);
        let cols = (self.content.w + g) / (min_item_w + g);
        cols.max(1).min(6)
    }

    /// Rect of one cell in the adaptive grid, in canvas pixels.
    pub fn cell_rect(
        &self,
        index: i32,
        count: i32,
        min_item_w: i32,
        gap: i32,
        item_h: i32,
        origin_y: i32,
    ) -> Rect {
        let zero = Rect { x: 0, y: 0, w: 0, h: 0 };
        if index < 0 || index >= count || item_h <= 0 {
            return zero;
        }
        let g = gap.max(0);
        let cols = self.columns(min_item_w, g);
        if cols <= 0 {
            return zero;
        }
        let cell_w = (self.content.w - g * (cols - 1)) / cols;
        if cell_w <= 0 {
            return zero;
        }
        let col = index % cols;
        let row = index / cols;
        Rect {
            x: self.content.x + col * (cell_w + g),
            y: self.content.y + origin_y + row * (item_h + g),
            w: cell_w,
            h: item_h,
        }
    }

    /// Responsive dialog rect: full content width on compact, capped at
    /// 640/760 px on medium/expanded and centred in the content column.
    pub fn dialog_rect(&self, height: i32) -> Rect {
        let zero = Rect { x: 0, y: 0, w: 0, h: 0 };
        if height <= 0 {
            return zero;
        }
        let w = match self.window_class {
            WINDOW_EXPANDED => self.content.w.min(RESP_MODAL_EXPANDED),
            WINDOW_MEDIUM => self.content.w.min(RESP_MODAL_MEDIUM),
            _ => self.content.w,
        }.min(self.width);
        let h = height.min(self.content.h);
        Rect {
            x: self.content.x + (self.content.w - w) / 2,
            y: self.content.y + (self.content.h - h) / 2,
            w,
            h,
        }
    }

    /// Bottom navigation bar (compact) or vertical rail rect.
    pub fn nav_rect(&self) -> Rect {
        if self.nav_mode == NAV_RAIL {
            Rect { x: self.safe.x, y: self.safe.y, w: NAV_RAIL_W, h: self.safe.h }
        } else {
            let h = navbar_height(false);
            Rect { x: 0, y: self.height - h, w: self.width, h }
        }
    }

    /// Button metrics tuned for the responsive class.
    pub fn button_metrics(&self, size: ButtonSize) -> ButtonMetrics {
        let mut m = button_metrics(size);
        if self.window_class == WINDOW_COMPACT {
            match size {
                ButtonSize::Medium => {
                    m.height = 96; m.pad_x = 40; m.gap = 12; m.icon = 40;
                    m.radius = 48; m.text_px = 28;
                }
                ButtonSize::Large => {
                    m.height = 104; m.pad_x = 48; m.gap = 16; m.icon = 48;
                    m.radius = 52; m.text_px = 32;
                }
                ButtonSize::Small => {
                    m.height = 64; m.pad_x = 24; m.gap = 8; m.icon = 32;
                    m.radius = 32; m.text_px = 24;
                }
            }
        } else if self.window_class == WINDOW_EXPANDED && size == ButtonSize::Medium {
            m.height = 96; m.pad_x = 48; m.gap = 16; m.icon = 40;
            m.radius = 48; m.text_px = 32;
        }
        m
    }
}

/// Vertical navigation rail for medium/expanded windows.
pub fn draw_nav_rail(gfx: &Gfx, theme: &Theme, rect: Rect, items: &[NavItem]) {
    if items.is_empty() || rect.w <= 0 || rect.h <= 0 {
        return;
    }
    let count = items.len();
    if count == 0 || count > i32::MAX as usize {
        return;
    }
    let n = count as i32;
    gfx.rect(rect.x, rect.y, rect.w, rect.h, RADIUS_LG, theme.surface);
    let mut item_h = rect.h / n;
    if item_h < 88 {
        item_h = 88;
    }
    for (i, item) in items.iter().enumerate() {
        let iy = rect.y + i as i32 * item_h;
        let cy = iy + item_h / 2;
        let cx = rect.x + rect.w / 2;
        let fg = if item.selected { theme.primary } else { theme.text_muted };
        let fill = if item.selected { theme.primary_soft } else { theme.surface };
        if item.selected {
            gfx.rect(rect.x + 10, iy + 10, rect.w - 20, item_h - 20, RADIUS_MD, fill);
            gfx.rect(rect.x, cy - 20, 4, 40, 2, theme.primary);
        }
        gfx.icon(item.icon, cx, cy - 14, 44, fg, fill);
        if !item.label.is_empty() {
            gfx.text_center(rect.x, cy + 22, rect.w, 28, item.label, 20, item.selected, fg, fill);
        }
    }
}

/// Index of the rail item under `(x, y)`, or -1.
pub fn nav_rail_hit(rect: Rect, count: usize, x: i32, y: i32) -> i32 {
    if count == 0 || count > i32::MAX as usize || !hit_rect(rect, x, y) {
        return -1;
    }
    let n = count as i32;
    if n <= 0 {
        return -1;
    }
    let item_h = rect.h / n;
    if item_h <= 0 {
        return -1;
    }
    let mut idx = (y - rect.y) / item_h;
    if idx < 0 { idx = 0; }
    if idx >= n { idx = n - 1; }
    idx
}

// --------------------------------------------------------------- chat row

pub fn draw_badge(gfx: &Gfx, theme: &Theme, cx: i32, cy: i32, label: &str, size_px: u32) {
    let w = (gfx.text_width(label, size_px, true) + 24).max(40);
    gfx.rect(cx - w / 2, cy - 24, w, 48, 24, theme.primary);
    if !label.is_empty() {
        gfx.text_center(cx - w / 2, cy - 24, w, 48, label, size_px, true, theme.on_primary, theme.primary);
    }
}

#[allow(clippy::too_many_arguments)]
pub fn draw_chat_row(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    initial: &str,
    title: &str,
    preview: &str,
    time: &str,
    unread: u32,
    verified: bool,
    avatar_colour: Option<u16>,
) {
    if rect.w <= 0 {
        return;
    }
    if rect.h < 120 {
        rect.h = 120;
    }
    let pad = 24;
    let avatar = 88;
    let ac = avatar_colour.unwrap_or(theme.primary_soft);
    gfx.circle(rect.x + pad + avatar / 2, rect.y + rect.h / 2, avatar / 2, ac);
    if !initial.is_empty() {
        gfx.text_center(rect.x + pad, rect.y + rect.h / 2 - avatar / 2, avatar, avatar, initial, 32, true, theme.primary, ac);
    } else {
        gfx.icon(Icon::User, rect.x + pad + avatar / 2, rect.y + rect.h / 2, 44, theme.primary, ac);
    }
    let tx = rect.x + pad + avatar + 24;
    let right = rect.x + rect.w - pad;
    if !title.is_empty() {
        gfx.text(tx, rect.y + 14, title, 32, true, theme.text, theme.surface);
    }
    if !preview.is_empty() {
        let mut preview_x = tx;
        if verified {
            gfx.icon(Icon::Check, tx + 12, rect.y + 82, 24, theme.info, theme.surface);
            preview_x += 36;
        }
        gfx.text(preview_x, rect.y + 58, preview, 28, false,
                 if verified { theme.info } else { theme.text_muted }, theme.surface);
    }
    if !time.is_empty() {
        let tw = gfx.text_width(time, 24, false);
        gfx.text(right - tw, rect.y + 16, time, 24, false, theme.text_muted, theme.surface);
    }
    if unread > 0 {
        let v = unread.min(99);
        let mut buf = [0u8; 4];
        let n;
        if v >= 10 {
            buf[0] = b'0' + (v / 10) as u8;
            buf[1] = b'0' + (v % 10) as u8;
            n = 2;
        } else {
            buf[0] = b'0' + v as u8;
            n = 1;
        }
        let label = unsafe { core::str::from_utf8_unchecked(buf.get_unchecked(..n)) };
        draw_badge(gfx, theme, right - 24, rect.y + rect.h - 36, label, 20);
    }
}

// ------------------------------------------------------------------ chips

pub fn chip_width(gfx: &Gfx, label: &str, meta: &str) -> i32 {
    let mut w = 32 + gfx.text_width(label, 28, true);
    if !meta.is_empty() {
        w += 16 + gfx.text_width(meta, 24, true) + 24;
    }
    w
}

pub fn draw_chip(gfx: &Gfx, theme: &Theme, mut rect: Rect, label: &str, meta: &str, dark: bool) {
    if rect.w <= 0 {
        return;
    }
    if rect.h < 56 {
        rect.h = 56;
    }
    let bg = if dark { theme.surface_inverse } else { theme.surface };
    let fg = if dark { theme.text_inverse } else { theme.text };
    gfx.rect(rect.x, rect.y, rect.w, rect.h, rect.h / 2, bg);
    gfx.text_left_center(rect.x + 16, rect.y, rect.h, label, 28, true, fg, bg);
    if !meta.is_empty() {
        let mw = gfx.text_width(meta, 24, true) + 24;
        let mx = rect.x + rect.w - 16 - mw;
        let pill = if dark { fg } else { theme.surface_alt };
        let pfg = if dark { bg } else { fg };
        gfx.rect(mx, rect.y + 8, mw, rect.h - 16, (rect.h - 16) / 2, pill);
        gfx.text_center(mx, rect.y + 8, mw, rect.h - 16, meta, 24, true, pfg, pill);
    }
}

// -------------------------------------------------------------- progress

pub fn draw_linear_progress(gfx: &Gfx, theme: &Theme, rect: Rect, percent: u32, show_label: bool) {
    if rect.w <= 0 {
        return;
    }
    let p = percent.min(100);
    let th = if rect.h > 16 { 16 } else if rect.h < 8 { 8 } else { rect.h };
    gfx.rect(rect.x, rect.y, rect.w, th, th / 2, theme.primary_soft);
    let fw = rect.w * p as i32 / 100;
    if fw > 0 {
        gfx.rect(rect.x, rect.y, fw, th, th / 2, theme.primary);
    }
    if show_label {
        let mut buf = [0u8; 8];
        let n = fmt_percent(p, &mut buf);
        let s = unsafe { core::str::from_utf8_unchecked(buf.get_unchecked(..n)) };
        gfx.text_center(rect.x, rect.y + th + 8, rect.w, 28, s, 24, true, theme.primary, theme.background);
    }
}

fn fmt_percent(p: u32, buf: &mut [u8; 8]) -> usize {
    let n;
    if p >= 100 {
        buf[0] = b'1'; buf[1] = b'0'; buf[2] = b'0'; n = 3;
    } else if p >= 10 {
        buf[0] = b'0' + (p / 10) as u8;
        buf[1] = b'0' + (p % 10) as u8;
        n = 2;
    } else {
        buf[0] = b'0' + p as u8;
        n = 1;
    }
    buf[n] = b'%';
    n + 1
}

pub fn draw_slider(gfx: &Gfx, theme: &Theme, rect: Rect, percent: u32, show_tooltip: bool) {
    if rect.w <= 0 {
        return;
    }
    let p = percent.min(100);
    let th = 16;
    let knob = 36;
    let kx = rect.x + rect.w * p as i32 / 100;
    let cy = rect.y + rect.h / 2;
    gfx.rect(rect.x, cy - th / 2, rect.w, th, th / 2, theme.primary_soft);
    if kx > rect.x {
        gfx.rect(rect.x, cy - th / 2, kx - rect.x, th, th / 2, theme.primary);
    }
    gfx.circle(kx, cy, knob / 2, theme.surface);
    gfx.ring(kx, cy, knob / 2, 6, theme.primary, theme.surface);
    if show_tooltip {
        let mut buf = [0u8; 8];
        let n = fmt_percent(p, &mut buf);
        let s = unsafe { core::str::from_utf8_unchecked(buf.get_unchecked(..n)) };
        gfx.rect(kx - 44, rect.y - 44, 88, 40, 12, theme.surface_inverse);
        gfx.text_center(kx - 44, rect.y - 44, 88, 40, s, 24, true, theme.text_inverse, theme.surface_inverse);
    }
}

pub fn draw_segmented_progress(gfx: &Gfx, theme: &Theme, rect: Rect, active: u32, total: u32) {
    if total == 0 || rect.w <= 0 {
        return;
    }
    let gap = 12;
    let sw = (rect.w - gap * (total as i32 - 1)) / total as i32;
    let seg = if sw < 4 { 4 } else { sw };
    for i in 0..total {
        let c = if i < active { theme.primary } else { theme.primary_soft };
        gfx.rect(rect.x + (seg + gap) * i as i32, rect.y, seg, rect.h, rect.h / 2, c);
    }
}

const UNIT_X: [i16; 16] = [0, 383, 707, 924, 1000, 924, 707, 383, 0, -383, -707, -924, -1000, -924, -707, -383];
const UNIT_Y: [i16; 16] = [-1000, -924, -707, -383, 0, 383, 707, 924, 1000, 924, 707, 383, 0, -383, -707, -924];

fn unit_point(i: usize) -> (i32, i32) {
    let k = i & 15;
    unsafe { (*UNIT_X.get_unchecked(k) as i32, *UNIT_Y.get_unchecked(k) as i32) }
}

#[allow(clippy::too_many_arguments)]
pub fn draw_ring_progress(
    gfx: &Gfx,
    theme: &Theme,
    cx: i32,
    cy: i32,
    radius: i32,
    thickness: i32,
    percent: u32,
    label: &str,
    backdrop: u16,
) {
    if radius <= thickness {
        return;
    }
    let p = percent.min(100);
    gfx.ring(cx, cy, radius, thickness, theme.primary_soft, backdrop);
    let rr = radius - thickness / 2;
    let steps = if p >= 100 { 16 } else { ((p * 16 + 99) / 100) as usize };
    let mut i = 0usize;
    while i < steps {
        let (x0, y0) = unit_point(i);
        let (x1, y1) = unit_point(i + 1);
        gfx.line(cx + x0 * rr / 1000, cy + y0 * rr / 1000,
                 cx + x1 * rr / 1000, cy + y1 * rr / 1000, thickness, theme.primary);
        i += 1;
    }
    if p > 0 && p < 100 {
        let (x, y) = unit_point(steps);
        gfx.circle(cx + x * rr / 1000, cy + y * rr / 1000, thickness.max(1) / 2, theme.primary);
    }
    if !label.is_empty() {
        gfx.text_center(cx - radius, cy - radius, radius * 2, radius * 2, label, 28, true, theme.text, backdrop);
    }
}

#[allow(clippy::too_many_arguments)]
pub fn draw_dots_progress(
    gfx: &Gfx,
    theme: &Theme,
    cx: i32,
    cy: i32,
    radius: i32,
    count: u32,
    active: u32,
    label: &str,
    backdrop: u16,
) {
    if count == 0 {
        return;
    }
    for i in 0..count {
        let idx = (i * 16 / count) & 15;
        let (x, y) = unit_point(idx as usize);
        let px = cx + x * radius / 1000;
        let py = cy + y * radius / 1000;
        let r = if i == active { 10 } else { 6 };
        let c = if i == active { theme.primary } else { theme.outline };
        gfx.circle(px, py, r, c);
    }
    if !label.is_empty() {
        gfx.text_center(cx - radius, cy - 20, radius * 2, 40, label, 24, true, theme.text, backdrop);
    }
}

pub fn draw_stepper(
    gfx: &Gfx,
    theme: &Theme,
    rect: Rect,
    current: u32,
    count: u32,
    labels: &[&str],
) {
    if count == 0 || rect.w <= 0 {
        return;
    }
    let step_w = rect.w / count as i32;
    let cy = rect.y + 40;
    let d = 56;
    for i in 0..count.saturating_sub(1) {
        let x0 = rect.x + step_w * i as i32 + step_w / 2;
        let x1 = rect.x + step_w * (i + 1) as i32 + step_w / 2;
        let c = if i < current { theme.primary } else { theme.outline };
        gfx.rect(x0, cy - 2, x1 - x0, 4, 2, c);
    }
    for i in 0..count {
        let cx = rect.x + step_w * i as i32 + step_w / 2;
        if i < current {
            gfx.circle(cx, cy, d / 2, theme.primary_soft);
            gfx.icon(Icon::Check, cx, cy, 32, theme.primary, theme.primary_soft);
        } else {
            let bg = if i == current { theme.primary } else { theme.surface_alt };
            let fg = if i == current { theme.on_primary } else { theme.text_muted };
            gfx.circle(cx, cy, d / 2, bg);
            let mut buf = [0u8; 4];
            buf[0] = b'1' + i.min(8) as u8;
            let s = unsafe { core::str::from_utf8_unchecked(buf.get_unchecked(..1)) };
            gfx.text_center(cx - d / 2, cy - d / 2, d, d, s, 28, i == current, fg, bg);
        }
        if let Some(label) = labels.get(i as usize) {
            let fg = if i == current { theme.primary } else { theme.text_muted };
            gfx.text_center(cx - step_w / 2, cy + d / 2 + 8, step_w, 32, label, 24, i == current, fg, theme.background);
        }
    }
}

pub fn draw_inline_progress(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    percent: u32,
    status: &str,
    eta: &str,
) {
    if rect.w <= 0 {
        return;
    }
    if rect.h < 96 {
        rect.h = 96;
    }
    let p = percent.min(100);
    gfx.rect(rect.x, rect.y, rect.w, rect.h, RADIUS_MD, theme.surface_alt);
    if !status.is_empty() {
        gfx.text_left_center(rect.x + 20, rect.y, rect.h, status, 24, false, theme.text, theme.surface_alt);
    }
    if !eta.is_empty() {
        let tw = gfx.text_width(eta, 24, false);
        gfx.text_left_center(rect.x + rect.w - 20 - tw, rect.y, rect.h, eta, 24, false, theme.text_muted, theme.surface_alt);
    }
    gfx.rect(rect.x + 20, rect.y + rect.h - 20, rect.w - 40, 8, 4, theme.outline);
    let fw = (rect.w - 40) * p as i32 / 100;
    if fw > 0 {
        gfx.rect(rect.x + 20, rect.y + rect.h - 20, fw, 8, 4, theme.primary);
    }
}

// ------------------------------------------------------------- snackbars

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum SnackKind {
    Info,
    Success,
    Warning,
    Error,
    Action,
    Timeout,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum SnackVariant {
    Tonal,
    Filled,
    Outlined,
}

#[allow(clippy::too_many_arguments)]
pub fn draw_snackbar(
    gfx: &Gfx,
    theme: &Theme,
    mut rect: Rect,
    kind: SnackKind,
    variant: SnackVariant,
    message: &str,
    action: &str,
) {
    if rect.w <= 0 {
        return;
    }
    if rect.h < 96 {
        rect.h = 96;
    }
    let (accent, bg_tonal, fg_tonal, icon) = match kind {
        SnackKind::Success => (theme.success, theme.success_soft, theme.success, Icon::Success),
        SnackKind::Warning => (theme.warning, theme.warning_soft, theme.warning, Icon::Warning),
        SnackKind::Error => (theme.error, theme.error_soft, theme.error, Icon::Error),
        SnackKind::Action => (theme.primary, theme.primary_soft, theme.primary, Icon::Plus),
        SnackKind::Timeout => (theme.text_muted, theme.surface_alt, theme.text_muted, Icon::Refresh),
        SnackKind::Info => (theme.info, theme.info_soft, theme.info, Icon::Info),
    };
    let filled = variant == SnackVariant::Filled;
    let bg = if variant == SnackVariant::Outlined {
        theme.surface
    } else if filled {
        accent
    } else {
        bg_tonal
    };
    let fg = if filled { theme.on_primary } else { fg_tonal };
    if variant == SnackVariant::Outlined {
        gfx.rect(rect.x, rect.y, rect.w, rect.h, rect.h / 3, theme.outline);
        gfx.rect(rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4, (rect.h / 3 - 2).max(0), theme.surface);
    } else {
        gfx.rect(rect.x, rect.y, rect.w, rect.h, rect.h / 3, bg);
    }
    gfx.icon(icon, rect.x + 48, rect.y + rect.h / 2, 40,
             if filled { theme.on_primary } else { accent }, bg);
    let mut action_gap = 0;
    if !action.is_empty() {
        let aw = gfx.text_width(action, 26, true) + 40;
        action_gap = aw + 16;
        let pill = if filled { theme.on_primary } else { accent };
        let pfg = if filled { accent } else { theme.on_primary };
        gfx.rect(rect.x + rect.w - 16 - aw, rect.y + 20, aw, rect.h - 40, (rect.h - 40) / 2, pill);
        gfx.text_center(rect.x + rect.w - 16 - aw, rect.y + 20, aw, rect.h - 40, action, 26, true, pfg, pill);
    }
    if !message.is_empty() {
        let tx = rect.x + 88;
        gfx.text_left_center(tx, rect.y, rect.h, message, 26, false, fg, bg);
    }
    let _ = action_gap;
}

// ---------------------------------------------------------------- dialog

#[derive(Clone, Copy)]
pub struct Dialog<'a> {
    pub title: &'a str,
    pub message: &'a str,
    pub cancel_label: &'a str,
    pub confirm_label: &'a str,
    pub destructive: bool,
    pub icon: Icon,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum DialogAction {
    None,
    Cancel,
    Confirm,
}

fn dialog_buttons(rect: Rect) -> (Rect, Rect) {
    let pad = 32;
    let gap = 24;
    let bw = (rect.w - pad * 2 - gap) / 2;
    let bh = 84;
    let by = rect.y + rect.h - pad - bh;
    (
        Rect { x: rect.x + pad, y: by, w: bw, h: bh },
        Rect { x: rect.x + pad + bw + gap, y: by, w: bw, h: bh },
    )
}

pub fn draw_dialog(gfx: &Gfx, theme: &Theme, rect: Rect, dialog: &Dialog) {
    if rect.w <= 0 || rect.h <= 0 {
        return;
    }
    let accent = if dialog.destructive { theme.error } else { theme.primary };
    gfx.elevation(rect.x, rect.y, rect.w, rect.h, RADIUS_LG, 3);
    gfx.rect(rect.x, rect.y, rect.w, rect.h, RADIUS_LG, theme.surface);
    if dialog.icon != Icon::None {
        gfx.icon(dialog.icon, rect.x + rect.w / 2, rect.y + 88, 64, accent, theme.surface);
    }
    gfx.text_center(rect.x + 24, rect.y + 140, rect.w - 48, 56, dialog.title, 36, true, theme.text, theme.surface);
    gfx.text_center(rect.x + 24, rect.y + 208, rect.w - 48, 80, dialog.message, 28, false, theme.text_muted, theme.surface);
    let (cancel, confirm) = dialog_buttons(rect);
    gfx.rect(cancel.x, cancel.y, cancel.w, cancel.h, cancel.h / 2, theme.surface_alt);
    gfx.text_center(cancel.x, cancel.y, cancel.w, cancel.h, dialog.cancel_label, 28, true, theme.text, theme.surface_alt);
    gfx.rect(confirm.x, confirm.y, confirm.w, confirm.h, confirm.h / 2, accent);
    gfx.text_center(confirm.x, confirm.y, confirm.w, confirm.h, dialog.confirm_label, 28, true, theme.on_primary, accent);
}

pub fn dialog_hit(rect: Rect, x: i32, y: i32) -> DialogAction {
    let (cancel, confirm) = dialog_buttons(rect);
    if hit_rect(confirm, x, y) {
        DialogAction::Confirm
    } else if hit_rect(cancel, x, y) {
        DialogAction::Cancel
    } else {
        DialogAction::None
    }
}

// ---------------------------------------------------------- soft / neumorph

pub fn draw_soft_card(gfx: &Gfx, theme: &Theme, rect: Rect, radius: i32, pressed: bool, disabled: bool) {
    if rect.w <= 0 || rect.h <= 0 {
        return;
    }
    let r = if radius <= 0 { RADIUS_LG } else { radius };
    if disabled {
        gfx.rect(rect.x, rect.y, rect.w, rect.h, r, theme.surface_alt);
        return;
    }
    if pressed {
        gfx.rect(rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4, r, theme.surface);
        gfx.rect(rect.x + 4, rect.y + 4, rect.w - 8, rect.h - 8, (r - 4).max(0), theme.surface_alt);
        return;
    }
    gfx.rect(rect.x - 2, rect.y - 2, rect.w + 4, rect.h + 4, r + 2, theme.highlight);
    gfx.rect(rect.x + 4, rect.y + 4, rect.w, rect.h, r, theme.shadow);
    gfx.rect(rect.x, rect.y, rect.w, rect.h, r, theme.surface);
}

// ------------------------------------------------------------ pagination

pub fn draw_pagination(gfx: &Gfx, theme: &Theme, rect: Rect, page: u32, pages: u32, rows_per_page: u32) {
    if rect.w <= 0 || pages == 0 {
        return;
    }
    let cur = page.max(1).min(pages);
    let h = 56;
    let bw = 88;
    let y = rect.y;
    gfx.rect(rect.x, y, rect.w, h, h / 2, theme.surface_alt);
    gfx.rect(rect.x, y, bw, h, h / 2, theme.surface);
    gfx.text_center(rect.x, y, bw, h, "< Prev", 24, false, theme.text, theme.surface);
    gfx.rect(rect.x + rect.w - bw, y, bw, h, h / 2, theme.surface);
    gfx.text_center(rect.x + rect.w - bw, y, bw, h, "Next >", 24, false, theme.text, theme.surface);
    let mut buf = [0u8; 12];
    let n = fmt_u32(cur, &mut buf);
    let s = unsafe { core::str::from_utf8_unchecked(buf.get_unchecked(..n)) };
    let mid = rect.x + bw + (rect.w - bw * 2) / 2;
    gfx.rect(mid - 36, y + 4, 72, h - 8, (h - 8) / 2, theme.surface_inverse);
    gfx.text_center(mid - 36, y + 4, 72, h - 8, s, 26, true, theme.text_inverse, theme.surface_inverse);
    if rows_per_page > 0 {
        let mut rb = [0u8; 12];
        let rn = fmt_u32(rows_per_page, &mut rb);
        let mut k = rn;
        if k + 4 < rb.len() {
            unsafe {
                *rb.get_unchecked_mut(k) = b' '; k += 1;
                *rb.get_unchecked_mut(k) = b'r'; k += 1;
                *rb.get_unchecked_mut(k) = b'o'; k += 1;
                *rb.get_unchecked_mut(k) = b'w'; k += 1;
                *rb.get_unchecked_mut(k) = b's'; k += 1;
            }
            let rs = unsafe { core::str::from_utf8_unchecked(rb.get_unchecked(..k)) };
            gfx.text_center(rect.x, y + h + 8, 160, 48, rs, 24, false, theme.text_muted, theme.background);
        }
    }
}

fn fmt_u32(mut v: u32, buf: &mut [u8]) -> usize {
    if v == 0 {
        buf[0] = b'0';
        return 1;
    }
    let mut tmp = [0u8; 10];
    let mut t = 0usize;
    while v > 0 && t < tmp.len() {
        tmp[t] = b'0' + (v % 10) as u8;
        v /= 10;
        t += 1;
    }
    let mut i = 0usize;
    while i < t && i < buf.len() {
        buf[i] = tmp[t - 1 - i];
        i += 1;
    }
    i
}
