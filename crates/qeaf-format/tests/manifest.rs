//! Manifest validation must agree with `sdk/cli/qeaf.py`.

use qeaf_format::manifest::Manifest;

const RUST_TEMPLATE: &str = include_str!("fixtures/manifest_rust_template.json");
const NATIVE_TEMPLATE: &str = include_str!("fixtures/manifest_native_template.json");

fn rust_manifest() -> Manifest {
    Manifest::parse(RUST_TEMPLATE).unwrap()
}

#[test]
fn template_manifests_are_valid() {
    for text in [RUST_TEMPLATE, NATIVE_TEMPLATE] {
        let m = Manifest::parse(text).unwrap();
        assert_eq!(m.validate(), Vec::<String>::new());
        assert_eq!(m.format_version(), Some(2));
        assert_eq!(m.runtime(), Some("native"));
        assert_eq!(m.abi_version(), Some(6));
        assert_eq!(m.architecture(), vec!["x86_64"]);
        assert!(m.entry().unwrap().ends_with(".qen"));
    }
}

#[test]
fn rejects_invalid_json() {
    assert!(Manifest::parse("{not json").is_err());
}

#[test]
fn rejects_non_object_root() {
    let m = Manifest::parse("[]").unwrap();
    assert_eq!(m.validate(), vec!["manifest root must be an object"]);
}

#[test]
fn reports_missing_fields() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut().unwrap().remove("entry");
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors.iter().any(|e| e == "missing fields: entry"),
        "{errors:?}"
    );
}

#[test]
fn v2_requires_exactly_one_architecture() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("architecture".to_string(), vec!["arm64", "x86_64"].into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors
            .iter()
            .any(|e| e == "format_version 2 requires exactly one architecture"),
        "{errors:?}"
    );
}

#[test]
fn rejects_duplicate_architecture() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("architecture".to_string(), vec!["arm64", "arm64"].into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors
            .iter()
            .any(|e| e == "architecture must not contain duplicates"),
        "{errors:?}"
    );
}

#[test]
fn rejects_unknown_architecture() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("architecture".to_string(), vec!["armv7"].into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors
            .iter()
            .any(|e| e == "architecture must contain arm64 and/or x86_64"),
        "{errors:?}"
    );
}

#[test]
fn accepts_abi_2_to_14_and_rejects_v15() {
    let m = rust_manifest();
    for abi in [2u64, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14] {
        let mut v = m.value().clone();
        v.as_object_mut()
            .unwrap()
            .insert("abi_version".to_string(), abi.into());
        assert!(Manifest::from_value(v).validate().is_empty(), "abi {abi}");
    }

    for bad_abi in [1u64, 15] {
        let mut v = m.value().clone();
        v.as_object_mut()
            .unwrap()
            .insert("abi_version".to_string(), bad_abi.into());
        let errors = Manifest::from_value(v).validate();
        assert!(
            errors
                .iter()
                .any(|e| e == "abi_version must be 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 or 14"),
            "abi {bad_abi}: {errors:?}"
        );
    }
}

#[test]
fn rejects_wrong_icon() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("icon".to_string(), "assets/other.rgba".into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors
            .iter()
            .any(|e| e == "Runtime icon must be assets/icon.rgba"),
        "{errors:?}"
    );
}

#[test]
fn rejects_unknown_font() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("font".to_string(), "comic-sans".into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors.iter().any(|e| e.starts_with("font must be one of:")),
        "{errors:?}"
    );
}

#[test]
fn rejects_entry_traversal() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("entry".to_string(), "native/../app.qen".into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors
            .iter()
            .any(|e| e == "entry must be a relative .qen path"),
        "{errors:?}"
    );
}

#[test]
fn rejects_permissions_not_array() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    v.as_object_mut()
        .unwrap()
        .insert("permissions".to_string(), "ui.display".into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors
            .iter()
            .any(|e| e == "permissions must be an array"),
        "{errors:?}"
    );
}

#[test]
fn rejects_bad_id_and_version() {
    let m = rust_manifest();
    let mut v = m.value().clone();
    let obj = v.as_object_mut().unwrap();
    obj.insert("id".to_string(), "Org.Example".into());
    obj.insert("version".to_string(), "1.0".into());
    let errors = Manifest::from_value(v).validate();
    assert!(
        errors.iter().any(|e| e == "id must use reverse-domain style"),
        "{errors:?}"
    );
    assert!(
        errors.iter().any(|e| e == "version must be semantic x.y.z"),
        "{errors:?}"
    );
}

#[test]
fn pretty_json_round_trips() {
    let m = rust_manifest();
    let text = m.to_json_pretty().unwrap();
    let again = Manifest::parse(&text).unwrap();
    assert_eq!(m, again);
}
