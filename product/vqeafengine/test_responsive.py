"""Host tests for the responsive layout / interaction library.

`qeaf_responsive.h` derives one LayoutMetrics from output pixels, physical DPI,
rotation transform, safe-area insets, orientation, window class and input kind,
then offers breakpoints, an adaptive grid, a state-preserving reflow diff and a
frame-pacing model (VSync deadline, touch latency, queue throttle).

The probe pins the numbers; this test also compiles the header freestanding
for both shipped targets with -Werror.
"""
from __future__ import annotations

import importlib.util
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
API = REPO / "framework" / "application_api"
HEADER = API / "qeaf_responsive.h"
PROBE = Path(__file__).resolve().parent / "responsive_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "dpi 1080/68mm=403 scale=644",
    "portrait 429x930 dpi=403 scale=644 portrait compact touch "
    "insets=0,25,0,357 safe=0,25 429x548",
    "native full=0,0 429x930 edge=0,0 429x573",
    "canvas scale=430 dp24=40 panel scale=644 dp24=60",
    "landscape 927x427 dpi=404 landscape expanded",
    "class 599=compact 600=medium 839=medium 840=expanded",
    "target touch=48 mouse=32 key=24 pad=32 slop touch=8 mouse=4",
    "grid columns=2 cell=208 rows=3 rect=0,45 429x324",
    "layout safe=0,25 429x548 gutter=16,24,32 content=64,25 300x548 "
    "full=0,25 429x548 cell2=0,157 208x100 dialog=16,149 397x300 modal=397",
    "nav portrait=bottom landscape=rail bar=56 rail=80",
    "ime dp=357 visible=1",
    "reflow bits=47 page=2 scroll=340 focus=4",
    "frame latency=8 overdue=1 throttle=1 deadline=1016 prio=ui",
    "frame dropped=1",
    "issue 1=Rotated screen clips buttons or the hit-test is offset",
    "present full 0,0 1080x2340 scale=98304 bars=0/0 screen=1",
    "present inset 32,90 1016x2201 bars=32/0 screen=0",
    "present fill 0,21 1080x2340 crop=0/138",
    "fullscreen-canvas 720x1560",
    "dynamic slow=90 changes=1",
    "dynamic fast=100 changes=2",
    "dynamic min=50",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_responsive_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class ResponsiveSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_RESPONSIVE_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_resp_update", "qeaf_resp_grid", "qeaf_resp_reflow",
                     "qeaf_resp_frame_begin", "qeaf_resp_should_throttle",
                     "qeaf_resp_issue", "qeaf_resp_content_rect",
                     "qeaf_resp_dialog_rect", "qeaf_resp_nav_mode",
                     "qeaf_resp_grid_cell", "qeaf_resp_ime_visible"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_breakpoints_and_insets_are_documented(self):
        text = HEADER.read_text(encoding="utf-8")
        for token in ("QEAF_RESP_COMPACT_MAX", "QEAF_RESP_MEDIUM_MAX",
                      "QEAF_RESP_TOUCH_DP", "QEAF_RESP_CHANGED_ORIENTATION",
                      "QEAF_RESP_ISSUE_IME", "qeaf_resp_frame_latency"):
            self.assertIn(token, text)

    def test_rust_port_exists(self):
        rust = Path(__file__).resolve().parents[2] / "libs" / "responsive" / "rust" / "responsive.rs"
        text = rust.read_text(encoding="utf-8")
        for part in ("pub fn update", "pub fn content_rect", "pub fn dialog_rect",
                     "pub fn nav_mode", "pub fn grid_cell", "pub fn frame_begin"):
            self.assertIn(part, text)
        self.assertNotIn("panic!(", text)


class ResponsiveProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="responsive-") as tmpname:
            tmp = Path(tmpname)
            exe = tmp / ("probe.exe" if sys.platform == "win32" else "probe")
            cmd = [self.zig, "cc", "-std=c11", "-Wall", "-Wextra", "-Werror"]
            if sys.platform == "win32":
                cmd += ["-target", "x86_64-windows-gnu"]
            cmd += ["-I", str(API), str(PROBE), "-o", str(exe)]
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  errors="replace", timeout=180)
            self.assertEqual(proc.returncode, 0, proc.stderr or proc.stdout)
            run = subprocess.run([str(exe)], capture_output=True, text=True,
                                 errors="replace", timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            lines = run.stdout.splitlines()
            for expected in EXPECTED_LINES:
                self.assertIn(expected, lines)
            self.assertEqual(lines[-1], "ALL PASS")

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_responsive.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_resp_metrics_t m;\n'
                        '    qeaf_resp_config_t c;\n'
                        '    for(unsigned i = 0; i < sizeof(c); i++) ((unsigned char *)&c)[i] = 0;\n'
                        '    m = qeaf_resp_update(&c);\n'
                        '    return (int)m.window_class;\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="responsive-fs-") as tmpname:
            tmp = Path(tmpname)
            probe = tmp / "probe.c"
            probe.write_text(probe_source, encoding="utf-8")
            for target, extra in (("x86_64-linux-gnu", []),
                                  ("aarch64-linux-musl", ["-mstrict-align"])):
                with self.subTest(target=target):
                    obj = tmp / (target + ".o")
                    proc = subprocess.run(
                        [self.zig, "cc", "-target", target, "-fPIC",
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
