"""Host tests for the haptic/audio feedback library (`qeaf_haptic.h`).

The library is the policy layer between a touch event and the vibrator or UI
click sample: pattern catalog, user-settings gating, a per-channel cooldown and
the motor envelope. The probe installs mock emitters and checks what actually
reaches them.

The header is compiled freestanding for both shipped targets with -Werror,
because it ships inside a `.vqe` package.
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
HEADER = API / "qeaf_haptic.h"
PROBE = Path(__file__).resolve().parent / "haptic_probe" / "probe.c"
TOOL = REPO / "sdk" / "tools" / "vqe.py"

EXPECTED_LINES = (
    "pattern tick dur=8 amp=90 pulses=1",
    "pattern double pulses=2 gap=20",
    "press rc=0 haptic=1 dur=8 amp=90 audio=0",
    "cooldown rc=-1 haptic=1 suppressed=1",
    "audio-only rc=0 audio=1 gain=64",
    "audio-half gain=32",
    "reduced rc=0 amp=45 audio=0",
    "toggle rc=0 haptic=toggle dur=10 audio=toggle",
    "long-press dur=18 threshold=0/1",
    "envelope 0=0 1=45 2=90 4=60 8=0",
    "no-emitter rc=-1 null rc=-1",
    "ALL PASS",
)


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_haptic_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


class HapticSourceTests(unittest.TestCase):
    def test_header_is_header_only_c11(self):
        text = HEADER.read_text(encoding="utf-8")
        self.assertIn("#ifndef VQEAF_QEAF_HAPTIC_H", text)
        self.assertIn("static inline", text)
        self.assertIn("qeaf_feedback_play", text)
        self.assertNotRegex(text, r"(?m)^\s*extern\s+\w.*\(")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(",
                       "printf(", "float ", "double "):
            self.assertNotIn(banned, text)

    def test_patterns_and_policy_are_present(self):
        text = HEADER.read_text(encoding="utf-8")
        for name in ("QEAF_HAPTIC_TICK", "QEAF_HAPTIC_TOGGLE",
                     "QEAF_HAPTIC_LONG_PRESS", "QEAF_AUDIO_CLICK",
                     "QEAF_HAPTIC_COOLDOWN_MS", "qeaf_haptic_envelope",
                     "qeaf_feedback_amplitude", "qeaf_feedback_press",
                     "qeaf_feedback_toggle", "qeaf_feedback_long_press"):
            self.assertIn(name, text)


class HapticProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        zig = _zig()
        if zig is None:
            raise unittest.SkipTest("zig toolchain not available")
        cls.zig = zig

    def test_probe_trace(self):
        with tempfile.TemporaryDirectory(prefix="haptic-") as tmpname:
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
        probe_source = ('#include "qeaf_haptic.h"\n'
                        'int probe(void) {\n'
                        '    qeaf_feedback_t fb;\n'
                        '    qeaf_feedback_init(&fb, qeaf_feedback_default_settings());\n'
                        '    return (int)fb.settings.haptics;\n'
                        '}\n')
        with tempfile.TemporaryDirectory(prefix="haptic-fs-") as tmpname:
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
