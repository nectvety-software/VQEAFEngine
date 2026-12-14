//! `vqeaf inspect` — read-only package and manifest inspection.
//!
//! Nothing in this module executes a payload: a module is structurally
//! validated with `qeaf-format`, and archive contents are only read when they
//! are needed for validation.

use std::fmt;
use std::path::{Path, PathBuf};

use qeaf_format::manifest::Manifest;
use qeaf_format::qen::{self, Arch};
use qeaf_zip::zip::{Limits, ZipArchive, ZipError};
use serde_json::json;

#[derive(Debug)]
pub enum InspectError {
    Io { path: PathBuf, source: std::io::Error },
    Zip(ZipError),
    Json(serde_json::Error),
    Manifest(qeaf_format::manifest::ManifestError),
    NotUtf8(String),
}

impl fmt::Display for InspectError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            InspectError::Io { path, source } => write!(f, "{}: {source}", path.display()),
            InspectError::Zip(err) => write!(f, "{err}"),
            InspectError::Json(err) => write!(f, "{err}"),
            InspectError::Manifest(err) => write!(f, "{err}"),
            InspectError::NotUtf8(name) => write!(f, "{name}: not valid UTF-8"),
        }
    }
}

impl std::error::Error for InspectError {}

impl From<ZipError> for InspectError {
    fn from(err: ZipError) -> Self {
        InspectError::Zip(err)
    }
}

impl From<serde_json::Error> for InspectError {
    fn from(err: serde_json::Error) -> Self {
        InspectError::Json(err)
    }
}

impl From<qeaf_format::manifest::ManifestError> for InspectError {
    fn from(err: qeaf_format::manifest::ManifestError) -> Self {
        InspectError::Manifest(err)
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum InspectKind {
    Manifest,
    Qeapp,
    Vqea,
}

impl InspectKind {
    pub fn as_str(self) -> &'static str {
        match self {
            InspectKind::Manifest => "manifest",
            InspectKind::Qeapp => "qeapp",
            InspectKind::Vqea => "vqea",
        }
    }
}

#[derive(Debug, Clone)]
pub struct EntryInfo {
    pub name: String,
    pub method: &'static str,
    pub compressed: u32,
    pub uncompressed: u32,
    pub crc32: u32,
    pub directory: bool,
}

#[derive(Debug, Clone, Default)]
pub struct ManifestInfo {
    pub format_version: Option<u64>,
    pub id: String,
    pub name: String,
    pub version: String,
    pub runtime: String,
    pub abi_version: Option<u64>,
    pub architecture: Vec<String>,
    pub entry: String,
    pub errors: Vec<String>,
}

impl ManifestInfo {
    fn from_manifest(manifest: &Manifest) -> Self {
        ManifestInfo {
            format_version: manifest.format_version(),
            id: manifest.id().unwrap_or("").to_string(),
            name: manifest.name().unwrap_or("").to_string(),
            version: manifest.version().unwrap_or("").to_string(),
            runtime: manifest.runtime().unwrap_or("").to_string(),
            abi_version: manifest.abi_version(),
            architecture: manifest
                .architecture()
                .into_iter()
                .map(str::to_string)
                .collect(),
            entry: manifest.entry().unwrap_or("").to_string(),
            errors: manifest.validate(),
        }
    }
}

#[derive(Debug, Clone, Default)]
pub struct ModuleInfo {
    pub name: String,
    pub arch: String,
    pub abi_version: u8,
    pub code_size: u32,
    pub rodata_size: u32,
    pub data_size: u32,
    pub bss_size: u32,
    pub errors: Vec<String>,
}

#[derive(Debug, Clone)]
pub struct InspectReport {
    pub path: PathBuf,
    pub kind: InspectKind,
    pub size: u64,
    pub entries: Vec<EntryInfo>,
    pub manifest: Option<ManifestInfo>,
    pub vqea_manifest: Option<serde_json::Value>,
    pub module: Option<ModuleInfo>,
    pub signature: Option<String>,
    pub publisher_signature: bool,
    pub warnings: Vec<String>,
    pub errors: Vec<String>,
}

impl InspectReport {
    pub fn ok(&self) -> bool {
        self.errors.is_empty()
    }

    pub fn inspect_path(path: &Path) -> Result<Self, InspectError> {
        let meta = std::fs::metadata(path).map_err(|source| InspectError::Io {
            path: path.to_path_buf(),
            source,
        })?;
        if meta.is_dir() {
            return Self::inspect_manifest_file(&path.join("manifest.json"));
        }
        match path.extension().and_then(|e| e.to_str()) {
            Some("json") => Self::inspect_manifest_file(path),
            Some("qeapp") | Some("vqea") => Self::inspect_archive(path),
            _ => {
                let data = std::fs::read(path).map_err(|source| InspectError::Io {
                    path: path.to_path_buf(),
                    source,
                })?;
                if data.starts_with(b"PK\x03\x04") {
                    Self::inspect_archive_bytes(path, &data)
                } else {
                    Self::inspect_manifest_file(path)
                }
            }
        }
    }

    fn inspect_manifest_file(path: &Path) -> Result<Self, InspectError> {
        let text = std::fs::read_to_string(path).map_err(|source| InspectError::Io {
            path: path.to_path_buf(),
            source,
        })?;
        let manifest = Manifest::parse(&text)?;
        let info = ManifestInfo::from_manifest(&manifest);
        let mut errors = info.errors.clone();
        if !errors.is_empty() {
            errors.insert(0, "manifest is invalid".to_string());
        }
        Ok(InspectReport {
            path: path.to_path_buf(),
            kind: InspectKind::Manifest,
            size: text.len() as u64,
            entries: Vec::new(),
            manifest: Some(info),
            vqea_manifest: None,
            module: None,
            signature: None,
            publisher_signature: false,
            warnings: Vec::new(),
            errors,
        })
    }

    fn inspect_archive(path: &Path) -> Result<Self, InspectError> {
        let data = std::fs::read(path).map_err(|source| InspectError::Io {
            path: path.to_path_buf(),
            source,
        })?;
        Self::inspect_archive_bytes(path, &data)
    }

    fn inspect_archive_bytes(path: &Path, data: &[u8]) -> Result<Self, InspectError> {
        let is_vqea = path.extension().and_then(|e| e.to_str()) == Some("vqea");
        let limits = Limits::desktop();
        let archive = ZipArchive::parse(data, &limits)?;
        let device = Limits::device();
        let mut warnings = Vec::new();
        let mut errors = Vec::new();

        if data.len() as u64 > device.max_bundle {
            warnings.push(format!(
                "{} bytes exceeds the {} byte device bundle design limit",
                data.len(),
                device.max_bundle
            ));
        }
        if archive.entries().len() > device.max_entries {
            warnings.push(format!(
                "{} entries exceeds the device limit of {}",
                archive.entries().len(),
                device.max_entries
            ));
        }

        let entries: Vec<EntryInfo> = archive
            .entries()
            .iter()
            .map(|entry| EntryInfo {
                name: entry.name.clone(),
                method: entry.compression_name(),
                compressed: entry.compressed_size,
                uncompressed: entry.uncompressed_size,
                crc32: entry.crc32,
                directory: entry.is_directory(),
            })
            .collect();

        let mut manifest_info = None;
        let mut module_info = None;
        let mut signature = None;

        let manifest_name = if is_vqea && archive.entry("manifest.vqea.json").is_some() {
            "manifest.vqea.json"
        } else {
            "manifest.json"
        };

        let mut vqea_manifest = None;
        if let Some(bytes) = archive.read_by_name(manifest_name, &limits)? {
            let text = std::str::from_utf8(&bytes)
                .map_err(|_| InspectError::NotUtf8(manifest_name.to_string()))?;
            if manifest_name == "manifest.vqea.json" {
                let value: serde_json::Value = serde_json::from_str(text)?;
                if value.get("format").and_then(|v| v.as_str()) != Some("vqea") {
                    warnings.push("manifest.vqea.json: format is not \"vqea\"".to_string());
                }
                vqea_manifest = Some(value);
            } else {
                let manifest = Manifest::parse(text)?;
                let info = ManifestInfo::from_manifest(&manifest);
                errors.extend(info.errors.iter().map(|e| format!("manifest: {e}")));
                manifest_info = Some(info);

                if let Some(entry_name) = manifest.entry() {
                    if entry_name.ends_with(".qen") {
                        match archive.entry(entry_name) {
                            Some(entry) => {
                                let module = archive.read(entry, &limits)?;
                                let expected = manifest
                                    .architecture()
                                    .first()
                                    .and_then(|n| Arch::from_name(n));
                                let module_errors = qen::validate(&module, expected);
                                let header = qen::Header::unpack(&module).ok();
                                module_info = Some(ModuleInfo {
                                    name: entry_name.to_string(),
                                    arch: header
                                        .and_then(|h| Arch::from_id(h.arch))
                                        .map(|a| a.name().to_string())
                                        .unwrap_or_else(|| "?".to_string()),
                                    abi_version: header.map(|h| h.abi_version).unwrap_or(0),
                                    code_size: header.map(|h| h.code_size).unwrap_or(0),
                                    rodata_size: header.map(|h| h.rodata_size).unwrap_or(0),
                                    data_size: header.map(|h| h.data_size).unwrap_or(0),
                                    bss_size: header.map(|h| h.bss_size).unwrap_or(0),
                                    errors: module_errors,
                                });
                                if let Some(info) = &module_info {
                                    errors.extend(
                                        info.errors
                                            .iter()
                                            .map(|e| format!("module {}: {e}", info.name)),
                                    );
                                }
                            }
                            None => errors.push(format!("entry file missing: {entry_name}")),
                        }
                    }
                    // A v1 declarative entry is a .qe script, not a native
                    // module; there is nothing to validate with qen.
                }
            }
        } else {
            errors.push(format!("{manifest_name} missing"));
        }

        if let Some(bytes) = archive.read_by_name("SIGNATURE", &limits)? {
            let text = String::from_utf8_lossy(&bytes).trim().to_string();
            if bytes.len() == 64 && text.chars().all(|c| c.is_ascii_hexdigit()) {
                if is_vqea {
                    // The VQEA signature uses a different header and is
                    // implemented by `vqeaf vqea validate` (M5).
                    signature = Some(format!("{text} (VQEA verification: M5)"));
                } else {
                    let mut all = std::collections::BTreeMap::new();
                    for entry in archive.entries() {
                        if entry.is_directory() {
                            continue;
                        }
                        all.insert(entry.name.clone(), archive.read(entry, &limits)?);
                    }
                    let expected = qeaf_pack::sign::package_signature(&all);
                    if qeaf_pack::sign::signatures_equal(&text, &expected) {
                        signature = Some(format!("{text} (verified)"));
                    } else {
                        signature = Some(format!("{text} (INVALID)"));
                        errors.push("SIGNATURE does not match package contents".to_string());
                    }
                }
            } else {
                errors.push(format!(
                    "SIGNATURE has unexpected content ({} bytes, expected 64 hex)",
                    bytes.len()
                ));
            }
        } else if is_vqea {
            errors.push("SIGNATURE missing".to_string());
        } else {
            warnings.push("SIGNATURE missing (unsigned package)".to_string());
        }
        let publisher_signature = archive.entry("PUBLISHER.SIG").is_some();

        if is_vqea
            && !archive
                .entries()
                .iter()
                .any(|e| e.name.ends_with(".qeapp"))
        {
            // The payload name is defined by the VQEA manifest; only warn here
            // and let `vqeaf vqea validate` (M5) check it exactly.
            warnings.push("no .qeapp payload entry (check manifest.vqea.json)".to_string());
        }

        let kind = if is_vqea {
            InspectKind::Vqea
        } else {
            InspectKind::Qeapp
        };
        Ok(InspectReport {
            path: path.to_path_buf(),
            kind,
            size: data.len() as u64,
            entries,
            manifest: manifest_info,
            vqea_manifest,
            module: module_info,
            signature,
            publisher_signature,
            warnings,
            errors,
        })
    }

    pub fn render_text(&self) -> String {
        let mut out = String::new();
        out.push_str(&format!(
            "VQEAF INSPECT  {}  ({} bytes)\n",
            self.path.display(),
            self.size
        ));
        out.push_str(&format!("kind: {}\n", self.kind.as_str()));
        if let Some(m) = &self.manifest {
            out.push_str(&format!(
                "manifest: id={} name={:?} version={} format={} runtime={} abi={} arch=[{}] entry={}\n",
                if m.id.is_empty() { "-" } else { &m.id },
                m.name,
                if m.version.is_empty() { "-" } else { &m.version },
                m.format_version.map(|v| v.to_string()).unwrap_or_else(|| "-".into()),
                if m.runtime.is_empty() { "-" } else { &m.runtime },
                m.abi_version.map(|v| v.to_string()).unwrap_or_else(|| "-".into()),
                m.architecture.join(", "),
                if m.entry.is_empty() { "-" } else { &m.entry },
            ));
        }
        if let Some(v) = &self.vqea_manifest {
            out.push_str(&format!(
                "vqea manifest: format={} version={} id={} name={}\n",
                v.get("format").and_then(|x| x.as_str()).unwrap_or("-"),
                v.get("format_version").and_then(|x| x.as_u64()).map(|x| x.to_string()).unwrap_or_else(|| "-".into()),
                v.get("id").and_then(|x| x.as_str()).unwrap_or("-"),
                v.get("name").and_then(|x| x.as_str()).unwrap_or("-"),
            ));
        }
        if let Some(m) = &self.module {
            out.push_str(&format!(
                "module: {} arch={} abi={} code={} rodata={} data={} bss={} {}\n",
                m.name,
                m.arch,
                m.abi_version,
                m.code_size,
                m.rodata_size,
                m.data_size,
                m.bss_size,
                if m.errors.is_empty() { "OK" } else { "INVALID" }
            ));
        }
        if let Some(sig) = &self.signature {
            out.push_str(&format!("signature: SIGNATURE {sig}\n"));
        }
        if self.publisher_signature {
            out.push_str("signature: PUBLISHER.SIG present\n");
        }
        if !self.entries.is_empty() {
            out.push_str(&format!("entries ({}):\n", self.entries.len()));
            for e in &self.entries {
                out.push_str(&format!(
                    "  {:>9} {:>9}  {:<8} {}\n",
                    e.uncompressed,
                    e.compressed,
                    e.method,
                    if e.directory { format!("{}/", e.name.trim_end_matches('/')) } else { e.name.clone() }
                ));
            }
        }
        if !self.warnings.is_empty() {
            out.push_str("warnings:\n");
            for w in &self.warnings {
                out.push_str(&format!("  - {w}\n"));
            }
        }
        if !self.errors.is_empty() {
            out.push_str("errors:\n");
            for e in &self.errors {
                out.push_str(&format!("  - {e}\n"));
            }
        } else {
            out.push_str("result: OK\n");
        }
        out
    }

    pub fn to_json(&self) -> serde_json::Value {
        let manifest = self.manifest.as_ref().map(|m| {
            json!({
                "format_version": m.format_version,
                "id": m.id,
                "name": m.name,
                "version": m.version,
                "runtime": m.runtime,
                "abi_version": m.abi_version,
                "architecture": m.architecture,
                "entry": m.entry,
                "errors": m.errors,
            })
        });
        let module = self.module.as_ref().map(|m| {
            json!({
                "name": m.name,
                "arch": m.arch,
                "abi_version": m.abi_version,
                "code_size": m.code_size,
                "rodata_size": m.rodata_size,
                "data_size": m.data_size,
                "bss_size": m.bss_size,
                "errors": m.errors,
            })
        });
        let entries: Vec<serde_json::Value> = self
            .entries
            .iter()
            .map(|e| {
                json!({
                    "name": e.name,
                    "method": e.method,
                    "compressed": e.compressed,
                    "uncompressed": e.uncompressed,
                    "crc32": format!("{:08x}", e.crc32),
                    "directory": e.directory,
                })
            })
            .collect();
        json!({
            "path": self.path.to_string_lossy(),
            "kind": self.kind.as_str(),
            "size": self.size,
            "ok": self.ok(),
            "manifest": manifest,
            "vqea_manifest": self.vqea_manifest,
            "module": module,
            "signature": self.signature,
            "publisher_signature": self.publisher_signature,
            "entries": entries,
            "warnings": self.warnings,
            "errors": self.errors,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use qeaf_zip::zip::{WriteOptions, ZipWriter};

    fn temp_path(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("vqeaf-inspect-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        dir.join(name)
    }

    fn package_with(file: &str, manifest: &str, include_module: bool) -> PathBuf {
        let path = temp_path(file);
        let mut writer = ZipWriter::new(WriteOptions::default());
        writer.add_stored("manifest.json", manifest.as_bytes()).unwrap();
        if include_module {
            let stub = qeaf_format::qen::build_stub(Arch::X86_64, None, Some(6)).unwrap();
            writer.add_stored("native/x86_64/app.qen", &stub).unwrap();
        }
        std::fs::write(&path, writer.finish().unwrap()).unwrap();
        path
    }

    const MANIFEST: &str = r#"{
        "format": "qeapp", "format_version": 2, "abi_version": 6,
        "runtime": "native", "id": "org.example.demo", "name": "Demo",
        "version": "1.0.0", "min_os": "0.2.0",
        "entry": "native/x86_64/app.qen", "icon": "assets/icon.rgba",
        "architecture": ["x86_64"], "permissions": [], "dependencies": []
    }"#;

    #[test]
    fn inspects_a_valid_package() {
        let path = package_with("valid.qeapp", MANIFEST, true);
        let report = InspectReport::inspect_path(&path).unwrap();
        assert_eq!(report.kind, InspectKind::Qeapp);
        assert!(report.ok(), "{:?}", report.errors);
        assert_eq!(report.manifest.as_ref().unwrap().id, "org.example.demo");
        assert_eq!(report.module.as_ref().unwrap().arch, "x86_64");
        let json = report.to_json();
        assert_eq!(json["kind"], "qeapp");
        assert_eq!(json["ok"].as_bool(), Some(true));
    }

    #[test]
    fn reports_missing_entry() {
        let path = package_with("missing.qeapp", MANIFEST, false);
        let report = InspectReport::inspect_path(&path).unwrap();
        assert!(!report.ok());
        assert!(report.errors.iter().any(|e| e.contains("entry file missing")));
    }

    #[test]
    fn reports_invalid_manifest() {
        let path = package_with("invalid.qeapp", r#"{"format":"qeapp"}"#, false);
        let report = InspectReport::inspect_path(&path).unwrap();
        assert!(!report.ok());
        assert!(report
            .errors
            .iter()
            .any(|e| e.starts_with("manifest: missing fields")));
    }

    #[test]
    fn inspects_a_plain_manifest() {
        let path = temp_path("manifest.json");
        std::fs::write(&path, MANIFEST).unwrap();
        let report = InspectReport::inspect_path(&path).unwrap();
        assert_eq!(report.kind, InspectKind::Manifest);
        assert!(report.ok());
    }
}
