//! The QEAPP development signature.
//!
//! This is the same shared-key HMAC profile as the Python SDK: it detects
//! tampering by someone without the key, but it does not authenticate a
//! publisher. Publisher identity is the separate Ed25519 `PUBLISHER.SIG`.

use std::collections::BTreeMap;

use qeaf_sign::{hex_lower, hmac_sha256};

pub const DEV_KEY: &[u8] = b"VQEAF-QEAPP-DEV-KEY-2026";
pub const SIG_HEADER: &[u8] = b"VQEAF-QEAPP-V1\0";

/// HMAC over every entry except `SIGNATURE`, in name order:
/// `name NUL length_LE32 data` for each entry.
pub fn package_signature(entries: &BTreeMap<String, Vec<u8>>) -> String {
    let mut message = Vec::new();
    message.extend_from_slice(SIG_HEADER);
    for (name, data) in entries {
        if name == "SIGNATURE" {
            continue;
        }
        message.extend_from_slice(name.as_bytes());
        message.push(0);
        message.extend_from_slice(&(data.len() as u32).to_le_bytes());
        message.extend_from_slice(data);
    }
    hex_lower(&hmac_sha256(DEV_KEY, &message))
}

/// Constant-time comparison for signature strings.
pub fn signatures_equal(a: &str, b: &str) -> bool {
    let a = a.as_bytes();
    let b = b.as_bytes();
    if a.len() != b.len() {
        return false;
    }
    let mut diff = 0u8;
    for (x, y) in a.iter().zip(b) {
        diff |= x ^ y;
    }
    diff == 0
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn signature_is_order_independent_of_insertion() {
        let mut a = BTreeMap::new();
        a.insert("b".to_string(), b"2".to_vec());
        a.insert("a".to_string(), b"1".to_vec());
        let mut b = BTreeMap::new();
        b.insert("a".to_string(), b"1".to_vec());
        b.insert("b".to_string(), b"2".to_vec());
        assert_eq!(package_signature(&a), package_signature(&b));
    }

    #[test]
    fn signature_excludes_itself() {
        let mut a = BTreeMap::new();
        a.insert("a".to_string(), b"1".to_vec());
        let without = package_signature(&a);
        a.insert("SIGNATURE".to_string(), without.clone().into_bytes());
        assert_eq!(package_signature(&a), without);
    }
}
