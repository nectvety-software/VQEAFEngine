//! `codeart2d.pixelspec.v1` deterministic rasterizer (ported from ASF to Rust).
//!
//! Produces RGBA8 frames, a uniform RGB565 atlas for `qeaf_game.h`, PNG preview,
//! raw BGRA `.rgba` and `sprite.json` engine metadata.

use serde_json::Value;
use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

use crate::color::{parse_palette, Rgba};
use crate::raster::Canvas;

pub struct SpriteOutput {
    pub frames: Vec<(String, Canvas)>,
    pub sheet: Canvas,
    pub frame_w: usize,
    pub frame_h: usize,
    pub anchor: [i32; 2],
    pub meta: Value,
}

fn rows_owned(v: &Value, poses: &BTreeMap<String, Vec<String>>) -> Result<Vec<String>, String> {
    if let Some(name) = v.as_str() {
        return poses.get(name).cloned()
            .ok_or_else(|| format!("unknown pose {:?}", name));
    }
    let arr = v.as_array().ok_or("rows must be a pose name or string array")?;
    arr.iter().map(|x| x.as_str().map(str::to_string)
        .ok_or_else(|| "rows must contain strings".into())).collect()
}

fn paint_rows(canvas: &mut Canvas, rows: &[String], palette: &BTreeMap<String, Rgba>,
              ox: i32, oy: i32) -> Result<(), String> {
    for (y, row) in rows.iter().enumerate() {
        for (x, ch) in row.chars().enumerate() {
            if ch == '.' || ch == ' ' {
                continue;
            }
            let key = ch.to_string();
            let color = palette.get(&key)
                .ok_or_else(|| format!("palette has no entry for {:?}", ch))?;
            canvas.blend(ox + x as i32, oy + y as i32, *color);
        }
    }
    Ok(())
}

pub fn load_spec(path: &Path) -> Result<Value, String> {
    let text = fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let v: Value = serde_json::from_str(&text).map_err(|e| format!("{}: {e}", path.display()))?;
    let schema = v.get("schema").and_then(Value::as_str).unwrap_or("");
    if schema != "codeart2d.pixelspec.v1" {
        return Err(format!("expected schema codeart2d.pixelspec.v1, got {:?}", schema));
    }
    Ok(v)
}

pub fn validate(spec: &Value) -> Result<(), String> {
    let canvas = spec.get("canvas").and_then(Value::as_array)
        .ok_or("canvas must be [w, h]")?;
    if canvas.len() != 2 || canvas[0].as_u64().unwrap_or(0) == 0 || canvas[1].as_u64().unwrap_or(0) == 0 {
        return Err("canvas must be positive [w, h]".into());
    }
    let palette = spec.get("palette").ok_or("palette missing")?;
    parse_palette(palette, None)?;
    for (name, variant) in spec.get("variants").and_then(Value::as_object).unwrap_or(&serde_json::Map::new()) {
        parse_palette(palette, Some(variant))
            .map_err(|e| format!("variant {name}: {e}"))?;
    }
    let poses = spec.get("poses").and_then(Value::as_object).ok_or("poses missing")?;
    for (name, rows) in poses {
        let arr = rows.as_array().ok_or_else(|| format!("pose {name} must be an array"))?;
        if arr.is_empty() || !arr.iter().all(Value::is_string) {
            return Err(format!("pose {name} must have string rows"));
        }
    }
    if let Some(frames) = spec.get("frames").and_then(Value::as_array) {
        for f in frames {
            let fl = f.get("layers").and_then(Value::as_object)
                .ok_or("frame missing layers")?;
            for (lname, cfg) in fl {
                if let Some(rows) = cfg.get("rows") {
                    rows_owned(rows, &default_poses(spec))?;
                }
                let _ = lname;
            }
        }
    }
    Ok(())
}

fn default_poses(spec: &Value) -> BTreeMap<String, Vec<String>> {
    let mut out = BTreeMap::new();
    if let Some(map) = spec.get("poses").and_then(Value::as_object) {
        for (k, v) in map {
            if let Some(rows) = v.as_array() {
                let strings: Vec<String> = rows.iter().filter_map(Value::as_str).map(str::to_string).collect();
                out.insert(k.clone(), strings);
            }
        }
    }
    out
}

pub fn render(spec: &Value, variant: Option<&str>, cols: usize) -> Result<SpriteOutput, String> {
    validate(spec)?;
    let cw = spec["canvas"][0].as_u64().unwrap() as usize;
    let ch = spec["canvas"][1].as_u64().unwrap() as usize;
    let anchor = [
        spec.get("anchor_px").and_then(|a| a[0].as_i64()).unwrap_or(cw as i64 / 2) as i32,
        spec.get("anchor_px").and_then(|a| a[1].as_i64()).unwrap_or(ch as i64 - 1) as i32,
    ];
    let variant_value = match variant {
        Some(name) => Some(spec.get("variants").and_then(|v| v.get(name))
            .ok_or_else(|| format!("unknown variant {:?}", name))?),
        None => None,
    };
    let palette = parse_palette(&spec["palette"], variant_value)?;
    let poses = default_poses(spec);
    let outline_color = spec.get("outline").and_then(|o| o.get("color"))
        .and_then(Value::as_str)
        .and_then(|k| palette.get(k).copied());

    let mut layers: Vec<(String, i64, i32, i32, Vec<String>)> = Vec::new();
    if let Some(arr) = spec.get("layers").and_then(Value::as_array) {
        for layer in arr {
            let name = layer.get("name").and_then(Value::as_str).unwrap_or("").to_string();
            let z = layer.get("z").and_then(Value::as_i64).unwrap_or(0);
            let origin = layer.get("origin").and_then(Value::as_array);
            let ox = origin.and_then(|o| o[0].as_i64()).unwrap_or(0) as i32;
            let oy = origin.and_then(|o| o[1].as_i64()).unwrap_or(0) as i32;
            let rows = match layer.get("rows") {
                Some(v) => rows_owned(v, &poses)?,
                None => Vec::new(),
            };
            layers.push((name, z, ox, oy, rows));
        }
    }
    // Specs that define poses + frames without an explicit `layers` array still
    // need a default layer so per-frame layer entries (e.g. {"body": {"rows": "rest"}})
    // resolve against the named poses.
    if layers.is_empty() {
        layers.push(("body".into(), 0, 0, 0, Vec::new()));
    }
    layers.sort_by_key(|l| l.1);

    let frames_spec: Vec<Value> = match spec.get("frames").and_then(Value::as_array) {
        Some(arr) => arr.to_vec(),
        None => poses.keys().map(|k| serde_json::json!({"name": k})).collect(),
    };
    if frames_spec.is_empty() {
        return Err("pixelspec has no frames".into());
    }

    let mut frames = Vec::new();
    for spec_frame in &frames_spec {
        let name = spec_frame.get("name").and_then(Value::as_str).unwrap_or("frame").to_string();
        let mut frame = Canvas::new(cw, ch);
        if let Some(cfg) = spec_frame.get("layers").and_then(Value::as_object) {
            for (lname, _z, ox, oy, default_rows) in &layers {
                let lcfg = cfg.get(lname);
                let rows = if let Some(v) = lcfg.and_then(|c| c.get("rows")) {
                    rows_owned(v, &poses)?
                } else {
                    default_rows.clone()
                };
                let dx = lcfg.and_then(|c| c.get("dx")).and_then(Value::as_i64).unwrap_or(0) as i32;
                let dy = lcfg.and_then(|c| c.get("dy")).and_then(Value::as_i64).unwrap_or(0) as i32;
                paint_rows(&mut frame, &rows, &palette, ox + dx, oy + dy)?;
            }
        } else {
            for (_lname, _z, ox, oy, rows) in &layers {
                paint_rows(&mut frame, rows, &palette, *ox, *oy)?;
            }
        }
        if let Some(color) = outline_color {
            frame.outline(color);
        }
        frames.push((name, frame));
    }

    let canvases: Vec<Canvas> = frames.iter().map(|(_, c)| c.clone()).collect();
    let sheet = Canvas::sheet(&canvases, cw, ch, cols);
    let frame_meta: Vec<Value> = frames.iter().enumerate().map(|(i, (name, c))| {
        serde_json::json!({
            "index": i, "name": name, "x": (i % sheet_cols(cols, frames.len())) * cw,
            "y": (i / sheet_cols(cols, frames.len())) * ch,
            "w": cw, "h": ch, "alpha_pixels": c.alpha_pixels()
        })
    }).collect();
    let meta = serde_json::json!({
        "schema": "vqg-forge.sprite.v1",
        "source": "codeart2d.pixelspec.v1",
        "variant": variant,
        "canvas": [cw, ch],
        "anchor_px": anchor,
        "sheet": [sheet.w, sheet.h],
        "cols": sheet_cols(cols, frames.len()),
        "rows": (frames.len() + sheet_cols(cols, frames.len()) - 1) / sheet_cols(cols, frames.len()),
        "frames": frame_meta,
        "clips": spec.get("clips").cloned().unwrap_or(Value::Null),
    });
    Ok(SpriteOutput { frames, sheet, frame_w: cw, frame_h: ch, anchor, meta })
}

fn sheet_cols(cols: usize, count: usize) -> usize {
    if cols == 0 { count.max(1) } else { cols }
}

/// Write the standard bundle: PNG preview, RGB565 atlas + C header, BGRA `.rgba`,
/// and `sprite.json`.
pub fn write_bundle(out: &SpriteOutput, dir: &Path, symbol: &str) -> Result<Vec<String>, String> {
    fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    let mut written = Vec::new();
    let files = [
        ("sheet.png", out.sheet.to_png()),
        ("sheet.rgb565", out.sheet.to_rgb565_bytes()),
        ("sheet.rgba", out.sheet.to_bgra()),
        ("atlas.h", out.sheet.to_c_header(symbol, out.frame_w, out.frame_h).into_bytes()),
        ("sprite.json", serde_json::to_vec_pretty(&out.meta).map_err(|e| e.to_string())?),
    ];
    for (name, bytes) in files {
        let path = dir.join(name);
        fs::write(&path, bytes).map_err(|e| format!("{}: {e}", path.display()))?;
        written.push(path.display().to_string());
    }
    Ok(written)
}
