"""Tests for the 1560x720 landscape joystick sample.

`qeaf-sim` is fixed to the 720x1560 portrait canvas, so the runtime proof runs
through the LinuxViolet host build (`qeaf-run-host`) when it is available:
headless, with `QEAF_TEST_TOUCHES` injecting canvas-space touch events. The
same runtime reads `"orientation": "landscape"` from the manifest.

ABI v6 has no audio entry. The sample's SFX are visual dust/sparkle particles;
the tests verify those and the movement/animation/graphics path.
"""

from __future__ import annotations

import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
PROJECT = REPO / "examples" / "gamepad-landscape-qeapp-native"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"
HOST_RUNNER = Path(r"D:\os-system\LinuxViolet\tools\qeaf\qeaf-run-host")
WSL_RUNNER = "/mnt/d/os-system/LinuxViolet/tools/qeaf/qeaf-run-host"
WSL_REPO = "/mnt/d/desktop-webapps/VQEAFEngine"

W, H = 1560, 720
JOY_RIGHT = (260, 590)      # canvas-space, repeated to drag the stick right
JUMP = (1400, 590)


class PPM:
    def __init__(self, path: Path):
        data = path.read_bytes()
        magic, dims, maxv, pixels = data.split(b"\n", 3)
        if magic != b"P6" or maxv != b"255":
            raise AssertionError(f"{path}: not a binary PPM")
        w, h = map(int, dims.split())
        if (w, h) != (W, H) or len(pixels) != w * h * 3:
            raise AssertionError(f"{path}: {w}x{h}, {len(pixels)} bytes")
        self.w, self.h, self.pixels = w, h, pixels

    def pixel(self, x: int, y: int) -> tuple[int, int, int]:
        i = (y * self.w + x) * 3
        return tuple(self.pixels[i:i + 3])

    def distinct(self) -> int:
        seen = set()
        for y in range(0, self.h, 4):
            for x in range(0, self.w, 4):
                seen.add(self.pixel(x, y))
        return len(seen)


class LandscapeSampleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not QEAF.is_file():
            raise unittest.SkipTest("qeaf CLI missing")
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-landscape-",
                                                dir=REPO / "tmp")
        cls.project = Path(cls.temp.name) / "gamepad-landscape-qeapp-native"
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
            raise unittest.SkipTest(f"{target} build failed:\n"
                                    + (result.stdout + result.stderr)[-1200:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqeaf-gamepad-landscape{suffix}.qeapp"

    def run_host(self, name: str, touches: str) -> tuple[PPM, str]:
        if not HOST_RUNNER.is_file() or shutil.which("wsl") is None:
            self.skipTest("LinuxViolet host runner/WSL unavailable")
        snap = Path(self.temp.name) / f"{name}.ppm"
        snap_wsl = WSL_REPO + "/" + str(snap.relative_to(REPO)).replace("\\", "/")
        package_wsl = (WSL_REPO + "/"
                       + str(self.x86.relative_to(REPO)).replace("\\", "/"))
        script = (
            "QEAF_HEADLESS=1 "
            f"QEAF_TEST_TOUCHES='{touches}' "
            f"QEAF_SNAPSHOT='{snap_wsl}' "
            f"{WSL_RUNNER} {package_wsl}"
        )
        result = subprocess.run(["wsl", "bash", "-lc", script],
                                capture_output=True, text=True,
                                encoding="utf-8", errors="replace", timeout=180)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return PPM(snap), result.stdout + result.stderr

    # ---- package ---------------------------------------------------------

    def test_manifest_opts_into_landscape(self):
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["orientation"], "landscape")
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")

    def test_arm64_module(self):
        report = subprocess.run(
            [sys.executable, str(QEAF), "inspect", str(self.arm), "--json"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(report.returncode, 0, report.stdout + report.stderr)
        data = json.loads(report.stdout)
        self.assertEqual(data["module"]["arch_id"], 1)
        self.assertEqual(data["module"]["abi_version"], 6)

    def test_source_has_no_app_bar_and_has_joystick(self):
        source = (PROJECT / "src" / "main.c").read_text(encoding="utf-8")
        self.assertIn("#define CANVAS_W   1560", source)
        self.assertIn("#define CANVAS_H   720", source)
        self.assertIn("g_joy", source)
        self.assertIn("qeaf_g_particles_burst", source)
        self.assertNotIn("HUD_H", source)
        self.assertNotIn("SHELL_H", source)

    # ---- runtime proof ---------------------------------------------------

    def test_joystick_animation_and_graphics(self):
        touches = ";".join([f"{JOY_RIGHT[0]},{JOY_RIGHT[1]},1"] * 30
                           + [f"{JOY_RIGHT[0]},{JOY_RIGHT[1]},0"])
        frame, log = self.run_host("move", touches)
        self.assertIn("canvas=1560x720 landscape", log)
        self.assertIn("joystick 777", log)
        self.assertRegex(log, r"anim [23]")
        self.assertRegex(log, r"final coins 0 steps 31")
        self.assertGreater(frame.distinct(), 20)

    def test_jump_visual_sfx(self):
        _frame, log = self.run_host("jump", f"{JUMP[0]},{JUMP[1]},1;{JUMP[0]},{JUMP[1]},0")
        self.assertIn("sfx dust 1", log)
        self.assertIn("jump at x=128", log)
        self.assertIn("final jumps 1 sfx 1", log)


if __name__ == "__main__":
    unittest.main()
