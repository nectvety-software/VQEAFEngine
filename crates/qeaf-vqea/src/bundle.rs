//! Bundle assembly, reading and validation.

use std::collections::BTreeMap;
use std::fmt;
use std::fs;
use std::path::{Path, PathBuf};

use qeaf_format::manifest::{is_reverse_domain_id, is_semver, Manifest};
use qeaf_pack::sign::signatures_equal;
use qeaf_sign::{hex_lower, sha256};
use qeaf_zip::zip::{
    is_safe_name, Limits as ZipLimits, WriteOptions, ZipArchive, ZipError, ZipWriter,
};
use serde_json::{json, Value};

use crate::limits::Limits;
use crate::sign::{sign_entries, MANIFEST_NAME, SIGNATURE_NAME};

pub const FORMAT: &str = "vqea";
pub const FORMAT_VERSION: u64 = 1;
pub const CREATED_BY: &str = "VQEAFEngine vqea 1.0.0";

#[derive(Debug)]
pub enum VqeaError {
    Io { path: PathBuf, source: std::io::Error },
    Json { context: String, source: serde_json::Error },
    ManifestInvalid(String),
    UnsupportedVersion(String),
    SignatureInvalid,
    PayloadMismatch,
    FontInvalid(String),
    FontMismatch(String),
    AssetMismatch(String),
    InvalidEntry(String),
    EntryTooLarge(String),
    TooManyEntries { count: usize, limit: usize },
    BundleTooLarge { size: u64, limit: u64 },
    Zip(ZipError),
    Qeapp(String),
    PackageNotFound(PathBuf),
    ConfigInvalid(String),
    ProjectInvalid(PathBuf),
}

impl fmt::Display for VqeaError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            VqeaError::Io { path, source } => write!(f, "{}: {source}", path.display()),
            VqeaError::Json { context, source } => write!(f, "{context}: {source}"),
            VqeaError::ManifestInvalid(msg) => write!(f, "manifest invalid: {msg}"),
            VqeaError::UnsupportedVersion(v) => write!(f, "unsupported vqea version: {v}"),
            VqeaError::SignatureInvalid => f.write_str("bundle signature does not match"),
            VqeaError::PayloadMismatch => f.write_str("embedded .qeapp changed"),
            VqeaError::FontInvalid(msg) => write!(f, "font invalid: {msg}"),
            VqeaError::FontMismatch(name) => write!(f, "font mismatch: {name}"),
            VqeaError::AssetMismatch(msg) => write!(f, "asset mismatch: {msg}"),
            VqeaError::InvalidEntry(name) => write!(f, "invalid entry: {name}"),
            VqeaError::EntryTooLarge(name) => write!(f, "entry too large: {name}"),
            VqeaError::TooManyEntries { count, limit } => {
                write!(f, "{count} entries exceeds {limit}")
            }
            VqeaError::BundleTooLarge { size, limit } => {
                write!(f, "{size} bytes exceeds {limit}")
            }
            VqeaError::Zip(err) => write!(f, "{err}"),
            VqeaError::Qeapp(msg) => write!(f, "qeapp: {msg}"),
            VqeaError::PackageNotFound(path) => {
                write!(f, "package not found: {} (run `vqeaf package` first)", path.display())
            }
            VqeaError::ConfigInvalid(config) => write!(f, "invalid config: {config}"),
            VqeaError::ProjectInvalid(path) => {
                write!(f, "{} has no manifest.json", path.display())
            }
        }
    }
}

impl std::error::Error for VqeaError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            VqeaError::Io { source, .. } => Some(source),
            VqeaError::Json { source, .. } => Some(source),
            VqeaError::Zip(err) => Some(err),
            _ => None,
        }
    }
}

impl From<ZipError> for VqeaError {
    fn from(err: ZipError) -> Self {
        VqeaError::Zip(err)
    }
}

fn read(path: &Path) -> Result<Vec<u8>, VqeaError> {
    fs::read(path).map_err(|source| VqeaError::Io {
        path: path.to_path_buf(),
        source,
    })
}

fn json_error(context: &str, source: serde_json::Error) -> VqeaError {
    VqeaError::Json {
        context: context.to_string(),
        source,
    }
}

fn sha256_hex(data: &[u8]) -> String {
    hex_lower(&sha256(data))
}

fn validate_project_manifest(manifest: &Manifest) -> Result<(), VqeaError> {
    let value = manifest.value();
    let obj = value.as_object().ok_or_else(|| {
        VqeaError::ManifestInvalid("manifest root must be an object".into())
    })?;
    let required = [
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
    let missing: Vec<&str> = required
        .iter()
        .copied()
        .filter(|key| !obj.contains_key(*key))
        .collect();
    if !missing.is_empty() {
        return Err(VqeaError::ManifestInvalid(format!(
            "missing fields: {}",
            missing.join(", ")
        )));
    }
    if obj.get("format").and_then(Value::as_str) != Some("qeapp") {
        return Err(VqeaError::ManifestInvalid("format must be qeapp".into()));
    }
    if !obj
        .get("format_version")
        .map(|v| v.is_u64() || v.is_i64())
        .unwrap_or(false)
    {
        return Err(VqeaError::ManifestInvalid(
            "format_version must be an integer".into(),
        ));
    }
    let id = obj.get("id").and_then(Value::as_str).unwrap_or("");
    if !is_reverse_domain_id(id) {
        return Err(VqeaError::ManifestInvalid(
            "id must be a reverse-domain identifier".into(),
        ));
    }
    let version = obj.get("version").and_then(Value::as_str).unwrap_or("");
    if !is_semver(version) {
        return Err(VqeaError::ManifestInvalid(
            "version must be MAJOR.MINOR.PATCH".into(),
        ));
    }
    match obj.get("architecture").and_then(Value::as_array) {
        Some(arches) if !arches.is_empty() => {}
        _ => {
            return Err(VqeaError::ManifestInvalid(
                "architecture must be a non-empty list".into(),
            ))
        }
    }
    Ok(())
}

fn sanitize_stem(stem: &str) -> String {
    let mut out = String::new();
    let mut dash = false;
    for c in stem.chars() {
        if c.is_ascii_alphanumeric() || c == '_' || c == '.' || c == '-' {
            out.push(c);
            dash = false;
        } else if !dash {
            out.push('-');
            dash = true;
        }
    }
    let trimmed = out.trim_matches('-');
    if trimmed.is_empty() {
        "font".into()
    } else {
        trimmed.to_string()
    }
}

fn find_license(font_path: &Path) -> Option<PathBuf> {
    let mut dir = font_path.parent();
    while let Some(current) = dir {
        for name in ["OFL.txt", "UFL.txt", "LICENSE.txt"] {
            let candidate = current.join(name);
            if candidate.is_file() {
                return Some(candidate);
            }
        }
        dir = current.parent();
    }
    None
}

fn add_font(
    entries: &mut BTreeMap<String, Vec<u8>>,
    manifest_fonts: &mut Vec<Value>,
    font_path: &Path,
    license_names: &mut BTreeMap<PathBuf, String>,
) -> Result<(), VqeaError> {
    let source = font_path.canonicalize().map_err(|source| VqeaError::Io {
        path: font_path.to_path_buf(),
        source,
    })?;
    let extension = source
        .extension()
        .and_then(|e| e.to_str())
        .map(|e| e.to_ascii_lowercase())
        .unwrap_or_default();
    if !matches!(extension.as_str(), "ttf" | "otf") || !source.is_file() {
        return Err(VqeaError::FontInvalid(format!(
            "not a TTF/OTF font: {}",
            font_path.display()
        )));
    }
    let stem = sanitize_stem(&source.file_stem().unwrap_or_default().to_string_lossy());
    let mut arcname = format!("fonts/{stem}.{extension}");
    let mut suffix = 2;
    while entries.contains_key(&arcname) {
        arcname = format!("fonts/{stem}-{suffix}.{extension}");
        suffix += 1;
    }
    let data = read(&source)?;
    entries.insert(arcname.clone(), data.clone());
    let mut record = json!({
        "name": source.file_stem().unwrap_or_default().to_string_lossy().into_owned(),
        "path": arcname,
        "size": data.len(),
        "sha256": sha256_hex(&data),
    });
    if let Some(license) = find_license(&source) {
        let resolved = license.canonicalize().map_err(|source| VqeaError::Io {
            path: license.clone(),
            source,
        })?;
        if !license_names.contains_key(&resolved) {
            let file_name = resolved.file_name().unwrap_or_default().to_string_lossy();
            let mut license_arc = format!("fonts/licenses/{file_name}");
            if entries.contains_key(&license_arc) {
                let digest = sha256_hex(&read(&resolved)?);
                license_arc = format!("fonts/licenses/{}-{file_name}", &digest[..8]);
            }
            entries.insert(license_arc.clone(), read(&resolved)?);
            license_names.insert(resolved.clone(), license_arc);
        }
        record["license"] = json!(license_names[&resolved]);
    }
    manifest_fonts.push(record);
    Ok(())
}

#[derive(Debug, Default)]
struct TreeResult {
    count: usize,
    total: usize,
    skipped: Vec<String>,
}

fn walk_tree(
    root: &Path,
    dir: &Path,
    files: &mut Vec<PathBuf>,
    skipped: &mut Vec<String>,
) -> Result<(), VqeaError> {
    let mut items = Vec::new();
    for entry in fs::read_dir(dir).map_err(|source| VqeaError::Io {
        path: dir.to_path_buf(),
        source,
    })? {
        items.push(entry.map_err(|source| VqeaError::Io {
            path: dir.to_path_buf(),
            source,
        })?);
    }
    items.sort_by_key(|entry| entry.file_name());
    for item in items {
        let path = item.path();
        let meta = fs::symlink_metadata(&path).map_err(|source| VqeaError::Io {
            path: path.clone(),
            source,
        })?;
        if meta.file_type().is_symlink() {
            skipped.push(
                path.strip_prefix(root)
                    .unwrap_or(&path)
                    .to_string_lossy()
                    .replace('\\', "/"),
            );
        } else if meta.is_dir() {
            walk_tree(root, &path, files, skipped)?;
        } else if meta.is_file() {
            files.push(path);
        }
    }
    Ok(())
}

fn add_tree(
    entries: &mut BTreeMap<String, Vec<u8>>,
    source: &Path,
    prefix: &str,
) -> Result<TreeResult, VqeaError> {
    let root = source.canonicalize().map_err(|source_err| VqeaError::Io {
        path: source.to_path_buf(),
        source: source_err,
    })?;
    let mut files = Vec::new();
    let mut skipped = Vec::new();
    walk_tree(&root, &root, &mut files, &mut skipped)?;
    let mut result = TreeResult {
        count: 0,
        total: 0,
        skipped,
    };
    for file in files {
        let relative = file
            .strip_prefix(&root)
            .unwrap_or(&file)
            .to_string_lossy()
            .replace('\\', "/");
        let arcname = format!("{prefix}/{relative}");
        if !is_safe_name(&arcname) {
            return Err(VqeaError::InvalidEntry(arcname));
        }
        let data = read(&file)?;
        result.count += 1;
        result.total += data.len();
        entries.insert(arcname, data);
    }
    Ok(result)
}

/// Build the entry map and metadata manifest for a bundle, matching
/// `vqea.bundle_entries` in the Python SDK.
pub fn bundle_entries(
    project: &Path,
    config: &str,
    package: &Path,
    fonts: &[PathBuf],
    advanced_dir: Option<&Path>,
    library_dir: Option<&Path>,
) -> Result<(BTreeMap<String, Vec<u8>>, Value), VqeaError> {
    let manifest_path = project.join("manifest.json");
    let manifest_bytes = read(&manifest_path)?;
    let manifest_text = std::str::from_utf8(&manifest_bytes)
        .map_err(|_| VqeaError::ManifestInvalid("manifest.json is not valid UTF-8".into()))?;
    let manifest = Manifest::parse(manifest_text)
        .map_err(|err| VqeaError::ManifestInvalid(err.to_string()))?;
    validate_project_manifest(&manifest)?;

    let payload = read(package)?;
    if !payload.starts_with(b"PK") {
        return Err(VqeaError::ManifestInvalid(format!(
            "{} is not a ZIP package",
            package.display()
        )));
    }
    let package_name = package
        .file_name()
        .ok_or_else(|| VqeaError::ManifestInvalid("package has no file name".into()))?
        .to_string_lossy()
        .into_owned();
    let payload_path = format!("payload/{package_name}");
    let mut entries: BTreeMap<String, Vec<u8>> = BTreeMap::new();
    entries.insert(payload_path.clone(), payload.clone());

    let mut manifest_fonts: Vec<Value> = Vec::new();
    let mut license_names: BTreeMap<PathBuf, String> = BTreeMap::new();
    for font in fonts {
        add_font(&mut entries, &mut manifest_fonts, font, &mut license_names)?;
    }

    let mut features = vec!["signed-container".to_string()];
    if !manifest_fonts.is_empty() {
        features.push("embedded-fonts".into());
    }

    let mut advanced_count = 0usize;
    let mut advanced_bytes = 0usize;
    if let Some(dir) = advanced_dir.filter(|dir| dir.is_dir()) {
        let tree = add_tree(&mut entries, dir, "advanced")?;
        advanced_count = tree.count;
        advanced_bytes = tree.total;
        if advanced_count > 0 {
            features.push("advanced-assets".into());
        }
    }

    let mut asset_library = json!({
        "path": "assets",
        "file_count": 0,
        "size": 0,
        "roots": [],
    });
    if let Some(dir) = library_dir.filter(|dir| dir.is_dir()) {
        let tree = add_tree(&mut entries, dir, "assets")?;
        let roots: Vec<String> = {
            let mut names = Vec::new();
            for entry in fs::read_dir(dir).map_err(|source| VqeaError::Io {
                path: dir.to_path_buf(),
                source,
            })? {
                let entry = entry.map_err(|source| VqeaError::Io {
                    path: dir.to_path_buf(),
                    source,
                })?;
                if entry.path().is_dir() {
                    names.push(entry.file_name().to_string_lossy().into_owned());
                }
            }
            names.sort();
            names
        };
        asset_library = json!({
            "path": "assets",
            "file_count": tree.count,
            "size": tree.total,
            "roots": roots,
            "skipped": tree.skipped,
        });
        if tree.count > 0 {
            features.push("asset-library".into());
        }
    }

    let metainfo = json!({
        "format": FORMAT,
        "format_version": FORMAT_VERSION,
        "id": manifest.id(),
        "name": manifest.name(),
        "version": manifest.version(),
        "min_os": manifest.extra("min_os").and_then(Value::as_str),
        "architecture": manifest.architecture(),
        "abi_version": manifest.abi_version().unwrap_or(0),
        "entry": payload_path,
        "package": {
            "path": payload_path,
            "name": package_name,
            "size": payload.len(),
            "sha256": sha256_hex(&payload),
        },
        "fonts": manifest_fonts,
        "advanced": {
            "features": features,
            "asset_count": advanced_count,
            "asset_bytes": advanced_bytes,
            "source_manifest": "manifest.json",
            "config": config,
        },
        "asset_library": asset_library,
        "created_by": CREATED_BY,
    });

    entries.insert(
        MANIFEST_NAME.to_string(),
        serde_json::to_string_pretty(&metainfo)
            .map_err(|err| json_error("manifest.vqea.json", err))?
            .into_bytes(),
    );
    entries.insert(
        SIGNATURE_NAME.to_string(),
        sign_entries(&entries).into_bytes(),
    );
    Ok((entries, metainfo))
}

/// Write a bundle container. Entries are stored uncompressed: the format's
/// signature covers the uncompressed bytes, so this is fully interoperable
/// with the Python reader even though Python deflates most entries.
pub fn write_bundle(
    entries: &BTreeMap<String, Vec<u8>>,
    limits: &Limits,
) -> Result<Vec<u8>, VqeaError> {
    if entries.len() > limits.max_entries {
        return Err(VqeaError::TooManyEntries {
            count: entries.len(),
            limit: limits.max_entries,
        });
    }
    let total: u64 = entries.values().map(|data| data.len() as u64).sum();
    if total > limits.max_bundle {
        return Err(VqeaError::BundleTooLarge {
            size: total,
            limit: limits.max_bundle,
        });
    }
    let options = WriteOptions {
        dos_time: 0,
        // 2026-01-01, the ZIP_TIME used by vqea.py.
        dos_date: ((2026 - 1980) << 9) | (1 << 5) | 1,
        create_system: 0,
        external_attr: 0o644 << 16,
    };
    let mut writer = ZipWriter::new(options);
    for (name, data) in entries {
        if data.len() as u64 > limits.max_entry {
            return Err(VqeaError::EntryTooLarge(name.clone()));
        }
        if !is_safe_name(name) {
            return Err(VqeaError::InvalidEntry(name.clone()));
        }
        writer.add_stored(name, data)?;
    }
    let bytes = writer.finish()?;
    if bytes.len() as u64 > limits.max_bundle {
        return Err(VqeaError::BundleTooLarge {
            size: bytes.len() as u64,
            limit: limits.max_bundle,
        });
    }
    Ok(bytes)
}

pub fn read_bundle(
    data: &[u8],
    limits: &Limits,
) -> Result<BTreeMap<String, Vec<u8>>, VqeaError> {
    let zip_limits = ZipLimits {
        max_entries: limits.max_entries,
        max_bundle: limits.max_bundle,
        max_entry: limits.max_entry,
        max_total_uncompressed: limits.max_bundle,
    };
    let archive = ZipArchive::parse(data, &zip_limits)?;
    let mut entries = BTreeMap::new();
    for entry in archive.entries() {
        if entry.is_directory() {
            return Err(VqeaError::InvalidEntry(entry.name.clone()));
        }
        entries.insert(entry.name.clone(), archive.read(entry, &zip_limits)?);
    }
    Ok(entries)
}

#[derive(Debug, Clone)]
pub struct VqeaInfo {
    pub manifest: Value,
    pub entries: BTreeMap<String, Vec<u8>>,
    pub payload: Vec<u8>,
    pub payload_name: String,
    pub signature: String,
    pub bundle_size: u64,
}

/// Verify signature, manifest, payload hash, fonts and asset-library counts.
pub fn validate_bundle(data: &[u8], limits: &Limits) -> Result<VqeaInfo, VqeaError> {
    let entries = read_bundle(data, limits)?;
    let manifest_data = entries
        .get(MANIFEST_NAME)
        .ok_or_else(|| VqeaError::ManifestInvalid("manifest or signature is missing".into()))?;
    let signature_data = entries
        .get(SIGNATURE_NAME)
        .ok_or_else(|| VqeaError::ManifestInvalid("manifest or signature is missing".into()))?;
    let expected = sign_entries(&entries);
    let actual = String::from_utf8_lossy(signature_data);
    if !signatures_equal(&expected, &actual) {
        return Err(VqeaError::SignatureInvalid);
    }
    let manifest: Value = serde_json::from_slice(manifest_data)
        .map_err(|err| json_error("manifest.vqea.json", err))?;
    let obj = manifest
        .as_object()
        .ok_or_else(|| VqeaError::ManifestInvalid("manifest must be an object".into()))?;
    if obj.get("format").and_then(Value::as_str) != Some(FORMAT) {
        return Err(VqeaError::ManifestInvalid("format must be vqea".into()));
    }
    if obj.get("format_version").and_then(Value::as_u64) != Some(FORMAT_VERSION) {
        return Err(VqeaError::UnsupportedVersion(
            obj.get("format_version")
                .map(|v| v.to_string())
                .unwrap_or_else(|| "missing".into()),
        ));
    }
    for key in ["id", "name", "version", "entry", "package", "fonts", "advanced"] {
        if !obj.contains_key(key) {
            return Err(VqeaError::ManifestInvalid(format!("missing {key}")));
        }
    }
    let package = obj
        .get("package")
        .and_then(Value::as_object)
        .ok_or_else(|| VqeaError::ManifestInvalid("package must be an object".into()))?;
    let payload_path = package
        .get("path")
        .and_then(Value::as_str)
        .ok_or_else(|| VqeaError::ManifestInvalid("package.path is missing".into()))?
        .to_string();
    if Some(payload_path.as_str()) != obj.get("entry").and_then(Value::as_str)
        || !entries.contains_key(&payload_path)
    {
        return Err(VqeaError::ManifestInvalid(
            "entry does not name the embedded payload".into(),
        ));
    }
    let payload = entries
        .get(&payload_path)
        .expect("checked above")
        .clone();
    let payload_sha = sha256_hex(&payload);
    if package.get("size").and_then(Value::as_u64) != Some(payload.len() as u64)
        || package.get("sha256").and_then(Value::as_str) != Some(payload_sha.as_str())
    {
        return Err(VqeaError::PayloadMismatch);
    }
    let fonts = obj
        .get("fonts")
        .and_then(Value::as_array)
        .ok_or_else(|| VqeaError::ManifestInvalid("fonts must be a list".into()))?;
    if !obj.get("advanced").map(Value::is_object).unwrap_or(false) {
        return Err(VqeaError::ManifestInvalid(
            "fonts must be a list and advanced an object".into(),
        ));
    }
    for font in fonts {
        let font = font
            .as_object()
            .ok_or_else(|| VqeaError::ManifestInvalid("font record must be an object".into()))?;
        let font_path = font
            .get("path")
            .and_then(Value::as_str)
            .ok_or_else(|| VqeaError::ManifestInvalid("font path is missing".into()))?;
        match entries.get(font_path) {
            Some(data) => {
                let digest = sha256_hex(data);
                if font.get("sha256").and_then(Value::as_str) != Some(digest.as_str()) {
                    return Err(VqeaError::FontMismatch(font_path.to_string()));
                }
            }
            None => return Err(VqeaError::FontMismatch(font_path.to_string())),
        }
    }
    if let Some(library) = obj.get("asset_library") {
        let library = library.as_object().ok_or_else(|| {
            VqeaError::ManifestInvalid("asset_library must be an object".into())
        })?;
        let prefix = format!(
            "{}/",
            library
                .get("path")
                .and_then(Value::as_str)
                .unwrap_or("assets")
                .trim_end_matches('/')
        );
        let present: Vec<&String> = entries
            .keys()
            .filter(|name| name.starts_with(&prefix))
            .collect();
        if library.get("file_count").and_then(Value::as_u64) != Some(present.len() as u64) {
            return Err(VqeaError::AssetMismatch(format!(
                "manifest claims {} library files, archive holds {}",
                library
                    .get("file_count")
                    .map(|v| v.to_string())
                    .unwrap_or_else(|| "?".into()),
                present.len()
            )));
        }
        let size: usize = present.iter().map(|name| entries[*name].len()).sum();
        if library.get("size").and_then(Value::as_u64) != Some(size as u64) {
            return Err(VqeaError::AssetMismatch(
                "library byte count does not match the archive".into(),
            ));
        }
    }
    let signature = String::from_utf8_lossy(signature_data).into_owned();
    Ok(VqeaInfo {
        manifest,
        entries,
        payload,
        payload_name: payload_path.to_string(),
        signature,
        bundle_size: data.len() as u64,
    })
}

/// Extract a verified bundle. `SIGNATURE` is not written to disk.
pub fn extract_bundle(
    data: &[u8],
    output: &Path,
    limits: &Limits,
) -> Result<Vec<String>, VqeaError> {
    let info = validate_bundle(data, limits)?;
    fs::create_dir_all(output).map_err(|source| VqeaError::Io {
        path: output.to_path_buf(),
        source,
    })?;
    let mut written = Vec::new();
    for (name, data) in &info.entries {
        if name == SIGNATURE_NAME {
            continue;
        }
        if !is_safe_name(name) {
            return Err(VqeaError::InvalidEntry(name.clone()));
        }
        let destination = output.join(name);
        if let Some(parent) = destination.parent() {
            fs::create_dir_all(parent).map_err(|source| VqeaError::Io {
                path: parent.to_path_buf(),
                source,
            })?;
        }
        fs::write(&destination, data).map_err(|source| VqeaError::Io {
            path: destination.clone(),
            source,
        })?;
        written.push(name.clone());
    }
    written.sort();
    Ok(written)
}

fn package_name(project: &Path) -> Result<String, VqeaError> {
    let packaging_path = project.join("packaging").join("package.json");
    let mut name = String::new();
    if packaging_path.is_file() {
        let value: Value = serde_json::from_slice(&read(&packaging_path)?)
            .map_err(|err| json_error("packaging/package.json", err))?;
        name = value
            .get("name")
            .and_then(Value::as_str)
            .unwrap_or_default()
            .trim()
            .to_string();
    }
    if name.is_empty() {
        let base = project
            .file_name()
            .unwrap_or_default()
            .to_string_lossy()
            .to_lowercase();
        let mut cleaned = String::new();
        let mut dash = false;
        for c in base.chars() {
            if c.is_ascii_lowercase() || c.is_ascii_digit() {
                cleaned.push(c);
                dash = false;
            } else if !dash {
                cleaned.push('-');
                dash = true;
            }
        }
        name = cleaned.trim_matches('-').to_string();
        if name.is_empty() {
            name = "qeapp".into();
        }
    }
    let valid = !name.is_empty()
        && name
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || matches!(c, '_' | '.' | '-'));
    if !valid {
        return Err(VqeaError::ManifestInvalid(format!(
            "invalid output package name: {name:?}"
        )));
    }
    Ok(name)
}

pub struct BuildRequest<'a> {
    pub project: &'a Path,
    pub config: &'a str,
    pub fonts: &'a [PathBuf],
    pub advanced_dir: Option<&'a Path>,
    pub library_dir: Option<&'a Path>,
    pub output: Option<&'a Path>,
    pub limits: Limits,
}

/// Wrap an existing `.qeapp` into a `.vqea` (the compiler is not invoked here).
pub fn build_bundle(request: &BuildRequest<'_>) -> Result<(PathBuf, Value), VqeaError> {
    let project = request
        .project
        .canonicalize()
        .map_err(|source| VqeaError::Io {
            path: request.project.to_path_buf(),
            source,
        })?;
    if !project.join("manifest.json").is_file() {
        return Err(VqeaError::ProjectInvalid(project));
    }
    if request.config != "release" && request.config != "debug" {
        return Err(VqeaError::ConfigInvalid(request.config.to_string()));
    }
    let package_name = package_name(&project)?;
    let folder = if request.config == "release" { "releases" } else { "debug" };
    let package = project
        .join("build")
        .join(folder)
        .join(format!("{package_name}.qeapp"));
    if !package.is_file() {
        return Err(VqeaError::PackageNotFound(package));
    }
    let (entries, metainfo) = bundle_entries(
        &project,
        request.config,
        &package,
        request.fonts,
        request.advanced_dir,
        request.library_dir,
    )?;
    let bytes = write_bundle(&entries, &request.limits)?;
    let target = match request.output {
        Some(path) => path.to_path_buf(),
        None => project
            .join("build")
            .join(folder)
            .join(format!("{package_name}.vqea")),
    };
    if let Some(parent) = target.parent() {
        fs::create_dir_all(parent).map_err(|source| VqeaError::Io {
            path: parent.to_path_buf(),
            source,
        })?;
    }
    fs::write(&target, &bytes).map_err(|source| VqeaError::Io {
        path: target.clone(),
        source,
    })?;
    validate_bundle(&bytes, &request.limits)?;
    Ok((target, metainfo))
}

/// Best-effort port of the OS image-library discovery.
pub fn default_library_dir(engine_root: &Path) -> Option<PathBuf> {
    if let Ok(configured) = std::env::var("VQEAF_ASSET_LIBRARY") {
        let candidate = PathBuf::from(configured);
        if candidate.is_dir() {
            return Some(candidate);
        }
    }
    let mut search = Vec::new();
    for root in [engine_root, engine_root.parent().unwrap_or(engine_root)] {
        search.push(root.join("assets").join("imported"));
        search.push(root.join("assets").join("library"));
        search.push(root.join("os_assets").join("library"));
        search.push(root.join("VQEAFOS").join("assets").join("imported"));
    }
    if let Some(parent) = engine_root.parent() {
        search.push(
            parent
                .join("QeafivelsOfficial")
                .join("VQEAFOS")
                .join("assets")
                .join("imported"),
        );
    }
    let mut fallback = None;
    for candidate in search {
        if !candidate.is_dir() {
            continue;
        }
        fallback.get_or_insert_with(|| candidate.clone());
        let collections = fs::read_dir(&candidate)
            .map(|rd| rd.filter_map(Result::ok).filter(|e| e.path().is_dir()).count())
            .unwrap_or(0);
        if collections < 2 {
            continue;
        }
        let mut files = 0;
        let mut stack = vec![candidate.clone()];
        while let Some(dir) = stack.pop() {
            if let Ok(rd) = fs::read_dir(&dir) {
                for entry in rd.flatten() {
                    let path = entry.path();
                    if path.is_dir() {
                        stack.push(path);
                    } else if path.is_file() {
                        files += 1;
                    }
                }
            }
        }
        if files >= 20 {
            return Some(candidate);
        }
    }
    fallback
}

#[cfg(test)]
mod tests {
    use super::*;

    fn fixture(name: &str) -> PathBuf {
        PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("tests")
            .join("fixtures")
            .join(name)
    }

    fn golden_project() -> PathBuf {
        PathBuf::from(env!("CARGO_MANIFEST_DIR"))
            .join("..")
            .join("qeaf-pack")
            .join("tests")
            .join("fixtures")
            .join("golden-project")
    }

    fn build_golden_entries() -> BTreeMap<String, Vec<u8>> {
        let (entries, _) = bundle_entries(
            &golden_project(),
            "release",
            &fixture("golden-app.qeapp"),
            &[],
            None,
            None,
        )
        .unwrap();
        entries
    }

    #[test]
    fn manifest_and_signature_match_python() {
        let golden = read_bundle(
            &fs::read(fixture("golden.vqea")).unwrap(),
            &Limits::device(),
        )
        .unwrap();
        let ours = build_golden_entries();
        assert_eq!(
            ours[MANIFEST_NAME], golden[MANIFEST_NAME],
            "manifest bytes must match json.dumps(sort_keys=True)"
        );
        assert_eq!(ours[SIGNATURE_NAME], golden[SIGNATURE_NAME]);
    }

    #[test]
    fn reads_and_validates_python_bundle() {
        let data = fs::read(fixture("golden.vqea")).unwrap();
        let info = validate_bundle(&data, &Limits::device()).unwrap();
        assert_eq!(info.manifest["id"], "org.vqeaf.golden");
        assert_eq!(info.payload, fs::read(fixture("golden-app.qeapp")).unwrap());
        assert_eq!(info.payload_name, "payload/golden-app.qeapp");
    }

    #[test]
    fn rust_bundle_validates_and_matches_python_signature() {
        let entries = build_golden_entries();
        let bytes = write_bundle(&entries, &Limits::device()).unwrap();
        let info = validate_bundle(&bytes, &Limits::device()).unwrap();
        assert_eq!(info.payload, fs::read(fixture("golden-app.qeapp")).unwrap());
        let golden = read_bundle(&fs::read(fixture("golden.vqea")).unwrap(), &Limits::device()).unwrap();
        assert_eq!(info.signature, String::from_utf8_lossy(&golden[SIGNATURE_NAME]));
        // Same entry names and same uncompressed bytes: only the deflate
        // compression of the manifest differs from the Python writer.
        assert_eq!(
            entries.keys().collect::<Vec<_>>(),
            golden.keys().collect::<Vec<_>>()
        );
        for name in entries.keys() {
            assert_eq!(entries[name], golden[name], "{name}");
        }
    }

    #[test]
    fn extracts_python_bundle() {
        let dir = std::env::temp_dir().join(format!("vqea-extract-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        let data = fs::read(fixture("golden.vqea")).unwrap();
        let written = extract_bundle(&data, &dir, &Limits::device()).unwrap();
        assert!(written.contains(&"payload/golden-app.qeapp".to_string()));
        assert!(dir.join("payload/golden-app.qeapp").is_file());
        assert!(!dir.join(SIGNATURE_NAME).exists());
        fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn detects_tampered_payload() {
        let mut entries = build_golden_entries();
        let payload = entries
            .iter_mut()
            .find(|(name, _)| name.starts_with("payload/"))
            .map(|(_, data)| data)
            .unwrap();
        payload[0] ^= 0xFF;
        let bytes = write_bundle(&entries, &Limits::device()).unwrap();
        assert!(matches!(
            validate_bundle(&bytes, &Limits::device()),
            Err(VqeaError::SignatureInvalid)
        ));
    }

    #[test]
    fn enforces_entry_limit() {
        let entries = build_golden_entries();
        let limits = Limits {
            max_entries: 1,
            ..Limits::device()
        };
        assert!(matches!(
            write_bundle(&entries, &limits),
            Err(VqeaError::TooManyEntries { .. })
        ));
    }
}
