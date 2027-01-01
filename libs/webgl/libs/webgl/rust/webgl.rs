//! Software 3D with a small WebGL-like shape: clear, depth test, culling,
//! indexed triangles, flat diffuse light. CPU only, integers only (Q16.16),
//! no allocation. Not the WebGL API: no shaders, textures or blending.

pub type Fx = i32;
pub const ONE: Fx = 1 << 16;
const NEAR: Fx = ONE / 10;
/// Column-major, as in WebGL.
pub type Mat4 = [Fx; 16];
pub const IDENTITY: Mat4 = [ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE];

pub const fn fx(n: i32) -> Fx { n * ONE }
pub fn mul(a: Fx, b: Fx) -> Fx { ((a as i64 * b as i64) >> 16) as Fx }

/// Sine of whole degrees (Bhaskara approximation, error < 0.2 %).
pub fn sin_deg(deg: i32) -> Fx {
    let d = deg.rem_euclid(360);
    let (h, sign) = if d < 180 { (d, 1) } else { (d - 180, -1) };
    let p = (h * (180 - h)) as i64;
    (sign * (4 * p * ONE as i64).checked_div(40500 - p).unwrap_or(0)) as Fx
}

pub fn mat_mul(a: &Mat4, b: &Mat4) -> Mat4 {
    let mut out = [0; 16];
    for (i, o) in out.iter_mut().enumerate() {
        let (col, row) = (i / 4, i % 4);
        for k in 0..4 {
            let x = a.get(k * 4 + row).copied().unwrap_or(0);
            let y = b.get(col * 4 + k).copied().unwrap_or(0);
            *o += mul(x, y);
        }
    }
    out
}
pub fn translate(x: Fx, y: Fx, z: Fx) -> Mat4 {
    let mut m = IDENTITY;
    m[12] = x; m[13] = y; m[14] = z;
    m
}
pub fn rotate_y(deg: i32) -> Mat4 {
    let (s, c) = (sin_deg(deg), sin_deg(deg + 90));
    let mut m = IDENTITY;
    m[0] = c; m[2] = -s; m[8] = s; m[10] = c;
    m
}
pub fn rotate_x(deg: i32) -> Mat4 {
    let (s, c) = (sin_deg(deg), sin_deg(deg + 90));
    let mut m = IDENTITY;
    m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    m
}
/// `focal` = cot(fov_y / 2). Depth uses 1/w, so there is no far plane.
pub fn perspective(focal: Fx, width: usize, height: usize) -> Mat4 {
    let mut m = [0; 16];
    m[0] = (focal as i64 * height as i64).checked_div(width as i64).unwrap_or(0) as Fx;
    m[5] = focal;
    m[10] = -ONE;
    m[11] = -ONE;
    m
}

fn isqrt(n: u64) -> u64 {
    let (mut x, mut y) = (n, (n + 1) / 2);
    while y < x { x = y; y = (x + n.checked_div(x).unwrap_or(0)) / 2; }
    x
}

/// Scales an RGB565 colour by `k` in 0..=256.
pub fn shade(c: u16, k: u32) -> u16 {
    let c = c as u32;
    let (r, g, b) = ((c >> 11) * k >> 8, ((c >> 5) & 63) * k >> 8, (c & 31) * k >> 8);
    ((r << 11) | (g << 5) | b) as u16
}

/// Screen vertex: x, y in 1/16 pixel; q = 1/w (larger is nearer).
#[derive(Clone, Copy)]
pub struct Vert { pub x: i32, pub y: i32, pub q: i32 }

pub struct Context<'a> {
    color: &'a mut [u16],
    depth: &'a mut [i32],
    pub width: usize,
    pub height: usize,
}

impl<'a> Context<'a> {
    /// None if a buffer is too small or a side exceeds 1560.
    pub fn new(color: &'a mut [u16], depth: &'a mut [i32], width: usize, height: usize) -> Option<Self> {
        let n = width.checked_mul(height)?;
        if width == 0 || height == 0 || width > 1560 || height > 1560 || color.len() < n || depth.len() < n {
            return None;
        }
        Some(Context { color, depth, width, height })
    }
    pub fn pixels(&self) -> &[u16] { self.color }
    pub fn clear(&mut self, color: u16) {
        for p in self.color.iter_mut() { *p = color; }
        for d in self.depth.iter_mut() { *d = 0; }
    }

    /// Counter-clockwise (as seen on screen) is the front face.
    pub fn raster(&mut self, a: Vert, b: Vert, c: Vert, color: u16) {
        let edge = |p: Vert, q: Vert, x: i32, y: i32| -> i64 {
            (q.x - p.x) as i64 * (y - p.y) as i64 - (q.y - p.y) as i64 * (x - p.x) as i64
        };
        if edge(a, b, c.x, c.y) >= 0 { return; }
        let (b, c) = (c, b);
        let area = edge(a, b, c.x, c.y);
        let lo = |u: i32, v: i32, w: i32| (u.min(v).min(w) >> 4).max(0) as usize;
        let hi = |u: i32, v: i32, w: i32, n: usize| ((u.max(v).max(w) >> 4) + 1).max(0).min(n as i32) as usize;
        for y in lo(a.y, b.y, c.y)..hi(a.y, b.y, c.y, self.height) {
            for x in lo(a.x, b.x, c.x)..hi(a.x, b.x, c.x, self.width) {
                let (px, py) = (x as i32 * 16 + 8, y as i32 * 16 + 8);
                let (u, v, w) = (edge(b, c, px, py), edge(c, a, px, py), edge(a, b, px, py));
                if u < 0 || v < 0 || w < 0 { continue; }
                let q = (u * a.q as i64 + v * b.q as i64 + w * c.q as i64).checked_div(area).unwrap_or(0) as i32;
                let i = y * self.width + x;
                if let (Some(d), Some(p)) = (self.depth.get_mut(i), self.color.get_mut(i)) {
                    if q > *d { *d = q; *p = color; }
                }
            }
        }
    }

    fn project(&self, m: &Mat4, v: [Fx; 3]) -> Option<Vert> {
        let row = |r: usize| -> i64 {
            let g = |i: usize| m.get(i).copied().unwrap_or(0);
            mul(g(r), v[0]) as i64 + mul(g(4 + r), v[1]) as i64 + mul(g(8 + r), v[2]) as i64 + g(12 + r) as i64
        };
        let w = row(3);
        if w < NEAR as i64 { return None; }
        let axis = |c: i64, size: usize, sign: i64| {
            let half = size as i64 * 8;
            (half + (sign * c * half).checked_div(w).unwrap_or(0)).clamp(-100_000, 100_000) as i32
        };
        Some(Vert { x: axis(row(0), self.width, 1), y: axis(row(1), self.height, -1), q: (1i64 << 30).checked_div(w).unwrap_or(0) as i32 })
    }

    /// Like `drawElements(TRIANGLES)`. `light` is a unit vector towards the
    /// light in model space. Triangles crossing the near plane are dropped.
    pub fn draw_elements(&mut self, mvp: &Mat4, pos: &[[Fx; 3]], indices: &[u16], color: u16, light: [Fx; 3]) {
        for t in indices.chunks_exact(3) {
            let get = |k: usize| t.get(k).and_then(|i| pos.get(*i as usize)).copied();
            let (Some(a), Some(b), Some(c)) = (get(0), get(1), get(2)) else { continue };
            let (Some(pa), Some(pb), Some(pc)) = (self.project(mvp, a), self.project(mvp, b), self.project(mvp, c)) else { continue };
            // Normal in Q8 keeps the squares inside u64.
            let e = |p: [Fx; 3], i: usize| ((p[i & 3] - a[i & 3]) >> 8) as i64;
            let n = [
                (e(b, 1) * e(c, 2) - e(b, 2) * e(c, 1)) >> 8,
                (e(b, 2) * e(c, 0) - e(b, 0) * e(c, 2)) >> 8,
                (e(b, 0) * e(c, 1) - e(b, 1) * e(c, 0)) >> 8,
            ];
            let len = isqrt((n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) as u64).max(1) as i64;
            let dot = (n[0] * light[0] as i64 + n[1] * light[1] as i64 + n[2] * light[2] as i64).checked_div(len).unwrap_or(0);
            let diffuse = dot.clamp(0, ONE as i64) as u32;
            self.raster(pa, pb, pc, shade(color, 90 + (diffuse * 166 >> 16)));
        }
    }
}

const P: Fx = ONE;
const M: Fx = -ONE;
pub const CUBE: [[Fx; 3]; 8] = [[M, M, M], [P, M, M], [P, P, M], [M, P, M], [M, M, P], [P, M, P], [P, P, P], [M, P, P]];
pub const CUBE_INDICES: [u16; 36] = [
    4, 5, 6, 4, 6, 7, 1, 0, 3, 1, 3, 2, 5, 1, 2, 5, 2, 6,
    0, 4, 7, 0, 7, 3, 7, 6, 2, 7, 2, 3, 0, 1, 5, 0, 5, 4,
];

#[cfg(test)]
mod tests {
    use super::*;
    static mut C: [u16; 4096] = [0; 4096];
    static mut D: [i32; 4096] = [0; 4096];
    #[test]
    fn cube_depth_and_near_plane() {
        let (c, d) = unsafe { (&mut *core::ptr::addr_of_mut!(C), &mut *core::ptr::addr_of_mut!(D)) };
        let mut g = Context::new(c, d, 64, 64).unwrap();
        let p = perspective(ONE * 2, 64, 64);
        let light = [0, 0, ONE];
        g.clear(0);
        g.draw_elements(&mat_mul(&p, &translate(0, 0, fx(-6))), &CUBE, &CUBE_INDICES, 0xF800, light);
        assert_eq!(g.pixels()[32 * 64 + 32], 0xF800);
        assert_eq!(g.pixels()[0], 0);
        g.draw_elements(&mat_mul(&p, &translate(0, 0, fx(-12))), &CUBE, &CUBE_INDICES, 0x001F, light);
        assert_eq!(g.pixels()[32 * 64 + 32], 0xF800, "farther cube must stay hidden");
        g.clear(0);
        g.draw_elements(&mat_mul(&p, &translate(0, 0, fx(6))), &CUBE, &CUBE_INDICES, 0xF800, light);
        assert!(g.pixels().iter().all(|p| *p == 0));
        assert_eq!(sin_deg(90), ONE);
    }
}
