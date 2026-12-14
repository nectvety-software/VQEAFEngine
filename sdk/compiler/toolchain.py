"""Locate (or bootstrap) the Zig toolchain the native compiler drives.

`qecompile.py`, `qesim.py` and `vqea.py` all need the same `zig.exe`: it is the
only C compiler in the pipeline, and `qenlink.py` consumes the ELF objects it
emits. Each of those modules used to carry its own hard-coded
`D:\\QeafivelsOfficial\\QeafdropOs\\...` path, which made a fresh clone
unbuildable once that directory was gone.

Resolution order, first hit wins:

1. `ZIG`                       explicit file, always authoritative
2. `<sdk>/toolchain/zig`       the toolchain shipped beside this SDK
3. `<repo>/sdk/toolchain/zig`  a repo-level toolchain
4. `%LOCALAPPDATA%\\VQEAFEngine\\toolchain\\zig-<version>`
                               per-user cache, filled by `ensure_zig()`
5. `QEAFDROPOS`                legacy OS checkout, kept only for compatibility
6. `zig` on PATH               a system install

Nothing here downloads unless `ensure_zig()` is called explicitly: discovery
stays side-effect free so `qeaf doctor` can report a missing toolchain without
touching the network.
"""

from __future__ import annotations

import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

# The SDK is pinned to one Zig release: object layout and relocation behaviour
# are part of what qenlink.py accepts, so a newer compiler is not a drop-in.
ZIG_VERSION = "0.13.0"
ZIG_BASE_URL = "https://ziglang.org/download/%s/" % ZIG_VERSION

SDK_ROOT = Path(__file__).resolve().parents[1]
ENGINE_ROOT = SDK_ROOT.parent


def _exe_name() -> str:
    return "zig.exe" if os.name == "nt" else "zig"


def cache_root() -> Path:
    """Per-user toolchain cache; deliberately outside the repo."""
    env = os.environ.get("VQEAF_TOOLCHAIN_CACHE", "").strip()
    if env:
        return Path(env).expanduser()
    if os.name == "nt":
        base = os.environ.get("LOCALAPPDATA") or os.environ.get("APPDATA")
        if base:
            return Path(base) / "VQEAFEngine" / "toolchain"
    return Path.home() / ".cache" / "vqeafengine" / "toolchain"


def cached_zig(version: str = ZIG_VERSION) -> Path:
    return cache_root() / ("zig-" + version) / _exe_name()


def _platform_key() -> tuple[str, str]:
    """(index.json key, archive basename) for this host."""
    machine = os.environ.get("PROCESSOR_ARCHITECTURE", "").lower()
    arm = machine in ("arm64", "aarch64") or "arm" in (os.uname().machine.lower()
                                                       if hasattr(os, "uname") else "")
    if os.name == "nt":
        return ("aarch64-windows" if arm else "x86_64-windows",
                "zig-windows-%s-%s.zip" % ("aarch64" if arm else "x86_64", ZIG_VERSION))
    if sys.platform == "darwin":
        return ("aarch64-macos" if arm else "x86_64-macos",
                "zig-macos-%s-%s.tar.xz" % ("aarch64" if arm else "x86_64", ZIG_VERSION))
    return ("aarch64-linux" if arm else "x86_64-linux",
            "zig-linux-%s-%s.tar.xz" % ("aarch64" if arm else "x86_64", ZIG_VERSION))


def candidates() -> list[Path]:
    """Every place a zig.exe may legitimately live, best first, no duplicates."""
    found: list[Path] = []
    env = os.environ.get("ZIG", "").strip()
    if env:
        found.append(Path(env).expanduser())
    found.extend((
        SDK_ROOT / "toolchain" / "zig" / _exe_name(),
        ENGINE_ROOT / "sdk" / "toolchain" / "zig" / _exe_name(),
        cached_zig(),
    ))
    legacy = os.environ.get("QEAFDROPOS", "").strip()
    if legacy:
        found.append(Path(legacy) / "out" / "toolchain"
                     / ("zig-windows-x86_64-" + ZIG_VERSION) / _exe_name())
    on_path = shutil.which("zig")
    if on_path:
        found.append(Path(on_path))
    unique: list[Path] = []
    for candidate in found:
        if candidate not in unique:
            unique.append(candidate)
    return unique


def find_zig(required: bool = True, hint: str = "") -> str | None:
    """Return a usable zig.exe path, or None (or raise) when nothing is found."""
    for candidate in candidates():
        if candidate.is_file():
            return str(candidate)
    if not required:
        return None
    raise ValueError(
        "zig toolchain not found. Install Zig %s and set ZIG=/path/to/zig, run "
        "`qeaf toolchain install` to fetch it into %s, or place it at %s.%s"
        % (ZIG_VERSION, cache_root(), SDK_ROOT / "toolchain" / "zig", hint)
    )


def version_of(zig: str | Path) -> str | None:
    try:
        out = subprocess.run([str(zig), "version"], capture_output=True, text=True,
                             encoding="utf-8", errors="replace", timeout=60)
    except (OSError, subprocess.SubprocessError):
        return None
    return out.stdout.strip() if out.returncode == 0 else None


def _urllib():
    """Import `urllib.request` on demand.

    Network access belongs to `ensure_zig()` only. Importing it at module level
    made *discovery* depend on it — and the frozen SDK host used by the IDE
    (`VQEAFPython.exe`) did not bundle `urllib.request`, so `qeaf build` failed
    with `ModuleNotFoundError` before it ever reached the toolchain lookup,
    even on machines where Zig was already installed. Keep this lazy so a
    missing network stack can never break a purely local build.
    """
    import urllib.request

    return urllib.request


def _download(url: str, destination: Path) -> None:
    urllib_request = _urllib()
    destination.parent.mkdir(parents=True, exist_ok=True)
    request = urllib_request.Request(url, headers={"User-Agent": "VQEAFEngine-SDK"})
    with urllib_request.urlopen(request, timeout=120) as response, \
            destination.open("wb") as handle:
        shutil.copyfileobj(response, handle)


def _expected_sha(version: str, key: str) -> str | None:
    """Look up the published shard hash so a download can be verified."""
    urllib_request = _urllib()
    try:
        with urllib_request.urlopen(
                urllib_request.Request("https://ziglang.org/download/index.json",
                                       headers={"User-Agent": "VQEAFEngine-SDK"}),
                timeout=60) as response:
            index = json.load(response)
    except (OSError, ValueError):
        return None
    entry = index.get(version, {}).get(key, {})
    digest = entry.get("shasum")
    return digest if isinstance(digest, str) and len(digest) == 64 else None


def ensure_zig(version: str = ZIG_VERSION, log=None) -> Path:
    """Return a zig.exe, downloading the SDK-pinned release when absent.

    Extracts into the per-user cache, never into the repo: a toolchain is
    300 MB of build input and does not belong in version control.
    """
    existing = find_zig(required=False)
    if existing is not None:
        return Path(existing)

    say = log or (lambda message: print(message, file=sys.stderr))
    key, archive_name = _platform_key()
    url = ZIG_BASE_URL + archive_name
    target = cache_root() / ("zig-" + version)
    with tempfile.TemporaryDirectory(prefix="vqeaf-zig-") as temp:
        archive = Path(temp) / archive_name
        say("Downloading Zig %s from %s" % (version, url))
        _download(url, archive)

        expected = _expected_sha(version, key)
        if expected:
            digest = _sha256(archive)
            if digest != expected:
                raise ValueError(
                    "Zig download failed verification: expected %s, got %s"
                    % (expected, digest))

        say("Extracting to %s" % target)
        target.mkdir(parents=True, exist_ok=True)
        if archive.suffix == ".zip":
            with zipfile.ZipFile(archive) as bundle:
                for member in bundle.infolist():
                    _extract_member(bundle, member, target)
        else:
            subprocess.run(["tar", "-xf", str(archive), "-C", str(target)], check=True)

    exe = target / _exe_name()
    if not exe.is_file():
        nested = list(target.glob("*/" + _exe_name()))
        if len(nested) == 1:
            exe = nested[0]
    if not exe.is_file():
        raise ValueError("Zig archive did not contain %s" % _exe_name())
    say("Zig ready: %s" % exe)
    return exe


def _sha256(path: Path) -> str:
    import hashlib
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1 << 20), b""):
            digest.update(chunk)
    return digest.hexdigest()


def _extract_member(bundle: zipfile.ZipFile, member: zipfile.ZipInfo,
                    destination: Path) -> None:
    """Extract one entry, flattening the archive's single top-level folder."""
    name = member.filename.replace("\\", "/")
    parts = [part for part in name.split("/") if part not in ("", ".")]
    if not parts or ".." in parts:
        return
    if len(parts) == 1 and member.is_dir():
        return
    relative = Path(*parts[1:]) if len(parts) > 1 else Path(parts[0])
    out = destination / relative
    if member.is_dir():
        out.mkdir(parents=True, exist_ok=True)
        return
    out.parent.mkdir(parents=True, exist_ok=True)
    with bundle.open(member) as source, out.open("wb") as handle:
        shutil.copyfileobj(source, handle)
