//! CLI for the Rust code-art 2D forge.

use std::path::{Path, PathBuf};

use crate::{fx, map, pixelspec, rig, validate_file, UPSTREAM, VERSION};

fn arg(args: &[String], flag: &str, has_value: bool) -> Result<Option<String>, String> {
    let mut it = args.iter();
    while let Some(a) = it.next() {
        if a == flag {
            if !has_value { return Ok(Some(String::new())); }
            return it.next().cloned().map(Some)
                .ok_or_else(|| format!("{flag} needs a value"));
        }
        if let Some(v) = a.strip_prefix(&format!("{flag}=")) {
            if !has_value { return Err(format!("{flag} takes no value")); }
            return Ok(Some(v.to_string()));
        }
    }
    Ok(None)
}

fn positional(args: &[String]) -> Option<String> {
    args.iter().find(|a| !a.starts_with('-')).cloned()
}

fn symbol_of(name: &str) -> String {
    let s: String = name.chars().map(|c| if c.is_ascii_alphanumeric() { c } else { '_' }).collect();
    let s = s.trim_start_matches('_');
    if s.is_empty() || s.chars().next().unwrap().is_ascii_digit() {
        format!("forge_{s}")
    } else {
        s.to_string()
    }
}

pub fn run(args: &[String]) -> Result<String, String> {
    let cmd = args.first().map(String::as_str).unwrap_or("doctor");
    match cmd {
        "doctor" => Ok(format!(
            "vqg-forge {VERSION}\nupstream codeart2d core ported to Rust: {UPSTREAM}\n\
             specs: pixelspec.v1, rig_anim.v1, layout_spec.v1, fx.v1\n\
             outputs: PNG, BGRA .rgba, RGB565 atlas + C header for qeaf_game.h")),
        "validate" => {
            let path = positional(&args[1..]).ok_or("validate needs a spec path")?;
            validate_file(Path::new(&path))
        }
        "sprite" => {
            let path = positional(&args[1..]).ok_or("sprite needs a pixelspec.json path")?;
            let out = arg(args, "--out", true)?.ok_or("sprite needs --out DIR")?;
            let variant = arg(args, "--variant", true)?;
            let cols: usize = arg(args, "--cols", true)?
                .map(|v| v.parse().map_err(|_| "--cols must be an integer"))
                .transpose()?.unwrap_or(0);
            let spec = pixelspec::load_spec(Path::new(&path))?;
            let name = spec.get("name").and_then(serde_json::Value::as_str).unwrap_or("sprite");
            let symbol = arg(args, "--symbol", true)?
                .unwrap_or_else(|| symbol_of(name));
            let result = pixelspec::render(&spec, variant.as_deref(), cols)?;
            let files = pixelspec::write_bundle(&result, Path::new(&out), &symbol)?;
            Ok(format!("sprite: {} frames ({}x{}), {} files written to {}",
                result.frames.len(), result.frame_w, result.frame_h, files.len(), out))
        }
        "anim" => {
            let path = positional(&args[1..]).ok_or("anim needs a rig_anim.json path")?;
            let out = arg(args, "--out", true)?.ok_or("anim needs --out DIR")?;
            let rig_svg = arg(args, "--rig", true)?;
            let clip = arg(args, "--clip", true)?.unwrap_or_else(|| {
                rig::clip_names(&rig::load(Path::new(&path)).unwrap_or_default())
                    .into_iter().next().unwrap_or_default()
            });
            let first: usize = arg(args, "--first-frame", true)?
                .map(|v| v.parse().map_err(|_| "--first-frame must be an integer"))
                .transpose()?.unwrap_or(0);
            let symbol = arg(args, "--symbol", true)?.unwrap_or_else(|| "hero".to_string());
            let anim = rig::load(Path::new(&path))?;
            let mut written = rig::write_bundle(&anim, Path::new(&out), &symbol, first)?;
            if let Some(rig_path) = rig_svg {
                let frames = rig::render_rig_svg(Path::new(&rig_path), &anim, &clip)?;
                let fw = frames.first().map(|f| f.w).unwrap_or(64);
                let fh = frames.first().map(|f| f.h).unwrap_or(64);
                let sheet = crate::raster::Canvas::sheet(&frames, fw, fh, 8);
                let dir = Path::new(&out);
                std::fs::create_dir_all(dir).map_err(|e| e.to_string())?;
                for (name, data) in [
                    ("rig.png", sheet.to_png()),
                    ("rig.rgb565", sheet.to_rgb565_bytes()),
                    ("rig.h", sheet.to_c_header(&format!("{symbol}_rig"), fw, fh).into_bytes()),
                ] {
                    let p: PathBuf = dir.join(name);
                    std::fs::write(&p, data).map_err(|e| e.to_string())?;
                    written.push(p.display().to_string());
                }
            }
            Ok(format!("anim: {} written to {}", written.len(), out))
        }
        "map" => {
            let path = positional(&args[1..]).ok_or("map needs a layout_spec.json path")?;
            let out = arg(args, "--out", true)?.ok_or("map needs --out DIR")?;
            let symbol = arg(args, "--symbol", true)?.unwrap_or_else(|| "level".to_string());
            let spec = map::load(Path::new(&path))?;
            let result = map::build(&spec)?;
            let files = map::write_bundle(&result, Path::new(&out), &symbol)?;
            Ok(format!("map: {}x{} tiles, solid_max={}, {} files written to {}",
                result.cols, result.rows, result.solid_max, files.len(), out))
        }
        "fx" => {
            let path = positional(&args[1..]).ok_or("fx needs an fx.json path")?;
            let out = arg(args, "--out", true)?.ok_or("fx needs --out DIR")?;
            let symbol = arg(args, "--symbol", true)?.unwrap_or_else(|| "fx".to_string());
            let spec = fx::load(Path::new(&path))?;
            let files = fx::write_bundle(&spec, Path::new(&out), &symbol)?;
            Ok(format!("fx: {} files written to {}", files.len(), out))
        }
        other => Err(format!("unknown command {other:?}; use doctor|validate|sprite|anim|map|fx")),
    }
}
