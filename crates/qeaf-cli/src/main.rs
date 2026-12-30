//! `vqeaf` command line entry point.

mod doctor;
mod inspect;
mod vqea_cmd;

use std::path::{Path, PathBuf};

use doctor::DoctorReport;
use inspect::InspectReport;
use qeaf_pack::package::{
    package_project, read_qeapp, Limits as PackLimits, Mode as PackMode,
};

const VERSION: &str = env!("CARGO_PKG_VERSION");

fn usage() -> String {
    format!(
        "vqeaf {VERSION} - QEAF development tools

USAGE:
  vqeaf [--json] <command> [arguments]

COMMANDS:
  inspect <path>   Inspect a .vqg/.qeapp/.vqea package or manifest.json (read-only)
  validate <pkg>   Verify a .vqg/.qeapp signature, manifest, module and icon
  package <dir>    Build and sign a .vqg from a project with a prebuilt module
  vqea <sub>       VQEA bundle: build|validate|inspect|extract|library
  forge <sub>      Rust 2D code-art: doctor|validate|sprite|anim|map|fx
  doctor [path]    Check SDK, toolchain and simulator availability
  version          Print version and format information
  help             Show this help

OPTIONS:
  --json           Machine-readable output for inspect/doctor/version
  --unlimited      package/validate: lift the 512 KiB / 32-entry build limits
                   (the 4 GiB / 2 GiB zip-bomb guards still apply)
"
    )
}

fn main() {
    let code = run(std::env::args().skip(1).collect());
    std::process::exit(code);
}

fn run(args: Vec<String>) -> i32 {
    let mut json = false;
    let mut rest = Vec::new();
    for arg in args {
        if arg == "--json" {
            json = true;
        } else {
            rest.push(arg);
        }
    }
    let command = rest.first().map(String::as_str);
    match command {
        None | Some("help") | Some("-h") | Some("--help") => {
            print!("{}", usage());
            0
        }
        Some("forge") => match vqg_forge::cli::run(&rest[1..]) {
            Ok(text) => { println!("{text}"); 0 }
            Err(err) => { eprintln!("vqeaf forge: {err}"); 1 }
        },
        Some("version") => {
            if json {
                println!(
                    "{}",
                    serde_json::json!({
                        "name": "vqeaf",
                        "version": VERSION,
                        "native_abi": "2..6",
                        "current_native_abi": 6,
                        "qen_module_version": qeaf_format::qen::MODULE_VERSION,
                        "qen_header_size": qeaf_format::qen::HEADER_SIZE,
                        "qeapp_manifest_format_versions": [1, 2],
                        "vqea_format": "vqea",
                        "vqea_format_version": 1,
                    })
                );
            } else {
                println!("vqeaf {VERSION}");
                println!("QEAF native ABI: 2..11 (v6 default in SDK)");
                println!("QEN module version: {}", qeaf_format::qen::MODULE_VERSION);
                println!("QEN header: {} bytes", qeaf_format::qen::HEADER_SIZE);
                println!("QEAPP manifest: format 1 and 2");
                println!("VQEA container: format \"vqea\" version 1");
            }
            0
        }
        Some("inspect") => {
            let Some(path) = rest.get(1) else {
                eprintln!("vqeaf inspect: missing <path>\n\n{}", usage());
                return 2;
            };
            match InspectReport::inspect_path(Path::new(path)) {
                Ok(report) => {
                    if json {
                        println!("{}", report.to_json());
                    } else {
                        print!("{}", report.render_text());
                    }
                    if report.ok() {
                        0
                    } else {
                        1
                    }
                }
                Err(err) => {
                    eprintln!("vqeaf inspect: {err}");
                    1
                }
            }
        }
        Some("package") => {
            let Some(project) = rest.get(1) else {
                eprintln!("vqeaf package: missing <project>\n\n{}", usage());
                return 2;
            };
            let mut mode = PackMode::Release;
            let mut unlimited = false;
            let mut i = 2;
            while i < rest.len() {
                match rest[i].as_str() {
                    "--unlimited" => unlimited = true,
                    "--config" => {
                        i += 1;
                        match rest.get(i).map(String::as_str) {
                            Some("release") => mode = PackMode::Release,
                            Some("debug") => mode = PackMode::Debug,
                            _ => {
                                eprintln!("vqeaf package: --config needs release or debug");
                                return 2;
                            }
                        }
                    }
                    other => {
                        eprintln!("vqeaf package: unknown option {other:?}");
                        return 2;
                    }
                }
                i += 1;
            }
            let limits = if unlimited { PackLimits::hard() } else { PackLimits::default() };
            match package_project(Path::new(project), mode, &limits) {
                Ok(out) => {
                    if json {
                        println!(
                            "{}",
                            serde_json::json!({
                                "ok": true,
                                "mode": mode.as_str(),
                                "package": out.path.to_string_lossy(),
                                "signature": out.signature,
                                "size": out.bytes.len(),
                            })
                        );
                    } else {
                        println!("mode: {}", mode.as_str());
                        println!("package: {}", out.path.display());
                        println!("signature: {}", out.signature);
                        println!("size: {} bytes", out.bytes.len());
                        println!("result: OK");
                    }
                    0
                }
                Err(err) => {
                    eprintln!("vqeaf package: {err}");
                    1
                }
            }
        }
        Some("validate") => {
            let Some(package) = rest.get(1) else {
                eprintln!("vqeaf validate: missing <package>\n\n{}", usage());
                return 2;
            };
            let unlimited = rest.iter().skip(2).any(|arg| arg == "--unlimited");
            let limits = if unlimited { PackLimits::hard() } else { PackLimits::default() };
            let data = match std::fs::read(package) {
                Ok(data) => data,
                Err(err) => {
                    eprintln!("vqeaf validate: {package}: {err}");
                    return 1;
                }
            };
            match read_qeapp(&data, &limits) {
                Ok(info) => {
                    if json {
                        println!(
                            "{}",
                            serde_json::json!({
                                "ok": true,
                                "package": package,
                                "id": info.manifest.id(),
                                "name": info.manifest.name(),
                                "version": info.manifest.version(),
                                "architecture": info.architecture,
                                "entries": info.entries.len(),
                                "signature": info.signature,
                                "sha256": info.package_sha256,
                            })
                        );
                    } else {
                        println!("QEAPP package valid");
                        println!("id: {}", info.manifest.id().unwrap_or("-"));
                        println!("architecture: {}", info.architecture.join(", "));
                        println!("entries: {}", info.entries.len());
                        println!("signature: {} (verified)", info.signature);
                        println!("sha256: {}", info.package_sha256);
                    }
                    0
                }
                Err(err) => {
                    eprintln!("vqeaf validate: {err}");
                    1
                }
            }
        }
        Some("vqea") => vqea_cmd::run(&rest[1..], json),
        Some("doctor") => {
            let start = match rest.get(1) {
                Some(path) => PathBuf::from(path),
                None => match std::env::current_dir() {
                    Ok(dir) => dir,
                    Err(err) => {
                        eprintln!("vqeaf doctor: cannot read current directory: {err}");
                        return 1;
                    }
                },
            };
            if !start.exists() {
                eprintln!("vqeaf doctor: {} does not exist", start.display());
                return 1;
            }
            let report = DoctorReport::run(&start);
            if json {
                println!("{}", report.to_json());
            } else {
                print!("{report}");
            }
            if report.required_ok() {
                0
            } else {
                1
            }
        }
        Some(other) => {
            eprintln!("vqeaf: unknown command {other:?}\n\n{}", usage());
            2
        }
    }
}

#[cfg(test)]
mod tests {
    use super::run;

    #[test]
    fn version_returns_zero() {
        assert_eq!(run(vec!["version".to_string()]), 0);
        assert_eq!(run(vec!["version".to_string(), "--json".to_string()]), 0);
    }

    #[test]
    fn unknown_command_is_usage_error() {
        assert_eq!(run(vec!["nope".to_string()]), 2);
    }
}
