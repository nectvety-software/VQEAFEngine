//! Column-major 4x4 matrices, vectors, quaternions and RGB565 colour.
//!
//! Conventions follow three.js / PlayCanvas: right-handed world, Y up,
//! column-major Mat4 storage so the same array can be handed to C `qeaf_gfx.h`.

pub const TRANSPARENT_KEY: u16 = 0xF81F;

#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Vec2 { pub x: f32, pub y: f32 }
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Vec3 { pub x: f32, pub y: f32, pub z: f32 }
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Vec4 { pub x: f32, pub y: f32, pub z: f32, pub w: f32 }

impl Vec3 {
    pub const fn new(x: f32, y: f32, z: f32) -> Self { Self { x, y, z } }
    pub fn add(self, o: Self) -> Self { Self::new(self.x + o.x, self.y + o.y, self.z + o.z) }
    pub fn sub(self, o: Self) -> Self { Self::new(self.x - o.x, self.y - o.y, self.z - o.z) }
    pub fn scale(self, s: f32) -> Self { Self::new(self.x * s, self.y * s, self.z * s) }
    pub fn dot(self, o: Self) -> f32 { self.x * o.x + self.y * o.y + self.z * o.z }
    pub fn cross(self, o: Self) -> Self {
        Self::new(self.y * o.z - self.z * o.y,
                  self.z * o.x - self.x * o.z,
                  self.x * o.y - self.y * o.x)
    }
    pub fn len(self) -> f32 { self.dot(self).sqrt() }
    pub fn normalize(self) -> Self {
        let l = self.len();
        if l > 1e-8 { self.scale(1.0 / l) } else { Self::new(0.0, 1.0, 0.0) }
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Quat { pub x: f32, pub y: f32, pub z: f32, pub w: f32 }
impl Quat {
    pub const IDENTITY: Quat = Quat { x: 0.0, y: 0.0, z: 0.0, w: 1.0 };
    pub fn from_axis_angle(axis: Vec3, radians: f32) -> Self {
        let half = radians * 0.5;
        let s = half.sin();
        let a = axis.normalize();
        Self { x: a.x * s, y: a.y * s, z: a.z * s, w: half.cos() }
    }
    pub fn slerp(self, o: Self, t: f32) -> Self {
        let mut dot = self.x * o.x + self.y * o.y + self.z * o.z + self.w * o.w;
        let mut b = o;
        if dot < 0.0 { b = Quat { x: -b.x, y: -b.y, z: -b.z, w: -b.w }; dot = -dot; }
        if dot > 0.9995 {
            let r = Quat {
                x: self.x + (b.x - self.x) * t,
                y: self.y + (b.y - self.y) * t,
                z: self.z + (b.z - self.z) * t,
                w: self.w + (b.w - self.w) * t,
            };
            return Quat { x: r.x, y: r.y, z: r.z, w: r.w };
        }
        let theta = dot.clamp(-1.0, 1.0).acos();
        let sin = theta.sin();
        let a = ((1.0 - t) * theta).sin() / sin;
        let c = (t * theta).sin() / sin;
        Quat { x: self.x * a + b.x * c, y: self.y * a + b.y * c,
               z: self.z * a + b.z * c, w: self.w * a + b.w * c }
    }
    pub fn rotate_vec3(self, v: Vec3) -> Vec3 {
        let qv = Vec3::new(self.x, self.y, self.z);
        let t = qv.cross(v).scale(2.0);
        v.add(t.scale(self.w)).add(qv.cross(t))
    }
    pub fn to_mat4(self) -> Mat4 {
        let (x, y, z, w) = (self.x, self.y, self.z, self.w);
        let (x2, y2, z2) = (x + x, y + y, z + z);
        let (xx, xy, xz) = (x * x2, x * y2, x * z2);
        let (yy, yz, zz) = (y * y2, y * z2, z * z2);
        let (wx, wy, wz) = (w * x2, w * y2, w * z2);
        Mat4([
            1.0 - (yy + zz), xy + wz, xz - wy, 0.0,
            xy - wz, 1.0 - (xx + zz), yz + wx, 0.0,
            xz + wy, yz - wx, 1.0 - (xx + yy), 0.0,
            0.0, 0.0, 0.0, 1.0,
        ])
    }
}

/// Column-major 4x4 matrix.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Mat4(pub [f32; 16]);

impl Mat4 {
    pub const IDENTITY: Mat4 = Mat4([
        1.0, 0.0, 0.0, 0.0,
        0.0, 1.0, 0.0, 0.0,
        0.0, 0.0, 1.0, 0.0,
        0.0, 0.0, 0.0, 1.0,
    ]);
    pub fn mul(self, o: Mat4) -> Mat4 {
        let mut out = [0.0f32; 16];
        for col in 0..4 {
            for row in 0..4 {
                let mut s = 0.0;
                for k in 0..4 { s += self.0[k * 4 + row] * o.0[col * 4 + k]; }
                out[col * 4 + row] = s;
            }
        }
        Mat4(out)
    }
    pub fn transform(self, v: Vec4) -> Vec4 {
        let m = self.0;
        Vec4 {
            x: m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w,
            y: m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
            z: m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w,
            w: m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w,
        }
    }
    pub fn trs(pos: Vec3, rot: Quat, scale: Vec3) -> Mat4 {
        let mut r = rot.to_mat4();
        let axis = [scale.x, scale.y, scale.z];
        for col in 0..3 {
            for row in 0..3 { r.0[col * 4 + row] *= axis[col]; }
        }
        r.0[12] = pos.x; r.0[13] = pos.y; r.0[14] = pos.z;
        r
    }
    pub fn perspective(fov_y: f32, aspect: f32, near: f32, far: f32) -> Mat4 {
        let f = 1.0 / (fov_y * 0.5).tan();
        let nf = 1.0 / (near - far);
        Mat4([
            f / aspect, 0.0, 0.0, 0.0,
            0.0, f, 0.0, 0.0,
            0.0, 0.0, (far + near) * nf, -1.0,
            0.0, 0.0, 2.0 * far * near * nf, 0.0,
        ])
    }
    pub fn look_at(eye: Vec3, target: Vec3, up: Vec3) -> Mat4 {
        let z = eye.sub(target).normalize();
        let x = up.cross(z).normalize();
        let y = z.cross(x);
        Mat4([
            x.x, y.x, z.x, 0.0,
            x.y, y.y, z.y, 0.0,
            x.z, y.z, z.z, 0.0,
            -x.dot(eye), -y.dot(eye), -z.dot(eye), 1.0,
        ])
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Rgba { pub r: u8, pub g: u8, pub b: u8, pub a: u8 }
impl Rgba {
    pub fn parse(hex: &str) -> Result<Self, String> {
        let s = hex.trim().trim_start_matches('#');
        if s.len() != 6 { return Err(format!("invalid hex color {:?}", hex)); }
        Ok(Self {
            r: u8::from_str_radix(&s[0..2], 16).map_err(|e| e.to_string())?,
            g: u8::from_str_radix(&s[2..4], 16).map_err(|e| e.to_string())?,
            b: u8::from_str_radix(&s[4..6], 16).map_err(|e| e.to_string())?,
            a: 255,
        })
    }
    pub fn rgb565(self) -> u16 {
        if self.a == 0 { return TRANSPARENT_KEY; }
        let v = ((self.r as u16 >> 3) << 11) | ((self.g as u16 >> 2) << 5) | (self.b as u16 >> 3);
        if v == 0 || v == TRANSPARENT_KEY { 1 } else { v }
    }
}
