//! RGBA8 canvas, solid outline, PNG/BGRA/RGB565 writers and atlas packing.
//!
//! RGB565 output matches `qeaf_g_atlas_t` in `framework/application_api/qeaf_game.h`:
//! a flat row-major `uint16_t` sheet cut into a uniform grid, with
//! `color::TRANSPARENT_KEY` (`0xF81F`) marking transparent pixels.

use crate::color::Rgba;

#[derive(Clone, Debug)]
pub struct Canvas {
    pub w: usize,
    pub h: usize,
    pub data: Vec<u8>, // RGBA8, row-major
}

impl Canvas {
    pub fn new(w: usize, h: usize) -> Self {
        Self { w, h, data: vec![0; w * h * 4] }
    }

    pub fn get(&self, x: i32, y: i32) -> Rgba {
        if x < 0 || y < 0 || x as usize >= self.w || y as usize >= self.h {
            return Rgba::TRANSPARENT;
        }
        let i = (y as usize * self.w + x as usize) * 4;
        Rgba {
            r: self.data[i],
            g: self.data[i + 1],
            b: self.data[i + 2],
            a: self.data[i + 3],
        }
    }

    pub fn set(&mut self, x: i32, y: i32, color: Rgba) {
        if x < 0 || y < 0 || x as usize >= self.w || y as usize >= self.h {
            return;
        }
        let i = (y as usize * self.w + x as usize) * 4;
        self.data[i..i + 4].copy_from_slice(&[color.r, color.g, color.b, color.a]);
    }

    pub fn blend(&mut self, x: i32, y: i32, color: Rgba) {
        if x < 0 || y < 0 || x as usize >= self.w || y as usize >= self.h || color.a == 0 {
            return;
        }
        let i = (y as usize * self.w + x as usize) * 4;
        if color.a == 255 || self.data[i + 3] == 0 {
            self.data[i..i + 4].copy_from_slice(&[color.r, color.g, color.b, color.a]);
            return;
        }
        let sa = color.a as f32 / 255.0;
        let da = self.data[i + 3] as f32 / 255.0;
        let oa = sa + da * (1.0 - sa);
        let mix = |src: u8, dst: u8| -> u8 {
            ((src as f32 * sa + dst as f32 * da * (1.0 - sa)) / oa).round() as u8
        };
        self.data[i] = mix(color.r, self.data[i]);
        self.data[i + 1] = mix(color.g, self.data[i + 1]);
        self.data[i + 2] = mix(color.b, self.data[i + 2]);
        self.data[i + 3] = (oa * 255.0).round() as u8;
    }

    pub fn composite(&mut self, other: &Canvas, dx: i32, dy: i32) {
        for y in 0..other.h {
            for x in 0..other.w {
                let c = other.get(x as i32, y as i32);
                if c.a != 0 {
                    self.blend(dx + x as i32, dy + y as i32, c);
                }
            }
        }
    }

    /// Adds a solid 4-neighbour outline around non-transparent pixels.
    pub fn outline(&mut self, color: Rgba) {
        let mut mask = vec![false; self.w * self.h];
        for y in 0..self.h {
            for x in 0..self.w {
                let idx = y * self.w + x;
                if self.data[idx * 4 + 3] != 0 {
                    mask[idx] = true;
                }
            }
        }
        for y in 0..self.h {
            for x in 0..self.w {
                if mask[y * self.w + x] {
                    continue;
                }
                let touches = (x > 0 && mask[y * self.w + x - 1])
                    || (x + 1 < self.w && mask[y * self.w + x + 1])
                    || (y > 0 && mask[(y - 1) * self.w + x])
                    || (y + 1 < self.h && mask[(y + 1) * self.w + x]);
                if touches {
                    self.set(x as i32, y as i32, color);
                }
            }
        }
    }

    pub fn alpha_pixels(&self) -> usize {
        self.data.chunks_exact(4).filter(|p| p[3] != 0).count()
    }

    /// Pack equal-size frames into a uniform grid sheet (`cols` = 0 => single row).
    pub fn sheet(frames: &[Canvas], fw: usize, fh: usize, cols: usize) -> Canvas {
        let cols = if cols == 0 { frames.len().max(1) } else { cols };
        let rows = (frames.len() + cols - 1) / cols;
        let mut out = Canvas::new(cols * fw, rows * fh);
        for (i, frame) in frames.iter().enumerate() {
            let ox = (i % cols) * fw;
            let oy = (i / cols) * fh;
            out.composite(frame, ox as i32, oy as i32);
        }
        out
    }

    pub fn to_bgra(&self) -> Vec<u8> {
        self.data
            .chunks_exact(4)
            .flat_map(|p| {
                let c = Rgba { r: p[0], g: p[1], b: p[2], a: p[3] };
                c.to_bgra()
            })
            .collect()
    }

    pub fn to_rgb565(&self) -> Vec<u16> {
        self.data
            .chunks_exact(4)
            .map(|p| {
                Rgba { r: p[0], g: p[1], b: p[2], a: p[3] }.rgb565()
            })
            .collect()
    }

    pub fn to_rgb565_bytes(&self) -> Vec<u8> {
        self.to_rgb565().iter().flat_map(|v| v.to_le_bytes()).collect()
    }

    /// Emit a C header with a static RGB565 array for baking into `.qen` .rodata.
    pub fn to_c_header(&self, symbol: &str, frame_w: usize, frame_h: usize) -> String {
        let cols = self.w / frame_w.max(1);
        let rows = self.h / frame_h.max(1);
        let mut out = String::new();
        out.push_str("/* Generated by vqg-forge — RGB565 atlas (0xF81F = transparent key). */\n");
        out.push_str("#pragma once\n#include <stdint.h>\n\n");
        out.push_str(&format!("#define {symbol}_WIDTH {}\n", self.w));
        out.push_str(&format!("#define {symbol}_HEIGHT {}\n", self.h));
        out.push_str(&format!("#define {symbol}_FRAME_W {}\n", frame_w));
        out.push_str(&format!("#define {symbol}_FRAME_H {}\n", frame_h));
        out.push_str(&format!("#define {symbol}_COLS {}\n", cols));
        out.push_str(&format!("#define {symbol}_ROWS {}\n", rows));
        out.push_str(&format!("#define {symbol}_FRAMES {}\n\n", cols * rows));
        out.push_str(&format!("static const uint16_t {symbol}_pixels[] = {{\n"));
        for (i, px) in self.to_rgb565().iter().enumerate() {
            if i % 16 == 0 { out.push_str("    "); }
            out.push_str(&format!("0x{:04x},", px));
            if i % 16 == 15 || i + 1 == self.w * self.h {
                out.push('\n');
            } else {
                out.push(' ');
            }
        }
        out.push_str("};\n");
        out
    }

    /// Minimal PNG writer (8-bit RGBA, filter 0, stored deflate — no dependencies).
    pub fn to_png(&self) -> Vec<u8> {
        let mut raw = Vec::with_capacity(self.h * (1 + self.w * 4));
        for y in 0..self.h {
            raw.push(0); // filter type 0
            let start = y * self.w * 4;
            raw.extend_from_slice(&self.data[start..start + self.w * 4]);
        }
        let mut out = b"\x89PNG\r\n\x1a\n".to_vec();
        chunk(&mut out, b"IHDR", &ihdr(self.w, self.h));
        chunk(&mut out, b"IDAT", &zlib_stored(&raw));
        chunk(&mut out, b"IEND", &[]);
        out
    }
}

fn ihdr(w: usize, h: usize) -> Vec<u8> {
    let mut v = Vec::with_capacity(13);
    v.extend_from_slice(&(w as u32).to_be_bytes());
    v.extend_from_slice(&(h as u32).to_be_bytes());
    v.extend_from_slice(&[8, 6, 0, 0, 0]); // 8-bit RGBA
    v
}

fn crc32(data: &[u8]) -> u32 {
    let mut crc = 0xffff_ffffu32;
    for &b in data {
        crc ^= b as u32;
        for _ in 0..8 {
            crc = if crc & 1 != 0 { (crc >> 1) ^ 0xedb8_8320 } else { crc >> 1 };
        }
    }
    !crc
}

fn chunk(out: &mut Vec<u8>, kind: &[u8; 4], data: &[u8]) {
    out.extend_from_slice(&(data.len() as u32).to_be_bytes());
    let mut body = Vec::with_capacity(4 + data.len());
    body.extend_from_slice(kind);
    body.extend_from_slice(data);
    out.extend_from_slice(&body);
    out.extend_from_slice(&crc32(&body).to_be_bytes());
}

fn adler32(data: &[u8]) -> u32 {
    let (mut a, mut b) = (1u32, 0u32);
    for &byte in data {
        a = (a + byte as u32) % 65521;
        b = (b + a) % 65521;
    }
    (b << 16) | a
}

fn zlib_stored(raw: &[u8]) -> Vec<u8> {
    let mut out = vec![0x78, 0x01];
    let total = raw.len();
    let mut offset = 0;
    for part in raw.chunks(65535) {
        offset += part.len();
        let len = part.len() as u16;
        out.push(if offset == total { 0x01 } else { 0x00 }); // BFINAL on last stored block
        out.extend_from_slice(&len.to_le_bytes());
        out.extend_from_slice(&(!len).to_le_bytes());
        out.extend_from_slice(part);
    }
    out.extend_from_slice(&adler32(raw).to_be_bytes());
    out
}
