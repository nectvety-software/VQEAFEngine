"""Lift the .qeapp build ceilings in a staged SDK.

The SDK that ships inside the OS hard-codes two limits in ``sdk/qeapp/package.py``:

    MAX_PACKAGE_SIZE = 512 * 1024
    MAX_PACKAGE_ENTRIES = 32

and repeats the byte ceiling as a literal inside ``sdk/compiler/qecompile.py``.
Those numbers describe the *device*, which loads a package into RAM; they are
wrong for the desktop builder, where an image-heavy project hits "Violet runtime
package limit is 512 KiB" before anything is ever run.

The repo's own SDK now defaults both ceilings to the 4 GiB zip-bomb guard
(development builds are not size-limited), so this script is only a fallback for
an older staged checkout that still hard-codes the numbers. Rather than rewrite
every comparison (``package.py`` uses the constant in six places, including a
read cap), the constants themselves are made env-driven at import time:

    VQEAF_QEAPP_MAX_BYTES     default 4294967296 = no ceiling (0 = same)
    VQEAF_QEAPP_MAX_ENTRIES   default 4294967296 = no ceiling (0 = same)

A hard 4 GiB guard survives even with 0, so a corrupt length field cannot make
the builder allocate without bound. The same patch also removes the stale
"512 KiB" text from error messages and docstrings: once the ceiling is
configurable, a literal is a lie.

The environment is the single knob on purpose: a build launched from the IDE, from
``vqea.py``, or by hand all read the same value.

Usage: python patch_sdk_limits.py <stage-dir>
Exits 0 when the files are already patched or were patched successfully;
exits 1 when an anchor is missing, so a renamed upstream SDK fails loudly.
"""
from __future__ import annotations

import pathlib
import sys

CEILING_HELPER = '''QEAPP_HARD_CEILING = 4 * 1024 * 1024 * 1024


def _env_ceiling(name, default, hard=QEAPP_HARD_CEILING):
    """A build ceiling from the environment; 0 means "no ceiling".

    Development builds are not size-limited: the package is a file on disk
    here, not a buffer inside a phone's RAM, so both ceilings default to the
    4 GiB zip-bomb guard. Set the environment variable to impose a budget.
    """
    raw = os.environ.get(name, "").strip()
    if not raw:
        return default
    try:
        value = int(raw, 10)
    except ValueError:
        raise ValueError("%s must be an integer, got %r" % (name, raw))
    if value < 0:
        raise ValueError("%s must be zero or positive, got %d" % (name, value))
    return hard if value == 0 else min(value, hard)
'''

PACKAGE_OLD = """MAX_PACKAGE_SIZE = 512 * 1024
MAX_PACKAGE_ENTRIES = 32
"""

PACKAGE_NEW = CEILING_HELPER + '''

MAX_PACKAGE_SIZE = _env_ceiling("VQEAF_QEAPP_MAX_BYTES", QEAPP_HARD_CEILING)
MAX_PACKAGE_ENTRIES = _env_ceiling("VQEAF_QEAPP_MAX_ENTRIES", QEAPP_HARD_CEILING)


def _too_large(what="package"):
    """Name the ceiling that actually applied, not the on-device default."""
    return "%s exceeds %d bytes (VQEAF_QEAPP_MAX_BYTES)" % (what, MAX_PACKAGE_SIZE)
'''

# Every message that quoted the default now quotes the live value.
PACKAGE_TEXT_SWAPS = (
    ('raise QEAPPError("PACKAGE_TOO_LARGE", "package exceeds 512 KiB")',
     'raise QEAPPError("PACKAGE_TOO_LARGE", _too_large())'),
    ('"package contents exceed 512 KiB")',
     '_too_large("package contents"))'),
    ("    The package must be a regular local file, at most 512 KiB, and use only",
     "    The package must be a regular local file, within MAX_PACKAGE_SIZE, and use only"),
)

COMPILE_ORIGINAL = '''        if package.stat().st_size > 512 * 1024:
            raise ValueError("Violet runtime package limit is 512 KiB")'''

COMPILE_NEW = '''        max_bytes = _env_ceiling("VQEAF_QEAPP_MAX_BYTES", QEAPP_HARD_CEILING)
        if package.stat().st_size > max_bytes:
            raise ValueError(
                "package is %d bytes; limit is %d (VQEAF_QEAPP_MAX_BYTES; unset = unlimited)"
                % (package.stat().st_size, max_bytes)
            )'''

COMPILE_HELPER = CEILING_HELPER + "\n"


def _patch_package(path: pathlib.Path) -> str:
    text = path.read_text(encoding="utf-8")
    if "_env_ceiling" in text:
        return "already"
    if PACKAGE_OLD not in text:
        raise SystemExit(f"cannot find the package limits block in {path}")
    if "import os" not in text:
        raise SystemExit(f"cannot find 'import os' in {path}")
    text = text.replace(PACKAGE_OLD, PACKAGE_NEW, 1)
    for old, new in PACKAGE_TEXT_SWAPS:
        if old in text:
            text = text.replace(old, new)
    path.write_text(text, encoding="utf-8")
    return "patched"


def _patch_compile(path: pathlib.Path) -> str:
    text = path.read_text(encoding="utf-8")
    if "_env_ceiling" in text:
        return "already"
    if COMPILE_ORIGINAL not in text:
        raise SystemExit(f"cannot find the 512 KiB check in {path}")
    if "import os" not in text:
        raise SystemExit(f"cannot find 'import os' in {path}")
    text = text.replace(COMPILE_ORIGINAL, COMPILE_NEW, 1)
    marker = "\ndef project_file("
    if marker not in text:
        raise SystemExit(f"cannot find project_file() in {path}")
    text = text.replace(marker, "\n" + COMPILE_HELPER + "\ndef project_file(", 1)
    path.write_text(text, encoding="utf-8")
    return "patched"


def main(stage: pathlib.Path) -> int:
    targets = (
        (stage / "sdk" / "qeapp" / "package.py", _patch_package),
        (stage / "sdk" / "compiler" / "qecompile.py", _patch_compile),
    )
    for path, handler in targets:
        if not path.is_file():
            raise SystemExit(f"not a staged SDK file: {path}")
        print(f"{handler(path)} {path}")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_sdk_limits.py <stage-dir>")
    raise SystemExit(main(pathlib.Path(sys.argv[1])))
