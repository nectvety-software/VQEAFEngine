use vqg3d::{cli, demo_scene, immediate2d, math, raster, wfc};
use std::fs;

#[test]
fn math_matrix_and_quaternion_round_trip() {
    let q = math::Quat::from_axis_angle(math::Vec3::new(0., 1., 0.), std::f32::consts::FRAC_PI_2);
    let v = q.rotate_vec3(math::Vec3::new(1., 0., 0.));
    assert!((v.z + 1.0).abs() < 1e-4, "expected rotation to -Z, got {:?}", v);
    let half = q.slerp(math::Quat::IDENTITY, 0.5);
    assert!((half.w - 0.9238795).abs() < 1e-4);
    let p = math::Mat4::perspective(1.0, 4.0 / 3.0, 0.1, 100.0)
        .mul(math::Mat4::look_at(math::Vec3::new(0., 0., 5.), math::Vec3::new(0., 0., 0.),
                                 math::Vec3::new(0., 1., 0.)));
    let c = p.transform(math::Vec4 { x: 0., y: 0., z: 0., w: 1.0 });
    assert!(c.w > 4.9 && c.w < 5.1);
}

#[test]
fn scene_graph_animation_and_material() {
    let mut s = demo_scene();
    assert!(s.nodes.len() >= 8);
    assert!(s.textures.len() == 2);
    assert!(s.materials.iter().any(|m| m.texture.is_some()));
    let before = s.nodes.iter().find(|n| n.name == "car").unwrap().position.z;
    s.apply_animation("drive", 0.3);
    let after = s.nodes.iter().find(|n| n.name == "car").unwrap().position.z;
    assert_ne!(before, after);
}

#[test]
fn rasterizer_draws_shaded_3d_scene() {
    let s = demo_scene();
    let fb = raster::render_scene(&s, 160, 120, math::Rgba::parse("#e09a62").unwrap());
    assert_eq!(fb.rgb.len(), 160 * 120);
    assert_eq!(fb.to_rgb565_bytes().len(), 160 * 120 * 2);
    let unique: std::collections::HashSet<u16> = fb.rgb.iter().copied().collect();
    assert!(unique.len() > 20, "expected textured shaded scene, got {} colours", unique.len());
    assert!(fb.z.iter().any(|&z| z > 0.0), "z-buffer never written");
    let png = fb.to_png();
    assert_eq!(&png[..8], b"\x89PNG\r\n\x1a\n");
    assert!(fb.to_c_header("scene").contains("static const uint16_t scene_pixels[]"));
}

#[test]
fn immediate2d_lines_sprites_and_particles() {
    let mut c = immediate2d::Canvas2D::new(32, 32, math::Rgba::parse("#102030").unwrap());
    c.line(0, 0, 31, 31, math::Rgba::parse("#ffffff").unwrap());
    c.circle(8, 8, 3, math::Rgba::parse("#ff0000").unwrap());
    let mut atlas = vec![math::TRANSPARENT_KEY; 4 * 4];
    atlas[0] = 0x07E0;
    c.sprite(&atlas, 4, 4, 4, 1, 0, 20, 20);
    assert_eq!(c.rgb[20 * 32 + 20], 0x07E0);
    let mut p = immediate2d::Particles::new(8, 9.8);
    p.emit(1.0, 1.0, 0.0, 1.0, 0.5, math::Rgba::parse("#ffe066").unwrap());
    p.update(0.1);
    assert_eq!(p.items.len(), 1);
    p.draw(&mut c);
    assert_eq!(c.to_rgb565_bytes().len(), 32 * 32 * 2);
}

#[test]
fn wfc_tiled_and_overlapping_are_deterministic() {
    let sample = [0usize, 1, 0, 1, 1, 0, 1, 0,
                  0, 1, 0, 1, 1, 0, 1, 0];
    let tiled = wfc::TiledModel::from_sample(&sample, 4, 4, 2).unwrap();
    let a = tiled.generate(8, 8, 7).unwrap();
    let b = tiled.generate(8, 8, 7).unwrap();
    assert_eq!(a, b);
    assert_eq!(a.len(), 64);
    let ov = wfc::OverlappingModel::from_sample(&sample, 4, 4, 2).unwrap();
    let c = ov.generate(8, 8, 7).unwrap();
    assert_eq!(c.len(), 64);
}

#[test]
fn cli_demo_and_wfc_emit_files() {
    let dir = std::env::temp_dir().join(format!("vqg3d-cli-test-{}", std::process::id()));
    let out = dir.join("demo");
    let text = cli::run(&["demo".into(), "--out".into(), out.display().to_string(),
                          "--width".into(), "64".into(), "--height".into(), "48".into()]).unwrap();
    assert!(text.contains("RGB565"));
    assert!(out.join("vqg3d_demo.png").is_file());
    assert!(out.join("vqg3d_demo.rgb565").is_file());
    assert_eq!(fs::read(out.join("vqg3d_demo.rgb565")).unwrap().len(), 64 * 48 * 2);
    let wout = dir.join("wfc");
    cli::run(&["wfc".into(), "--out".into(), wout.display().to_string(),
               "--width".into(), "8".into(), "--height".into(), "8".into()]).unwrap();
    assert!(wout.join("vqg3d_wfc.png").is_file());
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn c_runtime_header_is_standalone() {
    let p = std::path::Path::new(env!("CARGO_MANIFEST_DIR"))
        .join("../../framework/application_api/qeaf_gfx.h");
    let h = fs::read_to_string(p).unwrap();
    assert!(h.contains("qeaf_gfx_draw_triangle"));
    assert!(h.contains("qeaf_gfx_wfc_solve"));
    assert!(h.contains("qeaf_gfx_sprite"));
    assert!(h.contains("#define QEAF_GFX_KEY 0xF81Fu"));
}
