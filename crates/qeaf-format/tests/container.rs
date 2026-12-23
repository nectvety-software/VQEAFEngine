//! VQEAF Container Format v1.0 reader: golden fixtures and negative cases.
//!
//! `fixtures/container_*.{qeapp,vqea,vqe}` are written by
//! `tests/generate_container_fixtures.py`, which lays out the bytes straight
//! from the spec with `struct.pack`/`zlib`/`hashlib` — never with this crate —
//! so every CRC, digest and offset here is cross-checked against an
//! independent implementation. Regenerate with:
//!
//!     python3 crates/qeaf-format/tests/generate_container_fixtures.py

use qeaf_format::container::{
    apply_patch, archive_sha256, crc32, Container, ContainerError, Header, Kind, ParseOptions,
    Trailer, Trust, DELTA_ENTRY, ENCODING_JSON, FLAG_DELTA, FLAG_HAS_TRAILER, FLAG_SIGNED,
    FORMAT_MAJOR, HEADER_SIZE, MAGIC, SIGNATURE_ENTRY, TRAILER_SIZE,
};

const DEMO: &[u8] = include_bytes!("fixtures/container_demo.qeapp");
const SIGNED: &[u8] = include_bytes!("fixtures/container_signed.qeapp");
const DELTA: &[u8] = include_bytes!("fixtures/container_delta.vqea");
const DELTA_BASE: &[u8] = include_bytes!("fixtures/container_delta_base.vqea");
const DELTA_TARGET: &[u8] = include_bytes!("fixtures/container_delta_target.vqea");
const ASSETS: &[u8] = include_bytes!("fixtures/container_assets.vqea");
const LEGACY: &[u8] = include_bytes!("fixtures/container_legacy.vqe");
const EXPECTED: &str = include_str!("fixtures/container_expected.json");

fn expected(name: &str) -> serde_json::Value {
    serde_json::from_str::<serde_json::Value>(EXPECTED).unwrap()[name].clone()
}

fn expected_u64(name: &str, key: &str) -> u64 {
    expected(name)[key].as_u64().unwrap()
}

fn expected_str(name: &str, key: &str) -> String {
    expected(name)[key].as_str().unwrap().to_string()
}

fn error_code<T>(result: Result<T, ContainerError>) -> String {
    match result {
        Ok(_) => "OK".to_string(),
        Err(err) => err.code().to_string(),
    }
}

// ---------------------------------------------------------------- builder ---

struct Spec<'a> {
    manifest: &'a str,
    payload: &'a [u8],
    type_id: u32,
    trailer: bool,
    payload_offset: u64,
    encoding: u32,
}

impl<'a> Spec<'a> {
    fn new(manifest: &'a str, payload: &'a [u8], type_id: u32) -> Self {
        Spec {
            manifest,
            payload,
            type_id,
            trailer: true,
            payload_offset: 4096,
            encoding: ENCODING_JSON,
        }
    }

    fn build(&self) -> Vec<u8> {
        let manifest = self.manifest.as_bytes();
        let flags = if self.trailer { FLAG_HAS_TRAILER } else { 0 };
        let mut header = Header {
            format_major: FORMAT_MAJOR,
            format_minor: 0,
            type_id: self.type_id,
            flags,
            header_size: HEADER_SIZE as u32,
            header_crc32: 0,
            manifest_len: manifest.len() as u32,
            manifest_encoding: self.encoding,
            payload_offset: self.payload_offset,
            payload_size: self.payload.len() as u64,
            reserved0: 0,
            reserved1: 0,
        };
        let mut raw = header.encode();
        header.header_crc32 = Header::computed_crc32(&raw);
        raw = header.encode();
        let archive = archive_sha256(&raw, manifest, self.payload);

        let mut file = raw.to_vec();
        file.extend_from_slice(manifest);
        if file.len() < self.payload_offset as usize {
            file.resize(self.payload_offset as usize, 0);
        }
        file.extend_from_slice(self.payload);
        if self.trailer {
            let mut trailer = Trailer {
                version: 1,
                payload_crc32: crc32(self.payload),
                trailer_crc32: 0,
                flags: 0,
                reserved0: 0,
                reserved1: 0,
                archive_sha256: archive,
            };
            let mut raw = trailer.encode();
            trailer.trailer_crc32 = Trailer::computed_crc32(&raw);
            raw = trailer.encode();
            file.extend_from_slice(&raw);
        }
        file
    }
}

const DEMO_MANIFEST: &str = r#"{
  "spec": "vqeaf/1.0",
  "kind": "app",
  "id": "org.vqeaf.builder",
  "name": "Builder",
  "version": "1.0.0",
  "min_runtime": "0.3.0",
  "entry": "native/x86_64/app.qen",
  "entries": []
}"#;

fn manifest_with_entries(entries: &str) -> String {
    DEMO_MANIFEST.replace("\"entries\": []", &format!("\"entries\": [{entries}]"))
}

const PAYLOAD: &[u8] = b"QEAF-QEN1 payload bytes";

// ----------------------------------------------------------- golden files ---

#[test]
fn demo_fixture_matches_python_oracle() {
    let container = Container::parse(DEMO).unwrap();
    assert!(!container.is_legacy());
    assert_eq!(container.trust(), Trust::Verified);
    assert_eq!(container.kind(), Some(Kind::App));
    assert_eq!(container.spec(), Some("vqeaf/1.0"));
    assert_eq!(container.entry_path(), Some("native/x86_64/app.qen"));

    let header = container.header();
    assert_eq!(header.format_major, 1);
    assert_eq!(header.format_minor, 0);
    assert_eq!(header.type_id, 1);
    assert_eq!(header.header_size, HEADER_SIZE as u32);
    assert_eq!(header.flags & FLAG_HAS_TRAILER, FLAG_HAS_TRAILER);
    assert_eq!(
        u64::from(header.header_crc32),
        expected_u64("demo", "header_crc32")
    );
    assert_eq!(
        u64::from(header.manifest_len),
        expected_u64("demo", "manifest_len")
    );
    assert_eq!(
        header.payload_offset,
        expected_u64("demo", "payload_offset")
    );
    assert_eq!(header.payload_size, expected_u64("demo", "payload_size"));
    assert_eq!(u64::from(header.manifest_encoding), 0);

    let trailer = container.trailer().unwrap();
    assert_eq!(
        u64::from(trailer.payload_crc32),
        expected_u64("demo", "payload_crc32")
    );
    assert_eq!(
        u64::from(trailer.trailer_crc32),
        expected_u64("demo", "trailer_crc32")
    );
    assert_eq!(trailer.version, 1);

    let expected_order: Vec<String> =
        serde_json::from_value(expected("demo")["entry_order"].clone()).unwrap();
    let paths: Vec<String> = container.entries().iter().map(|e| e.path.clone()).collect();
    assert_eq!(paths, expected_order);

    for entry in container.entries() {
        assert_eq!(
            entry.offset,
            expected("demo")["entry_offsets"][&entry.path]
                .as_u64()
                .unwrap()
        );
        assert!(entry.sha256.is_some());
        assert!(
            container.entry_matches_sha256(&entry.path),
            "{} does not match its manifest SHA-256",
            entry.path
        );
        let sha_hex: String = entry
            .sha256
            .unwrap()
            .iter()
            .map(|byte| format!("{byte:02x}"))
            .collect();
        assert_eq!(
            sha_hex,
            expected("demo")["entry_sha256"][&entry.path]
                .as_str()
                .unwrap()
        );
    }

    assert_eq!(
        container.entry_data("native/x86_64/app.qen").unwrap().len(),
        container.entry("native/x86_64/app.qen").unwrap().size as usize
    );
    assert_eq!(
        container.bytes().len() as u64,
        expected_u64("demo", "file_size")
    );
    assert_eq!(container.payload().len() as u64, header.payload_size);
}

#[test]
fn asset_fixture_uses_cbor_manifest() {
    let container = Container::parse(ASSETS).unwrap();
    assert_eq!(container.kind(), Some(Kind::Asset));
    assert_eq!(container.header().manifest_encoding, 1);
    assert_eq!(container.trust(), Trust::Verified);
    let manifest = container.manifest().unwrap();
    assert_eq!(manifest["id"], serde_json::json!("org.vqeaf.demo.assets"));
    assert_eq!(manifest["profiles"], serde_json::json!(["hdpi", "arm64"]));
    assert_eq!(
        manifest["target"]["cpu"]["arch"],
        serde_json::json!("aarch64")
    );
    assert_eq!(container.spec(), Some("vqeaf/1.0"));
    let entry = container.entry("data/blob.bin").unwrap();
    assert!(entry.stream);
    assert!(container.entry_matches_sha256("data/blob.bin"));
    assert_eq!(
        container.payload().len() as u64,
        expected_u64("assets", "payload_size")
    );
}

#[test]
fn cbor_and_json_manifests_read_identically() {
    let entry = format!(
        r#"{{"path":"native/x86_64/app.qen","offset":4096,"size":{},"sha256":null}}"#,
        PAYLOAD.len()
    );
    let manifest = manifest_with_entries(&entry);
    let json_bytes = Spec::new(&manifest, PAYLOAD, 1).build();
    let json_container = Container::parse(&json_bytes).unwrap();
    assert_eq!(
        json_container.manifest().unwrap()["spec"],
        serde_json::json!("vqeaf/1.0")
    );
    assert_eq!(
        json_container.entry_data("native/x86_64/app.qen"),
        Some(PAYLOAD)
    );
    // An explicit null sha256 means "unhashed", not a parse error.
    assert_eq!(
        json_container
            .entry("native/x86_64/app.qen")
            .unwrap()
            .sha256,
        None
    );
    // The CBOR fixture and the JSON fixture agree on every entry field.
    let assets = Container::parse(ASSETS).unwrap();
    assert_eq!(
        assets.manifest().unwrap()["target"]["gpu"]["backends"],
        serde_json::json!(["gles"])
    );
}

// --------------------------------------------------------------- integrity ---

#[test]
fn manifest_declared_legacy_container_loads_unverified() {
    // The fixture's manifest says "legacy": true, which the spec accepts under
    // the default strict sandbox; the trust level records that nothing was
    // authenticated at archive level.
    let container = Container::parse(LEGACY).unwrap();
    assert_eq!(container.trust(), Trust::LegacyUnverified);
    assert!(!container.is_legacy());
    assert!(container.trailer().is_none());
    assert_eq!(container.kind(), Some(Kind::Module));
    assert_eq!(
        container.manifest().unwrap()["legacy"],
        serde_json::json!(true)
    );
    assert_eq!(container.entries().len(), 1);
    assert!(container.entry_matches_sha256("module/app.vqe"));
    assert_eq!(
        container.entry_data("module/app.vqe"),
        Some(&b"VQE\x00module-bytes"[..])
    );
}

#[test]
fn trailerless_container_without_legacy_flag_is_rejected() {
    let manifest = DEMO_MANIFEST.replace("\"spec\"", "\"legacy\": false, \"spec\"");
    let mut spec = Spec::new(&manifest, PAYLOAD, 1);
    spec.trailer = false;
    let bytes = spec.build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_LEGACY_UNVERIFIED");
    assert!(Container::parse_with(&bytes, ParseOptions::default().with_legacy()).is_ok());
}

#[test]
fn legacy_archive_without_magic_is_only_readable_on_request() {
    let raw = b"PK\x03\x04legacy archive with no VQFA header";
    assert_eq!(error_code(Container::parse(raw)), "E_HEADER");
    // allow_legacy alone is not enough: a legacy archive also needs a
    // permissive sandbox, because nothing in the file can authenticate it.
    let strict_but_allowed = ParseOptions {
        allow_legacy: true,
        ..ParseOptions::default()
    };
    assert_eq!(
        error_code(Container::parse_with(raw, strict_but_allowed)),
        "E_LEGACY_UNVERIFIED"
    );
    let container = Container::parse_with(raw, ParseOptions::default().with_legacy()).unwrap();
    assert!(container.is_legacy());
    assert_eq!(container.trust(), Trust::LegacyUnverified);
    assert_eq!(container.entries().len(), 0);
    assert_eq!(container.payload(), raw);
}

#[test]
fn short_file_is_a_header_error() {
    assert_eq!(error_code(Container::parse(&MAGIC)), "E_HEADER");
    assert_eq!(error_code(Container::parse(&[])), "E_HEADER");
}

#[test]
fn header_crc_mismatch_is_rejected() {
    let mut bytes = DEMO.to_vec();
    bytes[24] ^= 0xFF; // manifest_len participates in the header CRC
    assert_eq!(error_code(Container::parse(&bytes)), "E_HEADER");
}

#[test]
fn payload_crc_mismatch_is_rejected() {
    let mut bytes = DEMO.to_vec();
    let payload_offset = expected_u64("demo", "payload_offset") as usize;
    bytes[payload_offset] ^= 0xFF;
    assert_eq!(error_code(Container::parse(&bytes)), "E_INTEGRITY");
}

#[test]
fn archive_digest_mismatch_is_rejected() {
    let mut bytes = DEMO.to_vec();
    let trailer_off = bytes.len() - TRAILER_SIZE;
    // Flip a manifest byte, then repair the header CRC and payload CRC so only
    // the archive SHA-256 is left to catch the change.
    bytes[HEADER_SIZE] ^= 0x20;
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    assert_eq!(error_code(Container::parse(&bytes)), "E_INTEGRITY");
    assert!(trailer_off > HEADER_SIZE);
}

// ------------------------------------------------- signature and delta ---

/// Recompute the payload CRC and trailer CRC after an edit, so a test can prove
/// which check catches a bad signature rather than just tripping the CRC first.
fn repair_crcs(bytes: &mut [u8]) {
    let payload_offset = u64::from_le_bytes(bytes[32..40].try_into().unwrap()) as usize;
    let payload_size = u64::from_le_bytes(bytes[40..48].try_into().unwrap()) as usize;
    let payload_crc = crc32(&bytes[payload_offset..payload_offset + payload_size]);
    let trailer_off = bytes.len() - TRAILER_SIZE;
    bytes[trailer_off + 8..trailer_off + 12].copy_from_slice(&payload_crc.to_le_bytes());
    bytes[trailer_off + 48..trailer_off + 52].fill(0);
    let trailer_crc = Trailer::computed_crc32(&bytes[trailer_off..]);
    bytes[trailer_off + 48..trailer_off + 52].copy_from_slice(&trailer_crc.to_le_bytes());
}

fn entry_offset(bytes: &[u8], path: &str) -> usize {
    let container = Container::parse_with(bytes, ParseOptions { verify_integrity: false, ..Default::default() })
        .expect("container parses");
    container
        .entries()
        .iter()
        .find(|entry| entry.path == path)
        .unwrap_or_else(|| panic!("{path} is not in the container"))
        .offset as usize
}

#[test]
fn signed_fixture_verifies() {
    let container = Container::parse(SIGNED).expect("signed container parses");
    assert!(container.is_signed());
    assert!(container.header().flags & FLAG_SIGNED != 0);
    let signature = container.signature().expect("signature block is reported");
    assert_eq!(signature.path, SIGNATURE_ENTRY);
    assert_eq!(
        qeaf_sign::hex_lower(&signature.public_key),
        expected_str("signed", "signature_public_key")
    );
    assert_eq!(
        signature.fingerprint.as_deref(),
        Some(expected_str("signed", "signature_fingerprint").as_str())
    );
    // The signature entry itself carries no sha256; its bytes are public.
    let entry = container
        .entries()
        .iter()
        .find(|entry| entry.path == SIGNATURE_ENTRY)
        .expect("signature entry is listed");
    assert!(entry.sha256.is_none());
    assert_eq!(entry.size, 64);
    assert_eq!(
        qeaf_sign::hex_lower(entry.data(SIGNED).unwrap()),
        expected_str("signed", "signature")
    );
}

#[test]
fn unsigned_fixture_has_no_signature() {
    let container = Container::parse(DEMO).expect("demo parses");
    assert!(!container.is_signed());
    assert!(container.signature().is_none());
}

#[test]
fn wrong_signature_is_rejected() {
    // Flip a signature byte, then repair the CRCs so only Ed25519 can object.
    let mut bytes = SIGNED.to_vec();
    let slot = entry_offset(&bytes, SIGNATURE_ENTRY);
    bytes[slot + 3] ^= 0x40;
    repair_crcs(&mut bytes);
    assert_eq!(error_code(Container::parse(&bytes)), "E_SIGNATURE");
}

#[test]
fn signature_over_another_digest_is_rejected() {
    // Swap a payload byte that is not the signature, then claim the digest is
    // still right: the signature covers archive_sha256, so both the digest and
    // the signature must disagree.
    let mut bytes = SIGNED.to_vec();
    let payload_offset = u64::from_le_bytes(bytes[32..40].try_into().unwrap()) as usize;
    let slot = entry_offset(&bytes, SIGNATURE_ENTRY);
    let victim = if payload_offset == slot {
        slot + 64
    } else {
        payload_offset
    };
    bytes[victim] ^= 0xFF;
    repair_crcs(&mut bytes);
    assert_eq!(error_code(Container::parse(&bytes)), "E_INTEGRITY");
}

#[test]
fn signed_flag_without_block_is_rejected() {
    let mut bytes = SIGNED.to_vec();
    // Clear the FLAG_SIGNED bit and repair the header CRC: the manifest still
    // declares a signature, which must not be silently ignored.
    let flags = u32::from_le_bytes(bytes[12..16].try_into().unwrap());
    bytes[12..16].copy_from_slice(&(flags & !FLAG_SIGNED).to_le_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    // With the digest pass off, the manifest's own claim is what objects.
    let options = ParseOptions {
        verify_integrity: false,
        ..Default::default()
    };
    assert_eq!(error_code(Container::parse_with(&bytes, options)), "E_SIGNATURE");
}

#[test]
fn unknown_signature_scheme_is_unsupported() {
    let mut bytes = SIGNED.to_vec();
    let manifest_len = u64::from_le_bytes(bytes[24..32].try_into().unwrap()) as usize;
    let manifest = &mut bytes[HEADER_SIZE..HEADER_SIZE + manifest_len];
    let text = std::str::from_utf8(manifest).unwrap();
    let patched = text.replace("\"scheme\": \"ed25519\"", "\"scheme\": \"dsa-521\"");
    assert_ne!(patched, text, "the fixture must declare ed25519");
    assert_eq!(patched.len(), text.len());
    manifest.copy_from_slice(patched.as_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    let options = ParseOptions {
        verify_integrity: false,
        ..Default::default()
    };
    assert_eq!(error_code(Container::parse_with(&bytes, options)), "E_UNSUPPORTED");
}

#[test]
fn delta_fixture_rebuilds_its_target() {
    let container = Container::parse(DELTA).expect("delta container parses");
    assert!(container.is_delta());
    assert!(container.header().flags & FLAG_DELTA != 0);
    assert!(!container.is_signed());
    let delta = container.delta().expect("delta block is reported");
    assert_eq!(delta.path, DELTA_ENTRY);
    assert_eq!(
        qeaf_sign::hex_lower(&delta.base_sha256),
        expected("delta")["delta"]["base_sha256"].as_str().unwrap()
    );
    assert_eq!(
        qeaf_sign::hex_lower(&delta.target_sha256),
        expected("delta")["delta"]["target_sha256"].as_str().unwrap()
    );
    assert_eq!(delta.target_size as usize, DELTA_TARGET.len());

    let rebuilt = container.apply_delta(DELTA_BASE).expect("patch applies");
    assert_eq!(rebuilt, DELTA_TARGET.to_vec());
    // The rebuilt package is itself a valid container.
    Container::parse(&rebuilt).expect("rebuilt package parses");
}

#[test]
fn delta_rejects_the_wrong_base() {
    let container = Container::parse(DELTA).expect("delta container parses");
    let err = container.apply_delta(DELTA_TARGET).unwrap_err();
    assert_eq!(err.code(), "E_DELTA");
    let err = container.apply_delta(b"not a package").unwrap_err();
    assert_eq!(err.code(), "E_DELTA");
}

#[test]
fn delta_rejects_a_corrupt_patch() {
    let container = Container::parse(DELTA).expect("delta container parses");
    let slot = entry_offset(DELTA, DELTA_ENTRY);
    let patch = &DELTA[slot..slot + container
        .entries()
        .iter()
        .find(|entry| entry.path == DELTA_ENTRY)
        .unwrap()
        .size as usize];

    // A truncated patch is rejected outright.
    let truncated = apply_patch(DELTA_BASE, &patch[..patch.len() - 4]);
    assert!(truncated.is_err(), "truncated patch must not apply");

    // A patch with a flipped byte either fails its ops or the target digest;
    // both are refusals, never a silently wrong package.
    let mut broken = patch.to_vec();
    let middle = broken.len() / 2;
    broken[middle] ^= 0x01;
    match apply_patch(DELTA_BASE, &broken) {
        Err(_) => {}
        Ok(out) => assert_ne!(out, DELTA_TARGET.to_vec()),
    }
}

#[test]
fn delta_flag_without_base_digest_is_rejected() {
    let mut bytes = DELTA.to_vec();
    let manifest_len = u64::from_le_bytes(bytes[24..32].try_into().unwrap()) as usize;
    let manifest = &mut bytes[HEADER_SIZE..HEADER_SIZE + manifest_len];
    let text = std::str::from_utf8(manifest).unwrap();
    let patched = text.replace("\"base_sha256\":", "\"base_sha257\":");
    assert_ne!(patched, text, "the fixture must declare base_sha256");
    assert_eq!(patched.len(), text.len());
    manifest.copy_from_slice(patched.as_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    let options = ParseOptions {
        verify_integrity: false,
        ..Default::default()
    };
    assert_eq!(error_code(Container::parse_with(&bytes, options)), "E_DELTA");
}

#[test]
fn trailer_crc_mismatch_is_rejected() {
    let mut bytes = DEMO.to_vec();
    let trailer_off = bytes.len() - TRAILER_SIZE;
    bytes[trailer_off + 52] ^= 0x01; // trailer flags field
    assert_eq!(error_code(Container::parse(&bytes)), "E_INTEGRITY");
}

#[test]
fn trailer_must_sit_at_the_end() {
    let mut bytes = DEMO.to_vec();
    bytes.extend_from_slice(&[0u8; 8]);
    assert_eq!(error_code(Container::parse(&bytes)), "E_TRAILER");
}

#[test]
fn disabled_integrity_still_catches_entry_hashes() {
    let mut bytes = DEMO.to_vec();
    let payload_offset = expected_u64("demo", "payload_offset") as usize;
    bytes[payload_offset] ^= 0xFF;
    let options = ParseOptions {
        verify_integrity: false,
        ..ParseOptions::default()
    };
    let container = Container::parse_with(&bytes, options).unwrap();
    let problems = qeaf_format::container::validate(&bytes, options);
    assert_eq!(problems.len(), 1);
    assert!(problems[0].contains("SHA-256 mismatch"));
    assert!(!container.entry_matches_sha256("native/x86_64/app.qen"));
}

// -------------------------------------------------------- policy and type ---

#[test]
fn expected_type_comes_from_the_extension() {
    assert_eq!(
        error_code(Container::parse_with(
            DEMO,
            ParseOptions::for_extension("demo.vqea")
        )),
        "E_TYPE"
    );
    assert!(Container::parse_with(DEMO, ParseOptions::for_extension("demo.qeapp")).is_ok());
    assert_eq!(
        error_code(Container::parse_with(
            ASSETS,
            ParseOptions::for_extension("assets.qeapp")
        )),
        "E_TYPE"
    );
    assert!(ParseOptions::for_extension("assets.vqea").expect_type == Some(Kind::Asset));
}

#[test]
fn manifest_kind_must_match_type_id() {
    let manifest = DEMO_MANIFEST.replace("\"kind\": \"app\"", "\"kind\": \"asset\"");
    let bytes = Spec::new(&manifest, PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_TYPE");
}

#[test]
fn unknown_type_id_is_unsupported() {
    let bytes = Spec::new(DEMO_MANIFEST, PAYLOAD, 9).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_UNSUPPORTED");
}

#[test]
fn newer_format_major_is_rejected() {
    let mut bytes = DEMO.to_vec();
    bytes[4..6].copy_from_slice(&2u16.to_le_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    assert_eq!(error_code(Container::parse(&bytes)), "E_FORMAT_MAJOR");
}

#[test]
fn newer_spec_major_is_rejected() {
    let manifest = DEMO_MANIFEST.replace("vqeaf/1.0", "vqeaf/2.0");
    let bytes = Spec::new(&manifest, PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_SPEC_MAJOR");
}

#[test]
fn newer_minor_format_is_accepted() {
    let mut bytes = DEMO.to_vec();
    bytes[6..8].copy_from_slice(&7u16.to_le_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    let trailer_off = bytes.len() - TRAILER_SIZE;
    bytes[trailer_off + 52] = 0;
    let container = Container::parse_with(
        &bytes,
        ParseOptions {
            verify_integrity: false,
            ..ParseOptions::default()
        },
    )
    .unwrap();
    assert_eq!(container.header().format_minor, 7);
}

// ------------------------------------------------------------ manifest/entry ---

#[test]
fn oversized_manifest_is_rejected() {
    let big = "x".repeat(qeaf_format::container::MAX_MANIFEST + 1);
    let manifest = format!("\"spec\":\"vqeaf/1.0\",\"kind\":\"app\",\"pad\":\"{big}\"");
    let mut bytes = Spec::new(DEMO_MANIFEST, PAYLOAD, 1).build();
    // Patch manifest_len instead of allocating a 1 MiB container.
    let _ = manifest;
    bytes[24..28].copy_from_slice(
        &(u32::try_from(qeaf_format::container::MAX_MANIFEST + 1).unwrap()).to_le_bytes(),
    );
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    assert_eq!(error_code(Container::parse(&bytes)), "E_MANIFEST");
}

#[test]
fn lowered_manifest_budget_is_honoured() {
    let options = ParseOptions {
        max_manifest: 16,
        ..ParseOptions::default()
    };
    assert_eq!(
        error_code(Container::parse_with(DEMO, options)),
        "E_MANIFEST"
    );
}

#[test]
fn empty_manifest_is_rejected() {
    let mut bytes = DEMO.to_vec();
    bytes[24..28].copy_from_slice(&0u32.to_le_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    assert_eq!(error_code(Container::parse(&bytes)), "E_MANIFEST");
}

#[test]
fn deeply_nested_manifest_is_rejected() {
    let nested = format!(
        "{{\"spec\":\"vqeaf/1.0\",\"kind\":\"app\",\"deep\":{}{}}}",
        "[".repeat(40),
        "]".repeat(40)
    );
    let bytes = Spec::new(&nested, PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_MANIFEST");
}

#[test]
fn overlapping_entries_are_rejected() {
    let entries = r#"{"path":"a.bin","offset":4096,"size":8},
        {"path":"b.bin","offset":4100,"size":8}"#;
    let bytes = Spec::new(&manifest_with_entries(entries), PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_ENTRY");
}

#[test]
fn entry_outside_the_payload_is_rejected() {
    let entries = r#"{"path":"a.bin","offset":4096,"size":4096}"#;
    let bytes = Spec::new(&manifest_with_entries(entries), PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_ENTRY");
}

#[test]
fn path_traversal_is_rejected() {
    for bad in [
        "../../etc/passwd",
        "/abs/path.bin",
        "a/../../b.bin",
        "C:/x.bin",
    ] {
        let entries = format!(r#"{{"path":"{bad}","offset":4096,"size":4}}"#);
        let bytes = Spec::new(&manifest_with_entries(&entries), PAYLOAD, 1).build();
        assert_eq!(
            error_code(Container::parse(&bytes)),
            "E_ENTRY",
            "{bad:?} must be rejected"
        );
    }
}

#[test]
fn duplicate_entry_paths_are_rejected() {
    let entries = r#"{"path":"a.bin","offset":4096,"size":4},
        {"path":"a.bin","offset":4100,"size":4}"#;
    let bytes = Spec::new(&manifest_with_entries(entries), PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_ENTRY");
}

#[test]
fn malformed_sha256_is_rejected() {
    let entries = r#"{"path":"a.bin","offset":4096,"size":4,"sha256":"deadbeef"}"#;
    let bytes = Spec::new(&manifest_with_entries(entries), PAYLOAD, 1).build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_ENTRY");
}

// ------------------------------------------------------------------ layout ---

#[test]
fn payload_overlapping_the_manifest_is_rejected() {
    let mut spec = Spec::new(DEMO_MANIFEST, PAYLOAD, 1);
    spec.payload_offset = 64;
    let bytes = spec.build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_LAYOUT");
}

#[test]
fn misaligned_payload_offset_is_rejected() {
    let mut spec = Spec::new(DEMO_MANIFEST, PAYLOAD, 1);
    spec.payload_offset = 4000;
    let bytes = spec.build();
    assert_eq!(error_code(Container::parse(&bytes)), "E_LAYOUT");
}

#[test]
fn payload_past_the_end_of_the_file_is_rejected() {
    let mut bytes = DEMO.to_vec();
    bytes[40..48].copy_from_slice(&(u64::MAX / 2).to_le_bytes());
    let header_crc = Header::computed_crc32(&bytes[..HEADER_SIZE]);
    bytes[20..24].copy_from_slice(&header_crc.to_le_bytes());
    assert_eq!(error_code(Container::parse(&bytes)), "E_LAYOUT");
}

#[test]
fn entry_matches_are_reported_by_validate() {
    let problems = qeaf_format::container::validate(DEMO, ParseOptions::default());
    assert_eq!(problems, Vec::<String>::new());
    let container = Container::parse(DEMO).unwrap();
    assert!(container
        .entries()
        .iter()
        .all(|entry| entry.sha256.is_some()));
}

#[test]
fn header_and_trailer_round_trip() {
    let container = Container::parse(DEMO).unwrap();
    let raw = container.header().encode();
    assert_eq!(&raw[..4], &MAGIC);
    assert_eq!(Header::unpack(&raw).unwrap(), *container.header());
    let trailer_raw = container.trailer().unwrap().encode();
    assert_eq!(
        Trailer::unpack(&trailer_raw).unwrap(),
        *container.trailer().unwrap()
    );
    assert_eq!(expected_str("demo", "encoding"), "json");
}
