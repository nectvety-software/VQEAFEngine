//! `vqeaf vqea` subcommands.

use std::collections::{BTreeMap, BTreeSet};
use std::path::{Path, PathBuf};

use qeaf_vqea::{
    build_bundle, bundle::default_library_dir, extract_bundle, validate_bundle, BuildRequest,
    Limits,
};
use serde_json::json;

use crate::doctor::find_root;

#[derive(Default)]
struct Parsed {
    positional: Vec<String>,
    values: BTreeMap<String, Vec<String>>,
    flags: BTreeSet<String>,
}

impl Parsed {
    fn value(&self, name: &str) -> Option<&str> {
        self.values
            .get(name)
            .and_then(|values| values.last())
            .map(String::as_str)
    }

    fn flag(&self, name: &str) -> bool {
        self.flags.contains(name)
    }
}

fn parse(
    args: &[String],
    value_opts: &[&str],
    flag_opts: &[&str],
) -> Result<Parsed, String> {
    let mut parsed = Parsed::default();
    let mut i = 0;
    while i < args.len() {
        let arg = &args[i];
        if let Some(name) = arg.strip_prefix("--") {
            if value_opts.contains(&name) {
                i += 1;
                let value = args
                    .get(i)
                    .ok_or_else(|| format!("--{name} needs a value"))?;
                parsed
                    .values
                    .entry(name.to_string())
                    .or_default()
                    .push(value.clone());
            } else if flag_opts.contains(&name) {
                parsed.flags.insert(name.to_string());
            } else {
                return Err(format!("unknown option --{name}"));
            }
        } else {
            parsed.positional.push(arg.clone());
        }
        i += 1;
    }
    Ok(parsed)
}

fn limits(unlimited: bool) -> Limits {
    if unlimited {
        Limits::hard()
    } else {
        Limits::device()
    }
}

fn read_bundle_file(path: &Path) -> Result<Vec<u8>, String> {
    std::fs::read(path).map_err(|err| format!("{}: {err}", path.display()))
}

pub fn run(args: &[String], json_output: bool) -> i32 {
    match args.first().map(String::as_str) {
        Some("build") => build(&args[1..], json_output),
        Some("validate") => validate(&args[1..], json_output),
        Some("inspect") => inspect(&args[1..], json_output),
        Some("extract") => extract(&args[1..], json_output),
        Some("library") => library(&args[1..], json_output),
        Some(other) => {
            eprintln!("vqeaf vqea: unknown subcommand {other:?}");
            2
        }
        None => {
            eprintln!("vqeaf vqea: expected build|validate|inspect|extract|library");
            2
        }
    }
}

fn build(args: &[String], json_output: bool) -> i32 {
    let parsed = match parse(
        args,
        &["config", "font", "advanced-dir", "library-dir", "output"],
        &["no-library", "unlimited"],
    ) {
        Ok(parsed) => parsed,
        Err(err) => {
            eprintln!("vqeaf vqea build: {err}");
            return 2;
        }
    };
    let project = PathBuf::from(
        parsed
            .positional
            .first()
            .cloned()
            .unwrap_or_else(|| ".".into()),
    );
    let config = parsed.value("config").unwrap_or("release");
    if config != "release" && config != "debug" {
        eprintln!("vqeaf vqea build: --config must be release or debug");
        return 2;
    }
    let fonts: Vec<PathBuf> = parsed
        .values
        .get("font")
        .map(|values| values.iter().map(PathBuf::from).collect())
        .unwrap_or_default();
    let advanced = parsed
        .value("advanced-dir")
        .map(PathBuf::from)
        .or_else(|| {
            let candidate = project.join("advanced");
            candidate.is_dir().then_some(candidate)
        });
    let library = if let Some(dir) = parsed.value("library-dir") {
        Some(PathBuf::from(dir))
    } else if parsed.flag("no-library") {
        None
    } else {
        find_root(Path::new(".")).and_then(|root| default_library_dir(&root))
    };
    let output = parsed.value("output").map(PathBuf::from);
    let limits = limits(parsed.flag("unlimited"));

    let request = BuildRequest {
        project: &project,
        config,
        fonts: &fonts,
        advanced_dir: advanced.as_deref(),
        library_dir: library.as_deref(),
        output: output.as_deref(),
        limits,
    };
    match build_bundle(&request) {
        Ok((path, meta)) => {
            let info = read_bundle_file(&path)
                .and_then(|data| validate_bundle(&data, &limits).map_err(|e| e.to_string()));
            if json_output {
                let signature = info.as_ref().map(|i| i.signature.clone()).ok();
                let payload_size = info.as_ref().map(|i| i.payload.len()).ok();
                println!(
                    "{}",
                    json!({
                        "ok": true,
                        "bundle": path.to_string_lossy(),
                        "manifest": meta,
                        "signature": signature,
                        "payload_size": payload_size,
                    })
                );
            } else {
                println!("VQEA {}", path.display());
                println!(
                    "  id {} version {}",
                    meta.get("id").and_then(|v| v.as_str()).unwrap_or("-"),
                    meta.get("version").and_then(|v| v.as_str()).unwrap_or("-")
                );
                if let Ok(info) = &info {
                    println!(
                        "  payload {} ({} bytes)",
                        info.payload_name,
                        info.payload.len()
                    );
                    println!("  entries {}", info.entries.len());
                    println!("  signature {}", info.signature);
                }
            }
            0
        }
        Err(err) => {
            eprintln!("vqeaf vqea build: {err}");
            1
        }
    }
}

fn bundle_and_limits(args: &[String]) -> Result<(PathBuf, Limits), String> {
    let parsed = parse(args, &[], &["unlimited"])?;
    let path = parsed
        .positional
        .first()
        .cloned()
        .ok_or_else(|| "missing <bundle>".to_string())?;
    Ok((PathBuf::from(path), limits(parsed.flag("unlimited"))))
}

fn validate(args: &[String], json_output: bool) -> i32 {
    let (path, limits) = match bundle_and_limits(args) {
        Ok(value) => value,
        Err(err) => {
            eprintln!("vqeaf vqea validate: {err}");
            return 2;
        }
    };
    let data = match read_bundle_file(&path) {
        Ok(data) => data,
        Err(err) => {
            eprintln!("vqeaf vqea validate: {err}");
            return 1;
        }
    };
    match validate_bundle(&data, &limits) {
        Ok(info) => {
            if json_output {
                println!(
                    "{}",
                    json!({
                        "ok": true,
                        "bundle": path.to_string_lossy(),
                        "manifest": info.manifest,
                        "payload": info.payload_name,
                        "payload_size": info.payload.len(),
                        "entries": info.entries.len(),
                        "signature": info.signature,
                        "bundle_size": info.bundle_size,
                    })
                );
            } else {
                println!("VQEA bundle valid");
                println!(
                    "id: {}",
                    info.manifest.get("id").and_then(|v| v.as_str()).unwrap_or("-")
                );
                println!("payload: {} ({} bytes)", info.payload_name, info.payload.len());
                println!("entries: {}", info.entries.len());
                println!("signature: {} (verified)", info.signature);
                println!("size: {} bytes", info.bundle_size);
            }
            0
        }
        Err(err) => {
            eprintln!("vqeaf vqea validate: {err}");
            1
        }
    }
}

fn inspect(args: &[String], json_output: bool) -> i32 {
    let (path, limits) = match bundle_and_limits(args) {
        Ok(value) => value,
        Err(err) => {
            eprintln!("vqeaf vqea inspect: {err}");
            return 2;
        }
    };
    let data = match read_bundle_file(&path) {
        Ok(data) => data,
        Err(err) => {
            eprintln!("vqeaf vqea inspect: {err}");
            return 1;
        }
    };
    match validate_bundle(&data, &limits) {
        Ok(info) => {
            if json_output {
                let entries: Vec<_> = info
                    .entries
                    .iter()
                    .map(|(name, data)| json!({ "name": name, "size": data.len() }))
                    .collect();
                println!(
                    "{}",
                    json!({
                        "ok": true,
                        "bundle": path.to_string_lossy(),
                        "manifest": info.manifest,
                        "entries": entries,
                        "signature": info.signature,
                        "bundle_size": info.bundle_size,
                    })
                );
            } else {
                println!("VQEA INSPECT {}", path.display());
                println!(
                    "{}",
                    serde_json::to_string_pretty(&info.manifest).unwrap_or_default()
                );
                println!("entries ({}):", info.entries.len());
                for (name, data) in &info.entries {
                    println!("  {:>10}  {name}", data.len());
                }
                println!("signature: {} (verified)", info.signature);
            }
            0
        }
        Err(err) => {
            eprintln!("vqeaf vqea inspect: {err}");
            1
        }
    }
}

fn extract(args: &[String], json_output: bool) -> i32 {
    let parsed = match parse(args, &["output"], &["unlimited"]) {
        Ok(parsed) => parsed,
        Err(err) => {
            eprintln!("vqeaf vqea extract: {err}");
            return 2;
        }
    };
    let Some(bundle) = parsed.positional.first() else {
        eprintln!("vqeaf vqea extract: missing <bundle>");
        return 2;
    };
    let Some(output) = parsed.value("output") else {
        eprintln!("vqeaf vqea extract: --output is required");
        return 2;
    };
    let limits = limits(parsed.flag("unlimited"));
    let data = match read_bundle_file(Path::new(bundle)) {
        Ok(data) => data,
        Err(err) => {
            eprintln!("vqeaf vqea extract: {err}");
            return 1;
        }
    };
    match extract_bundle(&data, Path::new(output), &limits) {
        Ok(written) => {
            if json_output {
                println!(
                    "{}",
                    json!({ "ok": true, "output": output, "files": written })
                );
            } else {
                println!("extracted {} files to {output}", written.len());
                for name in written {
                    println!("  {name}");
                }
            }
            0
        }
        Err(err) => {
            eprintln!("vqeaf vqea extract: {err}");
            1
        }
    }
}

fn library(args: &[String], json_output: bool) -> i32 {
    let parsed = match parse(args, &["library-dir"], &[]) {
        Ok(parsed) => parsed,
        Err(err) => {
            eprintln!("vqeaf vqea library: {err}");
            return 2;
        }
    };
    let found = if let Some(dir) = parsed.value("library-dir") {
        let path = PathBuf::from(dir);
        if path.is_dir() {
            Some(path)
        } else {
            None
        }
    } else {
        find_root(Path::new(".")).and_then(|root| default_library_dir(&root))
    };
    if json_output {
        println!(
            "{}",
            json!({ "library": found.as_ref().map(|p| p.to_string_lossy()) })
        );
    } else {
        match found {
            Some(path) => println!("{}", path.display()),
            None => println!("none"),
        }
    }
    0
}
