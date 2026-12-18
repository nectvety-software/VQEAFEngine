"""C11/Rust parity tests for the permissions library.

`framework/application_api/qeaf_permissions.h` and
`libs/permissions/rust/permissions.rs` model the same catalog: the six
capabilities LinuxViolet's ABI v9 actually grants (from the manifest bitmask)
plus the install-time / runtime / special permissions a richer OS surface
would expose.

`permissions_probe/probe.c` and `permissions_probe/harness.rs` print the
catalog and the same policy decisions; the traces must match line by line.
The C probe additionally exercises the ABI `request_permission` wrapper, and
that line is prefixed `c-only ` because Rust has no call table.

What is covered:
  * the header compiles with zig `-Wall -Wextra -Werror` and the Rust
    reference builds with rustc `-D warnings`;
  * both catalogs agree on every entry, bit, group, class and policy flag;
  * unknown permissions never grant, and modelled-but-unavailable ones stay
    unavailable;
  * one-time, privacy-indicator, Settings-only and auto-reset rules;
  * static source checks: header-only C11, Rust without std/alloc/panic.
"""
from __future__ import annotations

import importlib.util
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
API = REPO / "framework" / "application_api"
HEADER = API / "qeaf_permissions.h"
PERM_RS = REPO / "libs" / "permissions" / "rust" / "permissions.rs"
PROBE_DIR = Path(__file__).resolve().parent / "permissions_probe"
PROBE_C = PROBE_DIR / "probe.c"
HARNESS = PROBE_DIR / "harness.rs"
TOOL = REPO / "sdk" / "tools" / "vqe.py"


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_permissions_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


def _rustc():
    found = shutil.which("rustc")
    if found:
        return found
    cargo = Path.home() / ".cargo" / "bin" / ("rustc.exe" if sys.platform == "win32" else "rustc")
    if cargo.is_file():
        return str(cargo)
    return None


def _run(cmd, what):
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                          timeout=180)
    if proc.returncode != 0:
        raise AssertionError("%s failed (rc=%d)\ncmd: %s\nstdout:\n%s\nstderr:\n%s"
                             % (what, proc.returncode, " ".join(cmd),
                                proc.stdout, proc.stderr.strip()))
    return proc


class PermissionsSourceTests(unittest.TestCase):
    """Static checks that need neither zig nor rustc."""

    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_PERMISSIONS_H", text)
        self.assertIn("static inline", text)
        self.assertIn("QEAF_PERM_CATALOG_COUNT", text)
        self.assertIn("qeaf_perm_request(", text)
        # Header-only package: no external definitions required.
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")

    def test_rust_is_no_std_without_panics(self):
        text = PERM_RS.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+std\b")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+alloc\b")
        self.assertNotRegex(text, r"\bpanic!\s*\(")
        self.assertNotRegex(text, r"\.expect\s*\(")
        self.assertNotIn(".unwrap(", text)
        self.assertNotIn("f32", text)
        self.assertNotIn("f64", text)
        self.assertIn("pub static CATALOG", text)

    def test_c_and_rust_share_names(self):
        header = HEADER.read_text(encoding="utf-8")
        rust = PERM_RS.read_text(encoding="utf-8")
        for name in ("UI_DISPLAY", "STORAGE_READ", "STORAGE_WRITE_APP",
                     "INPUT_RECEIVE", "MEDIA_READ", "NET_INTERNET",
                     "CLASS_INSTALL", "CLASS_RUNTIME", "CLASS_SPECIAL",
                     "GROUP_DISPLAY", "GROUP_CAMERA", "GROUP_SPECIAL",
                     "AUTO_RESET_DAYS"):
            self.assertIn("QEAF_PERM_" + name, header)
            self.assertIn("pub const " + name, rust)

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_permissions.h"\n'
                        'int probe(void) { return (int)QEAF_PERM_CATALOG_COUNT; }\n')
        with tempfile.TemporaryDirectory(prefix="permissions-fs-") as tmpname:
            tmp = Path(tmpname)
            probe = tmp / "probe.c"
            probe.write_text(probe_source, encoding="utf-8")
            for target, extra in (("x86_64-linux-gnu", []),
                                  ("aarch64-linux-musl", ["-mstrict-align"])):
                with self.subTest(target=target):
                    obj = tmp / (target + ".o")
                    proc = subprocess.run(
                        [_zig(), "cc", "-target", target, "-fPIC",
                         "-ffreestanding", "-fno-stack-protector",
                         "-fno-jump-tables", "-O2", "-std=c11", "-Wall",
                         "-Wextra", "-Werror"] + extra +
                        ["-I", str(API), "-c", str(probe), "-o", str(obj)],
                        capture_output=True, text=True, encoding="utf-8",
                        errors="replace")
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


_TRACES = {}


def _c_trace():
    if "c" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="permissions-c-") as tmpname:
            tmp = Path(tmpname)
            exe = tmp / ("probe.exe" if sys.platform == "win32" else "probe")
            cmd = [_zig(), "cc", "-std=c11", "-Wall", "-Wextra", "-Werror"]
            if sys.platform == "win32":
                cmd += ["-target", "x86_64-windows-gnu"]
            cmd += ["-I", str(API), str(PROBE_C), "-o", str(exe)]
            _run(cmd, "zig cc probe.c")
            _TRACES["c"] = _run([str(exe)], "run C probe").stdout
    return _TRACES["c"]


def _rust_trace():
    if "rust" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="permissions-rs-") as tmpname:
            tmp = Path(tmpname)
            shutil.copyfile(PERM_RS, tmp / "permissions.rs")
            shutil.copyfile(HARNESS, tmp / "main.rs")
            exe = tmp / ("rust_probe.exe" if sys.platform == "win32" else "rust_probe")
            cmd = [_rustc(), "--edition", "2021", "-O", "-D", "warnings",
                   str(tmp / "main.rs"), "-o", str(exe)]
            _run(cmd, "rustc harness.rs")
            _TRACES["rust"] = _run([str(exe)], "run Rust harness").stdout
    return _TRACES["rust"]


class PermissionsTraceTests(unittest.TestCase):
    def test_c_and_rust_traces_are_identical(self):
        c_lines = _c_trace().splitlines()
        rust_lines = _rust_trace().splitlines()
        shared = [line for line in c_lines if not line.startswith("c-only ")]
        self.assertEqual(shared, rust_lines)
        self.assertEqual(c_lines[-1], "ALL PASS")

    def test_abi_request_wrapper(self):
        c_lines = _c_trace().splitlines()
        c_only = [line for line in c_lines if line.startswith("c-only ")]
        self.assertEqual(c_only, ["c-only request ok=0 denied=-1 null=-1"])


if __name__ == "__main__":
    unittest.main()
