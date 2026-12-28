#!/usr/bin/env python3
"""Compile an advanced VQEA bundle from a QEAPP project.

A .vqea is a deterministic, signed ZIP container. It wraps a normal signed
.qeapp payload together with optional font faces, advanced assets and a
manifest. The HMAC development key is the same trust profile as QEAPP: it
detects tampering by someone without the key, not publisher authenticity.

The format is defined by docs/VQEA_FORMAT.md. It is a distribution container,
not a replacement for the .qeapp runtime package.
"""
from __future__ import annotations

import argparse
import hashlib
import hmac
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

FORMAT = "vqea"
FORMAT_VERSION = 1
MANIFEST_NAME = "manifest.vqea.json"
SIGNATURE_NAME = "SIGNATURE"
DEV_KEY = b"VQEAF-QEAPP-DEV-KEY-2026"
SIG_HEADER = b"VQEAF-VQEA-V1\0"
# Build-time ceilings. These are SDK policy, not LinuxViolet enforcement: the OS
# installer unpacks the outer ZIP, extracts the payload .qeapp and copies
# fonts/ and advanced/. Nothing on the device checks 16 MiB/96 entries. Keep the
# defaults small so a developer notices an accidental huge bundle; pass
# --unlimited (or set the matching VQEAF_VQEA_MAX_* variable to 0) to lift them.
MAX_BUNDLE_SIZE = 16 * 1024 * 1024
MAX_ENTRIES = 96
MAX_ENTRY_SIZE = 16 * 1024 * 1024

# Last-resort guard against a zip bomb. These are never relaxed: they protect
# this process from allocating gigabytes for a file it was merely asked to
# inspect, and they sit far above any real bundle.
HARD_MAX_BUNDLE = 4 * 1024 * 1024 * 1024
HARD_MAX_ENTRY = 2 * 1024 * 1024 * 1024

# Advisory numbers shown by device_warnings(). LinuxViolet's qeaf-install does
# not enforce them; they are kept as a conservative SDK policy only.
DEVICE_MAX_BUNDLE = 16 * 1024 * 1024
DEVICE_MAX_ENTRY = 16 * 1024 * 1024
DEVICE_MAX_ENTRIES = 96

ZIP_TIME = (2026, 1, 1, 0, 0, 0)
ID_RE = re.compile(r"^[a-z0-9]+(?:[.-][a-z0-9]+)+$")
VERSION_RE = re.compile(r"^[0-9]+\.[0-9]+\.[0-9]+$")
PACKAGE_RE = re.compile(r"^[A-Za-z0-9_.-]+$")


class VQEAError(ValueError):
    """A structured VQEA failure."""

    def __init__(self, code: str, message: str) -> None:
        self.code = code
        self.message = message
        super().__init__(f"{code}: {message}")


def _parse_limit(name: str, raw: str) -> int:
    try:
        value = int(str(raw).strip(), 10)
    except ValueError:
        raise VQEAError("INVALID_LIMIT", f"{name} must be an integer, got {raw!r}") from None
    if value < 0:
        raise VQEAError("INVALID_LIMIT", f"{name} must be zero or positive, got {value}")
    return value


def _env_limit(name: str, default: int) -> int:
    """A ceiling from the environment, falling back to `default`.

    0 means "no limit". An empty or absent variable keeps the default so a
    stale shell export cannot silently change the download format.
    """
    raw = os.environ.get(name, "").strip()
    return default if not raw else _parse_limit(name, raw)


def _bundle_limits(overrides: dict[str, int | None] | None = None) -> tuple[int, int, int]:
    """(bundle_bytes, entries, entry_bytes). 0 disables that ceiling.

    Explicit `overrides` (from the CLI) win over the environment, which wins over
    the module defaults. Hard bomb guards are applied last and only ever shrink
    the effective limit when it is unlimited.
    """
    values = {
        "bundle": overrides.get("bundle") if overrides else None,
        "entries": overrides.get("entries") if overrides else None,
        "entry": overrides.get("entry") if overrides else None,
    }
    bundle = (values["bundle"] if values["bundle"] is not None
              else _env_limit("VQEAF_VQEA_MAX_BUNDLE", MAX_BUNDLE_SIZE))
    entries = (values["entries"] if values["entries"] is not None
               else _env_limit("VQEAF_VQEA_MAX_ENTRIES", MAX_ENTRIES))
    entry = (values["entry"] if values["entry"] is not None
             else _env_limit("VQEAF_VQEA_MAX_ENTRY", MAX_ENTRY_SIZE))
    bundle = HARD_MAX_BUNDLE if bundle == 0 else min(bundle, HARD_MAX_BUNDLE)
    entry = HARD_MAX_ENTRY if entry == 0 else min(entry, HARD_MAX_ENTRY)
    entries = entries or HARD_MAX_BUNDLE  # an unlimited entry count is index-bound, not size-bound
    return bundle, entries, entry


def _over(limit: int, value: int) -> bool:
    return limit > 0 and value > limit


def device_warnings(path: Path) -> list[str]:
    """Flag a bundle above the SDK's conservative device policy, without blocking.

    LinuxViolet's qeaf-install does not enforce these numbers today. They stay
    advisory so a large project can still be assembled and inspected; the note
    is a warning that the bundle is beyond the intended device profile, not a
    claim that install will fail.
    """
    notes: list[str] = []
    path = path.expanduser().resolve()
    size = path.stat().st_size
    if size > DEVICE_MAX_BUNDLE:
        notes.append(
            f"bundle is {size} bytes; the SDK device policy is {DEVICE_MAX_BUNDLE} "
            f"(advisory - LinuxViolet does not enforce it today)"
        )
    try:
        with zipfile.ZipFile(path) as archive:
            infos = archive.infolist()
    except zipfile.BadZipFile:
        return notes
    if len(infos) > DEVICE_MAX_ENTRIES:
        notes.append(
            f"bundle has {len(infos)} entries; the SDK device policy is "
            f"{DEVICE_MAX_ENTRIES} (advisory - LinuxViolet does not enforce it)"
        )
    oversized = [i.filename for i in infos if i.file_size > DEVICE_MAX_ENTRY]
    if oversized:
        notes.append(
            f"{len(oversized)} entry(s) exceed {DEVICE_MAX_ENTRY} bytes "
            f"(zip::MAX_ENTRY_BYTES); first: {oversized[0]}"
        )
    return notes


def _sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def _safe_name(name: str) -> str:
    if not name or "\\" in name or name.startswith("/"):
        raise VQEAError("UNSAFE_PATH", f"unsafe archive path: {name!r}")
    parts = PurePosixPath(name).parts
    if any(part in ("", ".", "..") for part in parts):
        raise VQEAError("UNSAFE_PATH", f"unsafe archive path: {name!r}")
    return name


def _signature(entries: dict[str, bytes]) -> str:
    digest = hmac.new(DEV_KEY, SIG_HEADER, hashlib.sha256)
    for name in sorted(entries):
        if name == SIGNATURE_NAME:
            continue
        data = entries[name]
        digest.update(name.encode("utf-8"))
        digest.update(b"\0")
        digest.update(struct.pack("<I", len(data)))
        digest.update(data)
    return digest.hexdigest()


def sign_entries(entries: dict[str, bytes]) -> str:
    """Public container signature for `entries`, as a hex string.

    `SIGNATURE` itself is excluded from the digest, so callers can pass the
    entries they intend to write and then store the result:

        entries["SIGNATURE"] = sign_entries(entries).encode("ascii")

    Kept public because the NovaLinux test-package builder signs its `.vqea`
    with the SDK; it must not depend on a private helper that may be renamed.
    """
    return _signature(entries)


def _read_json(path: Path) -> dict:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        raise VQEAError("MANIFEST_INVALID", f"cannot read {path}: {exc}") from exc
    if not isinstance(value, dict):
        raise VQEAError("MANIFEST_INVALID", f"{path} must contain a JSON object")
    return value


def _package_name(project: Path) -> str:
    try:
        packaging = _read_json(project / "packaging" / "package.json")
    except VQEAError:
        packaging = {}
    name = str(packaging.get("name", "") or "").strip()
    if not name:
        name = re.sub(r"[^a-z0-9]+", "-", project.name.lower()).strip("-") or "qeapp"
    if not PACKAGE_RE.fullmatch(name):
        raise VQEAError("PACKAGE_INVALID", f"invalid output package name: {name!r}")
    return name


def _validate_manifest(manifest: dict) -> None:
    required = (
        "format", "format_version", "id", "name", "version", "min_os",
        "entry", "architecture", "permissions", "dependencies",
    )
    missing = [key for key in required if key not in manifest]
    if missing:
        raise VQEAError("MANIFEST_INVALID", "missing fields: " + ", ".join(missing))
    if manifest.get("format") != "qeapp":
        raise VQEAError("MANIFEST_INVALID", "format must be qeapp")
    if not isinstance(manifest.get("format_version"), int):
        raise VQEAError("MANIFEST_INVALID", "format_version must be an integer")
    if not ID_RE.fullmatch(str(manifest.get("id", ""))):
        raise VQEAError("MANIFEST_INVALID", "id must be a reverse-domain identifier")
    if not VERSION_RE.fullmatch(str(manifest.get("version", ""))):
        raise VQEAError("MANIFEST_INVALID", "version must be MAJOR.MINOR.PATCH")
    if not isinstance(manifest.get("architecture"), list) or not manifest["architecture"]:
        raise VQEAError("MANIFEST_INVALID", "architecture must be a non-empty list")


def _license_for(font_path: Path) -> Path | None:
    for folder in (font_path.parent, *font_path.parents):
        for name in ("OFL.txt", "UFL.txt", "LICENSE.txt"):
            candidate = folder / name
            if candidate.is_file():
                return candidate
    return None


def _find_sdk_cli(project: Path, explicit: str | Path | None = None) -> Path | None:
    if explicit:
        candidate = Path(explicit).expanduser().resolve()
        if candidate.is_file():
            return candidate
        raise VQEAError("SDK_NOT_FOUND", f"SDK CLI not found: {candidate}")
    env = os.environ.get("VQEAF_SDK", "").strip()
    if env:
        candidate = Path(env).expanduser()
        if candidate.is_file():
            return candidate.resolve()
    here = Path(__file__).resolve()
    roots = [project, *project.parents, here.parent, *here.parent.parents, Path.cwd()]
    for root in roots:
        for candidate in (root / "sdk" / "cli" / "qeaf.py", root / "cli" / "qeaf.py"):
            if candidate.is_file():
                return candidate.resolve()
    return None


def _find_zig(cli: Path) -> Path | None:
    """Locate the SDK-pinned Zig release through the shared resolver."""
    candidates = [
        Path(__file__).resolve().parents[1] / "compiler" / "toolchain.py",
        cli.parent.parent / "compiler" / "toolchain.py",
    ]
    configured = os.environ.get("ZIG", "").strip()
    if configured and Path(configured).is_file():
        return Path(configured)
    for source in candidates:
        if not source.is_file():
            continue
        spec = importlib.util.spec_from_file_location("qeaf_toolchain", source)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        found = module.find_zig(required=False)
        if found:
            return Path(found)
    return None


def _run_sdk_build(project: Path, config: str, cli: Path, python: str | None) -> None:
    env = os.environ.copy()
    env["VQEAF_SDK"] = str(cli)
    env["PYTHONIOENCODING"] = "utf-8"
    zig = _find_zig(cli)
    if zig is not None:
        env.setdefault("ZIG", str(zig))
    cmd = [python or sys.executable, str(cli), "build", str(project), "--config", config]
    proc = subprocess.run(cmd, cwd=project, env=env, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if proc.returncode != 0:
        raise VQEAError("PACKAGE_BUILD_FAILED",
                        f"qeaf build exited {proc.returncode}: {proc.stdout.strip()}")


def _check_package(package: Path, cli: Path, python: str | None) -> None:
    env = os.environ.copy()
    env["PYTHONIOENCODING"] = "utf-8"
    cmd = [python or sys.executable, str(cli), "preview", str(package)]
    proc = subprocess.run(cmd, cwd=package.parent, env=env, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if proc.returncode != 0:
        raise VQEAError("PACKAGE_INVALID", proc.stdout.strip() or "qeaf preview failed")


def _add_font(entries: dict[str, bytes], manifest_fonts: list[dict],
              font_path: Path, license_names: dict[Path, str]) -> None:
    source = font_path.expanduser().resolve()
    if source.suffix.lower() not in (".ttf", ".otf") or not source.is_file():
        raise VQEAError("FONT_INVALID", f"not a TTF/OTF font: {font_path}")
    stem = re.sub(r"[^A-Za-z0-9_.-]+", "-", source.stem).strip("-") or "font"
    arcname = f"fonts/{stem}{source.suffix.lower()}"
    suffix = 2
    while arcname in entries:
        arcname = f"fonts/{stem}-{suffix}{source.suffix.lower()}"
        suffix += 1
    data = source.read_bytes()
    entries[arcname] = data
    record = {"name": source.stem, "path": arcname, "size": len(data), "sha256": _sha256(data)}
    license_path = _license_for(source)
    if license_path is not None:
        resolved = license_path.resolve()
        if resolved not in license_names:
            license_arc = f"fonts/licenses/{resolved.name}"
            if license_arc in entries:
                license_arc = f"fonts/licenses/{_sha256(resolved.read_bytes())[:8]}-{resolved.name}"
            entries[license_arc] = resolved.read_bytes()
            license_names[resolved] = license_arc
        record["license"] = license_names[resolved]
    manifest_fonts.append(record)


def _add_tree(entries: dict[str, bytes], source: Path, prefix: str) -> tuple[int, int, list[str]]:
    """Copy every file under `source` into `entries` under `prefix/`.

    Returns (file_count, byte_count, skipped_names). Symlinks are skipped rather
    than followed: a bundle is a distribution artifact, and a link that resolves
    on this machine may dangle on the device.
    """
    root = source.resolve()
    count = 0
    total = 0
    skipped: list[str] = []
    for file in sorted(root.rglob("*")):
        if file.is_symlink():
            skipped.append(file.relative_to(root).as_posix())
            continue
        if not file.is_file():
            continue
        relative = file.relative_to(root).as_posix()
        arcname = _safe_name(f"{prefix}/{relative}")
        data = file.read_bytes()
        entries[arcname] = data
        count += 1
        total += len(data)
    return count, total, skipped


def bundle_entries(project: Path, config: str, package: Path, *,
                   fonts: tuple[Path, ...] = (),
                   advanced_dir: Path | None = None,
                   library_dir: Path | None = None) -> tuple[dict, dict]:
    manifest = _read_json(project / "manifest.json")
    _validate_manifest(manifest)
    payload = package.read_bytes()
    if not payload.startswith(b"PK"):
        raise VQEAError("PACKAGE_INVALID", f"{package} is not a ZIP package")
    payload_path = f"payload/{package.name}"
    entries: dict[str, bytes] = {payload_path: payload}
    manifest_fonts: list[dict] = []
    licenses: dict[Path, str] = {}
    for font in fonts:
        _add_font(entries, manifest_fonts, Path(font), licenses)
    features = ["signed-container"]
    if manifest_fonts:
        features.append("embedded-fonts")
    advanced_count = 0
    advanced_bytes = 0
    asset_library: dict = {"path": "assets", "file_count": 0, "size": 0, "roots": []}
    if advanced_dir is not None and advanced_dir.is_dir():
        advanced_count, advanced_bytes, _ = _add_tree(entries, advanced_dir, "advanced")
        if advanced_count:
            features.append("advanced-assets")
    if library_dir is not None and library_dir.is_dir():
        # Bundle metadata for host tools. LinuxViolet's qeaf-install copies
        # fonts/ and advanced/ next to the app, but NOT assets/ outside the
        # payload, so an installed app cannot read this tree. Runtime assets
        # belong in advanced/ or in the payload .qeapp's assets/.
        library_count, library_bytes, library_skipped = _add_tree(entries, library_dir, "assets")
        asset_library = {
            "path": "assets",
            "file_count": library_count,
            "size": library_bytes,
            "roots": sorted(
                item.name for item in library_dir.resolve().iterdir() if item.is_dir()
            ),
            "skipped": library_skipped,
        }
        if library_count:
            features.append("asset-library")
    metainfo = {
        "format": FORMAT,
        "format_version": FORMAT_VERSION,
        "id": manifest["id"],
        "name": manifest["name"],
        "version": manifest["version"],
        "min_os": manifest["min_os"],
        "architecture": manifest["architecture"],
        "abi_version": manifest.get("abi_version", 0),
        "entry": payload_path,
        "package": {
            "path": payload_path,
            "name": package.name,
            "size": len(payload),
            "sha256": _sha256(payload),
        },
        "fonts": manifest_fonts,
        "advanced": {
            "features": features,
            "asset_count": advanced_count,
            "asset_bytes": advanced_bytes,
            "source_manifest": "manifest.json",
            "config": config,
        },
        "asset_library": asset_library,
        "created_by": "VQEAFEngine vqea 1.0.0",
    }
    entries[MANIFEST_NAME] = json.dumps(
        metainfo, indent=2, sort_keys=True, ensure_ascii=False
    ).encode("utf-8")
    entries[SIGNATURE_NAME] = sign_entries(entries).encode("ascii")
    return entries, metainfo


def write_bundle(entries: dict[str, bytes], output: Path,
                 limits: dict[str, int | None] | None = None) -> None:
    max_bundle, max_entries, max_entry = _bundle_limits(limits)
    if _over(max_entries, len(entries)):
        raise VQEAError("TOO_MANY_ENTRIES", f"{len(entries)} entries exceeds {max_entries}")
    if _over(max_bundle, sum(len(data) for data in entries.values())):
        raise VQEAError("BUNDLE_TOO_LARGE", "uncompressed payload exceeds limit")
    output = output.expanduser().resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    fd, temp_name = tempfile.mkstemp(prefix=output.stem + ".", suffix=".tmp", dir=output.parent)
    os.close(fd)
    temp = Path(temp_name)
    try:
        with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
            for name in sorted(entries):
                _safe_name(name)
                data = entries[name]
                if _over(max_entry, len(data)):
                    raise VQEAError("ENTRY_TOO_LARGE", name)
                info = zipfile.ZipInfo(name, date_time=ZIP_TIME)
                info.compress_type = (zipfile.ZIP_STORED if name.endswith((".vqg", ".qeapp"))
                                      or name == SIGNATURE_NAME else zipfile.ZIP_DEFLATED)
                info.external_attr = 0o644 << 16
                archive.writestr(info, data)
        if _over(max_bundle, temp.stat().st_size):
            raise VQEAError("BUNDLE_TOO_LARGE",
                            f"{temp.stat().st_size} bytes exceeds {max_bundle}")
        os.replace(temp, output)
    finally:
        if temp.exists():
            temp.unlink(missing_ok=True)


def read_bundle(path: Path, limits: dict[str, int | None] | None = None) -> dict[str, bytes]:
    max_bundle, max_entries, max_entry = _bundle_limits(limits)
    path = path.expanduser().resolve()
    if not path.is_file():
        raise VQEAError("BUNDLE_NOT_FOUND", str(path))
    if _over(max_bundle, path.stat().st_size):
        raise VQEAError("BUNDLE_TOO_LARGE", str(path))
    try:
        with zipfile.ZipFile(path) as archive:
            infos = archive.infolist()
            if _over(max_entries, len(infos)):
                raise VQEAError("TOO_MANY_ENTRIES", f"{len(infos)} entries")
            names: set[str] = set()
            entries: dict[str, bytes] = {}
            total = 0
            for info in infos:
                name = _safe_name(info.filename)
                if name in names:
                    raise VQEAError("DUPLICATE_ENTRY", name)
                names.add(name)
                if info.is_dir() or info.flag_bits & 0x1:
                    raise VQEAError("INVALID_ENTRY", name)
                if _over(max_entry, info.file_size):
                    raise VQEAError("ENTRY_TOO_LARGE", name)
                data = archive.read(info)
                total += len(data)
                if _over(max_bundle, total):
                    raise VQEAError("BUNDLE_TOO_LARGE", "uncompressed payload exceeds limit")
                entries[name] = data
    except zipfile.BadZipFile as exc:
        raise VQEAError("BUNDLE_INVALID", f"not a ZIP archive: {exc}") from exc
    return entries


def validate_bundle(path: Path, limits: dict[str, int | None] | None = None) -> dict:
    entries = read_bundle(path, limits)
    if MANIFEST_NAME not in entries or SIGNATURE_NAME not in entries:
        raise VQEAError("BUNDLE_INVALID", "manifest or signature is missing")
    expected = _signature(entries)
    actual = entries[SIGNATURE_NAME].decode("ascii", "replace")
    if not hmac.compare_digest(expected, actual):
        raise VQEAError("SIGNATURE_INVALID", "bundle signature does not match")
    try:
        manifest = json.loads(entries[MANIFEST_NAME].decode("utf-8"))
    except (UnicodeError, ValueError) as exc:
        raise VQEAError("MANIFEST_INVALID", str(exc)) from exc
    if not isinstance(manifest, dict) or manifest.get("format") != FORMAT:
        raise VQEAError("MANIFEST_INVALID", "format must be vqea")
    if manifest.get("format_version") != FORMAT_VERSION:
        raise VQEAError("UNSUPPORTED_VERSION", str(manifest.get("format_version")))
    for key in ("id", "name", "version", "entry", "package", "fonts", "advanced"):
        if key not in manifest:
            raise VQEAError("MANIFEST_INVALID", f"missing {key}")
    package = manifest.get("package")
    if not isinstance(package, dict):
        raise VQEAError("MANIFEST_INVALID", "package must be an object")
    payload_path = package.get("path")
    if payload_path != manifest.get("entry") or payload_path not in entries:
        raise VQEAError("MANIFEST_INVALID", "entry does not name the embedded payload")
    payload = entries[payload_path]
    if package.get("size") != len(payload) or package.get("sha256") != _sha256(payload):
        raise VQEAError("PAYLOAD_MISMATCH", "embedded .qeapp changed")
    fonts = manifest.get("fonts")
    advanced = manifest.get("advanced")
    if not isinstance(fonts, list) or not isinstance(advanced, dict):
        raise VQEAError("MANIFEST_INVALID", "fonts must be a list and advanced an object")
    for font in fonts:
        if not isinstance(font, dict):
            raise VQEAError("MANIFEST_INVALID", "font record must be an object")
        font_path = font.get("path")
        if font_path not in entries or font.get("sha256") != _sha256(entries[font_path]):
            raise VQEAError("FONT_MISMATCH", str(font_path))
    # asset_library is optional so bundles written by older compilers still pass.
    library = manifest.get("asset_library")
    if library is not None:
        if not isinstance(library, dict):
            raise VQEAError("MANIFEST_INVALID", "asset_library must be an object")
        prefix = str(library.get("path", "assets")).rstrip("/") + "/"
        present = [name for name in entries if name.startswith(prefix)]
        if library.get("file_count") != len(present):
            raise VQEAError(
                "ASSET_MISMATCH",
                f"manifest claims {library.get('file_count')} library files, "
                f"archive holds {len(present)}",
            )
        if library.get("size") != sum(len(entries[name]) for name in present):
            raise VQEAError("ASSET_MISMATCH", "library byte count does not match the archive")
        manifest["asset_library"] = {**library, "verified": True}
    manifest["container"] = {
        "entries": len(entries),
        "size": path.expanduser().resolve().stat().st_size,
    }
    return manifest


# Profile-named folders inside a bundle carry device-specific variants of the
# same asset (spec 7.4): assets/<profile>/..., advanced/<profile>/....
KNOWN_PROFILES = ("hdpi", "xhdpi", "xxhdpi", "arm64", "aarch64", "x86_64",
                  "gles", "vulkan")


def entry_profile(path: str) -> tuple[str, str]:
    """(profile, variant_of) for one bundle entry, or ("", "") when neutral."""
    parts = path.split("/")
    if len(parts) < 2 or parts[0] not in ("assets", "advanced"):
        return "", ""
    candidate = parts[1]
    if candidate not in KNOWN_PROFILES:
        return "", ""
    return candidate, "/".join([parts[0], "*"] + parts[2:])


def _load_container():
    """The VQEAF Container Format v1.0 writer/validator (sdk/qeapp/container.py)."""
    source = Path(__file__).resolve().parents[1] / "qeapp" / "container.py"
    spec = importlib.util.spec_from_file_location("qeapp_container", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def is_container(path: Path) -> bool:
    """True when the file is a VQEAF v1.0 container rather than a ZIP bundle."""
    try:
        with Path(path).open("rb") as stream:
            return stream.read(4) == b"VQFA"
    except OSError:
        return False


def write_container_bundle(entries: dict[str, bytes], metainfo: dict,
                           output: Path, profiles=None) -> tuple[Path, int]:
    """Write the same bundle as a VQEAF Container Format v1.0 asset package.

    The legacy entries (including `manifest.vqea.json` and `SIGNATURE`) become
    payload entries, so a v1.0 `.vqea` still carries the development HMAC while
    the v1.0 trailer adds the archive digest. The device installer reads the new
    layout from Phase 3 onwards.
    """
    container = _load_container()
    architectures = metainfo.get("architecture") or []
    arch = "x86_64" if "x86_64" in architectures else "aarch64"

    # Tag profile assets and drop the ones this install target cannot use.
    wanted = {item.strip() for item in (profiles or ()) if item.strip()}
    kept: dict[str, bytes] = {}
    entry_meta: dict[str, dict] = {}
    found: list[str] = []
    skipped = 0
    for path, data in entries.items():
        profile, variant_of = entry_profile(path)
        if profile:
            if profile not in found:
                found.append(profile)
            if wanted and profile not in wanted:
                skipped += len(data)
                continue
            entry_meta[path] = {"profile": profile, "variant_of": variant_of}
        kept[path] = data
    included = [name for name in found if not wanted or name in wanted]

    manifest = container.build_manifest(
        kind="asset",
        app_id=str(metainfo["id"]),
        name=str(metainfo["name"]),
        version=str(metainfo["version"]),
        min_runtime="0.3.0",
        entry=metainfo["entry"],
        target=container.target_block(
            arch=arch,
            network="net.internet" in (metainfo.get("permissions") or [])),
        variants=[container.variant(kind="payload", path=metainfo["entry"],
                                    priority=100, arch=arch)],
        profiles=sorted(set(included) | {arch}),
        extra={"legacy_bundle": {"format": FORMAT, "format_version": FORMAT_VERSION}},
    )
    data = container.build_container("asset", manifest, kept, entry_meta=entry_meta)
    problems = container.validate_container(data)
    if problems:
        raise VQEAError("CONTAINER_INVALID", "; ".join(problems))
    output = Path(output)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(data)
    return output, skipped


def container_preview(path: Path) -> dict:
    """JSON-safe summary of a v1.0 package, for `validate`/`preview`."""
    container = _load_container()
    data = Path(path).read_bytes()
    info = container.read_container(data, expect_kind=container.kind_for_path(path))
    trailer = info["trailer"]
    return {
        "container": "vqeaf/1.0",
        "kind": info["kind"],
        "spec": info["spec"],
        "id": info["manifest"].get("id"),
        "name": info["manifest"].get("name"),
        "version": info["manifest"].get("version"),
        "entry": info["manifest"].get("entry"),
        "trust": info["trust"],
        "encoding": "cbor" if info["manifest_encoding"] else "json",
        "payload_offset": info["payload_offset"],
        "payload_size": info["payload_size"],
        "size": info["file_size"],
        "archive_sha256": trailer["archive_sha256"].hex() if trailer else None,
        "payload_crc32": "%08x" % trailer["payload_crc32"] if trailer else None,
        "entries": [
            {"path": entry["path"], "offset": entry["offset"], "size": entry["size"],
             "sha256": entry["sha256"], "profile": entry["profile"]}
            for entry in info["entries"]
        ],
    }


def validate_container_bundle(path: Path) -> dict:
    container = _load_container()
    data = Path(path).read_bytes()
    problems = container.validate_container(
        data, expect_kind=container.kind_for_path(path))
    if problems:
        code, _, message = problems[0].partition(": ")
        raise VQEAError(code or "CONTAINER_INVALID", message or problems[0])
    return container_preview(path)


def build_bundle(project: Path, config: str, *,
                 sdk_cli: Path | None = None, python: str | None = None,
                 fonts: tuple[Path, ...] = (), advanced_dir: Path | None = None,
                 library_dir: Path | None = None,
                 output: Path | None = None, no_build: bool = False,
                 skip_package_check: bool = False,
                 container_format: bool = False,
                 profiles: tuple[str, ...] = (),
                 limits: dict[str, int | None] | None = None) -> tuple[Path, dict]:
    project = project.expanduser().resolve()
    if not (project / "manifest.json").is_file():
        raise VQEAError("PROJECT_INVALID", f"{project} has no manifest.json")
    if config not in ("release", "debug"):
        raise VQEAError("CONFIG_INVALID", config)
    package_name = _package_name(project)
    folder = "releases" if config == "release" else "debug"
    package = project / "build" / folder / f"{package_name}.vqg"
    if not package.is_file() and no_build:
        package = project / "build" / folder / f"{package_name}.qeapp"
    if not no_build:
        if sdk_cli is None:
            raise VQEAError("SDK_NOT_FOUND", "cannot build without qeaf.py")
        _run_sdk_build(project, config, sdk_cli, python)
    if not package.is_file():
        raise VQEAError("PACKAGE_NOT_FOUND", str(package))
    if sdk_cli is not None and not skip_package_check:
        _check_package(package, sdk_cli, python)
    entries, metainfo = bundle_entries(
        project, config, package, fonts=fonts,
        advanced_dir=advanced_dir, library_dir=library_dir,
    )
    target = output or (project / "build" / folder / f"{package_name}.vqea")
    if container_format:
        _, skipped = write_container_bundle(entries, metainfo, target, profiles=profiles)
        metainfo["profile_filter"] = {"profiles": list(profiles), "skipped_bytes": skipped}
        validate_container_bundle(target)
    else:
        write_bundle(entries, target, limits)
        validate_bundle(target, limits)
    return target, metainfo


def extract_bundle(path: Path, output: Path,
                   limits: dict[str, int | None] | None = None) -> list[str]:
    entries = read_bundle(path, limits)
    validate_bundle(path, limits)
    output = output.expanduser().resolve()
    output.mkdir(parents=True, exist_ok=True)
    written = []
    for name, data in entries.items():
        if name == SIGNATURE_NAME:
            continue
        destination = output / name
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
        written.append(name)
    return sorted(written)


def default_library_dir() -> Path | None:
    """Locate the OS image library (VQEAFOS/assets/imported) on this machine.

    Returns None when nothing is found, so callers can treat the library as
    optional. VQEAF_ASSET_LIBRARY overrides discovery entirely.

    A directory only counts as a library when it is broad: at least two
    collection subfolders and twenty files. That keeps the project's own
    `assets/ui/icons` (one folder, a handful of files) from being mistaken for
    the OS library and inflated into every bundle.
    """
    configured = os.environ.get("VQEAF_ASSET_LIBRARY", "").strip()
    if configured:
        candidate = Path(configured).expanduser()
        return candidate.resolve() if candidate.is_dir() else None
    here = Path(__file__).resolve()
    roots = [here.parent, *here.parent.parents, Path.cwd()]
    search: list[Path] = []
    for root in roots:
        search.extend([
            root / "assets" / "imported",
            root / "assets" / "library",
            root / "os_assets" / "library",
            root / "VQEAFOS" / "assets" / "imported",
        ])
    # An optional OS image library sitting beside this tree. Discovery is
    # relative; VQEAF_ASSET_LIBRARY covers any layout that is not found this way.
    seen: set[Path] = set()
    fallback: Path | None = None
    for candidate in search:
        if not candidate.is_dir() or candidate in seen:
            continue
        seen.add(candidate)
        collections = [item for item in candidate.iterdir() if item.is_dir()]
        if len(collections) < 2:
            fallback = fallback or candidate
            continue
        files = sum(1 for item in candidate.rglob("*") if item.is_file())
        if files < 20:
            continue
        return candidate.resolve()
    return fallback.resolve() if fallback is not None else None


def _parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Build and inspect advanced .vqea bundles")
    sub = parser.add_subparsers(dest="command", required=True)
    build = sub.add_parser("build", help="build a .qeapp then wrap it in a .vqea")
    build.add_argument("project", nargs="?", default=".", help="QEAPP project directory")
    build.add_argument("--config", choices=("release", "debug", "all"), default="release")
    build.add_argument("--sdk", help="path to sdk/cli/qeaf.py")
    build.add_argument("--python", help="Python host used for the SDK")
    build.add_argument("--font", action="append", default=[], help="TTF/OTF to embed")
    build.add_argument("--advanced-dir", help="assets copied under advanced/")
    build.add_argument("--library-dir",
                       help="image/asset library copied under assets/ for host "
                            "metadata; LinuxViolet does not install this tree "
                            "(default: the OS library when discoverable)")
    build.add_argument("--no-library", action="store_true",
                       help="never attach the image library")
    build.add_argument("--output", help="output .vqea path (single config only)")
    build.add_argument("--no-build", action="store_true", help="reuse the existing .qeapp")
    build.add_argument("--skip-package-check", action="store_true")
    build.add_argument("--container", choices=("zip", "v1"), default="zip",
                       help="zip writes the legacy bundle (what the device installer "
                            "reads today); v1 writes a VQEAF Container Format v1.0 "
                            "file; --legacy is an alias for zip")
    build.add_argument("--legacy", action="store_true",
                       help="Alias for --container zip (pre-v1.0 layout)")
    build.add_argument("--profiles",
                       help="Comma-separated profile filter for --container v1 "
                            "(assets/<profile>/ and advanced/<profile>/ trees), "
                            "e.g. hdpi,gles")
    limits = build.add_argument_group("size limits (0 or --unlimited lifts a ceiling)")
    limits.add_argument("--max-bundle", type=int,
                        help="max bundle bytes (default: %d)" % MAX_BUNDLE_SIZE)
    limits.add_argument("--max-entry", type=int,
                        help="max single entry bytes (default: %d)" % MAX_ENTRY_SIZE)
    limits.add_argument("--max-entries", type=int,
                        help="max archive entry count (default: %d)" % MAX_ENTRIES)
    limits.add_argument("--unlimited", action="store_true",
                        help="lift every build-time ceiling (zip-bomb guards still apply)")
    validate = sub.add_parser("validate", help="verify paths, hashes and signature")
    validate.add_argument("bundle")
    validate.add_argument("--unlimited", action="store_true")
    preview = sub.add_parser("preview", help="print bundle metadata as JSON")
    preview.add_argument("bundle")
    preview.add_argument("--unlimited", action="store_true")
    extract = sub.add_parser("extract", help="extract a verified bundle")
    extract.add_argument("bundle")
    extract.add_argument("--output", required=True)
    extract.add_argument("--unlimited", action="store_true")
    library = sub.add_parser("library", help="print the discovered image library")
    library.add_argument("--library-dir")
    return parser


def _limits_from_args(args: argparse.Namespace) -> dict[str, int | None]:
    """Translate CLI limit flags into the override dict.

    --unlimited sets zero, which _bundle_limits() reads as "no ceiling" before
    the hard zip-bomb guards are applied.
    """
    if getattr(args, "unlimited", False):
        return {"bundle": 0, "entry": 0, "entries": 0}
    return {
        "bundle": getattr(args, "max_bundle", None),
        "entry": getattr(args, "max_entry", None),
        "entries": getattr(args, "max_entries", None),
    }


def main(argv: list[str] | None = None) -> int:
    args = _parser().parse_args(argv)
    limits = _limits_from_args(args)
    try:
        if args.command == "build":
            project = Path(args.project).resolve()
            sdk = _find_sdk_cli(project, args.sdk)
            configs = ("release", "debug") if args.config == "all" else (args.config,)
            if args.output and len(configs) != 1:
                raise VQEAError("OUTPUT_INVALID", "--output needs one --config")
            advanced = Path(args.advanced_dir).expanduser() if args.advanced_dir else project / "advanced"
            if not advanced.is_dir():
                advanced = None
            if args.no_library:
                library = None
            elif args.library_dir:
                library = Path(args.library_dir).expanduser()
                if not library.is_dir():
                    raise VQEAError("LIBRARY_NOT_FOUND", str(library))
            else:
                library = default_library_dir()
            build_profiles = tuple(
                item.strip() for item in (getattr(args, "profiles", None) or "").split(",")
                if item.strip())
            for config in configs:
                try:
                    target, meta = build_bundle(
                        project, config, sdk_cli=sdk, python=args.python,
                        fonts=tuple(Path(item) for item in args.font),
                        advanced_dir=advanced,
                        library_dir=library,
                        output=Path(args.output) if args.output else None,
                        no_build=args.no_build,
                        skip_package_check=args.skip_package_check,
                        container_format=args.container == "v1",
                        profiles=build_profiles,
                        limits=limits,
                    )
                except VQEAError as exc:
                    # The image library is attached by discovery, not by an
                    # explicit request. If it does not fit the default entry
                    # ceiling, dropping it must not break an ordinary build:
                    # retry without it and report the fallback loudly.
                    if (exc.code != "TOO_MANY_ENTRIES" or library is None
                            or args.unlimited or args.max_entries is not None):
                        raise
                    print(f"  library {library} does not fit the entry ceiling; "
                          f"building without it (pass --unlimited to keep it)",
                          file=sys.stderr)
                    library = None
                    target, meta = build_bundle(
                        project, config, sdk_cli=sdk, python=args.python,
                        fonts=tuple(Path(item) for item in args.font),
                        advanced_dir=advanced,
                        library_dir=None,
                        output=Path(args.output) if args.output else None,
                        no_build=True,
                        skip_package_check=args.skip_package_check,
                        container_format=args.container == "v1",
                        profiles=build_profiles,
                        limits=limits,
                    )
                print(f"VQEA {target}")
                print(f"  payload {meta['package']['sha256']} ({meta['package']['size']} bytes)")
                print(f"  fonts {len(meta['fonts'])}  advanced assets {meta['advanced']['asset_count']}")
                assets = meta.get("asset_library") or {}
                print(f"  library {assets.get('file_count', 0)} files "
                      f"({assets.get('size', 0)} bytes) from {library or 'none'}")
                chosen = meta.get("profile_filter") or {}
                if chosen.get("profiles"):
                    print(f"  profiles {','.join(chosen['profiles'])} "
                          f"(dropped {chosen.get('skipped_bytes', 0)} bytes)")
                if is_container(target):
                    info = container_preview(target)
                    print(f"  bundle vqeaf/1.0 {target.stat().st_size} bytes, "
                          f"{len(info['entries'])} entries, trust {info['trust']}")
                else:
                    print(f"  bundle {target.stat().st_size} bytes, "
                          f"{sum(1 for _ in zipfile.ZipFile(target).infolist())} entries")
                for note in device_warnings(target):
                    print(f"  WARNING: {note}", file=sys.stderr)
        elif args.command == "validate":
            if is_container(Path(args.bundle)):
                meta = validate_container_bundle(Path(args.bundle))
                print(f"VQEAF container valid: {meta['id']} {meta['version']}")
                print(f"  kind {meta['kind']}  trust {meta['trust']}  "
                      f"{len(meta['entries'])} entries  {meta['size']} bytes")
                assets = meta.get("entries") or []
                print(f"  archive sha256 {meta['archive_sha256']}")
                for entry in assets:
                    print(f"    {entry['path']} ({entry['size']} bytes)")
                return 0
            meta = validate_bundle(Path(args.bundle), limits)
            print(f"VQEA valid: {meta['id']} {meta['version']}")
            print(f"  entries {meta['container']['entries']}  size {meta['container']['size']} bytes")
            assets = meta.get("asset_library")
            if assets:
                print(f"  library {assets['file_count']} files ({assets['size']} bytes)")
                for root in assets.get("roots", []):
                    print(f"    {root}")
        elif args.command == "preview":
            if is_container(Path(args.bundle)):
                print(json.dumps(validate_container_bundle(Path(args.bundle)),
                                 indent=2, sort_keys=True, ensure_ascii=False))
                return 0
            print(json.dumps(validate_bundle(Path(args.bundle), limits), indent=2,
                             sort_keys=True, ensure_ascii=False))
        elif args.command == "extract":
            for name in extract_bundle(Path(args.bundle), Path(args.output), limits):
                print(name)
        elif args.command == "library":
            found = (Path(args.library_dir).expanduser() if args.library_dir
                     else default_library_dir())
            if found is None:
                print("no image library found (set VQEAF_ASSET_LIBRARY)")
            else:
                print(f"library {found}")
                total = 0
                for item in sorted(found.iterdir()):
                    if not item.is_dir():
                        continue
                    files = [f for f in item.rglob("*") if f.is_file()]
                    size = sum(f.stat().st_size for f in files)
                    total += size
                    print(f"  {item.name}: {len(files)} files, {size} bytes")
                print(f"  total {total} bytes")
    except VQEAError as exc:
        print(f"ERROR [{exc.code}]: {exc.message}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
