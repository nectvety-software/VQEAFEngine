//! `codeart2d.layout_spec.v1` deterministic tilemap builder (ported to Rust).
//!
//! Output matches `qeaf_g_tilemap_t`: row-major `u8` tile ids (0 empty,
//! `1..=solid_max` solid), plus a flat RGB565 tileset atlas and C headers.

use serde_json::Value;
use std::collections::BTreeMap;
use std::fs;
use std::path::Path;

use crate::color::{parse_palette, Rgba};
use crate::raster::Canvas;

pub struct MapOutput {
    pub cols: usize,
    pub rows: usize,
    pub tile_size: usize,
    pub tiles: Vec<u8>,
    pub solid_max: u8,
    pub materials: Vec<String>,
    pub atlas: Canvas,
    pub meta: Value,
}

fn rng(seed: u64) -> impl FnMut() -> f32 {
    let mut s = seed | 1;
    move || {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        ((s >> 40) as f32) / ((1u64 << 24) as f32)
    }
}

fn dist_to_segment(px: f32, py: f32, ax: f32, ay: f32, bx: f32, by: f32) -> f32 {
    let (dx, dy) = (bx - ax, by - ay);
    let len2 = dx * dx + dy * dy;
    let t = if len2 <= 1e-6 { 0.0 } else { (((px - ax) * dx + (py - ay) * dy) / len2).clamp(0.0, 1.0) };
    let (cx, cy) = (ax + t * dx, ay + t * dy);
    ((px - cx).powi(2) + (py - cy).powi(2)).sqrt()
}

pub fn load(path: &Path) -> Result<Value, String> {
    let text = fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let v: Value = serde_json::from_str(&text).map_err(|e| format!("{}: {e}", path.display()))?;
    if v.get("schema").and_then(Value::as_str) != Some("codeart2d.layout_spec.v1") {
        return Err("expected schema codeart2d.layout_spec.v1".into());
    }
    Ok(v)
}

pub fn validate(spec: &Value) -> Result<(), String> {
    let size = spec.get("size").and_then(Value::as_array).ok_or("size must be [cols, rows]")?;
    if size.len() != 2 || size[0].as_u64().unwrap_or(0) == 0 || size[1].as_u64().unwrap_or(0) == 0 {
        return Err("size must be positive [cols, rows]".into());
    }
    if spec.get("tile_size").and_then(Value::as_u64).unwrap_or(0) == 0 {
        return Err("tile_size must be positive".into());
    }
    let mats = spec.get("materials").and_then(Value::as_object).ok_or("materials missing")?;
    let mut palette = BTreeMap::new();
    for (name, cfg) in mats {
        let hex = cfg.get("color").and_then(Value::as_str)
            .ok_or_else(|| format!("material {name} needs color"))?;
        palette.insert(name.clone(), hex.to_string());
    }
    parse_palette(&Value::Object(palette.into_iter().map(|(k, v)| (k, Value::String(v))).collect()), None)?;
    let base = spec.get("base").and_then(Value::as_str).ok_or("base material missing")?;
    if !mats.contains_key(base) { return Err(format!("unknown base material {base:?}")); }
    Ok(())
}

/// Build a tile grid and atlas from a layout spec.
pub fn build(spec: &Value) -> Result<MapOutput, String> {
    validate(spec)?;
    let cols = spec["size"][0].as_u64().unwrap() as usize;
    let rows = spec["size"][1].as_u64().unwrap() as usize;
    let ts = spec["tile_size"].as_u64().unwrap() as usize;
    let seed = spec.get("seed").and_then(Value::as_u64).unwrap_or(1);
    let base = spec["base"].as_str().unwrap().to_string();
    let mats = spec["materials"].as_object().unwrap();
    let material_names: Vec<String> = mats.keys().cloned().collect();
    // Solid materials first so `1..=solid_max` matches qeaf_g_tile_solid().
    let solid_names: Vec<String> = material_names.iter()
        .filter(|n| mats[*n].get("walkable").and_then(Value::as_bool) == Some(false))
        .cloned().collect();
    let walkable_names: Vec<String> = material_names.iter()
        .filter(|n| !solid_names.contains(n))
        .cloned().collect();
    let ordered: Vec<String> = solid_names.iter().chain(walkable_names.iter()).cloned().collect();
    let tile_id: BTreeMap<&str, u8> = ordered.iter()
        .enumerate().map(|(i, n)| (n.as_str(), (i + 1) as u8)).collect();
    let solid_max = solid_names.len() as u8;

    let mut grid = vec![tile_id[base.as_str()]; cols * rows];
    let mut jitter = rng(seed);

    if let Some(terrain) = spec.get("terrain").and_then(Value::as_array) {
        for feature in terrain {
            let material = feature.get("material").and_then(Value::as_str)
                .ok_or("terrain feature missing material")?;
            let id = tile_id.get(material)
                .ok_or_else(|| format!("unknown terrain material {material:?}"))?;
            match feature.get("shape").and_then(Value::as_str).unwrap_or("") {
                "ellipse" => {
                    let center = feature["center"].as_array().ok_or("ellipse needs center")?;
                    let radius = feature["radius"].as_array().ok_or("ellipse needs radius")?;
                    let (cx, cy) = (center[0].as_f64().unwrap_or(0.0) as f32,
                                    center[1].as_f64().unwrap_or(0.0) as f32);
                    let (rx, ry) = (radius[0].as_f64().unwrap_or(1.0) as f32,
                                    radius[1].as_f64().unwrap_or(1.0) as f32);
                    let wobble = feature.get("wobble").and_then(Value::as_f64).unwrap_or(0.0) as f32;
                    for r in 0..rows {
                        for c in 0..cols {
                            let (x, y) = (c as f32 + 0.5, r as f32 + 0.5);
                            let angle = (y - cy).atan2(x - cx);
                            let w = 1.0 + wobble * (angle * 3.0 + seed as f32).sin() * 0.25;
                            let v = ((x - cx) / (rx * w)).powi(2) + ((y - cy) / (ry * w)).powi(2);
                            if v <= 1.0 { grid[r * cols + c] = *id; }
                        }
                    }
                }
                "road" => {
                    let width = feature.get("width").and_then(Value::as_f64).unwrap_or(1.5) as f32;
                    let points = feature["points"].as_array().ok_or("road needs points")?;
                    let pts: Vec<(f32, f32)> = points.iter().filter_map(|p| {
                        let a = p.as_array()?;
                        Some((a[0].as_f64()? as f32, a[1].as_f64()? as f32))
                    }).collect();
                    for r in 0..rows {
                        for c in 0..cols {
                            let (x, y) = (c as f32 + 0.5, r as f32 + 0.5);
                            let d = pts.windows(2).map(|w| dist_to_segment(x, y, w[0].0, w[0].1, w[1].0, w[1].1))
                                .fold(f32::MAX, f32::min);
                            if d <= width * 0.5 { grid[r * cols + c] = *id; }
                        }
                    }
                }
                "rect" => {
                    let (x, y, w, h) = (
                        feature.get("x").and_then(Value::as_f64).unwrap_or(0.0) as f32,
                        feature.get("y").and_then(Value::as_f64).unwrap_or(0.0) as f32,
                        feature.get("w").and_then(Value::as_f64).unwrap_or(1.0) as f32,
                        feature.get("h").and_then(Value::as_f64).unwrap_or(1.0) as f32,
                    );
                    for r in 0..rows {
                        for c in 0..cols {
                            if (c as f32) >= x && (c as f32) < x + w && (r as f32) >= y && (r as f32) < y + h {
                                grid[r * cols + c] = *id;
                            }
                        }
                    }
                }
                other => return Err(format!("unsupported terrain shape {other:?}")),
            }
        }
    }

    // Deterministic scatter (decoration variation) when requested.
    if let Some(scatter) = spec.get("scatter").and_then(Value::as_array) {
        for item in scatter {
            let material = item.get("material").and_then(Value::as_str).unwrap_or("");
            let id = match tile_id.get(material) { Some(v) => *v, None => continue };
            let density = item.get("density").and_then(Value::as_f64).unwrap_or(0.0);
            for cell in &mut grid {
                if jitter() < density as f32 { *cell = id; }
            }
        }
    }

    // Build a compact tileset atlas: one base tile per material + 4-neighbour
    // autotile variants of the base material (corner shading).
    let mut palette: BTreeMap<String, Rgba> = BTreeMap::new();
    for (name, cfg) in mats {
        palette.insert(name.clone(), Rgba::parse_hex(cfg["color"].as_str().unwrap())?);
    }
    let mut atlas_tiles: Vec<Canvas> = Vec::new();
    for name in &ordered {
        let mut tile = Canvas::new(ts, ts);
        let base_color = palette[name];
        for y in 0..ts {
            for x in 0..ts {
                let speckle = (x * 7 + y * 13 + name.len()) % 5 == 0;
                let c = if speckle {
                    Rgba { r: base_color.r.saturating_sub(10), g: base_color.g.saturating_sub(10),
                           b: base_color.b.saturating_sub(10), a: 255 }
                } else { base_color };
                tile.set(x as i32, y as i32, c);
            }
        }
        atlas_tiles.push(tile);
    }
    // Autotile variants for base material: bitmask of same-material neighbours
    // darkens edges where terrain ends (bits N,E,S,W).
    let base_id = tile_id[base.as_str()];
    let base_color = palette[&base];
    let base_index = ordered.iter().position(|n| n == &base).unwrap_or(0);
    for mask in 0u8..16 {
        let mut tile = Canvas::new(ts, ts);
        for y in 0..ts {
            for x in 0..ts {
                let edge = if mask & 1 != 0 && y < 2 { 0.78 }
                    else if mask & 2 != 0 && x + 2 >= ts { 0.78 }
                    else if mask & 4 != 0 && y + 2 >= ts { 0.78 }
                    else if mask & 8 != 0 && x < 2 { 0.78 }
                    else { 1.0 };
                let c = Rgba {
                    r: (base_color.r as f32 * edge) as u8,
                    g: (base_color.g as f32 * edge) as u8,
                    b: (base_color.b as f32 * edge) as u8,
                    a: 255,
                };
                tile.set(x as i32, y as i32, c);
            }
        }
        atlas_tiles.push(tile);
    }
    let atlas = Canvas::sheet(&atlas_tiles, ts, ts, 8);

    let mut preview = Canvas::new(cols * ts, rows * ts);
    for (i, &id) in grid.iter().enumerate() {
        let index = (id as usize - 1).min(ordered.len() - 1) + (if id == base_id { ordered.len() } else { 0 });
        let tile = &atlas_tiles[index.min(atlas_tiles.len() - 1)];
        preview.composite(tile, ((i % cols) * ts) as i32, ((i / cols) * ts) as i32);
    }

    let meta = serde_json::json!({
        "schema": "vqg-forge.map.v1",
        "source": "codeart2d.layout_spec.v1",
        "map_id": spec.get("map_id").and_then(Value::as_str).unwrap_or("map"),
        "size": [cols, rows],
        "tile_size": ts,
        "solid_max": solid_max,
        "materials": ordered,
        "tiles_bytes": grid.len(),
        "atlas": [atlas.w, atlas.h],
        "atlas_cols": 8,
        "spawns": spec.get("spawns").cloned().unwrap_or(Value::Null),
        "exits": spec.get("exits").cloned().unwrap_or(Value::Null),
        "actor": spec.get("actor").cloned().unwrap_or(Value::Null),
        "preview": "map.png",
        "tiles": "map.tiles",
        "tileset": ["tiles.rgb565", "tiles.h"],
    });
    let _ = base_index;
    Ok(MapOutput { cols, rows, tile_size: ts, tiles: grid, solid_max, materials: ordered, atlas, meta })
}

pub fn write_bundle(out: &MapOutput, dir: &Path, symbol: &str) -> Result<Vec<String>, String> {
    fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    let mut preview = Canvas::new(out.cols * out.tile_size, out.rows * out.tile_size);
    let ts = out.tile_size;
    let atlas_cols = 8usize;
    for (i, &id) in out.tiles.iter().enumerate() {
        let idx = (id as usize - 1).min(out.materials.len() - 1);
        let col = idx % atlas_cols;
        let row = idx / atlas_cols;
        let ox = col * ts;
        let oy = row * ts;
        for y in 0..ts {
            for x in 0..ts {
                let c = out.atlas.get((ox + x) as i32, (oy + y) as i32);
                preview.blend((i % out.cols) as i32 * ts as i32 + x as i32,
                              (i / out.cols) as i32 * ts as i32 + y as i32, c);
            }
        }
    }
    let header = format!(
        "/* Generated by vqg-forge — qeaf_g_tilemap_t data. */\n#pragma once\n\
         #define {symbol}_COLS {}\n#define {symbol}_ROWS {}\n\
         #define {symbol}_TILE_W {}\n#define {symbol}_TILE_H {}\n\
         #define {symbol}_SOLID_MAX {}\n\
         static const uint8_t {symbol}_tiles[] = {{\n{}\n}};\n",
        out.cols, out.rows, ts, ts, out.solid_max,
        out.tiles.iter().map(|v| v.to_string()).collect::<Vec<_>>().join(","));
    let files = [
        ("map.png", preview.to_png()),
        ("tiles.png", out.atlas.to_png()),
        ("tiles.rgb565", out.atlas.to_rgb565_bytes()),
        ("tiles.h", out.atlas.to_c_header(&format!("{symbol}_tileset"), ts, ts).into_bytes()),
        ("map.tiles", out.tiles.clone()),
        ("map.h", header.into_bytes()),
        ("map.json", serde_json::to_vec_pretty(&out.meta).map_err(|e| e.to_string())?),
    ];
    let mut written = Vec::new();
    for (name, bytes) in files {
        let path = dir.join(name);
        fs::write(&path, bytes).map_err(|e| format!("{}: {e}", path.display()))?;
        written.push(path.display().to_string());
    }
    Ok(written)
}
