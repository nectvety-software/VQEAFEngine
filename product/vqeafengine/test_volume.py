"""C11/Rust parity tests for the volume HUD library.

`framework/application_api/qeaf_volume.h` and `libs/volume/rust/volume.rs`
implement the same state machine (LinuxViolet's `nv_volume_*` overlay plus
`volume-set`). `volume_probe/probe.c` and `volume_probe/harness.rs` drive the
same scenario against both and print a trace: one `check <name> ok` line per
assertion, the hardware `apply` log, and an FNV-1a hash of every draw call.

The tests:

  * compile and run the C probe with zig (`-std=c11 -Wall -Wextra -Werror`);
  * compile and run the Rust harness with rustc, against a copy of volume.rs;
  * require both traces to be identical (line endings normalised) and end in
    `ALL PASS`, with the expected draw hashes and apply logs;
  * check the sources on their own (no toolchain needed): Rust stays `no_std`
    with no panic paths or embedded fonts, header stays header-only C11.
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
HEADER = API / "qeaf_volume.h"
VOLUME_RS = REPO / "libs" / "volume" / "rust" / "volume.rs"
PROBE_DIR = Path(__file__).resolve().parent / "volume_probe"
PROBE_C = PROBE_DIR / "probe.c"
HARNESS = PROBE_DIR / "harness.rs"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_CHECKS = 147

# Everything in the trace that is not a `check ... ok` line, in order.
EXPECTED_TRACE_LINES = [
    "applies focus n=6",
    "apply 0 stream=0 level=50",
    "apply 1 stream=0 level=50",
    "apply 2 stream=1 level=75",
    "apply 3 stream=1 level=50",
    "apply 4 stream=1 level=60",
    "apply 5 stream=1 level=60",
    "applies buttons n=6",
    "apply 0 stream=0 level=0",
    "apply 1 stream=1 level=0",
    "apply 2 stream=0 level=40",
    "apply 3 stream=1 level=60",
    "apply 4 stream=1 level=0",
    "apply 5 stream=1 level=60",
    "draw inactive rects=0 texts=0 hash=14650fb0739d0383",
    "applies collapsed n=10",
    "apply 0 stream=0 level=0",
    "apply 1 stream=1 level=0",
    "apply 2 stream=0 level=40",
    "apply 3 stream=1 level=60",
    "apply 4 stream=1 level=0",
    "apply 5 stream=1 level=60",
    "apply 6 stream=0 level=0",
    "apply 7 stream=1 level=0",
    "apply 8 stream=0 level=40",
    "apply 9 stream=1 level=60",
    "applies unmute_default n=2",
    "apply 0 stream=0 level=50",
    "apply 1 stream=1 level=50",
    "draw collapsed rects=117 texts=1 hash=f646def80ab70f62",
    "draw collapsed_muted rects=130 texts=1 hash=99b5909211b75ba7",
    "draw expanded rects=109 texts=2 hash=b0613f68af84a1da",
    "draw expanded_muted_dnd rects=109 texts=2 hash=657d0210a360333b",
    "draw collapsed_call rects=106 texts=1 hash=129e7a60e398afc3",
    "ALL PASS",
]


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_volume_tool", TOOL)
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


def _trace_lines(stdout):
    # C printf and Rust println! differ only in line endings on Windows.
    return stdout.splitlines()


class VolumeSourceTests(unittest.TestCase):
    """Static checks that need neither zig nor rustc."""

    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn('#ifndef VQEAF_QEAF_VOLUME_H', text)
        self.assertIn('static inline', text)
        self.assertIn('QEAF_VOL_STREAM_MEDIA', text)
        self.assertIn('#define QEAF_VOL_LABEL_MUTE "Im lặng"', text)
        self.assertIn('qeaf_vol_draw(', text)
        # Header-only package: no external definitions required.
        self.assertNotRegex(text, r'(?m)^\s*extern\s+"C"\s*[A-Za-z_].*\(\s*\)\s*;')
        # Labels are data; the library itself carries no font bytes.
        self.assertNotIn("glyph_data", text)
        self.assertNotRegex(text, r'static const uint8_t\s+\w*(?:font|glyph|bitmap)\w*\[\s*\]')

    def test_rust_is_no_std_without_panics_or_fonts(self):
        text = VOLUME_RS.read_text(encoding="utf-8")
        # Module shape (no crate attribute): core-only, no std / alloc imports.
        self.assertIn("use core::", text)
        self.assertNotRegex(text, r'(?m)^\s*(?:use|extern crate)\s+std\b')
        self.assertNotRegex(text, r'(?m)^\s*(?:use|extern crate)\s+alloc\b')
        self.assertNotIn("extern crate alloc", text)
        self.assertNotRegex(text, r'\bpanic!\s*\(')
        self.assertNotRegex(text, r'\.expect\s*\(')
        self.assertNotIn("f32", text)
        self.assertNotIn("f64", text)
        self.assertNotIn(".unwrap(", text)
        self.assertNotIn("from_utf8(", text)
        self.assertNotIn("from_utf8_unchecked(", text)
        # No pixel font: text goes through the Renderer trait.
        self.assertIn("trait Renderer", text)
        self.assertIn("fn text(", text)
        self.assertIn('LABEL_MUTE: &str = "Im lặng"', text)
        self.assertIn('LABEL_DND: &str = "Không làm phiền"', text)
        self.assertNotRegex(text, r'const [A-Z_]*FONT[A-Z_]*\s*:\s*\[u8')

    def test_c_and_rust_share_names(self):
        header = HEADER.read_text(encoding="utf-8")
        rust = VOLUME_RS.read_text(encoding="utf-8")
        for name in ("HOLD_DELAY_MS", "HOLD_REPEAT_MS", "HIDE_MS", "HIDE_EXPANDED_MS",
                     "KEY_VOLUME_DOWN", "KEY_VOLUME_UP", "DEFAULT_LEVEL", "KEY_STEP"):
            self.assertIn("QEAF_VOL_" + name, header)
            self.assertIn("pub const " + name, rust)


_TRACES = {}


def _c_trace():
    """Compiles and runs probe.c with -Wall -Wextra -Werror, once per process."""
    if "c" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="volume-c-") as tmpname:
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
    """Builds and runs harness.rs + volume.rs with rustc, once per process."""
    if "rust" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="volume-rs-") as tmpname:
            tmp = Path(tmpname)
            shutil.copyfile(VOLUME_RS, tmp / "volume.rs")
            shutil.copyfile(HARNESS, tmp / "main.rs")
            exe = tmp / ("rust_probe.exe" if sys.platform == "win32" else "rust_probe")
            cmd = [_rustc(), "--edition", "2021", "-O", "-D", "warnings",
                   str(tmp / "main.rs"), "-o", str(exe)]
            _run(cmd, "rustc harness.rs")
            _TRACES["rust"] = _run([str(exe)], "run Rust harness").stdout
    return _TRACES["rust"]


class _TraceChecks:
    """Shared assertions on one probe trace (mixed into the two classes)."""

    def test_all_checks_pass(self):
        checks = [l for l in self.lines if l.startswith("check ")]
        self.assertEqual(len(checks), EXPECTED_CHECKS)
        self.assertEqual([l for l in checks if not l.endswith(" ok")], [])

    def test_trace_matches_expected(self):
        rest = [l for l in self.lines if not l.startswith("check ")]
        self.assertEqual(rest, EXPECTED_TRACE_LINES)
        self.assertEqual(self.lines[-1], "ALL PASS")


@unittest.skipUnless(_zig(), "zig toolchain not available for C probe")
class VolumeCTests(_TraceChecks, unittest.TestCase):
    """Builds and runs volume_probe/probe.c with -Wall -Wextra -Werror."""

    @classmethod
    def setUpClass(cls):
        cls.stdout = _c_trace()
        cls.lines = _trace_lines(cls.stdout)


@unittest.skipUnless(_rustc(), "rustc not available for Rust harness")
class VolumeRustTests(_TraceChecks, unittest.TestCase):
    """Builds and runs volume_probe/harness.rs against libs/volume/rust/volume.rs."""

    @classmethod
    def setUpClass(cls):
        cls.stdout = _rust_trace()
        cls.lines = _trace_lines(cls.stdout)


@unittest.skipUnless(_zig() and _rustc(), "need zig and rustc for the parity test")
class VolumeParityTests(unittest.TestCase):
    """C and Rust traces must be identical line for line."""

    def test_c_and_rust_traces_are_identical(self):
        c_out = _c_trace()
        rs_out = _rust_trace()
        self.assertEqual(_trace_lines(c_out), _trace_lines(rs_out))
        # Raw bytes differ only by CRLF vs LF.
        self.assertEqual(c_out.replace("\r\n", "\n"), rs_out.replace("\r\n", "\n"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
