//! vqg3d — unified 2D/3D graphics core for QEAF Os, ported from six projects.
//!
//! | Upstream | Ported core |
//! |---|---|
//! | three.js (MIT) | scene graph, Mesh/Material/Camera, transforms, perspective projection |
//! | PlayCanvas (MIT) | Entity/Component nodes, resource tables, scene hierarchy |
//! | Babylon.js (Apache-2.0) | PBR-lite material (roughness/metallic/emissive), keyframe animation clips |
//! | LittleJS (MIT) | immediate 2D canvas, keyed sprite blit, tilemap, deterministic particles |
//! | q1k3 (MIT) | perspective-correct software triangle rasterizer + 1/w z-buffer |
//! | WaveFunctionCollapse (MIT) | tiled + overlapping constraint solver |

pub mod cli;
pub mod immediate2d;
pub mod math;
pub mod raster;
pub mod scene;
pub mod wfc;

pub const VERSION: &str = "0.1.0";

use math::{Quat, Rgba, Vec3};
use scene::{AnimationClip, AnimationKey, Camera, Light, Material, Mesh, Node, Scene, Texture};

/// Build a late-afternoon city-block demo scene (three.js/PlayCanvas style).
pub fn demo_scene() -> Scene {
    let mut s = Scene::new(
        Camera {
            eye: Vec3::new(0.0, 6.5, 16.0),
            target: Vec3::new(0.0, 1.8, -4.0),
            up: Vec3::new(0.0, 1.0, 0.0),
            fov_y: 0.95, near: 0.15, far: 180.0,
        },
        Light::afternoon(),
    );
    let sky = Rgba::parse("#d98a58").unwrap();
    s.add_texture(Texture::checker("stone", 16, 16,
        Rgba::parse("#9aa4b0").unwrap(), Rgba::parse("#7c8898").unwrap(), 8));
    s.add_texture(Texture::checker("facade", 16, 16,
        Rgba::parse("#c8d6e5").unwrap(), Rgba::parse("#3b5dc9").unwrap(), 4));
    let cube = s.add_mesh(Mesh::cube());
    let plane = s.add_mesh(Mesh::plane());

    let ground = s.add_material(Material::new("ground", "#6f8a68"));
    let mut tower = Material::new("tower", "#e0e8f0");
    tower.texture = Some("facade".into()); tower.roughness = 0.5;
    let tower = s.add_material(tower);
    let mut road = Material::new("road", "#b0b8c4");
    road.texture = Some("stone".into());
    let road = s.add_material(road);
    let mut car = Material::new("car", "#d93a4b");
    car.roughness = 0.25; car.metallic = 0.55;
    let car = s.add_material(car);
    let mut neon = Material::new("neon", "#41a6f6");
    neon.emissive = 0.35;
    let neon = s.add_material(neon);

    let mut floor = Node::new("floor");
    floor.mesh = Some(plane); floor.material = Some(ground);
    floor.scale = Vec3::new(22., 1., 22.);
    s.add_node(floor);

    let mut strip = Node::new("road");
    strip.mesh = Some(plane); strip.material = Some(road);
    strip.position = Vec3::new(0., 0.02, 0.);
    strip.scale = Vec3::new(3., 1., 22.);
    s.add_node(strip);

    let towers = [
        (-6., 0., -5., Vec3::new(2.0, 5.0, 2.0)),
        ( 6., 0., -6., Vec3::new(2.5, 7.0, 2.0)),
        (-7., 0.,  5., Vec3::new(2.5, 4.0, 3.0)),
        ( 7., 0., -3., Vec3::new(2.0, 6.0, 2.5)),
    ];
    for (i, (x, y, z, sc)) in towers.iter().enumerate() {
        let mut n = Node::new(&format!("tower{}", i));
        n.mesh = Some(cube); n.material = Some(tower);
        n.position = Vec3::new(*x, *y + sc.y, *z);
        n.scale = *sc;
        s.add_node(n);
    }
    let mut car_node = Node::new("car");
    car_node.mesh = Some(cube); car_node.material = Some(car);
    car_node.position = Vec3::new(0., 0.6, 2.0);
    car_node.scale = Vec3::new(0.9, 0.6, 1.8);
    let car_idx = s.add_node(car_node);

    let mut beacon = Node::new("beacon");
    beacon.mesh = Some(cube); beacon.material = Some(neon);
    beacon.position = Vec3::new(0., 2.4, -3.0);
    beacon.scale = Vec3::new(0.5, 0.5, 0.5);
    s.add_node(beacon);

    s.animations.push(AnimationClip {
        name: "drive".into(),
        node: car_idx,
        keys: vec![
            AnimationKey { t: 0.0, position: Vec3::new(0., 0.6, 8.0), rotation: Quat::IDENTITY },
            AnimationKey { t: 0.5, position: Vec3::new(0., 0.6, -8.0), rotation: Quat::IDENTITY },
            AnimationKey { t: 1.0, position: Vec3::new(0., 0.6, 8.0), rotation: Quat::IDENTITY },
        ],
    });
    s.apply_animation("drive", 0.25);
    let _ = sky;
    s
}
