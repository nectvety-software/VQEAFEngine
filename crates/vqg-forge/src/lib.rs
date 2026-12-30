//! vqg-forge — Rust code-art 2D asset pipeline for QEAF games.
//!
//! Port of the deterministic `codeart2d` core of
//! [agent-sprite-forge](https://github.com/0x0funky/agent-sprite-forge) (MIT,
//! copyright 2026 0x0funky), rewritten in Rust and wired to QEAF's RGB565
//! `qeaf_g_atlas_t` / `qeaf_g_tilemap_t` / `qeaf_g_clip_t` runtime.

pub mod cli;
pub mod color;
pub mod fx;
pub mod map;
pub mod pixelspec;
pub mod raster;
pub mod rig;

pub const VERSION: &str = "0.1.0";
pub const UPSTREAM: &str = "https://github.com/0x0funky/agent-sprite-forge (MIT)";

pub fn validate_file(path: &std::path::Path) -> Result<String, String> {
    let text = std::fs::read_to_string(path).map_err(|e| format!("{}: {e}", path.display()))?;
    let value: serde_json::Value = serde_json::from_str(&text)
        .map_err(|e| format!("{}: {e}", path.display()))?;
    let schema = value.get("schema").and_then(serde_json::Value::as_str).unwrap_or("");
    match schema {
        "codeart2d.pixelspec.v1" => pixelspec::validate(&value)?,
        "codeart2d.rig_anim.v1" => rig::validate(&value)?,
        "codeart2d.layout_spec.v1" => map::validate(&value)?,
        "codeart2d.fx.v1" => fx::validate(&value)?,
        other => return Err(format!("unsupported schema {:?}", other)),
    }
    Ok(format!("valid {schema}"))
}
