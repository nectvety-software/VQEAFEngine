use std::fs;
use std::path::{Path, PathBuf};

use vqg_forge::{cli, fx, map, pixelspec, rig, validate_file};

fn ex(name: &str) -> PathBuf {
    Path::new(env!("CARGO_MANIFEST_DIR")).join("examples").join(name)
}

fn tmp(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("vqg-forge-test-{}-{}", std::process::id(), name));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

#[test]
fn pixelspec_slime_renders_frames_png_and_rgb565() {
    let spec = pixelspec::load_spec(&ex("slime.pixelspec.json")).unwrap();
    pixelspec::validate(&spec).unwrap();
    let out = pixelspec::render(&spec, None, 4).unwrap();
    assert_eq!(out.frame_w, 32);
    assert_eq!(out.frame_h, 32);
    assert_eq!(out.frames.len(), 4);
    assert_eq!(out.sheet.w, 128);
    assert_eq!(out.sheet.h, 32);
    assert!(out.frames[0].1.alpha_pixels() > 50);
    assert_eq!(out.sheet.to_png()[..8], *b"\x89PNG\r\n\x1a\n");
    assert_eq!(out.sheet.to_rgb565().len(), 128 * 32);
    // Alpha 0 maps to the magenta chroma key (blit_pixels is a raw RGB565 copy)
    assert_eq!(out.frames[0].1.get(0, 0).rgb565(), vqg_forge::color::TRANSPARENT_KEY);

    let dir = tmp("slime");
    let files = pixelspec::write_bundle(&out, &dir, "slime").unwrap();
    assert_eq!(files.len(), 5);
    let header = fs::read_to_string(dir.join("atlas.h")).unwrap();
    assert!(header.contains("const uint16_t slime_pixels[]"));
    assert!(header.contains("#define slime_FRAMES 4"));
    assert!(serde_json::from_slice::<serde_json::Value>(&fs::read(dir.join("sprite.json")).unwrap()).is_ok());
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn pixelspec_variants_change_palette() {
    let spec = pixelspec::load_spec(&ex("slime.pixelspec.json")).unwrap();
    let green = pixelspec::render(&spec, Some("green"), 0).unwrap();
    let blue = pixelspec::render(&spec, Some("blue"), 0).unwrap();
    assert_ne!(green.sheet.to_rgb565(), blue.sheet.to_rgb565());
    assert!(pixelspec::render(&spec, Some("nope"), 0).is_err());
}

#[test]
fn rig_anim_interpolates_and_emits_qeaf_clips() {
    let anim = rig::load(&ex("hero.anim.json")).unwrap();
    rig::validate(&anim).unwrap();
    let pose0 = rig::sample(&anim, "walk", 0.0).unwrap();
    let pose_mid = rig::sample(&anim, "walk", 0.25).unwrap();
    assert_ne!(pose0.get("arm_f").unwrap().rotate, pose_mid.get("arm_f").unwrap().rotate);
    assert!(rig::fps_of(&anim["clips"]["walk"]) > 0);
    let dir = tmp("rig");
    let files = rig::write_bundle(&anim, &dir, "hero", 0).unwrap();
    assert_eq!(files.len(), 2);
    let h = fs::read_to_string(dir.join("anim.h")).unwrap();
    assert!(h.contains("static const qeaf_g_clip_t hero_clips[]"));
    let frames = rig::render_rig_svg(&ex("hero.rig.svg"), &anim, "idle").unwrap();
    assert_eq!(frames.len(), 4);
    assert!(frames.iter().any(|f| f.alpha_pixels() > 100));
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn layout_spec_builds_tilemap_and_atlas() {
    let spec = map::load(&ex("meadow-layout.json")).unwrap();
    map::validate(&spec).unwrap();
    let built = map::build(&spec).unwrap();
    assert_eq!((built.cols, built.rows), (40, 25));
    assert_eq!(built.tile_size, 16);
    assert_eq!(built.tiles.len(), 40 * 25);
    assert!(built.tiles.iter().any(|v| *v == 1)); // water (non-walkable)
    assert!(built.solid_max >= 1);
    assert_eq!(built.atlas.to_rgb565().len(), built.atlas.w * built.atlas.h);
    let dir = tmp("map");
    let files = map::write_bundle(&built, &dir, "meadow").unwrap();
    assert_eq!(files.len(), 7);
    assert_eq!(fs::read(dir.join("map.tiles")).unwrap().len(), 1000);
    let h = fs::read_to_string(dir.join("map.h")).unwrap();
    assert!(h.contains("#define meadow_COLS 40"));
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn fx_spec_renders_frames_and_clips() {
    let spec = fx::load(&ex("slash.fx.json")).unwrap();
    fx::validate(&spec).unwrap();
    let (frames, w, h, meta) = fx::render(&spec).unwrap();
    assert!(!frames.is_empty());
    assert_eq!((w, h), (64, 64));
    assert_eq!(meta["clips"].as_array().unwrap().len(), 4);
    assert!(frames.iter().any(|(_, c)| c.alpha_pixels() > 10));
    let dir = tmp("fx");
    let files = fx::write_bundle(&spec, &dir, "slash").unwrap();
    assert_eq!(files.len(), 5);
    assert_eq!(fs::read(dir.join("fx.png")).unwrap()[..8], *b"\x89PNG\r\n\x1a\n");
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn frames_without_explicit_layers_still_paint_poses() {
    let mut spec = pixelspec::load_spec(&ex("slime.pixelspec.json")).unwrap();
    spec.as_object_mut().unwrap().remove("layers");
    let out = pixelspec::render(&spec, None, 0).unwrap();
    assert!(out.frames.iter().all(|(_, c)| c.alpha_pixels() > 50));
}

#[test]
fn png_uses_valid_zlib_stored_final_block() {
    let c = vqg_forge::raster::Canvas::new(4, 4);
    let png = c.to_png();
    let mut pos = 8usize; // after PNG signature
    while pos + 12 <= png.len() {
        let len = u32::from_be_bytes(png[pos..pos + 4].try_into().unwrap()) as usize;
        let kind = &png[pos + 4..pos + 8];
        if kind == b"IDAT" {
            // zlib 78 01 -> final stored block 0x01
            assert_eq!(&png[pos + 8..pos + 11], &[0x78, 0x01, 0x01]);
            return;
        }
        pos += 12 + len;
    }
    panic!("IDAT chunk not found");
}

#[test]
fn cli_validate_and_subcommands_work() {
    assert!(validate_file(&ex("slime.pixelspec.json")).unwrap().contains("pixelspec"));
    let dir = tmp("cli");
    let run = |args: Vec<String>| cli::run(&args).unwrap();
    run(vec!["sprite".into(), ex("slime.pixelspec.json").display().to_string(),
             "--out".into(), dir.join("sprite").display().to_string()]);
    run(vec!["anim".into(), ex("hero.anim.json").display().to_string(),
             "--rig".into(), ex("hero.rig.svg").display().to_string(),
             "--out".into(), dir.join("anim").display().to_string()]);
    run(vec!["map".into(), ex("meadow-layout.json").display().to_string(),
             "--out".into(), dir.join("map").display().to_string()]);
    run(vec!["fx".into(), ex("slash.fx.json").display().to_string(),
             "--out".into(), dir.join("fx").display().to_string()]);
    assert!(dir.join("sprite/atlas.h").is_file());
    assert!(dir.join("anim/rig.png").is_file());
    assert!(dir.join("map/map.tiles").is_file());
    assert!(dir.join("fx/fx.rgb565").is_file());
    let _ = fs::remove_dir_all(dir);
}
