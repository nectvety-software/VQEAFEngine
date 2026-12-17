//! Project collection, `.qeapp` assembly and read-only verification.

use std::collections::BTreeMap;
use std::fmt;
use std::fs;
use std::path::{Path, PathBuf};

use qeaf_format::manifest::{Manifest, ManifestError};
use qeaf_format::qen::{self, Arch, Module};
use qeaf_sign::{hex_lower, sha256};
use qeaf_zip::zip::{Limits as ZipLimits, WriteOptions, ZipArchive, ZipError, ZipWriter};

use crate::sign::{package_signature, signatures_equal};

pub const MAX_ENTRIES_DEFAULT: usize = 32;
pub const MAX_PACKAGE_BYTES_DEFAULT: u64 = 512 * 1024;
pub const ICON_SIZE: usize = 64 * 64 * 4;

#[derive(Debug, Clone, Copy)]
pub struct Limits {
    pub max_package_bytes: u64,
    pub max_entries: usize,
}

impl Default for Limits {
    fn default() -> Self {
        Limits {
            max_package_bytes: MAX_PACKAGE_BYTES_DEFAULT,
            max_entries: MAX_ENTRIES_DEFAULT,
        }
    }
}

impl Limits {
    /// The zip-bomb guards: never unlimited, even when the device limits are
    /// lifted for a desktop build with a large asset library.
    pub fn hard() -> Self {
        Limits {
            max_package_bytes: 4 * 1024 * 1024 * 1024,
            max_entries: 1_000_000,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Mode {
    Release,
    Debug,
}

impl Mode {
    pub fn as_str(self) -> &'static str {
        match self {
            Mode::Release => "release",
            Mode::Debug => "debug",
        }
    }

    pub fn output_dir(self) -> &'static str {
        match self {
            Mode::Release => "releases",
            Mode::Debug => "debug",
        }
    }
}

#[derive(Debug)]
pub enum PackError {
    Io { path: PathBuf, source: std::io::Error },
    Json { path: PathBuf, source: serde_json::Error },
    Manifest(String),
    ManifestParse(ManifestError),
    Packaging(String),
    Zip(ZipError),
    MissingFile(String),
    UnsafePath(String),
    NeedsCompiler,
    SignatureMissing,
    SignatureInvalid,
    ModuleInvalid(String),
    IconInvalid(String),
    TooManyEntries { count: usize, limit: usize },
    PackageTooLarge { size: u64, limit: u64 },
}

impl fmt::Display for PackError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            PackError::Io { path, source } => write!(f, "{}: {source}", path.display()),
            PackError::Json { path, source } => write!(f, "{}: {source}", path.display()),
            PackError::Manifest(msg) => write!(f, "manifest: {msg}"),
            PackError::ManifestParse(err) => write!(f, "manifest: {err}"),
            PackError::Packaging(msg) => write!(f, "packaging: {msg}"),
            PackError::Zip(err) => write!(f, "{err}"),
            PackError::MissingFile(name) => write!(f, "missing file: {name}"),
            PackError::UnsafePath(name) => write!(f, "unsafe project path: {name}"),
            PackError::NeedsCompiler => f.write_str(
                "project has source files but no prebuilt module; run the QEAF compiler first",
            ),
            PackError::SignatureMissing => f.write_str("SIGNATURE entry is missing"),
            PackError::SignatureInvalid => {
                f.write_str("development signature is invalid or the package was modified")
            }
            PackError::ModuleInvalid(msg) => write!(f, "native module: {msg}"),
            PackError::IconInvalid(msg) => write!(f, "icon: {msg}"),
            PackError::TooManyEntries { count, limit } => {
                write!(f, "package has {count} entries; limit is {limit}")
            }
            PackError::PackageTooLarge { size, limit } => {
                write!(f, "package is {size} bytes; limit is {limit}")
            }
        }
    }
}

impl std::error::Error for PackError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            PackError::Io { source, .. } => Some(source),
            PackError::Json { source, .. } => Some(source),
            PackError::Zip(err) => Some(err),
            PackError::ManifestParse(err) => Some(err),
            _ => None,
        }
    }
}

impl From<ZipError> for PackError {
    fn from(err: ZipError) -> Self {
        PackError::Zip(err)
    }
}

impl From<ManifestError> for PackError {
    fn from(err: ManifestError) -> Self {
        PackError::ManifestParse(err)
    }
}

fn read(path: &Path) -> Result<Vec<u8>, PackError> {
    fs::read(path).map_err(|source| PackError::Io {
        path: path.to_path_buf(),
        source,
    })
}

/// Reject absolute paths, drive letters, backslashes and `..`, then contain the
/// result inside the project.
fn project_file(project: &Path, name: &str) -> Result<PathBuf, PackError> {
    if name.starts_with('/')
        || name.contains('\\')
        || name.contains(':')
        || name.split('/').any(|part| part == "..")
    {
        return Err(PackError::UnsafePath(name.to_string()));
    }
    let path = project.join(name);
    let resolved = path
        .canonicalize()
        .map_err(|_| PackError::MissingFile(name.to_string()))?;
    if !resolved.starts_with(project) || !resolved.is_file() {
        return Err(PackError::MissingFile(name.to_string()));
    }
    Ok(resolved)
}

fn valid_package_name(name: &str) -> bool {
    if name.is_empty() || name.len() > 64 {
        return false;
    }
    let bytes = name.as_bytes();
    let mut prev_sep = false;
    for (i, &b) in bytes.iter().enumerate() {
        let sep = b == b'-' || b == b'_';
        let ok = b.is_ascii_lowercase() || b.is_ascii_digit() || sep;
        if !ok {
            return false;
        }
        if sep && (i == 0 || i + 1 == bytes.len() || prev_sep) {
            return false;
        }
        prev_sep = sep;
    }
    true
}

fn reserved_name(name: &str) -> bool {
    matches!(name, "con" | "prn" | "aux" | "nul")
        || ((name.starts_with("com") || name.starts_with("lpt"))
            && name[3..].len() == 1
            && name.as_bytes()[3].is_ascii_digit()
            && name.as_bytes()[3] != b'0')
}

fn validate_packaging(config: &serde_json::Value) -> Result<String, PackError> {
    let obj = config
        .as_object()
        .ok_or_else(|| PackError::Packaging("config must be an object".into()))?;
    if obj.get("format").and_then(|v| v.as_str()) != Some("qeapp-packaging")
        || obj.get("format_version").and_then(|v| v.as_u64()) != Some(1)
    {
        return Err(PackError::Packaging(
            "must use qeapp-packaging format version 1".into(),
        ));
    }
    let name = obj
        .get("name")
        .and_then(|v| v.as_str())
        .ok_or_else(|| PackError::Packaging("name must be a string".into()))?;
    if !valid_package_name(name) {
        return Err(PackError::Packaging(
            "name must use lowercase letters, digits, hyphens or underscores, at most 64 characters"
                .into(),
        ));
    }
    if reserved_name(name) {
        return Err(PackError::Packaging("name is reserved on Windows".into()));
    }
    Ok(name.to_string())
}

fn walk_files(dir: &Path, out: &mut Vec<PathBuf>) -> Result<(), PackError> {
    let entries = fs::read_dir(dir).map_err(|source| PackError::Io {
        path: dir.to_path_buf(),
        source,
    })?;
    for entry in entries {
        let entry = entry.map_err(|source| PackError::Io {
            path: dir.to_path_buf(),
            source,
        })?;
        let path = entry.path();
        if path.is_dir() {
            walk_files(&path, out)?;
        } else if path.is_file() {
            out.push(path);
        }
    }
    Ok(())
}

fn json_string(value: &str) -> String {
    let mut out = String::from("\"");
    for c in value.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if c < ' ' => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

fn debug_source_map(entry: &str) -> String {
    // Matches json.dumps({...}, indent=2) + "\n" from qecompile.py for a
    // prebuilt module (no source lines to map).
    format!(
        "{{\n  \"format\": \"qe-debug\",\n  \"format_version\": 1,\n  \"entry\": {},\n  \"lines\": []\n}}\n",
        json_string(entry)
    )
}

#[derive(Debug, Clone)]
pub struct ProjectPackage {
    pub name: String,
    pub entries: BTreeMap<String, Vec<u8>>,
}

/// Collect exactly the entries `qecompile.py` would put in a release package
/// for a project with a prebuilt module.
pub fn collect_project_entries(
    project: &Path,
    mode: Mode,
) -> Result<ProjectPackage, PackError> {
    let project = project.canonicalize().map_err(|source| PackError::Io {
        path: project.to_path_buf(),
        source,
    })?;
    let manifest_path = project.join("manifest.json");
    let manifest_data = read(&manifest_path)?;
    let manifest_text = std::str::from_utf8(&manifest_data)
        .map_err(|_| PackError::Manifest("manifest.json is not valid UTF-8".into()))?;
    let manifest = Manifest::parse(manifest_text)?;
    let errors = manifest.validate();
    if !errors.is_empty() {
        return Err(PackError::Manifest(errors.join("\n")));
    }

    let packaging_path = project.join("packaging").join("package.json");
    let packaging: serde_json::Value = serde_json::from_slice(&read(&packaging_path)?)
        .map_err(|source| PackError::Json {
            path: packaging_path.clone(),
            source,
        })?;
    let name = validate_packaging(&packaging)?;

    let entry = manifest
        .entry()
        .ok_or_else(|| PackError::Manifest("entry is missing".into()))?;
    let entry_path = project_file(&project, entry)?;
    let module = read(&entry_path)?;
    let arch = manifest
        .architecture()
        .first()
        .and_then(|name| Arch::from_name(name));
    let module_errors = qen::validate(&module, arch);
    if !module_errors.is_empty() {
        return Err(PackError::ModuleInvalid(format!(
            "{entry}: {}",
            module_errors.join("; ")
        )));
    }
    let header = qen::Header::unpack(&module)
        .map_err(|err| PackError::ModuleInvalid(err.to_string()))?;
    if let Some(abi) = manifest.abi_version() {
        if header.abi_version as u64 != abi {
            return Err(PackError::ModuleInvalid(format!(
                "module abi_version {} does not match manifest abi_version {abi}",
                header.abi_version
            )));
        }
        if header.min_api != abi as u16 {
            return Err(PackError::ModuleInvalid(format!(
                "module min_api {} does not match manifest abi_version {abi}",
                header.min_api
            )));
        }
    }
    if let Some(expected) = arch {
        if header.arch != expected.id() {
            return Err(PackError::ModuleInvalid(format!(
                "module architecture id {} does not match manifest {}",
                header.arch,
                expected.name()
            )));
        }
    }

    let mut entries = BTreeMap::new();
    entries.insert("manifest.json".to_string(), manifest_data);
    entries.insert(entry.to_string(), module);

    let assets = project.join("assets");
    if assets.is_dir() {
        let mut files = Vec::new();
        walk_files(&assets, &mut files)?;
        files.sort();
        for file in files {
            let rel = file
                .strip_prefix(&project)
                .expect("asset inside project")
                .to_string_lossy()
                .replace('\\', "/");
            entries.insert(rel, read(&file)?);
        }
    }

    let icon = manifest.extra("icon").and_then(|v| v.as_str());
    if icon != Some("assets/icon.rgba") {
        return Err(PackError::IconInvalid(
            "manifest icon must be assets/icon.rgba".into(),
        ));
    }
    let icon_data = entries
        .get("assets/icon.rgba")
        .ok_or_else(|| PackError::IconInvalid("assets/icon.rgba is missing".into()))?;
    if icon_data.len() != ICON_SIZE {
        return Err(PackError::IconInvalid(format!(
            "assets/icon.rgba must be {ICON_SIZE} bytes, got {}",
            icon_data.len()
        )));
    }

    if mode == Mode::Debug {
        entries.insert(
            "debug/source-map.json".to_string(),
            debug_source_map(entry).into_bytes(),
        );
    }
    Ok(ProjectPackage { name, entries })
}

#[derive(Debug, Clone)]
pub struct BuiltPackage {
    pub bytes: Vec<u8>,
    pub signature: String,
}

/// Add `SIGNATURE`, enforce limits and write the deterministic stored ZIP.
pub fn build_qeapp(
    entries: BTreeMap<String, Vec<u8>>,
    limits: &Limits,
) -> Result<BuiltPackage, PackError> {
    if entries.contains_key("SIGNATURE") {
        return Err(PackError::Manifest(
            "entries already contain SIGNATURE".into(),
        ));
    }
    let mut entries = entries;
    let signature = package_signature(&entries);
    entries.insert("SIGNATURE".to_string(), signature.clone().into_bytes());
    if entries.len() > limits.max_entries {
        return Err(PackError::TooManyEntries {
            count: entries.len(),
            limit: limits.max_entries,
        });
    }
    let mut writer = ZipWriter::new(WriteOptions::default());
    for (name, data) in &entries {
        writer.add_stored(name, data)?;
    }
    let bytes = writer.finish()?;
    if bytes.len() as u64 > limits.max_package_bytes {
        return Err(PackError::PackageTooLarge {
            size: bytes.len() as u64,
            limit: limits.max_package_bytes,
        });
    }
    Ok(BuiltPackage { bytes, signature })
}

#[derive(Debug, Clone)]
pub struct ModuleSummary {
    pub entry: String,
    pub arch: String,
    pub abi_version: u8,
    pub code_size: u32,
    pub bss_size: u32,
}

#[derive(Debug, Clone)]
pub struct QeappInfo {
    pub manifest: Manifest,
    pub signature: String,
    pub package_sha256: String,
    pub entries: BTreeMap<String, Vec<u8>>,
    pub architecture: Vec<String>,
    pub module: Option<ModuleSummary>,
}

/// Verify a package exactly as the host tooling does: structure, HMAC,
/// manifest, native module and icon. The package is never executed.
pub fn read_qeapp(data: &[u8], limits: &Limits) -> Result<QeappInfo, PackError> {
    let zip_limits = ZipLimits::desktop();
    if data.len() as u64 > limits.max_package_bytes {
        return Err(PackError::PackageTooLarge {
            size: data.len() as u64,
            limit: limits.max_package_bytes,
        });
    }
    let archive = ZipArchive::parse(data, &zip_limits)?;
    if archive.entries().len() > limits.max_entries {
        return Err(PackError::TooManyEntries {
            count: archive.entries().len(),
            limit: limits.max_entries,
        });
    }
    let mut entries = BTreeMap::new();
    for entry in archive.entries() {
        entries.insert(entry.name.clone(), archive.read(entry, &zip_limits)?);
    }
    let signature_data = entries
        .get("SIGNATURE")
        .ok_or(PackError::SignatureMissing)?
        .clone();
    if signature_data.len() != 64
        || !signature_data
            .iter()
            .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(b))
    {
        return Err(PackError::SignatureInvalid);
    }
    let signature = String::from_utf8_lossy(&signature_data).into_owned();
    let expected = package_signature(&entries);
    if !signatures_equal(&signature, &expected) {
        return Err(PackError::SignatureInvalid);
    }
    let manifest_data = entries
        .get("manifest.json")
        .ok_or_else(|| PackError::MissingFile("manifest.json".into()))?;
    let manifest_text = std::str::from_utf8(manifest_data)
        .map_err(|_| PackError::Manifest("manifest.json is not valid UTF-8".into()))?;
    let manifest = Manifest::parse(manifest_text)?;
    let errors = manifest.validate();
    if !errors.is_empty() {
        return Err(PackError::Manifest(errors.join("\n")));
    }
    let entry = manifest
        .entry()
        .ok_or_else(|| PackError::Manifest("entry is missing".into()))?;
    let module_data = entries
        .get(entry)
        .ok_or_else(|| PackError::MissingFile(entry.to_string()))?;
    let architecture: Vec<String> = manifest
        .architecture()
        .into_iter()
        .map(str::to_string)
        .collect();
    let arch = architecture.first().and_then(|name| Arch::from_name(name));
    let module_errors = qen::validate(module_data, arch);
    if !module_errors.is_empty() {
        return Err(PackError::ModuleInvalid(format!(
            "{entry}: {}",
            module_errors.join("; ")
        )));
    }
    let module = Module::parse(module_data).map_err(|err| PackError::ModuleInvalid(err.to_string()))?;
    if let Some(abi) = manifest.abi_version() {
        if module.header.abi_version as u64 != abi {
            return Err(PackError::ModuleInvalid(format!(
                "module abi_version {} does not match manifest abi_version {abi}",
                module.header.abi_version
            )));
        }
        if module.header.min_api != abi as u16 {
            return Err(PackError::ModuleInvalid(format!(
                "module min_api {} does not match manifest abi_version {abi}",
                module.header.min_api
            )));
        }
    }
    let imports = module
        .imports()
        .map_err(|err| PackError::ModuleInvalid(err.to_string()))?;
    if !imports.is_empty() {
        let expected = manifest
            .abi_version()
            .and_then(|abi| qen::import_by_abi(abi as u8));
        let known: Vec<&str> = imports
            .iter()
            .copied()
            .filter(|name| (2..=9).any(|abi| qen::import_by_abi(abi) == Some(*name)))
            .collect();
        if let Some(expected) = expected {
            if known != vec![expected] {
                return Err(PackError::ModuleInvalid(
                    "module imports do not match manifest abi_version".into(),
                ));
            }
        }
    }
    let icon = entries.get("assets/icon.rgba");
    if manifest.extra("icon").is_some() && icon.is_none() {
        return Err(PackError::IconInvalid("assets/icon.rgba is missing".into()));
    }
    if let Some(icon) = icon {
        if icon.len() != ICON_SIZE {
            return Err(PackError::IconInvalid(format!(
                "assets/icon.rgba must be {ICON_SIZE} bytes, got {}",
                icon.len()
            )));
        }
    }
    let module_summary = Some(ModuleSummary {
        entry: entry.to_string(),
        arch: module
            .arch()
            .map(|a| a.name().to_string())
            .unwrap_or_else(|| "?".into()),
        abi_version: module.header.abi_version,
        code_size: module.header.code_size,
        bss_size: module.header.bss_size,
    });
    Ok(QeappInfo {
        manifest,
        signature,
        package_sha256: hex_lower(&sha256(data)),
        entries,
        architecture,
        module: module_summary,
    })
}

#[derive(Debug, Clone)]
pub struct PackageOutput {
    pub path: PathBuf,
    pub signature: String,
    pub bytes: Vec<u8>,
}

pub fn package_project(
    project: &Path,
    mode: Mode,
    limits: &Limits,
) -> Result<PackageOutput, PackError> {
    let collected = collect_project_entries(project, mode)?;
    let built = build_qeapp(collected.entries, limits)?;
    let output_dir = project.join("build").join(mode.output_dir());
    fs::create_dir_all(&output_dir).map_err(|source| PackError::Io {
        path: output_dir.clone(),
        source,
    })?;
    let path = output_dir.join(format!("{}.qeapp", collected.name));
    fs::write(&path, &built.bytes).map_err(|source| PackError::Io {
        path: path.clone(),
        source,
    })?;
    Ok(PackageOutput {
        path,
        signature: built.signature,
        bytes: built.bytes,
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    fn golden_project() -> PathBuf {
        PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("tests")
            .join("fixtures")
            .join("golden-project")
    }

    #[test]
    fn golden_package_matches_python() {
        let collected = collect_project_entries(&golden_project(), Mode::Release).unwrap();
        assert_eq!(collected.name, "golden-app");
        let built = build_qeapp(collected.entries, &Limits::default()).unwrap();
        let golden = include_bytes!("../tests/fixtures/golden.qeapp");
        assert_eq!(built.bytes, golden);
    }

    #[test]
    fn verifies_the_python_signed_package() {
        let golden = include_bytes!("../tests/fixtures/golden.qeapp");
        let info = read_qeapp(golden, &Limits::default()).unwrap();
        assert_eq!(info.manifest.id(), Some("org.vqeaf.golden"));
        assert_eq!(info.architecture, vec!["x86_64"]);
        assert_eq!(info.module.as_ref().unwrap().arch, "x86_64");
        assert_eq!(info.signature.len(), 64);
    }

    #[test]
    fn detects_tampering_after_signing() {
        let golden = include_bytes!("../tests/fixtures/golden.qeapp");
        let archive = ZipArchive::parse(golden, &ZipLimits::desktop()).unwrap();
        let mut entries = BTreeMap::new();
        for entry in archive.entries() {
            let mut data = archive.read(entry, &ZipLimits::desktop()).unwrap();
            if entry.name == "native/x86_64/app.qen" {
                data[0] ^= 0xFF;
            }
            entries.insert(entry.name.clone(), data);
        }
        let mut writer = ZipWriter::new(WriteOptions::default());
        for (name, data) in &entries {
            writer.add_stored(name, data).unwrap();
        }
        let tampered = writer.finish().unwrap();
        assert!(matches!(
            read_qeapp(&tampered, &Limits::default()),
            Err(PackError::SignatureInvalid)
        ));
    }

    #[test]
    fn rejects_reserved_package_names() {
        let config = serde_json::json!({
            "format": "qeapp-packaging", "format_version": 1, "name": "con"
        });
        assert!(validate_packaging(&config).is_err());
        let config = serde_json::json!({
            "format": "qeapp-packaging", "format_version": 1, "name": "good-name"
        });
        assert_eq!(validate_packaging(&config).unwrap(), "good-name");
    }
}
