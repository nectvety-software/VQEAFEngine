//! QEAF native module (`.qen`) header, builder and validator.
//!
//! This is the Rust counterpart of `sdk/compiler/qen.py`, which remains the
//! oracle until the golden tests prove byte equality. Layout (64 bytes,
//! little-endian):
//!
//! ```text
//!  0   char[9]  magic "QEAF-QEN1"
//!  9   u8       module_version (1)
//! 10   u8       abi_version (2..=14)
//! 11   u8       arch (1 = arm64, 2 = x86_64)
//! 12   u8       flags (0)
//! 13   u16      header_size (64)
//! 15   u16      section_count (<= 16)
//! 17   u32      module_size (total bytes)
//! 21   u32      code_size
//! 25   u32      rodata_size
//! 29   u32      data_size
//! 33   u32      bss_size
//! 37   u32      entry_offset
//! 41   u32      imports_size
//! 45   u32      exports_size
//! 49   u32      payload_hash (FNV-1a 32 over payload)
//! 53   u16      min_api
//! 55   u8[9]    reserved (zero)
//! ```
//!
//! Payload layout is `code | rodata | data | imports | exports`; `.bss` is not
//! stored in the file and is zero-filled by the loader.

use std::collections::BTreeSet;
use std::fmt;

pub const MAGIC: &[u8; 9] = b"QEAF-QEN1";
pub const MODULE_VERSION: u8 = 1;
pub const HEADER_SIZE: usize = 64;
pub const MAX_MODULE_SIZE: usize = 256 * 1024 * 1024;
pub const MAX_SECTIONS: u16 = 16;

const O_MODULE_VERSION: usize = 9;
const O_ABI: usize = 10;
const O_ARCH: usize = 11;
const O_FLAGS: usize = 12;
const O_HEADER_SIZE: usize = 13;
const O_SECTION_COUNT: usize = 15;
const O_MODULE_SIZE: usize = 17;
const O_CODE: usize = 21;
const O_RODATA: usize = 25;
const O_DATA: usize = 29;
const O_BSS: usize = 33;
const O_ENTRY: usize = 37;
const O_IMPORTS: usize = 41;
const O_EXPORTS: usize = 45;
const O_HASH: usize = 49;
const O_MIN_API: usize = 53;
const O_RESERVED: usize = 55;

/// Architecture ids stored in the module header.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Arch {
    Arm64 = 1,
    X86_64 = 2,
}

impl Arch {
    pub fn id(self) -> u8 {
        self as u8
    }

    pub fn name(self) -> &'static str {
        match self {
            Arch::Arm64 => "arm64",
            Arch::X86_64 => "x86_64",
        }
    }

    pub fn from_id(id: u8) -> Option<Self> {
        match id {
            1 => Some(Arch::Arm64),
            2 => Some(Arch::X86_64),
            _ => None,
        }
    }

    pub fn from_name(name: &str) -> Option<Self> {
        match name {
            "arm64" => Some(Arch::Arm64),
            "x86_64" => Some(Arch::X86_64),
            _ => None,
        }
    }
}

impl fmt::Display for Arch {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(self.name())
    }
}

/// The API-table import name a module of each ABI revision must declare.
pub fn import_by_abi(abi: u8) -> Option<&'static str> {
    match abi {
        2 => Some("qeaf_app_api_v2"),
        3 => Some("qeaf_app_api_v3"),
        4 => Some("qeaf_app_api_v4"),
        5 => Some("qeaf_app_api_v5"),
        6 => Some("qeaf_app_api_v6"),
        7 => Some("qeaf_app_api_v7"),
        8 => Some("qeaf_app_api_v8"),
        9 => Some("qeaf_app_api_v9"),
        10 => Some("qeaf_app_api_v10"),
        11 => Some("qeaf_app_api_v11"),
        12 => Some("qeaf_app_api_v12"),
        13 => Some("qeaf_app_api_v13"),
        14 => Some("qeaf_app_api_v14"),
        _ => None,
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum QenError {
    TooShort { len: usize },
    TooLarge { len: usize },
    BadMagic,
    UnsupportedAbi(u8),
    UnsupportedArch(u8),
    MinApiMismatch { min_api: u16, abi: u8 },
    EntryOutsideCode { entry: u32, code: u32 },
    ExportOutsideCode { name: String, offset: u32, code: u32 },
    InvalidImportName(String),
    InvalidExportName(String),
    Invalid(String),
}

impl fmt::Display for QenError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            QenError::TooShort { len } => {
                write!(f, "module shorter than {HEADER_SIZE}-byte header ({len} bytes)")
            }
            QenError::TooLarge { len } => {
                write!(f, "module exceeds {MAX_MODULE_SIZE} bytes ({len} bytes)")
            }
            QenError::BadMagic => f.write_str("bad module magic"),
            QenError::UnsupportedAbi(abi) => {
                write!(f, "unsupported module abi_version: {abi}")
            }
            QenError::UnsupportedArch(arch) => {
                write!(f, "unsupported native architecture id: {arch}")
            }
            QenError::MinApiMismatch { min_api, abi } => {
                write!(f, "min_api must equal abi_version ({min_api} != {abi})")
            }
            QenError::EntryOutsideCode { entry, code } => {
                write!(f, "entry_offset {entry} outside code section ({code} bytes)")
            }
            QenError::ExportOutsideCode { name, offset, code } => {
                write!(f, "export {name} offset {offset} outside code section ({code} bytes)")
            }
            QenError::InvalidImportName(name) => {
                write!(f, "import name must be non-empty ASCII without NUL: {name:?}")
            }
            QenError::InvalidExportName(name) => {
                write!(f, "export name must be non-empty ASCII without NUL: {name:?}")
            }
            QenError::Invalid(msg) => f.write_str(msg),
        }
    }
}

impl std::error::Error for QenError {}

/// FNV-1a 32-bit, the payload checksum used by the device loader.
pub fn fnv1a32(data: &[u8]) -> u32 {
    let mut value: u32 = 0x811C_9DC5;
    for &byte in data {
        value ^= byte as u32;
        value = value.wrapping_mul(0x0100_0193);
    }
    value
}

fn get_u16(data: &[u8], off: usize) -> u16 {
    u16::from_le_bytes([data[off], data[off + 1]])
}

fn get_u32(data: &[u8], off: usize) -> u32 {
    u32::from_le_bytes([data[off], data[off + 1], data[off + 2], data[off + 3]])
}

fn put_u16(out: &mut [u8], off: usize, value: u16) {
    out[off..off + 2].copy_from_slice(&value.to_le_bytes());
}

fn put_u32(out: &mut [u8], off: usize, value: u32) {
    out[off..off + 4].copy_from_slice(&value.to_le_bytes());
}

/// The 64-byte header as raw fields. `arch` is the numeric id so a corrupt
/// module can be reported instead of rejected during parsing.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Header {
    pub module_version: u8,
    pub abi_version: u8,
    pub arch: u8,
    pub flags: u8,
    pub header_size: u16,
    pub section_count: u16,
    pub module_size: u32,
    pub code_size: u32,
    pub rodata_size: u32,
    pub data_size: u32,
    pub bss_size: u32,
    pub entry_offset: u32,
    pub imports_size: u32,
    pub exports_size: u32,
    pub payload_hash: u32,
    pub min_api: u16,
}

impl Header {
    /// Read the header fields without judging their values.
    pub fn unpack(data: &[u8]) -> Result<Self, QenError> {
        if data.len() < HEADER_SIZE {
            return Err(QenError::TooShort { len: data.len() });
        }
        Ok(Header {
            module_version: data[O_MODULE_VERSION],
            abi_version: data[O_ABI],
            arch: data[O_ARCH],
            flags: data[O_FLAGS],
            header_size: get_u16(data, O_HEADER_SIZE),
            section_count: get_u16(data, O_SECTION_COUNT),
            module_size: get_u32(data, O_MODULE_SIZE),
            code_size: get_u32(data, O_CODE),
            rodata_size: get_u32(data, O_RODATA),
            data_size: get_u32(data, O_DATA),
            bss_size: get_u32(data, O_BSS),
            entry_offset: get_u32(data, O_ENTRY),
            imports_size: get_u32(data, O_IMPORTS),
            exports_size: get_u32(data, O_EXPORTS),
            payload_hash: get_u32(data, O_HASH),
            min_api: get_u16(data, O_MIN_API),
        })
    }

    /// Strict parse for trusted callers: magic must be right.
    pub fn parse(data: &[u8]) -> Result<Self, QenError> {
        let header = Header::unpack(data)?;
        if &data[..MAGIC.len()] != MAGIC {
            return Err(QenError::BadMagic);
        }
        Ok(header)
    }

    pub fn arch_kind(&self) -> Option<Arch> {
        Arch::from_id(self.arch)
    }

    /// Serialize to the fixed 64-byte little-endian header.
    pub fn encode(&self) -> [u8; HEADER_SIZE] {
        let mut out = [0u8; HEADER_SIZE];
        out[..MAGIC.len()].copy_from_slice(MAGIC);
        out[O_MODULE_VERSION] = self.module_version;
        out[O_ABI] = self.abi_version;
        out[O_ARCH] = self.arch;
        out[O_FLAGS] = self.flags;
        put_u16(&mut out, O_HEADER_SIZE, self.header_size);
        put_u16(&mut out, O_SECTION_COUNT, self.section_count);
        put_u32(&mut out, O_MODULE_SIZE, self.module_size);
        put_u32(&mut out, O_CODE, self.code_size);
        put_u32(&mut out, O_RODATA, self.rodata_size);
        put_u32(&mut out, O_DATA, self.data_size);
        put_u32(&mut out, O_BSS, self.bss_size);
        put_u32(&mut out, O_ENTRY, self.entry_offset);
        put_u32(&mut out, O_IMPORTS, self.imports_size);
        put_u32(&mut out, O_EXPORTS, self.exports_size);
        put_u32(&mut out, O_HASH, self.payload_hash);
        put_u16(&mut out, O_MIN_API, self.min_api);
        // reserved stays zero
        out
    }
}

/// A module that passed [`validate`].
#[derive(Clone, Copy, Debug)]
pub struct Module<'a> {
    pub header: Header,
    payload: &'a [u8],
}

impl<'a> Module<'a> {
    /// Validate and borrow the module. Malformed sizes are rejected here so
    /// the section accessors can never slice out of bounds.
    pub fn parse(data: &'a [u8]) -> Result<Self, QenError> {
        let errors = validate(data, None);
        if !errors.is_empty() {
            return Err(QenError::Invalid(errors.join("; ")));
        }
        let header = Header::parse(data)?;
        Ok(Module {
            header,
            payload: &data[HEADER_SIZE..],
        })
    }

    pub fn arch(&self) -> Option<Arch> {
        self.header.arch_kind()
    }

    pub fn code(&self) -> &'a [u8] {
        self.section(0, self.header.code_size)
    }

    pub fn rodata(&self) -> &'a [u8] {
        self.section(self.header.code_size as usize, self.header.rodata_size)
    }

    pub fn data(&self) -> &'a [u8] {
        self.section(
            self.header.code_size as usize + self.header.rodata_size as usize,
            self.header.data_size,
        )
    }

    pub fn imports_raw(&self) -> &'a [u8] {
        self.section(
            self.header.code_size as usize
                + self.header.rodata_size as usize
                + self.header.data_size as usize,
            self.header.imports_size,
        )
    }

    pub fn exports_raw(&self) -> &'a [u8] {
        self.section(
            self.header.code_size as usize
                + self.header.rodata_size as usize
                + self.header.data_size as usize
                + self.header.imports_size as usize,
            self.header.exports_size,
        )
    }

    fn section(&self, offset: usize, len: u32) -> &'a [u8] {
        &self.payload[offset..offset + len as usize]
    }

    pub fn imports(&self) -> Result<Vec<&'a str>, QenError> {
        let data = self.imports_raw();
        let mut out = Vec::new();
        let mut i = 0;
        while i < data.len() {
            let j = data[i..]
                .iter()
                .position(|&b| b == 0)
                .map(|p| i + p)
                .ok_or_else(|| QenError::Invalid("imports table not NUL-terminated".into()))?;
            if j == i {
                return Err(QenError::Invalid("empty import name".into()));
            }
            let name = std::str::from_utf8(&data[i..j])
                .map_err(|_| QenError::Invalid("import name is not ASCII".into()))?;
            out.push(name);
            i = j + 1;
        }
        Ok(out)
    }

    pub fn exports(&self) -> Result<Vec<(&'a str, u32)>, QenError> {
        let data = self.exports_raw();
        let mut out = Vec::new();
        let mut i = 0;
        while i < data.len() {
            let j = data[i..]
                .iter()
                .position(|&b| b == 0)
                .map(|p| i + p)
                .ok_or_else(|| QenError::Invalid("exports table not NUL-terminated".into()))?;
            if j == i {
                return Err(QenError::Invalid("empty export name".into()));
            }
            if j + 5 > data.len() {
                return Err(QenError::Invalid("export record truncated".into()));
            }
            let name = std::str::from_utf8(&data[i..j])
                .map_err(|_| QenError::Invalid("export name is not ASCII".into()))?;
            let offset = u32::from_le_bytes([
                data[j + 1],
                data[j + 2],
                data[j + 3],
                data[j + 4],
            ]);
            out.push((name, offset));
            i = j + 5;
        }
        Ok(out)
    }
}

/// Structurally validate a module without executing it.
///
/// Returns human-readable errors; an empty vector means valid. The order and
/// wording of the checks intentionally follow `qen.validate_module` so the
/// Python oracle and this port can be compared directly.
pub fn validate(data: &[u8], expected_arch: Option<Arch>) -> Vec<String> {
    let mut errors = Vec::new();
    if data.len() < HEADER_SIZE {
        return vec![format!("module shorter than {HEADER_SIZE}-byte header")];
    }
    if data.len() > MAX_MODULE_SIZE {
        return vec![format!("module exceeds {MAX_MODULE_SIZE} bytes")];
    }
    let h = match Header::unpack(data) {
        Ok(h) => h,
        Err(_) => return vec![format!("module shorter than {HEADER_SIZE}-byte header")],
    };
    if &data[..MAGIC.len()] != MAGIC {
        errors.push("bad module magic".to_string());
    }
    if h.module_version != MODULE_VERSION {
        errors.push(format!("module_version must be {MODULE_VERSION}"));
    }
    let abi_known = (2..=14).contains(&h.abi_version);
    if !abi_known {
        errors.push("abi_version must be 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 or 14".to_string());
    }
    if abi_known && h.code_size != 0 && h.min_api != h.abi_version as u16 {
        errors.push("min_api must equal abi_version".to_string());
    }
    if abi_known && h.imports_size != 0 {
        let mut i = HEADER_SIZE + h.code_size as usize + h.rodata_size as usize
            + h.data_size as usize;
        let end = (i + h.imports_size as usize).min(data.len());
        let mut seen: BTreeSet<String> = BTreeSet::new();
        while i < end {
            match data[i..end].iter().position(|&b| b == 0) {
                Some(p) if p > 0 => {
                    let j = i + p;
                    seen.insert(String::from_utf8_lossy(&data[i..j]).into_owned());
                    i = j + 1;
                }
                _ => break,
            }
        }
        if let Some(mine) = import_by_abi(h.abi_version) {
            if !seen.contains(mine) {
                errors.push(format!(
                    "module must import {mine} for abi_version {}",
                    h.abi_version
                ));
            }
        }
        for abi in 2..=14u8 {
            if abi != h.abi_version {
                if let Some(other) = import_by_abi(abi) {
                    if seen.contains(other) {
                        errors.push(format!(
                            "module must not import {other} for abi_version {}",
                            h.abi_version
                        ));
                    }
                }
            }
        }
    }
    if h.arch_kind().is_none() {
        errors.push(format!("unknown architecture id {}", h.arch));
    }
    if h.flags != 0 {
        errors.push("flags must be zero".to_string());
    }
    if h.header_size != HEADER_SIZE as u16 {
        errors.push(format!("header_size must be {HEADER_SIZE}"));
    }
    if h.section_count > MAX_SECTIONS {
        errors.push(format!("section_count exceeds {MAX_SECTIONS}"));
    }
    if h.module_size != data.len() as u32 {
        errors.push("module_size does not match file length".to_string());
    }
    if h.module_size as usize > MAX_MODULE_SIZE {
        errors.push(format!("module_size exceeds {MAX_MODULE_SIZE} bytes"));
    }
    let payload_size = data.len() - HEADER_SIZE;
    let declared = h.code_size as u64
        + h.rodata_size as u64
        + h.data_size as u64
        + h.imports_size as u64
        + h.exports_size as u64;
    if declared > payload_size as u64 {
        errors.push("section sizes exceed module payload".to_string());
    } else {
        let imports_off =
            HEADER_SIZE + h.code_size as usize + h.rodata_size as usize + h.data_size as usize;
        let exports_off = imports_off + h.imports_size as usize;

        let mut i = imports_off;
        let end = imports_off + h.imports_size as usize;
        while i < end {
            match data[i..end].iter().position(|&b| b == 0) {
                None => {
                    errors.push("imports table not NUL-terminated".to_string());
                    break;
                }
                Some(0) => {
                    errors.push("empty import name".to_string());
                    break;
                }
                Some(p) => {
                    let j = i + p;
                    if data[i..j].iter().any(|&c| !(0x20..=0x7E).contains(&c)) {
                        errors.push("import name not printable ASCII".to_string());
                        break;
                    }
                    i = j + 1;
                }
            }
        }

        let mut i = exports_off;
        let end = exports_off + h.exports_size as usize;
        while i < end {
            match data[i..end].iter().position(|&b| b == 0) {
                None => {
                    errors.push("exports table not NUL-terminated".to_string());
                    break;
                }
                Some(0) => {
                    errors.push("empty export name".to_string());
                    break;
                }
                Some(p) => {
                    let j = i + p;
                    if j + 5 > end {
                        errors.push("export record truncated".to_string());
                        break;
                    }
                    let offset = get_u32(data, j + 1);
                    if h.code_size != 0 && offset >= h.code_size {
                        errors.push("export offset outside code section".to_string());
                    }
                    i = j + 5;
                }
            }
        }
    }
    if h.code_size != 0 && h.entry_offset >= h.code_size {
        errors.push("entry_offset outside code section".to_string());
    }
    let payload = &data[HEADER_SIZE..];
    if h.payload_hash != fnv1a32(payload) {
        errors.push("payload hash mismatch".to_string());
    }
    if data[O_RESERVED..HEADER_SIZE].iter().any(|&b| b != 0) {
        errors.push("reserved header bytes must be zero".to_string());
    }
    if let Some(expected) = expected_arch {
        if h.arch != expected.id() {
            errors.push(format!(
                "architecture mismatch: module {}, manifest {}",
                Arch::from_id(h.arch)
                    .map(|a| a.name().to_string())
                    .unwrap_or_else(|| h.arch.to_string()),
                expected.name()
            ));
        }
    }
    errors
}

fn pack_imports(names: &[&str]) -> Result<Vec<u8>, QenError> {
    let mut out = Vec::new();
    for name in names {
        if name.is_empty() || !name.is_ascii() || name.as_bytes().contains(&0) {
            return Err(QenError::InvalidImportName((*name).to_string()));
        }
        out.extend_from_slice(name.as_bytes());
        out.push(0);
    }
    Ok(out)
}

fn pack_exports(exports: &[(&str, u32)]) -> Result<Vec<u8>, QenError> {
    let mut out = Vec::new();
    for (name, offset) in exports {
        if name.is_empty() || !name.is_ascii() || name.as_bytes().contains(&0) {
            return Err(QenError::InvalidExportName((*name).to_string()));
        }
        out.extend_from_slice(name.as_bytes());
        out.push(0);
        out.extend_from_slice(&offset.to_le_bytes());
    }
    Ok(out)
}

/// Build a structurally valid module with no code.
pub fn build_stub(
    arch: Arch,
    min_api: Option<u16>,
    abi_version: Option<u8>,
) -> Result<Vec<u8>, QenError> {
    let abi = abi_version.unwrap_or(2);
    if !(2..=14).contains(&abi) {
        return Err(QenError::UnsupportedAbi(abi));
    }
    let min_api = min_api.unwrap_or(abi as u16);
    let header = Header {
        module_version: MODULE_VERSION,
        abi_version: abi,
        arch: arch.id(),
        flags: 0,
        header_size: HEADER_SIZE as u16,
        section_count: 0,
        module_size: HEADER_SIZE as u32,
        code_size: 0,
        rodata_size: 0,
        data_size: 0,
        bss_size: 0,
        entry_offset: 0,
        imports_size: 0,
        exports_size: 0,
        payload_hash: fnv1a32(&[]),
        min_api,
    };
    Ok(header.encode().to_vec())
}

/// All inputs for [`build_module`], mirroring `qen.build_module` defaults.
#[derive(Clone, Debug)]
pub struct ModuleSpec<'a> {
    pub code: &'a [u8],
    pub rodata: &'a [u8],
    pub data: &'a [u8],
    pub bss_size: u32,
    pub exports: Vec<(&'a str, u32)>,
    pub imports: Option<Vec<&'a str>>,
    pub arch: Arch,
    pub min_api: u16,
    pub abi_version: u8,
    pub entry_offset: Option<u32>,
}

impl<'a> ModuleSpec<'a> {
    pub fn new(code: &'a [u8], arch: Arch, abi_version: u8) -> Self {
        ModuleSpec {
            code,
            rodata: &[],
            data: &[],
            bss_size: 0,
            exports: Vec::new(),
            imports: None,
            arch,
            min_api: abi_version as u16,
            abi_version,
            entry_offset: None,
        }
    }

    pub fn with_rodata(mut self, rodata: &'a [u8]) -> Self {
        self.rodata = rodata;
        self
    }

    pub fn with_data(mut self, data: &'a [u8]) -> Self {
        self.data = data;
        self
    }

    pub fn with_bss(mut self, bss_size: u32) -> Self {
        self.bss_size = bss_size;
        self
    }

    pub fn with_exports(mut self, exports: &[(&'a str, u32)]) -> Self {
        self.exports = exports.to_vec();
        self
    }

    pub fn with_imports(mut self, imports: &[&'a str]) -> Self {
        self.imports = Some(imports.to_vec());
        self
    }

    pub fn with_entry_offset(mut self, entry_offset: u32) -> Self {
        self.entry_offset = Some(entry_offset);
        self
    }

    pub fn with_min_api(mut self, min_api: u16) -> Self {
        self.min_api = min_api;
        self
    }
}

/// Build a real module from linked sections.
pub fn build_module(spec: &ModuleSpec<'_>) -> Result<Vec<u8>, QenError> {
    if !(2..=14).contains(&spec.abi_version) {
        return Err(QenError::UnsupportedAbi(spec.abi_version));
    }
    if spec.min_api != spec.abi_version as u16 {
        return Err(QenError::MinApiMismatch {
            min_api: spec.min_api,
            abi: spec.abi_version,
        });
    }
    let imports: Vec<&str> = match &spec.imports {
        Some(list) => list.clone(),
        None => vec![import_by_abi(spec.abi_version).expect("known abi")],
    };
    let imports_blob = pack_imports(&imports)?;
    let exports_blob = pack_exports(&spec.exports)?;
    let entry_offset = spec.entry_offset.unwrap_or_else(|| {
        spec.exports
            .iter()
            .find(|(name, _)| *name == "create")
            .map(|(_, off)| *off)
            .unwrap_or(0)
    });
    if !spec.code.is_empty() && entry_offset as usize >= spec.code.len() {
        return Err(QenError::EntryOutsideCode {
            entry: entry_offset,
            code: spec.code.len() as u32,
        });
    }

    let mut payload = Vec::with_capacity(
        spec.code.len()
            + spec.rodata.len()
            + spec.data.len()
            + imports_blob.len()
            + exports_blob.len(),
    );
    payload.extend_from_slice(spec.code);
    payload.extend_from_slice(spec.rodata);
    payload.extend_from_slice(spec.data);
    payload.extend_from_slice(&imports_blob);
    payload.extend_from_slice(&exports_blob);

    let section_count = [spec.code, spec.rodata, spec.data, &imports_blob, &exports_blob]
        .iter()
        .filter(|s| !s.is_empty())
        .count() as u16
        + u16::from(spec.bss_size != 0);

    let header = Header {
        module_version: MODULE_VERSION,
        abi_version: spec.abi_version,
        arch: spec.arch.id(),
        flags: 0,
        header_size: HEADER_SIZE as u16,
        section_count,
        module_size: (HEADER_SIZE + payload.len()) as u32,
        code_size: spec.code.len() as u32,
        rodata_size: spec.rodata.len() as u32,
        data_size: spec.data.len() as u32,
        bss_size: spec.bss_size,
        entry_offset,
        imports_size: imports_blob.len() as u32,
        exports_size: exports_blob.len() as u32,
        payload_hash: fnv1a32(&payload),
        min_api: spec.min_api,
    };
    let mut out = header.encode().to_vec();
    out.extend_from_slice(&payload);
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn fnv1a32_known_values() {
        assert_eq!(fnv1a32(b""), 0x811C_9DC5);
        assert_eq!(fnv1a32(b"a"), 0xE40C_292C);
        assert_eq!(fnv1a32(b"foobar"), 0xBF9C_F968);
    }

    #[test]
    fn arch_names_round_trip() {
        for arch in [Arch::Arm64, Arch::X86_64] {
            assert_eq!(Arch::from_id(arch.id()), Some(arch));
            assert_eq!(Arch::from_name(arch.name()), Some(arch));
        }
        assert_eq!(Arch::from_id(0), None);
        assert_eq!(Arch::from_id(3), None);
    }

    #[test]
    fn stub_is_valid_for_every_abi() {
        for abi in 2..=14u8 {
            for arch in [Arch::Arm64, Arch::X86_64] {
                let stub = build_stub(arch, None, Some(abi)).unwrap();
                assert_eq!(stub.len(), HEADER_SIZE);
                assert!(validate(&stub, Some(arch)).is_empty(), "abi {abi} {arch}");
            }
        }
    }

    #[test]
    fn rejects_entry_outside_code() {
        let spec = ModuleSpec::new(b"\x90", Arch::X86_64, 6)
            .with_exports(&[("create", 1)]);
        assert!(matches!(
            build_module(&spec),
            Err(QenError::EntryOutsideCode { .. })
        ));
    }

    #[test]
    fn rejects_min_api_mismatch() {
        let spec = ModuleSpec::new(b"\x90", Arch::X86_64, 6).with_min_api(5);
        assert!(matches!(
            build_module(&spec),
            Err(QenError::MinApiMismatch { .. })
        ));
    }
}
