"""VQGraphies integration for native QEAPP builds.

VQGraphies is the drawing library used by LinuxViolet (sheets, nodes, roles,
tones, skins on the VQE engine). Its VQEABI bridge runs a VQGraphies page
inside a freestanding QEAF native module (``.qen``): the bridge converts the
VQE framebuffer to RGB565 bands and calls ``blit_pixels``, routes touch and
key events into VQE, and drives the page from ``on_tick``.

A project opts in with ``packaging/package.json``::

    {"format": "qeapp-packaging", "format_version": 1,
     "name": "my-app", "libraries": ["vqgraphies"]}

The compiler then links the bundled copy in ``libs/vqgraphies`` (headers,
VQE engine, QEAF/AMBER layers, VQEABI bridge, default lifecycle and the
freestanding libc runtime ``vqeabi_rt.c``) plus the embedded Montserrat font
into the module, and adds the library include paths for the app's own
``src/*.c``. The app implements ``vqeabi_app_descriptor()`` and builds its
page in the descriptor's ``build`` callback.

Set ``VQEAF_VQGRAPHIES`` to build against a different VQGraphies checkout;
otherwise the bundled copy wins over the authoring location
``D:\\os-system\\LibraryS\\VQGraphies``.
"""
import os
import shutil
import subprocess
from pathlib import Path

LIBRARY_NAME = "vqgraphies"
LIBRARY_VERSION = "0.2.0"

# Freestanding C sources compiled into every module that enables the library.
# Order does not matter to qenlink (it merges symbols across objects); the
# names match the sources so diagnostics stay readable.
LIBRARY_SOURCES = (
    "engine/vqe.c",
    "engine/vqe_draw.c",
    "engine/vqe_path.c",
    "engine/vqe_font.c",
    "engine/vqe_display.c",
    "src/vqeabi_io.c",
    "src/vqeabi.c",
    "src/vqeabi_app.c",
    "src/vqeabi_rt.c",
    "src/qeaf.c",
    "src/qeaf_controls.c",
    "src/qeaf_overlay.c",
    "src/qeaf_rs.c",
)

# Embedded into .rodata as vqeabi_font_bytes / vqeabi_font_size so the VQE
# font loader finds Montserrat through the in-memory stdio table without a
# package asset (the simulator refuses read_file for modules).
FONT_PATH = "engine/fonts/Montserrat-Medium.ttf"

# The marker header and the engine source prove a directory really is a
# VQGraphies checkout rather than an empty path.
_REQUIRED = ("include/vqeabi/vqeabi.h", "engine/vqe_font.c", "src/vqeabi_rt.c")


def _repo_root():
    return Path(__file__).resolve().parents[2]


def candidates(explicit=None):
    """Return the VQGraphies directories to try, most specific first."""
    out = []
    if explicit:
        out.append(Path(explicit))
    env = os.environ.get("VQEAF_VQGRAPHIES", "").strip()
    if env:
        out.append(Path(env))
    out.append(_repo_root() / "libs" / "vqgraphies")
    out.append(Path(r"D:\os-system\LibraryS\VQGraphies"))
    return out


def find_vqgraphies(explicit=None):
    """Resolve a usable VQGraphies checkout or raise ValueError."""
    for root in candidates(explicit):
        if all((root / rel).is_file() for rel in _REQUIRED):
            return root.resolve()
    tried = ", ".join(str(p) for p in candidates(explicit))
    raise ValueError(
        "VQGraphies not found (looked in: %s). Keep libs/vqgraphies in the "
        "repository or set VQEAF_VQGRAPHIES to a VQGraphies checkout." % tried)


def version_string(root):
    """Best-effort version label for diagnostics and docs."""
    root = Path(root)
    vqg_h = root / "include" / "vqg" / "vqg_types.h"
    if vqg_h.is_file():
        text = vqg_h.read_text(encoding="utf-8", errors="replace")
        for line in text.splitlines():
            if "VQG_VERSION_STRING" in line and '"' in line:
                return line.split('"')[1]
    return LIBRARY_VERSION


def include_flags(root):
    """Include directories the app and library sources compile against."""
    root = Path(root)
    return ["-I", str(root / "include"), "-I", str(root / "engine"),
            "-I", str(root)]


def font_asm(size):
    """Assembly source embedding the TTF and exporting its size."""
    return (
        ".section .rodata\n"
        ".balign 16\n"
        ".global vqeabi_font_bytes\n"
        ".type vqeabi_font_bytes, @object\n"
        "vqeabi_font_bytes:\n"
        '.incbin "Montserrat-Medium.ttf"\n'
        ".global vqeabi_font_size\n"
        ".type vqeabi_font_size, @object\n"
        "vqeabi_font_size:\n"
        ".quad %d\n" % size
    )


def compile_font(zig, arch, target, root, out_dir, base_flags=()):
    """Compile the bundled Montserrat TTF into an ELF object for @p arch.

    Returns the object path. The font bytes are exposed as the globals
    ``vqeabi_font_bytes`` and ``vqeabi_font_size`` (the names the VQEABI demo
    descriptor uses); an app that embeds its own font can simply ignore them.
    """
    root = Path(root)
    out_dir = Path(out_dir)
    ttf = root / FONT_PATH
    if not ttf.is_file():
        raise ValueError("VQGraphies font missing: %s" % ttf)
    shutil.copyfile(ttf, out_dir / "Montserrat-Medium.ttf")
    asm = out_dir / "font.S"
    asm.write_text(font_asm(ttf.stat().st_size), encoding="ascii")
    obj = out_dir / "vqg_font.o"
    cmd = [zig, "cc", "-target", target] + list(base_flags)
    if arch == "arm64" and "-mstrict-align" not in cmd:
        cmd.append("-mstrict-align")
    cmd += ["-c", asm.name, "-o", str(obj)]
    proc = subprocess.run(cmd, capture_output=True, text=True, cwd=str(out_dir))
    if proc.returncode != 0:
        raise ValueError("VQGraphies font compile failed:\n%s"
                         % (proc.stderr or proc.stdout))
    return obj
