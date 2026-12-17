// Build the C engine and library, then link them into the Rust crate.

use std::env;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

fn cfiles(dir: &Path) -> Vec<PathBuf> {
    let mut out = Vec::new();
    let Ok(entries) = fs::read_dir(dir) else {
        return out;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        if path.extension().and_then(|s| s.to_str()) == Some("c") {
            out.push(path);
        }
    }
    out.sort();
    out
}

fn main() {
    let manifest = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
    let root = manifest.join("../..").canonicalize().unwrap();
    // MinGW gcc cannot read the Windows verbatim path prefix.
    let root = PathBuf::from(
        root.to_string_lossy().trim_start_matches(r"\\?\").to_string(),
    );
    let out = PathBuf::from(env::var("OUT_DIR").unwrap());

    let mut sources = cfiles(&root.join("src"));
    sources.extend(cfiles(&root.join("engine")));

    let mut objects = Vec::new();
    for src in &sources {
        let stem = src.file_stem().unwrap().to_string_lossy().replace('-', "_");
        let obj = out.join(format!("{stem}.o"));
        let status = Command::new("gcc")
            .arg("-std=c99")
            .arg("-O2")
            .arg("-w")
            .arg("-I")
            .arg(root.join("include"))
            .arg("-I")
            .arg(root.join("engine"))
            .arg("-I")
            .arg(&root)
            .arg("-c")
            .arg(src)
            .arg("-o")
            .arg(&obj)
            .status()
            .expect("gcc not found; install a C compiler");
        assert!(status.success(), "gcc failed for {}", src.display());
        objects.push(obj);
    }

    let lib = out.join("libqeafc.a");
    let status = Command::new("ar")
        .arg("rcs")
        .arg(&lib)
        .args(&objects)
        .status()
        .expect("ar not found");
    assert!(status.success(), "ar failed");

    println!("cargo:rustc-link-search=native={}", out.display());
    println!("cargo:rustc-link-lib=static=qeafc");
    println!("cargo:rustc-link-lib=m");
    println!("cargo:rerun-if-changed={}", root.join("src").display());
    println!("cargo:rerun-if-changed={}", root.join("engine").display());
    println!("cargo:rerun-if-changed={}", root.join("include").display());
}
