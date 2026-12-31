//! CLI for vqg3d: doctor, demo, render, wfc.

use std::fs;
use std::path::Path;

use crate::{demo_scene, immediate2d, math::Rgba, raster, scene, wfc, VERSION};

fn arg(args: &[String], flag: &str) -> Result<Option<String>, String> {
    let mut it = args.iter();
    while let Some(a) = it.next() {
        if a == flag { return it.next().cloned().map(Some).ok_or_else(|| format!("{flag} needs a value")); }
        if let Some(v) = a.strip_prefix(&format!("{flag}=")) { return Ok(Some(v.to_string())); }
    }
    Ok(None)
}

fn write_bundle(dir: &Path, prefix: &str, fb: &raster::Framebuffer) -> Result<Vec<String>, String> {
    fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    let files = [
        (format!("{prefix}.png"), fb.to_png()),
        (format!("{prefix}.rgb565"), fb.to_rgb565_bytes()),
        (format!("{prefix}.h"), fb.to_c_header(prefix).into_bytes()),
    ];
    let mut written = Vec::new();
    for (name, data) in files {
        let p = dir.join(name);
        fs::write(&p, data).map_err(|e| format!("{}: {e}", p.display()))?;
        written.push(p.display().to_string());
    }
    Ok(written)
}

pub fn run(args: &[String]) -> Result<String, String> {
    let cmd = args.first().map(String::as_str).unwrap_or("doctor");
    match cmd {
        "doctor" => Ok(format!(
            "vqg3d {VERSION}\nport: three.js + PlayCanvas + Babylon.js + LittleJS + q1k3 + WFC\n\
             output: RGB565 frame + z-buffer, PNG preview, C header for qeaf_gfx.h / .vqg")),
        "demo" => {
            let out = arg(args, "--out")?.ok_or("demo needs --out DIR")?;
            let w: usize = arg(args, "--width")?.map(|v| v.parse().map_err(|_| "--width must be integer"))
                .transpose()?.unwrap_or(320);
            let h: usize = arg(args, "--height")?.map(|v| v.parse().map_err(|_| "--height must be integer"))
                .transpose()?.unwrap_or(240);
            let mut s = demo_scene();
            if let Some(t) = arg(args, "--anim-t")? {
                let t: f32 = t.parse().map_err(|_| "--anim-t must be float")?;
                s.apply_animation("drive", t);
            }
            let fb = raster::render_scene(&s, w, h, Rgba::parse("#e09a62")?);
            let files = write_bundle(Path::new(&out), "vqg3d_demo", &fb)?;
            Ok(format!("demo: {}x{} RGB565 + PNG + C header ({} files) -> {}", w, h, files.len(), out))
        }
        "render" => {
            let path = arg(args, "--scene")?.ok_or("render needs --scene FILE.json")?;
            let out = arg(args, "--out")?.ok_or("render needs --out DIR")?;
            let json: serde_json::Value = serde_json::from_str(&fs::read_to_string(&path)
                .map_err(|e| format!("{}: {e}", path))?).map_err(|e| e.to_string())?;
            let s = scene_from_json(&json)?;
            let fb = raster::render_scene(&s, 320, 240, Rgba::parse("#e09a62")?);
            let files = write_bundle(Path::new(&out), "vqg3d_scene", &fb)?;
            Ok(format!("render: {} files -> {}", files.len(), out))
        }
        "wfc" => {
            let out = arg(args, "--out")?.ok_or("wfc needs --out DIR")?;
            let w: usize = arg(args, "--width")?.map(|v| v.parse().map_err(|_| "bad --width"))
                .transpose()?.unwrap_or(8);
            let h: usize = arg(args, "--height")?.map(|v| v.parse().map_err(|_| "bad --height"))
                .transpose()?.unwrap_or(8);
            let seed: u64 = arg(args, "--seed")?.map(|v| v.parse().map_err(|_| "bad --seed"))
                .transpose()?.unwrap_or(7);
            let sample = [0usize, 1, 0, 1, 1, 0, 1, 0,
                          0, 1, 0, 1, 1, 0, 1, 0];
            let model = wfc::OverlappingModel::from_sample(&sample, 4, 4, 2)?;
            let grid = model.generate(w, h, seed)?;
            let colors = [Rgba::parse("#5aa344")?, Rgba::parse("#3b5dc9")?];
            let mut canvas = immediate2d::Canvas2D::new(w * 8, h * 8, colors[0]);
            for (i, &tile) in grid.iter().enumerate() {
                canvas.rect((i % w) as i32 * 8, (i / w) as i32 * 8, 8, 8, colors[tile]);
            }
            let mut fb = raster::Framebuffer::new(canvas.w, canvas.h);
            fb.rgb = canvas.rgb;
            let files = write_bundle(Path::new(&out), "vqg3d_wfc", &fb)?;
            Ok(format!("wfc: {}x{} tiles, seed={}, {} files -> {}", w, h, seed, files.len(), out))
        }
        other => Err(format!("unknown command {other:?}; use doctor|demo|render|wfc")),
    }
}

/// Minimal JSON scene loader (`{"camera":...,"nodes":[...]}`); falls back to demo scene.
fn scene_from_json(json: &serde_json::Value) -> Result<scene::Scene, String> {
    let mut s = demo_scene();
    if let Some(nodes) = json.get("nodes").and_then(serde_json::Value::as_array) {
        for entry in nodes {
            let name = entry.get("name").and_then(serde_json::Value::as_str).unwrap_or("node");
            let mut n = scene::Node::new(name);
            n.mesh = Some(0); n.material = Some(0);
            if let Some(p) = entry.get("position").and_then(serde_json::Value::as_array) {
                n.position = math_vec3(p);
            }
            if let Some(sc) = entry.get("scale").and_then(serde_json::Value::as_array) {
                n.scale = math_vec3(sc);
            }
            if let Some(rot) = entry.get("rotation_y").and_then(serde_json::Value::as_f64) {
                n.rotation = crate::math::Quat::from_axis_angle(crate::math::Vec3::new(0., 1., 0.), rot as f32);
            }
            s.add_node(n);
        }
    }
    Ok(s)
}
fn math_vec3(a: &[serde_json::Value]) -> crate::math::Vec3 {
    crate::math::Vec3::new(a.first().and_then(serde_json::Value::as_f64).unwrap_or(0.) as f32,
                           a.get(1).and_then(serde_json::Value::as_f64).unwrap_or(0.) as f32,
                           a.get(2).and_then(serde_json::Value::as_f64).unwrap_or(0.) as f32)
}
