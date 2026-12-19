"""C11/Rust parity tests for the UI Moments animation engine.

`framework/application_api/qeaf_moments.h` and
`libs/moments/rust/moments.rs` implement the same integer core: easing curves,
a fixed-point spring, a looping/ping-pong tween and the 36-preset catalogue
from the UI Moments collection (github.com/guanno-ai/ui-moments).

`moments_probe/probe.c` and `moments_probe/harness.rs` print the same trace
(easing samples, spring steps, tween phases, every preset's metadata and phase
samples); the traces must match line by line.

Also covered: the header compiles freestanding for x86_64 and aarch64 with
-Werror, and the Rust reference builds with rustc -D warnings without std or
alloc.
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
HEADER = API / "qeaf_moments.h"
MOMENTS_RS = REPO / "libs" / "moments" / "rust" / "moments.rs"
PROBE_DIR = Path(__file__).resolve().parent / "moments_probe"
PROBE_C = PROBE_DIR / "probe.c"
HARNESS = PROBE_DIR / "harness.rs"
TOOL = REPO / "sdk" / "tools" / "vqe.py"


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_moments_tool", TOOL)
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


class MomentsSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_MOMENTS_H", text)
        self.assertIn("static inline", text)
        self.assertIn("QEAF_MOMENT_PRESET_COUNT", text)
        self.assertIn("qeaf_moment_spring_step", text)
        self.assertIn("qeaf_moment_phase_value", text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_rust_is_no_std_without_panics(self):
        text = MOMENTS_RS.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+std\b")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+alloc\b")
        self.assertNotRegex(text, r"\bpanic!\s*\(")
        self.assertNotRegex(text, r"\.expect\s*\(")
        self.assertNotIn(".unwrap(", text)
        self.assertNotIn("f32", text)
        self.assertNotIn("f64", text)
        self.assertIn("pub static PRESETS", text)
        self.assertIn("pub struct Spring", text)

    def test_c_and_rust_share_names(self):
        header = HEADER.read_text(encoding="utf-8")
        rust = MOMENTS_RS.read_text(encoding="utf-8")
        for name in ("EASE_LINEAR", "EASE_OUT_BACK", "EASE_IN_OUT_SINE",
                     "MOMENT_TOGGLE", "MOMENT_MOMENTARY", "MOMENT_LOOP"):
            self.assertIn("QEAF_" + name, header)
            self.assertIn("pub const " + name.replace("MOMENT_", ""), rust)


_TRACES = {}


def _c_trace():
    if "c" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="moments-c-") as tmpname:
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
        with tempfile.TemporaryDirectory(prefix="moments-rs-") as tmpname:
            tmp = Path(tmpname)
            shutil.copyfile(MOMENTS_RS, tmp / "moments.rs")
            shutil.copyfile(HARNESS, tmp / "main.rs")
            exe = tmp / ("rust_probe.exe" if sys.platform == "win32" else "rust_probe")
            cmd = [_rustc(), "--edition", "2021", "-O", "-D", "warnings",
                   str(tmp / "main.rs"), "-o", str(exe)]
            _run(cmd, "rustc harness.rs")
            _TRACES["rust"] = _run([str(exe)], "run Rust harness").stdout
    return _TRACES["rust"]


class MomentsTraceTests(unittest.TestCase):
    def test_c_and_rust_traces_are_identical(self):
        c_lines = _c_trace().splitlines()
        rust_lines = _rust_trace().splitlines()
        self.assertEqual(c_lines, rust_lines)
        self.assertEqual(c_lines[-1], "ALL PASS")
        presets = [line for line in c_lines if line.startswith("preset ")]
        self.assertEqual(len(presets), 36)

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_moments.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_moment_tween_t t;\n'
                        '    qeaf_moment_tween_init(&t, 100, 0, QEAF_EASE_OUT_BACK, 1, 0);\n'
                        '    return (int)qeaf_moment_tween_phase(&t);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="moments-fs-") as tmpname:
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
                        capture_output=True, text=True, errors="replace",
                        timeout=180)
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


if __name__ == "__main__":
    unittest.main()
