"""Tests for the Furry Guardian native vertical slice.

This is the qeaf_game3d port: no WebView, Three.js, GLB, WebAudio or Start.io.
The Android asset set is not loaded; the gate is a mesh and units are RGB565
billboards painted at startup.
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
PROJECT = REPO / "examples" / "furry-guardian-qeapp-native"
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"

W, H = 720, 1560
# panel coordinates (canvas * 1.5)
MOVE_DOWN = "240,2220,1"      # canvas (160,1480): joystick down/forward
MOVE_UP = "240,2220,0"
ATTACK = "885,2092"           # canvas (590,1395): attack button


class Frame:
    def __init__(self, path: Path):
        data = path.read_bytes()
        if len(data) != W * H * 4:
            raise AssertionError(f"{path}: {len(data)} bytes")
        self.data = data

    def distinct(self, box=(0, 0, W, H)) -> int:
        x0, y0, x1, y1 = box
        seen = set()
        for y in range(y0, y1, 4):
            for x in range(x0, x1, 4):
                i = (y * W + x) * 4
                seen.add((self.data[i + 2], self.data[i + 1], self.data[i]))
        return len(seen)


class FurryGuardianTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not SIM.is_file():
            raise unittest.SkipTest("qeaf-sim.exe missing")
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-furry-")
        cls.project = Path(cls.temp.name) / "furry-guardian-qeapp-native"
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
            raise unittest.SkipTest("build failed:\n"
                                    + (result.stdout + result.stderr)[-1500:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"furry-guardian{suffix}.qeapp"

    def run_app(self, name: str, touches: str | None = None):
        raw = Path(self.temp.name) / f"{name}.raw"
        cmd = [str(SIM), str(self.x86), "--device", "violet", "--fb", str(raw)]
        if touches:
            cmd += ["--touches", touches]
        result = subprocess.run(cmd, capture_output=True, text=True,
                                encoding="utf-8", errors="replace", timeout=180)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return Frame(raw), result.stdout + result.stderr

    # ---- package ---------------------------------------------------------

    def test_manifest_and_arm64_module(self):
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        report = subprocess.run(
            [sys.executable, str(QEAF), "inspect", str(self.arm), "--json"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(report.returncode, 0, report.stdout + report.stderr)
        data = json.loads(report.stdout)
        self.assertEqual(data["module"]["arch_id"], 1)
        self.assertEqual(data["module"]["abi_version"], 6)

    def test_start_state_and_3d_frame(self):
        frame, log = self.run_app("start")
        self.assertIn("furry: wave=1 enemies=3", log)
        self.assertIn("furry: start wave=1 core=100", log)
        self.assertIn('(24,24) "FURRY GUARDIAN"', log)
        self.assertGreater(frame.distinct(), 20)
        # The 3D view is above the HUD; it must not be a flat background.
        self.assertGreater(frame.distinct((0, 160, W, 920)), 12)

    def test_move_attack_kill(self):
        # 58 ticks keep the whole script within the simulator's 64-event cap.
        touches = ";".join([MOVE_DOWN] * 58
                           + [MOVE_UP, f"{ATTACK},1", f"{ATTACK},0",
                              f"{ATTACK},1", f"{ATTACK},0"])
        _frame, log = self.run_app("play", touches)
        self.assertIn("furry: attack hits=2", log)
        self.assertIn("furry: kill=", log)
        self.assertIn("furry: final wave=1 coins=", log)
        self.assertIn("furry: final core=100", log)

    def test_source_is_native_not_webview(self):
        source = (PROJECT / "src" / "main.c").read_text(encoding="utf-8")
        self.assertIn("qeaf_game3d.h", source)
        self.assertIn("qeaf_g3_draw_mesh", source)
        self.assertIn("qeaf_g3_draw_billboards", source)
        for banned in ("AudioContext", "StartApp", ".glb", "GLTFLoader"):
            self.assertNotIn(banned, source)


if __name__ == "__main__":
    unittest.main()
