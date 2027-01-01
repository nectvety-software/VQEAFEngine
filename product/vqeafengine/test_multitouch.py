"""Multi-touch API (`qeaf_multitouch.h`) tests.

The simulator accepts `--touches x,y,pressed[,pointer];...`, so the demo app is
driven with two independent pointer ids and the log must show a combined
gesture: pinching changes scale, twisting changes rotation, and only a real
single-finger tap is reported as a tap.
"""
from __future__ import annotations

import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PROJECT = REPO / "examples" / "multitouch-qeapp-native"
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"
HEADER = REPO / "framework" / "application_api" / "qeaf_multitouch.h"

# pointer 1 + 2 down, spread pointer 2 (pinch out), twist it, both up, then tap.
SCRIPT = ";".join([
    "300,900,1,1",
    "780,900,1,2",
    "900,900,1,2",
    "900,1500,1,2",
    "900,900,0,2",
    "300,900,0,1",
    "540,1170,1,0",
    "540,1170,0,0",
])


class MultiTouchTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not SIM.is_file():
            raise unittest.SkipTest(f"qeaf-sim.exe not built: {SIM}")
        if not QEAF.is_file():
            raise unittest.SkipTest(f"qeaf CLI missing: {QEAF}")
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-mt-")
        cls.project = Path(cls.temp.name) / "multitouch-qeapp-native"
        shutil.copytree(PROJECT, cls.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        cls.x86 = cls.build("x86_64")
        cls.arm = cls.build("arm64")

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    @classmethod
    def build(cls, target: str) -> Path:
        result = subprocess.run(
            [sys.executable, str(QEAF), "build", str(cls.project),
             "--target", target, "--config", "release"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=300,
        )
        if result.returncode != 0:
            raise AssertionError(
                f"{target} build failed:\n" + (result.stdout + result.stderr)[-1500:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqeaf-multitouch{suffix}.vqg"

    def run_sim(self, touches: str) -> str:
        result = subprocess.run(
            [str(SIM), str(self.x86), "--device", "violet", "--touches", touches],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=120,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return result.stdout

    def test_header_is_freestanding(self) -> None:
        text = HEADER.read_text(encoding="utf-8")
        for banned in ("<stdio.h>", "<stdlib.h>", "<string.h>", "malloc(", "printf("):
            self.assertNotIn(banned, text)
        self.assertIn("QEAF_MT_MAX_POINTERS", text)
        self.assertIn("qeaf_mt_feed", text)

    def test_arm64_package_installs(self) -> None:
        result = subprocess.run(
            [sys.executable, str(QEAF), "validate", str(self.arm), "--device", "violet"],
            capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=60)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_multi_pointer_gesture(self) -> None:
        out = self.run_sim(SCRIPT)
        self.assertIn("MT n=1", out)
        self.assertIn("MT n=2", out)
        self.assertIn("in=1:down", out)
        self.assertIn("in=2:down", out)
        scales = [int(scale)
                  for _pan, scale in re.findall(
                      r"MT n=\d+ pan=(-?\d+),-?\d+ scale=(\d+)", out)]
        self.assertTrue(any(s > 100 for s in scales), out)
        rots = [int(v) for v in re.findall(r"rot=(-?\d+)", out)]
        self.assertTrue(any(abs(r) > 5 for r in rots), out)
        # A finger released after a two-finger gesture must not count as a tap;
        # the real single tap at the end must.
        taps = re.findall(r"MT tap (-?\d+),(-?\d+)", out)
        self.assertEqual(taps, [("360", "780")], out)
        self.assertIn("framebuffer: 720x1560 hash=", out)

    def test_single_finger_pan(self) -> None:
        out = self.run_sim("300,900,1,3;600,900,1,3;600,900,0,3")
        self.assertIn("MT n=1 pan=0,0", out)
        pan = re.findall(r"pan=(-?\d+),(-?\d+)", out)
        self.assertTrue(any(int(x) > 50 for x, _y in pan), out)


if __name__ == "__main__":
    unittest.main()
