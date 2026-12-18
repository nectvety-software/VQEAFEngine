"""C11/Rust parity tests for the Google Fonts library.

`framework/application_api/qeaf_fonts.h` and `libs/fonts/rust/fonts.rs` carry
the same glyph data and rasterizer. `fonts_probe/probe.c` and
`fonts_probe/harness.rs` drive the same 90 draws (15 families x 3 weights x
sizes 24/48) plus Cuneiform, fallback, coverage, clamp, clip and helper checks,
printing a trace with the visible RGB565 canvas hash (FNV-1a) per draw.

The tests:

  * compile and run the C probe with zig (`-std=c11 -Wall -Wextra -Werror`);
  * compile and run the Rust harness with rustc against a copy of fonts.rs;
  * require both traces to be identical line for line;
  * check the sources on their own (header-only C11, Rust `no_std` without
    panic paths, identical embedded base64 font blob);
  * document that embedding the Google Fonts data is the intentional exception
    for this font library.
"""
from __future__ import annotations

import base64
import importlib.util
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
API = REPO / "framework" / "application_api"
HEADER = API / "qeaf_fonts.h"
FONTS_RS = REPO / "libs" / "fonts" / "rust" / "fonts.rs"
GENERATOR = REPO / "libs" / "fonts" / "generate.py"
DOC = REPO / "docs" / "FONTS_LIBRARY.md"
PROBE_DIR = Path(__file__).resolve().parent / "fonts_probe"
PROBE_C = PROBE_DIR / "probe.c"
HARNESS = PROBE_DIR / "harness.rs"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

BLOB_BYTES = 4824649
BLOB_B64_CHARS = 6432868
TRACE_LINES = 2 + 90 + 7


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_fonts_tool", TOOL)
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


def _run(cmd, what, timeout=300):
    proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace",
                          timeout=timeout)
    if proc.returncode != 0:
        raise AssertionError("%s failed (rc=%d)\ncmd: %s\nstdout:\n%s\nstderr:\n%s"
                             % (what, proc.returncode, " ".join(cmd),
                                proc.stdout, proc.stderr.strip()))
    return proc


def _b64_blob_c(text):
    start = text.index("static const char qeaf_fonts_blob_b64[] =")
    end = text.index(";", start)
    return "".join(re.findall(r'"([A-Za-z0-9+/=]+)"', text[start:end]))


def _b64_blob_rust(text):
    marker = 'const BLOB_B64: &[u8] = b"\\'
    start = text.index(marker) + len(marker)
    end = text.index('";', start)
    body = text[start:end].replace("\\\r\n", "").replace("\\\n", "")
    body = body.replace("\r", "").replace("\n", "")
    return body


class FontsSourceTests(unittest.TestCase):
    """Static checks that need neither zig nor rustc."""

    def test_header_is_header_only_c11_with_embedded_font_blob(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_FONTS_H", text)
        self.assertIn("static inline", text)
        self.assertIn("#include \"qeaf_api.h\"", text)
        self.assertIn("#define QEAF_FONTS_FAMILY_COUNT 15", text)
        self.assertIn("#define QEAF_FONTS_WEIGHT_COUNT 3", text)
        self.assertIn("#define QEAF_FONTS_CHARSET_COUNT 1669u", text)
        self.assertIn("#define QEAF_FONTS_FACE_COUNT 45u", text)
        self.assertIn("#define QEAF_FONTS_DATA_FACE_COUNT 42u", text)
        self.assertIn("/* @generated fonts data begin */", text)
        self.assertIn("/* @generated fonts data end */", text)
        self.assertIn("qeaf_fonts_draw_text(", text)
        self.assertIn("qeaf_fonts_measure(", text)
        # Header-only package: no non-inline function declarations.
        self.assertNotRegex(text, r'(?m)^\s*extern\s+"C"\s*[A-Za-z_].*\(\s*\)\s*;')

    def test_rust_is_no_std_without_panics(self):
        text = FONTS_RS.read_text(encoding="utf-8")
        self.assertIn("use crate::qeapp_sdk::api::ApiV6;", text)
        self.assertNotRegex(text, r'(?m)^\s*(?:use|extern crate)\s+std\b')
        self.assertNotRegex(text, r'(?m)^\s*(?:use|extern crate)\s+alloc\b')
        self.assertNotIn("extern crate alloc", text)
        self.assertNotRegex(text, r'\bpanic!\s*\(')
        self.assertNotRegex(text, r'\.expect\s*\(')
        self.assertNotIn(".unwrap(", text)
        self.assertNotIn("f32", text)
        self.assertNotIn("f64", text)
        self.assertIn("pub fn draw_text(", text)
        self.assertIn("pub fn measure(", text)
        self.assertIn("const CHARSET_COUNT: usize = 1669;", text)
        self.assertIn("const FACE_COUNT: usize = 45;", text)
        self.assertIn("const DATA_FACE_COUNT: usize = 42;", text)
        self.assertIn("// @generated fonts data begin", text)
        self.assertIn("// @generated fonts data end", text)

    def test_c_and_rust_embed_the_same_font_blob(self):
        header = HEADER.read_text(encoding="utf-8")
        rust = FONTS_RS.read_text(encoding="utf-8")
        c_b64 = _b64_blob_c(header)
        rs_b64 = _b64_blob_rust(rust)
        self.assertEqual(c_b64, rs_b64)
        self.assertEqual(len(c_b64), BLOB_B64_CHARS)
        raw = base64.b64decode(c_b64)
        self.assertEqual(len(raw), BLOB_BYTES)

    def test_embedding_is_documented_as_the_font_library_exception(self):
        self.assertTrue(GENERATOR.is_file())
        self.assertTrue(DOC.is_file())
        doc = DOC.read_text(encoding="utf-8")
        self.assertIn("org.vqeafengine.fonts", doc)
        self.assertIn("ngoại lệ", doc)
        self.assertIn("1669", doc)
        self.assertIn("4 824 649", doc)


_TRACES = {}


def _c_trace():
    """Compiles and runs probe.c with -Wall -Wextra -Werror, once per process."""
    if "c" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="fonts-c-") as tmpname:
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
    """Builds and runs harness.rs + fonts.rs with rustc, once per process."""
    if "rust" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="fonts-rs-") as tmpname:
            tmp = Path(tmpname)
            shutil.copyfile(FONTS_RS, tmp / "fonts.rs")
            shutil.copyfile(HARNESS, tmp / "main.rs")
            exe = tmp / ("rust_probe.exe" if sys.platform == "win32" else "rust_probe")
            cmd = [_rustc(), "--edition", "2021", "-O", "-D", "warnings",
                   str(tmp / "main.rs"), "-o", str(exe)]
            _run(cmd, "rustc harness.rs")
            _TRACES["rust"] = _run([str(exe)], "run Rust harness").stdout
    return _TRACES["rust"]


class _TraceChecks:
    """Shared assertions on one probe trace."""

    def test_trace_shape_and_expected_values(self):
        lines = self.lines
        self.assertEqual(len(lines), TRACE_LINES)
        self.assertEqual(
            lines[0],
            "api count=15/3 default=2 line24=36 base24=29 cap24=17")
        self.assertEqual(
            lines[1],
            "api find=1/5/-1 label=Google Sans Flex/Bitcount Single scaled=24/36")
        draws = [l for l in lines if l.startswith("draw ")]
        self.assertEqual(len(draws), 90)
        for line in draws:
            fields = dict(part.split("=", 1) for part in line.split()[1:] if "=" in part)
            self.assertEqual(fields["measure"], fields["ret"], line)
            self.assertNotEqual(fields["nz"], "0", line)
            self.assertRegex(fields["canvas"], r"^[0-9a-f]{16}$")
        cuneiform = dict(part.split("=", 1) for part in lines[-7].split()[1:] if "=" in part)
        self.assertEqual(cuneiform["measure"], cuneiform["ret"], lines[-7])
        self.assertNotEqual(cuneiform["nz"], "0", lines[-7])
        self.assertRegex(cuneiform["canvas"], r"^[0-9a-f]{16}$")
        self.assertTrue(lines[-6].startswith("fallback none=23 roboto=61 draw=61 nz="))
        self.assertEqual(
            lines[-5],
            "supports ubuntu A=1 bitcount A=1 bitcount viet=0")
        self.assertEqual(
            lines[-4],
            "supports cuneiform noto=1 ubuntu=0 noto_latin=1 viet_ubuntu=0 be_vietnam=1")
        self.assertEqual(lines[-3], "clamp tiny=1 big=349")
        self.assertEqual(lines[-2], "clip ret=53 nz=364 blits=93")
        self.assertEqual(lines[-1], "extra missing=3 advA=15")


@unittest.skipUnless(_zig(), "zig toolchain not available for C probe")
class FontsCTests(_TraceChecks, unittest.TestCase):
    """Builds and runs fonts_probe/probe.c with -Wall -Wextra -Werror."""

    @classmethod
    def setUpClass(cls):
        cls.lines = _c_trace().splitlines()


@unittest.skipUnless(_rustc(), "rustc not available for Rust harness")
class FontsRustTests(_TraceChecks, unittest.TestCase):
    """Builds and runs fonts_probe/harness.rs against libs/fonts/rust/fonts.rs."""

    @classmethod
    def setUpClass(cls):
        cls.lines = _rust_trace().splitlines()


@unittest.skipUnless(_zig() and _rustc(), "need zig and rustc for the parity test")
class FontsParityTests(unittest.TestCase):
    """C and Rust traces must be identical line for line."""

    def test_c_and_rust_traces_are_identical(self):
        c_out = _c_trace()
        rs_out = _rust_trace()
        self.assertEqual(c_out.splitlines(), rs_out.splitlines())
        self.assertEqual(c_out.replace("\r\n", "\n"), rs_out.replace("\r\n", "\n"))


if __name__ == "__main__":
    unittest.main(verbosity=2)
