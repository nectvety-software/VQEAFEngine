//! `codeart2d.rig_anim.v1` evaluator + lightweight SVG rig rasterizer.
//!
//! Converts keyframe tracks (translate/rotate, linear/sine easing) into sampled
//! frame poses, `qeaf_g_clip_t` tables for QEAF's 2D runtime, and RGB565 atlases
//! from simple SVG rigs (`<g data-pivot>`, `<rect>`, `<circle>`).

use serde_json::Value;
use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

use crate::color::Rgba;
use crate::raster::Canvas;

#[derive(Clone, Copy, Debug, Default)]
pub struct Transform {
    pub dx: f32,
    pub dy: f32,
    pub rotate: f32,
}

fn ease(kind: &str, t: f32) -> f32 {
    match kind {
        "sine" => (1.0 - (t * std::f32::consts::PI).cos()) * 0.5,
        "in" => t * t,
        "out" => 1.0 - (1.0 - t) * (1.0 - t),
        _ => t,
    }
}

fn lerp(a: f32, b: f32, t: f32) -> f32 {
    a + (b - a) * t
}

fn sample_scalar(keys: &[Value], t: f32, easing: &str) -> f32 {
    if keys.is_empty() { return 0.0; }
    let mut prev = (0.0f32, keys[0].as_f64().unwrap_or(0.0) as f32);
    for key in keys.iter().skip(1) {
        let arr = match key.as_array() { Some(a) if a.len() >= 2 => a, _ => continue };
        let kt = arr[0].as_f64().unwrap_or(1.0) as f32;
        let kv = arr[1].as_f64().unwrap_or(0.0) as f32;
        if t <= kt {
            let span = (kt - prev.0).max(1e-6);
            let u = ease(easing, ((t - prev.0) / span).clamp(0.0, 1.0));
            return lerp(prev.1, kv, u);
        }
        prev = (kt, kv);
    }
    prev.1
}

fn sample_vec(keys: &[Value], t: f32, easing: &str) -> (f32, f32) {
    if keys.is_empty() { return (0.0, 0.0); }
    let pair = |v: &Value| -> (f32, f32) {
        let a = v.as_array();
        (a.and_then(|x| x[0].as_f64()).unwrap_or(0.0) as f32,
         a.and_then(|x| x[1].as_f64()).unwrap_or(0.0) as f32)
    };
    let mut prev = (0.0f32, pair(&keys[0]));
    for key in keys.iter().skip(1) {
        let arr = match key.as_array() { Some(a) if a.len() >= 2 => a, _ => continue };
        let kt = arr[0].as_f64().unwrap_or(1.0) as f32;
        let kv = pair(&arr[1]);
        if t <= kt {
            let span = (kt - prev.0).max(1e-6);
            let u = ease(easing, ((t - prev.0) / span).clamp(0.0, 1.0));
            return (lerp(prev.1.0, kv.0, u), lerp(prev.1.1, kv.1, u));
        }
        prev = (kt, kv);
    }
    prev.1
}

pub fn load(path: &Path) -> Result<Value, String> {
    let text = fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let v: Value = serde_json::from_str(&text).map_err(|e| format!("{}: {e}", path.display()))?;
    if v.get("schema").and_then(Value::as_str) != Some("codeart2d.rig_anim.v1") {
        return Err("expected schema codeart2d.rig_anim.v1".into());
    }
    Ok(v)
}

pub fn validate(anim: &Value) -> Result<(), String> {
    let clips = anim.get("clips").and_then(Value::as_object)
        .ok_or("clips must be an object")?;
    if clips.is_empty() { return Err("clips must not be empty".into()); }
    for (name, clip) in clips {
        let frames = clip.get("frames").and_then(Value::as_u64).unwrap_or(0);
        if frames == 0 { return Err(format!("clip {name}: frames must be positive")); }
        if let Some(d) = clip.get("duration_ms") {
            match d {
                Value::Number(_) => {}
                Value::Array(a) if !a.is_empty() => {}
                _ => return Err(format!("clip {name}: duration_ms must be number or array")),
            }
        }
    }
    Ok(())
}

pub fn clip_names(anim: &Value) -> Vec<String> {
    anim.get("clips").and_then(Value::as_object)
        .map(|m| m.keys().cloned().collect())
        .unwrap_or_default()
}

pub fn fps_of(clip: &Value) -> i32 {
    let frames = clip.get("frames").and_then(Value::as_u64).unwrap_or(1).max(1) as f32;
    let dur = match clip.get("duration_ms") {
        Some(Value::Number(n)) => n.as_f64().unwrap_or(100.0),
        Some(Value::Array(a)) if !a.is_empty() => {
            a.iter().filter_map(Value::as_f64).sum::<f64>() / a.len() as f64
        }
        _ => 100.0,
    };
    let fps = (frames / ((dur as f32) / 1000.0).max(0.001)).round() as i32;
    fps.clamp(1, 60)
}

/// Evaluate all bone transforms at normalized time `t` in [0, 1].
pub fn sample(anim: &Value, clip_name: &str, t: f32) -> Result<BTreeMap<String, Transform>, String> {
    let clip = anim.get("clips").and_then(|c| c.get(clip_name))
        .ok_or_else(|| format!("unknown clip {:?}", clip_name))?;
    let mut out = BTreeMap::new();
    if let Some(tracks) = clip.get("tracks").and_then(Value::as_object) {
        for (bone, track) in tracks {
            let easing = track.get("ease").and_then(Value::as_str).unwrap_or("linear");
            let mut tf: Transform = out.remove(bone).unwrap_or_default();
            if let Some(keys) = track.get("translate").and_then(Value::as_array) {
                let (dx, dy) = sample_vec(keys, t, easing);
                tf.dx += dx;
                tf.dy += dy;
            }
            if let Some(keys) = track.get("rotate").and_then(Value::as_array) {
                tf.rotate += sample_scalar(keys, t, easing);
            }
            out.insert(bone.clone(), tf);
        }
    }
    Ok(out)
}

#[derive(Clone, Debug)]
struct Shape {
    kind: String,
    x: f32, y: f32, w: f32, h: f32, r: f32,
    fill: Rgba,
    z: i32,
    bone: String,
    pivot: (f32, f32),
}

fn css_colors(svg: &str) -> BTreeMap<String, Rgba> {
    let mut colors = BTreeMap::new();
    let mut rest = svg;
    while let Some(pos) = rest.find('.') {
        let tail = &rest[pos + 1..];
        let end = tail.find(|c: char| c == '{' || c == ',' || c == ':').unwrap_or(0);
        let name = tail[..end].trim().trim_start_matches("c-");
        if let Some(brace) = tail.find('{') {
            if let Some(close) = tail[brace..].find('}') {
                let body = &tail[brace + 1..brace + close];
                if let Some(hex) = body.split(';').find_map(|decl| {
                    let (k, v) = decl.split_once(':')?;
                    if k.trim() == "fill" { Some(v.trim()) } else { None }
                }) {
                    if let Ok(c) = Rgba::parse_hex(hex) {
                        colors.insert(name.to_string(), c);
                    }
                }
            }
        }
        rest = tail;
    }
    colors
}

fn attr(tag: &str, key: &str) -> Option<String> {
    let key = format!("{key}=");
    let pos = tag.find(&key)?;
    let rest = &tag[pos + key.len()..];
    let quote = rest.chars().next()?;
    if quote != '"' && quote != '\'' { return None; }
    let end = rest[1..].find(quote)?;
    Some(rest[1..1 + end].to_string())
}

fn parse_rig(svg: &str) -> (usize, usize, Vec<Shape>) {
    let mut w = 64usize;
    let mut h = 64usize;
    if let Some(pos) = svg.find("<svg") {
        let head = &svg[pos..svg.find('>').map(|e| e + 1).unwrap_or(svg.len())];
        w = attr(head, "width").and_then(|v| v.parse().ok()).unwrap_or(64);
        h = attr(head, "height").and_then(|v| v.parse().ok()).unwrap_or(64);
    }
    let colors = css_colors(svg);
    let mut shapes = Vec::new();
    let mut bone_stack: Vec<(String, (f32, f32), i32)> = vec![("root".into(), (0.0, 0.0), 0)];
    let mut tag_start = 0;
    while let Some(open) = svg[tag_start..].find('<') {
        let start = tag_start + open;
        let end = match svg[start..].find('>') {
            Some(e) => start + e,
            None => break,
        };
        let tag = &svg[start..end + 1];
        tag_start = end + 1;
        if tag.starts_with("<!--") { continue; }
        let is_close = tag.starts_with("</");
        let name = tag.trim_start_matches("</").trim_start_matches('<')
            .split(|c: char| c.is_whitespace() || c == '>').next().unwrap_or("");
        if is_close {
            if name == "g" && bone_stack.len() > 1 { bone_stack.pop(); }
            continue;
        }
        if name == "g" {
            let id = attr(tag, "id").unwrap_or_else(|| format!("g{}", shapes.len()));
            let pivot = attr(tag, "data-pivot")
                .and_then(|p| {
                    let mut it = p.split_whitespace();
                    Some((it.next()?.parse().ok()?, it.next()?.parse().ok()?))
                }).unwrap_or((0.0, 0.0));
            let z = attr(tag, "data-z").and_then(|v| v.parse().ok()).unwrap_or(0);
            let (parent, _, pz) = bone_stack.last().cloned().unwrap_or(("root".into(), (0.0, 0.0), 0));
            bone_stack.push((id, pivot, pz.max(z)));
            let _ = parent;
        } else if name == "rect" || name == "circle" {
            let class = attr(tag, "class").unwrap_or_default();
            let fill_class = class.split_whitespace()
                .find_map(|c| colors.get(c.trim_start_matches("c-")).copied())
                .unwrap_or(Rgba { r: 220, g: 60, b: 120, a: 255 });
            let (bone, pivot, z) = bone_stack.last().cloned().unwrap_or(("root".into(), (0.0, 0.0), 0));
            let (x, y, w_s, h_s, r) = if name == "rect" {
                (attr(tag, "x").and_then(|v| v.parse().ok()).unwrap_or(0.0),
                 attr(tag, "y").and_then(|v| v.parse().ok()).unwrap_or(0.0),
                 attr(tag, "width").and_then(|v| v.parse().ok()).unwrap_or(0.0),
                 attr(tag, "height").and_then(|v| v.parse().ok()).unwrap_or(0.0),
                 0.0)
            } else {
                let cx = attr(tag, "cx").and_then(|v| v.parse().ok()).unwrap_or(0.0);
                let cy = attr(tag, "cy").and_then(|v| v.parse().ok()).unwrap_or(0.0);
                let r = attr(tag, "r").and_then(|v| v.parse().ok()).unwrap_or(0.0);
                (cx - r, cy - r, r * 2.0, r * 2.0, r)
            };
            shapes.push(Shape {
                kind: name.to_string(), x, y, w: w_s, h: h_s, r,
                fill: fill_class, z, bone, pivot,
            });
        }
        if tag.starts_with("<g") && tag.ends_with("/>") && bone_stack.len() > 1 {
            bone_stack.pop();
        }
    }
    shapes.sort_by_key(|s| s.z);
    (w, h, shapes)
}

fn rotate_point(x: f32, y: f32, px: f32, py: f32, deg: f32) -> (f32, f32) {
    let rad = deg.to_radians();
    let (s, c) = rad.sin_cos();
    let (dx, dy) = (x - px, y - py);
    (px + dx * c - dy * s, py + dx * s + dy * c)
}

fn draw_shape(canvas: &mut Canvas, s: &Shape, tf: Option<&Transform>) {
    let (dx, dy, rot) = tf.map(|t| (t.dx, t.dy, t.rotate)).unwrap_or((0.0, 0.0, 0.0));
    let (px, py) = (s.pivot.0 + dx, s.pivot.1 + dy);
    let x0 = s.x.floor() as i32;
    let x1 = (s.x + s.w).ceil() as i32;
    let y0 = s.y.floor() as i32;
    let y1 = (s.y + s.h).ceil() as i32;
    for y in y0..y1 {
        for x in x0..x1 {
            let (cx, cy) = (x as f32 + 0.5, y as f32 + 0.5);
            let (rx, ry) = rotate_point(cx, cy, px, py, -rot);
            let inside = if s.kind == "circle" {
                let ccx = px + (s.x + s.r - s.pivot.0);
                let ccy = py + (s.y + s.r - s.pivot.1);
                let (dx_c, dy_c) = (rx - ccx, ry - ccy);
                dx_c * dx_c + dy_c * dy_c <= s.r * s.r
            } else {
                rx >= px + (s.x - s.pivot.0)
                    && rx <= px + (s.x + s.w - s.pivot.0)
                    && ry >= py + (s.y - s.pivot.1)
                    && ry <= py + (s.y + s.h - s.pivot.1)
            };
            if inside { canvas.blend(x, y, s.fill); }
        }
    }
}

pub fn render_rig_svg(svg_path: &Path, anim: &Value, clip_name: &str) -> Result<Vec<Canvas>, String> {
    validate(anim)?;
    let svg = fs::read_to_string(svg_path).map_err(|e| format!("{}: {e}", svg_path.display()))?;
    let (w, h, shapes) = parse_rig(&svg);
    let clip = anim.get("clips").and_then(|c| c.get(clip_name))
        .ok_or_else(|| format!("unknown clip {:?}", clip_name))?;
    let frames = clip.get("frames").and_then(Value::as_u64).unwrap_or(1) as usize;
    let mut out = Vec::with_capacity(frames);
    for i in 0..frames {
        let t = if frames > 1 { i as f32 / frames as f32 } else { 0.0 };
        let transforms = sample(anim, clip_name, t)?;
        let mut canvas = Canvas::new(w, h);
        for shape in &shapes {
            draw_shape(&mut canvas, shape, transforms.get(&shape.bone));
        }
        out.push(canvas);
    }
    Ok(out)
}

/// Emit normalized clip metadata and a `qeaf_g_clip_t` C table.
pub fn write_bundle(anim: &Value, dir: &Path, symbol: &str, first_frame: usize) -> Result<Vec<String>, String> {
    validate(anim)?;
    fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    let mut clips = Vec::new();
    let mut c_table = String::new();
    c_table.push_str("/* Generated by vqg-forge — qeaf_g_clip_t table (include qeaf_game.h). */\n");
    c_table.push_str("#pragma once\n\n");
    c_table.push_str(&format!("static const qeaf_g_clip_t {symbol}_clips[] = {{\n", ));
    let mut offset = first_frame;
    for name in clip_names(anim) {
        let clip = &anim["clips"][&name];
        let count = clip.get("frames").and_then(Value::as_u64).unwrap_or(1) as usize;
        let fps = fps_of(clip);
        let loop_flag = clip.get("loop").and_then(Value::as_bool).unwrap_or(true) as i32;
        let samples: Vec<Value> = (0..count).map(|i| {
            let t = if count > 1 { i as f32 / count as f32 } else { 0.0 };
            let poses = sample(anim, &name, t).unwrap_or_default();
            let obj: serde_json::Map<String, Value> = poses.into_iter().map(|(bone, tf)| {
                (bone, serde_json::json!({"dx": tf.dx, "dy": tf.dy, "rotate": tf.rotate}))
            }).collect();
            serde_json::Value::Object(obj)
        }).collect();
        clips.push(serde_json::json!({
            "name": name, "first": offset, "count": count,
            "fps": fps, "loop": loop_flag == 1, "frames": samples
        }));
        c_table.push_str(&format!("    {{ {offset}, {count}, {fps}, {loop_flag} }}, /* {name} */\n"));
        offset += count;
    }
    c_table.push_str("};\n");
    c_table.push_str(&format!("#define {symbol}_CLIP_COUNT {}\n", clips.len()));
    let meta = serde_json::json!({
        "schema": "vqg-forge.rig_anim.v1",
        "source": "codeart2d.rig_anim.v1",
        "states": anim.get("states").cloned().unwrap_or(Value::Null),
        "clips": clips,
    });
    let files = [
        ("rig_anim.json", serde_json::to_vec_pretty(&meta).map_err(|e| e.to_string())?),
        ("anim.h", c_table.into_bytes()),
    ];
    let mut written = Vec::new();
    for (fname, bytes) in files {
        let path = dir.join(fname);
        fs::write(&path, bytes).map_err(|e| format!("{}: {e}", path.display()))?;
        written.push(path.display().to_string());
    }
    Ok(written)
}
