//! LittleJS-inspired immediate 2D drawing: pixels, lines, rects, circles,
//! keyed sprite blits, tilemaps and deterministic particles on RGB565.

use crate::math::{Rgba, TRANSPARENT_KEY};

#[derive(Clone, Debug)]
pub struct Canvas2D {
    pub w: usize,
    pub h: usize,
    pub rgb: Vec<u16>,
}

impl Canvas2D {
    pub fn new(w: usize, h: usize, bg: Rgba) -> Self {
        let c = bg.rgb565();
        Self { w, h, rgb: vec![c; w * h] }
    }
    pub fn clear(&mut self, color: Rgba) { self.rgb.fill(color.rgb565()); }
    pub fn pixel(&mut self, x: i32, y: i32, color: Rgba) {
        if x < 0 || y < 0 || x as usize >= self.w || y as usize >= self.h { return; }
        self.rgb[y as usize * self.w + x as usize] = color.rgb565();
    }
    pub fn rect(&mut self, x: i32, y: i32, w: i32, h: i32, color: Rgba) {
        for yy in y..y + h { for xx in x..x + w { self.pixel(xx, yy, color); } }
    }
    pub fn line(&mut self, x0: i32, y0: i32, x1: i32, y1: i32, color: Rgba) {
        let mut x = x0; let mut y = y0;
        let dx = (x1 - x0).abs(); let dy = -(y1 - y0).abs();
        let sx = if x0 < x1 { 1 } else { -1 };
        let sy = if y0 < y1 { 1 } else { -1 };
        let mut err = dx + dy;
        loop {
            self.pixel(x, y, color);
            if x == x1 && y == y1 { break; }
            let e2 = 2 * err;
            if e2 >= dy { err += dy; x += sx; }
            if e2 <= dx { err += dx; y += sy; }
        }
    }
    pub fn circle(&mut self, cx: i32, cy: i32, r: i32, color: Rgba) {
        let r2 = (r * r) as f32;
        for y in cy - r..=cy + r {
            for x in cx - r..=cx + r {
                let dx = (x - cx) as f32; let dy = (y - cy) as f32;
                if dx * dx + dy * dy <= r2 { self.pixel(x, y, color); }
            }
        }
    }
    /// Blit a flat RGB565 atlas frame, skipping `TRANSPARENT_KEY` pixels.
    pub fn sprite(&mut self, atlas: &[u16], sheet_w: usize, frame_w: usize,
                  frame_h: usize, cols: usize, frame: usize, x: i32, y: i32) {
        if cols == 0 || frame_w == 0 || frame_h == 0 { return; }
        let ox = (frame % cols) * frame_w;
        let oy = (frame / cols) * frame_h;
        for row in 0..frame_h {
            let dst_y = y + row as i32;
            if dst_y < 0 || dst_y as usize >= self.h { continue; }
            for col in 0..frame_w {
                let px = atlas[(oy + row) * sheet_w + ox + col];
                if px == TRANSPARENT_KEY { continue; }
                let dst_x = x + col as i32;
                if dst_x < 0 || dst_x as usize >= self.w { continue; }
                self.rgb[dst_y as usize * self.w + dst_x as usize] = px;
            }
        }
    }
    pub fn tilemap(&mut self, tiles: &[u8], cols: usize, rows: usize, ts: usize,
                   atlas: &[u16], sheet_w: usize, atlas_cols: usize, scroll_x: i32, scroll_y: i32) {
        for r in 0..rows {
            for c in 0..cols {
                let id = tiles[r * cols + c] as usize;
                if id == 0 { continue; }
                let frame = id - 1;
                self.sprite(atlas, sheet_w, ts, ts, atlas_cols, frame,
                            c as i32 * ts as i32 - scroll_x,
                            r as i32 * ts as i32 - scroll_y);
            }
        }
    }
    pub fn to_rgb565_bytes(&self) -> Vec<u8> {
        self.rgb.iter().flat_map(|v| v.to_le_bytes()).collect()
    }
}

#[derive(Clone, Debug)]
pub struct Particle { pub x: f32, pub y: f32, pub vx: f32, pub vy: f32, pub life: f32, pub color: Rgba }

/// LittleJS-style deterministic particle emitter (no heap growth: capped count).
pub struct Particles {
    pub items: Vec<Particle>,
    pub gravity: f32,
}
impl Particles {
    pub fn new(cap: usize, gravity: f32) -> Self {
        Self { items: Vec::with_capacity(cap), gravity }
    }
    pub fn emit(&mut self, x: f32, y: f32, vx: f32, vy: f32, life: f32, color: Rgba) {
        if self.items.len() < self.items.capacity() {
            self.items.push(Particle { x, y, vx, vy, life, color });
        }
    }
    pub fn update(&mut self, dt: f32) {
        self.items.retain_mut(|p| {
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            p.vy += self.gravity * dt;
            p.life -= dt;
            p.life > 0.0
        });
    }
    pub fn draw(&self, canvas: &mut Canvas2D) {
        for p in &self.items {
            canvas.pixel(p.x.round() as i32, p.y.round() as i32, p.color);
        }
    }
}
