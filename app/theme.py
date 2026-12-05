"""Dark-only visual theme for the VQEAFEngine IDE shell.

The IDE chrome is intentionally dark everywhere. Design documents rendered by
the UI Designer and the runtime preview do not read this module: their colours
come from design/ui.json so the developer keeps full control of the app design.
"""
from __future__ import annotations

from pathlib import Path

from PySide6.QtGui import QColor, QPalette
from PySide6.QtWidgets import QApplication

THEME_PATH = Path(__file__).parent / "resources" / "dark_theme.qss"

WINDOW = "#0F1115"
WINDOW_TEXT = "#E6E8EC"
BASE = "#0B0E14"
ALTERNATE_BASE = "#11151F"
BUTTON = "#1A1F2B"
BUTTON_TEXT = "#E6E8EC"
HIGHLIGHT = "#27446A"
HIGHLIGHT_TEXT = "#FFFFFF"
MUTED = "#667085"
BORDER = "#1E2636"


def dark_palette() -> QPalette:
    """Palette used for native controls and dialogs inside the dark shell."""
    palette = QPalette()
    colours = {
        QPalette.ColorRole.Window: WINDOW,
        QPalette.ColorRole.WindowText: WINDOW_TEXT,
        QPalette.ColorRole.Base: BASE,
        QPalette.ColorRole.AlternateBase: ALTERNATE_BASE,
        QPalette.ColorRole.ToolTipBase: "#1E2636",
        QPalette.ColorRole.ToolTipText: WINDOW_TEXT,
        QPalette.ColorRole.Text: "#C7D0E0",
        QPalette.ColorRole.Button: BUTTON,
        QPalette.ColorRole.ButtonText: BUTTON_TEXT,
        QPalette.ColorRole.BrightText: "#FFFFFF",
        QPalette.ColorRole.Highlight: HIGHLIGHT,
        QPalette.ColorRole.HighlightedText: HIGHLIGHT_TEXT,
        QPalette.ColorRole.Link: "#5B93FF",
        QPalette.ColorRole.LinkVisited: "#A78BFA",
        QPalette.ColorRole.PlaceholderText: MUTED,
        QPalette.ColorRole.Light: "#2A3445",
        QPalette.ColorRole.Midlight: "#222836",
        QPalette.ColorRole.Dark: "#080B10",
        QPalette.ColorRole.Mid: BORDER,
        QPalette.ColorRole.Shadow: "#05070B",
    }
    for group in (QPalette.ColorGroup.Active, QPalette.ColorGroup.Inactive):
        for role, value in colours.items():
            palette.setColor(group, role, QColor(value))
    for role in (QPalette.ColorRole.WindowText, QPalette.ColorRole.Text,
                 QPalette.ColorRole.ButtonText):
        palette.setColor(QPalette.ColorGroup.Disabled, role, QColor(MUTED))
    palette.setColor(QPalette.ColorGroup.Disabled, QPalette.ColorRole.Highlight,
                     QColor("#263246"))
    palette.setColor(QPalette.ColorGroup.Disabled, QPalette.ColorRole.HighlightedText,
                     QColor("#8A95AD"))
    return palette


def theme_stylesheet() -> str:
    try:
        return THEME_PATH.read_text(encoding="utf-8")
    except OSError:
        return ""


def apply_dark_theme(app: QApplication) -> None:
    """Apply Fusion, a dark palette and the shared QSS to *app*."""
    app.setStyle("Fusion")
    app.setPalette(dark_palette())
    app.setStyleSheet(theme_stylesheet())
    app.setProperty("vqeafDarkTheme", True)


def ensure_dark_theme(app: QApplication | None = None) -> None:
    """Make every entry point dark, including test/embedded window hosts."""
    application = app or QApplication.instance()
    if application is None:
        return
    active = bool(application.property("vqeafDarkTheme"))
    if active and application.styleSheet().strip():
        return
    apply_dark_theme(application)


def theme_is_active(app: QApplication | None = None) -> bool:
    application = app or QApplication.instance()
    if application is None:
        return False
    return (bool(application.property("vqeafDarkTheme"))
            and bool(application.styleSheet().strip()))