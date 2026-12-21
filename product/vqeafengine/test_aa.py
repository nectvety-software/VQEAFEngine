"""Host tests for the anti-aliasing upgrade.

Two layers are covered:

  * `qeaf_aa.h` - an offscreen RGB565 canvas with analytic coverage for discs
    and rounded rectangles and a Wu line, presented with one blit;
  * `qeaf_game3d.h` - the 2x2 coverage rasteriser (`qeaf_g3_fill_triangle_aa`)
    used by the mesh path when `renderer.aa` is set.

The probe renders into real buffers and checks that edges are partially
covered (not just on/off), that outside pixels stay untouched, that the canvas
is deterministic, that the 3D edge produces blended colours, and that a nearer
triangle still wins the depth test.

The 2D header is compiled freestanding for both shipped targets with -Werror.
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
HEADER = API / "qeaf_aa.h"
GAME3D = API / "qeaf_game3d.h"
PROBE = Path(__file__).resolve().parent / "aa_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "aa disc center=FFFF edge=39C7 outside=0000 corner=0000 full=172 partial=44",
    "aa rect center=F800 outside=0000 full=208 partial=28",
    "aa line painted=55",
    "aa hash=216D5FD9",
    "3d aa colors=3 flat colors=1",
    "3d covered=670 depth_center=1013",
    "3d near=0FC0 before=F000 depth=3000",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_aa_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class AASourceTests(unittest.TestCase):
    def test_canvas_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_AA_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_aa_disc", "qeaf_aa_round_rect", "qeaf_aa_line",
                     "qeaf_aa_blit", "qeaf_aa_coverage"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_3d_renderer_has_coverage_path(self):
        text = GAME3D.read_text(encoding="utf-8")
        self.assertIn("qeaf_g3_fill_triangle_aa", text)
        self.assertIn("int32_t aa;", text)
        self.assertIn("r->aa = 1;", text)


class AAProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="aa-") as tmpname:
            tmp = Path(tmpname)
            exe = tmp / ("probe.exe" if sys.platform == "win32" else "probe")
            cmd = [self.zig, "cc", "-std=c11", "-Wall", "-Wextra", "-Werror"]
            if sys.platform == "win32":
                cmd += ["-target", "x86_64-windows-gnu"]
            cmd += ["-I", str(API), str(PROBE), "-o", str(exe)]
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  errors="replace", timeout=600)
            self.assertEqual(proc.returncode, 0, proc.stderr or proc.stdout)
            run = subprocess.run([str(exe)], capture_output=True, text=True,
                                 errors="replace", timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            lines = run.stdout.splitlines()
            for expected in EXPECTED_LINES:
                self.assertIn(expected, lines)
            self.assertEqual(lines[-1], "ALL PASS")

    def test_header_compiles_freestanding_for_both_targets(self):
        probe_source = ('#include "qeaf_aa.h"\n'
                        'int probe(void) {\n'
                        '    static uint16_t pixels[16 * 16];\n'
                        '    qeaf_aa_canvas_t c = qeaf_aa_canvas(pixels, 16, 16, 16);\n'
                        '    qeaf_aa_clear(&c, 0);\n'
                        '    qeaf_aa_disc(&c, 8, 8, 5, 0xFFFF);\n'
                        '    qeaf_aa_round_rect(&c, 2, 2, 12, 8, 3, 0xF800);\n'
                        '    qeaf_aa_line(&c, 0, 0, 15, 15, 0x07E0);\n'
                        '    return (int)pixels[8 * 16 + 8];\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="aa-fs-") as tmpname:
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
                        timeout=600)
                    self.assertEqual(
                        proc.returncode, 0,
                        "freestanding compile failed for %s:\n%s"
                        % (target, (proc.stderr or proc.stdout)[:2000]))


if __name__ == "__main__":
    unittest.main()
