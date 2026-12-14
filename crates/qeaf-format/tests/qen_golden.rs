//! Byte-for-byte comparison with the Python SDK (the oracle).
//!
//! Regenerate the fixtures with:
//! `python3 crates/qeaf-format/tests/generate_fixtures.py`

use qeaf_format::qen::{
    build_module, build_stub, validate, Arch, Header, Module, ModuleSpec, HEADER_SIZE,
};

const STUB_ARM64_ABI6: &[u8] = include_bytes!("fixtures/stub_arm64_abi6.qen");
const STUB_X86_64_ABI2: &[u8] = include_bytes!("fixtures/stub_x86_64_abi2.qen");
const MODULE_X86_64_ABI6: &[u8] = include_bytes!("fixtures/module_x86_64_abi6.qen");
const MODULE_ARM64_ABI5: &[u8] = include_bytes!("fixtures/module_arm64_abi5.qen");
const MODULE_X86_64_BSS: &[u8] = include_bytes!("fixtures/module_x86_64_bss_only.qen");

#[test]
fn stub_arm64_abi6_matches_python() {
    let got = build_stub(Arch::Arm64, None, Some(6)).unwrap();
    assert_eq!(got, STUB_ARM64_ABI6);
    assert!(validate(&got, Some(Arch::Arm64)).is_empty());

    let parsed = Module::parse(STUB_ARM64_ABI6).unwrap();
    assert_eq!(parsed.header.abi_version, 6);
    assert_eq!(parsed.header.min_api, 6);
    assert_eq!(parsed.arch(), Some(Arch::Arm64));
    assert_eq!(parsed.header.module_size as usize, HEADER_SIZE);
    assert!(parsed.code().is_empty());
}

#[test]
fn stub_x86_64_abi2_matches_python() {
    let got = build_stub(Arch::X86_64, None, Some(2)).unwrap();
    assert_eq!(got, STUB_X86_64_ABI2);
    assert!(validate(&got, Some(Arch::X86_64)).is_empty());
}

#[test]
fn module_x86_64_abi6_matches_python() {
    let spec = ModuleSpec::new(b"\x55\x48\x89\xe5\xc3", Arch::X86_64, 6)
        .with_rodata(b"hello")
        .with_data(b"\x01\x02\x03")
        .with_bss(16)
        .with_exports(&[("create", 0), ("start", 1)]);
    let got = build_module(&spec).unwrap();
    assert_eq!(got, MODULE_X86_64_ABI6);
    assert!(validate(&got, Some(Arch::X86_64)).is_empty());

    let parsed = Module::parse(MODULE_X86_64_ABI6).unwrap();
    assert_eq!(parsed.header.code_size, 5);
    assert_eq!(parsed.header.rodata_size, 5);
    assert_eq!(parsed.header.data_size, 3);
    assert_eq!(parsed.header.bss_size, 16);
    assert_eq!(parsed.header.entry_offset, 0);
    assert_eq!(parsed.code(), b"\x55\x48\x89\xe5\xc3");
    assert_eq!(parsed.rodata(), b"hello");
    assert_eq!(parsed.data(), b"\x01\x02\x03");
    assert_eq!(parsed.imports().unwrap(), vec!["qeaf_app_api_v6"]);
    assert_eq!(
        parsed.exports().unwrap(),
        vec![("create", 0), ("start", 1)]
    );
}

#[test]
fn module_arm64_abi5_matches_python() {
    let code = [
        0xFD, 0x7B, 0xBF, 0xA9, 0xFD, 0x03, 0x00, 0x91, 0xFD, 0x7B, 0xC1, 0xA8, 0xC0, 0x03,
        0x5F, 0xD6,
    ];
    let spec = ModuleSpec::new(&code, Arch::Arm64, 5)
        .with_rodata(b"arm")
        .with_exports(&[("create", 0)]);
    let got = build_module(&spec).unwrap();
    assert_eq!(got, MODULE_ARM64_ABI5);
    assert!(validate(&got, Some(Arch::Arm64)).is_empty());

    let parsed = Module::parse(MODULE_ARM64_ABI5).unwrap();
    assert_eq!(parsed.arch(), Some(Arch::Arm64));
    assert_eq!(parsed.header.abi_version, 5);
    assert_eq!(parsed.imports().unwrap(), vec!["qeaf_app_api_v5"]);
}

#[test]
fn bss_only_module_matches_python() {
    let spec = ModuleSpec::new(b"", Arch::X86_64, 2).with_bss(64);
    let got = build_module(&spec).unwrap();
    assert_eq!(got, MODULE_X86_64_BSS);
    assert!(validate(&got, Some(Arch::X86_64)).is_empty());

    let parsed = Module::parse(MODULE_X86_64_BSS).unwrap();
    assert_eq!(parsed.header.code_size, 0);
    assert_eq!(parsed.header.bss_size, 64);
    assert!(parsed.code().is_empty());
    assert_eq!(parsed.imports().unwrap(), vec!["qeaf_app_api_v2"]);
}

#[test]
fn header_round_trips() {
    let header = Header::parse(MODULE_X86_64_ABI6).unwrap();
    let encoded = header.encode();
    assert_eq!(&encoded[..], &MODULE_X86_64_ABI6[..HEADER_SIZE]);
}

#[test]
fn detects_truncated_and_bad_magic() {
    let errors = validate(&STUB_ARM64_ABI6[..10], None);
    assert_eq!(errors, vec!["module shorter than 64-byte header"]);

    let mut bad = STUB_ARM64_ABI6.to_vec();
    bad[0] = b'X';
    assert!(validate(&bad, None).iter().any(|e| e == "bad module magic"));
}

#[test]
fn detects_hash_mismatch() {
    let mut bad = MODULE_X86_64_ABI6.to_vec();
    let last = bad.len() - 1;
    bad[last] ^= 0xFF;
    assert!(validate(&bad, None)
        .iter()
        .any(|e| e == "payload hash mismatch"));
}

#[test]
fn detects_architecture_mismatch() {
    let errors = validate(STUB_ARM64_ABI6, Some(Arch::X86_64));
    assert!(errors
        .iter()
        .any(|e| e == "architecture mismatch: module arm64, manifest x86_64"));
}

#[test]
fn detects_min_api_mismatch() {
    let mut bad = MODULE_X86_64_ABI6.to_vec();
    bad[53] = 5; // min_api, not covered by the payload hash
    assert!(validate(&bad, None)
        .iter()
        .any(|e| e == "min_api must equal abi_version"));
}
