//! Scene graph, meshes, materials, lights and animation tracks.
//! Combines three.js (Object3D/Mesh/Material), PlayCanvas (Entity + Component
//! graph) and Babylon.js (PBR-lite material + keyframe animation) concepts.

use std::collections::BTreeMap;
use crate::math::{Mat4, Quat, Rgba, Vec3};

#[derive(Clone, Debug)]
pub struct Vertex {
    pub pos: Vec3,
    pub normal: Vec3,
    pub uv: (f32, f32),
}

#[derive(Clone, Debug)]
pub struct Mesh {
    pub name: String,
    pub vertices: Vec<Vertex>,
    pub indices: Vec<u32>,
}

impl Mesh {
    /// Unit cube centred at origin (24 vertices, 12 triangles).
    pub fn cube() -> Self {
        let faces: [([Vec3; 4], Vec3); 6] = [
            ([Vec3::new(-1.,-1., 1.), Vec3::new( 1.,-1., 1.), Vec3::new( 1., 1., 1.), Vec3::new(-1., 1., 1.)], Vec3::new(0.,0.,1.)),
            ([Vec3::new( 1.,-1.,-1.), Vec3::new(-1.,-1.,-1.), Vec3::new(-1., 1.,-1.), Vec3::new( 1., 1.,-1.)], Vec3::new(0.,0.,-1.)),
            ([Vec3::new(-1., 1., 1.), Vec3::new( 1., 1., 1.), Vec3::new( 1., 1.,-1.), Vec3::new(-1., 1.,-1.)], Vec3::new(0.,1.,0.)),
            ([Vec3::new(-1.,-1.,-1.), Vec3::new( 1.,-1.,-1.), Vec3::new( 1.,-1., 1.), Vec3::new(-1.,-1., 1.)], Vec3::new(0.,-1.,0.)),
            ([Vec3::new( 1.,-1., 1.), Vec3::new( 1.,-1.,-1.), Vec3::new( 1., 1.,-1.), Vec3::new( 1., 1., 1.)], Vec3::new(1.,0.,0.)),
            ([Vec3::new(-1.,-1.,-1.), Vec3::new(-1.,-1., 1.), Vec3::new(-1., 1., 1.), Vec3::new(-1., 1.,-1.)], Vec3::new(-1.,0.,0.)),
        ];
        let uvs = [(0.,0.), (1.,0.), (1.,1.), (0.,1.)];
        let mut vertices = Vec::new();
        let mut indices = Vec::new();
        for (corners, normal) in faces {
            let base = vertices.len() as u32;
            for (c, uv) in corners.iter().zip(uvs) {
                vertices.push(Vertex { pos: *c, normal, uv });
            }
            indices.extend_from_slice(&[base, base + 1, base + 2, base, base + 2, base + 3]);
        }
        Self { name: "cube".into(), vertices, indices }
    }

    pub fn plane() -> Self {
        Self {
            name: "plane".into(),
            vertices: vec![
                Vertex { pos: Vec3::new(-1., 0., -1.), normal: Vec3::new(0.,1.,0.), uv: (0.,0.) },
                Vertex { pos: Vec3::new( 1., 0., -1.), normal: Vec3::new(0.,1.,0.), uv: (1.,0.) },
                Vertex { pos: Vec3::new( 1., 0.,  1.), normal: Vec3::new(0.,1.,0.), uv: (1.,1.) },
                Vertex { pos: Vec3::new(-1., 0.,  1.), normal: Vec3::new(0.,1.,0.), uv: (0.,1.) },
            ],
            indices: vec![0, 1, 2, 0, 2, 3],
        }
    }
}

#[derive(Clone, Debug)]
pub struct Texture {
    pub name: String,
    pub w: usize,
    pub h: usize,
    pub rgba: Vec<u8>, // RGBA8, row-major
}

impl Texture {
    pub fn solid(name: &str, w: usize, h: usize, color: Rgba) -> Self {
        let mut rgba = Vec::with_capacity(w * h * 4);
        for _ in 0..w * h { rgba.extend_from_slice(&[color.r, color.g, color.b, 255]); }
        Self { name: name.into(), w, h, rgba }
    }
    pub fn checker(name: &str, w: usize, h: usize, a: Rgba, b: Rgba, cell: usize) -> Self {
        let mut rgba = Vec::with_capacity(w * h * 4);
        for y in 0..h {
            for x in 0..w {
                let c = if ((x / cell) + (y / cell)) % 2 == 0 { a } else { b };
                rgba.extend_from_slice(&[c.r, c.g, c.b, 255]);
            }
        }
        Self { name: name.into(), w, h, rgba }
    }
    pub fn sample(&self, u: f32, v: f32) -> Rgba {
        let x = ((u.fract() + 1.0).fract() * self.w as f32) as usize % self.w;
        let y = ((v.fract() + 1.0).fract() * self.h as f32) as usize % self.h;
        let i = (y * self.w + x) * 4;
        Rgba { r: self.rgba[i], g: self.rgba[i+1], b: self.rgba[i+2], a: self.rgba[i+3] }
    }
}

#[derive(Clone, Debug)]
pub struct Material {
    pub name: String,
    pub base_color: Rgba,
    pub roughness: f32,   // 0..1 (Babylon/three.js PBR-lite)
    pub metallic: f32,    // 0..1
    pub emissive: f32,    // 0..1 self-illumination
    pub texture: Option<String>,
    pub double_sided: bool,
}

impl Material {
    pub fn new(name: &str, hex: &str) -> Self {
        Self {
            name: name.into(), base_color: Rgba::parse(hex).unwrap_or(Rgba { r: 200, g: 200, b: 200, a: 255 }),
            roughness: 0.65, metallic: 0.0, emissive: 0.0, texture: None, double_sided: false,
        }
    }
}

#[derive(Clone, Debug)]
pub struct Light {
    pub direction: Vec3, // directional light travels along -direction
    pub color: Vec3,     // linear-ish 0..1
    pub intensity: f32,
    pub ambient: Vec3,
}

impl Light {
    pub fn afternoon() -> Self {
        Self {
            direction: Vec3::new(-0.5, -0.8, -0.35).normalize(),
            color: Vec3::new(1.0, 0.85, 0.65),
            intensity: 0.9,
            ambient: Vec3::new(0.28, 0.32, 0.42),
        }
    }
}

#[derive(Clone, Debug)]
pub struct Camera {
    pub eye: Vec3,
    pub target: Vec3,
    pub up: Vec3,
    pub fov_y: f32,
    pub near: f32,
    pub far: f32,
}

impl Camera {
    pub fn view_proj(&self, aspect: f32) -> Mat4 {
        Mat4::perspective(self.fov_y, aspect, self.near, self.far)
            .mul(Mat4::look_at(self.eye, self.target, self.up))
    }
}

#[derive(Clone, Debug)]
pub struct Node {
    pub name: String,
    pub parent: Option<usize>,
    pub position: Vec3,
    pub rotation: Quat,
    pub scale: Vec3,
    pub mesh: Option<usize>,
    pub material: Option<usize>,
    pub components: BTreeMap<String, f32>,
}

impl Node {
    pub fn new(name: &str) -> Self {
        Self {
            name: name.into(), parent: None, position: Vec3::new(0., 0., 0.),
            rotation: Quat::IDENTITY, scale: Vec3::new(1., 1., 1.),
            mesh: None, material: None, components: BTreeMap::new(),
        }
    }
    pub fn local_matrix(&self) -> Mat4 {
        Mat4::trs(self.position, self.rotation, self.scale)
    }
}

#[derive(Clone, Debug)]
pub struct AnimationKey { pub t: f32, pub position: Vec3, pub rotation: Quat }
#[derive(Clone, Debug)]
pub struct AnimationClip {
    pub name: String,
    pub node: usize,
    pub keys: Vec<AnimationKey>,
}

impl AnimationClip {
    pub fn sample(&self, t: f32) -> Option<(Vec3, Quat)> {
        if self.keys.is_empty() { return None; }
        let mut a = &self.keys[0];
        for b in &self.keys[1..] {
            if t <= b.t {
                let span = (b.t - a.t).max(1e-6);
                let u = ((t - a.t) / span).clamp(0.0, 1.0);
                let pos = Vec3::new(
                    a.position.x + (b.position.x - a.position.x) * u,
                    a.position.y + (b.position.y - a.position.y) * u,
                    a.position.z + (b.position.z - a.position.z) * u,
                );
                return Some((pos, a.rotation.slerp(b.rotation, u)));
            }
            a = b;
        }
        Some((a.position, a.rotation))
    }
}

#[derive(Clone, Debug)]
pub struct Scene {
    pub nodes: Vec<Node>,
    pub meshes: Vec<Mesh>,
    pub materials: Vec<Material>,
    pub textures: Vec<Texture>,
    pub camera: Camera,
    pub light: Light,
    pub animations: Vec<AnimationClip>,
}

impl Scene {
    pub fn new(camera: Camera, light: Light) -> Self {
        Self { nodes: Vec::new(), meshes: Vec::new(), materials: Vec::new(),
               textures: Vec::new(), camera, light, animations: Vec::new() }
    }
    pub fn add_mesh(&mut self, mesh: Mesh) -> usize {
        let i = self.meshes.len(); self.meshes.push(mesh); i
    }
    pub fn add_material(&mut self, mat: Material) -> usize {
        let i = self.materials.len(); self.materials.push(mat); i
    }
    pub fn add_texture(&mut self, tex: Texture) -> usize {
        let i = self.textures.len(); self.textures.push(tex); i
    }
    pub fn add_node(&mut self, mut node: Node) -> usize {
        if let Some(p) = node.parent {
            node.position = self.nodes[p].position.add(node.position);
        }
        let i = self.nodes.len(); self.nodes.push(node); i
    }
    pub fn world_matrix(&self, index: usize) -> Mat4 {
        let mut m = self.nodes[index].local_matrix();
        let mut cur = self.nodes[index].parent;
        while let Some(p) = cur {
            m = self.nodes[p].local_matrix().mul(m);
            cur = self.nodes[p].parent;
        }
        m
    }
    pub fn apply_animation(&mut self, clip_name: &str, t: f32) {
        if let Some(clip) = self.animations.iter().find(|c| c.name == clip_name) {
            if let Some((pos, rot)) = clip.sample(t) {
                self.nodes[clip.node].position = pos;
                self.nodes[clip.node].rotation = rot;
            }
        }
    }
}
