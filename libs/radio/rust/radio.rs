//! `radio` - 33 CSS radio styles for QEAPP native Rust apps.
//!
//! Port of the radio collection at
//! <https://getcssscan.com/css-radios-examples> (credits kept per style).
//! `no_std`, no allocator, no SDK dependency: the same self-contained shape as
//! `box_shadow.rs`, so it can be copied into any QEAPP Rust project as
//! `src/radio.rs` (`mod radio;`).
//!
//! Each style is a compact visual descriptor (diameter, border, fill, checked
//! colours, dot, halo, label colour). Drawing goes through [`Renderer`], which
//! the app implements over the QEAF canvas, VQGraphies or a test recorder.
//!
//! Approximation: the source examples use transforms, animations, SVG
//! backgrounds and pseudo-elements; this port reproduces the resting and
//! checked look with rounded-rect primitives.

#![allow(dead_code)]

pub const STYLE_COUNT: usize = 33;
pub const LABEL_SIZE: u32 = 16;

/// One ported radio style.
#[derive(Clone, Copy)]
pub struct RadioStyle {
    /// Designer/site of the original example.
    pub credits: &'static str,
    /// Outer diameter in px.
    pub size: u8,
    /// Border thickness.
    pub border: u8,
    pub border_colour: u16,
    /// Unchecked inner fill.
    pub fill: u16,
    pub checked_border: u16,
    pub checked_fill: u16,
    /// Checked dot diameter (0 = none).
    pub dot: u8,
    pub dot_colour: u16,
    /// Focus/checked ring colour (0 = none).
    pub halo: u16,
    pub label_colour: u16,
}

// @generated radios begin
pub const STYLES: [RadioStyle; 33] = [
    RadioStyle { credits: "Bootstrap", size: 16, border: 1, border_colour: 0x0000, fill: 0xFFFF, checked_border: 0x0B7E, checked_fill: 0x0B7E, dot: 8, dot_colour: 0xFFFF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Flowbite", size: 16, border: 1, border_colour: 0xCE9A, fill: 0xEF9D, checked_border: 0x0000, checked_fill: 0x0000, dot: 8, dot_colour: 0x0000, halo: 0x0000, label_colour: 0x10A4 },
    RadioStyle { credits: "CSS Scan", size: 20, border: 1, border_colour: 0x2B3C, fill: 0xFFFF, checked_border: 0x3BBC, checked_fill: 0x3BBC, dot: 10, dot_colour: 0x3BBC, halo: 0x2B3C, label_colour: 0x2124 },
    RadioStyle { credits: "Stripe (Inspired)", size: 14, border: 1, border_colour: 0x2B3C, fill: 0xFFFF, checked_border: 0x62DF, checked_fill: 0x62DF, dot: 7, dot_colour: 0x62DF, halo: 0x2B3C, label_colour: 0x1089 },
    RadioStyle { credits: "Material", size: 20, border: 1, border_colour: 0xADD7, fill: 0x5BD0, checked_border: 0x5BD0, checked_fill: 0x5BD0, dot: 10, dot_colour: 0x2104, halo: 0x0000, label_colour: 0x5AEB },
    RadioStyle { credits: "Aaron Iker", size: 19, border: 1, border_colour: 0x8475, fill: 0xFFFF, checked_border: 0x8475, checked_fill: 0x8475, dot: 9, dot_colour: 0x8475, halo: 0x0000, label_colour: 0x8475 },
    RadioStyle { credits: "Andreas Storm", size: 20, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 10, dot_colour: 0x7BEF, halo: 0x621C, label_colour: 0x2124 },
    RadioStyle { credits: "Aaron Iker", size: 22, border: 1, border_colour: 0x5CDE, fill: 0xFFFF, checked_border: 0x5CDE, checked_fill: 0x5CDE, dot: 11, dot_colour: 0x5CDE, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Tristan White", size: 22, border: 1, border_colour: 0xAD95, fill: 0xAD95, checked_border: 0x2CBC, checked_fill: 0x2CBC, dot: 11, dot_colour: 0x2CBC, halo: 0xEF9D, label_colour: 0x2124 },
    RadioStyle { credits: "Kris Hedstrom", size: 20, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 10, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Abubaker Saeed", size: 16, border: 1, border_colour: 0x2104, fill: 0x201B, checked_border: 0x201B, checked_fill: 0x201B, dot: 8, dot_colour: 0x2104, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Na3ar-17 + CSS Scan", size: 17, border: 1, border_colour: 0x001F, fill: 0xFFFF, checked_border: 0x42DA, checked_fill: 0x001F, dot: 8, dot_colour: 0xDF3F, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Andreas Storm", size: 20, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x5AEB, checked_fill: 0x5AEB, dot: 10, dot_colour: 0x5AEB, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Flowbite", size: 16, border: 1, border_colour: 0x4AAC, fill: 0x3209, checked_border: 0x0000, checked_fill: 0x0000, dot: 8, dot_colour: 0x0000, halo: 0x0000, label_colour: 0xCE9A },
    RadioStyle { credits: "Alex Bergin", size: 30, border: 1, border_colour: 0x87EE, fill: 0x10E5, checked_border: 0x87EE, checked_fill: 0x87EE, dot: 15, dot_colour: 0x87EE, halo: 0x87EE, label_colour: 0x2124 },
    RadioStyle { credits: "CSS Scan", size: 20, border: 1, border_colour: 0x0C3F, fill: 0xFFFF, checked_border: 0x0C3F, checked_fill: 0x0C3F, dot: 10, dot_colour: 0x0C3F, halo: 0x0C3F, label_colour: 0x2124 },
    RadioStyle { credits: "Mert Cukuren", size: 20, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 10, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "amikambs", size: 20, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 10, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Yaya12085", size: 20, border: 1, border_colour: 0x320A, fill: 0xFFFF, checked_border: 0xFFFF, checked_fill: 0xFFFF, dot: 10, dot_colour: 0xFFFF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Pradeepsaranbishnoi", size: 20, border: 1, border_colour: 0x021C, fill: 0xFFFF, checked_border: 0xD73F, checked_fill: 0xD73F, dot: 10, dot_colour: 0xD73F, halo: 0x021C, label_colour: 0x2124 },
    RadioStyle { credits: "Stripe (Inspired)", size: 20, border: 1, border_colour: 0x51DE, fill: 0xFFFF, checked_border: 0x51DE, checked_fill: 0x51DE, dot: 10, dot_colour: 0x51DE, halo: 0x62DF, label_colour: 0x51DE },
    RadioStyle { credits: "Håvard Brynjulfsen", size: 20, border: 1, border_colour: 0x22FF, fill: 0xFFFF, checked_border: 0x22FF, checked_fill: 0x22FF, dot: 10, dot_colour: 0x22FF, halo: 0x0000, label_colour: 0x6B6D },
    RadioStyle { credits: "WIP", size: 20, border: 1, border_colour: 0xD124, fill: 0xFFFF, checked_border: 0x0000, checked_fill: 0xF77D, dot: 10, dot_colour: 0xF77D, halo: 0xD124, label_colour: 0xD124 },
    RadioStyle { credits: "Sailboat UI", size: 16, border: 1, border_colour: 0x231C, fill: 0xFFFF, checked_border: 0x0000, checked_fill: 0x0000, dot: 8, dot_colour: 0x0000, halo: 0x0000, label_colour: 0x3209 },
    RadioStyle { credits: "Sailboat UI", size: 16, border: 1, border_colour: 0x231C, fill: 0xFFFF, checked_border: 0x0000, checked_fill: 0x0000, dot: 8, dot_colour: 0x0000, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "CSS Scan", size: 16, border: 1, border_colour: 0x231C, fill: 0xFFFF, checked_border: 0x0000, checked_fill: 0x0000, dot: 8, dot_colour: 0x0000, halo: 0xD6DB, label_colour: 0x2124 },
    RadioStyle { credits: "daisyUI", size: 24, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 12, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "daisyUI", size: 24, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 12, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Brandon McConnell", size: 20, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 10, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Kenan Yusuf", size: 20, border: 1, border_colour: 0x2CF7, fill: 0xFFFF, checked_border: 0x2CF7, checked_fill: 0x2CF7, dot: 10, dot_colour: 0x2CF7, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "Andreas Storm", size: 20, border: 1, border_colour: 0x22DF, fill: 0xFFFF, checked_border: 0x22DF, checked_fill: 0x22DF, dot: 10, dot_colour: 0x22DF, halo: 0x0000, label_colour: 0x2124 },
    RadioStyle { credits: "simurai", size: 24, border: 1, border_colour: 0x7BEF, fill: 0xFFFF, checked_border: 0x7BEF, checked_fill: 0x7BEF, dot: 12, dot_colour: 0x7BEF, halo: 0x0000, label_colour: 0x9D55 },
    RadioStyle { credits: "Colin + CSS Scan", size: 14, border: 1, border_colour: 0x2E55, fill: 0xFFFF, checked_border: 0x1C6E, checked_fill: 0x4EB7, dot: 7, dot_colour: 0x4EB7, halo: 0x4EB7, label_colour: 0x6B8D },
];
// @generated radios end

/// Style by index, or `None` when out of range.
pub fn style(index: usize) -> Option<&'static RadioStyle> {
    STYLES.get(index)
}

/// Drawing adapter supplied by the app.
pub trait Renderer {
    fn rect(&mut self, x: i32, y: i32, w: i32, h: i32, radius: i32, colour: u16);
    fn text(&mut self, x: i32, y: i32, text: &str, size: u32, bold: bool, fg: u16, bg: u16);
    fn text_width(&mut self, text: &str, size: u32) -> i32;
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
    (((r * 31 / 255) as u16) << 11) | (((g * 63 / 255) as u16) << 5) | ((b * 31 / 255) as u16)
}

/// Linear blend `a -> b` by `num/den` (integer maths).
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

fn circle(renderer: &mut dyn Renderer, cx: i32, cy: i32, radius: i32, colour: u16) {
    if radius <= 0 {
        return;
    }
    renderer.rect(cx - radius, cy - radius, radius * 2, radius * 2, radius, colour);
}

/// Draws one radio and its label. `checked` selects the checked look and
/// `backdrop` is the colour behind it.
pub fn draw(renderer: &mut dyn Renderer, style: &RadioStyle, x: i32, y: i32,
            checked: bool, label: &str, backdrop: u16) {
    let size = style.size as i32;
    let mut border = style.border as i32;
    if border >= size / 2 {
        border = size / 2 - 1;
    }
    if border < 0 {
        border = 0;
    }
    let cx = x + size / 2;
    let cy = y + size / 2;
    if checked && style.halo != 0 {
        circle(renderer, cx, cy, size / 2 + 4, blend(backdrop, style.halo, 96, 255));
    }
    circle(renderer, cx, cy, size / 2,
           if checked { style.checked_border } else { style.border_colour });
    circle(renderer, cx, cy, size / 2 - border,
           if checked { style.checked_fill } else { style.fill });
    if checked && style.dot > 0 && style.dot_colour != style.checked_fill {
        circle(renderer, cx, cy, style.dot as i32 / 2, style.dot_colour);
    }
    if !label.is_empty() {
        renderer.text(x + size + 12, y + (size - 16) / 2, label, LABEL_SIZE, false,
                      style.label_colour, backdrop);
    }
}

/// Hit test: the radio circle plus the label area.
pub fn hit(style: &RadioStyle, x: i32, y: i32, px: i32, py: i32, label_width: i32) -> bool {
    let width = style.size as i32 + 12 + label_width;
    px >= x && px < x + width && py >= y && py < y + style.size as i32
}
