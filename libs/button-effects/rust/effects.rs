//! `effects` - a small Material 3 button-effects library for QEAPP (ABI v7).
//!
//! The runtime API is immediate-mode and the canvas is RGB565 with no alpha
//! channel, so every translucent layer is an explicit integer blend against
//! the surface that will be painted underneath it. Effects are fixed-capacity
//! and allocation-free: each button owns a small inline array of drops.
//!
//! Effects provided:
//! - Material 3 state layer: 8 % hover, 12 % press / toggle.
//! - Water-drop ripple: a ring plus a shrinking head that grows from the
//!   touch point while the finger is down.
//! - Splash: a fast ring with three satellite droplets when the finger lifts.
//! - Elevation response and a 2 px press inset.

use crate::qeapp_sdk::api::{ApiV7, TEXT_WEIGHT_BOLD, TEXT_WEIGHT_REGULAR};

pub use crate::qeapp_sdk::api::Rect;

/// Canvas width in app coordinates.
pub const CANVAS_W: i32 = 720;
/// Canvas height in app coordinates.
pub const CANVAS_H: i32 = 1560;

/// Colours mirrored from `framework/application_api/qeaf_material.h`.
pub mod palette {
    use super::rgb;

    pub const PRIMARY: u16 = rgb(11, 87, 208);
    pub const ON_PRIMARY: u16 = rgb(255, 255, 255);
    pub const PRIMARY_CONTAINER: u16 = rgb(222, 235, 255);
    pub const ON_PRIMARY_CONTAINER: u16 = rgb(13, 54, 120);
    pub const SURFACE: u16 = rgb(255, 255, 255);
    pub const SURFACE_VARIANT: u16 = rgb(242, 246, 252);
    pub const BACKGROUND: u16 = rgb(248, 250, 253);
    pub const ON_SURFACE: u16 = rgb(27, 27, 31);
    pub const ON_VARIANT: u16 = rgb(95, 99, 104);
    pub const OUTLINE: u16 = rgb(218, 220, 224);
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
    let mix = |x: u8, y: u8| -> u16 {
        let x = x as u32;
        let y = y as u32;
        (x + (y - x) * num / den) as u16
    };
    let r = mix(ar, br) as u8;
    let g = mix(ag, bg) as u8;
    let b = mix(ab, bb) as u8;
    rgb(r, g, b)
}

fn lerp(a: i32, b: i32, t: i32, max: i32) -> i32 {
    if max <= 0 {
        return a;
    }
    a + (b - a) * t / max
}

/// Cubic ease-out on a 0..=255 progress value.
pub fn ease_out(t: u8) -> u8 {
    let t = t as i32;
    let inv = 255 - t;
    (255 - inv * inv * inv / (255 * 255)) as u8
}

/// Quadratic fade-out: opaque at 0, gone at 255.
fn fade(t: u8) -> u8 {
    let inv = 255 - t as i32;
    (inv * inv / 255) as u8
}

fn isqrt(value: u32) -> u32 {
    let mut n = value;
    let mut res = 0u32;
    let mut bit = 1u32 << 30;
    while bit > n {
        bit >>= 2;
    }
    while bit != 0 {
        if n >= res + bit {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    res
}

// ---------------------------------------------------------------- graphics

/// Thin wrapper over the ABI v7 drawing calls used by the library.
pub struct Gfx<'a> {
    pub api: &'a ApiV7,
}

impl<'a> Gfx<'a> {
    pub fn new(api: &'a ApiV7) -> Self {
        Self { api }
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

    /// Ring: an outer disc with an inner disc punched out by overdrawing the
    /// colour underneath. `under` must be the surface behind the ring.
    pub fn ring(&self, cx: i32, cy: i32, radius: i32, thickness: i32, colour: u16, under: u16) {
        if radius <= 1 || thickness <= 0 {
            return;
        }
        self.circle(cx, cy, radius, colour);
        let inner = radius - thickness;
        if inner > 0 {
            self.circle(cx, cy, inner, under);
        }
    }

    /// Pill (fully rounded) rectangle.
    pub fn pill(&self, r: Rect, colour: u16) {
        self.rect(r.x, r.y, r.w, r.h, r.h / 2, colour);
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
        let weight = if bold { TEXT_WEIGHT_BOLD } else { TEXT_WEIGHT_REGULAR };
        unsafe {
            let _ = self.api.draw_text_ex(x, y, text, size_px, weight, fg, bg);
        }
    }

    pub fn text_width(&self, text: &str, size_px: u32) -> i32 {
        unsafe {
            self.api
                .measure_text(text, size_px)
                .map(|metrics| metrics.width)
                .unwrap_or(0)
        }
    }

    /// Draws `text` centered inside `r`; `bg` must match the surface behind.
    pub fn text_centered(&self, r: Rect, text: &str, size_px: u32, bold: bool, fg: u16, bg: u16) {
        if text.is_empty() {
            return;
        }
        let w = self.text_width(text, size_px);
        let scale = ((size_px / 8).max(1)) as i32;
        let x = r.x + (r.w - w) / 2;
        let y = r.y + (r.h - scale * 8) / 2;
        self.text(x, y, text, size_px, bold, fg, bg);
    }
}

// ------------------------------------------------------------------- drops

/// Total lifetime of a press ripple.
pub const RIPPLE_LIFETIME_MS: u32 = 520;
/// Total lifetime of a release splash.
pub const SPLASH_LIFETIME_MS: u32 = 420;
/// State-layer transition duration.
pub const STATE_ANIM_MS: u32 = 120;

/// Which water effect a drop plays.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum DropKind {
    /// Growing ring + head while the finger is down.
    Ripple,
    /// Fast ring + satellite droplets when the finger lifts.
    Splash,
}

/// One live water effect anchored at a canvas position.
#[derive(Clone, Copy)]
pub struct Drop {
    pub kind: DropKind,
    pub x: i32,
    pub y: i32,
    pub age_ms: u32,
}

impl Drop {
    pub fn new(kind: DropKind, x: i32, y: i32) -> Self {
        Self { kind, x, y, age_ms: 0 }
    }

    /// Builder used by static gallery previews.
    pub fn with_age(mut self, age_ms: u32) -> Self {
        self.age_ms = age_ms;
        self
    }

    pub fn lifetime(&self) -> u32 {
        match self.kind {
            DropKind::Ripple => RIPPLE_LIFETIME_MS,
            DropKind::Splash => SPLASH_LIFETIME_MS,
        }
    }

    pub fn alive(&self) -> bool {
        self.age_ms < self.lifetime()
    }

    /// 0..=255 progress through the drop's lifetime.
    pub fn phase(&self) -> u8 {
        let lifetime = self.lifetime();
        if lifetime == 0 {
            return 255;
        }
        let value = self.age_ms * 255 / lifetime;
        if value > 255 {
            255
        } else {
            value as u8
        }
    }

    /// Advances the drop; returns false once it has expired.
    pub fn advance(&mut self, dt_ms: u32) -> bool {
        self.age_ms = self.age_ms.saturating_add(dt_ms);
        self.alive()
    }
}

/// Largest ring radius that still fits inside `bounds` around `(x, y)`.
fn max_radius(bounds: Rect, x: i32, y: i32) -> i32 {
    let margin = 8;
    let left = x - bounds.x - margin;
    let right = bounds.x + bounds.w - x - margin;
    let top = y - bounds.y - margin;
    let bottom = bounds.y + bounds.h - y - margin;
    let mut radius = left.min(right).min(top).min(bottom);
    if radius < 0 {
        radius = 0;
    }
    radius
}

/// Paints one drop. `base` is the current button colour under it and `on` is
/// the content colour used for the water tint.
pub fn draw_drop(gfx: &Gfx, drop: &Drop, bounds: Rect, base: u16, on: u16) {
    let phase = drop.phase();
    let max_r = max_radius(bounds, drop.x, drop.y);
    if max_r < 10 {
        return;
    }
    let fade_alpha = fade(phase) as u32 * 200 / 255;
    match drop.kind {
        DropKind::Ripple => {
            let grow = ease_out((phase as i32 * 255 / 200).min(255) as u8);
            let radius = lerp(10, max_r, grow as i32, 255);
            // Trailing ring first, then the leading ring, head last.
            let trail_r = radius * 3 / 5;
            gfx.ring(
                drop.x,
                drop.y,
                trail_r,
                2,
                blend(base, on, fade_alpha * 2 / 3, 255),
                base,
            );
            gfx.ring(
                drop.x,
                drop.y,
                radius,
                4,
                blend(base, on, fade_alpha, 255),
                base,
            );
            let head_r = 6 + lerp(10, 0, phase as i32, 255);
            gfx.circle(drop.x, drop.y, head_r, blend(base, on, fade_alpha * 3 / 4, 255));
        }
        DropKind::Splash => {
            let grow = ease_out(phase);
            let radius = lerp(8, max_r, grow as i32, 255);
            let alpha = (255 - phase as i32) * 200 / 255;
            let colour = blend(base, on, alpha as u32, 255);
            gfx.ring(drop.x, drop.y, radius, 3, colour, base);
            // Three satellite droplets thrown out by the splash.
            let satellite = 5 - 3 * phase as i32 / 255;
            let dist = radius;
            gfx.circle(drop.x + dist, drop.y, satellite, colour);
            gfx.circle(drop.x - dist / 2, drop.y + dist * 3 / 4, satellite, colour);
            gfx.circle(drop.x - dist / 2, drop.y - dist * 3 / 4, satellite, colour);
        }
    }
}

// ------------------------------------------------------------------ button

/// Material 3 button style.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Style {
    Filled,
    Tonal,
    Outlined,
    Text,
}

impl Style {
    fn container(self) -> Option<u16> {
        match self {
            Style::Filled => Some(palette::PRIMARY),
            Style::Tonal => Some(palette::PRIMARY_CONTAINER),
            Style::Outlined | Style::Text => None,
        }
    }

    fn content(self) -> u16 {
        match self {
            Style::Filled => palette::ON_PRIMARY,
            Style::Tonal => palette::ON_PRIMARY_CONTAINER,
            Style::Outlined | Style::Text => palette::PRIMARY,
        }
    }

    fn elevation(self) -> u32 {
        match self {
            Style::Filled => 1,
            _ => 0,
        }
    }
}

/// Maximum simultaneously live drops per button.
pub const MAX_DROPS: usize = 8;

/// Interactive state + animation for one button.
#[derive(Clone, Copy)]
pub struct ButtonFx {
    pub rect: Rect,
    pub pressed: bool,
    pub hovered: bool,
    pub toggled: bool,
    press_x: i32,
    press_y: i32,
    state_pct: u8,
    drops: [Drop; MAX_DROPS],
    drop_count: usize,
}

impl ButtonFx {
    pub fn new(rect: Rect) -> Self {
        Self {
            rect,
            pressed: false,
            hovered: false,
            toggled: false,
            press_x: rect.x + rect.w / 2,
            press_y: rect.y + rect.h / 2,
            state_pct: 0,
            drops: [Drop::new(DropKind::Ripple, 0, 0); MAX_DROPS],
            drop_count: 0,
        }
    }

    pub fn hit(&self, x: i32, y: i32) -> bool {
        x >= self.rect.x
            && x < self.rect.x + self.rect.w
            && y >= self.rect.y
            && y < self.rect.y + self.rect.h
    }

    /// Finger down: starts a ripple at the touch point.
    pub fn down(&mut self, x: i32, y: i32) {
        self.pressed = true;
        self.press_x = x;
        self.press_y = y;
        self.push_drop(Drop::new(DropKind::Ripple, x, y));
    }

    /// Finger up: ends the ripple with a splash. Returns true when the release
    /// happened inside the button (a click).
    pub fn up(&mut self, x: i32, y: i32) -> bool {
        if !self.pressed {
            return false;
        }
        self.pressed = false;
        self.push_drop(Drop::new(DropKind::Splash, x, y));
        self.hit(x, y)
    }

    /// Emulated hover: desktop previews and post-release touch positions.
    pub fn set_hover(&mut self, x: i32, y: i32) {
        self.hovered = self.hit(x, y);
    }

    pub fn clear_hover(&mut self) {
        self.hovered = false;
    }

    pub fn push_drop(&mut self, drop: Drop) {
        // `drop_count <= MAX_DROPS` is an invariant of this type, so the
        // unchecked writes below cannot go out of bounds. Indexing with `[]`
        // would emit a bounds-check panic, and a native module has no libc to
        // resolve `core::panicking::panic_bounds_check` against.
        unsafe {
            if self.drop_count < MAX_DROPS {
                *self.drops.get_unchecked_mut(self.drop_count) = drop;
                self.drop_count += 1;
            } else {
                // Full: recycle the oldest slot.
                *self.drops.get_unchecked_mut(0) = drop;
            }
        }
    }

    pub fn drops(&self) -> &[Drop] {
        unsafe { core::slice::from_raw_parts(self.drops.as_ptr(), self.drop_count) }
    }

    /// Jumps the state layer to its target, for static gallery previews.
    pub fn settle(&mut self) {
        self.state_pct = self.target_state();
    }

    fn target_state(&self) -> u8 {
        if self.pressed {
            12
        } else if self.toggled {
            12
        } else if self.hovered {
            8
        } else {
            0
        }
    }

    /// Advances animations and drops by `dt_ms`.
    pub fn tick(&mut self, dt_ms: u32) {
        let target = self.target_state() as i32;
        let current = self.state_pct as i32;
        let step = (STATE_ANIM_MS.max(1)) as i32;
        let delta = (target - current) * (dt_ms.min(step as u32) as i32) / step;
        let next = if delta.abs() >= 1 {
            current + delta
        } else if target != current {
            current + if target > current { 1 } else { -1 }
        } else {
            target
        };
        let next = if next < 0 {
            0
        } else if next > 12 {
            12
        } else {
            next
        };
        self.state_pct = next as u8;

        let mut write = 0;
        for read in 0..self.drop_count {
            // `read` and `write` are both < drop_count <= MAX_DROPS.
            unsafe {
                let mut drop = *self.drops.get_unchecked(read);
                if drop.advance(dt_ms) {
                    *self.drops.get_unchecked_mut(write) = drop;
                    write += 1;
                }
            }
        }
        self.drop_count = write;
    }

    /// Rect actually painted (2 px inset while pressed).
    pub fn visual_rect(&self) -> Rect {
        if self.pressed {
            Rect {
                x: self.rect.x + 2,
                y: self.rect.y + 2,
                w: self.rect.w - 4,
                h: self.rect.h - 4,
            }
        } else {
            self.rect
        }
    }
}

/// Draws a full Material button with its state layer and water effects.
///
/// `backdrop` is the colour behind the button, needed for styles without a
/// container so the label background stays seamless.
pub fn draw_button(
    gfx: &Gfx,
    fx: &ButtonFx,
    style: Style,
    label: &str,
    text_size: u32,
    backdrop: u16,
) {
    let rect = fx.visual_rect();
    let radius = rect.h / 2;
    let content = style.content();
    let container = style.container().unwrap_or(backdrop);
    let base = blend(container, content, fx.state_pct as u32, 100);

    let mut elevation = style.elevation();
    if fx.hovered && !fx.pressed {
        elevation += 1;
    }
    if fx.pressed && elevation > 0 {
        elevation -= 1;
    }
    if elevation > 0 {
        unsafe {
            let _ = gfx.api.draw_elevation(rect.x, rect.y, rect.w, rect.h, radius, elevation);
        }
    }

    if style.container().is_some() || fx.state_pct > 0 {
        gfx.pill(rect, base);
    }

    for drop in fx.drops() {
        draw_drop(gfx, drop, rect, base, content);
    }

    if style == Style::Outlined {
        gfx.pill(rect, palette::OUTLINE);
        let inner = Rect { x: rect.x + 2, y: rect.y + 2, w: rect.w - 4, h: rect.h - 4 };
        gfx.pill(inner, base);
        // Re-draw drops clipped to the inner pill so the border stays clean.
        for drop in fx.drops() {
            draw_drop(gfx, drop, inner, base, content);
        }
    }

    gfx.text_centered(rect, label, text_size, true, content, base);
}
