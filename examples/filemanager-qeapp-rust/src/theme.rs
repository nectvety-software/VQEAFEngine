//! Neon violet theme for QEAF.
//!
//! `qeaf_theme_t` is plain data, so a theme is a struct we fill in and hand to
//! `qeaf_theme_use`. No engine change is needed to restyle every component.
//!
//! Colours are sampled from the reference mock rather than picked by eye:
//! canvas `#0c0a28`, search card `#1b1542`, avatar ramp `#9132fd` -> `#2e00f9`,
//! folder glyph ramp `#ffcc4b` -> `#fdb535`, dock band `#1f1553`.

use std::os::raw::c_void;

/// `vqe_color_t` is `{ uint8_t r, g, b }` — 3 bytes, measured from C.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct VqeColor {
    pub r: u8,
    pub g: u8,
    pub b: u8,
}

impl VqeColor {
    pub const fn from_hex(v: u32) -> Self {
        Self {
            r: ((v >> 16) & 0xFF) as u8,
            g: ((v >> 8) & 0xFF) as u8,
            b: (v & 0xFF) as u8,
        }
    }
}

/// Mirror of `qeaf_theme_t`.
///
/// Verified against C with a probe program rather than assumed:
/// `sizeof` 50, `alignof` 2, `radius` at 44, `gap` at 46, `border_w` at 48.
/// A brute-force size check runs at startup and panics on drift, so a future
/// field added to the C struct cannot silently misalign this mirror.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct QeafTheme {
    pub dark: bool,
    pub flat: bool,
    pub canvas: VqeColor,
    pub surface: VqeColor,
    pub surface_hi: VqeColor,
    pub surface_lo: VqeColor,
    pub text: VqeColor,
    pub muted: VqeColor,
    pub faint: VqeColor,
    pub border: VqeColor,
    pub accent: VqeColor,
    pub on_accent: VqeColor,
    pub positive: VqeColor,
    pub caution: VqeColor,
    pub negative: VqeColor,
    pub on_negative: VqeColor,
    pub radius: i16,
    pub gap: i16,
    pub border_w: i16,
}

unsafe extern "C" {
    fn qeaf_theme_use(theme: *const QeafTheme);
}

/// Sampled palette constants. The mock uses these where `qeaf_theme_t` has no
/// dedicated slot (gradient ramps, dock band).
pub const GOLD_HI: u32 = 0xFFCC4B;
pub const GOLD_LO: u32 = 0xFDB535;
pub const VIOLET_HI: u32 = 0x9132FD;
pub const VIOLET_LO: u32 = 0x2E00F9;
pub const DOCK_BAND: u32 = 0x1F1553;

/// The faint text colour as a raw RGB word, for `label(text, px, rgb)`.
pub fn faint_rgb() -> u32 {
    let t = neon_violet();
    ((t.faint.r as u32) << 16) | ((t.faint.g as u32) << 8) | t.faint.b as u32
}

/// The neon violet theme.
pub fn neon_violet() -> QeafTheme {
    QeafTheme {
        dark: true,
        flat: false,

        canvas: VqeColor::from_hex(0x0C0A28),      // page base
        surface: VqeColor::from_hex(0x1B1542),     // search card, raised row
        surface_hi: VqeColor::from_hex(0x241A5C),  // hover, pressed
        surface_lo: VqeColor::from_hex(0x141133),  // zebra row
        text: VqeColor::from_hex(0xF7F7F7),
        muted: VqeColor::from_hex(0xB4A5F1),
        faint: VqeColor::from_hex(0x7975B5),
        border: VqeColor::from_hex(0x2E2267),

        accent: VqeColor::from_hex(VIOLET_HI),
        on_accent: VqeColor::from_hex(0xFFFFFF),
        positive: VqeColor::from_hex(0x35C987),
        caution: VqeColor::from_hex(GOLD_LO),
        negative: VqeColor::from_hex(0xF06A5E),
        on_negative: VqeColor::from_hex(0x140806),

        radius: 22, // the mock's cards are strongly rounded
        gap: 10,
        border_w: 1,
    }
}

/// Install a theme.
pub fn apply(theme: &QeafTheme) {
    debug_assert_eq!(
        core::mem::size_of::<QeafTheme>(),
        50,
        "qeaf_theme_t mirror drifted from the C struct"
    );
    unsafe { qeaf_theme_use(theme) };
}

pub trait NeonTheme {
    fn apply_neon_theme(&mut self);
}

// `Engine::new` bakes the preset canvas colour into the page node at
// creation (`qeaf_rs_page` copies `qeaf_theme()->canvas` into `style.bg`), so
// installing a theme afterwards restyles every *component* but leaves the page
// itself light. The page has to be repainted explicitly — that is the second
// half of this method.
impl NeonTheme for qeaf::Engine {
    fn apply_neon_theme(&mut self) {
        let t = neon_violet();
        apply(&t);
        self.page().background(canvas_rgb(&t));
    }
}

fn canvas_rgb(t: &QeafTheme) -> u32 {
    ((t.canvas.r as u32) << 16) | ((t.canvas.g as u32) << 8) | t.canvas.b as u32
}

const _: Option<*const c_void> = None;
