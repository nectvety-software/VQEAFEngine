//! Minimal CBOR decoder for VQEAF manifests.
//!
//! The spec allows the manifest to be CBOR instead of JSON so a package can
//! stay small on memory-constrained targets. A manifest is a text-keyed map of
//! scalars, arrays and nested maps, so the decoder produces the same
//! [`serde_json::Value`] the JSON path produces and every reader downstream is
//! encoding-agnostic.
//!
//! Deliberately strict:
//! - definite lengths only (an indefinite-length item has no size to verify),
//! - text keys only (JSON objects cannot address non-string keys),
//! - no byte strings (a manifest is textual data; binary belongs in payload
//!   entries), no undefined, no reserved simple values,
//! - duplicate map keys are an error rather than a silent overwrite.
use serde_json::{Map, Number, Value};

pub const MAX_DEPTH: usize = 32;

pub(crate) fn decode(data: &[u8]) -> Result<Value, String> {
    let mut reader = Reader { data, pos: 0 };
    let value = reader.value(MAX_DEPTH)?;
    if reader.pos != data.len() {
        return Err(format!(
            "trailing bytes after CBOR manifest ({} of {})",
            reader.pos,
            data.len()
        ));
    }
    Ok(value)
}

struct Reader<'a> {
    data: &'a [u8],
    pos: usize,
}

impl<'a> Reader<'a> {
    fn byte(&mut self) -> Result<u8, String> {
        let byte = *self
            .data
            .get(self.pos)
            .ok_or_else(|| "truncated CBOR manifest".to_string())?;
        self.pos += 1;
        Ok(byte)
    }

    fn take(&mut self, len: usize) -> Result<&'a [u8], String> {
        let end = self
            .pos
            .checked_add(len)
            .ok_or_else(|| "CBOR length overflow".to_string())?;
        let slice = self
            .data
            .get(self.pos..end)
            .ok_or_else(|| "truncated CBOR manifest".to_string())?;
        self.pos = end;
        Ok(slice)
    }

    fn argument(&mut self, info: u8) -> Result<u64, String> {
        let value = match info {
            0..=23 => u64::from(info),
            24 => u64::from(self.byte()?),
            25 => u64::from(u16::from_be_bytes(self.take(2)?.try_into().unwrap())),
            26 => u64::from(u32::from_be_bytes(self.take(4)?.try_into().unwrap())),
            27 => u64::from_be_bytes(self.take(8)?.try_into().unwrap()),
            28..=30 => return Err("reserved CBOR additional information".to_string()),
            _ => return Err("indefinite-length CBOR items are not supported".to_string()),
        };
        Ok(value)
    }

    fn value(&mut self, depth: usize) -> Result<Value, String> {
        if depth == 0 {
            return Err(format!("CBOR manifest nests deeper than {MAX_DEPTH}"));
        }
        let initial = self.byte()?;
        let major = initial >> 5;
        let info = initial & 0x1f;
        match major {
            0 => Ok(Value::Number(Number::from(self.argument(info)?))),
            1 => {
                let raw = self.argument(info)?;
                let negative = i64::try_from(raw)
                    .ok()
                    .and_then(|v| v.checked_add(1))
                    .and_then(i64::checked_neg)
                    .ok_or_else(|| "CBOR negative integer out of range".to_string())?;
                Ok(Value::Number(Number::from(negative)))
            }
            2 => Err("byte strings are not allowed in a manifest".to_string()),
            3 => {
                let len = self.argument(info)? as usize;
                let raw = self.take(len)?;
                let text = std::str::from_utf8(raw)
                    .map_err(|_| "CBOR text string is not UTF-8".to_string())?;
                Ok(Value::String(text.to_string()))
            }
            4 => {
                let len = self.argument(info)? as usize;
                if len > self.data.len() - self.pos {
                    return Err("CBOR array length exceeds the manifest".to_string());
                }
                let mut items = Vec::with_capacity(len);
                for _ in 0..len {
                    items.push(self.value(depth - 1)?);
                }
                Ok(Value::Array(items))
            }
            5 => {
                let len = self.argument(info)? as usize;
                if len > self.data.len() - self.pos {
                    return Err("CBOR map length exceeds the manifest".to_string());
                }
                let mut map = Map::new();
                for _ in 0..len {
                    let key = match self.value(depth - 1)? {
                        Value::String(text) => text,
                        _ => return Err("CBOR map keys must be text".to_string()),
                    };
                    let value = self.value(depth - 1)?;
                    if map.insert(key.clone(), value).is_some() {
                        return Err(format!("duplicate CBOR map key {key:?}"));
                    }
                }
                Ok(Value::Object(map))
            }
            // Tags carry semantic hints (dates, URIs); the manifest reads the
            // underlying value, so a tag is unwrapped like the JSON path.
            6 => {
                self.argument(info)?;
                self.value(depth - 1)
            }
            _ => {
                let value = match info {
                    20 => Value::Bool(false),
                    21 => Value::Bool(true),
                    22 => Value::Null,
                    25 => {
                        let half = u16::from_be_bytes(self.take(2)?.try_into().unwrap());
                        number_from_f64(f64::from(half_to_f32(half)))?
                    }
                    26 => {
                        let single = f32::from_be_bytes(self.take(4)?.try_into().unwrap());
                        number_from_f64(f64::from(single))?
                    }
                    27 => {
                        let double = f64::from_be_bytes(self.take(8)?.try_into().unwrap());
                        number_from_f64(double)?
                    }
                    _ => return Err(format!("unsupported CBOR simple value {info}")),
                };
                Ok(value)
            }
        }
    }
}

fn number_from_f64(value: f64) -> Result<Value, String> {
    Number::from_f64(value)
        .map(Value::Number)
        .ok_or_else(|| "CBOR floating point is not finite".to_string())
}

fn half_to_f32(bits: u16) -> f32 {
    let sign = u32::from(bits >> 15) & 1;
    let exponent = u32::from((bits >> 10) & 0x1f);
    let fraction = u32::from(bits & 0x3ff);
    let magnitude = match exponent {
        0 => f64::from(fraction) * 2f64.powi(-24),
        31 => {
            if fraction == 0 {
                f64::INFINITY
            } else {
                f64::NAN
            }
        }
        _ => f64::from(fraction + 0x400) * 2f64.powi(exponent as i32 - 25),
    };
    let signed = if sign == 1 { -magnitude } else { magnitude };
    signed as f32
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn decodes_scalars_arrays_and_maps() {
        // {"a":1,"b":[-1,true,null],"c":"x","d":{"e":2.5}}
        let mut data = vec![0xa4];
        data.extend(b"\x61a\x01");
        data.extend(b"\x61b\x83\x20\xf5\xf6");
        data.extend(b"\x61c\x61x");
        data.extend(b"\x61d\xa1\x61e\xfb\x40\x04\x00\x00\x00\x00\x00\x00");
        let value = decode(&data).unwrap();
        assert_eq!(value["a"], Value::from(1));
        assert_eq!(value["b"], serde_json::json!([-1, true, null]));
        assert_eq!(value["c"], Value::from("x"));
        assert_eq!(value["d"]["e"], Value::from(2.5));
    }

    #[test]
    fn rejects_duplicate_keys() {
        // {"a":0,"a":1}
        let data = [0xa2, 0x61, b'a', 0x00, 0x61, b'a', 0x01];
        assert!(decode(&data).unwrap_err().contains("duplicate"));
    }

    #[test]
    fn rejects_indefinite_and_byte_strings() {
        // {"a": (_ b"x")}
        assert!(decode(&[0xa1, 0x61, b'a', 0x5f, 0x41, b'x', 0xff]).is_err());
        assert!(decode(&[0x41, b'x']).unwrap_err().contains("byte string"));
    }

    #[test]
    fn rejects_truncated_and_trailing() {
        assert!(decode(&[0x82, 0x01]).is_err());
        assert!(decode(&[0x01, 0x02]).unwrap_err().contains("trailing"));
    }

    #[test]
    fn rejects_excessive_nesting() {
        let data = vec![0x81; MAX_DEPTH + 1];
        assert!(decode(&data).unwrap_err().contains("nest"));
    }
}
