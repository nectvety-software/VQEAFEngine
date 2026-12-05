"""Font icon helpers for VQEAFEngine.

QtAwesome supplies Font Awesome as a Python dependency, so the project does
not bundle or distribute any font file itself.
"""
from __future__ import annotations

from functools import lru_cache
from pathlib import Path

from PySide6.QtGui import QColor, QIcon

try:
    import qtawesome as qta
except Exception:  # App still opens if QtAwesome was not installed yet.
    qta = None


@lru_cache(maxsize=256)
def _cached_icon(name: str, color: str, color_active: str) -> QIcon:
    if qta is None:
        return QIcon()
    try:
        options = {}
        if color:
            options["color"] = QColor(color)
        if color_active:
            options["color_active"] = QColor(color_active)
        return qta.icon(name, **options)
    except Exception:
        return QIcon()


def icon(name: str, color: str = "#9AA8BD", color_active: str = "#FFFFFF") -> QIcon:
    """Return a safe Font Awesome icon; invalid names degrade to an empty icon."""
    return _cached_icon(name, color, color_active)


@lru_cache(maxsize=1)
def app_icon() -> QIcon:
    """Return the bundled VQEAFEngine application icon."""
    resources = Path(__file__).resolve().parent.parent / "resources"
    candidates = (
        resources / "app-icon.ico",
        resources / "app-icon.png",
    )
    for path in candidates:
        if path.is_file():
            return QIcon(str(path))
    return icon("fa5s.gamepad", "#6D9FFF")
