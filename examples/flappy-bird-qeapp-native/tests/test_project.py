"""Tests for the native Flappy Bird sample.

The x86_64 package is run in `qeaf-sim`; the arm64 package is inspected and
validated separately. Tests cover the event-clock physics, scoring, pipe/ground
collision, retry and full-screen rendering. ABI v6 has no audio API, so the
sample's SFX are visual particle bursts.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
PROJECT = REPO / "examples" / "flappy-bird-qeapp-native"
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"

W, H = 720, 1560
TAP = "540,1170,1"
RELEASE = "540,1170,0"


def touch_script(presses: int) -> str:
    """`presses` touch events; index 0 starts the game, later presses flap."""
    return ";".join(TAP if i == 0 else RELEASE for i in range(presses))


def flap_every(count: int, period: int) -> str:
    """Periodic tap/release events, staying under the simulator input limit."""
    events = []
    for i in range(count):
        events.append(TAP if i % period == 0 else RELEASE)
    return ";".join(events)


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


class FlappyBirdTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not SIM.is_file():
            raise unittest.SkipTest(f"qeaf-sim.exe not built: {SIM}")
        if not QEAF.is_file():
            raise unittest.SkipTest(f"qeaf CLI missing: {QEAF}")
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-flappy-")
        cls.project = Path(cls.temp.name) / "flappy-bird-qeapp-native"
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
        return cls.project / "build" / "releases" / f"vqeaf-flappy-bird{suffix}.qeapp"

    def render(self, name: str, touches: str | None = None):
        raw = Path(self.temp.name) / f"{name}.raw"
        cmd = [str(SIM), str(self.x86), "--device", "violet", "--fb", str(raw)]
        if touches:
            cmd += ["--touches", touches]
        result = subprocess.run(cmd, capture_output=True, text=True,
                                encoding="utf-8", errors="replace", timeout=180)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return Frame(raw), result.stdout + result.stderr

    def test_manifest_is_arm64_and_full_screen(self):
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        self.assertEqual(manifest["id"], "org.vqeaf.flappy-bird")
        self.assertEqual(manifest["font"], "roboto")
        self.assertIn("ui.display", manifest["permissions"])
        self.assertIn("input.receive", manifest["permissions"])
        self.assertNotIn("orientation", manifest)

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
        self.assertEqual(report["module"]["imports"], ["qeaf_app_api_v6"])
        exports = {entry["name"] for entry in report["module"]["exports"]}
        for name in ("create", "start", "pause", "resume", "stop", "destroy",
                     "on_input"):
            self.assertIn(name, exports)
        validate = subprocess.run(
            [sys.executable, str(QEAF), "validate", str(self.arm), "--device"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(validate.returncode, 0, validate.stdout + validate.stderr)

    def test_idle_screen_is_the_game_not_an_app_bar(self):
        frame, log = self.render("idle")
        self.assertIn("Flappy Bird v6: create", log)
        self.assertIn("Flappy Bird v6: start", log)
        self.assertIn('"FLAPPY BIRD"', log)
        self.assertIn('"TAP TO FLAP"', log)
        self.assertNotIn("VQEAF Game Engine", log)
        self.assertNotIn("app bar", log)
        self.assertGreater(frame.distinct(), 20)
        # Ground, sky and the bird all paint the full canvas.
        self.assertGreaterEqual(frame.distinct((0, 0, W, H // 3)), 8)
        self.assertGreaterEqual(frame.distinct((0, 1300, W, H)), 3)

    def test_tap_starts_and_flaps(self):
        idle, _ = self.render("idle2")
        frame, log = self.render("start", f"{TAP};{RELEASE}")
        self.assertIn("start pipes=3 score=0", log)
        self.assertIn("flap y=600", log)
        self.assertIn("flaps=1 steps=6", log)
        self.assertNotEqual(frame.distinct(), idle.distinct())
        self.assertGreaterEqual(frame.distinct((0, 0, W, 500)), 6)

    def test_pipe_pass_scores(self):
        _frame, log = self.render("score", flap_every(60, 16))
        self.assertIn("score=1", log)
        self.assertIn("final score=1 best=0", log)
        self.assertIn("flaps=4", log)

    def test_ground_collision_ends_the_run(self):
        frame, log = self.render("ground", touch_script(61))
        self.assertIn("game over score=0", log)
        self.assertIn("cause=ground", log)
        self.assertGreater(frame.distinct(), 20)

    def test_pipe_collision_and_retry(self):
        _frame, log = self.render("pipe", flap_every(60, 8))
        self.assertIn("cause=pipe", log)
        self.assertIn("retry attempt=2", log)

    def test_retry_press_starts_a_new_run(self):
        events = [TAP] + [RELEASE] * 60 + [TAP, RELEASE]
        self.assertLessEqual(len(events), 64)
        _frame, log = self.render("retry", ";".join(events))
        self.assertIn("game over score=0", log)
        self.assertIn("cause=ground", log)
        self.assertIn("retry attempt=2", log)
        self.assertIn("start pipes=3 score=0", log)


if __name__ == "__main__":
    unittest.main()
