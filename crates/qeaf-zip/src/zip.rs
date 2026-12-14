//! Bounds-checked ZIP reader and deterministic stored writer.
//!
//! The reader accepts stored and deflated entries (the two methods the QEAF
//! product uses), rejects encrypted entries, zip-slip names, duplicates and
//! archives that exceed the caller's limits. The writer emits the exact
//! stored layout used by `qecompile.py`: DOS date 1980-01-01, no extra fields,
//! no data descriptors, central directory in insertion order.

use std::collections::BTreeSet;
use std::fmt;

use crate::crc32::crc32;
use crate::inflate::{inflate, InflateError};

const LOCAL_SIG: u32 = 0x0403_4B50;
const CENTRAL_SIG: u32 = 0x0201_4B50;
const EOCD_SIG: u32 = 0x0605_4B50;

const FLAG_ENCRYPTED: u16 = 0x0001;
const FLAG_UTF8: u16 = 0x0800;

const METHOD_STORED: u16 = 0;
const METHOD_DEFLATED: u16 = 8;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ZipError {
    EocdMissing,
    MultiDisk,
    BadEocd,
    CentralDirectoryOutOfBounds,
    BadCentralHeader,
    BadLocalHeader(String),
    LocalHeaderMismatch(String),
    DuplicateEntry(String),
    UnsafeName(String),
    NameNotUtf8,
    EncryptedEntry(String),
    UnsupportedCompression { name: String, method: u16 },
    TooManyEntries { limit: usize },
    BundleTooLarge { limit: u64, actual: u64 },
    EntryTooLarge { name: String, limit: u64, actual: u64 },
    TotalTooLarge { limit: u64, actual: u64 },
    DataOutOfBounds(String),
    SizeMismatch { name: String, expected: u32, actual: usize },
    CrcMismatch { name: String, expected: u32, actual: u32 },
    Inflate { name: String, source: InflateError },
    TooLargeForZip32,
}

impl fmt::Display for ZipError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            ZipError::EocdMissing => f.write_str("ZIP end-of-central-directory record missing"),
            ZipError::MultiDisk => f.write_str("multi-disk ZIP archives are not supported"),
            ZipError::BadEocd => f.write_str("malformed ZIP end-of-central-directory record"),
            ZipError::CentralDirectoryOutOfBounds => {
                f.write_str("ZIP central directory is outside the file")
            }
            ZipError::BadCentralHeader => f.write_str("malformed ZIP central directory entry"),
            ZipError::BadLocalHeader(name) => {
                write!(f, "{name}: malformed ZIP local header")
            }
            ZipError::LocalHeaderMismatch(name) => {
                write!(f, "{name}: local header does not match central directory")
            }
            ZipError::DuplicateEntry(name) => write!(f, "duplicate ZIP entry: {name}"),
            ZipError::UnsafeName(name) => write!(f, "unsafe ZIP entry name: {name:?}"),
            ZipError::NameNotUtf8 => f.write_str("ZIP entry name is not valid UTF-8"),
            ZipError::EncryptedEntry(name) => {
                write!(f, "encrypted ZIP entry is not supported: {name}")
            }
            ZipError::UnsupportedCompression { name, method } => {
                write!(f, "{name}: unsupported ZIP compression method {method}")
            }
            ZipError::TooManyEntries { limit } => {
                write!(f, "ZIP has too many entries (limit {limit})")
            }
            ZipError::BundleTooLarge { limit, actual } => {
                write!(f, "ZIP is {actual} bytes; limit is {limit}")
            }
            ZipError::EntryTooLarge { name, limit, actual } => {
                write!(f, "{name}: entry is {actual} bytes; limit is {limit}")
            }
            ZipError::TotalTooLarge { limit, actual } => {
                write!(f, "ZIP expands to {actual} bytes; limit is {limit}")
            }
            ZipError::DataOutOfBounds(name) => {
                write!(f, "{name}: entry data is outside the file")
            }
            ZipError::SizeMismatch {
                name,
                expected,
                actual,
            } => write!(
                f,
                "{name}: size mismatch (expected {expected}, got {actual})"
            ),
            ZipError::CrcMismatch {
                name,
                expected,
                actual,
            } => write!(
                f,
                "{name}: CRC mismatch (expected {expected:08x}, got {actual:08x})"
            ),
            ZipError::Inflate { name, source } => write!(f, "{name}: {source}"),
            ZipError::TooLargeForZip32 => {
                f.write_str("archive exceeds the 4 GiB ZIP32 limit")
            }
        }
    }
}

impl std::error::Error for ZipError {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            ZipError::Inflate { source, .. } => Some(source),
            _ => None,
        }
    }
}

/// Resource ceilings for parsing. `0` means unlimited, but callers should not
/// use that on untrusted input.
#[derive(Debug, Clone, Copy)]
pub struct Limits {
    pub max_entries: usize,
    pub max_bundle: u64,
    pub max_entry: u64,
    pub max_total_uncompressed: u64,
}

impl Limits {
    /// Numbers the QEAF OS reader is designed for.
    pub fn device() -> Self {
        Limits {
            max_entries: 96,
            max_bundle: 16 * 1024 * 1024,
            max_entry: 16 * 1024 * 1024,
            max_total_uncompressed: 256 * 1024 * 1024,
        }
    }

    /// Generous desktop ceilings for inspecting a project before installation.
    pub fn desktop() -> Self {
        Limits {
            max_entries: 100_000,
            max_bundle: 4 * 1024 * 1024 * 1024,
            max_entry: 2 * 1024 * 1024 * 1024,
            max_total_uncompressed: 8 * 1024 * 1024 * 1024,
        }
    }

    /// The zip-bomb guards that are never relaxed.
    pub fn hard() -> Self {
        Limits {
            max_entries: 1_000_000,
            max_bundle: 4 * 1024 * 1024 * 1024,
            max_entry: 2 * 1024 * 1024 * 1024,
            max_total_uncompressed: 16 * 1024 * 1024 * 1024,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ZipEntry {
    pub name: String,
    pub method: u16,
    pub flags: u16,
    pub crc32: u32,
    pub compressed_size: u32,
    pub uncompressed_size: u32,
    pub external_attr: u32,
    pub local_header_offset: u32,
    pub data_offset: usize,
}

impl ZipEntry {
    pub fn is_directory(&self) -> bool {
        self.name.ends_with('/')
    }

    pub fn compression_name(&self) -> &'static str {
        match self.method {
            METHOD_STORED => "stored",
            METHOD_DEFLATED => "deflated",
            _ => "unknown",
        }
    }
}

fn get_u16(data: &[u8], off: usize) -> u16 {
    u16::from_le_bytes([data[off], data[off + 1]])
}

fn get_u32(data: &[u8], off: usize) -> u32 {
    u32::from_le_bytes([data[off], data[off + 1], data[off + 2], data[off + 3]])
}

fn put_u16(out: &mut Vec<u8>, value: u16) {
    out.extend_from_slice(&value.to_le_bytes());
}

fn put_u32(out: &mut Vec<u8>, value: u32) {
    out.extend_from_slice(&value.to_le_bytes());
}

/// Reject absolute paths, drive letters, backslashes, NUL/control characters
/// and `.`/`..` segments. A single trailing slash (directory entry) is allowed.
pub fn is_safe_name(name: &str) -> bool {
    if name.is_empty() || name.starts_with('/') || name.contains('\\') || name.contains('\0') {
        return false;
    }
    if name.contains(':') {
        return false;
    }
    if name
        .chars()
        .any(|c| c < '\u{20}' || c == '\u{7f}')
    {
        return false;
    }
    let trimmed = name.strip_suffix('/').unwrap_or(name);
    if trimmed.is_empty() {
        return false;
    }
    trimmed
        .split('/')
        .all(|part| !part.is_empty() && part != "." && part != "..")
}

fn decode_name(raw: &[u8], flags: u16) -> Result<String, ZipError> {
    if flags & FLAG_UTF8 != 0 {
        std::str::from_utf8(raw)
            .map(str::to_string)
            .map_err(|_| ZipError::NameNotUtf8)
    } else {
        // QEAF tooling writes non-ASCII names with the UTF-8 flag. ASCII is the
        // only other encoding we accept; CP437 names would be surprising in a
        // package and are rejected rather than silently mis-decoded.
        if raw.is_ascii() {
            Ok(String::from_utf8_lossy(raw).into_owned())
        } else {
            Err(ZipError::NameNotUtf8)
        }
    }
}

pub struct ZipArchive<'a> {
    data: &'a [u8],
    entries: Vec<ZipEntry>,
    comment: Vec<u8>,
}

impl<'a> ZipArchive<'a> {
    pub fn parse(data: &'a [u8], limits: &Limits) -> Result<Self, ZipError> {
        if limits.max_bundle != 0 && data.len() as u64 > limits.max_bundle {
            return Err(ZipError::BundleTooLarge {
                limit: limits.max_bundle,
                actual: data.len() as u64,
            });
        }
        if data.len() < 22 {
            return Err(ZipError::EocdMissing);
        }
        let search_start = data.len().saturating_sub(22 + 0xFFFF);
        let mut eocd = None;
        for i in (search_start..=data.len() - 22).rev() {
            if get_u32(data, i) == EOCD_SIG {
                eocd = Some(i);
                break;
            }
        }
        let eocd = eocd.ok_or(ZipError::EocdMissing)?;
        let disk = get_u16(data, eocd + 4);
        let cd_disk = get_u16(data, eocd + 6);
        let entries_disk = get_u16(data, eocd + 8);
        let entries_total = get_u16(data, eocd + 10);
        let cd_size = get_u32(data, eocd + 12) as usize;
        let cd_offset = get_u32(data, eocd + 16) as usize;
        let comment_len = get_u16(data, eocd + 20) as usize;
        if disk != 0 || cd_disk != 0 {
            return Err(ZipError::MultiDisk);
        }
        if entries_disk != entries_total {
            return Err(ZipError::MultiDisk);
        }
        if eocd + 22 + comment_len > data.len() {
            return Err(ZipError::BadEocd);
        }
        if cd_offset.checked_add(cd_size).map(|end| end > data.len()) != Some(false) {
            return Err(ZipError::CentralDirectoryOutOfBounds);
        }
        if limits.max_entries != 0 && entries_total as usize > limits.max_entries {
            return Err(ZipError::TooManyEntries {
                limit: limits.max_entries,
            });
        }
        let comment = data[eocd + 22..eocd + 22 + comment_len].to_vec();

        let mut entries = Vec::with_capacity(entries_total as usize);
        let mut names = BTreeSet::new();
        let mut total_uncompressed: u64 = 0;
        let mut pos = cd_offset;
        for _ in 0..entries_total {
            if pos + 46 > data.len() || get_u32(data, pos) != CENTRAL_SIG {
                return Err(ZipError::BadCentralHeader);
            }
            let flags = get_u16(data, pos + 8);
            let method = get_u16(data, pos + 10);
            let crc = get_u32(data, pos + 16);
            let csize = get_u32(data, pos + 20);
            let usize_ = get_u32(data, pos + 24);
            let name_len = get_u16(data, pos + 28) as usize;
            let extra_len = get_u16(data, pos + 30) as usize;
            let comment_len = get_u16(data, pos + 32) as usize;
            let external_attr = get_u32(data, pos + 38);
            let local_offset = get_u32(data, pos + 42) as usize;
            let name_end = pos + 46 + name_len;
            if name_end + extra_len + comment_len > data.len() {
                return Err(ZipError::BadCentralHeader);
            }
            let name = decode_name(&data[pos + 46..name_end], flags)?;
            if !is_safe_name(&name) {
                return Err(ZipError::UnsafeName(name));
            }
            if !names.insert(name.clone()) {
                return Err(ZipError::DuplicateEntry(name));
            }
            if flags & FLAG_ENCRYPTED != 0 {
                return Err(ZipError::EncryptedEntry(name));
            }
            if limits.max_entry != 0 && usize_ as u64 > limits.max_entry {
                return Err(ZipError::EntryTooLarge {
                    name,
                    limit: limits.max_entry,
                    actual: usize_ as u64,
                });
            }
            total_uncompressed += usize_ as u64;
            if limits.max_total_uncompressed != 0
                && total_uncompressed > limits.max_total_uncompressed
            {
                return Err(ZipError::TotalTooLarge {
                    limit: limits.max_total_uncompressed,
                    actual: total_uncompressed,
                });
            }
            if local_offset + 30 > data.len() || get_u32(data, local_offset) != LOCAL_SIG {
                return Err(ZipError::BadLocalHeader(name));
            }
            let local_flags = get_u16(data, local_offset + 6);
            let local_method = get_u16(data, local_offset + 8);
            let local_name_len = get_u16(data, local_offset + 26) as usize;
            let local_extra_len = get_u16(data, local_offset + 28) as usize;
            if local_method != method
                || local_flags != flags
                || local_name_len != name_len
                || &data[local_offset + 30..local_offset + 30 + local_name_len]
                    != &data[pos + 46..name_end]
            {
                return Err(ZipError::LocalHeaderMismatch(name));
            }
            let data_offset = local_offset + 30 + local_name_len + local_extra_len;
            if data_offset.checked_add(csize as usize).map(|end| end > data.len()) != Some(false)
            {
                return Err(ZipError::DataOutOfBounds(name));
            }
            entries.push(ZipEntry {
                name,
                method,
                flags,
                crc32: crc,
                compressed_size: csize,
                uncompressed_size: usize_,
                external_attr,
                local_header_offset: local_offset as u32,
                data_offset,
            });
            pos = name_end + extra_len + comment_len;
        }
        Ok(ZipArchive {
            data,
            entries,
            comment,
        })
    }

    pub fn entries(&self) -> &[ZipEntry] {
        &self.entries
    }

    pub fn comment(&self) -> &[u8] {
        &self.comment
    }

    pub fn entry(&self, name: &str) -> Option<&ZipEntry> {
        self.entries.iter().find(|entry| entry.name == name)
    }

    pub fn read(&self, entry: &ZipEntry, limits: &Limits) -> Result<Vec<u8>, ZipError> {
        let compressed = &self.data[entry.data_offset..entry.data_offset + entry.compressed_size as usize];
        let out = match entry.method {
            METHOD_STORED => {
                if entry.compressed_size != entry.uncompressed_size {
                    return Err(ZipError::SizeMismatch {
                        name: entry.name.clone(),
                        expected: entry.uncompressed_size,
                        actual: entry.compressed_size as usize,
                    });
                }
                compressed.to_vec()
            }
            METHOD_DEFLATED => {
                let cap = if limits.max_entry != 0 {
                    entry.uncompressed_size.min(limits.max_entry as u32) as usize
                } else {
                    entry.uncompressed_size as usize
                };
                inflate(compressed, cap).map_err(|source| ZipError::Inflate {
                    name: entry.name.clone(),
                    source,
                })?
            }
            method => {
                return Err(ZipError::UnsupportedCompression {
                    name: entry.name.clone(),
                    method,
                })
            }
        };
        if out.len() != entry.uncompressed_size as usize {
            return Err(ZipError::SizeMismatch {
                name: entry.name.clone(),
                expected: entry.uncompressed_size,
                actual: out.len(),
            });
        }
        let actual = crc32(&out);
        if actual != entry.crc32 {
            return Err(ZipError::CrcMismatch {
                name: entry.name.clone(),
                expected: entry.crc32,
                actual,
            });
        }
        Ok(out)
    }

    pub fn read_by_name(&self, name: &str, limits: &Limits) -> Result<Option<Vec<u8>>, ZipError> {
        match self.entry(name) {
            Some(entry) => self.read(entry, limits).map(Some),
            None => Ok(None),
        }
    }
}

/// Options that control the exact bytes produced by [`ZipWriter`].
#[derive(Debug, Clone, Copy)]
pub struct WriteOptions {
    pub dos_time: u16,
    pub dos_date: u16,
    /// ZIP "version made by" host: 0 = MS-DOS/Windows, 3 = Unix.
    pub create_system: u8,
    /// External attributes stored in the central directory. Python 3.12's
    /// `ZipFile.writestr` fills 0 with `0o600 << 16`; the QEAF product is built
    /// with that interpreter, so this is the compatible default.
    pub external_attr: u32,
}

impl Default for WriteOptions {
    fn default() -> Self {
        // Matches Python 3.12 zipfile on Windows with
        // ZipInfo(name, (1980,1,1,0,0,0)).
        WriteOptions {
            dos_time: 0,
            dos_date: 0x21,
            create_system: 0,
            external_attr: 0o600 << 16,
        }
    }
}

struct CentralRecord {
    name: Vec<u8>,
    flags: u16,
    method: u16,
    dos_time: u16,
    dos_date: u16,
    crc: u32,
    compressed_size: u32,
    uncompressed_size: u32,
    local_offset: u32,
}

/// Deterministic ZIP writer. Entries are written in the order added.
pub struct ZipWriter {
    out: Vec<u8>,
    records: Vec<CentralRecord>,
    names: BTreeSet<String>,
    options: WriteOptions,
}

impl ZipWriter {
    pub fn new(options: WriteOptions) -> Self {
        ZipWriter {
            out: Vec::new(),
            records: Vec::new(),
            names: BTreeSet::new(),
            options,
        }
    }

    pub fn add_stored(&mut self, name: &str, data: &[u8]) -> Result<(), ZipError> {
        if !is_safe_name(name) || name.ends_with('/') {
            return Err(ZipError::UnsafeName(name.to_string()));
        }
        if !self.names.insert(name.to_string()) {
            return Err(ZipError::DuplicateEntry(name.to_string()));
        }
        if data.len() > u32::MAX as usize {
            return Err(ZipError::TooLargeForZip32);
        }
        let local_offset = u32::try_from(self.out.len()).map_err(|_| ZipError::TooLargeForZip32)?;
        let flags = if name.is_ascii() { 0 } else { FLAG_UTF8 };
        let name_bytes = name.as_bytes();
        let crc = crc32(data);

        put_u32(&mut self.out, LOCAL_SIG);
        put_u16(&mut self.out, 20); // version needed
        put_u16(&mut self.out, flags);
        put_u16(&mut self.out, METHOD_STORED);
        put_u16(&mut self.out, self.options.dos_time);
        put_u16(&mut self.out, self.options.dos_date);
        put_u32(&mut self.out, crc);
        put_u32(&mut self.out, data.len() as u32);
        put_u32(&mut self.out, data.len() as u32);
        put_u16(&mut self.out, name_bytes.len() as u16);
        put_u16(&mut self.out, 0); // extra
        self.out.extend_from_slice(name_bytes);
        self.out.extend_from_slice(data);

        self.records.push(CentralRecord {
            name: name_bytes.to_vec(),
            flags,
            method: METHOD_STORED,
            dos_time: self.options.dos_time,
            dos_date: self.options.dos_date,
            crc,
            compressed_size: data.len() as u32,
            uncompressed_size: data.len() as u32,
            local_offset,
        });
        Ok(())
    }

    pub fn entry_names(&self) -> impl Iterator<Item = &str> {
        self.records.iter().map(|record| {
            std::str::from_utf8(&record.name).unwrap_or("<invalid>")
        })
    }

    pub fn finish(mut self) -> Result<Vec<u8>, ZipError> {
        let cd_offset = u32::try_from(self.out.len()).map_err(|_| ZipError::TooLargeForZip32)?;
        for record in &self.records {
            put_u32(&mut self.out, CENTRAL_SIG);
            put_u16(
                &mut self.out,
                ((self.options.create_system as u16) << 8) | 20,
            );
            put_u16(&mut self.out, 20);
            put_u16(&mut self.out, record.flags);
            put_u16(&mut self.out, record.method);
            put_u16(&mut self.out, record.dos_time);
            put_u16(&mut self.out, record.dos_date);
            put_u32(&mut self.out, record.crc);
            put_u32(&mut self.out, record.compressed_size);
            put_u32(&mut self.out, record.uncompressed_size);
            put_u16(&mut self.out, record.name.len() as u16);
            put_u16(&mut self.out, 0); // extra
            put_u16(&mut self.out, 0); // comment
            put_u16(&mut self.out, 0); // disk start
            put_u16(&mut self.out, 0); // internal attributes
            put_u32(&mut self.out, self.options.external_attr);
            put_u32(&mut self.out, record.local_offset);
            self.out.extend_from_slice(&record.name);
        }
        let cd_size = u32::try_from(self.out.len())
            .map_err(|_| ZipError::TooLargeForZip32)?
            - cd_offset;
        let count = u16::try_from(self.records.len()).map_err(|_| ZipError::TooLargeForZip32)?;
        put_u32(&mut self.out, EOCD_SIG);
        put_u16(&mut self.out, 0);
        put_u16(&mut self.out, 0);
        put_u16(&mut self.out, count);
        put_u16(&mut self.out, count);
        put_u32(&mut self.out, cd_size);
        put_u32(&mut self.out, cd_offset);
        put_u16(&mut self.out, 0); // comment
        Ok(self.out)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn safe_names() {
        assert!(is_safe_name("manifest.json"));
        assert!(is_safe_name("native/x86_64/app.qen"));
        assert!(is_safe_name("dir/"));
        for bad in [
            "",
            "/abs",
            "../x",
            "a/../b",
            "a//b",
            "a\\b",
            "C:x",
            "a\0b",
        ] {
            assert!(!is_safe_name(bad), "{bad:?}");
        }
    }

    #[test]
    fn stored_round_trip() {
        let mut writer = ZipWriter::new(WriteOptions::default());
        writer.add_stored("manifest.json", b"{}").unwrap();
        writer.add_stored("native/x86_64/app.qen", b"MODULE").unwrap();
        let data = writer.finish().unwrap();
        let archive = ZipArchive::parse(&data, &Limits::desktop()).unwrap();
        assert_eq!(archive.entries().len(), 2);
        assert_eq!(
            archive.read_by_name("manifest.json", &Limits::desktop()).unwrap().unwrap(),
            b"{}"
        );
        assert_eq!(
            archive
                .read_by_name("native/x86_64/app.qen", &Limits::desktop())
                .unwrap()
                .unwrap(),
            b"MODULE"
        );
    }

    #[test]
    fn rejects_duplicate_names() {
        let mut writer = ZipWriter::new(WriteOptions::default());
        writer.add_stored("a", b"1").unwrap();
        assert!(matches!(
            writer.add_stored("a", b"2"),
            Err(ZipError::DuplicateEntry(_))
        ));
    }

    #[test]
    fn enforces_entry_limit() {
        let mut writer = ZipWriter::new(WriteOptions::default());
        for i in 0..3 {
            writer.add_stored(&format!("f{i}"), b"x").unwrap();
        }
        let data = writer.finish().unwrap();
        let limits = Limits {
            max_entries: 2,
            ..Limits::desktop()
        };
        assert!(matches!(
            ZipArchive::parse(&data, &limits),
            Err(ZipError::TooManyEntries { .. })
        ));
    }
}
