//! VQEAF Container Format v1.0 (`.qeapp` / `.vqea` / `.vqe`).
//!
//! Reads the shared container layout defined in
//! `framework/application_api/qeaf_container.h` (mirrored to LinuxViolet's
//! `tools/qeaf/include`): a fixed 64-byte little-endian header, a JSON or CBOR
//! manifest, a payload and an optional fixed 64-byte trailer, plus the legacy
//! fallback for archives written before v1.0.
//!
//! The parser is pure and zero-copy: it borrows the caller's buffer, decodes
//! every integer byte-wise, and verifies the header CRC, the payload CRC and
//! the archive SHA-256 over disjoint regions without concatenating them.
//!
//! Legacy policy follows the spec: a file without the `VQFA` magic is only
//! readable with [`ParseOptions::allow_legacy`] **and**
//! [`Sandbox::Permissive`]; otherwise it fails with `E_LEGACY_UNVERIFIED`. A
//! v1.0 container without a trailer is accepted the same way unless its
//! manifest sets `"legacy": true`.

use std::fmt;

use qeaf_sign::ed25519;
use qeaf_sign::{hex_lower, sha256, Sha256};
use serde_json::Value;

use crate::cbor;

pub const MAGIC: [u8; 4] = *b"VQFA";
pub const TRAILER_MAGIC: [u8; 4] = *b"VQFT";
pub const HEADER_SIZE: usize = 64;
pub const TRAILER_SIZE: usize = 64;
pub const FORMAT_MAJOR: u16 = 1;
pub const FORMAT_MINOR: u16 = 0;
pub const TRAILER_VERSION: u32 = 1;
pub const SPEC: &str = "vqeaf/1.0";
pub const SPEC_MAJOR: u64 = 1;
pub const MAX_MANIFEST: usize = 1024 * 1024;
pub const MAX_MANIFEST_DEPTH: usize = 32;
pub const ALIGN_STREAM: u64 = 64;
pub const ALIGN_MMAP: u64 = 4096;
pub const SHA256_SIZE: usize = 32;

/// Where an Ed25519 signature over `archive_sha256` lives inside the payload.
/// Its 64 bytes are zeroed for the digest, because a signature cannot cover
/// itself; the writer fills the slot after signing.
pub const SIGNATURE_ENTRY: &str = "signature/ed25519.sig";
pub const SIGNATURE_SCHEME: &str = "ed25519";
pub const SIGNATURE_SIZE: usize = 64;

/// A delta container carries a copy-range patch that rebuilds the target
/// package from a base package the manifest names by digest.
pub const DELTA_ENTRY: &str = "delta/patch.bin";
pub const DELTA_ALGORITHM: &str = "copy-range/1";
pub const PATCH_MAGIC: [u8; 4] = *b"VQDP";
pub const PATCH_VERSION: u32 = 1;
pub const PATCH_HEADER_SIZE: usize = 20;
pub const PATCH_OP_SIZE: usize = 17;

/// Header field offsets; identical to `QEAF_CONTAINER_HDR_*` in the C header.
pub mod header_offset {
    pub const MAGIC: usize = 0;
    pub const FORMAT_MAJOR: usize = 4;
    pub const FORMAT_MINOR: usize = 6;
    pub const TYPE_ID: usize = 8;
    pub const FLAGS: usize = 12;
    pub const HEADER_SIZE: usize = 16;
    pub const HEADER_CRC32: usize = 20;
    pub const MANIFEST_LEN: usize = 24;
    pub const MANIFEST_ENCODING: usize = 28;
    pub const PAYLOAD_OFFSET: usize = 32;
    pub const PAYLOAD_SIZE: usize = 40;
    pub const RESERVED0: usize = 48;
    pub const RESERVED1: usize = 56;
}

/// Trailer field offsets; identical to `QEAF_CONTAINER_TRL_*` in the C header.
pub mod trailer_offset {
    pub const MAGIC: usize = 0;
    pub const VERSION: usize = 4;
    pub const PAYLOAD_CRC32: usize = 8;
    pub const RESERVED0: usize = 12;
    pub const ARCHIVE_SHA256: usize = 16;
    pub const TRAILER_CRC32: usize = 48;
    pub const FLAGS: usize = 52;
    pub const RESERVED1: usize = 56;
}

pub const FLAG_HAS_TRAILER: u32 = 1 << 0;
pub const FLAG_SIGNED: u32 = 1 << 1;
pub const FLAG_DELTA: u32 = 1 << 2;
pub const FLAG_STREAM_VERIFIED: u32 = 1 << 3;
pub const FLAG_KNOWN_MASK: u32 = 0x0000_000f;

pub const ENCODING_JSON: u32 = 0;
pub const ENCODING_CBOR: u32 = 1;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
    App,
    Asset,
    Module,
}

impl Kind {
    pub fn type_id(self) -> u32 {
        match self {
            Kind::App => 1,
            Kind::Asset => 2,
            Kind::Module => 3,
        }
    }

    pub fn from_type_id(type_id: u32) -> Option<Self> {
        match type_id {
            1 => Some(Kind::App),
            2 => Some(Kind::Asset),
            3 => Some(Kind::Module),
            _ => None,
        }
    }

    pub fn as_str(self) -> &'static str {
        match self {
            Kind::App => "app",
            Kind::Asset => "asset",
            Kind::Module => "module",
        }
    }

    pub fn from_name(text: &str) -> Option<Self> {
        match text {
            "app" => Some(Kind::App),
            "asset" => Some(Kind::Asset),
            "module" => Some(Kind::Module),
            _ => None,
        }
    }

    pub fn from_extension(path: &str) -> Option<Self> {
        let lower = path.to_ascii_lowercase();
        if lower.ends_with(".qeapp") {
            Some(Kind::App)
        } else if lower.ends_with(".vqea") {
            Some(Kind::Asset)
        } else if lower.ends_with(".vqe") {
            Some(Kind::Module)
        } else {
            None
        }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Sandbox {
    Strict,
    Permissive,
}

/// How much of the container has been authenticated.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Trust {
    /// Header CRC, payload CRC and archive SHA-256 all matched the trailer.
    Verified,
    /// No trailer (or no magic at all): only per-entry hashes can be trusted.
    LegacyUnverified,
}

#[derive(Debug)]
pub enum ContainerError {
    Header(String),
    Manifest(String),
    Layout(String),
    Entry(String),
    Trailer(String),
    Integrity(String),
    Unsupported(String),
    Type(String),
    FormatMajor(String),
    SpecMajor(String),
    FeatureRequired(String),
    LegacyUnverified(String),
    Signature(String),
    Delta(String),
}

impl ContainerError {
    /// Stable identifier: the same token the C header exposes through
    /// `qeaf_container_status_name()` and the one `docs/VQEAF_CONTAINER_FORMAT.md`
    /// lists.
    pub fn code(&self) -> &'static str {
        match self {
            ContainerError::Header(_) => "E_HEADER",
            ContainerError::Manifest(_) => "E_MANIFEST",
            ContainerError::Layout(_) => "E_LAYOUT",
            ContainerError::Entry(_) => "E_ENTRY",
            ContainerError::Trailer(_) => "E_TRAILER",
            ContainerError::Integrity(_) => "E_INTEGRITY",
            ContainerError::Unsupported(_) => "E_UNSUPPORTED",
            ContainerError::Type(_) => "E_TYPE",
            ContainerError::FormatMajor(_) => "E_FORMAT_MAJOR",
            ContainerError::SpecMajor(_) => "E_SPEC_MAJOR",
            ContainerError::FeatureRequired(_) => "E_FEATURE_REQUIRED",
            ContainerError::LegacyUnverified(_) => "E_LEGACY_UNVERIFIED",
            ContainerError::Signature(_) => "E_SIGNATURE",
            ContainerError::Delta(_) => "E_DELTA",
        }
    }

    pub fn detail(&self) -> &str {
        match self {
            ContainerError::Header(text)
            | ContainerError::Manifest(text)
            | ContainerError::Layout(text)
            | ContainerError::Entry(text)
            | ContainerError::Trailer(text)
            | ContainerError::Integrity(text)
            | ContainerError::Unsupported(text)
            | ContainerError::Type(text)
            | ContainerError::FormatMajor(text)
            | ContainerError::SpecMajor(text)
            | ContainerError::FeatureRequired(text)
            | ContainerError::LegacyUnverified(text)
            | ContainerError::Signature(text)
            | ContainerError::Delta(text) => text,
        }
    }
}

impl fmt::Display for ContainerError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}: {}", self.code(), self.detail())
    }
}

impl std::error::Error for ContainerError {}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Header {
    pub format_major: u16,
    pub format_minor: u16,
    pub type_id: u32,
    pub flags: u32,
    pub header_size: u32,
    pub header_crc32: u32,
    pub manifest_len: u32,
    pub manifest_encoding: u32,
    pub payload_offset: u64,
    pub payload_size: u64,
    pub reserved0: u64,
    pub reserved1: u64,
}

impl Header {
    pub fn unpack(data: &[u8]) -> Result<Self, ContainerError> {
        if data.len() < HEADER_SIZE {
            return Err(ContainerError::Header(format!(
                "need {HEADER_SIZE} bytes for the header, got {}",
                data.len()
            )));
        }
        Ok(Header {
            format_major: u16::from_le_bytes(data[4..6].try_into().unwrap()),
            format_minor: u16::from_le_bytes(data[6..8].try_into().unwrap()),
            type_id: u32::from_le_bytes(data[8..12].try_into().unwrap()),
            flags: u32::from_le_bytes(data[12..16].try_into().unwrap()),
            header_size: u32::from_le_bytes(data[16..20].try_into().unwrap()),
            header_crc32: u32::from_le_bytes(data[20..24].try_into().unwrap()),
            manifest_len: u32::from_le_bytes(data[24..28].try_into().unwrap()),
            manifest_encoding: u32::from_le_bytes(data[28..32].try_into().unwrap()),
            payload_offset: u64::from_le_bytes(data[32..40].try_into().unwrap()),
            payload_size: u64::from_le_bytes(data[40..48].try_into().unwrap()),
            reserved0: u64::from_le_bytes(data[48..56].try_into().unwrap()),
            reserved1: u64::from_le_bytes(data[56..64].try_into().unwrap()),
        })
    }

    pub fn encode(&self) -> [u8; HEADER_SIZE] {
        let mut out = [0u8; HEADER_SIZE];
        out[..4].copy_from_slice(&MAGIC);
        out[4..6].copy_from_slice(&self.format_major.to_le_bytes());
        out[6..8].copy_from_slice(&self.format_minor.to_le_bytes());
        out[8..12].copy_from_slice(&self.type_id.to_le_bytes());
        out[12..16].copy_from_slice(&self.flags.to_le_bytes());
        out[16..20].copy_from_slice(&self.header_size.to_le_bytes());
        out[20..24].copy_from_slice(&self.header_crc32.to_le_bytes());
        out[24..28].copy_from_slice(&self.manifest_len.to_le_bytes());
        out[28..32].copy_from_slice(&self.manifest_encoding.to_le_bytes());
        out[32..40].copy_from_slice(&self.payload_offset.to_le_bytes());
        out[40..48].copy_from_slice(&self.payload_size.to_le_bytes());
        out[48..56].copy_from_slice(&self.reserved0.to_le_bytes());
        out[56..64].copy_from_slice(&self.reserved1.to_le_bytes());
        out
    }

    pub fn has_trailer(&self) -> bool {
        self.flags & FLAG_HAS_TRAILER != 0
    }

    pub fn is_signed(&self) -> bool {
        self.flags & FLAG_SIGNED != 0
    }

    pub fn kind(&self) -> Option<Kind> {
        Kind::from_type_id(self.type_id)
    }

    /// CRC32 over the 64 header bytes with `header_crc32` treated as zero.
    pub fn computed_crc32(raw: &[u8]) -> u32 {
        let mut copy = [0u8; HEADER_SIZE];
        let len = raw.len().min(HEADER_SIZE);
        copy[..len].copy_from_slice(&raw[..len]);
        copy[header_offset::HEADER_CRC32..header_offset::HEADER_CRC32 + 4].fill(0);
        crc32(&copy)
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Trailer {
    pub version: u32,
    pub payload_crc32: u32,
    pub trailer_crc32: u32,
    pub flags: u32,
    pub reserved0: u32,
    pub reserved1: u64,
    pub archive_sha256: [u8; SHA256_SIZE],
}

impl Trailer {
    pub fn unpack(data: &[u8]) -> Result<Self, ContainerError> {
        if data.len() < TRAILER_SIZE {
            return Err(ContainerError::Trailer(format!(
                "need {TRAILER_SIZE} bytes for the trailer, got {}",
                data.len()
            )));
        }
        if data[..4] != TRAILER_MAGIC {
            return Err(ContainerError::Trailer(
                "trailer does not start with VQFT".to_string(),
            ));
        }
        let mut archive_sha256 = [0u8; SHA256_SIZE];
        archive_sha256.copy_from_slice(&data[16..48]);
        Ok(Trailer {
            version: u32::from_le_bytes(data[4..8].try_into().unwrap()),
            payload_crc32: u32::from_le_bytes(data[8..12].try_into().unwrap()),
            reserved0: u32::from_le_bytes(data[12..16].try_into().unwrap()),
            archive_sha256,
            trailer_crc32: u32::from_le_bytes(data[48..52].try_into().unwrap()),
            flags: u32::from_le_bytes(data[52..56].try_into().unwrap()),
            reserved1: u64::from_le_bytes(data[56..64].try_into().unwrap()),
        })
    }

    pub fn encode(&self) -> [u8; TRAILER_SIZE] {
        let mut out = [0u8; TRAILER_SIZE];
        out[..4].copy_from_slice(&TRAILER_MAGIC);
        out[4..8].copy_from_slice(&self.version.to_le_bytes());
        out[8..12].copy_from_slice(&self.payload_crc32.to_le_bytes());
        out[12..16].copy_from_slice(&self.reserved0.to_le_bytes());
        out[16..48].copy_from_slice(&self.archive_sha256);
        out[48..52].copy_from_slice(&self.trailer_crc32.to_le_bytes());
        out[52..56].copy_from_slice(&self.flags.to_le_bytes());
        out[56..64].copy_from_slice(&self.reserved1.to_le_bytes());
        out
    }

    /// CRC32 over the 64 trailer bytes with `trailer_crc32` treated as zero.
    pub fn computed_crc32(raw: &[u8]) -> u32 {
        let mut copy = [0u8; TRAILER_SIZE];
        let len = raw.len().min(TRAILER_SIZE);
        copy[..len].copy_from_slice(&raw[..len]);
        copy[trailer_offset::TRAILER_CRC32..trailer_offset::TRAILER_CRC32 + 4].fill(0);
        crc32(&copy)
    }
}

/// An Ed25519 signature over `archive_sha256`, as declared by the manifest.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Signature {
    /// Key the signature claims; verification already proved it.
    pub public_key: [u8; ed25519::PUBLIC_KEY_SIZE],
    /// Entry that holds the 64 signature bytes inside the payload.
    pub path: String,
    pub fingerprint: Option<String>,
    pub key_id: Option<String>,
}

/// Delta metadata: what to patch and what the result must hash to.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Delta {
    pub algorithm: String,
    /// SHA-256 of the base package this patch applies to.
    pub base_sha256: [u8; SHA256_SIZE],
    /// SHA-256 the rebuilt package must have.
    pub target_sha256: [u8; SHA256_SIZE],
    pub target_size: u64,
    /// Entry that holds the patch inside the payload.
    pub path: String,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Entry {
    pub path: String,
    pub offset: u64,
    pub size: u64,
    pub sha256: Option<[u8; SHA256_SIZE]>,
    pub profile: Option<String>,
    pub variant_of: Option<String>,
    pub stream: bool,
}

impl Entry {
    pub fn end(&self) -> Option<u64> {
        self.offset.checked_add(self.size)
    }

    /// Entry bytes, or `None` when the slice does not cover the range.
    pub fn data<'a>(&self, bytes: &'a [u8]) -> Option<&'a [u8]> {
        let start = usize::try_from(self.offset).ok()?;
        let end = usize::try_from(self.end()?).ok()?;
        bytes.get(start..end)
    }
}

#[derive(Clone, Copy, Debug)]
pub struct ParseOptions {
    /// Type the caller expects from the file name; a mismatch is `E_TYPE`.
    pub expect_type: Option<Kind>,
    /// Accept files written before v1.0 (no `VQFA` magic).
    pub allow_legacy: bool,
    pub sandbox: Sandbox,
    pub max_manifest: usize,
    /// Skip the payload CRC / archive SHA-256 pass for a large file.
    pub verify_integrity: bool,
}

impl Default for ParseOptions {
    fn default() -> Self {
        ParseOptions {
            expect_type: None,
            allow_legacy: false,
            sandbox: Sandbox::Strict,
            max_manifest: MAX_MANIFEST,
            verify_integrity: true,
        }
    }
}

impl ParseOptions {
    pub fn for_extension(path: &str) -> Self {
        ParseOptions {
            expect_type: Kind::from_extension(path),
            ..ParseOptions::default()
        }
    }

    pub fn with_legacy(mut self) -> Self {
        self.allow_legacy = true;
        self.sandbox = Sandbox::Permissive;
        self
    }
}

#[derive(Debug)]
pub struct Container<'a> {
    bytes: &'a [u8],
    header: Header,
    manifest: Option<Value>,
    manifest_raw: Option<&'a [u8]>,
    entries: Vec<Entry>,
    trailer: Option<Trailer>,
    signature: Option<Signature>,
    delta: Option<Delta>,
    trust: Trust,
    legacy: bool,
}

impl<'a> Container<'a> {
    pub fn parse(bytes: &'a [u8]) -> Result<Self, ContainerError> {
        Container::parse_with(bytes, ParseOptions::default())
    }

    pub fn parse_with(bytes: &'a [u8], options: ParseOptions) -> Result<Self, ContainerError> {
        let has_magic = bytes.len() >= MAGIC.len() && bytes[..MAGIC.len()] == MAGIC;
        if !has_magic {
            return Container::legacy(bytes, options);
        }
        if bytes.len() < HEADER_SIZE {
            return Err(ContainerError::Header(format!(
                "VQFA file is {} bytes, shorter than the {HEADER_SIZE}-byte header",
                bytes.len()
            )));
        }

        let header = Header::unpack(bytes)?;
        if header.header_size as usize != HEADER_SIZE {
            return Err(ContainerError::Header(format!(
                "header_size is {}, expected {HEADER_SIZE}",
                header.header_size
            )));
        }
        if header.header_crc32 != Header::computed_crc32(&bytes[..HEADER_SIZE]) {
            return Err(ContainerError::Header("header CRC32 mismatch".to_string()));
        }
        if header.format_major != FORMAT_MAJOR {
            return Err(ContainerError::FormatMajor(format!(
                "format_major is {}, this reader understands {FORMAT_MAJOR}",
                header.format_major
            )));
        }
        let kind = match header.kind() {
            Some(kind) => kind,
            None => {
                return Err(ContainerError::Unsupported(format!(
                    "unknown type_id {}",
                    header.type_id
                )))
            }
        };
        if let Some(expected) = options.expect_type {
            if expected != kind {
                return Err(ContainerError::Type(format!(
                    "container is a {}, expected a {} for this name",
                    kind.as_str(),
                    expected.as_str()
                )));
            }
        }

        let manifest_len = header.manifest_len as usize;
        if manifest_len == 0 {
            return Err(ContainerError::Manifest("manifest_len is 0".to_string()));
        }
        if manifest_len > options.max_manifest {
            return Err(ContainerError::Manifest(format!(
                "manifest_len {manifest_len} exceeds the {} byte limit",
                options.max_manifest
            )));
        }
        if header.manifest_encoding != ENCODING_JSON && header.manifest_encoding != ENCODING_CBOR {
            return Err(ContainerError::Unsupported(format!(
                "unknown manifest_encoding {}",
                header.manifest_encoding
            )));
        }
        let manifest_end = HEADER_SIZE
            .checked_add(manifest_len)
            .filter(|end| *end <= bytes.len())
            .ok_or_else(|| {
                ContainerError::Manifest(format!(
                    "manifest_len {manifest_len} runs past the end of the {} byte file",
                    bytes.len()
                ))
            })?;

        if header.payload_offset < manifest_end as u64 {
            return Err(ContainerError::Layout(format!(
                "payload_offset {} overlaps the manifest that ends at {}",
                header.payload_offset, manifest_end
            )));
        }
        if header.payload_offset % ALIGN_STREAM != 0 {
            return Err(ContainerError::Layout(format!(
                "payload_offset {} is not a multiple of {ALIGN_STREAM}",
                header.payload_offset
            )));
        }
        let payload_end = header
            .payload_offset
            .checked_add(header.payload_size)
            .filter(|end| *end <= bytes.len() as u64)
            .ok_or_else(|| {
                ContainerError::Layout(format!(
                    "payload {}..{} does not fit the {} byte file",
                    header.payload_offset,
                    header.payload_offset.saturating_add(header.payload_size),
                    bytes.len()
                ))
            })?;
        let payload_start = header.payload_offset as usize;
        let payload_slice = &bytes[payload_start..payload_end as usize];

        // A signed container names its signature slot in the manifest, and that
        // slot is excluded from the archive digest — so the manifest is decoded
        // first there. Unsigned containers keep the original order, where the
        // digest is checked before any manifest parsing.
        let manifest_raw = &bytes[HEADER_SIZE..manifest_end];
        let mut decoded: Option<(Value, Vec<Entry>)> = None;
        if header.flags & FLAG_SIGNED != 0 {
            let manifest = decode_manifest(manifest_raw, header.manifest_encoding)?;
            check_spec(&manifest)?;
            let entries = parse_entries(&manifest, &header, manifest_end as u64)?;
            decoded = Some((manifest, entries));
        }

        let mut trailer = None;
        if header.has_trailer() {
            if bytes.len() < HEADER_SIZE + TRAILER_SIZE {
                return Err(ContainerError::Trailer(
                    "HAS_TRAILER is set but the file has no room for a trailer".to_string(),
                ));
            }
            let trailer_off = (bytes.len() - TRAILER_SIZE) as u64;
            if payload_end != trailer_off {
                return Err(ContainerError::Trailer(format!(
                    "payload ends at {payload_end} but the trailer starts at {trailer_off}"
                )));
            }
            let raw = &bytes[trailer_off as usize..];
            let unpacked = Trailer::unpack(raw)?;
            if unpacked.version != TRAILER_VERSION {
                return Err(ContainerError::Unsupported(format!(
                    "trailer_version is {}, expected {TRAILER_VERSION}",
                    unpacked.version
                )));
            }
            if unpacked.trailer_crc32 != Trailer::computed_crc32(raw) {
                return Err(ContainerError::Integrity(
                    "trailer CRC32 mismatch".to_string(),
                ));
            }
            if options.verify_integrity {
                if crc32(payload_slice) != unpacked.payload_crc32 {
                    return Err(ContainerError::Integrity(
                        "payload CRC32 mismatch".to_string(),
                    ));
                }
                let slot = decoded
                    .as_ref()
                    .and_then(|(manifest, entries)| {
                        signature_slot(manifest, entries, payload_start)
                    });
                let archive = archive_sha256_excluding(
                    &bytes[..HEADER_SIZE],
                    &bytes[HEADER_SIZE..manifest_end],
                    payload_slice,
                    slot,
                );
                if archive != unpacked.archive_sha256 {
                    return Err(ContainerError::Integrity(
                        "archive SHA-256 mismatch".to_string(),
                    ));
                }
            }
            trailer = Some(unpacked);
        }

        let (manifest, entries) = match decoded {
            Some(pair) => pair,
            None => {
                let manifest = decode_manifest(manifest_raw, header.manifest_encoding)?;
                check_spec(&manifest)?;
                let entries = parse_entries(&manifest, &header, manifest_end as u64)?;
                (manifest, entries)
            }
        };

        let signature = parse_signature(&manifest, &header, &entries, trailer.as_ref())?;
        if let (Some(declared), Some(trailer)) = (signature.as_ref(), trailer.as_ref()) {
            let slot = entries
                .iter()
                .find(|entry| entry.path == declared.path)
                .ok_or_else(|| {
                    ContainerError::Signature(format!(
                        "signature entry {} is missing from the manifest entries",
                        declared.path
                    ))
                })?;
            let raw = slot.data(bytes).unwrap_or(&[]);
            if raw.len() != SIGNATURE_SIZE {
                return Err(ContainerError::Signature(format!(
                    "{} is {} bytes, expected {SIGNATURE_SIZE}",
                    declared.path,
                    raw.len()
                )));
            }
            let mut bytes64 = [0u8; SIGNATURE_SIZE];
            bytes64.copy_from_slice(raw);
            if !ed25519::verify(&declared.public_key, &trailer.archive_sha256, &bytes64) {
                return Err(ContainerError::Signature(format!(
                    "Ed25519 signature by {} does not cover this archive",
                    declared
                        .fingerprint
                        .clone()
                        .unwrap_or_else(|| hex_lower(&declared.public_key))
                )));
            }
        }
        let delta = parse_delta(&manifest, &header, &entries)?;

        let trust = if trailer.is_some() {
            Trust::Verified
        } else {
            Trust::LegacyUnverified
        };
        if trust == Trust::LegacyUnverified {
            let declared_legacy = manifest
                .get("legacy")
                .and_then(Value::as_bool)
                .unwrap_or(false);
            if !declared_legacy && options.sandbox == Sandbox::Strict {
                return Err(ContainerError::LegacyUnverified(
                    "container has no trailer; set manifest \"legacy\": true or run sandbox=permissive"
                        .to_string(),
                ));
            }
        }

        Ok(Container {
            bytes,
            header,
            manifest: Some(manifest),
            manifest_raw: Some(manifest_raw),
            entries,
            trailer,
            signature,
            delta,
            trust,
            legacy: false,
        })
    }

    /// A pre-v1.0 archive: no header, no manifest, no trailer.
    fn legacy(bytes: &'a [u8], options: ParseOptions) -> Result<Self, ContainerError> {
        if !options.allow_legacy {
            return Err(ContainerError::Header(
                "missing VQFA magic (legacy archive; set allow_legacy to accept it)".to_string(),
            ));
        }
        if options.sandbox == Sandbox::Strict {
            return Err(ContainerError::LegacyUnverified(
                "legacy archive needs sandbox=permissive".to_string(),
            ));
        }
        Ok(Container {
            bytes,
            header: Header {
                format_major: 0,
                format_minor: 0,
                type_id: 0,
                flags: 0,
                header_size: 0,
                header_crc32: 0,
                manifest_len: 0,
                manifest_encoding: 0,
                payload_offset: 0,
                payload_size: bytes.len() as u64,
                reserved0: 0,
                reserved1: 0,
            },
            manifest: None,
            manifest_raw: None,
            entries: Vec::new(),
            trailer: None,
            signature: None,
            delta: None,
            trust: Trust::LegacyUnverified,
            legacy: true,
        })
    }

    pub fn bytes(&self) -> &'a [u8] {
        self.bytes
    }

    pub fn header(&self) -> &Header {
        &self.header
    }

    pub fn manifest(&self) -> Option<&Value> {
        self.manifest.as_ref()
    }

    pub fn manifest_raw(&self) -> Option<&'a [u8]> {
        self.manifest_raw
    }

    pub fn entries(&self) -> &[Entry] {
        &self.entries
    }

    pub fn trailer(&self) -> Option<&Trailer> {
        self.trailer.as_ref()
    }

    pub fn has_trailer(&self) -> bool {
        self.header.has_trailer()
    }

    /// `FLAG_SIGNED` is set, so a manifest signature block was verified above.
    pub fn is_signed(&self) -> bool {
        self.header.is_signed()
    }

    /// The verified signature, when the manifest declared one.
    pub fn signature(&self) -> Option<&Signature> {
        self.signature.as_ref()
    }

    /// Delta metadata, when `FLAG_DELTA` is set.
    pub fn delta(&self) -> Option<&Delta> {
        self.delta.as_ref()
    }

    pub fn is_delta(&self) -> bool {
        self.delta.is_some()
    }

    /// Rebuild the target package from `base`, then check the rebuilt digest.
    ///
    /// The base is verified against `base_sha256` before anything is copied, so
    /// a patch aimed at a different package is rejected instead of applied.
    pub fn apply_delta(&self, base: &[u8]) -> Result<Vec<u8>, ContainerError> {
        let delta = self.delta.as_ref().ok_or_else(|| {
            ContainerError::Delta("container is not a delta; nothing to apply".to_string())
        })?;
        if sha256(base) != delta.base_sha256 {
            return Err(ContainerError::Delta(format!(
                "base package hashes to {}, expected {}",
                hex_lower(&sha256(base)),
                hex_lower(&delta.base_sha256)
            )));
        }
        let patch_entry = self
            .entries
            .iter()
            .find(|entry| entry.path == delta.path)
            .ok_or_else(|| {
                ContainerError::Delta(format!("{} is not in the payload", delta.path))
            })?;
        let patch = patch_entry.data(self.bytes).ok_or_else(|| {
            ContainerError::Delta(format!("{} runs past the file", delta.path))
        })?;
        let rebuilt = apply_patch(base, patch)?;
        if rebuilt.len() as u64 != delta.target_size {
            return Err(ContainerError::Integrity(format!(
                "patch rebuilt {} bytes, the manifest declares {}",
                rebuilt.len(),
                delta.target_size
            )));
        }
        if sha256(&rebuilt) != delta.target_sha256 {
            return Err(ContainerError::Integrity(
                "rebuilt package does not match target_sha256".to_string(),
            ));
        }
        Ok(rebuilt)
    }

    pub fn trust(&self) -> Trust {
        self.trust
    }

    pub fn is_legacy(&self) -> bool {
        self.legacy
    }

    pub fn kind(&self) -> Option<Kind> {
        if self.legacy {
            None
        } else {
            self.header.kind()
        }
    }

    /// Manifest `spec`, e.g. `"vqeaf/1.0"`.
    pub fn spec(&self) -> Option<&str> {
        self.manifest.as_ref()?.get("spec")?.as_str()
    }

    /// Manifest entrypoint path.
    pub fn entry_path(&self) -> Option<&str> {
        self.manifest.as_ref()?.get("entry")?.as_str()
    }

    /// The payload region, or the whole file for a legacy archive.
    pub fn payload(&self) -> &'a [u8] {
        let start = self.header.payload_offset as usize;
        let end = start.saturating_add(self.header.payload_size as usize);
        self.bytes.get(start..end).unwrap_or(&[])
    }

    pub fn entry(&self, path: &str) -> Option<&Entry> {
        self.entries.iter().find(|entry| entry.path == path)
    }

    /// Bytes of one entry, verified against its manifest SHA-256.
    pub fn entry_data(&self, path: &str) -> Option<&'a [u8]> {
        self.entry(path)?.data(self.bytes)
    }

    /// Re-hash one entry and compare with the manifest value. Entries without
    /// a `sha256` field cannot be checked and report `false`.
    pub fn entry_matches_sha256(&self, path: &str) -> bool {
        match (self.entry(path), self.entry_data(path)) {
            (Some(entry), Some(data)) => match entry.sha256 {
                Some(expected) => sha256(data) == expected,
                None => false,
            },
            _ => false,
        }
    }
}

/// Same shape as `qen::validate`: human-readable problems, empty when valid.
pub fn validate(bytes: &[u8], options: ParseOptions) -> Vec<String> {
    match Container::parse_with(bytes, options) {
        Ok(container) => {
            let mut problems = Vec::new();
            for entry in container.entries() {
                if entry.sha256.is_none() {
                    problems.push(format!("{}: entry has no sha256", entry.path));
                } else if !container.entry_matches_sha256(&entry.path) {
                    problems.push(format!("{}: entry SHA-256 mismatch", entry.path));
                }
            }
            problems
        }
        Err(err) => vec![err.to_string()],
    }
}

/// Archive digest: header (CRC field zeroed) + manifest + payload.
pub fn archive_sha256(header: &[u8], manifest: &[u8], payload: &[u8]) -> [u8; SHA256_SIZE] {
    archive_sha256_excluding(header, manifest, payload, None)
}

/// Archive digest with a range of the payload treated as zero.
///
/// A signed container stores its 64-byte signature inside the payload, and a
/// signature cannot cover itself. The digest therefore hashes that slot as
/// zeros on both sides, so the signer and every verifier see the same message.
pub fn archive_sha256_excluding(
    header: &[u8],
    manifest: &[u8],
    payload: &[u8],
    skip: Option<(usize, usize)>,
) -> [u8; SHA256_SIZE] {
    let mut hasher = Sha256::new();
    let mut zeroed = [0u8; HEADER_SIZE];
    let len = header.len().min(HEADER_SIZE);
    zeroed[..len].copy_from_slice(&header[..len]);
    zeroed[header_offset::HEADER_CRC32..header_offset::HEADER_CRC32 + 4].fill(0);
    hasher.update(&zeroed[..len]);
    hasher.update(manifest);
    match skip {
        Some((start, length)) if start + length <= payload.len() => {
            hasher.update(&payload[..start]);
            hasher.update(&vec![0u8; length]);
            hasher.update(&payload[start + length..]);
        }
        _ => hasher.update(payload),
    }
    hasher.finish()
}

/// The (start, length) of the signature slot inside the payload, if the
/// manifest names one that resolves to a 64-byte entry.
fn signature_slot(
    manifest: &Value,
    entries: &[Entry],
    payload_start: usize,
) -> Option<(usize, usize)> {
    let path = signature_path(manifest)?;
    let entry = entries.iter().find(|entry| entry.path == path)?;
    if entry.size as usize != SIGNATURE_SIZE {
        return None;
    }
    let start = usize::try_from(entry.offset).ok()?.checked_sub(payload_start)?;
    Some((start, SIGNATURE_SIZE))
}

fn signature_path(manifest: &Value) -> Option<&str> {
    manifest
        .get("signature")
        .and_then(|block| block.get("path"))
        .and_then(Value::as_str)
        .or(Some(SIGNATURE_ENTRY))
}

fn hex_fixed(label: &str, text: &str, size: usize) -> Result<Vec<u8>, ContainerError> {
    if text.len() != size * 2 {
        return Err(ContainerError::Manifest(format!(
            "{label} must be {} hex characters, got {}",
            size * 2,
            text.len()
        )));
    }
    let mut out = Vec::with_capacity(size);
    let raw = text.as_bytes();
    for pair in raw.chunks_exact(2) {
        let hi = (pair[0] as char).to_digit(16);
        let lo = (pair[1] as char).to_digit(16);
        match (hi, lo) {
            (Some(hi), Some(lo)) => out.push((hi * 16 + lo) as u8),
            _ => {
                return Err(ContainerError::Manifest(format!(
                    "{label} is not hexadecimal"
                )))
            }
        }
    }
    Ok(out)
}

/// Read the manifest's signature block and prove `FLAG_SIGNED` agrees with it.
fn parse_signature(
    manifest: &Value,
    header: &Header,
    entries: &[Entry],
    trailer: Option<&Trailer>,
) -> Result<Option<Signature>, ContainerError> {
    let block = match manifest.get("signature") {
        Some(block) => block,
        None => {
            if header.flags & FLAG_SIGNED != 0 {
                return Err(ContainerError::Signature(
                    "FLAG_SIGNED is set but the manifest has no signature block".to_string(),
                ));
            }
            return Ok(None);
        }
    };
    let object = block.as_object().ok_or_else(|| {
        ContainerError::Manifest("manifest signature must be an object".to_string())
    })?;
    let scheme = object.get("scheme").and_then(Value::as_str).unwrap_or("");
    if scheme != SIGNATURE_SCHEME {
        return Err(ContainerError::Unsupported(format!(
            "signature scheme {scheme:?} is not {SIGNATURE_SCHEME}"
        )));
    }
    if header.flags & FLAG_SIGNED == 0 {
        return Err(ContainerError::Signature(
            "manifest declares a signature but FLAG_SIGNED is clear".to_string(),
        ));
    }
    if trailer.is_none() {
        return Err(ContainerError::Signature(
            "a signed container needs the trailer that holds archive_sha256".to_string(),
        ));
    }
    let path = signature_path(manifest)
        .unwrap_or(SIGNATURE_ENTRY)
        .to_string();
    if !entries.iter().any(|entry| entry.path == path) {
        return Err(ContainerError::Signature(format!(
            "signature entry {path} is not in the manifest entries"
        )));
    }
    let text = object
        .get("public_key")
        .and_then(Value::as_str)
        .ok_or_else(|| {
            ContainerError::Signature("signature block has no public_key".to_string())
        })?;
    let key = hex_fixed(
        "signature.public_key",
        text,
        ed25519::PUBLIC_KEY_SIZE,
    )?;
    let mut public_key = [0u8; ed25519::PUBLIC_KEY_SIZE];
    public_key.copy_from_slice(&key);
    Ok(Some(Signature {
        public_key,
        path,
        fingerprint: object
            .get("fingerprint")
            .and_then(Value::as_str)
            .map(str::to_string),
        key_id: object
            .get("key_id")
            .and_then(Value::as_str)
            .map(str::to_string),
    }))
}

/// Read the manifest's delta block and prove `FLAG_DELTA` agrees with it.
fn parse_delta(
    manifest: &Value,
    header: &Header,
    entries: &[Entry],
) -> Result<Option<Delta>, ContainerError> {
    let declared_base = manifest.get("base_sha256");
    if header.flags & FLAG_DELTA == 0 {
        if declared_base.is_some() {
            return Err(ContainerError::Delta(
                "manifest has base_sha256 but FLAG_DELTA is clear".to_string(),
            ));
        }
        return Ok(None);
    }
    let base_text = declared_base
        .and_then(Value::as_str)
        .ok_or_else(|| {
            ContainerError::Delta("FLAG_DELTA is set but base_sha256 is missing".to_string())
        })?;
    let base = hex_fixed("base_sha256", base_text, SHA256_SIZE).map_err(|err| {
        ContainerError::Delta(format!("base_sha256 is invalid: {}", err.detail()))
    })?;
    let block = manifest
        .get("delta")
        .and_then(Value::as_object)
        .ok_or_else(|| {
            ContainerError::Delta("FLAG_DELTA is set but the manifest has no delta block".to_string())
        })?;
    let algorithm = block.get("algorithm").and_then(Value::as_str).unwrap_or("");
    if algorithm != DELTA_ALGORITHM {
        return Err(ContainerError::Unsupported(format!(
            "delta algorithm {algorithm:?} is not {DELTA_ALGORITHM}"
        )));
    }
    let target_text = block
        .get("target_sha256")
        .and_then(Value::as_str)
        .ok_or_else(|| {
            ContainerError::Delta("delta block has no target_sha256".to_string())
        })?;
    let target = hex_fixed("delta.target_sha256", target_text, SHA256_SIZE).map_err(|err| {
        ContainerError::Delta(format!("target_sha256 is invalid: {}", err.detail()))
    })?;
    let target_size = block.get("target_size").and_then(Value::as_u64).ok_or_else(|| {
        ContainerError::Delta("delta block has no target_size".to_string())
    })?;
    let path = block
        .get("path")
        .and_then(Value::as_str)
        .unwrap_or(DELTA_ENTRY)
        .to_string();
    if !entries.iter().any(|entry| entry.path == path) {
        return Err(ContainerError::Delta(format!(
            "delta entry {path} is not in the manifest entries"
        )));
    }
    let mut base_sha256 = [0u8; SHA256_SIZE];
    base_sha256.copy_from_slice(&base);
    let mut target_sha256 = [0u8; SHA256_SIZE];
    target_sha256.copy_from_slice(&target);
    Ok(Some(Delta {
        algorithm: algorithm.to_string(),
        base_sha256,
        target_sha256,
        target_size,
        path,
    }))
}

/// Rebuild a package from a base and a copy-range patch.
///
/// Patch layout (little-endian): `"VQDP"`, `u32 version`, `u64 target_size`,
/// `u32 op_count`, then `op_count` operations of `u8 kind`, `u64 offset`,
/// `u64 length`, with the literal bytes appended for `kind == 1`.
pub fn apply_patch(base: &[u8], patch: &[u8]) -> Result<Vec<u8>, ContainerError> {
    if patch.len() < PATCH_HEADER_SIZE || patch[..4] != PATCH_MAGIC {
        return Err(ContainerError::Delta(
            "patch does not start with the VQDP magic".to_string(),
        ));
    }
    let version = u32::from_le_bytes(patch[4..8].try_into().unwrap());
    if version != PATCH_VERSION {
        return Err(ContainerError::Unsupported(format!(
            "patch version {version} is not {PATCH_VERSION}"
        )));
    }
    let target_size = u64::from_le_bytes(patch[8..16].try_into().unwrap());
    let count = u32::from_le_bytes(patch[16..20].try_into().unwrap());
    let limit = 1u64 << 34;
    if target_size > limit {
        return Err(ContainerError::Delta(format!(
            "patch target_size {target_size} exceeds {limit}"
        )));
    }
    let limit = target_size as usize;
    let mut out = Vec::with_capacity(limit.min(1 << 20));
    let mut pos = PATCH_HEADER_SIZE;
    for index in 0..count {
        if pos + PATCH_OP_SIZE > patch.len() {
            return Err(ContainerError::Delta(format!(
                "patch is truncated at op {index}"
            )));
        }
        let kind = patch[pos];
        let offset = u64::from_le_bytes(patch[pos + 1..pos + 9].try_into().unwrap());
        let length = u64::from_le_bytes(patch[pos + 9..pos + 17].try_into().unwrap());
        pos += PATCH_OP_SIZE;
        match kind {
            0 => {
                let start = usize::try_from(offset).map_err(|_| {
                    ContainerError::Delta(format!("copy op {index} has an offset past the base"))
                })?;
                let size = usize::try_from(length).map_err(|_| {
                    ContainerError::Delta(format!("copy op {index} has an implausible length"))
                })?;
                let end = start.checked_add(size).ok_or_else(|| {
                    ContainerError::Delta(format!("copy op {index} overflows the base"))
                })?;
                let slice = base.get(start..end).ok_or_else(|| {
                    ContainerError::Delta(format!("copy op {index} reads past the base"))
                })?;
                if out.len() + slice.len() > limit {
                    return Err(ContainerError::Delta(format!(
                        "copy op {index} overruns target_size"
                    )));
                }
                out.extend_from_slice(slice);
            }
            1 => {
                let size = usize::try_from(length).map_err(|_| {
                    ContainerError::Delta(format!("literal op {index} has an implausible length"))
                })?;
                let end = pos.checked_add(size).ok_or_else(|| {
                    ContainerError::Delta(format!("literal op {index} overflows the patch"))
                })?;
                let slice = patch.get(pos..end).ok_or_else(|| {
                    ContainerError::Delta(format!("literal op {index} is truncated"))
                })?;
                if out.len() + slice.len() > limit {
                    return Err(ContainerError::Delta(format!(
                        "literal op {index} overruns target_size"
                    )));
                }
                out.extend_from_slice(slice);
                pos = end;
            }
            other => {
                return Err(ContainerError::Delta(format!(
                    "unknown patch op {other} at index {index}"
                )))
            }
        }
    }
    if out.len() != limit {
        return Err(ContainerError::Delta(format!(
            "patch rebuilt {} bytes, the header declares {limit}",
            out.len()
        )));
    }
    Ok(out)
}

const CRC32_TABLE: [u32; 256] = {
    let mut table = [0u32; 256];
    let mut index = 0;
    while index < 256 {
        let mut crc = index as u32;
        let mut bit = 0;
        while bit < 8 {
            crc = if crc & 1 != 0 {
                (crc >> 1) ^ 0xEDB8_8320
            } else {
                crc >> 1
            };
            bit += 1;
        }
        table[index] = crc;
        index += 1;
    }
    table
};

/// CRC32, IEEE 802.3 (`0xEDB88320`): the polynomial ZIP and the container use.
pub fn crc32(data: &[u8]) -> u32 {
    let mut crc = 0xFFFF_FFFFu32;
    for &byte in data {
        crc = CRC32_TABLE[((crc ^ u32::from(byte)) & 0xFF) as usize] ^ (crc >> 8);
    }
    !crc
}

fn decode_manifest(raw: &[u8], encoding: u32) -> Result<Value, ContainerError> {
    if encoding == ENCODING_CBOR {
        return cbor::decode(raw).map_err(ContainerError::Manifest);
    }
    let text = std::str::from_utf8(raw)
        .map_err(|_| ContainerError::Manifest("manifest is not valid UTF-8".to_string()))?;
    let depth = json_depth(text)?;
    if depth > MAX_MANIFEST_DEPTH {
        return Err(ContainerError::Manifest(format!(
            "manifest nests {depth} levels, the limit is {MAX_MANIFEST_DEPTH}"
        )));
    }
    serde_json::from_str(text)
        .map_err(|err| ContainerError::Manifest(format!("invalid JSON manifest: {err}")))
}

/// Nesting depth of a JSON document, counting `{`/`[` outside strings.
fn json_depth(text: &str) -> Result<usize, ContainerError> {
    let mut depth = 0usize;
    let mut max_depth = 0usize;
    let mut in_string = false;
    let mut escaped = false;
    for byte in text.bytes() {
        if in_string {
            if escaped {
                escaped = false;
            } else if byte == b'\\' {
                escaped = true;
            } else if byte == b'"' {
                in_string = false;
            }
            continue;
        }
        match byte {
            b'"' => in_string = true,
            b'{' | b'[' => {
                depth += 1;
                max_depth = max_depth.max(depth);
            }
            b'}' | b']' => depth = depth.saturating_sub(1),
            _ => {}
        }
    }
    if in_string {
        return Err(ContainerError::Manifest(
            "manifest has an unterminated string".to_string(),
        ));
    }
    Ok(max_depth)
}

fn parse_entries(
    manifest: &Value,
    header: &Header,
    manifest_end: u64,
) -> Result<Vec<Entry>, ContainerError> {
    if let Some(kind) = manifest.get("kind").and_then(Value::as_str) {
        let declared = Kind::from_name(kind).ok_or_else(|| {
            ContainerError::Manifest(format!("manifest kind {kind:?} is not app/asset/module"))
        })?;
        if header.kind() != Some(declared) {
            return Err(ContainerError::Type(format!(
                "manifest kind {kind:?} does not match type_id {}",
                header.type_id
            )));
        }
    }

    let entries_value = match manifest.get("entries") {
        Some(Value::Array(items)) => items,
        Some(_) => {
            return Err(ContainerError::Manifest(
                "manifest entries must be an array".to_string(),
            ))
        }
        None => return Ok(Vec::new()),
    };

    let payload_start = header.payload_offset;
    let payload_end = header
        .payload_offset
        .checked_add(header.payload_size)
        .ok_or_else(|| ContainerError::Layout("payload range overflows".to_string()))?;

    let mut entries = Vec::with_capacity(entries_value.len());
    for (index, item) in entries_value.iter().enumerate() {
        let object = item
            .as_object()
            .ok_or_else(|| ContainerError::Entry(format!("entries[{index}] is not an object")))?;
        let path = object
            .get("path")
            .and_then(Value::as_str)
            .ok_or_else(|| ContainerError::Entry(format!("entries[{index}] has no path")))?;
        validate_entry_path(path)?;
        if entries.iter().any(|entry: &Entry| entry.path == path) {
            return Err(ContainerError::Entry(format!(
                "duplicate entry path {path:?}"
            )));
        }

        let number = |key: &str| -> Result<u64, ContainerError> {
            object
                .get(key)
                .and_then(Value::as_u64)
                .ok_or_else(|| ContainerError::Entry(format!("{path}: missing {key}")))
        };
        let offset = number("offset")?;
        let size = number("size")?;
        let end = offset
            .checked_add(size)
            .ok_or_else(|| ContainerError::Entry(format!("{path}: offset + size overflows")))?;
        if offset < payload_start || offset < manifest_end || end > payload_end {
            return Err(ContainerError::Entry(format!(
                "{path}: {offset}..{end} is outside the payload {payload_start}..{payload_end}"
            )));
        }

        let sha256 = match object.get("sha256") {
            Some(Value::String(text)) => Some(parse_sha256_hex(path, text)?),
            Some(Value::Null) | None => None,
            Some(_) => {
                return Err(ContainerError::Entry(format!(
                    "{path}: sha256 must be a hex string"
                )))
            }
        };

        entries.push(Entry {
            path: path.to_string(),
            offset,
            size,
            sha256,
            profile: object
                .get("profile")
                .and_then(Value::as_str)
                .map(str::to_string),
            variant_of: object
                .get("variant_of")
                .and_then(Value::as_str)
                .map(str::to_string),
            stream: object
                .get("stream")
                .and_then(Value::as_bool)
                .unwrap_or(false),
        });
    }

    let mut sorted = entries.clone();
    sorted.sort_by_key(|entry| (entry.offset, entry.size));
    for pair in sorted.windows(2) {
        let (first, second) = (&pair[0], &pair[1]);
        if first.end().unwrap_or(u64::MAX) > second.offset {
            return Err(ContainerError::Entry(format!(
                "entries overlap: {:?} and {:?}",
                first.path, second.path
            )));
        }
    }

    Ok(entries)
}

fn validate_entry_path(path: &str) -> Result<(), ContainerError> {
    if path.is_empty() {
        return Err(ContainerError::Entry("entry path is empty".to_string()));
    }
    if path.starts_with('/') || path.starts_with('\\') {
        return Err(ContainerError::Entry(format!(
            "entry path {path:?} is absolute"
        )));
    }
    if path.contains('\\') {
        return Err(ContainerError::Entry(format!(
            "entry path {path:?} uses a backslash separator"
        )));
    }
    if path.len() > 1 && path.as_bytes()[1] == b':' {
        return Err(ContainerError::Entry(format!(
            "entry path {path:?} has a drive prefix"
        )));
    }
    if path.chars().any(|c| (c as u32) < 0x20) {
        return Err(ContainerError::Entry(format!(
            "entry path {path:?} contains a control character"
        )));
    }
    for component in path.split('/') {
        if component.is_empty() || component == "." || component == ".." {
            return Err(ContainerError::Entry(format!(
                "entry path {path:?} escapes the package"
            )));
        }
    }
    Ok(())
}

fn parse_sha256_hex(path: &str, text: &str) -> Result<[u8; SHA256_SIZE], ContainerError> {
    if text.len() != SHA256_SIZE * 2 {
        return Err(ContainerError::Entry(format!(
            "{path}: sha256 must be {} hex characters, got {}",
            SHA256_SIZE * 2,
            text.len()
        )));
    }
    let mut out = [0u8; SHA256_SIZE];
    for (index, chunk) in text.as_bytes().chunks(2).enumerate() {
        let pair = std::str::from_utf8(chunk).unwrap();
        out[index] = u8::from_str_radix(pair, 16)
            .map_err(|_| ContainerError::Entry(format!("{path}: sha256 is not hex")))?;
    }
    Ok(out)
}

/// Every manifest key the spec marks required, checked in load order.
pub fn missing_required(manifest: &Value) -> Vec<String> {
    const REQUIRED: &[&str] = &[
        "spec",
        "kind",
        "id",
        "name",
        "version",
        "min_runtime",
        "target",
        "entry",
        "entries",
    ];
    REQUIRED
        .iter()
        .filter(|key| manifest.get(**key).is_none())
        .map(|key| (*key).to_string())
        .collect()
}

/// Validate `spec` against the container's major version.
pub fn check_spec(manifest: &Value) -> Result<(), ContainerError> {
    let spec = manifest
        .get("spec")
        .and_then(Value::as_str)
        .ok_or_else(|| ContainerError::Manifest("manifest has no spec".to_string()))?;
    let major = spec
        .strip_prefix("vqeaf/")
        .and_then(|rest| rest.split('.').next())
        .and_then(|major| major.parse::<u64>().ok())
        .ok_or_else(|| ContainerError::Manifest(format!("manifest spec {spec:?} is malformed")))?;
    if major != SPEC_MAJOR {
        return Err(ContainerError::SpecMajor(format!(
            "manifest spec {spec:?} is newer than {SPEC}"
        )));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc32_matches_published_vectors() {
        assert_eq!(crc32(b""), 0);
        assert_eq!(crc32(b"123456789"), 0xCBF4_3926);
        assert_eq!(
            crc32(b"The quick brown fox jumps over the lazy dog"),
            0x414F_A339
        );
    }

    #[test]
    fn archive_sha256_matches_concatenation() {
        let header = [7u8; HEADER_SIZE];
        let manifest = br#"{"spec":"vqeaf/1.0"}"#;
        let payload = [9u8; 100];
        let mut joined = header.to_vec();
        joined[header_offset::HEADER_CRC32..header_offset::HEADER_CRC32 + 4].fill(0);
        joined.extend_from_slice(manifest);
        joined.extend_from_slice(&payload);
        assert_eq!(archive_sha256(&header, manifest, &payload), sha256(&joined));
    }

    #[test]
    fn json_depth_counts_nesting_outside_strings() {
        assert_eq!(json_depth(r#"{"a":"{{{[[["}"#).unwrap(), 1);
        assert_eq!(json_depth(r#"{"a":[{"b":[]}]}"#).unwrap(), 4);
        assert!(json_depth(r#"{"a":"unterminated}"#).is_err());
    }

    #[test]
    fn entry_paths_reject_traversal() {
        for bad in [
            "",
            "/etc/passwd",
            "..",
            "../x",
            "a/../b",
            "a//b",
            "a\\b",
            "C:/x",
            "a/.",
        ] {
            assert!(
                validate_entry_path(bad).is_err(),
                "{bad:?} should be rejected"
            );
        }
        for good in ["native/arm64/app.qen", "assets/icon.rgba", "a.b/c-d_e"] {
            assert!(
                validate_entry_path(good).is_ok(),
                "{good:?} should be accepted"
            );
        }
    }
}
