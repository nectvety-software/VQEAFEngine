//! `vqeaf doctor` — report whether this checkout can build QEAPP packages.
//!
//! Doctor only reads files and runs `--version`-style probes. It never builds,
//! installs or downloads anything.

use std::fmt;
use std::path::{Path, PathBuf};
use std::process::Command;

use serde_json::json;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CheckStatus {
    Ok,
    Warn,
    Missing,
}

impl CheckStatus {
    pub fn as_str(self) -> &'static str {
        match self {
            CheckStatus::Ok => "ok",
            CheckStatus::Warn => "warn",
            CheckStatus::Missing => "missing",
        }
    }
}

#[derive(Debug, Clone)]
pub struct Check {
    pub name: String,
    pub status: CheckStatus,
    pub detail: String,
}

impl Check {
    fn ok(name: impl Into<String>, detail: impl Into<String>) -> Self {
        Check { name: name.into(), status: CheckStatus::Ok, detail: detail.into() }
    }

    fn warn(name: impl Into<String>, detail: impl Into<String>) -> Self {
        Check { name: name.into(), status: CheckStatus::Warn, detail: detail.into() }
    }

    fn missing(name: impl Into<String>, detail: impl Into<String>) -> Self {
        Check { name: name.into(), status: CheckStatus::Missing, detail: detail.into() }
    }
}

#[derive(Debug, Clone)]
pub struct DoctorReport {
    pub root: Option<PathBuf>,
    pub checks: Vec<Check>,
}

impl DoctorReport {
    pub fn run(start: &Path) -> Self {
        let root = find_root(start);
        let mut checks = Vec::new();
        match &root {
            Some(path) => checks.push(Check::ok(
                "repository root",
                path.display().to_string(),
            )),
            None => checks.push(Check::missing(
                "repository root",
                format!(
                    "sdk/cli/qeaf.py not found upward from {}",
                    start.display()
                ),
            )),
        }
        if let Some(root) = &root {
            let required = [
                ("QEAF SDK CLI", "sdk/cli/qeaf.py"),
                ("VQEA tool", "sdk/cli/vqea.py"),
                ("QEN format", "sdk/compiler/qen.py"),
                ("QEN linker", "sdk/compiler/qenlink.py"),
                ("Rust compiler bridge", "sdk/compiler/qenrust.py"),
                ("ABI header", "framework/application_api/qeaf_api.h"),
                ("Rust QEAPP template", "template_qeapp_rust/manifest.json"),
                ("Cargo workspace", "Cargo.toml"),
            ];
            for (name, rel) in required {
                checks.push(file_check(name, root, rel, CheckStatus::Missing));
            }
            checks.push(file_check(
                "QEAF simulator",
                root,
                "build/qeapp-simulator/qeaf-sim.exe",
                CheckStatus::Warn,
            ));
            checks.push(python_check(root));
            checks.push(program_check("rustc", &["rustc", "--version"], CheckStatus::Missing));
            checks.push(program_check("cargo", &["cargo", "--version"], CheckStatus::Missing));
            checks.push(program_check("zig", &["zig", "version"], CheckStatus::Warn));
            checks.push(rust_targets_check());
        }
        DoctorReport { root, checks }
    }

    pub fn required_ok(&self) -> bool {
        !self.checks.iter().any(|c| c.status == CheckStatus::Missing)
    }

    pub fn to_json(&self) -> serde_json::Value {
        json!({
            "root": self.root.as_ref().map(|p| p.to_string_lossy()),
            "ok": self.required_ok(),
            "checks": self.checks.iter().map(|c| json!({
                "name": c.name,
                "status": c.status.as_str(),
                "detail": c.detail,
            })).collect::<Vec<_>>(),
        })
    }
}

impl fmt::Display for DoctorReport {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        writeln!(f, "VQEAF DOCTOR")?;
        for check in &self.checks {
            writeln!(
                f,
                "[{:<7}] {:<20} {}",
                check.status.as_str(),
                check.name,
                check.detail
            )?;
        }
        if self.required_ok() {
            writeln!(f, "result: OK")
        } else {
            writeln!(f, "result: MISSING COMPONENTS")
        }
    }
}

/// Walk upward until the QEAF SDK marker is found.
pub fn find_root(start: &Path) -> Option<PathBuf> {
    let mut dir = if start.is_file() {
        start.parent()?.to_path_buf()
    } else {
        start.to_path_buf()
    };
    loop {
        if dir.join("sdk").join("cli").join("qeaf.py").is_file() {
            return Some(dir);
        }
        if !dir.pop() {
            return None;
        }
    }
}

fn file_check(name: &str, root: &Path, rel: &str, absent: CheckStatus) -> Check {
    let path = root.join(rel);
    if path.is_file() {
        Check::ok(name, rel)
    } else {
        Check { name: name.to_string(), status: absent, detail: format!("{rel} not found") }
    }
}

fn program_check(name: &str, cmd: &[&str], absent: CheckStatus) -> Check {
    let output = Command::new(cmd[0]).args(&cmd[1..]).output();
    match output {
        Ok(out) if out.status.success() => {
            let text = String::from_utf8_lossy(&out.stdout);
            let line = text.lines().next().unwrap_or("").trim();
            Check::ok(name, line.to_string())
        }
        Ok(out) => {
            let text = String::from_utf8_lossy(&out.stderr);
            Check { name: name.to_string(), status: absent, detail: text.lines().next().unwrap_or("command failed").trim().to_string() }
        }
        Err(err) => Check { name: name.to_string(), status: absent, detail: err.to_string() },
    }
}

fn python_check(root: &Path) -> Check {
    let mut candidates: Vec<PathBuf> = Vec::new();
    candidates.push(root.join(".venv").join("Scripts").join("python.exe"));
    candidates.push(root.join(".venv").join("bin").join("python"));
    for name in ["python3", "python"] {
        if let Ok(out) = Command::new(name).arg("--version").output() {
            if out.status.success() {
                let text = String::from_utf8_lossy(&out.stdout);
                let line = text.lines().next().unwrap_or("").trim();
                return Check::ok("python", format!("{line} ({name})"));
            }
        }
    }
    for path in candidates {
        if path.is_file() {
            if let Ok(out) = Command::new(&path).arg("--version").output() {
                let text = String::from_utf8_lossy(&out.stdout);
                let line = text.lines().next().unwrap_or("").trim();
                return Check::ok("python", format!("{line} ({})", path.display()));
            }
        }
    }
    Check::warn("python", "no python3/python found")
}

fn rust_targets_check() -> Check {
    let output = Command::new("rustup").args(["target", "list", "--installed"]).output();
    match output {
        Ok(out) if out.status.success() => {
            let text = String::from_utf8_lossy(&out.stdout);
            let wanted = ["x86_64-unknown-none", "aarch64-unknown-none"];
            let missing: Vec<&str> = wanted
                .iter()
                .copied()
                .filter(|target| !text.lines().any(|line| line.trim() == *target))
                .collect();
            if missing.is_empty() {
                Check::ok("Rust targets", wanted.join(", "))
            } else {
                Check::warn(
                    "Rust targets",
                    format!("missing {} (rustup target add ...)", missing.join(", ")),
                )
            }
        }
        Ok(_) => Check::warn("Rust targets", "rustup target list failed"),
        Err(err) => Check::warn("Rust targets", format!("rustup unavailable: {err}")),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn finds_root_upward() {
        let dir = std::env::temp_dir().join(format!("vqeaf-doctor-{}", std::process::id()));
        let nested = dir.join("a").join("b");
        std::fs::create_dir_all(dir.join("sdk").join("cli")).unwrap();
        std::fs::create_dir_all(&nested).unwrap();
        std::fs::write(dir.join("sdk").join("cli").join("qeaf.py"), b"").unwrap();
        assert_eq!(find_root(&nested), Some(dir.clone()));
        assert_eq!(find_root(&dir), Some(dir.clone()));
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn report_renders() {
        let dir = std::env::temp_dir().join(format!("vqeaf-doctor-empty-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let report = DoctorReport::run(&dir);
        assert!(report.root.is_none());
        assert!(!report.required_ok());
        let text = report.to_string();
        assert!(text.contains("VQEAF DOCTOR"));
        assert!(text.contains("MISSING COMPONENTS"));
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
