"""Resolve the VQEAF SDK (qeaf CLI, compiler, simulator) for QEAPP projects.

The SDK lives in the QEAFIVELS-Os repository (sdk/cli/qeaf.py). Lookup order:
VQEAF_SDK env var, an `sdk/cli/qeaf.py` in an ancestor of the project or of
this engine repo, then the default install location on this machine.
"""
from __future__ import annotations

import json
import os
import re
import sys
from pathlib import Path

DEFAULT_SDK_CLI = Path("D:/QEAFIVELS-Os/sdk/cli/qeaf.py")
ENGINE_ROOT = Path(__file__).resolve().parent.parent


def sdk_python() -> str:
    """Python host for the qeaf CLI.

    A frozen IDE's sys.executable is the GUI exe itself, so SDK scripts must
    run on the bundled console host instead. Source checkouts use their own
    interpreter (the bundled host may predate the qeaf allowlist).
    """
    if getattr(sys, "frozen", False):
        bundled = ENGINE_ROOT / "runtime" / "VQEAFPython.exe"
        if bundled.is_file():
            return str(bundled)
    return sys.executable


def bundled_zig(cli: Path) -> Path | None:
    exe = os_root(cli) / "sdk" / "toolchain" / "zig" / "zig.exe"
    return exe if exe.is_file() else None


def resolve_sdk_cli(project_path: str | Path | None = None) -> Path | None:
    env = os.environ.get("VQEAF_SDK", "").strip()
    if env:
        candidate = Path(env).expanduser()
        if candidate.is_file():
            return candidate.resolve()
    roots: list[Path] = []
    if project_path:
        roots.append(Path(project_path).expanduser().resolve())
    roots.append(ENGINE_ROOT)
    for root in roots:
        for parent in (root, *root.parents):
            candidate = parent / "sdk" / "cli" / "qeaf.py"
            if candidate.is_file():
                return candidate.resolve()
    if DEFAULT_SDK_CLI.is_file():
        return DEFAULT_SDK_CLI.resolve()
    return None


def sdk_root(cli: Path) -> Path:
    return cli.resolve().parents[1]


def os_root(cli: Path) -> Path:
    return cli.resolve().parents[2]


def simulator_executable(cli: Path) -> Path | None:
    exe = os_root(cli) / "build" / "qeapp-simulator" / "qeaf-sim.exe"
    return exe if exe.is_file() else None


def is_qeapp_project(path: str | Path) -> bool:
    return read_manifest(path) is not None


# An image library is only useful when it is broad. These thresholds keep the
# project's own assets/ui/icons (one folder, a few files) from being picked up as
# "the library" and inflating every build.
LIBRARY_MIN_COLLECTIONS = 2
LIBRARY_MIN_FILES = 20


def default_asset_library() -> Path | None:
    """Locate the OS image library, or None when this machine has none.

    Mirrors ``vqea.py``'s discovery so a build started from the IDE finds the
    same tree a build started from the command line does. ``VQEAF_ASSET_LIBRARY``
    overrides discovery entirely.
    """
    configured = os.environ.get("VQEAF_ASSET_LIBRARY", "").strip()
    if configured:
        candidate = Path(configured).expanduser()
        return candidate.resolve() if candidate.is_dir() else None
    here = Path(__file__).resolve()
    candidates: list[Path] = []
    for root in (here.parent, *here.parent.parents):
        candidates.extend((
            root / "assets" / "imported",
            root / "assets" / "library",
            root / "VQEAFOS" / "assets" / "imported",
        ))
    candidates.extend((
        Path("D:/QeafivelsOfficial/VQEAFOS/assets/imported"),
        Path("D:/QeafivelsOfficial/QeafdropOs/assets/imported"),
        Path("D:/QEAFIVELS-Os/assets/imported"),
    ))
    seen: set[Path] = set()
    for candidate in candidates:
        if candidate in seen or not candidate.is_dir():
            continue
        seen.add(candidate)
        if len([item for item in candidate.iterdir() if item.is_dir()]) < LIBRARY_MIN_COLLECTIONS:
            continue
        files = sum(1 for item in candidate.rglob("*") if item.is_file())
        if files < LIBRARY_MIN_FILES:
            continue
        return candidate.resolve()
    return None


def read_manifest(path: str | Path) -> dict | None:
    manifest_path = Path(path) / "manifest.json"
    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return None
    if isinstance(data, dict) and data.get("format") == "qeapp":
        return data
    return None


def slugify(name: str) -> str:
    slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    return slug or "qeapp"


def package_name(project_path: str | Path) -> str:
    root = Path(project_path)
    try:
        data = json.loads((root / "packaging" / "package.json").read_text(encoding="utf-8"))
        name = str(data.get("name", "")).strip()
        if name:
            return name
    except (OSError, ValueError):
        pass
    return slugify(root.name)


def package_path(project_path: str | Path, config: str = "release") -> Path:
    folder = "releases" if config == "release" else config
    return Path(project_path) / "build" / folder / f"{package_name(project_path)}.qeapp"