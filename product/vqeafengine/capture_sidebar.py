"""Render the built overlay's home sidebar to a PNG so alignment can be measured.

The overlay is the shipped tree (`build/app`), not `app/`, so this proves the
stylesheet that actually ships. Grab only the sidebar widget: a full-window grab
includes the title bar and the content column, which makes the pixel assertions
noisier than they need to be.

Usage: python capture_sidebar.py <out.png>
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OVERLAY = HERE / "build" / "app"
sys.path.insert(0, str(OVERLAY))

from PySide6.QtCore import QTimer  # noqa: E402
from PySide6.QtWidgets import QApplication  # noqa: E402


def main(out: Path) -> int:
    import main as app_main  # the overlay's entry module

    app = QApplication.instance() or QApplication(sys.argv[:1])
    window = app_main.MainWindow()
    window.resize(1080, 692)
    window.show()

    def shoot() -> None:
        sidebar = None
        for child in window.findChildren(object):
            if getattr(child, "objectName", lambda: "")() == "HomeSidebar":
                sidebar = child
                break
        target = sidebar or window
        pixmap = target.grab()
        out.parent.mkdir(parents=True, exist_ok=True)
        pixmap.save(str(out), "PNG")
        print(f"saved {out} {pixmap.width()}x{pixmap.height()}")
        if sidebar is not None:
            buttons = [
                (w.objectName(), w.text())
                for w in sidebar.findChildren(object)
                if getattr(w, "text", None) and getattr(w, "objectName", lambda: "")()
                in ("SidebarButton", "SidebarUtility")
            ]
            for name, text in buttons:
                print(f"  {name}: {text!r}")
        app.quit()

    QTimer.singleShot(2500, shoot)
    return app.exec()


if __name__ == "__main__":
    destination = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parent.parent / "reports" / "sidebar-left.png"
    raise SystemExit(main(destination.resolve()))
