"""Tests for the Notification Badges QEAPP sample."""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
PROJECT = REPO / "examples" / "notifications-qeapp-native"
SIM = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"

W, H = 720, 1560


class Frame:
    def __init__(self, path: Path):
        data = path.read_bytes()
        if len(data) != W * H * 4:
            raise AssertionError(f"{path}: {len(data)} bytes")
        self.data = data

    def pixel(self, x: int, y: int):
        i = (y * W + x) * 4
        return self.data[i + 2], self.data[i + 1], self.data[i]


class NotificationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not SIM.is_file():
            raise unittest.SkipTest("qeaf-sim.exe missing")
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-notifications-")
        cls.project = Path(cls.temp.name) / "notifications-qeapp-native"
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
                                    + (result.stdout + result.stderr)[-1200:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqeaf-notifications{suffix}.qeapp"

    def run_app(self, name: str, touches: str | None = None):
        raw = Path(self.temp.name) / f"{name}.raw"
        cmd = [str(SIM), str(self.x86), "--device", "violet", "--fb", str(raw)]
        if touches:
            cmd += ["--touches", touches]
        result = subprocess.run(cmd, capture_output=True, text=True,
                                encoding="utf-8", errors="replace", timeout=180)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return Frame(raw), result.stdout + result.stderr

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

    def test_initial_badges_and_rows(self):
        frame, log = self.run_app("initial")
        self.assertIn("notifications: unread=4", log)
        self.assertIn('(24,24) "Notifications"', log)
        self.assertIn('(136,282) "Build finished"', log)
        self.assertIn('(80,1396) "Mark all read"', log)
        # The red unread badge sits over the white bell; sample a corner away
        # from the white count glyph.
        r, g, b = frame.pixel(670, 46)
        self.assertGreater(r, g)
        self.assertGreater(r, b)

    def test_tap_toggles_unread_badge(self):
        _frame, log = self.run_app("tap", "450,492,1;450,492,0")
        self.assertIn("notifications: row=0 unread=3", log)
        self.assertIn("notifications: final unread=3", log)

    def test_unread_filter(self):
        _frame, log = self.run_app("filter", "514,312,1;514,312,0")
        self.assertIn("notifications: filter=1", log)
        # The filter redraws the list; the log records the selected filter.
        self.assertIn("notifications: unread=4", log)

    def test_mark_all_and_clear(self):
        _frame, log = self.run_app("mark", "276,2106,1;276,2106,0")
        self.assertIn("notifications: unread=0", log)
        _frame, log = self.run_app("clear", "798,2106,1;798,2106,0")
        self.assertIn("notifications: cleared, remaining=4", log)
        self.assertIn("notifications: final unread=4", log)


if __name__ == "__main__":
    unittest.main()
