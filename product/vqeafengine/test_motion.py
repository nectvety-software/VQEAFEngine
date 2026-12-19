"""Host tests for the motion-graphics model (`qeaf_motion.h`).

The library is the portable core of a short-video editor: keyframe tracks with
interpolation, easing including cubic Bezier, transform clips, transition
parameter generators, text reveal, speed-ramp time, motion-tracking paths,
camera shake, Ken Burns and honest frame-blend weights.

The probe pins the maths numerically; this test also compiles the header
freestanding for both shipped targets with -Werror, because it ships inside a
`.vqe` package.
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
HEADER = API / "qeaf_motion.h"
PROBE = Path(__file__).resolve().parent / "motion_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "ease 0 linear 0/128/256",
    "ease 3 ease-in-out 0/128/256",
    "ease 4 spring 0/278/256",
    "bezier 34/126/220",
    "track 0/32768/65536/16384/0/0",
    "clip 500=50/98304 1500=50/98304",
    "transform x=50 scale=98304 flip=1",
    "rect 120,20 200x50",
    "effects count=28 first=Slide In group=transform",
    "tr 0 cross-dissolve offset=0 scale=65536 opacity=127 blur=0 glitch=0",
    "tr 5 zoom-blur offset=0 scale=73728 opacity=127 blur=32 glitch=0",
    "text type=5 char0=256 char1=128 karaoke=1/144",
    "time first=750 second=1750 speed=384",
    "time reverse=750",
    "time frozen=750 elapsed=2000",
    "path 500=50,25",
    "path smooth=100,50",
    "ken 0=65536/0/0 256=81920/-40/-40",
    "blend 0/128/-1",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_motion_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class MotionSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_MOTION_H", text)
        self.assertIn("static inline", text)
        for part in ("qeaf_motion_track_sample", "qeaf_motion_bezier",
                     "qeaf_motion_transition_sample", "qeaf_motion_time_step",
                     "qeaf_motion_path_smooth", "qeaf_motion_shake",
                     "qeaf_motion_ken_burns"):
            self.assertIn(part, text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_mechanism_catalog_is_complete(self):
        text = HEADER.read_text(encoding="utf-8").lower()
        for name in ("keyframe", "interpolation", "bezier", "compositing",
                     "optical flow", "motion tracking"):
            self.assertIn(name, text)


class MotionProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="motion-") as tmpname:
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
        probe_source = ('#include "qeaf_motion.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_motion_track_t t;\n'
                        '    qeaf_motion_track_init(&t, 0);\n'
                        '    return (int)qeaf_motion_track_sample(&t, 0);\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="motion-fs-") as tmpname:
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
