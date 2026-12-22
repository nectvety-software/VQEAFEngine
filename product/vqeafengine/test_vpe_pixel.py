"""Integration guard for the vendored VPEPixel editor.

The engine ships VPEPixel (D:\\desktop-webapps\\VPEPixel) as the "VPE Pixel"
tab of the asset editor. `app/vendor/vpe_pixel/INTEGRATION.json` records the
SHA-256 of every vendored file and of the upstream source, plus the one
intentional difference (paths.py is adapted to the frozen install layout).

These tests fail if the vendored tree drifts from that record, if the upstream
checkout is present and has moved on, or if the asset editor stops wiring the
panel.
"""
from __future__ import annotations

import hashlib
import json
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
APP = REPO / "app"
VENDOR = APP / "vendor" / "vpe_pixel"
INTEGRATION = VENDOR / "INTEGRATION.json"


def sha256(path: Path) -> str | None:
    if not path.is_file():
        return None
    return hashlib.sha256(path.read_bytes()).hexdigest()


class VpePixelIntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads(INTEGRATION.read_text(encoding="utf-8"))

    def test_vendored_files_match_the_record(self):
        self.assertEqual(self.data["source"], r"D:\desktop-webapps\VPEPixel")
        for relative, expected in self.data["files"].items():
            with self.subTest(file=relative):
                self.assertEqual(sha256(VENDOR / relative), expected, relative)

    def test_upstream_matches_when_the_checkout_exists(self):
        source = Path(self.data["source"])
        if not source.is_dir():
            self.skipTest(f"upstream VPEPixel checkout not present: {source}")
        for relative, expected in self.data["upstream_files"].items():
            with self.subTest(file=relative):
                self.assertEqual(sha256(source / relative), expected, relative)

    def test_paths_is_the_one_intentional_difference(self):
        upstream = self.data["upstream_files"]["vpx_editor/paths.py"]
        vendored = self.data["files"]["vpx_editor/paths.py"]
        self.assertNotEqual(upstream, vendored,
                            "paths.py should be adapted to the engine layout")
        text = (VENDOR / "vpx_editor" / "paths.py").read_text(encoding="utf-8")
        self.assertIn("_MEIPASS", text)

    def test_editor_modules_import(self):
        sys.path.insert(0, str(APP))
        try:
            from vendor.vpe_pixel.vpx_editor.canvas import CanvasView
            from vendor.vpe_pixel.vpx_editor.document import Document
            from vendor.vpe_pixel.vpx_editor.timeline import TimelineBar
            from vendor.vpe_pixel.vpx_editor.vpe import rgb_to_565
        finally:
            sys.path.remove(str(APP))
        self.assertTrue(callable(rgb_to_565))
        self.assertIsNotNone(Document)
        self.assertIsNotNone(CanvasView)
        self.assertIsNotNone(TimelineBar)

    def test_asset_editor_wires_the_panel(self):
        text = (APP / "widgets" / "asset_editor.py").read_text(encoding="utf-8")
        self.assertIn("VpePixelPanel", text)
        self.assertIn('"VPE Pixel"', text)
        self.assertIn("vpe_pixel.stop()", text)


if __name__ == "__main__":
    unittest.main()
