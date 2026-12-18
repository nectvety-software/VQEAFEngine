//! `popup_font` - embedded Roboto renderer for the Popup Notify demo.
//!
//! Real Roboto (Google Fonts, SIL OFL 1.1) baked offline by `tools/gen_font.py`
//! into `popup_font_data.rs` at 16 and 24 px, 4-bit anti-aliased alpha. This
//! is not a pixel font: every glyph is an anti-aliased raster of the original
//! TTF outline. One text run is composited into a static RGB565 band and
//! blitted with a single `blit_pixels` call; `hook()` hands the renderer to
//! `popup_notify::TextHook` so the notification cards use the same faces.

use core::ffi::c_void;
use core::ptr::addr_of_mut;
use core::slice;

use super::popup_font_data::{BOLD, REGULAR};
use super::popup_notify::TextHook;
use super::qeapp_sdk::api::{ApiV7, TEXT_WEIGHT_BOLD, TEXT_WEIGHT_REGULAR};

/// First ASCII code in the generated tables.
pub const ASCII_FIRST: u8 = 32;
/// Number of ASCII glyphs per face.
pub const ASCII_COUNT: usize = 95;

const BAND_W: usize = 720;
const BAND_H: usize = 32;

/// Scratch band (RGB565) reused for every text run.
static mut BAND: [u16; BAND_W * BAND_H] = [0; BAND_W * BAND_H];

/// One ASCII glyph; ink box relative to the pen on the baseline.
#[derive(Clone, Copy)]
pub struct Glyph {
    pub adv: u8,
    pub x0: i8,
    pub y0: i8,
    pub w: u8,
    pub h: u8,
    pub off: u16,
}

/// One baked face: em size, line metrics, glyph table and 4-bit bitmap blob.
#[derive(Clone, Copy)]
pub struct Face {
    pub size: u8,
    pub ascent: u8,
    pub descent: u8,
    pub glyphs: &'static [Glyph; ASCII_COUNT],
    pub bits: &'static [u8],
}

fn face_nearest(table: &'static [Face; 2], size: u32) -> &'static Face {
    let want = if size > 255 { 255i32 } else { size as i32 };
    let mut best = unsafe { table.get_unchecked(0) };
    let mut best_d = (best.size as i32 - want).abs();
    let mut i = 1usize;
    while i < table.len() {
        let face = unsafe { table.get_unchecked(i) };
        let d = (face.size as i32 - want).abs();
        if d < best_d {
            best = face;
            best_d = d;
        }
        i += 1;
    }
    best
}

fn face_for(size: u32, bold: bool) -> &'static Face {
    if bold {
        face_nearest(&BOLD, size)
    } else {
        face_nearest(&REGULAR, size)
    }
}

fn glyph_of(face: &Face, ch: char) -> &Glyph {
    let code = ch as u32;
    let idx = if code >= ASCII_FIRST as u32 && code < ASCII_FIRST as u32 + ASCII_COUNT as u32 {
        (code - ASCII_FIRST as u32) as usize
    } else {
        ('?' as u32 - ASCII_FIRST as u32) as usize
    };
    unsafe { face.glyphs.get_unchecked(idx) }
}

/// Pixel advance width of `text` with the nearest baked face.
pub fn text_w(size: u32, bold: bool, text: &str) -> i32 {
    let face = face_for(size, bold);
    let mut w = 0i32;
    for ch in text.chars() {
        w += glyph_of(face, ch).adv as i32;
    }
    w
}

fn mix565(fg: u16, bg: u16, alpha: u32) -> u16 {
    let a = if alpha > 15 { 15 } else { alpha };
    let inv = 15 - a;
    let fr = ((fg >> 11) & 31) as u32;
    let fgc = ((fg >> 5) & 63) as u32;
    let fb = (fg & 31) as u32;
    let br = ((bg >> 11) & 31) as u32;
    let bgc = ((bg >> 5) & 63) as u32;
    let bb = (bg & 31) as u32;
    let r = (br * inv + fr * a + 7) / 15;
    let g = (bgc * inv + fgc * a + 7) / 15;
    let b = (bb * inv + fb * a + 7) / 15;
    ((r << 11) | (g << 5) | b) as u16
}

unsafe fn fill_band(band: *mut u16, w: usize, h: usize, colour: u16) {
    let mut y = 0usize;
    while y < h {
        let row = unsafe { band.add(y * BAND_W) };
        let mut x = 0usize;
        while x < w {
            unsafe { *row.add(x) = colour };
            x += 1;
        }
        y += 1;
    }
}

unsafe fn composite_glyph(
    face: &Face,
    glyph: &Glyph,
    pen_x: i32,
    line_h: i32,
    band_w: i32,
    lut: &[u16; 16],
) {
    if glyph.w == 0 || glyph.h == 0 {
        return;
    }
    let gx = pen_x + glyph.x0 as i32;
    let gy = face.ascent as i32 + glyph.y0 as i32;
    let stride = (glyph.w as i32 + 1) >> 1;
    let band = addr_of_mut!(BAND) as *mut u16;
    let mut row = 0i32;
    while row < glyph.h as i32 {
        let py = gy + row;
        if py >= 0 && py < line_h && py < BAND_H as i32 {
            let src = unsafe {
                face.bits
                    .as_ptr()
                    .add(glyph.off as usize + (row * stride) as usize)
            };
            let dst = unsafe { band.add((py as usize) * BAND_W) };
            let mut col = 0i32;
            while col < glyph.w as i32 {
                let px = gx + col;
                if px >= 0 && px < band_w {
                    let byte = unsafe { *src.add((col >> 1) as usize) };
                    let a = if (col & 1) != 0 {
                        (byte >> 4) as usize
                    } else {
                        (byte & 15) as usize
                    };
                    if a != 0 {
                        unsafe { *dst.add(px as usize) = *lut.get_unchecked(a) };
                    }
                }
                col += 1;
            }
        }
        row += 1;
    }
}

unsafe fn draw_face(
    api: &ApiV7,
    face: &Face,
    x: i32,
    y: i32,
    text: &str,
    fg: u16,
    bg: u16,
) -> bool {
    let line_h = face.ascent as i32 + face.descent as i32;
    if line_h <= 0 || line_h > BAND_H as i32 {
        return false;
    }
    let mut lut = [0u16; 16];
    let mut a = 0u32;
    while a < 16 {
        lut[a as usize] = mix565(fg, bg, a);
        a += 1;
    }
    let band = addr_of_mut!(BAND) as *mut u16;
    let pixels = unsafe { slice::from_raw_parts(band as *const u16, BAND_W * BAND_H) };
    let mut start = 0usize;
    let mut origin_x = x;
    while start < text.len() && origin_x < 720 {
        let mut chunk_w = 0i32;
        let mut end = start;
        let mut first = true;
        for (i, ch) in text.char_indices() {
            if i < start {
                continue;
            }
            let adv = glyph_of(face, ch).adv as i32;
            if !first && chunk_w + adv > BAND_W as i32 {
                break;
            }
            chunk_w += adv;
            end = i + ch.len_utf8();
            first = false;
        }
        if chunk_w <= 0 || end <= start {
            break;
        }
        unsafe { fill_band(band, BAND_W.min(chunk_w as usize), line_h as usize, bg) };
        let mut pen = 0i32;
        for (i, ch) in text.char_indices() {
            if i < start {
                continue;
            }
            if i >= end {
                break;
            }
            let glyph = glyph_of(face, ch);
            unsafe { composite_glyph(face, glyph, pen, line_h, chunk_w, &lut) };
            pen += glyph.adv as i32;
        }
        let ok = unsafe {
            api.blit_pixels(origin_x, y, chunk_w, line_h, BAND_W as i32, pixels).is_ok()
        };
        if !ok {
            return false;
        }
        origin_x += chunk_w;
        start = end;
    }
    true
}

/// Draws one line of text with its line box starting at `(x, y)`. Falls back
/// to the runtime's own `draw_text_ex` when `blit_pixels` is unavailable.
pub fn draw(api: &ApiV7, x: i32, y: i32, text: &str, size_px: u32, bold: bool, fg: u16, bg: u16) {
    if text.is_empty() {
        return;
    }
    let face = face_for(size_px, bold);
    let ok = unsafe { draw_face(api, face, x, y, text, fg, bg) };
    if !ok {
        let weight = if bold { TEXT_WEIGHT_BOLD } else { TEXT_WEIGHT_REGULAR };
        unsafe {
            let _ = api.draw_text_ex(x, y, text, size_px, weight, fg, bg);
        }
    }
}

unsafe fn hook_draw(
    ctx: *mut c_void,
    x: i32,
    y: i32,
    text: &str,
    size_px: u32,
    bold: bool,
    fg: u16,
    bg: u16,
) -> i32 {
    if ctx.is_null() {
        return -1;
    }
    let api = unsafe { &*(ctx as *const ApiV7) };
    draw(api, x, y, text, size_px, bold, fg, bg);
    0
}

unsafe fn hook_measure(_ctx: *mut c_void, text: &str, size_px: u32, bold: bool) -> i32 {
    text_w(size_px, bold, text)
}

/// `TextHook` bound to `api` so `popup_notify::Gfx::with_text` draws Roboto.
pub fn hook(api: &ApiV7) -> TextHook {
    TextHook {
        draw: hook_draw,
        measure: Some(hook_measure),
        ctx: api as *const ApiV7 as *mut c_void,
    }
}
