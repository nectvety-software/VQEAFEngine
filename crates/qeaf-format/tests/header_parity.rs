//! The reader's constants must equal the shared layout header's.
//!
//! `framework/application_api/qeaf_container.h` (mirrored byte-for-byte to
//! LinuxViolet's `tools/qeaf/include/`) is the one definition of the container
//! layout. Rust cannot include a C header, so this test parses the constants out
//! of it and compares them with `qeaf_format::container`, and — when the
//! LinuxViolet checkout is reachable on this machine — proves the mirror copy is
//! identical.

use std::fs;
use std::path::PathBuf;

use qeaf_format::container::{
    self, header_offset, trailer_offset, DELTA_ALGORITHM, DELTA_ENTRY, FLAG_DELTA,
    FLAG_HAS_TRAILER, FLAG_SIGNED, FLAG_STREAM_VERIFIED, FORMAT_MAJOR, FORMAT_MINOR,
    HEADER_SIZE, MAGIC, PATCH_HEADER_SIZE, PATCH_MAGIC, PATCH_OP_SIZE, PATCH_VERSION,
    SIGNATURE_ENTRY, SIGNATURE_SCHEME, SIGNATURE_SIZE, TRAILER_MAGIC, TRAILER_SIZE,
};

fn repo_root() -> PathBuf {
    PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../..")
}

fn header_text() -> String {
    let path = repo_root().join("framework/application_api/qeaf_container.h");
    fs::read_to_string(&path).unwrap_or_else(|err| panic!("read {}: {err}", path.display()))
}

/// The value of `#define NAME ...` with quotes and the `u` suffix stripped.
fn define(text: &str, name: &str) -> String {
    let needle = format!("#define {name} ");
    let line = text
        .lines()
        .find(|line| line.starts_with(&needle))
        .unwrap_or_else(|| panic!("{name} is not defined in the header"));
    line[needle.len()..]
        .trim()
        .trim_matches('"')
        .trim_end_matches('u')
        .to_string()
}

/// A `#define` value as a number, accepting a `0x` hex form and `(…)` wrapping.
fn define_u64(text: &str, name: &str) -> u64 {
    let raw = define(text, name);
    let clean = raw.replace('(', "").replace(')', "");
    let clean = clean.trim();
    if let Some(hex) = clean.strip_prefix("0x").or_else(|| clean.strip_prefix("0X")) {
        return u64::from_str_radix(hex, 16)
            .unwrap_or_else(|_| panic!("{name} is not a hex number: {raw}"));
    }
    clean
        .parse()
        .unwrap_or_else(|_| panic!("{name} is not a number: {raw}"))
}

/// The integer an `enum { NAME = value, /* comment */ }` entry holds.
fn enum_value(text: &str, name: &str) -> usize {
    let line = text
        .lines()
        .find(|line| line.trim_start().starts_with(&format!("{name} =")))
        .unwrap_or_else(|| panic!("{name} missing"));
    let raw = line.split('=').nth(1).unwrap();
    let value = raw.split(',').next().unwrap().trim();
    value
        .parse()
        .unwrap_or_else(|_| panic!("{name} is not a number: {raw}"))
}

#[test]
fn magic_and_sizes_match_the_header() {
    let header = header_text();
    assert_eq!(define(&header, "QEAF_CONTAINER_MAGIC"), "VQFA");
    assert_eq!(String::from_utf8_lossy(&MAGIC), "VQFA");
    assert_eq!(define(&header, "QEAF_CONTAINER_TRAILER_MAGIC"), "VQFT");
    assert_eq!(String::from_utf8_lossy(&TRAILER_MAGIC), "VQFT");
    assert_eq!(define_u64(&header, "QEAF_CONTAINER_HEADER_SIZE") as usize, HEADER_SIZE);
    assert_eq!(define_u64(&header, "QEAF_CONTAINER_TRAILER_SIZE") as usize, TRAILER_SIZE);
    assert_eq!(define_u64(&header, "QEAF_CONTAINER_FORMAT_MAJOR") as u16, FORMAT_MAJOR);
    assert_eq!(define_u64(&header, "QEAF_CONTAINER_FORMAT_MINOR") as u16, FORMAT_MINOR);
    assert_eq!(
        define_u64(&header, "QEAF_CONTAINER_ED25519_SIGNATURE_SIZE") as usize,
        SIGNATURE_SIZE
    );
}

#[test]
fn flags_match_the_header() {
    let header = header_text();
    // The header spells the flags as (1u << n); compare the bit positions.
    for (name, value) in [
        ("QEAF_CONTAINER_FLAG_HAS_TRAILER", FLAG_HAS_TRAILER),
        ("QEAF_CONTAINER_FLAG_SIGNED", FLAG_SIGNED),
        ("QEAF_CONTAINER_FLAG_DELTA", FLAG_DELTA),
        ("QEAF_CONTAINER_FLAG_STREAM_VERIFIED", FLAG_STREAM_VERIFIED),
    ] {
        let line = header
            .lines()
            .find(|line| line.starts_with(&format!("#define {name} ")))
            .unwrap_or_else(|| panic!("{name} missing"));
        let bit: u32 = line
            .rsplit("<< ")
            .next()
            .unwrap()
            .trim_end_matches(')')
            .trim()
            .parse()
            .unwrap();
        assert_eq!(1u32 << bit, value, "{name}");
    }
    let mask = define_u64(&header, "QEAF_CONTAINER_FLAG_KNOWN_MASK") as u32;
    assert_eq!(mask, container::FLAG_KNOWN_MASK);
    let reserved = define_u64(&header, "QEAF_CONTAINER_FLAG_RESERVED_FIRST") as u32;
    assert_eq!(reserved, 8);
}

#[test]
fn field_offsets_match_the_header() {
    let header = header_text();
    for (name, value) in [
        ("QEAF_CONTAINER_HDR_MAGIC", header_offset::MAGIC),
        ("QEAF_CONTAINER_HDR_FORMAT_MAJOR", header_offset::FORMAT_MAJOR),
        ("QEAF_CONTAINER_HDR_FORMAT_MINOR", header_offset::FORMAT_MINOR),
        ("QEAF_CONTAINER_HDR_TYPE_ID", header_offset::TYPE_ID),
        ("QEAF_CONTAINER_HDR_FLAGS", header_offset::FLAGS),
        ("QEAF_CONTAINER_HDR_HEADER_SIZE", header_offset::HEADER_SIZE),
        ("QEAF_CONTAINER_HDR_HEADER_CRC32", header_offset::HEADER_CRC32),
        ("QEAF_CONTAINER_HDR_MANIFEST_LEN", header_offset::MANIFEST_LEN),
        ("QEAF_CONTAINER_HDR_MANIFEST_ENCODING", header_offset::MANIFEST_ENCODING),
        ("QEAF_CONTAINER_HDR_PAYLOAD_OFFSET", header_offset::PAYLOAD_OFFSET),
        ("QEAF_CONTAINER_HDR_PAYLOAD_SIZE", header_offset::PAYLOAD_SIZE),
        ("QEAF_CONTAINER_HDR_RESERVED0", header_offset::RESERVED0),
        ("QEAF_CONTAINER_HDR_RESERVED1", header_offset::RESERVED1),
    ] {
        assert_eq!(enum_value(&header, name), value, "{name}");
    }
    for (name, value) in [
        ("QEAF_CONTAINER_TRL_MAGIC", trailer_offset::MAGIC),
        ("QEAF_CONTAINER_TRL_VERSION", trailer_offset::VERSION),
        ("QEAF_CONTAINER_TRL_PAYLOAD_CRC32", trailer_offset::PAYLOAD_CRC32),
        ("QEAF_CONTAINER_TRL_ARCHIVE_SHA256", trailer_offset::ARCHIVE_SHA256),
        ("QEAF_CONTAINER_TRL_TRAILER_CRC32", trailer_offset::TRAILER_CRC32),
        ("QEAF_CONTAINER_TRL_FLAGS", trailer_offset::FLAGS),
        ("QEAF_CONTAINER_TRL_RESERVED1", trailer_offset::RESERVED1),
    ] {
        assert_eq!(enum_value(&header, name), value, "{name}");
    }
}

#[test]
fn signature_and_patch_constants_match_the_header() {
    let header = header_text();
    assert_eq!(define(&header, "QEAF_CONTAINER_SIGNATURE_ENTRY"), SIGNATURE_ENTRY);
    assert_eq!(define(&header, "QEAF_CONTAINER_DELTA_ENTRY"), DELTA_ENTRY);
    assert_eq!(define(&header, "QEAF_CONTAINER_DELTA_ALGORITHM"), DELTA_ALGORITHM);
    assert_eq!(SIGNATURE_SCHEME, "ed25519");
    assert_eq!(define(&header, "QEAF_CONTAINER_PATCH_MAGIC"), "VQDP");
    assert_eq!(String::from_utf8_lossy(&PATCH_MAGIC), "VQDP");
    assert_eq!(
        define_u64(&header, "QEAF_CONTAINER_PATCH_HEADER_SIZE") as usize,
        PATCH_HEADER_SIZE
    );
    assert_eq!(define_u64(&header, "QEAF_CONTAINER_PATCH_OP_SIZE") as usize, PATCH_OP_SIZE);
    assert_eq!(define_u64(&header, "QEAF_CONTAINER_PATCH_VERSION") as u32, PATCH_VERSION);
}

#[test]
fn linuxviolet_mirror_is_byte_identical() {
    let mirror = std::env::var("QEAF_VIOLET_HEADER")
        .map(PathBuf::from)
        .unwrap_or_else(|_| PathBuf::from("/mnt/d/os-system/LinuxViolet/tools/qeaf/include/qeaf_container.h"));
    let ours = repo_root().join("framework/application_api/qeaf_container.h");
    let (Ok(mine), Ok(theirs)) = (fs::read(&ours), fs::read(&mirror)) else {
        eprintln!("skipping mirror check: {} not reachable", mirror.display());
        return;
    };
    assert_eq!(mine.len(), theirs.len(), "header sizes differ");
    assert!(mine == theirs, "LinuxViolet mirror differs from the shared header");
}
