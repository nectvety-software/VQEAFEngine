//! Golden tests against streams and archives produced by Python.

use qeaf_zip::inflate::inflate;
use qeaf_zip::zip::{Limits, WriteOptions, ZipArchive, ZipError, ZipWriter};

macro_rules! check_raw {
    ($name:literal) => {{
        let packed = include_bytes!(concat!("fixtures/", $name, ".deflate"));
        let plain = include_bytes!(concat!("fixtures/", $name, ".bin"));
        let got = inflate(packed, plain.len()).unwrap();
        assert_eq!(got, plain, $name);
        // One byte less must be rejected, not silently truncated.
        assert!(inflate(packed, plain.len() - 1).is_err(), $name);
    }};
}

#[test]
fn inflates_python_zlib_streams() {
    check_raw!("hello");
    check_raw!("lorem");
    check_raw!("binary");
    check_raw!("random");
}

#[test]
fn reads_mixed_stored_and_deflated_entries() {
    let data = include_bytes!("fixtures/mixed.zip");
    let archive = ZipArchive::parse(data, &Limits::desktop()).unwrap();
    assert_eq!(archive.entries().len(), 3);
    let limits = Limits::desktop();
    assert_eq!(
        archive.read_by_name("manifest.json", &limits).unwrap().unwrap(),
        b"{\"format\":\"qeapp\"}"
    );
    assert_eq!(
        archive.read_by_name("big.txt", &limits).unwrap().unwrap(),
        b"abc".repeat(1000)
    );
    assert_eq!(
        archive.read_by_name("empty.txt", &limits).unwrap().unwrap(),
        b""
    );
}

#[test]
fn writer_matches_python_zipfile_bytes() {
    let mut writer = ZipWriter::new(WriteOptions::default());
    writer.add_stored("a.txt", b"hello").unwrap();
    writer.add_stored("b.bin", b"\x00\x01\x02\x03").unwrap();
    assert_eq!(
        writer.finish().unwrap(),
        include_bytes!("fixtures/python_stored.zip")
    );
}

#[test]
fn rejects_traversal_names() {
    let data = include_bytes!("fixtures/traversal.zip");
    assert!(matches!(
        ZipArchive::parse(data, &Limits::desktop()),
        Err(ZipError::UnsafeName(_))
    ));
}

#[test]
fn rejects_duplicate_names() {
    let data = include_bytes!("fixtures/duplicate.zip");
    assert!(matches!(
        ZipArchive::parse(data, &Limits::desktop()),
        Err(ZipError::DuplicateEntry(_))
    ));
}

#[test]
fn rejects_entry_over_limit() {
    let data = include_bytes!("fixtures/mixed.zip");
    let limits = Limits {
        max_entry: 100,
        ..Limits::desktop()
    };
    assert!(matches!(
        ZipArchive::parse(data, &limits),
        Err(ZipError::EntryTooLarge { .. })
    ));
}

#[test]
fn detects_crc_corruption() {
    let mut data = include_bytes!("fixtures/mixed.zip").to_vec();
    // Flip a byte inside the stored manifest payload, then fix nothing else.
    let pos = data
        .windows(4)
        .position(|w| w == b"{\"fo")
        .expect("manifest payload");
    data[pos + 2] ^= 0xFF;
    let archive = ZipArchive::parse(&data, &Limits::desktop()).unwrap();
    assert!(matches!(
        archive.read_by_name("manifest.json", &Limits::desktop()),
        Err(ZipError::CrcMismatch { .. })
    ));
}
