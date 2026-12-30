//! `codeart2d.fx.v1` deterministic frame renderer (ported to Rust).
//!
//! Renders slash arcs, flashes, sparks, rings, dust and projectiles with a
//! seeded PRNG, then packs them into a QEAF RGB565 atlas.

use serde_json::Value;
use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

use crate::color::{parse_palette, Rgba};
use crate::raster::Canvas;

fn rng(seed: u64) -> impl FnMut() -> f32 {
    let mut s = seed | 1;
    move || {
        s ^= s << 13; s ^= s >> 7; s ^= s << 17;
        ((s >> 40) as f32) / ((1u64 << 24) as f32)
    }
}

fn ramp_color(palette: &BTreeMap<String, Rgba>, ramp: &[String], t: f32) -> Rgba {
    if ramp.is_empty() { return Rgba { r: 255, g: 255, b: 255, a: 255 }; }
    let pos = (t.clamp(0.0, 1.0) * (ramp.len() - 1) as f32).round() as usize;
    palette.get(&ramp[pos.min(ramp.len() - 1)]).copied()
        .unwrap_or(Rgba { r: 255, g: 255, b: 255, a: 255 })
}

fn disc(canvas: &mut Canvas, cx: f32, cy: f32, radius: f32, color: Rgba) {
    let r2 = radius * radius;
    for y in (cy - radius).floor() as i32..=(cy + radius).ceil() as i32 {
        for x in (cx - radius).floor() as i32..=(cx + radius).ceil() as i32 {
            let dx = x as f32 + 0.5 - cx;
            let dy = y as f32 + 0.5 - cy;
            if dx * dx + dy * dy <= r2 {
                canvas.blend(x, y, color);
            }
        }
    }
}

fn line(canvas: &mut Canvas, x0: f32, y0: f32, x1: f32, y1: f32, width: f32, color: Rgba) {
    let steps = (((x1 - x0).powi(2) + (y1 - y0).powi(2)).sqrt() * 2.0).ceil() as usize + 1;
    for i in 0..steps {
        let t = i as f32 / steps as f32;
        disc(canvas, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, width.max(0.6), color);
    }
}

pub fn load(path: &Path) -> Result<Value, String> {
    let text = fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let v: Value = serde_json::from_str(&text).map_err(|e| format!("{}: {e}", path.display()))?;
    if v.get("schema").and_then(Value::as_str) != Some("codeart2d.fx.v1") {
        return Err("expected schema codeart2d.fx.v1".into());
    }
    Ok(v)
}

pub fn validate(spec: &Value) -> Result<(), String> {
    let c = spec.get("canvas").and_then(Value::as_array).ok_or("fx canvas missing")?;
    if c.len() != 2 || c[0].as_u64().unwrap_or(0) == 0 || c[1].as_u64().unwrap_or(0) == 0 {
        return Err("fx canvas must be positive [w, h]".into());
    }
    parse_palette(spec.get("palette").unwrap_or(&Value::Object(serde_json::Map::new())), None)?;
    let effects = spec.get("effects").and_then(Value::as_array).ok_or("effects missing")?;
    if effects.is_empty() { return Err("effects must not be empty".into()); }
    Ok(())
}

pub fn render(spec: &Value) -> Result<(Vec<(String, Canvas)>, usize, usize, Value), String> {
    validate(spec)?;
    let w = spec["canvas"][0].as_u64().unwrap() as usize;
    let h = spec["canvas"][1].as_u64().unwrap() as usize;
    let palette = parse_palette(spec.get("palette").unwrap_or(&Value::Null), None)?;
    let mut frames = Vec::new();
    let mut meta_clips = Vec::new();
    for effect in spec["effects"].as_array().unwrap() {
        let id = effect.get("id").and_then(Value::as_str).unwrap_or("fx");
        let duration = effect.get("durationMs").and_then(Value::as_f64).unwrap_or(400.0).max(1.0);
        let fps = effect.get("fps").and_then(Value::as_f64).unwrap_or(12.0).clamp(1.0, 60.0);
        let count = ((duration / 1000.0) * fps).round() as usize + 1;
        let seed = effect.get("seed").and_then(Value::as_u64).unwrap_or(7);
        let ramps: BTreeMap<String, Vec<String>> = effect.get("ramps").and_then(Value::as_object)
            .map(|m| m.iter().map(|(k, v)| {
                (k.clone(), v.as_array().map(|a| a.iter().filter_map(Value::as_str).map(str::to_string).collect())
                    .unwrap_or_default())
            }).collect()).unwrap_or_default();
        let first = frames.len();
        for i in 0..count {
            let t = i as f32 / (count - 1).max(1) as f32;
            let ms = t * duration as f32;
            let mut jitter = rng(seed ^ (i as u64 * 0x9e37_79b9));
            let mut canvas = Canvas::new(w, h);
            for prim in effect.get("primitives").and_then(Value::as_array).unwrap_or(&Vec::new()) {
                let kind = prim.get("type").and_then(Value::as_str).unwrap_or("");
                let ramp = prim.get("ramp").and_then(Value::as_str)
                    .and_then(|r| ramps.get(r)).cloned().unwrap_or_default();
                let life = prim.get("lifeMs").and_then(Value::as_f64).unwrap_or(duration as f64) as f32;
                let lt = (ms / life.max(1.0)).clamp(0.0, 1.0);
                let color = ramp_color(&palette, &ramp, lt);
                let origin = prim.get("origin").and_then(Value::as_array);
                let ox = origin.and_then(|a| a[0].as_f64()).unwrap_or(w as f64 / 2.0) as f32;
                let oy = origin.and_then(|a| a[1].as_f64()).unwrap_or(h as f64 / 2.0) as f32;
                match kind {
                    "slash" => {
                        let cx = prim.get("center").and_then(|a| a[0].as_f64()).unwrap_or(ox as f64) as f32;
                        let cy = prim.get("center").and_then(|a| a[1].as_f64()).unwrap_or(oy as f64) as f32;
                        let radius = prim.get("radius").and_then(Value::as_f64).unwrap_or(16.0) as f32;
                        let from = prim.get("from").and_then(Value::as_f64).unwrap_or(-150.0) as f32;
                        let to = prim.get("to").and_then(Value::as_f64).unwrap_or(30.0) as f32;
                        let width = prim.get("width").and_then(Value::as_f64).unwrap_or(6.0) as f32;
                        let sweep = from + (to - from) * lt.min(0.85);
                        let steps = 36;
                        for s in 0..steps {
                            let a0 = from.to_radians() + (sweep - from).to_radians() * s as f32 / steps as f32;
                            let a1 = from.to_radians() + (sweep - from).to_radians() * (s + 1) as f32 / steps as f32;
                            let fade = (1.0 - lt * 0.7).max(0.05);
                            let c = Rgba { a: (color.a as f32 * fade) as u8, ..color };
                            line(&mut canvas,
                                 cx + a0.cos() * radius, cy + a0.sin() * radius,
                                 cx + a1.cos() * radius, cy + a1.sin() * radius,
                                 width * (1.0 - lt * 0.5), c);
                        }
                    }
                    "flash" => {
                        let rays = prim.get("rays").and_then(Value::as_u64).unwrap_or(4) as usize;
                        let len = prim.get("rayLength").and_then(Value::as_f64).unwrap_or(8.0) as f32;
                        let rot = prim.get("rotation").and_then(Value::as_f64).unwrap_or(0.0) as f32;
                        let rad = prim.get("radius").and_then(Value::as_f64).unwrap_or(2.0) as f32;
                        let fade = (1.0 - lt).max(0.0);
                        if fade > 0.0 {
                            let c = Rgba { a: (color.a as f32 * fade) as u8, ..color };
                            disc(&mut canvas, ox, oy, rad * fade + 0.5, c);
                            for r in 0..rays {
                                let a = (rot + r as f32 * 360.0 / rays as f32).to_radians();
                                line(&mut canvas, ox, oy,
                                     ox + a.cos() * len * fade, oy + a.sin() * len * fade, 1.0, c);
                            }
                        }
                    }
                    "ring" => {
                        let r0 = prim["radius"][0].as_f64().unwrap_or(3.0) as f32;
                        let r1 = prim["radius"][1].as_f64().unwrap_or(20.0) as f32;
                        let w0 = prim["width"][0].as_f64().unwrap_or(3.0) as f32;
                        let w1 = prim["width"][1].as_f64().unwrap_or(1.0) as f32;
                        let rad = r0 + (r1 - r0) * lt;
                        let stroke = (w0 + (w1 - w0) * lt).max(0.8);
                        let steps = (rad * 6.0).ceil() as usize;
                        let c = Rgba { a: (color.a as f32 * (1.0 - lt)).max(12.0) as u8, ..color };
                        for s in 0..steps {
                            let a = std::f32::consts::TAU * s as f32 / steps as f32;
                            disc(&mut canvas, ox + a.cos() * rad, oy + a.sin() * rad, stroke * 0.5, c);
                        }
                    }
                    "sparks" => {
                        let count = prim.get("count").and_then(Value::as_u64).unwrap_or(8) as usize;
                        let angle = prim.get("angle").and_then(Value::as_f64).unwrap_or(0.0) as f32;
                        let spread = prim.get("spread").and_then(Value::as_f64).unwrap_or(360.0) as f32;
                        let speed = prim.get("speed").and_then(Value::as_f64).unwrap_or(50.0) as f32;
                        let gravity = prim.get("gravity").and_then(Value::as_f64).unwrap_or(0.0) as f32;
                        let length = prim.get("length").and_then(Value::as_f64).unwrap_or(3.0) as f32;
                        for _ in 0..count {
                            let a = (angle + (jitter() - 0.5) * spread).to_radians();
                            let v = speed * (0.5 + jitter() * 0.5);
                            let secs = ms / 1000.0;
                            let px = ox + a.cos() * v * secs;
                            let py = oy + a.sin() * v * secs + 0.5 * gravity * secs * secs;
                            let c = Rgba { a: (color.a as f32 * (1.0 - lt)).max(0.0) as u8, ..color };
                            line(&mut canvas, px, py, px - a.cos() * length, py - a.sin() * length, 0.8, c);
                        }
                    }
                    "dust" => {
                        let count = prim.get("count").and_then(Value::as_u64).unwrap_or(8) as usize;
                        let cols: Vec<String> = prim.get("colors").and_then(Value::as_array)
                            .map(|a| a.iter().filter_map(Value::as_str).map(str::to_string).collect())
                            .unwrap_or_default();
                        let spread = prim.get("spread").and_then(Value::as_f64).unwrap_or(24.0) as f32;
                        let rise = prim.get("rise").and_then(Value::as_f64).unwrap_or(10.0) as f32;
                        let drift = prim.get("drift").and_then(Value::as_f64).unwrap_or(6.0) as f32;
                        let rad = prim.get("radius").and_then(|a| a[1].as_f64()).unwrap_or(3.0) as f32;
                        for _ in 0..count {
                            let dx = (jitter() - 0.5) * spread * (0.4 + lt);
                            let dy = -rise * lt * (0.5 + jitter()) + drift * lt * (jitter() - 0.5);
                            let c = if cols.is_empty() { color } else {
                                let idx = (jitter() * cols.len() as f32) as usize % cols.len();
                                palette.get(&cols[idx]).copied().unwrap_or(color)
                            };
                            let c = Rgba { a: (c.a as f32 * (1.0 - lt)).max(0.0) as u8, ..c };
                            disc(&mut canvas, ox + dx, oy + dy, rad * (0.5 + lt * 0.5), c);
                        }
                    }
                    "projectile" => {
                        let radius = prim.get("radius").and_then(Value::as_f64).unwrap_or(4.0) as f32;
                        let trail = prim.get("trail").and_then(Value::as_f64).unwrap_or(14.0) as f32;
                        let cols: Vec<String> = prim.get("colors").and_then(Value::as_array)
                            .map(|a| a.iter().filter_map(Value::as_str).map(str::to_string).collect())
                            .unwrap_or_default();
                        for s in 0..8 {
                            let c = if cols.is_empty() { color } else {
                                palette.get(&cols[s % cols.len()]).copied().unwrap_or(color)
                            };
                            disc(&mut canvas, ox - s as f32 * trail / 8.0, oy,
                                 radius * (1.0 - s as f32 / 9.0), c);
                        }
                    }
                    _ => {}
                }
            }
            frames.push((format!("{id}_{i:02}"), canvas));
        }
        meta_clips.push(serde_json::json!({
            "id": id, "first": first, "count": count,
            "durationMs": duration, "fps": fps, "loop": effect.get("loop").and_then(Value::as_bool).unwrap_or(false)
        }));
    }
    let meta = serde_json::json!({
        "schema": "vqg-forge.fx.v1", "source": "codeart2d.fx.v1",
        "canvas": [w, h], "frames": frames.len(), "clips": meta_clips,
    });
    Ok((frames, w, h, meta))
}

pub fn write_bundle(spec: &Value, dir: &Path, symbol: &str) -> Result<Vec<String>, String> {
    let (frames, w, h, meta) = render(spec)?;
    let canvases: Vec<Canvas> = frames.into_iter().map(|(_, c)| c).collect();
    let sheet = Canvas::sheet(&canvases, w, h, 8);
    fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    let files = [
        ("fx.png", sheet.to_png()),
        ("fx.rgb565", sheet.to_rgb565_bytes()),
        ("fx.rgba", sheet.to_bgra()),
        ("fx.h", sheet.to_c_header(symbol, w, h).into_bytes()),
        ("fx.json", serde_json::to_vec_pretty(&meta).map_err(|e| e.to_string())?),
    ];
    let mut written = Vec::new();
    for (name, bytes) in files {
        let path = dir.join(name);
        fs::write(&path, bytes).map_err(|e| format!("{}: {e}", path.display()))?;
        written.push(path.display().to_string());
    }
    Ok(written)
}
