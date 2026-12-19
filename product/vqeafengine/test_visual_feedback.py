"""Host tests for the visual feedback library (`qeaf_visual_feedback.h`).

The library turns touch state into integer animation values (press scale,
spring return, highlight alpha, ripple radius/alpha, elevation, state morph)
and paints them through the ABI v6 call table. The probe checks the curves
numerically and draws a ripple into a mock framebuffer to prove the rounded-rect
clip: corners stay untouched, the centre is inked.

The header is also compiled freestanding for both shipped targets with
-Werror, because it ships inside a `.vqe` package.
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
HEADER = API / "qeaf_visual_feedback.h"
PROBE = Path(__file__).resolve().parent / "visual_feedback_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "scale press0=256 press40=243 press80=238",
    "scale release=238 mid=259 settled=256",
    "highlight 0=0 30=19 60=38",
    "ripple 0=0/72 mid=75/36 end=100/0",
    "elevation down=2",
    "elevation up=3",
    "morph 0=0 80=128 160=256",
    "clip corner=0000 center=ffff row0=ffff fills=32",
    "drag x=20 y=8 tilt=4/2 icon=3/1",
    "glow alpha=48/24/0 center=32/24",
    "shimmer 0=0/128=128/256=256 x=-4",
    "rim 0/56/112 then 112/0",
    "jelly 256/256 266/246 256/256",
    "icon wifi 1/2/3",
    "shake -5",
    "halo 70/35",
    "task spinner=0/512",
    "task check=256/296/256",
    "hold 0/128/256",
    "touch anim=1/0 active=0",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_visual_feedback_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class VisualFeedbackSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_VISUAL_FEEDBACK_H", text)
        self.assertIn("static inline", text)
        self.assertIn("qeaf_vf_paint", text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_all_five_effects_are_present(self):
        text = HEADER.read_text(encoding="utf-8")
        for name in ("qeaf_vf_scale_q8", "qeaf_vf_draw_ripple",
                     "qeaf_vf_highlight_alpha", "qeaf_vf_morph",
                     "qeaf_vf_elevation", "qeaf_vf_paint"):
            self.assertIn(name, text)


class VisualFeedbackProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="visual-feedback-") as tmpname:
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
        probe_source = ('#include "qeaf_visual_feedback.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_vf_state_t s;\n'
                        '    qeaf_vf_init(&s);\n'
                        '    return (int)qeaf_vf_scale_q8(&s, 0);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="visual-feedback-fs-") as tmpname:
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
