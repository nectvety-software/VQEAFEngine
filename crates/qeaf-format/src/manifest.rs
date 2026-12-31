//! QEAPP manifest parsing and validation.
//!
//! Mirrors `validate_manifest` in `sdk/cli/qeaf.py`. The manifest is JSON, so
//! this crate keeps the raw [`serde_json::Value`] and offers typed accessors
//! instead of locking the format into a struct that rejects unknown fields:
//! forward-compatible manifests must still be inspectable.

use std::fmt;

use serde_json::{Map, Value};

pub const KNOWN_FONTS: &[&str] = &[
    "roboto",
    "google-sans-flex",
    "ubuntu",
    "kanit",
    "prompt",
    "bitcount-single",
];

pub const REQUIRED: &[&str] = &[
    "format",
    "format_version",
    "id",
    "name",
    "version",
    "min_os",
    "entry",
    "architecture",
    "permissions",
    "dependencies",
];

pub const REQUIRED_V2: &[&str] = &[
    "format",
    "format_version",
    "id",
    "name",
    "version",
    "min_os",
    "entry",
    "architecture",
    "permissions",
    "dependencies",
    "runtime",
    "abi_version",
];

#[derive(Debug)]
pub enum ManifestError {
    Json(serde_json::Error),
}

impl fmt::Display for ManifestError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            ManifestError::Json(err) => write!(f, "{err}"),
        }
    }
}

impl std::error::Error for ManifestError {}

impl From<serde_json::Error> for ManifestError {
    fn from(err: serde_json::Error) -> Self {
        ManifestError::Json(err)
    }
}

/// A parsed manifest that has not necessarily been validated yet.
#[derive(Clone, Debug, PartialEq)]
pub struct Manifest {
    value: Value,
}

impl Manifest {
    pub fn parse(text: &str) -> Result<Self, ManifestError> {
        Ok(Manifest {
            value: serde_json::from_str(text)?,
        })
    }

    pub fn from_value(value: Value) -> Self {
        Manifest { value }
    }

    pub fn value(&self) -> &Value {
        &self.value
    }

    pub fn into_value(self) -> Value {
        self.value
    }

    /// The same checks (and messages) as the Python SDK.
    pub fn validate(&self) -> Vec<String> {
        validate_manifest(&self.value)
    }

    pub fn format_version(&self) -> Option<u64> {
        self.value.get("format_version").and_then(Value::as_u64)
    }

    pub fn runtime(&self) -> Option<&str> {
        self.value.get("runtime").and_then(Value::as_str)
    }

    pub fn abi_version(&self) -> Option<u64> {
        self.value.get("abi_version").and_then(Value::as_u64)
    }

    pub fn id(&self) -> Option<&str> {
        self.value.get("id").and_then(Value::as_str)
    }

    pub fn name(&self) -> Option<&str> {
        self.value.get("name").and_then(Value::as_str)
    }

    pub fn version(&self) -> Option<&str> {
        self.value.get("version").and_then(Value::as_str)
    }

    pub fn entry(&self) -> Option<&str> {
        self.value.get("entry").and_then(Value::as_str)
    }

    pub fn architecture(&self) -> Vec<&str> {
        self.value
            .get("architecture")
            .and_then(Value::as_array)
            .map(|items| items.iter().filter_map(Value::as_str).collect())
            .unwrap_or_default()
    }

    pub fn extra(&self, key: &str) -> Option<&Value> {
        self.value.get(key)
    }

    pub fn to_json_pretty(&self) -> Result<String, ManifestError> {
        Ok(serde_json::to_string_pretty(&self.value)?)
    }
}

fn num_is(value: Option<&Value>, expected: u64) -> bool {
    match value {
        Some(Value::Number(n)) => {
            n.as_u64() == Some(expected)
                || n.as_f64().map(|f| f == expected as f64).unwrap_or(false)
        }
        _ => false,
    }
}

/// `^[a-z0-9]+(?:[.-][a-z0-9]+)+$` without pulling in a regex engine.
pub fn is_reverse_domain_id(value: &str) -> bool {
    if value.is_empty()
        || value.starts_with('.')
        || value.starts_with('-')
        || value.ends_with('.')
        || value.ends_with('-')
    {
        return false;
    }
    let mut segments = 0;
    for part in value.split(|c| c == '.' || c == '-') {
        if part.is_empty()
            || !part
                .chars()
                .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit())
        {
            return false;
        }
        segments += 1;
    }
    segments >= 2
}

/// `^\d+\.\d+\.\d+$`
pub fn is_semver(value: &str) -> bool {
    let parts: Vec<&str> = value.split('.').collect();
    parts.len() == 3
        && parts
            .iter()
            .all(|p| !p.is_empty() && p.chars().all(|c| c.is_ascii_digit()))
}

fn path_chars_ok(value: &str) -> bool {
    !value.is_empty()
        && value.chars().all(|c| {
            c.is_ascii_alphanumeric() || matches!(c, '_' | '.' | '/' | '-')
        })
}

fn is_qen_entry(value: &str) -> bool {
    path_chars_ok(value)
        && value.ends_with(".qen")
        && !value.starts_with('/')
        && !value.split('/').any(|part| part == "..")
}

fn is_qe_entry(value: &str) -> bool {
    path_chars_ok(value) && value.ends_with(".qe")
}

fn as_display(value: Option<&Value>) -> String {
    match value {
        None => String::new(),
        Some(Value::String(s)) => s.clone(),
        Some(other) => other.to_string(),
    }
}

/// Validate a manifest value, returning the same messages as the Python SDK.
pub fn validate_manifest(m: &Value) -> Vec<String> {
    let mut errors = Vec::new();
    let obj: &Map<String, Value> = match m.as_object() {
        Some(obj) => obj,
        None => return vec!["manifest root must be an object".to_string()],
    };
    let version = obj.get("format_version");
    let is_v1 = num_is(version, 1);
    let is_v2 = num_is(version, 2);
    let required: &[&str] = if is_v1 {
        REQUIRED
    } else if is_v2 {
        REQUIRED_V2
    } else {
        REQUIRED
    };
    let mut missing: Vec<&str> = required
        .iter()
        .copied()
        .filter(|key| !obj.contains_key(*key))
        .collect();
    missing.sort_unstable();
    if !missing.is_empty() {
        errors.push(format!("missing fields: {}", missing.join(", ")));
    }
    if obj.get("format") != Some(&Value::String("qeapp".to_string())) {
        errors.push("format must be qeapp".to_string());
    }
    if !is_v1 && !is_v2 {
        errors.push("format_version must be 1 or 2".to_string());
    }
    let id = as_display(obj.get("id"));
    if !is_reverse_domain_id(&id) {
        errors.push("id must use reverse-domain style".to_string());
    }
    let semver = as_display(obj.get("version"));
    if !is_semver(&semver) {
        errors.push("version must be semantic x.y.z".to_string());
    }
    if is_v2 {
        if obj.get("runtime").and_then(Value::as_str) != Some("native") {
            errors.push("runtime must be native for format_version 2".to_string());
        }
        let abi_ok = matches!(
            obj.get("abi_version").and_then(Value::as_u64),
            Some(2..=14)
        );
        if !abi_ok {
            errors.push("abi_version must be 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 or 14".to_string());
        }
        let entry = as_display(obj.get("entry"));
        if !is_qen_entry(&entry) {
            errors.push("entry must be a relative .qen path".to_string());
        }
        if !obj.get("permissions").map(Value::is_array).unwrap_or(false) {
            errors.push("permissions must be an array".to_string());
        }
    } else {
        let entry = as_display(obj.get("entry"));
        if !is_qe_entry(&entry) {
            errors.push("entry must be a relative .qe path".to_string());
        }
    }

    match obj.get("architecture").and_then(Value::as_array) {
        None => errors.push("architecture must contain arm64 and/or x86_64".to_string()),
        Some(arches) => {
            let names: Option<Vec<&str>> = arches.iter().map(|a| a.as_str()).collect();
            match names {
                None => {
                    errors.push("architecture must contain arm64 and/or x86_64".to_string())
                }
                Some(names) => {
                    if names.is_empty()
                        || names.iter().any(|n| *n != "arm64" && *n != "x86_64")
                    {
                        errors.push(
                            "architecture must contain arm64 and/or x86_64".to_string(),
                        );
                    } else {
                        let mut seen = std::collections::BTreeSet::new();
                        if names.iter().any(|n| !seen.insert(*n)) {
                            errors.push(
                                "architecture must not contain duplicates".to_string(),
                            );
                        }
                        if is_v2 && names.len() != 1 {
                            errors.push(
                                "format_version 2 requires exactly one architecture"
                                    .to_string(),
                            );
                        }
                    }
                }
            }
        }
    }

    if let Some(icon) = obj.get("icon") {
        if icon != &Value::String("assets/icon.rgba".to_string()) {
            errors.push("Runtime icon must be assets/icon.rgba".to_string());
        }
    }
    for key in ["permissions", "dependencies"] {
        if !obj.get(key).map(Value::is_array).unwrap_or(false) {
            errors.push(format!("{key} must be an array"));
        }
    }
    if let Some(font) = obj.get("font") {
        if !font.is_null() {
            let ok = font
                .as_str()
                .map(|f| KNOWN_FONTS.contains(&f))
                .unwrap_or(false);
            if !ok {
                errors.push(format!("font must be one of: {}", KNOWN_FONTS.join(", ")));
            }
        }
    }
    errors
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reverse_domain_matches_regex_examples() {
        for ok in ["org.example.app", "com.a-b.c", "a.b", "x1.y2"] {
            assert!(is_reverse_domain_id(ok), "{ok}");
        }
        for bad in ["", "abc", "Org.Example", "a..b", ".a.b", "a.b.", "a b.c"] {
            assert!(!is_reverse_domain_id(bad), "{bad}");
        }
    }

    #[test]
    fn semver_is_strict() {
        assert!(is_semver("1.0.0"));
        assert!(is_semver("10.20.30"));
        assert!(!is_semver("1.0"));
        assert!(!is_semver("1.0.0-beta"));
        assert!(!is_semver("a.b.c"));
    }

    #[test]
    fn entry_paths() {
        assert!(is_qen_entry("native/x86_64/app.qen"));
        assert!(!is_qen_entry("/native/x86_64/app.qen"));
        assert!(!is_qen_entry("native/../app.qen"));
        assert!(!is_qen_entry("native/x86_64/app.elf"));
        assert!(is_qe_entry("src/main.qe"));
    }
}
