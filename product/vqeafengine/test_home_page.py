"""Home page project cards: real project icons and QEAF metadata.

The all-projects screen used to paint a generic thumbnail and show MRE/VXP
badges. `ProjectPreview` now loads `assets/icon.rgba` (64x64 BGRA) or
`assets/icon.png`, and the card metadata says QEAF.
"""
from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

REPO = Path(__file__).resolve().parents[2]
APP = REPO / "app"
sys.path.insert(0, str(APP))

from PySide6.QtWidgets import QApplication, QLabel  # noqa: E402

_APP = QApplication.instance() or QApplication([])

from project_store import ProjectInfo  # noqa: E402
from widgets.home_page import ProjectCard, ProjectPreview  # noqa: E402


class HomePageProjectCardTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="home-card-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name) / "demo"
        (self.project / "assets").mkdir(parents=True)

    def _info(self, path: Path) -> ProjectInfo:
        return ProjectInfo(name="demo", path=str(path), created_at="",
                           modified_at="")

    def test_preview_uses_the_project_icon(self):
        (self.project / "assets" / "icon.rgba").write_bytes(
            bytes([0, 0, 255, 255]) * 64 * 64)
        preview = ProjectPreview(self._info(self.project))
        self.assertIsNotNone(preview.icon_pixmap)
        self.assertEqual(preview.icon_pixmap.width(), 64)
        self.assertEqual(preview.icon_pixmap.height(), 64)

    def test_preview_falls_back_without_an_icon(self):
        preview = ProjectPreview(self._info(self.project))
        self.assertIsNone(preview.icon_pixmap)

    def test_card_metadata_is_qeaf(self):
        card = ProjectCard(self._info(self.project))
        labels = [label.text() for label in card.findChildren(QLabel)]
        joined = " | ".join(labels)
        self.assertIn("QEAF", joined)
        self.assertNotIn("VXP", joined)
        self.assertNotIn("MRE", joined)
        tooltips = " | ".join(label.toolTip() for label in card.findChildren(QLabel))
        self.assertNotIn("VXPEmu", tooltips)
        self.assertNotIn("coremre", tooltips)


if __name__ == "__main__":
    unittest.main()
