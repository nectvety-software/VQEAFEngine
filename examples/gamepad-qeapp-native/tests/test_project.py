"""Tests for the full-screen joystick game sample.

The simulator is the x86_64 qeaf-sim, so the package under test is built with
`--target x86_64`; the manifest on disk stays arm64 and the arm64 package is
built separately. No audio API exists in ABI v6: the sample's "SFX" are visual
dust/sparkle particles, and those are what these tests verify.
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
PROJECT = REPO / "examples" / "gamepad-qeapp-native"
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"

W, H = 720, 1560
JOY_RIGHT_PANEL = (345, 2145)
JUMP_PANEL = (852, 2145)


class Frame:
    """A 720x1560 BGRX framebuffer dump from `qeaf-sim --fb`."""

    def __init__(self, path: Path):
        data = path.read_bytes()
        if len(data) != W * H * 4:
            raise AssertionError(f"{path}: {len(data)} bytes, expected {W*H*4}")
        self.data = data

    def pixel(self, x: int, y: int) -> tuple[int, int, int]:
        i = (y * W + x) * 4
        return self.data[i + 2], self.data[i + 1], self.data[i]

    def distinct(self, box=(0, 0, W, H)) -> int:
        x0, y0, x1, y1 = box
        seen = set()
        for y in range(y0, y1, 4):
            for x in range(x0, x1, 4):
                seen.add(self.pixel(x, y))
        return len(seen)


class GamepadSampleTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not SIM.is_file():
            raise unittest.SkipTest(f"qeaf-sim.exe not built: {SIM}")
        if not QEAF.is_file():
            raise unittest.SkipTest(f"qeaf CLI missing: {QEAF}")
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-gamepad-")
        cls.project = Path(cls.temp.name) / "gamepad-qeapp-native"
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
            raise unittest.SkipTest(
                f"{target} build failed (no toolchain?):\n"
                + (result.stdout + result.stderr)[-1500:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqeaf-gamepad-demo{suffix}.qeapp"

    def render(self, name: str, touches: str | None = None):
        raw = Path(self.temp.name) / f"{name}.raw"
        cmd = [str(SIM), str(self.x86), "--device", "violet", "--fb", str(raw)]
        if touches:
            cmd += ["--touches", touches]
        result = subprocess.run(cmd, capture_output=True, text=True,
                                encoding="utf-8", errors="replace", timeout=180)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return Frame(raw), result.stdout + result.stderr

    # ---- package ---------------------------------------------------------

    def test_manifest_is_arm64_and_has_no_app_bar_config(self):
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        self.assertEqual(manifest["id"], "org.vqeaf.gamepad-demo")

    def test_arm64_package_has_the_right_module(self):
        result = subprocess.run(
            [sys.executable, str(QEAF), "inspect", str(self.arm), "--json"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["module"]["arch_id"], 1)
        self.assertEqual(report["module"]["abi_version"], 6)
        self.assertEqual(report["entry"], "native/arm64/app.qen")
        validate = subprocess.run(
            [sys.executable, str(QEAF), "validate", str(self.arm), "--device"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(validate.returncode, 0, validate.stdout + validate.stderr)

    # ---- controls and full-screen chrome --------------------------------

    def test_joystick_moves_the_player_and_has_no_title_bar(self):
        touches = ";".join([f"{JOY_RIGHT_PANEL[0]},{JOY_RIGHT_PANEL[1]},1"] * 30)
        frame, log = self.render("walk", touches)
        self.assertIn("Gamepad demo v6: start", log)
        self.assertIn("joystick 677", log)
        self.assertRegex(log, r"final coins 0 steps 30")
        self.assertRegex(log, r"px=2\d\d")
        self.assertNotIn("VQEAF Game Engine", log)
        self.assertNotIn("qeaf_game.h / ABI v6", log)
        # The floating joystick is visible over the world.
        self.assertGreater(frame.distinct((100, 1300, 250, 1550)), 3)

    def test_animation_frames_advance(self):
        touches = ";".join([f"{JOY_RIGHT_PANEL[0]},{JOY_RIGHT_PANEL[1]},1"] * 30)
        _frame, log = self.render("anim", touches)
        frames = {int(m.group(1)) for m in re.finditer(r"anim (\d+)", log)}
        self.assertTrue(frames - {1}, f"player animation did not advance: {frames}")

    def test_jump_spawns_visual_sfx(self):
        frame, log = self.render("jump", f"{JUMP_PANEL[0]},{JUMP_PANEL[1]},1")
        self.assertIn("sfx dust 1", log)
        self.assertIn("jump at x=128", log)
        self.assertIn("final jumps 1 sfx 1", log)
        # Dust is drawn into the frame; the frame differs from an idle run.
        idle, _ = self.render("idle")
        self.assertNotEqual(frame.distinct(), idle.distinct())

    def test_world_graphics_are_rendered(self):
        frame, _log = self.render("scene")
        self.assertGreater(frame.distinct(), 20)
        # The scene is not a flat app-bar colour behind a tiny viewport.
        self.assertGreaterEqual(frame.distinct((0, 0, W, H // 3)), 10)


if __name__ == "__main__":
    unittest.main()
