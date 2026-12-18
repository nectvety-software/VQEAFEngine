//! `box_shadow` - 96 box-shadow presets for QEAPP native Rust apps (ABI v7).
//!
//! Port of the getcssscan CSS box-shadow collection. Each preset keeps the
//! CSS layer semantics `dx dy blur spread colour opacity [inset]`. The QEAF
//! canvas is RGB565 without alpha, so a shadow is drawn as nested rounded
//! rectangles blended against the known backdrop.
//!
//! Usage inside `draw()`:
//!
//! ```ignore
//! let preset = box_shadow::preset(9).unwrap();
//! box_shadow::draw(&self.api, card, 24, preset, background);
//! // ... draw the card ...
//! box_shadow::draw_inset(&self.api, card, 24, preset, surface);
//! ```
//!
//! This file is the Rust counterpart of `qeaf_box_shadow.h` in the same
//! .vqe package. Copy it into a project as `src/box_shadow.rs` (declared with
//! `mod box_shadow;`).

use crate::qeapp_sdk::api::{ApiV7, Rect};

/// Deepest preset in the collection.
pub const MAX_LAYERS: usize = 9;
/// Nested rectangles used to approximate one blur.
pub const BLUR_STEPS: i32 = 6;
/// Number of presets in the catalog.
pub const PRESET_COUNT: usize = 96;

/// One CSS shadow layer.
#[derive(Clone, Copy)]
pub struct ShLayer {
    /// Offset on x, CSS px.
    pub dx: i16,
    /// Offset on y, CSS px.
    pub dy: i16,
    /// Blur radius, CSS px.
    pub blur: u16,
    /// Spread radius, CSS px (may be negative).
    pub spread: i16,
    /// RGB565; the CSS alpha lives in `opacity`.
    pub colour: u16,
    /// 0..=255.
    pub opacity: u8,
    /// Outer shadow when false, inset when true.
    pub inset: bool,
}

/// A named group of shadow layers.
#[derive(Clone, Copy)]
pub struct ShPreset {
    /// Site/designer the preset came from, "" when unknown.
    pub credits: &'static str,
    pub layers: &'static [ShLayer],
}

// @generated presets begin
pub const PRESETS: [ShPreset; 96] = [
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 8, blur: 24, spread: 0, colour: 0x94D4, opacity: 51, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 7, blur: 29, spread: 0, colour: 0x630D, opacity: 51, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 2, dy: 2, blur: 3, spread: 0, colour: 0x0000, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 5, blur: 15, spread: 0, colour: 0x0000, opacity: 89, inset: false },
    ] },
    ShPreset { credits: "3drops", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 4, spread: 0, colour: 0x0000, opacity: 41, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 3, blur: 8, spread: 0, colour: 0x0000, opacity: 61, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 8, spread: 0, colour: 0x630C, opacity: 51, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 4, spread: 0, colour: 0x0000, opacity: 41, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 3, colour: 0x3186, opacity: 255, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 3, spread: 0, colour: 0x0000, opacity: 5, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x18E4, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Sketch", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 12, spread: 0, colour: 0x0000, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 54, blur: 55, spread: 0, colour: 0x0000, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: -12, blur: 30, spread: 0, colour: 0x0000, opacity: 31, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 6, spread: 0, colour: 0x0000, opacity: 31, inset: false },
        ShLayer { dx: 0, dy: 12, blur: 13, spread: 0, colour: 0x0000, opacity: 43, inset: false },
        ShLayer { dx: 0, dy: -3, blur: 5, spread: 0, colour: 0x0000, opacity: 23, inset: false },
    ] },
    ShPreset { credits: "Sketch", layers: &[
        ShLayer { dx: 0, dy: 6, blur: 24, spread: 0, colour: 0x0000, opacity: 13, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x0000, opacity: 20, inset: false },
    ] },
    ShPreset { credits: "Sketch", layers: &[
        ShLayer { dx: 0, dy: 10, blur: 36, spread: 0, colour: 0x0000, opacity: 41, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x0000, opacity: 15, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 48, blur: 100, spread: 0, colour: 0x1045, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 50, blur: 100, spread: -20, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -30, colour: 0x0000, opacity: 76, inset: false },
        ShLayer { dx: 0, dy: -2, blur: 6, spread: 0, colour: 0x0927, opacity: 89, inset: true },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 1, spread: 0, colour: 0xFFFF, opacity: 26, inset: true },
        ShLayer { dx: 0, dy: 50, blur: 100, spread: -20, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -30, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 50, blur: 100, spread: -20, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -30, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 50, blur: 100, spread: -20, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -30, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 13, blur: 27, spread: -5, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 16, spread: -8, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 5, spread: -1, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 3, spread: -1, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 20, blur: 30, spread: -10, colour: 0x21C9, opacity: 255, inset: false },
    ] },
    ShPreset { credits: "Stripe", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 2, colour: 0x00A5, opacity: 102, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 6, spread: -1, colour: 0x00A5, opacity: 166, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 0, spread: 0, colour: 0xFFFF, opacity: 20, inset: true },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 6, blur: 12, spread: -2, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 3, blur: 7, spread: -3, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 13, blur: 27, spread: -5, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 16, spread: -8, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -12, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 18, blur: 36, spread: -18, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -12, colour: 0x318B, opacity: 64, inset: true },
        ShLayer { dx: 0, dy: 18, blur: 36, spread: -18, colour: 0x0000, opacity: 76, inset: true },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 50, blur: 100, spread: -20, colour: 0x318B, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 30, blur: 60, spread: -30, colour: 0x0000, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 3, spread: 0, colour: 0x0000, opacity: 31, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x0000, opacity: 61, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 3, blur: 6, spread: 0, colour: 0x0000, opacity: 41, inset: false },
        ShLayer { dx: 0, dy: 3, blur: 6, spread: 0, colour: 0x0000, opacity: 59, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 10, blur: 20, spread: 0, colour: 0x0000, opacity: 48, inset: false },
        ShLayer { dx: 0, dy: 6, blur: 6, spread: 0, colour: 0x0000, opacity: 59, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 14, blur: 28, spread: 0, colour: 0x0000, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 10, blur: 10, spread: 0, colour: 0x0000, opacity: 56, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 19, blur: 38, spread: 0, colour: 0x0000, opacity: 76, inset: false },
        ShLayer { dx: 0, dy: 15, blur: 12, spread: 0, colour: 0x0000, opacity: 56, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x39E8, opacity: 76, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 6, spread: 2, colour: 0x39E8, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Material", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x39E8, opacity: 76, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 3, spread: 1, colour: 0x39E8, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x0000, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x0000, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 3, spread: 0, colour: 0x0000, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x0000, opacity: 15, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 6, spread: -1, colour: 0x0000, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 4, spread: -1, colour: 0x0000, opacity: 15, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 10, blur: 15, spread: -3, colour: 0x0000, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 6, spread: -2, colour: 0x0000, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 20, blur: 25, spread: -5, colour: 0x0000, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 10, blur: 10, spread: -5, colour: 0x0000, opacity: 10, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 25, blur: 50, spread: -12, colour: 0x0000, opacity: 64, inset: false },
    ] },
    ShPreset { credits: "Tailwind CSS", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 4, spread: 0, colour: 0x0000, opacity: 15, inset: true },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 5, spread: 0, colour: 0x0000, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 1, spread: 0, colour: 0x0000, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "Tobias Ahlin", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 4, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 8, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 16, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 32, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 32, blur: 64, spread: 0, colour: 0x0000, opacity: 18, inset: false },
    ] },
    ShPreset { credits: "Tobias Ahlin", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 1, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 2, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 4, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 8, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 32, blur: 16, spread: 0, colour: 0x0000, opacity: 23, inset: false },
    ] },
    ShPreset { credits: "feedback.fish", layers: &[
        ShLayer { dx: 0, dy: 18, blur: 50, spread: -10, colour: 0x0000, opacity: 51, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 10, blur: 50, spread: 0, colour: 0x0000, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 3, blur: 5, spread: 0, colour: 0x0000, opacity: 10, inset: false },
    ] },
    ShPreset { credits: "Alligator", layers: &[
        ShLayer { dx: -5, dy: 5, blur: 0, spread: 0, colour: 0xE974, opacity: 102, inset: false },
        ShLayer { dx: -10, dy: 10, blur: 0, spread: 0, colour: 0xE974, opacity: 76, inset: false },
        ShLayer { dx: -15, dy: 15, blur: 0, spread: 0, colour: 0xE974, opacity: 51, inset: false },
        ShLayer { dx: -20, dy: 20, blur: 0, spread: 0, colour: 0xE974, opacity: 26, inset: false },
        ShLayer { dx: -25, dy: 25, blur: 0, spread: 0, colour: 0xE974, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "Alligator", layers: &[
        ShLayer { dx: 0, dy: 5, blur: 0, spread: 0, colour: 0xE974, opacity: 102, inset: false },
        ShLayer { dx: 0, dy: 10, blur: 0, spread: 0, colour: 0xE974, opacity: 76, inset: false },
        ShLayer { dx: 0, dy: 15, blur: 0, spread: 0, colour: 0xE974, opacity: 51, inset: false },
        ShLayer { dx: 0, dy: 20, blur: 0, spread: 0, colour: 0xE974, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 25, blur: 0, spread: 0, colour: 0xE974, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "Alligator", layers: &[
        ShLayer { dx: 5, dy: 5, blur: 0, spread: 0, colour: 0xE974, opacity: 102, inset: false },
        ShLayer { dx: 10, dy: 10, blur: 0, spread: 0, colour: 0xE974, opacity: 76, inset: false },
        ShLayer { dx: 15, dy: 15, blur: 0, spread: 0, colour: 0xE974, opacity: 51, inset: false },
        ShLayer { dx: 20, dy: 20, blur: 0, spread: 0, colour: 0xE974, opacity: 26, inset: false },
        ShLayer { dx: 25, dy: 25, blur: 0, spread: 0, colour: 0xE974, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 1, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 2, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 4, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 8, spread: 0, colour: 0x0000, opacity: 18, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 16, spread: 0, colour: 0x0000, opacity: 18, inset: false },
    ] },
    ShPreset { credits: "pqina.nl/doka", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 25, spread: 0, colour: 0x422A, opacity: 69, inset: false },
        ShLayer { dx: 0, dy: 25, blur: 1, spread: 0, colour: 0x53D6, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 2, spread: 0, colour: 0x0000, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "Github", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 0, spread: 0, colour: 0x18E4, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 0, spread: 0, colour: 0xFFFF, opacity: 64, inset: true },
    ] },
    ShPreset { credits: "Github", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 3, colour: 0x033A, opacity: 76, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 4, spread: 0, colour: 0x08E4, opacity: 31, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 16, spread: 0, colour: 0x08E4, opacity: 82, inset: false },
    ] },
    ShPreset { credits: "Facebook", layers: &[
        ShLayer { dx: 0, dy: 12, blur: 28, spread: 0, colour: 0x0000, opacity: 51, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 4, spread: 0, colour: 0x0000, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0xFFFF, opacity: 13, inset: true },
    ] },
    ShPreset { credits: "Shopify", layers: &[
        ShLayer { dx: 0, dy: 5, blur: 15, spread: 0, colour: 0x0000, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Shopify", layers: &[
        ShLayer { dx: 0, dy: 10, blur: 10, spread: -10, colour: 0x2104, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "Fossheim", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 2, colour: 0x001F, opacity: 255, inset: true },
        ShLayer { dx: 10, dy: -10, blur: 0, spread: -3, colour: 0xFFFF, opacity: 255, inset: false },
        ShLayer { dx: 10, dy: -10, blur: 0, spread: 0, colour: 0x1DE3, opacity: 255, inset: false },
        ShLayer { dx: 20, dy: -20, blur: 0, spread: -3, colour: 0xFFFF, opacity: 255, inset: false },
        ShLayer { dx: 20, dy: -20, blur: 0, spread: 0, colour: 0xFEA2, opacity: 255, inset: false },
        ShLayer { dx: 30, dy: -30, blur: 0, spread: -3, colour: 0xFFFF, opacity: 255, inset: false },
        ShLayer { dx: 30, dy: -30, blur: 0, spread: 0, colour: 0xFCCA, opacity: 255, inset: false },
        ShLayer { dx: 40, dy: -40, blur: 0, spread: -3, colour: 0xFFFF, opacity: 255, inset: false },
        ShLayer { dx: 40, dy: -40, blur: 0, spread: 0, colour: 0xFAAA, opacity: 255, inset: false },
    ] },
    ShPreset { credits: "Fossheim", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 3, colour: 0x52DF, opacity: 255, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 6, colour: 0x1DE3, opacity: 255, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 9, colour: 0xFEA2, opacity: 255, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 12, colour: 0xFCCA, opacity: 255, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 15, colour: 0xFAAA, opacity: 255, inset: false },
    ] },
    ShPreset { credits: "boxshadows.com", layers: &[
        ShLayer { dx: 3, dy: 3, blur: 6, spread: 0, colour: 0xC6DC, opacity: 255, inset: true },
        ShLayer { dx: -3, dy: -3, blur: 6, spread: 1, colour: 0xFFFF, opacity: 128, inset: true },
    ] },
    ShPreset { credits: "boxshadows.com", layers: &[
        ShLayer { dx: 6, dy: 2, blur: 16, spread: 0, colour: 0x8517, opacity: 122, inset: false },
        ShLayer { dx: -6, dy: -2, blur: 16, spread: 0, colour: 0xFFFF, opacity: 204, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 0, spread: 0, colour: 0x1083, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 0, spread: 0, colour: 0x1083, opacity: 13, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 8, spread: 0, colour: 0x1083, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 16, spread: 0, colour: 0x1083, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 16, spread: 0, colour: 0x1083, opacity: 13, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 32, spread: 0, colour: 0x1083, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 16, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 32, spread: 0, colour: 0x1083, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 0, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 24, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 48, spread: 0, colour: 0x1083, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 16, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 24, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 56, spread: 0, colour: 0x1083, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "box-shadows.co", layers: &[
        ShLayer { dx: 0, dy: 8, blur: 24, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 56, spread: 0, colour: 0x1083, opacity: 26, inset: false },
        ShLayer { dx: 0, dy: 24, blur: 80, spread: 0, colour: 0x1083, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "10er.app", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 5, spread: 0, colour: 0x318C, opacity: 38, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 1, spread: 0, colour: 0x0000, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "wip.chat", layers: &[
        ShLayer { dx: 0, dy: 15, blur: 25, spread: 0, colour: 0x0000, opacity: 38, inset: false },
        ShLayer { dx: 0, dy: 5, blur: 10, spread: 0, colour: 0x0000, opacity: 13, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 2, dy: 2, blur: 3, spread: 0, colour: 0x0000, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Airbnb", layers: &[
        ShLayer { dx: 0, dy: 3, blur: 3, spread: 0, colour: 0x0000, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Airbnb", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 12, spread: 0, colour: 0x0000, opacity: 20, inset: false },
    ] },
    ShPreset { credits: "Airbnb", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 8, spread: 0, colour: 0x0000, opacity: 38, inset: false },
    ] },
    ShPreset { credits: "Airbnb", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 4, spread: 0, colour: 0x0000, opacity: 46, inset: false },
    ] },
    ShPreset { credits: "ls.graphics", layers: &[
        ShLayer { dx: -4, dy: 9, blur: 25, spread: -6, colour: 0x0000, opacity: 26, inset: false },
    ] },
    ShPreset { credits: "ls.graphics", layers: &[
        ShLayer { dx: 0, dy: 60, blur: 40, spread: -7, colour: 0x0000, opacity: 51, inset: false },
    ] },
    ShPreset { credits: "Lonely Planet", layers: &[
        ShLayer { dx: 0, dy: 30, blur: 90, spread: 0, colour: 0x0000, opacity: 102, inset: false },
    ] },
    ShPreset { credits: "Mac", layers: &[
        ShLayer { dx: 0, dy: 22, blur: 70, spread: 4, colour: 0x0000, opacity: 143, inset: false },
    ] },
    ShPreset { credits: "Mac", layers: &[
        ShLayer { dx: 0, dy: 20, blur: 30, spread: 0, colour: 0x0000, opacity: 51, inset: false },
    ] },
    ShPreset { credits: "Mac", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0xFFFF, opacity: 51, inset: true },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x0000, opacity: 230, inset: false },
    ] },
    ShPreset { credits: "pqina.nl/doka", layers: &[
        ShLayer { dx: 0, dy: 625, blur: 625, spread: 0, colour: 0x0000, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 125, blur: 5, spread: 0, colour: 0x0000, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0xFFFF, opacity: 26, inset: true },
    ] },
    ShPreset { credits: "Typedream", layers: &[
        ShLayer { dx: 0, dy: 3, blur: 12, spread: 0, colour: 0x0000, opacity: 23, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: -23, blur: 25, spread: 0, colour: 0x0000, opacity: 43, inset: true },
        ShLayer { dx: 0, dy: -36, blur: 30, spread: 0, colour: 0x0000, opacity: 38, inset: true },
        ShLayer { dx: 0, dy: -79, blur: 40, spread: 0, colour: 0x0000, opacity: 26, inset: true },
        ShLayer { dx: 0, dy: 2, blur: 1, spread: 0, colour: 0x0000, opacity: 15, inset: false },
        ShLayer { dx: 0, dy: 4, blur: 2, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 8, blur: 4, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 16, blur: 8, spread: 0, colour: 0x0000, opacity: 23, inset: false },
        ShLayer { dx: 0, dy: 32, blur: 16, spread: 0, colour: 0x0000, opacity: 23, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 25, blur: 20, spread: -20, colour: 0x0000, opacity: 115, inset: false },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 2, blur: 4, spread: 0, colour: 0x0000, opacity: 102, inset: false },
        ShLayer { dx: 0, dy: 7, blur: 13, spread: -3, colour: 0x0000, opacity: 76, inset: false },
        ShLayer { dx: 0, dy: -3, blur: 0, spread: 0, colour: 0x0000, opacity: 51, inset: true },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x0000, opacity: 13, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0xCE9A, opacity: 255, inset: true },
    ] },
    ShPreset { credits: "", layers: &[
        ShLayer { dx: 0, dy: -50, blur: 36, spread: -28, colour: 0x0000, opacity: 89, inset: true },
    ] },
    ShPreset { credits: "Trello", layers: &[
        ShLayer { dx: 0, dy: 1, blur: 1, spread: 0, colour: 0x08E8, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 1, spread: 1, colour: 0x08E8, opacity: 33, inset: false },
    ] },
    ShPreset { credits: "Trello", layers: &[
        ShLayer { dx: 0, dy: 4, blur: 8, spread: -2, colour: 0x08E8, opacity: 64, inset: false },
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x08E8, opacity: 20, inset: false },
    ] },
    ShPreset { credits: "Antimetal", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x09EF, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 1, spread: 5, colour: 0x2988, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 3, blur: 3, spread: -2, colour: 0x2988, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 6, blur: 6, spread: -3, colour: 0x2988, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 12, blur: 12, spread: -6, colour: 0x09EF, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 24, blur: 24, spread: -12, colour: 0x09EF, opacity: 10, inset: false },
    ] },
    ShPreset { credits: "Antimetal", layers: &[
        ShLayer { dx: 0, dy: 0, blur: 0, spread: 1, colour: 0x09EF, opacity: 15, inset: false },
        ShLayer { dx: 0, dy: 1, blur: 1, spread: 5, colour: 0x2988, opacity: 8, inset: false },
        ShLayer { dx: 0, dy: 2, blur: 2, spread: -1, colour: 0x2988, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 3, blur: 3, spread: -2, colour: 0x2988, opacity: 10, inset: false },
        ShLayer { dx: 0, dy: 5, blur: 5, spread: -2, colour: 0x2988, opacity: 8, inset: false },
        ShLayer { dx: 0, dy: 10, blur: 10, spread: -5, colour: 0x2988, opacity: 8, inset: false },
        ShLayer { dx: 0, dy: 24, blur: 24, spread: -8, colour: 0x2988, opacity: 8, inset: false },
    ] },
];
// @generated presets end

/// Preset by index, or `None` when out of range.
pub fn preset(index: usize) -> Option<&'static ShPreset> {
    PRESETS.get(index)
}

fn expand5(value: u16) -> i32 {
    let v = value as i32;
    (v << 3) | (v >> 2)
}

fn expand6(value: u16) -> i32 {
    let v = value as i32;
    (v << 2) | (v >> 4)
}

fn pack(r: i32, g: i32, b: i32) -> u16 {
    ((r as u16) << 11) | ((g as u16) << 5) | (b as u16)
}

/// Linear blend `a -> b` by `num/den` (integer maths, no floats).
pub fn blend(a: u16, b: u16, num: u32, den: u32) -> u16 {
    if den == 0 {
        return a;
    }
    let num = if num > den { den } else { num };
    let ar = expand5((a >> 11) & 0x1F);
    let ag = expand6((a >> 5) & 0x3F);
    let ab = expand5(a & 0x1F);
    let br = expand5((b >> 11) & 0x1F);
    let bg = expand6((b >> 5) & 0x3F);
    let bb = expand5(b & 0x1F);
    let r = ar + (br - ar) * num as i32 / den as i32;
    let g = ag + (bg - ag) * num as i32 / den as i32;
    let b = ab + (bb - ab) * num as i32 / den as i32;
    pack(r, g, b)
}

fn fill(api: &ApiV7, x: i32, y: i32, w: i32, h: i32, radius: i32, colour: u16) {
    if w <= 0 || h <= 0 {
        return;
    }
    let radius = radius.min(w / 2).min(h / 2).max(0);
    unsafe {
        let _ = api.fill_rounded_rect(x, y, w, h, radius, colour);
    }
}

/// Bounds an outer shadow can touch, for layout/clearing.
pub fn bounds(rect: Rect, preset: &ShPreset) -> Rect {
    let mut reach = 0;
    for layer in preset.layers {
        if layer.inset {
            continue;
        }
        let dx = if layer.dx < 0 { -layer.dx as i32 } else { layer.dx as i32 };
        let dy = if layer.dy < 0 { -layer.dy as i32 } else { layer.dy as i32 };
        let r = (layer.blur as i32 + layer.spread as i32).max(0);
        reach = reach.max(dx + r).max(dy + r);
    }
    Rect { x: rect.x - reach, y: rect.y - reach, w: rect.w + reach * 2, h: rect.h + reach * 2 }
}

/// Draws the outer layers of `preset` under an element. Call before drawing
/// the element so its fill covers the solid core of the shadow.
pub fn draw(api: &ApiV7, rect: Rect, radius: i32, preset: &ShPreset, backdrop: u16) {
    for layer in preset.layers {
        if layer.inset {
            continue;
        }
        let x = rect.x + layer.dx as i32 - layer.spread as i32;
        let y = rect.y + layer.dy as i32 - layer.spread as i32;
        let w = rect.w + layer.spread as i32 * 2;
        let h = rect.h + layer.spread as i32 * 2;
        let r = radius + layer.spread as i32;
        if w <= 0 || h <= 0 {
            continue;
        }
        let steps = if layer.blur > 0 { BLUR_STEPS } else { 0 };
        let mut step = steps;
        while step >= 0 {
            let grow = if steps > 0 { layer.blur as i32 * step / steps } else { 0 };
            let left = steps - step;
            let weight = (left * left * 255) / ((steps + 1) * (steps + 1));
            let alpha = layer.opacity as u32 * weight as u32 / 255;
            fill(api, x - grow, y - grow, w + grow * 2, h + grow * 2,
                 r + grow, blend(backdrop, layer.colour, alpha, 255));
            step -= 1;
        }
    }
}

/// Draws the inset layers over an element already filled with `fill_colour`.
pub fn draw_inset(api: &ApiV7, rect: Rect, radius: i32, preset: &ShPreset, fill_colour: u16) {
    for layer in preset.layers {
        if !layer.inset {
            continue;
        }
        let steps = if layer.blur > 0 { BLUR_STEPS } else { 0 };
        let mut step = 0;
        while step <= steps {
            let inside = if steps > 0 { layer.blur as i32 * step / steps } else { 0 };
            let left = steps - step;
            let weight = (left * left * 255) / ((steps + 1) * (steps + 1));
            let alpha = layer.opacity as u32 * weight as u32 / 255;
            let band = if steps > 0 { layer.blur as i32 / steps + 1 } else { 1 };
            let outer = Rect {
                x: rect.x + layer.dx as i32 + inside,
                y: rect.y + layer.dy as i32 + inside,
                w: rect.w - inside * 2,
                h: rect.h - inside * 2,
            };
            if outer.w <= 0 || outer.h <= 0 {
                step += 1;
                continue;
            }
            let inner = Rect { x: outer.x + band, y: outer.y + band, w: outer.w - band * 2, h: outer.h - band * 2 };
            fill(api, outer.x, outer.y, outer.w, outer.h, radius - inside,
                 blend(fill_colour, layer.colour, alpha, 255));
            fill(api, inner.x, inner.y, inner.w, inner.h, radius - inside - band, fill_colour);
            step += 1;
        }
    }
}
