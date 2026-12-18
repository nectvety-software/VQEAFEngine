"""Bundled UI fonts for VQEAFEngine.

`fonts/font_catalog.json` is the single source of truth. The Rust core
(`qeaf_core::font::Family`), the SDK manifest validator and this module all
resolve the same ids, so a package that asks for ``kanit`` renders Kanit in the
IDE preview and on the device.

The release overlay copies only the faces listed in the catalog into
resources/fonts so the frozen IDE can register them without shipping the whole
upstream archive.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

CATALOG_RELATIVE = Path("fonts") / "font_catalog.json"

# Fallback used only when the catalog file is missing (e.g. an older install).
# Keep in sync with fonts/font_catalog.json; the Rust core has the mirror.
_FALLBACK_CATALOG = {
    "version": 1,
    "default": "ubuntu",
    "families": [
        {
            "id": "google-sans-flex",
            "label": "Google Sans Flex",
            "folder": "Google_Sans_Flex",
            "regular": "Google_Sans_Flex/static/GoogleSansFlex_36pt-Regular.ttf",
            "semibold": "Google_Sans_Flex/static/GoogleSansFlex_36pt-SemiBold.ttf",
            "bold": "Google_Sans_Flex/static/GoogleSansFlex_36pt-Bold.ttf",
            "license": "Google_Sans_Flex/OFL.txt"
        },
        {
            "id": "roboto",
            "label": "Roboto",
            "folder": "Roboto",
            "regular": "Roboto/static/Roboto-Regular.ttf",
            "semibold": "Roboto/static/Roboto-SemiBold.ttf",
            "bold": "Roboto/static/Roboto-Bold.ttf",
            "license": "Roboto/OFL.txt"
        },
        {
            "id": "ubuntu",
            "label": "Ubuntu",
            "folder": "Ubuntu",
            "regular": "Ubuntu/Ubuntu-Regular.ttf",
            "semibold": "Ubuntu/Ubuntu-Bold.ttf",
            "bold": "Ubuntu/Ubuntu-Bold.ttf",
            "license": "Ubuntu/UFL.txt"
        },
        {
            "id": "kanit",
            "label": "Kanit",
            "folder": "Kanit",
            "regular": "Kanit/Kanit-Regular.ttf",
            "semibold": "Kanit/Kanit-SemiBold.ttf",
            "bold": "Kanit/Kanit-Bold.ttf",
            "license": "Kanit/OFL.txt"
        },
        {
            "id": "prompt",
            "label": "Prompt",
            "folder": "Prompt",
            "regular": "Prompt/Prompt-Regular.ttf",
            "semibold": "Prompt/Prompt-SemiBold.ttf",
            "bold": "Prompt/Prompt-Bold.ttf",
            "license": "Prompt/OFL.txt"
        },
        {
            "id": "bitcount-single",
            "label": "Bitcount Single",
            "folder": "Bitcount_Single",
            "regular": "Bitcount_Single/static/BitcountSingle-Regular.ttf",
            "semibold": "Bitcount_Single/static/BitcountSingle-SemiBold.ttf",
            "bold": "Bitcount_Single/static/BitcountSingle-Bold.ttf",
            "license": "Bitcount_Single/OFL.txt"
        },
        {
            "id": "montserrat",
            "label": "Montserrat",
            "folder": "Montserrat",
            "regular": "Montserrat/static/Montserrat-Regular.ttf",
            "semibold": "Montserrat/static/Montserrat-SemiBold.ttf",
            "bold": "Montserrat/static/Montserrat-Bold.ttf",
            "license": "Montserrat/OFL.txt"
        },
        {
            "id": "tiktok-sans",
            "label": "TikTok Sans",
            "folder": "TikTok_Sans",
            "regular": "TikTok_Sans/static/TikTokSans-Regular.ttf",
            "semibold": "TikTok_Sans/static/TikTokSans-SemiBold.ttf",
            "bold": "TikTok_Sans/static/TikTokSans-Bold.ttf",
            "license": "TikTok_Sans/OFL.txt"
        },
        {
            "id": "noto-sans-cuneiform",
            "label": "Noto Sans Cuneiform",
            "folder": "Noto_Sans_Cuneiform",
            "regular": "Noto_Sans_Cuneiform/NotoSansCuneiform-Regular.ttf",
            "semibold": "Noto_Sans_Cuneiform/NotoSansCuneiform-Regular.ttf",
            "bold": "Noto_Sans_Cuneiform/NotoSansCuneiform-Regular.ttf",
            "license": "Noto_Sans_Cuneiform/OFL.txt"
        },
        {
            "id": "be-vietnam-pro",
            "label": "Be Vietnam Pro",
            "folder": "Be_Vietnam_Pro",
            "regular": "Be_Vietnam_Pro/BeVietnamPro-Regular.ttf",
            "semibold": "Be_Vietnam_Pro/BeVietnamPro-SemiBold.ttf",
            "bold": "Be_Vietnam_Pro/BeVietnamPro-Bold.ttf",
            "license": "Be_Vietnam_Pro/OFL.txt"
        },
        {
            "id": "inter",
            "label": "Inter",
            "folder": "Inter",
            "regular": "Inter/static/Inter-Regular.ttf",
            "semibold": "Inter/static/Inter-SemiBold.ttf",
            "bold": "Inter/static/Inter-Bold.ttf",
            "license": "Inter/OFL.txt"
        },
        {
            "id": "open-sans",
            "label": "Open Sans",
            "folder": "Open_Sans",
            "regular": "Open_Sans/static/OpenSans-Regular.ttf",
            "semibold": "Open_Sans/static/OpenSans-SemiBold.ttf",
            "bold": "Open_Sans/static/OpenSans-Bold.ttf",
            "license": "Open_Sans/OFL.txt"
        },
        {
            "id": "noto-sans",
            "label": "Noto Sans",
            "folder": "Noto_Sans",
            "regular": "Noto_Sans/static/NotoSans-Regular.ttf",
            "semibold": "Noto_Sans/static/NotoSans-SemiBold.ttf",
            "bold": "Noto_Sans/static/NotoSans-Bold.ttf",
            "license": "Noto_Sans/OFL.txt"
        },
        {
            "id": "oswald",
            "label": "Oswald",
            "folder": "Oswald",
            "regular": "Oswald/static/Oswald-Regular.ttf",
            "semibold": "Oswald/static/Oswald-SemiBold.ttf",
            "bold": "Oswald/static/Oswald-Bold.ttf",
            "license": "Oswald/OFL.txt"
        },
        {
            "id": "playfair-display",
            "label": "Playfair Display",
            "folder": "Playfair_Display",
            "regular": "Playfair_Display/static/PlayfairDisplay-Regular.ttf",
            "semibold": "Playfair_Display/static/PlayfairDisplay-SemiBold.ttf",
            "bold": "Playfair_Display/static/PlayfairDisplay-Bold.ttf",
            "license": "Playfair_Display/OFL.txt"
        }
    ]
}

DEFAULT_FONT_ID = "ubuntu"
SYSTEM_FONT_LABEL = "Theo hệ thống"


def font_roots() -> tuple[Path, ...]:
    """Locations searched for the bundled fonts tree, in priority order."""
    here = Path(__file__).resolve()
    roots = [here.parent / "resources" / "fonts"]
    roots.append(here.parent.parent / "fonts")
    if getattr(sys, "frozen", False):
        roots.append(Path(sys.executable).resolve().parent / "fonts")
    return tuple(dict.fromkeys(root for root in roots if root.is_dir()))


def _read_catalog() -> dict:
    for root in font_roots():
        candidate = root / "font_catalog.json"
        if candidate.is_file():
            try:
                data = json.loads(candidate.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if isinstance(data, dict) and isinstance(data.get("families"), list):
                return data
    # resources/fonts keeps faces only; the catalog may sit one level up.
    here = Path(__file__).resolve()
    for parent in (here.parent.parent, Path(sys.executable).resolve().parent if getattr(sys, "frozen", False) else here.parent.parent):
        candidate = parent / CATALOG_RELATIVE
        if candidate.is_file():
            try:
                data = json.loads(candidate.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                continue
            if isinstance(data, dict) and isinstance(data.get("families"), list):
                return data
    return _FALLBACK_CATALOG


def font_catalog() -> tuple[dict, ...]:
    """Normalised catalog families: id, label, folder, regular, semibold, bold."""
    families: list[dict] = []
    for raw in _read_catalog().get("families", []):
        if not isinstance(raw, dict):
            continue
        font_id = str(raw.get("id") or "").strip().lower()
        label = str(raw.get("label") or "").strip()
        regular = str(raw.get("regular") or "").strip()
        if not font_id or not label or not regular:
            continue
        families.append(
            {
                "id": font_id,
                "label": label,
                "folder": str(raw.get("folder") or ""),
                "regular": regular,
                "semibold": str(raw.get("semibold") or raw.get("bold") or regular),
                "bold": str(raw.get("bold") or raw.get("semibold") or regular),
                "license": str(raw.get("license") or ""),
                "use": str(raw.get("use") or ""),
                "roles": tuple(raw.get("roles") or ()),
                "note": str(raw.get("note") or ""),
            }
        )
    return tuple(families)


def catalog_default() -> str:
    value = str(_read_catalog().get("default") or DEFAULT_FONT_ID).strip().lower()
    known = {family["id"] for family in font_catalog()}
    return value if value in known else DEFAULT_FONT_ID


def font_id_choices() -> tuple[str, ...]:
    return tuple(family["id"] for family in font_catalog())


def font_labels() -> dict[str, str]:
    return {family["id"]: family["label"] for family in font_catalog()}


def font_id_for(value: str | None, *, default: str | None = None) -> str:
    """Resolve an id or a display label to a catalog id."""
    fallback = default or catalog_default()
    text = str(value or "").strip().lower()
    if not text:
        return fallback
    known = font_labels()
    if text in known:
        return text
    for font_id, label in known.items():
        if label.lower() == text:
            return font_id
    return fallback


# --- Legacy label-based helpers (IDE settings still store display labels) ----

def _legacy_catalog() -> tuple[tuple[str, str, tuple[tuple[str, str], ...]], ...]:
    entries = []
    for family in font_catalog():
        faces = [("Regular", family["regular"])]
        if family["semibold"] != family["regular"]:
            faces.append(("SemiBold", family["semibold"]))
        if family["bold"] != family["semibold"]:
            faces.append(("Bold", family["bold"]))
        entries.append((family["label"], family["folder"], tuple(faces)))
    return tuple(entries)


FONT_CATALOG = _legacy_catalog()

BUNDLED_FILES = tuple(
    dict.fromkeys(
        [rel for _label, _folder, faces in FONT_CATALOG for _style, rel in faces]
        + [family["license"] for family in font_catalog() if family["license"]]
    )
)

FONT_CHOICES = tuple(label for label, _folder, _faces in FONT_CATALOG)


def font_file(relative_path: str) -> Path | None:
    for root in font_roots():
        candidate = root / relative_path
        if candidate.is_file():
            return candidate
    return None


def available_font_families() -> tuple[str, ...]:
    """Families whose regular face exists in the current tree."""
    available = []
    for family in font_catalog():
        if font_file(family["regular"]) is not None:
            available.append(family["label"])
    return tuple(available)


def available_font_ids() -> tuple[str, ...]:
    """Families usable for a QEAPP package (regular face present)."""
    return tuple(
        family["id"] for family in font_catalog() if font_file(family["regular"]) is not None
    )


def load_bundled_fonts() -> dict:
    """Register every staged face with Qt and report what was found."""
    from PySide6.QtGui import QFontDatabase

    loaded: list[str] = []
    missing: list[str] = []
    for _label, _folder, faces in FONT_CATALOG:
        for _style, relative_path in faces:
            path = font_file(relative_path)
            if path is None:
                missing.append(relative_path)
                continue
            font_id = QFontDatabase.addApplicationFont(str(path))
            if font_id < 0:
                missing.append(relative_path)
                continue
            loaded.extend(QFontDatabase.applicationFontFamilies(font_id))
    return {
        "loaded": sorted(set(loaded)),
        "missing": missing,
        "available": available_font_families(),
        "ids": available_font_ids(),
        "default": catalog_default(),
    }


def normalise_font_family(value: str | None) -> str:
    value = str(value or "system")
    return value if value in available_font_families() else "system"


def qt_font_family(label: str) -> str:
    """Resolve a catalog label to the family name reported by Qt.

    Some upstream faces expose a width/size suffix, for example Google Sans
    Flex 36pt, so an exact label lookup is not enough.
    """
    from PySide6.QtGui import QFontDatabase

    families = QFontDatabase.families()
    if label in families:
        return label
    matches = [name for name in families if name.startswith(label)]
    return min(matches, key=len) if matches else ""


def qt_font_family_for_id(font_id: str | None) -> str:
    """Resolve a catalog id (``kanit``) to the Qt family name."""
    resolved_id = font_id_for(font_id)
    label = font_labels().get(resolved_id, "")
    return qt_font_family(label) if label else ""


def apply_ui_font(app, family: str | None) -> bool:
    """Apply a bundled UI font to app before the main window is built."""
    family = normalise_font_family(family)
    if family == "system":
        return False
    from PySide6.QtGui import QFont

    resolved = qt_font_family(family)
    if not resolved:
        return False
    size = app.font().pointSizeF()
    if size <= 0:
        size = 10.0
    font = QFont(resolved)
    font.setPointSizeF(size)
    font.setStyleStrategy(QFont.PreferAntialias)
    app.setFont(font)
    return True
