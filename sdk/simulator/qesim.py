"""Build helpers for the QEAPP native host simulator.

The simulator now lives in ``sdk/simulator/win32``: a Windows (Win32 + GDI)
host that executes native x86_64 ``.qen`` modules at ABI v6..v9 and renders the
1080x2340 phone panel offscreen (``--fb`` / ``--panel-fb``) or in a window
(``--ui``). ``sdk/cli/qeaf.py simulate`` and the build scripts compile these
exact sources with the SDK Zig toolchain.

``CORE_SOURCES`` lists the translation units of ``qeaf-sim.exe``; the release
packaging raises its arena bound to the configured limit (256 MiB) through
``sdk/tools/sim_arena_bound.py`` because the embedded check compiles at 2 MiB.
"""

import os
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WIN32 = ROOT / "sdk" / "simulator" / "win32"

INCLUDES = [
    "-I", str(WIN32 / "include"),
    "-I", str(ROOT / "framework" / "application_api"),
]
CFLAGS = ["-std=c11", "-mno-red-zone", "-O2", "-g", "-Wall", "-Wextra",
          "-Wno-missing-field-initializers", "-include", "win_compat.h"]
CORE_SOURCES = [
    WIN32 / "src" / "win_compat.c",
    WIN32 / "src" / "nova_stubs.c",
    WIN32 / "src" / "nova_kb.c",
    WIN32 / "src" / "qen_loader.c",
    WIN32 / "src" / "qeaf_host.c",
    WIN32 / "src" / "qeaf_sim.c",
]
LIBS = ("-lws2_32", "-lwinhttp", "-luser32", "-lgdi32")
HOST_SOURCES = [
    WIN32 / "src" / "win_compat.c",
    WIN32 / "src" / "nova_stubs.c",
    WIN32 / "src" / "nova_kb.c",
    WIN32 / "src" / "qen_loader.c",
    WIN32 / "src" / "qeaf_host.c",
    WIN32 / "src" / "qeaf-run.c",
]


def find_zig():
    """Shared resolver: the simulator and the compiler must use one toolchain."""
    import importlib.util

    source = Path(__file__).resolve().parents[1] / "compiler" / "toolchain.py"
    spec = importlib.util.spec_from_file_location("qeaf_toolchain", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.find_zig(
        hint=" The simulator needs the same Zig release as the native compiler.")


def _run(cmd, cwd=None):
    proc = subprocess.run(cmd, capture_output=True, text=True, cwd=cwd,
                          encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        raise ValueError("command failed: %s\n%s"
                         % (" ".join(str(c) for c in cmd), proc.stderr or proc.stdout))
    return proc


def newest_source_mtime(sources=None):
    """Mtime of the newest input (sources plus headers next to them)."""
    stamps = [Path(s).stat().st_mtime for s in (sources or CORE_SOURCES)
              if Path(s).is_file()]
    for folder in (WIN32 / "include", ROOT / "framework" / "application_api"):
        if folder.is_dir():
            stamps += [p.stat().st_mtime for p in folder.glob("*.h")]
    return max(stamps) if stamps else 0.0


def build_simulator(outdir=None, force=False):
    """Compile ``qeaf-sim.exe`` into @p outdir (default build/qeapp-simulator).

    Reuses an existing executable that is newer than every source and header;
    after building, raises the embedded arena bound to the device limit the
    same way ``build_release.ps1`` does for the shipped copy.
    """
    outdir = Path(outdir) if outdir else ROOT / "build" / "qeapp-simulator"
    outdir.mkdir(parents=True, exist_ok=True)
    exe = outdir / "qeaf-sim.exe"
    if exe.is_file() and not force and exe.stat().st_mtime >= newest_source_mtime():
        return exe
    zig = find_zig()
    _run([zig, "cc", "-target", "x86_64-windows-gnu"] + CFLAGS + INCLUDES
         + ["-o", str(exe)] + [str(s) for s in CORE_SOURCES] + list(LIBS))
    try:
        import importlib.util

        tool = ROOT / "sdk" / "tools" / "sim_arena_bound.py"
        spec = importlib.util.spec_from_file_location("qeaf_sim_arena_bound", tool)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        module.raise_bound(exe)
    except Exception:
        pass
    return exe


def build_host(outdir=None, force=False):
    """Compile the headless LinuxViolet-style host runner ``qeaf-run-host.exe``."""
    outdir = Path(outdir) if outdir else ROOT / "build" / "qeapp-host"
    outdir.mkdir(parents=True, exist_ok=True)
    exe = outdir / "qeaf-run-host.exe"
    if exe.is_file() and not force and exe.stat().st_mtime >= newest_source_mtime():
        return exe
    zig = find_zig()
    _run([zig, "cc", "-target", "x86_64-windows-gnu"] + CFLAGS + INCLUDES
         + ["-o", str(exe)] + [str(s) for s in HOST_SOURCES] + list(LIBS))
    return exe
