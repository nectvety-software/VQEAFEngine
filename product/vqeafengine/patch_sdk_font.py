"""Mirror the Rust manifest.font check into a staged Python ``qeaf.py``.

The SDK wheel that ships with the older OS checkout predates the per-app font selector.
Without this step the Python build accepts any ``manifest.font`` value, ships the
package, and the Rust engine later rejects it with MANIFEST_INVALID at run time.
Keeping the two validators in agreement means a green build is a runnable app.

Usage: python patch_sdk_font.py <path-to-qeaf.py>
Exits 0 when the file already has the check or was patched successfully;
exits 1 when an anchor is missing (so a renamed upstream SDK fails loudly).
"""
from __future__ import annotations

import pathlib
import sys

DECLARATION = '''KNOWN_FONTS = (
    "google-sans-flex",
    "roboto",
    "ubuntu",
    "kanit",
    "prompt",
    "bitcount-single",
    "montserrat",
    "tiktok-sans",
    "noto-sans-cuneiform",
    "be-vietnam-pro",
    "inter",
    "open-sans",
    "noto-sans",
    "oswald",
    "playfair-display",
)

'''

CHECK = '''    if "font" in m and m["font"] is not None:
        font = m["font"]
        if not isinstance(font, str) or font not in KNOWN_FONTS:
            errors.append("font must be one of: " + ", ".join(KNOWN_FONTS))
'''

DECLARATION_ANCHOR = "ENTRY_RE = re.compile("
CHECK_ANCHOR = "    return errors"


def patch(path: pathlib.Path) -> str:
    text = path.read_text(encoding="utf-8")
    if "KNOWN_FONTS" in text:
        return "already"
    if DECLARATION_ANCHOR not in text:
        raise SystemExit(f"Cannot find {DECLARATION_ANCHOR!r} in {path}")
    index = text.index(DECLARATION_ANCHOR)
    text = text[:index] + DECLARATION + text[index:]
    if CHECK_ANCHOR not in text:
        raise SystemExit(f"Cannot find validator tail {CHECK_ANCHOR!r} in {path}")
    tail = text.index(CHECK_ANCHOR)
    text = text[:tail] + CHECK + text[tail:]
    path.write_text(text, encoding="utf-8")
    return "patched"


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_sdk_font.py <qeaf.py>")
    target = pathlib.Path(sys.argv[1])
    if not target.is_file():
        raise SystemExit(f"not a file: {target}")
    print(f"{patch(target)} {target}")
