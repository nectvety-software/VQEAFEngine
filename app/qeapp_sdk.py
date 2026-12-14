"""Resolve the VQEAF SDK (qeaf CLI, compiler, simulator) for QEAPP projects.

The SDK is a first-party part of this repository (`sdk/cli/qeaf.py`). Lookup
order: the `VQEAF_SDK` env var, an `sdk/cli/qeaf.py` in an ancestor of the
project, the repo/install tree this engine belongs to, then a legacy OS
checkout that older machines may still have.
"""
from __future__ import annotations

import json
import os
import re
import sys
from pathlib import Path

# Kept as a literal so prepare_app.py's overlay patch keeps a stable anchor.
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


def _toolchain_module(cli: Path):
    """Load the SDK's shared toolchain resolver, if this SDK ships one."""
    import importlib.util

    for source in (os_root(cli) / "sdk" / "compiler" / "toolchain.py",
                   sdk_root(cli) / "compiler" / "toolchain.py"):
        if source.is_file():
            spec = importlib.util.spec_from_file_location("qeaf_toolchain", source)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            return module
    return None


def bundled_zig(cli: Path) -> Path | None:
    """The Zig the SDK will use, mirroring the compiler's own resolution."""
    exe = os_root(cli) / "sdk" / "toolchain" / "zig" / "zig.exe"
    if exe.is_file():
        return exe
    module = _toolchain_module(cli)
    if module is not None:
        found = module.find_zig(required=False)
        if found:
            return Path(found)
    return None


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
    # Installed layout: <stage>/app next to <stage>/sdk (covered above), plus
    # older machines that still carry the standalone OS checkout.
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
            # Development checkout: the OS may sit beside the engine.
            root.parent / "QeafivelsOfficial" / "VQEAFOS" / "assets" / "imported",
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


def package_path(project_path: str | Path, config: str = "release",
                 target: str | None = None) -> Path:
    """The package path the compiler writes for `target` (None = project arch).

    `qeaf build --target` only adds the `-<arch>` suffix when the requested
    architecture differs from the project manifest, so the IDE must use the same
    rule when looking for the package it just built (Run builds x86_64 for the
    host simulator from an arm64 device project).
    """
    folder = "releases" if config == "release" else config
    suffix = ""
    if target:
        wanted = "arm64" if target == "aarch64" else target
        manifest = read_manifest(project_path) or {}
        arches = manifest.get("architecture") or []
        project_arch = ("arm64" if arches and arches[0] == "aarch64"
                        else arches[0] if arches else None)
        if project_arch and wanted != project_arch:
            suffix = "-" + wanted
    return Path(project_path) / "build" / folder / f"{package_name(project_path)}{suffix}.qeapp"