"""C11/Rust parity tests for the ShoreUI model port.

`framework/application_api/qeaf_shore.h` and `libs/shore-ui/rust/shore_ui.rs`
implement the portable core of ShoreUI (terry65536/ShoreUI, MIT): tide,
timeline, sensor feed, light dimmer, keypad, responsive layout policy and the
RGB565 palette.

`shore_probe/probe.c` and `shore_probe/harness.rs` print the same trace; the
traces must match line by line. The header is also compiled freestanding for
both shipped targets with -Werror.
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
HEADER = API / "qeaf_shore.h"
SHORE_RS = REPO / "libs" / "shore-ui" / "rust" / "shore_ui.rs"
PROBE_DIR = Path(__file__).resolve().parent / "shore_probe"
PROBE_C = PROBE_DIR / "probe.c"
HARNESS = PROBE_DIR / "harness.rs"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "sin 0=0 256=256 512=0 768=-256",
    "tide 0 0:500 180:880 360:500 540:120 720:500 1080:500 1439:496",
    "tide 1 0:836 180:712 360:164 540:288 720:836 1080:164 1439:833",
    "tide 2 0:838 180:293 360:162 540:707 720:838 1080:162 1439:839",
    "next level=126 high=0 minute=21",
    "timeline count=7 min=170 max=860",
    "seek 250=2/927",
    "seek 500=3/666",
    "seek 750=5/1000",
    "seek 1000=6/550",
    "feed count=5 last=6 missing=1 duplicates=1 order=1,2,3",
    "light warm=560 cool=240 on=1",
    "keypad init=-12.30 value=-1230 valid=1",
    "keypad edit=-12.50 value=-1250 valid=1 commit=1 out=-1250",
    "layout 480x320 columns=1 pad=16 target=53 flags=50",
    "layout 480x240 columns=2 flags=49",
    "layout 160 round columns=1 pad=12 target=26 flags=14",
    "theme sand=EF5B/4C53 deep=08A4 textluma=31 contrast=792",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_shore_tool", TOOL)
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
                          timeout=600)
    if proc.returncode != 0:
        raise AssertionError("%s failed (rc=%d)\ncmd: %s\nstdout:\n%s\nstderr:\n%s"
                             % (what, proc.returncode, " ".join(cmd),
                                proc.stdout, proc.stderr.strip()))
    return proc


class ShoreSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_SHORE_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_shore_tide_level", "qeaf_shore_timeline_seek",
                     "qeaf_shore_feed_push", "qeaf_shore_light_warm",
                     "qeaf_shore_keypad_commit", "qeaf_shore_layout",
                     "qeaf_shore_theme"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_rust_is_no_std_without_panics(self):
        text = SHORE_RS.read_text(encoding="utf-8")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+std\b")
        self.assertNotRegex(text, r"(?m)^\s*(?:use|extern crate)\s+alloc\b")
        self.assertNotRegex(text, r"\bpanic!\s*\(")
        self.assertNotRegex(text, r"\.expect\s*\(")
        self.assertNotIn(".unwrap(", text)
        self.assertNotIn("f32", text)
        self.assertNotIn("f64", text)
        self.assertIn("pub struct Timeline", text)
        self.assertIn("pub struct Feed", text)

    def test_mirrors_shoreui_modules(self):
        text = HEADER.read_text(encoding="utf-8")
        for name in ("tide", "timeline", "feed", "light", "keypad", "layout",
                     "palette"):
            self.assertIn(name, text.lower())


_TRACES = {}


def _c_trace():
    if "c" not in _TRACES:
        with tempfile.TemporaryDirectory(prefix="shore-c-") as tmpname:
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
        with tempfile.TemporaryDirectory(prefix="shore-rs-") as tmpname:
            tmp = Path(tmpname)
            shutil.copyfile(SHORE_RS, tmp / "shore_ui.rs")
            shutil.copyfile(HARNESS, tmp / "main.rs")
            exe = tmp / ("rust_probe.exe" if sys.platform == "win32" else "rust_probe")
            cmd = [_rustc(), "--edition", "2021", "-O", "-D", "warnings",
                   str(tmp / "main.rs"), "-o", str(exe)]
            _run(cmd, "rustc harness.rs")
            _TRACES["rust"] = _run([str(exe)], "run Rust harness").stdout
    return _TRACES["rust"]


class ShoreTraceTests(unittest.TestCase):
    def test_c_and_rust_traces_are_identical(self):
        c_lines = _c_trace().splitlines()
        rust_lines = _rust_trace().splitlines()
        self.assertEqual(c_lines, rust_lines)
        self.assertEqual(c_lines[-1], "ALL PASS")
        for expected in EXPECTED_LINES:
            self.assertIn(expected, c_lines)

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_shore.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_shore_feed_t f;\n'
                        '    qeaf_shore_feed_init(&f);\n'
                        '    (void)qeaf_shore_feed_push(&f, 1, 10, 1);\n'
                        '    return (int)qeaf_shore_tide_level(0, 720);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="shore-fs-") as tmpname:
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
                        timeout=600)
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


if __name__ == "__main__":
    unittest.main()
