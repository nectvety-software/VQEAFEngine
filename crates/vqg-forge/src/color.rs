//! Color helpers: hex palettes, RGBA8 and QEAF RGB565 (0 = transparent key).

use std::collections::BTreeMap;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Rgba {
    pub r: u8,
    pub g: u8,
    pub b: u8,
    pub a: u8,
}

impl Rgba {
    pub const TRANSPARENT: Rgba = Rgba { r: 0, g: 0, b: 0, a: 0 };

    pub fn parse_hex(text: &str) -> Result<Rgba, String> {
        let s = text.trim().trim_start_matches('#');
        let (r, g, b, a) = match s.len() {
            6 => (
                u8::from_str_radix(&s[0..2], 16).map_err(|e| e.to_string())?,
                u8::from_str_radix(&s[2..4], 16).map_err(|e| e.to_string())?,
                u8::from_str_radix(&s[4..6], 16).map_err(|e| e.to_string())?,
                255,
            ),
            8 => (
                u8::from_str_radix(&s[0..2], 16).map_err(|e| e.to_string())?,
                u8::from_str_radix(&s[2..4], 16).map_err(|e| e.to_string())?,
                u8::from_str_radix(&s[4..6], 16).map_err(|e| e.to_string())?,
                u8::from_str_radix(&s[6..8], 16).map_err(|e| e.to_string())?,
            ),
            3 => (
                u8::from_str_radix(&s[0..1], 16).map_err(|e| e.to_string())? * 17,
                u8::from_str_radix(&s[1..2], 16).map_err(|e| e.to_string())? * 17,
                u8::from_str_radix(&s[2..3], 16).map_err(|e| e.to_string())? * 17,
                255,
            ),
            _ => return Err(format!("invalid hex color {:?}", text)),
        };
        Ok(Rgba { r, g, b, a })
    }

    /// QEAF `blit_pixels` takes flat RGB565 with colour `0x0000` as the
    /// transparent key, so opaque pure black is nudged to `0x0001`.
    pub fn rgb565(self) -> u16 {
        if self.a == 0 {
            return 0;
        }
        let r = (self.r as u16 >> 3) & 0x1f;
        let g = (self.g as u16 >> 2) & 0x3f;
        let b = (self.b as u16 >> 3) & 0x1f;
        let value = (r << 11) | (g << 5) | b;
        if value == 0 { 1 } else { value }
    }

    pub fn to_bgra(self) -> [u8; 4] {
        [self.b, self.g, self.r, self.a]
    }
}

/// Parse a palette map (`{"k": "#1a1c2c", ...}`) with optional variant overrides.
pub fn parse_palette(
    base: &serde_json::Value,
    variant: Option<&serde_json::Value>,
) -> Result<BTreeMap<String, Rgba>, String> {
    let mut out = BTreeMap::new();
    for (key, value) in base.as_object().ok_or("palette must be an object")? {
        let hex = value.as_str().ok_or_else(|| format!("palette {key} must be hex"))?;
        out.insert(key.clone(), Rgba::parse_hex(hex)?);
    }
    if let Some(v) = variant {
        for (key, value) in v.as_object().ok_or("variant must be an object")? {
            let hex = value.as_str().ok_or_else(|| format!("variant {key} must be hex"))?;
            out.insert(key.clone(), Rgba::parse_hex(hex)?);
        }
    }
    Ok(out)
}
