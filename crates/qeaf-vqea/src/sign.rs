//! The `.vqea` development signature.

use std::collections::BTreeMap;

use qeaf_sign::{hex_lower, hmac_sha256};

pub const DEV_KEY: &[u8] = b"VQEAF-QEAPP-DEV-KEY-2026";
pub const SIG_HEADER: &[u8] = b"VQEAF-VQEA-V1\0";
pub const MANIFEST_NAME: &str = "manifest.vqea.json";
pub const SIGNATURE_NAME: &str = "SIGNATURE";

/// HMAC over every entry except `SIGNATURE`, in name order:
/// `name NUL length_LE32 data`.
pub fn sign_entries(entries: &BTreeMap<String, Vec<u8>>) -> String {
    let mut message = Vec::new();
    message.extend_from_slice(SIG_HEADER);
    for (name, data) in entries {
        if name == SIGNATURE_NAME {
            continue;
        }
        message.extend_from_slice(name.as_bytes());
        message.push(0);
        message.extend_from_slice(&(data.len() as u32).to_le_bytes());
        message.extend_from_slice(data);
    }
    hex_lower(&hmac_sha256(DEV_KEY, &message))
}
