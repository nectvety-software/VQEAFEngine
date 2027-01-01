#!/usr/bin/env python3
"""
VQEAFEngine .vqe library packages (VQE format 1).

A .vqe is the standard library package of the QEAF OS toolchain -- the
counterpart of Android's .aar / .jar, defined by VQGraphies (see
D:\\os-system\\LibraryS\\VQGraphies, docs/VQE.md there) and adopted here for
every library VQEAFEngine ships. One .vqe carries one library layer: a
manifest, its public headers, optionally a prebuilt static archive, its
sources, assets and docs, so a consumer can depend on it without this tree.

    manifest.vqe.json   package identity, dependencies, components, paths
    checksums.sha256    SHA-256 of every other entry
    include/            public headers
    lib/                prebuilt static archive (engine/component layers)
    src/                layer sources (rebuild from source)
    assets/             runtime assets, installed per manifest
    docs/, examples/    documentation and samples
    payload/            (bundle only) member .vqe files

Commands:
    pack     build the VQGraphies layer archives and write dist/vqe/*.vqe
             (layers, framework header libraries and the suite bundle)
    list     list the manifest summary and entries of a .vqe (like `jar tf`)
    verify   validate container, manifest, checksums and declared paths
    extract  unpack one .vqe into a directory
    resolve  unpack a package and its dependencies into one consumer tree

Layout (VQGraphies): engine (libvqe.a) <- vqg, qeaf <- amber; qeaf + engine
<- vqeabi. Header-only framework libraries live on top of the platform ABI
headers (org.vqeafengine.qeaf): material <- game2d <- game3d, gamepad-ui,
media <- material, net, os-services. The bundle org.vqeafengine carries every
package as payload/*.vqe.
"""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import io
import json
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIBS_DIR = ROOT / "libs" / "vqgraphies"
DIST_DIR = ROOT / "dist" / "vqe"
BUILD_DIR = ROOT / "build" / "vqe"
# Prebuilt NovaLinux OS UI component packages (synced from LinuxViolet
# tools/ui-kit by tools/vqe-os/vqe_os.py pack); copied into dist/vqe and
# bundled with the QEAF libraries so developers consume the exact same
# status bar / keyboard / clipboard / gesture / UI components.
EXTERNAL_OSUI_DIR = ROOT / "libs" / "novalinux-osui" / "vqe"
MANIFEST_NAME = "manifest.vqe.json"
CHECKSUMS_NAME = "checksums.sha256"
LOCK_NAME = "vqe-resolve.json"
FORMAT_NAME = "vqe"
FORMAT_VERSION = 1
ZIP_DATE = (2024, 1, 1, 0, 0, 0)
KINDS = ("engine", "component", "header", "bundle")

ID_RE = re.compile(r"^[a-z0-9]+(\.[a-z0-9][a-z0-9-]*)+$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")
CONSTRAINT_RE = re.compile(r"^(=|>=)?\d+\.\d+\.\d+$")
CHECKSUM_RE = re.compile(r"^([0-9a-f]{64})  (.+)$")

ARCH = "x86_64"
TARGET = "x86_64-windows-gnu"
# Framework header libraries follow the SDK release version.
SDK_VERSION = "0.1.0"

LAYER_CFLAGS = ["-std=c99", "-O2", "-g", "-w"]


class VqeError(Exception):
    pass


def fail(msg):
    raise VqeError(msg)


# ---------------------------------------------------------------------------
# small helpers
# ---------------------------------------------------------------------------

def read_bytes(path):
    return Path(path).read_bytes()


def read_text(path):
    return Path(path).read_text(encoding="utf-8")


def run(cmd, cwd=None):
    proc = subprocess.run([str(c) for c in cmd], capture_output=True, text=True,
                          cwd=cwd, encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        fail("command failed: %s\n%s"
             % (" ".join(str(c) for c in cmd), proc.stderr or proc.stdout))
    return proc


def find_zig():
    source = ROOT / "sdk" / "compiler" / "toolchain.py"
    spec = importlib.util.spec_from_file_location("qeaf_toolchain", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.find_zig(
        hint=" .vqe packing builds the layer archives with the SDK Zig toolchain")


def vqg_version():
    """Version of the vendored VQGraphies (VQG_VERSION_STRING)."""
    header = LIBS_DIR / "include" / "vqg" / "vqg_types.h"
    if header.is_file():
        for line in read_text(header).splitlines():
            if "VQG_VERSION_STRING" in line and '"' in line:
                return line.split('"')[1]
    return "0.2.0"


def version_tuple(v):
    return tuple(int(x) for x in v.split("."))


def satisfies(version, constraint):
    constraint = constraint.strip()
    if constraint.startswith(">="):
        return version_tuple(version) >= version_tuple(constraint[2:].strip())
    if constraint.startswith("="):
        return version == constraint[1:].strip()
    return version == constraint


# ---------------------------------------------------------------------------
# package specifications
# ---------------------------------------------------------------------------

VQG_HEADERS = ["include/vqg/" + n for n in (
    "vqg.h", "vqg_types.h", "vqg_skin.h", "vqg_paint.h", "vqg_node.h",
    "vqg_kit.h", "vqg_view.h")]


def vqg_layers(version):
    """The five VQGraphies layers, in build order (engine first).

    Paths in ``copy`` are (destination in package, source inside
    ``libs/vqgraphies``). The vendored tree keeps the engine under
    ``engine/`` and the QEAF/AMBER/VQEABI layers under ``src/``; the package
    layout is flattened like the upstream .vqe packages (``include/``,
    ``src/``, ``engine/fonts/``).
    """
    layers = []

    layers.append({
        "key": "engine",
        "id": "org.vqgraphies.engine",
        "file": "vqgraphies-engine-{v}.vqe",
        "name": "VQE engine",
        "kind": "engine",
        "description": "VQE: the in-repo rendering engine under VQGraphies, QEAF "
                       "and AMBER (nodes, drawing, fonts, display, vector paths).",
        "lib": "libvqe.a",
        "sources": ["engine/vqe.c", "engine/vqe_draw.c", "engine/vqe_font.c",
                    "engine/vqe_display.c", "engine/vqe_path.c"],
        "copy": [
            ("include/vqe.h", "engine/vqe.h"),
            ("src/vqe.c", "engine/vqe.c"),
            ("src/vqe_draw.c", "engine/vqe_draw.c"),
            ("src/vqe_font.c", "engine/vqe_font.c"),
            ("src/vqe_display.c", "engine/vqe_display.c"),
            ("src/vqe_path.c", "engine/vqe_path.c"),
            ("src/vqe_internal.h", "engine/vqe_internal.h"),
            ("src/vendor/stb_truetype.h", "engine/vendor/stb_truetype.h"),
            ("assets/fonts/Montserrat-Medium.ttf", "engine/fonts/Montserrat-Medium.ttf"),
            ("assets/fonts/NOTICE.md", "engine/fonts/NOTICE.md"),
            ("docs/ENGINE.md", "docs/ENGINE.md"),
        ],
        "headers": ["include/vqe.h"],
        "components": [
            ("runtime", "vqe_node_*", "include/vqe.h",
             "Nodes, styles, input, timers and hit-testing"),
            ("draw", "vqe__draw_node", "include/vqe.h",
             "Rasteriser: shapes, text, images, clipping, layers"),
            ("font", "vqe_font_*", "include/vqe.h",
             "stb_truetype font cache, glyph layout and wrapping"),
            ("display", "vqe_display_*", "include/vqe.h",
             "Framebuffer displays, layout refresh and frame timing"),
            ("path", "vqe_path_*", "include/vqe.h",
             "Vector path nodes with gradient fills"),
        ],
        "assets": [
            {"path": "assets/fonts/Montserrat-Medium.ttf", "role": "font",
             "install": "engine/fonts/Montserrat-Medium.ttf"},
            {"path": "assets/fonts/NOTICE.md", "role": "notice",
             "install": "engine/fonts/NOTICE.md"},
        ],
        "docs": ["docs/ENGINE.md"],
        "examples": [],
        "deps": [],
        "system": ["-lm"],
    })

    layers.append({
        "key": "vqg",
        "id": "org.vqgraphies.vqg",
        "file": "vqgraphies-vqg-{v}.vqe",
        "name": "VQGraphies core",
        "kind": "component",
        "description": "VQGraphies core drawing vocabulary: skins, paint roles, "
                       "nodes, kits and view widgets on the VQE engine.",
        "lib": "libvqg.a",
        "sources": ["src/vqg.c", "src/vqg_kit.c", "src/vqg_node.c",
                    "src/vqg_paint.c", "src/vqg_skin.c", "src/vqg_view.c"],
        "copy": [(h, h) for h in VQG_HEADERS] + [
            ("src/vqg.c", "src/vqg.c"),
            ("src/vqg_kit.c", "src/vqg_kit.c"),
            ("src/vqg_node.c", "src/vqg_node.c"),
            ("src/vqg_paint.c", "src/vqg_paint.c"),
            ("src/vqg_skin.c", "src/vqg_skin.c"),
            ("src/vqg_view.c", "src/vqg_view.c"),
            ("src/vqg_look.h", "src/vqg_look.h"),
            ("docs/GUIDE.md", "docs/GUIDE.md"),
            ("docs/API.md", "docs/API.md"),
            ("docs/LAYOUT.md", "docs/LAYOUT.md"),
            ("docs/NAMING.md", "docs/NAMING.md"),
        ],
        "headers": VQG_HEADERS,
        "components": [
            ("skin", "vqg_skin_*", "include/vqg/vqg_skin.h",
             "Skins: palettes, type and metric ramps, shape traits, vqg_skin_wear"),
            ("paint", "vqg_paint_*", "include/vqg/vqg_paint.h",
             "Paint: surfaces, text, chips and action looks resolved through the skin"),
            ("node", "vqg_node_*", "include/vqg/vqg_node.h",
             "Node tree: surfaces, text, actions, chips, rows, columns, sizing"),
            ("kit", "vqg_kit_*", "include/vqg/vqg_kit.h",
             "Composite kits: headers, tabs, stats, lists, forms, sheets"),
            ("view_card", "vqg_card_new", "include/vqg/vqg_view.h", "Card view"),
            ("view_dialog", "vqg_dialog_new", "include/vqg/vqg_view.h", "Dialog view"),
            ("view_list", "vqg_list_new", "include/vqg/vqg_view.h", "List view"),
            ("view_filelist", "vqg_filelist_new", "include/vqg/vqg_view.h", "File list view"),
            ("view_button", "vqg_button_new", "include/vqg/vqg_view.h", "Push button"),
            ("view_textbox", "vqg_textbox_new", "include/vqg/vqg_view.h", "Text box"),
            ("view_picker", "vqg_picker_new", "include/vqg/vqg_view.h", "Dropdown picker"),
            ("view_toggle", "vqg_toggle_new", "include/vqg/vqg_view.h", "Toggle switch"),
            ("view_check", "vqg_check_new", "include/vqg/vqg_view.h", "Check row"),
            ("view_slide", "vqg_slide_new", "include/vqg/vqg_view.h", "Slider"),
            ("view_meter", "vqg_meter_new", "include/vqg/vqg_view.h", "Meter"),
            ("view_badge", "vqg_badge_new", "include/vqg/vqg_view.h", "Badge"),
            ("view_avatar", "vqg_avatar_new", "include/vqg/vqg_view.h", "Avatar"),
            ("view_divider", "vqg_divider_new", "include/vqg/vqg_view.h", "Divider"),
            ("view_spacer", "vqg_spacer_new", "include/vqg/vqg_view.h", "Spacer"),
        ],
        "assets": [],
        "docs": ["docs/GUIDE.md", "docs/API.md", "docs/LAYOUT.md", "docs/NAMING.md"],
        "examples": [],
        "deps": ["org.vqgraphies.engine"],
        "system": [],
    })

    layers.append({
        "key": "qeaf",
        "id": "org.vqgraphies.qeaf",
        "file": "vqgraphies-qeaf-{v}.vqe",
        "name": "QEAF component library",
        "kind": "component",
        "description": "QEAF: 18 named components with light and dark themes, "
                       "three sizes, five states and overlay animation.",
        "lib": "libqeaf.a",
        "sources": ["src/qeaf.c", "src/qeaf_controls.c", "src/qeaf_overlay.c",
                    "src/qeaf_rs.c"],
        "copy": [
            ("include/qeaf/qeaf.h", "include/qeaf/qeaf.h"),
            ("include/qeaf/qeaf_rs.h", "include/qeaf/qeaf_rs.h"),
            ("src/qeaf.c", "src/qeaf.c"),
            ("src/qeaf_controls.c", "src/qeaf_controls.c"),
            ("src/qeaf_overlay.c", "src/qeaf_overlay.c"),
            ("src/qeaf_rs.c", "src/qeaf_rs.c"),
            ("src/qeaf_internal.h", "src/qeaf_internal.h"),
            ("docs/QEAF.md", "docs/QEAF.md"),
        ],
        "headers": ["include/qeaf/qeaf.h", "include/qeaf/qeaf_rs.h"],
        "components": [
            ("button", "qeaf_button", "include/qeaf/qeaf.h", "Push button"),
            ("icon_button", "qeaf_icon_button", "include/qeaf/qeaf.h", "Icon button"),
            ("card", "qeaf_card", "include/qeaf/qeaf.h", "Card"),
            ("panel", "qeaf_panel", "include/qeaf/qeaf.h", "Panel"),
            ("dialog", "qeaf_dialog", "include/qeaf/qeaf.h", "Dialog"),
            ("bottom_sheet", "qeaf_bottom_sheet", "include/qeaf/qeaf.h", "Bottom sheet"),
            ("navigation_bar", "qeaf_navigation_bar", "include/qeaf/qeaf.h", "Navigation bar"),
            ("status_bar", "qeaf_status_bar", "include/qeaf/qeaf.h", "Status bar"),
            ("slider", "qeaf_slider", "include/qeaf/qeaf.h", "Slider"),
            ("switch", "qeaf_switch", "include/qeaf/qeaf.h", "Switch"),
            ("checkbox", "qeaf_checkbox", "include/qeaf/qeaf.h", "Checkbox"),
            ("progress", "qeaf_progress", "include/qeaf/qeaf.h", "Progress bar"),
            ("notification", "qeaf_notification", "include/qeaf/qeaf.h", "Notification"),
            ("widget", "qeaf_widget", "include/qeaf/qeaf.h", "Widget tile"),
            ("app_icon", "qeaf_app_icon", "include/qeaf/qeaf.h", "App icon"),
            ("search_bar", "qeaf_search_bar", "include/qeaf/qeaf.h", "Search bar"),
            ("list_item", "qeaf_list_item", "include/qeaf/qeaf.h", "List item"),
            ("context_menu", "qeaf_context_menu", "include/qeaf/qeaf.h", "Context menu"),
        ],
        "assets": [],
        "docs": ["docs/QEAF.md"],
        "examples": [],
        "deps": ["org.vqgraphies.engine"],
        "system": [],
    })

    layers.append({
        "key": "amber",
        "id": "org.vqgraphies.amber",
        "file": "vqgraphies-amber-{v}.vqe",
        "name": "VQGraphies AMBER",
        "kind": "component",
        "description": "AMBER: 14 instrument-style components in charcoal and "
                       "cream, with an amber accent and gauge geometry.",
        "lib": "libamber.a",
        "sources": ["src/amber.c", "src/amber_parts.c"],
        "copy": [
            ("include/amber/amber.h", "include/amber/amber.h"),
            ("src/amber.c", "src/amber.c"),
            ("src/amber_parts.c", "src/amber_parts.c"),
            ("src/amber_internal.h", "src/amber_internal.h"),
            ("docs/AMBER.md", "docs/AMBER.md"),
        ],
        "headers": ["include/amber/amber.h"],
        "components": [
            ("card", "amber_card", "include/amber/amber.h", "Framed instrument card"),
            ("ring", "amber_ring", "include/amber/amber.h", "Single progress ring"),
            ("rings", "amber_rings", "include/amber/amber.h", "Concentric multi-ring gauge"),
            ("dial", "amber_dial", "include/amber/amber.h", "Tick dial with sweep"),
            ("bars", "amber_bars", "include/amber/amber.h", "Gradient bar meter"),
            ("trend", "amber_trend", "include/amber/amber.h", "Trend line with fill"),
            ("slider", "amber_slider", "include/amber/amber.h", "Drag slider"),
            ("meter", "amber_meter", "include/amber/amber.h", "Track meter"),
            ("toggle", "amber_toggle", "include/amber/amber.h", "Toggle switch"),
            ("pill", "amber_pill", "include/amber/amber.h", "Action pill in four variants"),
            ("blob", "amber_blob", "include/amber/amber.h", "Organic halo blob"),
            ("tile", "amber_tile", "include/amber/amber.h", "Icon tile"),
            ("row", "amber_row", "include/amber/amber.h", "Label/value row"),
            ("icon", "amber_icon", "include/amber/amber.h", "Glyph icon"),
        ],
        "assets": [],
        "docs": ["docs/AMBER.md"],
        "examples": [],
        "deps": ["org.vqgraphies.engine", "org.vqgraphies.qeaf"],
        "system": [],
    })

    layers.append({
        "key": "vqeabi",
        "id": "org.vqgraphies.vqeabi",
        "file": "vqgraphies-vqeabi-{v}.vqe",
        "name": "VQGraphies VQEABI",
        "kind": "component",
        "description": "VQEABI: bridge from VQGraphies and QEAF to the QEAF "
                       "native module ABI (v6..v9), with default lifecycle, "
                       "embedded-font mounting and a freestanding runtime.",
        "lib": "libvqeabi.a",
        # vqeabi_rt.c defines libc symbols (malloc, fopen, ...), so it is
        # shipped in src/ for .qen builds but never linked into the host archive.
        "sources": ["src/vqeabi.c", "src/vqeabi_app.c", "src/vqeabi_io.c"],
        "copy": [
            ("include/vqeabi/vqeabi.h", "include/vqeabi/vqeabi.h"),
            ("include/vqeabi/vqeabi_app.h", "include/vqeabi/vqeabi_app.h"),
            ("include/vqeabi/vqeabi_rt.h", "include/vqeabi/vqeabi_rt.h"),
            ("include/vqeabi/qeaf_api.h", "include/vqeabi/qeaf_api.h"),
            ("include/vqeabi/qeaf_native_abi.h", "include/vqeabi/qeaf_native_abi.h"),
            ("src/vqeabi.c", "src/vqeabi.c"),
            ("src/vqeabi_app.c", "src/vqeabi_app.c"),
            ("src/vqeabi_io.c", "src/vqeabi_io.c"),
            ("src/vqeabi_rt.c", "src/vqeabi_rt.c"),
            ("docs/VQEABI.md", "docs/VQEABI.md"),
        ],
        "headers": ["include/vqeabi/vqeabi.h", "include/vqeabi/vqeabi_app.h",
                    "include/vqeabi/vqeabi_rt.h", "include/vqeabi/qeaf_api.h",
                    "include/vqeabi/qeaf_native_abi.h"],
        "components": [
            ("bridge", "vqeabi_init", "include/vqeabi/vqeabi.h",
             "ABI v6..v9 bridge: framebuffer, RGB565 bands, touch, keys, sockets"),
            ("lifecycle", "vqeabi_app_descriptor", "include/vqeabi/vqeabi_app.h",
             "Default QEAF native lifecycle exports and font mounting"),
            ("runtime", "vqeabi_rt_reset", "include/vqeabi/vqeabi_rt.h",
             "Freestanding libc runtime: arena, stdio file table, clock"),
            ("app_api", "qeaf_app_api_v6", "include/vqeabi/qeaf_api.h",
             "Vendored QEAF native call tables (ABI v1..v9) and helpers"),
            ("module_abi", "qeaf_input_event_t", "include/vqeabi/qeaf_native_abi.h",
             "Vendored QEAF module ABI types: input events, permissions, exports"),
        ],
        "assets": [],
        "docs": ["docs/VQEABI.md"],
        "examples": [],
        "deps": ["org.vqgraphies.engine", "org.vqgraphies.qeaf"],
        "system": [],
    })

    for layer in layers:
        layer["file"] = layer["file"].format(v=version)
    return layers


def framework_specs(version):
    """Header-only QEAF libraries shipped in framework/application_api and
    framework/render.

    Each package copies its header(s) into include/ and declares the
    dependencies whose headers it includes. Kind ``header`` has no prebuilt
    archive; consumers compile the headers directly.
    """
    src_headers = ROOT / "framework" / "application_api"

    def spec(key, name, description, headers, components, deps=(),
             docs=(), src_dir=None, doc_sources=None, extra_copy=()):
        source = Path(src_dir) if src_dir is not None else src_headers
        return {
            "key": key,
            "id": "org.vqeafengine." + key,
            "file": "vqeafengine-%s-%s.vqe" % (key, version),
            "name": name,
            "kind": "header",
            "description": description,
            "headers": ["include/" + h for h in headers],
            "copy": [("include/" + h, source / h) for h in headers]
                    + list(extra_copy),
            "components": components,
            "deps": list(deps),
            "docs": list(docs),
            "doc_sources": dict(doc_sources or {}),
        }

    specs = [
        spec(
            "qeaf",
            "QEAF native ABI headers",
            "QEAF native module ABI headers: app call tables ABI v1..v11, module "
            "ABI types (input events, permissions, exports) and host drives.",
            ["qeaf_api.h", "qeaf_native_abi.h", "qeaf_audio.h",
             "qeaf_drives_api.h"],
            [
                ("app_api", "qeaf_app_api_v6", "include/qeaf_api.h",
                 "QEAF native call tables ABI v1..v11 and inline helpers"),
                ("module_abi", "qeaf_input_event_t", "include/qeaf_native_abi.h",
                 "Module ABI types: input events, permissions, exports"),
                ("audio", "qeaf_audio_open", "include/qeaf_audio.h",
                 "OS audio service PCM stream/volume/route wrappers"),
                ("drives", "qeaf_drives_api", "include/qeaf_drives_api.h",
                 "Host drive discovery API"),
            ],
            docs=("docs/ABI_V7.md", "docs/ABI_V8.md", "docs/ABI_V9.md"),
        ),
        spec(
            "material",
            "QEAF Material helpers",
            "Material-design drawing helpers on the QEAF call table: buttons, "
            "cards, app bars, text, lists and scrollbars.",
            ["qeaf_material.h"],
            [
                ("button", "qeaf_md_button", "include/qeaf_material.h", "Material button"),
                ("card", "qeaf_md_card", "include/qeaf_material.h", "Material card"),
                ("app_bar", "qeaf_md_app_bar", "include/qeaf_material.h", "Material app bar"),
                ("text", "qeaf_md_text", "include/qeaf_material.h", "Material text"),
                ("list", "qeaf_md_list_scroll", "include/qeaf_material.h", "List scrolling"),
                ("scrollbar", "qeaf_md_scrollbar", "include/qeaf_material.h", "Scrollbar"),
            ],
            deps=("org.vqeafengine.qeaf",),
        ),
        spec(
            "pixelfx",
            "QEAF PixelFX",
            "Port of patch-gg/pixelfx (MIT): freestanding pixel-art drawing core "
            "and a player for baked effect clips.",
            ["qeaf_pixelfx.h", "qeaf_pixelfx_player.h"],
            [
                ("painter", "qeaf_pfx_circle", "include/qeaf_pixelfx.h",
                 "Pixel painter, palettes, noise and particles"),
                ("player", "qeaf_pfx_draw", "include/qeaf_pixelfx_player.h",
                 "Baked .pfx clip playback onto RGB565"),
            ],
            docs=("docs/PIXELFX.md",),
        ),
        spec(
            "button-effects",
            "QEAF button effects",
            "Material 3 button effects: state layers (hover/press/toggle), "
            "water-drop ripple, splash, elevation response and press inset, "
            "with the Rust reference implementation.",
            ["qeaf_button_effects.h"],
            [
                ("effects", "qeaf_bx_button_tick", "include/qeaf_button_effects.h",
                 "State layers, water drops and animation"),
                ("button", "qeaf_bx_draw_button", "include/qeaf_button_effects.h",
                 "Material button drawing with water effects"),
                ("blend", "qeaf_bx_blend", "include/qeaf_button_effects.h",
                 "RGB565 integer blending"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/BUTTON_EFFECTS.md",),
            extra_copy=[
                ("src/effects.rs", ROOT / "libs" / "button-effects" / "rust" / "effects.rs"),
            ],
        ),
        spec(
            "box-shadow",
            "QEAF box shadows",
            "Port of the getcssscan CSS box-shadow collection: 96 presets as "
            "RGB565 layers with integer-blend drawing helpers, plus the Rust "
            "reference implementation.",
            ["qeaf_box_shadow.h"],
            [
                ("presets", "qeaf_sh_preset", "include/qeaf_box_shadow.h",
                 "96 box-shadow presets"),
                ("draw", "qeaf_sh_draw", "include/qeaf_box_shadow.h",
                 "Outer shadow drawing"),
                ("inset", "qeaf_sh_draw_inset", "include/qeaf_box_shadow.h",
                 "Inset shadow drawing"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/BOX_SHADOW.md",),
            extra_copy=[
                ("src/box_shadow.rs", ROOT / "libs" / "box-shadow" / "rust" / "box_shadow.rs"),
            ],
        ),
        spec(
            "popup-notify",
            "QEAF pop-up notifications",
            "Material-style pop-up notifications: four tonal kinds (info, "
            "success, warning, error), a fixed-capacity stacked slide / hold / "
            "exit lifecycle with countdown bar, tap-to-dismiss, word wrap and "
            "RGB565 blending, plus the Rust reference implementation.",
            ["qeaf_popup_notify.h"],
            [
                ("center", "qeaf_pn_push", "include/qeaf_popup_notify.h",
                 "Notice stack: push, tick, dismiss"),
                ("layout", "qeaf_pn_measure_card", "include/qeaf_popup_notify.h",
                 "Card measure, word wrap and placement"),
                ("draw", "qeaf_pn_draw", "include/qeaf_popup_notify.h",
                 "Card painting, icons and countdown bar"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/POPUP_NOTIFY.md",),
            extra_copy=[
                ("src/popup_notify.rs", ROOT / "libs" / "popup-notify" / "rust" / "popup_notify.rs"),
            ],
        ),
        spec(
            "http",
            "QEAF HTTP clients",
            "HTTP/1.1 and HTTP/2 (h2c) client state machines over a transport "
            "vtable: request building, chunked and close-delimited bodies, "
            "HPACK with Huffman decode, flow control, plus Rust ports.",
            ["qeaf_http.h", "qeaf_http2.h"],
            [
                ("http1", "qeaf_http_poll", "include/qeaf_http.h",
                 "HTTP/1.1 client state machine"),
                ("http2", "qeaf_h2_poll", "include/qeaf_http2.h",
                 "HTTP/2 h2c client with HPACK and flow control"),
                ("hpack", "qeaf_h2_hpack_decode", "include/qeaf_http2.h",
                 "HPACK encode/decode (static, dynamic, Huffman)"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/HTTP.md",),
            extra_copy=[
                ("src/http.rs", ROOT / "libs" / "http" / "rust" / "http.rs"),
                ("src/http2.rs", ROOT / "libs" / "http" / "rust" / "http2.rs"),
            ],
        ),
        spec(
            "dynamic-components",
            "QEAF dynamic components",
            "Runtime component registry ported from DynamicComponents-AI2: "
            "ID lifecycle, properties by name, metadata tables, ordering, "
            "and JSON schema templates, with the Rust reference port.",
            ["qeaf_dynamic_components.h"],
            [
                ("registry", "qeaf_dyn_create", "include/qeaf_dynamic_components.h",
                 "Component slots, IDs and lifecycle"),
                ("properties", "qeaf_dyn_set_property",
                 "include/qeaf_dynamic_components.h",
                 "Property get/set/invoke by name"),
                ("schema", "qeaf_dyn_schema", "include/qeaf_dynamic_components.h",
                 "JSON schema templates with parameters"),
                ("layout", "qeaf_dyn_layout", "include/qeaf_dynamic_components.h",
                 "Widget layout and renderer-driven drawing"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/DYNAMIC_COMPONENTS.md",),
            extra_copy=[
                ("src/dynamic_components.rs",
                 ROOT / "libs" / "dynamic-components" / "rust" / "dynamic_components.rs"),
            ],
        ),
        spec(
            "radio",
            "QEAF radio styles",
            "33 CSS radio styles from getcssscan as compact visual descriptors "
            "with a renderer vtable, plus the Rust reference implementation.",
            ["qeaf_radio.h"],
            [
                ("styles", "qeaf_radio_style", "include/qeaf_radio.h",
                 "33 radio style presets"),
                ("draw", "qeaf_radio_draw", "include/qeaf_radio.h",
                 "Radio and label drawing"),
                ("blend", "qeaf_radio_blend", "include/qeaf_radio.h",
                 "RGB565 integer blending"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/RADIO.md",),
            extra_copy=[
                ("src/radio.rs", ROOT / "libs" / "radio" / "rust" / "radio.rs"),
            ],
        ),
        spec(
            "design-materials",
            "QEAF Design Materials",
            "Design tokens and UI component primitives derived from the "
            "design-materials reference sheets: typography scale, light/dark/"
            "neutral themes, buttons and FAB, search bar, bottom navigation, "
            "chat rows, radios, toggles, segmented controls, progress styles, "
            "snackbars, confirmation dialogs, chips, pagination and soft "
            "neumorphic surfaces, plus responsive layout policy (content "
            "column, adaptive grid, bottom bar/rail navigation, responsive "
            "buttons and modal sizing) bridged to qeaf_responsive.h, with a "
            "Rust no_std reference port.",
            ["qeaf_design_materials.h"],
            [
                ("tokens", "qeaf_dm_theme_light", "include/qeaf_design_materials.h",
                 "Light/dark/neutral themes, palette and type scale"),
                ("buttons", "qeaf_dm_draw_button", "include/qeaf_design_materials.h",
                 "Button styles, sizes, states and FAB"),
                ("navigation", "qeaf_dm_draw_navbar", "include/qeaf_design_materials.h",
                 "Search bar, bottom navigation, rail and segmented control"),
                ("responsive", "qeaf_dm_responsive_from_metrics",
                 "include/qeaf_design_materials.h",
                 "Responsive content column, grid, dialog and nav policy"),
                ("rows", "qeaf_dm_draw_chat_row", "include/qeaf_design_materials.h",
                 "Chat rows, badges and chips"),
                ("progress", "qeaf_dm_draw_linear_progress",
                 "include/qeaf_design_materials.h",
                 "Linear, slider, segmented, ring, dots and inline progress"),
                ("feedback", "qeaf_dm_draw_snackbar", "include/qeaf_design_materials.h",
                 "Snackbars, destructive confirmation dialog and pagination"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.responsive"),
            docs=("docs/DESIGN_MATERIALS.md",),
            extra_copy=[
                ("src/design_materials.rs",
                 ROOT / "libs" / "design-materials" / "rust" / "design_materials.rs"),
            ],
        ),
        spec(
            "floating-view",
            "QEAF floating views",
            "Floating layer model ported from FloatingViewAIX: permission-gated "
            "show/dismiss/restore, draggable position with the original 5 px "
            "threshold, click, focus, and 9-gravity overlap placement, plus the "
            "Rust reference port.",
            ["qeaf_floating_view.h"],
            [
                ("lifecycle", "qeaf_fv_show", "include/qeaf_floating_view.h",
                 "Setup, show, dismiss and restore"),
                ("touch", "qeaf_fv_touch", "include/qeaf_floating_view.h",
                 "Drag threshold, click and position events"),
                ("position", "qeaf_fv_set_position", "include/qeaf_floating_view.h",
                 "Position get/set and focus"),
                ("overlap", "qeaf_fv_overlap", "include/qeaf_floating_view.h",
                 "9-gravity overlap placement with margins"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/FLOATING_VIEW.md",),
            extra_copy=[
                ("src/floating_view.rs",
                 ROOT / "libs" / "floating-view" / "rust" / "floating_view.rs"),
            ],
        ),
        spec(
            "plyr",
            "QEAF media player model",
            "Media player model ported from Plyrio: media types, 12 UI "
            "controls, subtitle tracks, quality selection, transport, speed, "
            "loop, visibility toggles, events and hh:mm:ss formatting, plus "
            "the Rust reference port.",
            ["qeaf_plyr.h"],
            [
                ("initialize", "qeaf_plyr_initialize", "include/qeaf_plyr.h",
                 "Media type, controls and source setup"),
                ("transport", "qeaf_plyr_play", "include/qeaf_plyr.h",
                 "Play, pause, stop, seek, forward, rewind"),
                ("tracks", "qeaf_plyr_add_subtitle", "include/qeaf_plyr.h",
                 "Subtitle tracks and quality selection"),
                ("events", "qeaf_plyr_next_event", "include/qeaf_plyr.h",
                 "Event queue (ready, play, pause, complete, metadata, ...)"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/PLYR.md",),
            extra_copy=[
                ("src/plyr.rs", ROOT / "libs" / "plyr" / "rust" / "plyr.rs"),
            ],
        ),
        spec(
            "flubber",
            "QEAF animation presets",
            "Android-style animation engine ported from Flubber: 41 presets, "
            "31 curves (cubic bezier, spring, linear), a body builder and an "
            "animator with events, plus the Rust reference port.",
            ["qeaf_flubber.h"],
            [
                ("curves", "qeaf_fl_ease", "include/qeaf_flubber.h",
                 "31 curves: bezier, spring, linear"),
                ("presets", "qeaf_fl_sample", "include/qeaf_flubber.h",
                 "41 animation presets sampled as a transform"),
                ("animator", "qeaf_fl_advance", "include/qeaf_flubber.h",
                 "Timeline, repeat modes and events"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/FLUBBER.md",),
            extra_copy=[
                ("src/flubber.rs", ROOT / "libs" / "flubber" / "rust" / "flubber.rs"),
            ],
        ),
        spec(
            "game2d",
            "QEAF 2D game library",
            "Freestanding 2D game renderer: Q16.16 fixed point, sprites, "
            "atlases, tilemaps, scenes, cameras, entities, animation, particles, "
            "joystick, D-pad and buttons.",
            ["qeaf_game.h"],
            [
                ("frame", "qeaf_g_begin", "include/qeaf_game.h", "Frame begin/advance/render"),
                ("paint", "qeaf_g_paint_clear", "include/qeaf_game.h", "Procedural sprite painting"),
                ("atlas", "qeaf_g_atlas_init", "include/qeaf_game.h", "Sprite sheet atlas and frames"),
                ("tilemap", "qeaf_g_tilemap_pixel_w", "include/qeaf_game.h", "Tile map drawing"),
                ("scene", "qeaf_g_scene_init", "include/qeaf_game.h", "Scene state and update"),
                ("camera", "qeaf_g_camera_follow", "include/qeaf_game.h", "Camera follow and clamping"),
                ("entity", "qeaf_g_entity_add", "include/qeaf_game.h", "Entities, gravity and collisions"),
                ("anim", "qeaf_g_anim_advance", "include/qeaf_game.h", "Animation clips"),
                ("particles", "qeaf_g_particles_burst", "include/qeaf_game.h", "Particle pool visual SFX"),
                ("input", "qeaf_g_input_begin", "include/qeaf_game.h", "Input feed and hold state"),
                ("joystick", "qeaf_g_joystick_axis_x", "include/qeaf_game.h", "Analog joystick"),
                ("dpad", "qeaf_g_dpad_layout", "include/qeaf_game.h", "D-pad layout and read"),
                ("button", "qeaf_g_button_draw", "include/qeaf_game.h", "On-canvas button drawing"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.material"),
            docs=("docs/GRAPHICS_LIBRARY.md",),
        ),
        spec(
            "game3d",
            "QEAF 3D / 2.5D game library",
            "Freestanding 3D renderer: Q16.16 vectors/matrices, perspective "
            "camera with near clip, triangle rasteriser with depth, flat shading, "
            "fog, meshes, billboards and isometric helpers.",
            ["qeaf_game3d.h"],
            [
                ("frame", "qeaf_g3_begin", "include/qeaf_game3d.h", "Frame begin/present"),
                ("math", "qeaf_g3_mat_identity", "include/qeaf_game3d.h", "Vectors, matrices, trig tables"),
                ("camera", "qeaf_g3_camera_view", "include/qeaf_game3d.h", "Perspective camera and near clip"),
                ("raster", "qeaf_g3_fill_triangle", "include/qeaf_game3d.h", "Triangle rasteriser and depth"),
                ("mesh", "qeaf_g3_draw_mesh", "include/qeaf_game3d.h", "Mesh drawing and shading"),
                ("billboard", "qeaf_g3_draw_billboard", "include/qeaf_game3d.h", "Depth-sorted billboards"),
                ("iso", "qeaf_g3_iso_project", "include/qeaf_game3d.h", "Isometric projection helpers"),
                ("particles", "qeaf_g3_particles_draw", "include/qeaf_game3d.h", "3D particle visual SFX"),
            ],
            deps=("org.vqeafengine.game2d",),
            docs=("docs/GRAPHICS_LIBRARY.md", "docs/GAME_3D.md"),
        ),
        spec(
            "render",
            "QEAF render backend interface",
            "Backend-agnostic render interface: the software RGB565 backend "
            "that wraps qeaf_game3d, and a GPU adapter stub that fails cleanly "
            "on images without qeaf_gpu_api.",
            ["qeaf_render.h", "backend_soft.h", "backend_gpu.h"],
            [
                ("interface", "qeaf_render_backend", "include/qeaf_render.h",
                 "Backend vtable, camera, target, mesh/texture/material"),
                ("soft", "qeaf_soft_backend_make", "include/backend_soft.h",
                 "Software RGB565 backend over qeaf_game3d"),
                ("gpu", "qeaf_gpu_backend_make", "include/backend_gpu.h",
                 "GPU adapter stub: clean unsupported without qeaf_gpu_api"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.game3d"),
            src_dir=ROOT / "framework" / "render",
            docs=("docs/RENDER_BACKEND.md",),
        ),
        spec(
            "gamepad-ui",
            "QEAF gamepad UI",
            "Analog joystick and A/B/X/Y multi-touch button UI with glow and "
            "ripple, portrait and landscape layouts.",
            ["qeaf_gamepad_ui.h"],
            [
                ("layout", "qeaf_gamepad_layout", "include/qeaf_gamepad_ui.h", "Portrait/landscape layout"),
                ("feed", "qeaf_gamepad_feed", "include/qeaf_gamepad_ui.h", "Touch feed and edge tracking"),
                ("axis", "qeaf_gamepad_axis_x", "include/qeaf_gamepad_ui.h", "Analog axes"),
                ("buttons", "qeaf_gamepad_pressed", "include/qeaf_gamepad_ui.h", "Button pressed/released/held"),
                ("draw", "qeaf_gamepad_draw", "include/qeaf_gamepad_ui.h", "Draw joystick and buttons"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/GRAPHICS_LIBRARY.md",),
        ),
        spec(
            "media",
            "QEAF media library",
            "In-canvas QVF (RGB565+LZ4) videoplayer and the musicplayer "
            "model/now-playing card. No audio sink is exposed on ABI v6..v9.",
            ["qeaf_videoplayer.h", "qeaf_musicplayer.h"],
            [
                ("videoplayer", "qeaf_videoplayer_init", "include/qeaf_videoplayer.h",
                 "QVF video decode and draw in the canvas"),
                ("musicplayer", "qeaf_musicplayer_init", "include/qeaf_musicplayer.h",
                 "Playlist model, transport state and now-playing card"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.material"),
            docs=("docs/MEDIA_LIBRARIES.md",),
        ),
        spec(
            "net",
            "QEAF network wrappers",
            "ABI v9 network wrapper helpers over the qeaf_app_api_v9 socket "
            "calls (TCP/UDP, permission net.internet).",
            ["qeaf_net.h"],
            [
                ("resolve", "qeaf_net_resolve", "include/qeaf_net.h", "Resolve host to IPv4"),
                ("open", "qeaf_net_open", "include/qeaf_net.h", "Open TCP/UDP socket"),
                ("state", "qeaf_net_state", "include/qeaf_net.h", "Poll connect state"),
                ("send", "qeaf_net_send", "include/qeaf_net.h", "Send bytes"),
                ("recv", "qeaf_net_recv", "include/qeaf_net.h", "Receive bytes"),
                ("close", "qeaf_net_close", "include/qeaf_net.h", "Close socket"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/NETWORK.md", "docs/ABI_V9.md"),
        ),
        spec(
            "os-services",
            "QEAF OS services",
            "ABI v7/v8 host services: app-private storage, monotonic time, "
            "shared clipboard, system keyboard (IME) and font scale.",
            ["qeaf_os_services.h", "qeaf_storage.h", "qeaf_time.h"],
            [
                ("clipboard", "qeaf_clip_set_text", "include/qeaf_os_services.h",
                 "Shared clipboard: text, URI, file, peek, count, clear"),
                ("ime", "qeaf_ime_request", "include/qeaf_os_services.h",
                 "System keyboard request/poll/cancel"),
                ("font_scale", "qeaf_font_scale_percent", "include/qeaf_os_services.h",
                 "System font scale 85..150%"),
                ("storage", "qeaf_storage_read_text", "include/qeaf_storage.h",
                 "App-private text storage read/write/list/remove"),
                ("time", "qeaf_time_now_ms", "include/qeaf_time.h",
                 "Monotonic clock and frame delta helpers"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/OS_SERVICES.md", "docs/KEYBOARD.md",
                  "docs/ABI_V7.md", "docs/ABI_V8.md"),
        ),
        spec(
            "permissions",
            "QEAF permissions",
            "Permission catalog and policy helpers over the ABI v9 manifest "
            "grant: install-time / runtime / special classes, groups, one-time, "
            "privacy indicators and auto-reset, plus the camera, microphone, "
            "location, notification, nearby, contacts, calendar, phone and SMS "
            "model, with the Rust no_std reference implementation.",
            ["qeaf_permissions.h"],
            [
                ("catalog", "qeaf_perm_info", "include/qeaf_permissions.h",
                 "Permission catalog: ABI bits, groups and classes"),
                ("mask", "qeaf_perm_mask", "include/qeaf_permissions.h",
                 "Manifest list to bitmask and grant checks"),
                ("policy", "qeaf_perm_needs_dialog", "include/qeaf_permissions.h",
                 "Dialog / Settings / one-time / indicator / auto-reset policy"),
                ("request", "qeaf_perm_request", "include/qeaf_permissions.h",
                 "request_permission wrapper"),
            ],
            deps=("org.vqeafengine.qeaf",),
            extra_copy=[
                ("src/permissions.rs",
                 ROOT / "libs" / "permissions" / "rust" / "permissions.rs"),
            ],
            docs=("docs/PERMISSIONS.md",),
        ),
        spec(
            "audiofy",
            "QEAF Audiofy media model",
            "Portable Audiofy media-player model: fixed queue, transport state "
            "machine, repeat/shuffle/speed, post-playback actions, track "
            "selection, resize/touch lock/equalizer/audio focus and the audio/"
            "video/subtitle/streaming format catalogue. ABI v9 has no audio "
            "sink, so it models playback without making sound.",
            ["qeaf_audiofy.h"],
            [
                ("formats", "qeaf_afy_format_from_path", "include/qeaf_audiofy.h",
                 "Format catalogue and ExoPlayer content type"),
                ("queue", "qeaf_afy_enqueue", "include/qeaf_audiofy.h",
                 "Fixed-capacity queue, remove and move"),
                ("transport", "qeaf_afy_advance", "include/qeaf_audiofy.h",
                 "Play/pause/stop, seek, repeat, shuffle and completion"),
                ("tracks", "qeaf_afy_select_track", "include/qeaf_audiofy.h",
                 "Audio/video/subtitle selection"),
                ("settings", "qeaf_afy_set_focus", "include/qeaf_audiofy.h",
                 "Speed, resize, touch lock, EQ and audio focus"),
            ],
            docs=("docs/AUDIOFY.md",),
        ),
        spec(
            "cellular",
            "QEAF cellular network model",
            "Mobile-network model from the 3GPP carrier-lab concepts: PLMN and "
            "ePDG FQDN, SIM/eSIM state, registration, RAT catalogue, signal "
            "bars, APN/packet data, IMS Wi-Fi Calling, calls, SMS, handover and "
            "airplane mode, with the Rust no_std reference implementation.",
            ["qeaf_cellular.h"],
            [
                ("plmn", "qeaf_cell_plmn_parse", "include/qeaf_cellular.h",
                 "PLMN text/digits and the ePDG FQDN"),
                ("sim", "qeaf_cell_insert_sim", "include/qeaf_cellular.h",
                 "SIM/eSIM state and profiles"),
                ("network", "qeaf_cell_register", "include/qeaf_cellular.h",
                 "Scan, register, RAT and signal bars"),
                ("data", "qeaf_cell_attach_data", "include/qeaf_cellular.h",
                 "APN list and packet data"),
                ("ims", "qeaf_cell_ims_register", "include/qeaf_cellular.h",
                 "IMS, Wi-Fi Calling, calls and SMS"),
                ("state", "qeaf_cell_airplane", "include/qeaf_cellular.h",
                 "Airplane mode, handover and counters"),
            ],
            extra_copy=[
                ("src/cellular.rs",
                 ROOT / "libs" / "cellular" / "rust" / "cellular.rs"),
            ],
            docs=("docs/CELLULAR.md",),
        ),
        spec(
            "visual-feedback",
            "QEAF visual feedback",
            "Touch feedback primitives for buttons: press scale with spring "
            "return, rounded-rect clipped ripple, highlight overlay, state "
            "morph with icon turn/bounce, and elevation shift.",
            ["qeaf_visual_feedback.h"],
            [
                ("scale", "qeaf_vf_scale_q8", "include/qeaf_visual_feedback.h",
                 "Press scale and spring return"),
                ("ripple", "qeaf_vf_draw_ripple", "include/qeaf_visual_feedback.h",
                 "Clipped ink wave"),
                ("highlight", "qeaf_vf_highlight_alpha", "include/qeaf_visual_feedback.h",
                 "Overlay dim while held"),
                ("morph", "qeaf_vf_morph", "include/qeaf_visual_feedback.h",
                 "Colour/icon morph on toggle"),
                ("elevation", "qeaf_vf_elevation", "include/qeaf_visual_feedback.h",
                 "Shadow shift while pressed"),
                ("paint", "qeaf_vf_paint", "include/qeaf_visual_feedback.h",
                 "Composite paint of all effects"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/VISUAL_FEEDBACK.md",),
        ),
        spec(
            "haptic",
            "QEAF haptic and audio feedback",
            "Non-visual touch feedback: haptic pattern catalog (tick, light, "
            "heavy, toggle, two-pulse, long-press, success, error) with motor "
            "envelope, optional quiet UI click samples, user-settings gating, "
            "reduce-feedback policy and a per-channel cooldown.",
            ["qeaf_haptic.h"],
            [
                ("patterns", "qeaf_haptic_pattern", "include/qeaf_haptic.h",
                 "Haptic and click pattern catalog"),
                ("envelope", "qeaf_haptic_envelope", "include/qeaf_haptic.h",
                 "Motor drive envelope"),
                ("play", "qeaf_feedback_play", "include/qeaf_haptic.h",
                 "Settings gating and cooldown"),
                ("press", "qeaf_feedback_press", "include/qeaf_haptic.h",
                 "ACTION_DOWN, toggle, long-press, success and error cues"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/HAPTIC_AUDIO.md",),
        ),
        spec(
            "download-pill",
            "QEAF floating download notification",
            "Overlay pill/toast for download progress: job queue, collapsed and "
            "expanded shapes, eased progress with a 16 ms repaint cadence, "
            "auto-hide, touch expand/cancel/swipe and a bounded ABI v6 renderer.",
            ["qeaf_download_pill.h"],
            [
                ("job", "qeaf_dp_update_job", "include/qeaf_download_pill.h",
                 "Queue, done/total, speed and states"),
                ("cadence", "qeaf_dp_tick", "include/qeaf_download_pill.h",
                 "Eased progress and redraw decision"),
                ("touch", "qeaf_dp_touch_up", "include/qeaf_download_pill.h",
                 "Expand, cancel and swipe dismiss"),
                ("draw", "qeaf_dp_draw", "include/qeaf_download_pill.h",
                 "Pill renderer and dirty rect"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/DOWNLOAD_PILL.md",),
        ),
        spec(
            "moments",
            "QEAF UI Moments animation engine",
            "Integer animation engine for UI micro-interactions: eight easing "
            "curves, a fixed-point spring, looping/ping-pong tween timelines, "
            "stagger delays and the 36-preset UI Moments catalogue, with the "
            "Rust no_std reference implementation.",
            ["qeaf_moments.h"],
            [
                ("ease", "qeaf_moment_ease", "include/qeaf_moments.h",
                 "Integer easing curves"),
                ("spring", "qeaf_moment_spring_step", "include/qeaf_moments.h",
                 "Fixed-point spring integrator"),
                ("tween", "qeaf_moment_tween_step", "include/qeaf_moments.h",
                 "Loop/ping-pong timeline and stagger"),
                ("presets", "qeaf_moment_preset", "include/qeaf_moments.h",
                 "36 UI Moments presets and phase"),
            ],
            extra_copy=[
                ("src/moments.rs", ROOT / "libs" / "moments" / "rust" / "moments.rs"),
            ],
            docs=("docs/MOMENTS.md",),
        ),
        spec(
            "motion",
            "QEAF motion graphics",
            "Keyframe tracks with interpolation, easing and cubic Bezier, "
            "transform clips, transition parameter generators, text reveal, "
            "speed-ramp time, motion-tracking paths, camera shake, Ken Burns "
            "and honest frame-blend weights. ABI v9 has no GPU shader call, so "
            "VFX are parameters, not pixels.",
            ["qeaf_motion.h"],
            [
                ("keyframe", "qeaf_motion_track_sample", "include/qeaf_motion.h",
                 "Keyframe track interpolation"),
                ("easing", "qeaf_motion_bezier", "include/qeaf_motion.h",
                 "Easing and cubic Bezier"),
                ("clip", "qeaf_motion_clip_sample", "include/qeaf_motion.h",
                 "Transform clip sampling"),
                ("transition", "qeaf_motion_transition_sample",
                 "include/qeaf_motion.h", "Transition parameters"),
                ("text", "qeaf_motion_typewriter", "include/qeaf_motion.h",
                 "Typewriter, char stagger, karaoke"),
                ("time", "qeaf_motion_time_step", "include/qeaf_motion.h",
                 "Speed ramp, reverse, freeze"),
                ("tracking", "qeaf_motion_path_sample", "include/qeaf_motion.h",
                 "Motion tracking path and smoothing"),
                ("vfx", "qeaf_motion_shake", "include/qeaf_motion.h",
                 "Camera shake, Ken Burns, frame blend"),
            ],
            docs=("docs/MOTION_GRAPHICS.md",),
        ),
        spec(
            "responsive",
            "QEAF responsive layout metrics",
            "One LayoutMetrics from output pixels, physical DPI, rotation "
            "transform, safe-area insets, orientation, window class and input "
            "kind; adaptive breakpoints and grid, centred content column, "
            "modal width, bottom-bar/rail navigation policy, IME visibility, "
            "state-preserving reflow diff, and a VSync / touch-latency / "
            "queue-throttle frame model, with a Rust no_std port.",
            ["qeaf_responsive.h"],
            [
                ("metrics", "qeaf_resp_update", "include/qeaf_responsive.h",
                 "DPI, transform, insets, classes and IME flag"),
                ("breakpoint", "qeaf_resp_window_class", "include/qeaf_responsive.h",
                 "Compact/medium/expanded and short/tall"),
                ("grid", "qeaf_resp_grid", "include/qeaf_responsive.h",
                 "Adaptive columns and cell layout"),
                ("layout", "qeaf_resp_content_rect", "include/qeaf_responsive.h",
                 "Centred content column, gutter and modal rect"),
                ("navigation", "qeaf_resp_nav_mode", "include/qeaf_responsive.h",
                 "Bottom-bar vs rail policy and dimensions"),
                ("reflow", "qeaf_resp_reflow", "include/qeaf_responsive.h",
                 "Change bits with preserved state"),
                ("input", "qeaf_resp_touch_target_dp", "include/qeaf_responsive.h",
                 "Touch target and hit slop per input"),
                ("pacing", "qeaf_resp_frame_latency", "include/qeaf_responsive.h",
                 "VSync deadline, touch latency, throttle"),
                ("issues", "qeaf_resp_issue", "include/qeaf_responsive.h",
                 "Known OS integration issues"),
            ],
            docs=("docs/RESPONSIVE.md",),
            extra_copy=[
                ("src/responsive.rs",
                 ROOT / "libs" / "responsive" / "rust" / "responsive.rs"),
            ],
        ),
        spec(
            "date-picker",
            "QEAF select-date dialog",
            "Material-style calendar dialog: date maths, 6x7 month grid, month "
            "dropdown, focused/selected/today states, prev/next, edit, "
            "Cancel/OK, hit-testing and two themes, drawn with the outline "
            "Inter font from qeaf_fonts.h.",
            ["qeaf_date_picker.h"],
            [
                ("date", "qeaf_date_weekday", "include/qeaf_date_picker.h",
                 "Leap year, month length and weekday"),
                ("grid", "qeaf_cal_day_at", "include/qeaf_date_picker.h",
                 "6x7 calendar grid"),
                ("hit", "qeaf_cal_hit_test", "include/qeaf_date_picker.h",
                 "Day, month, prev/next, edit and footer hit-test"),
                ("touch", "qeaf_cal_touch", "include/qeaf_date_picker.h",
                 "Press/release actions"),
                ("draw", "qeaf_cal_draw", "include/qeaf_date_picker.h",
                 "Outline-font dialog renderer and month menu"),
                ("ime", "qeaf_cal_edit_begin", "include/qeaf_date_picker.h",
                 "System keyboard edit flow"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.fonts",
                  "org.vqeafengine.os-services"),
            docs=("docs/DATE_PICKER.md",),
        ),
        spec(
            "time-picker",
            "QEAF select-time dialog",
            "Material-style time dialog with two presentations: a 12-hour clock "
            "dial (hand, bubble, hour/minute boxes, AM/PM) and a wheel with "
            "hour/minute columns, drag-to-snap, AM/PM and a dial/keyboard "
            "toggle. Outline Inter text from qeaf_fonts.h.",
            ["qeaf_time_picker.h"],
            [
                ("time", "qeaf_time_normalize", "include/qeaf_time_picker.h",
                 "Time normalisation and 12-hour conversion"),
                ("dial", "qeaf_tp_unit", "include/qeaf_time_picker.h",
                 "Circle points and hand index"),
                ("hit", "qeaf_tp_hit_test", "include/qeaf_time_picker.h",
                 "Boxes, AM/PM, dial number, wheel rows, footer"),
                ("touch", "qeaf_tp_touch", "include/qeaf_time_picker.h",
                 "Press/release and wheel drag actions"),
                ("draw", "qeaf_tp_draw", "include/qeaf_time_picker.h",
                 "Dial and wheel renderers"),
                ("ime", "qeaf_tp_edit_begin", "include/qeaf_time_picker.h",
                 "System keyboard edit flow"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.fonts",
                  "org.vqeafengine.os-services"),
            docs=("docs/TIME_PICKER.md",),
        ),
        spec(
            "menu",
            "QEAF menus",
            "Select field with a floating label, popup/context menu with "
            "highlight, check, separator, disabled rows and submenu arrows, "
            "icon callback, keyboard navigation and two themes. Outline Inter "
            "text from qeaf_fonts.h.",
            ["qeaf_menu.h"],
            [
                ("select", "qeaf_select_draw", "include/qeaf_menu.h",
                 "Outlined select field with floating label"),
                ("item", "qeaf_menu_add", "include/qeaf_menu.h",
                 "Menu items and flags"),
                ("layout", "qeaf_menu_layout", "include/qeaf_menu.h",
                 "Panel placement, flip, clamp and scrolling"),
                ("hit", "qeaf_menu_hit", "include/qeaf_menu.h",
                 "Row hit-testing"),
                ("input", "qeaf_menu_touch", "include/qeaf_menu.h",
                 "Touch and keyboard actions"),
                ("draw", "qeaf_menu_draw", "include/qeaf_menu.h",
                 "Popup/context menu renderer with icon callback"),
            ],
            deps=("org.vqeafengine.qeaf", "org.vqeafengine.fonts"),
            docs=("docs/MENUS.md",),
        ),
        spec(
            "anti-aliasing",
            "QEAF anti-aliased 2D canvas",
            "Offscreen RGB565 canvas with analytic coverage for discs and "
            "rounded rectangles, Wu lines and a single-blit present; pairs "
            "with the 2x2 coverage rasteriser in qeaf_game3d.h.",
            ["qeaf_aa.h"],
            [
                ("canvas", "qeaf_aa_canvas", "include/qeaf_aa.h",
                 "Canvas and clear"),
                ("coverage", "qeaf_aa_coverage", "include/qeaf_aa.h",
                 "Coverage from a signed distance"),
                ("disc", "qeaf_aa_disc", "include/qeaf_aa.h",
                 "Anti-aliased disc"),
                ("rect", "qeaf_aa_round_rect", "include/qeaf_aa.h",
                 "Anti-aliased rounded rectangle"),
                ("line", "qeaf_aa_line", "include/qeaf_aa.h", "Wu line"),
                ("blit", "qeaf_aa_blit", "include/qeaf_aa.h",
                 "Present with one ABI blit"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/AA_GRAPHICS.md",),
        ),
        spec(
            "shore-ui",
            "QEAF ShoreUI model core",
            "Portable core of ShoreUI (MIT): tide model, normalized timeline, "
            "sensor feed with gaps and duplicates, light dimmer outputs, "
            "numeric keypad, responsive layout policy and the RGB565 palette, "
            "with the Rust no_std reference.",
            ["qeaf_shore.h"],
            [
                ("tide", "qeaf_shore_tide", "include/qeaf_shore.h",
                 "Twice-daily tide and next high/low"),
                ("timeline", "qeaf_shore_timeline_seek", "include/qeaf_shore.h",
                 "Normalized samples and cursor"),
                ("feed", "qeaf_shore_feed_push", "include/qeaf_shore.h",
                 "Sensor sequence, gaps and duplicates"),
                ("light", "qeaf_shore_light_warm", "include/qeaf_shore.h",
                 "Brightness/temperature warm+cool output"),
                ("keypad", "qeaf_shore_keypad_commit", "include/qeaf_shore.h",
                 "Numeric entry with range and step"),
                ("layout", "qeaf_shore_layout", "include/qeaf_shore.h",
                 "Responsive split/stack/compact policy"),
                ("palette", "qeaf_shore_theme", "include/qeaf_shore.h",
                 "RGB565 luma, contrast and themes"),
            ],
            extra_copy=[
                ("src/shore_ui.rs",
                 ROOT / "libs" / "shore-ui" / "rust" / "shore_ui.rs"),
            ],
            docs=("docs/SHORE_UI.md",),
        ),
        spec(
            "fps",
            "QEAF frame-time metrics",
            "Rolling frame-time window with min/average/max, p50/p95/p99, "
            "worst frame, jank over a budget, lifetime average, FPS in Q16 "
            "and a pass/fail helper for performance tests.",
            ["qeaf_fps.h"],
            [
                ("sample", "qeaf_fps_sample", "include/qeaf_fps.h",
                 "Record a frame duration"),
                ("push", "qeaf_fps_push", "include/qeaf_fps.h",
                 "Record from a monotonic timestamp"),
                ("stats", "qeaf_fps_avg_ms", "include/qeaf_fps.h",
                 "Min/average/max over the window"),
                ("percentile", "qeaf_fps_percentile", "include/qeaf_fps.h",
                 "p50/p95/p99"),
                ("budget", "qeaf_fps_pass", "include/qeaf_fps.h",
                 "Pass/fail against average and p99 limits"),
                ("format", "qeaf_fps_format", "include/qeaf_fps.h",
                 "HUD string"),
            ],
            docs=("docs/FPS.md",),
        ),
        spec(
            "sfx",
            "QEAF game SFX synthesis",
            "Fixed-point game sound effects ported from Kawaiiak's "
            "sfxEngine: square/saw/triangle/sine/noise oscillators, glide, "
            "envelope, one-pole filter, DC block, soft limiter, layered "
            "mixer, normalization, preset voices and PCM16 WAV output. "
            "ABI v9 has no audio sink, so this renders samples.",
            ["qeaf_sfx.h"],
            [
                ("osc", "qeaf_sfx_osc", "include/qeaf_sfx.h",
                 "Oscillators and seeded noise"),
                ("filter", "qeaf_sfx_cutoff_q16", "include/qeaf_sfx.h",
                 "One-pole cutoff coefficient"),
                ("envelope", "qeaf_sfx_state_init", "include/qeaf_sfx.h",
                 "Envelope, glide and layer state"),
                ("render", "qeaf_sfx_render", "include/qeaf_sfx.h",
                 "Layer mix, normalize and limiter"),
                ("presets", "qeaf_sfx_preset", "include/qeaf_sfx.h",
                 "Eight built-in game SFX"),
                ("wav", "qeaf_sfx_wav", "include/qeaf_sfx.h",
                 "PCM16 mono WAV"),
            ],
            extra_copy=[
                ("src/sfx.rs", ROOT / "libs" / "sfx" / "rust" / "sfx.rs"),
            ],
            docs=("docs/SFX.md",),
        ),
        spec(
            "json",
            "QEAF JSON",
            "Header-only JSON parser and writer helpers: a DOM parsed into a "
            "caller-provided node pool (no malloc, no float), span strings "
            "with \\u decoding, and a bounded writer.",
            ["qeaf_json.h"],
            [
                ("parse", "qeaf_json_parse", "include/qeaf_json.h",
                 "DOM parser into a caller-provided node pool"),
                ("read", "qeaf_json_*", "include/qeaf_json.h",
                 "Lookup, iteration and string/number decoding"),
                ("write", "qeaf_json_write_*", "include/qeaf_json.h",
                 "Escaping and bounded writer helpers"),
            ],
            src_dir=ROOT / "libs" / "qeafjson" / "include",
            docs=("docs/JSON.md",),
            doc_sources={"docs/JSON.md": "libs/qeafjson/docs/JSON.md"},
        ),
        spec(
            "volume",
            "QEAF volume HUD",
            "System volume model and on-canvas HUD ported from LinuxViolet "
            "(nova-ui nv_volume_* and volume-set): media/call/alarm streams, "
            "volume keys, mute and do-not-disturb, persisted /opt/state keys, "
            "with host and renderer hooks and the Rust reference "
            "implementation.",
            ["qeaf_volume.h"],
            [
                ("state", "qeaf_vol_init", "include/qeaf_volume.h",
                 "Init with host hooks, persisted state and clock"),
                ("levels", "qeaf_vol_level", "include/qeaf_volume.h",
                 "Stream levels, step, mute and do-not-disturb"),
                ("keys", "qeaf_vol_key", "include/qeaf_volume.h",
                 "Volume keys 114/115 with 400 ms/80 ms hold repeat"),
                ("touch", "qeaf_vol_tap", "include/qeaf_volume.h",
                 "Tap, drag and drop on the collapsed/expanded HUD"),
                ("draw", "qeaf_vol_draw", "include/qeaf_volume.h",
                 "RGB565 HUD painting through the renderer vtable"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/VOLUME.md",),
            extra_copy=[
                ("src/volume.rs",
                 ROOT / "libs" / "volume" / "rust" / "volume.rs"),
            ],
        ),
        spec(
            "fonts",
            "QEAF Google Fonts",
            "Fifteen Google Fonts families (the original Google Sans Flex, "
            "Roboto, Ubuntu, Kanit, Prompt and Bitcount Single; Montserrat, "
            "TikTok Sans, Noto Sans Cuneiform; and curated Vietnamese families "
            "Be Vietnam Pro, Inter, Open Sans, Noto Sans, Oswald, "
            "Playfair Display) in "
            "Regular/SemiBold/Bold with one "
            "cap-height-synchronized size scale (Ubuntu default, Roboto "
            "fallback), a built-in outline/dot-grid rasterizer over RGB565 "
            "blit_pixels, Cuneiform coverage and the Rust no_std "
            "implementation.",
            ["qeaf_fonts.h"],
            [
                ("families", "qeaf_fonts_family_count", "include/qeaf_fonts.h",
                 "Family catalog: count, id, label, lookup, weight names"),
                ("style", "qeaf_fonts_style", "include/qeaf_fonts.h",
                 "Style, cap-height normalized scale and font-scale helper"),
                ("measure", "qeaf_fonts_measure", "include/qeaf_fonts.h",
                 "Advance width, line metrics, glyph advance and coverage"),
                ("draw", "qeaf_fonts_draw_text", "include/qeaf_fonts.h",
                 "Anti-aliased text drawing over blit_pixels"),
            ],
            deps=("org.vqeafengine.qeaf",),
            docs=("docs/FONTS_LIBRARY.md",),
            extra_copy=[
                ("src/fonts.rs",
                 ROOT / "libs" / "fonts" / "rust" / "fonts.rs"),
            ],
        ),
    ]
    return specs


# ---------------------------------------------------------------------------
# pack
# ---------------------------------------------------------------------------

def build_layer(layer, zig):
    objdir = BUILD_DIR / layer["key"]
    objdir.mkdir(parents=True, exist_ok=True)
    includes = ["-I", str(LIBS_DIR / "include"),
                "-I", str(LIBS_DIR / "engine"),
                "-I", str(LIBS_DIR)]
    objs = []
    for src in layer["sources"]:
        source = LIBS_DIR / src
        if not source.is_file():
            fail("layer %s: missing source %s" % (layer["key"], source))
        obj = objdir / (Path(src).stem + ".o")
        run([zig, "cc", "-target", TARGET] + LAYER_CFLAGS + includes
            + ["-c", str(source), "-o", str(obj)])
        objs.append(obj)
    archive = BUILD_DIR / layer["lib"]
    if archive.exists():
        archive.unlink()
    run([zig, "ar", "rcs", str(archive)] + [str(o) for o in objs])
    return archive


def layer_manifest(layer, version):
    return {
        "format": FORMAT_NAME,
        "format_version": FORMAT_VERSION,
        "id": layer["id"],
        "name": layer["name"],
        "version": version,
        "kind": layer["kind"],
        "description": layer["description"],
        "architecture": [ARCH],
        "target": TARGET,
        "dependencies": [{"id": d, "version": "=" + version} for d in layer["deps"]],
        "components": [
            {"name": n, "symbol": s, "header": h, "summary": d}
            for (n, s, h, d) in layer["components"]
        ],
        "include_dirs": ["include"],
        "headers": list(layer["headers"]),
        "libs": [{
            "group": layer["key"],
            "path": "lib/" + layer["lib"],
            "type": "static",
            "system": list(layer["system"]),
        }],
        "assets": [dict(a) for a in layer["assets"]],
        "docs": list(layer["docs"]),
        "examples": list(layer["examples"]),
    }


def layer_entries(layer, version, archive):
    entries = {}
    for dst, src in layer["copy"]:
        full = LIBS_DIR / src
        if not full.is_file():
            fail("layer %s: missing vendored file %s" % (layer["key"], src))
        entries[dst] = read_bytes(full)
    entries["lib/" + layer["lib"]] = read_bytes(archive)
    return finalize_entries(entries, layer_manifest(layer, version))


def header_manifest(spec, version):
    return {
        "format": FORMAT_NAME,
        "format_version": FORMAT_VERSION,
        "id": spec["id"],
        "name": spec["name"],
        "version": version,
        "kind": spec["kind"],
        "description": spec["description"],
        "architecture": [ARCH, "arm64"],
        "target": "any",
        "dependencies": [{"id": d, "version": "=" + version}
                         for d in spec["deps"]],
        "components": [
            {"name": n, "symbol": s, "header": h, "summary": d}
            for (n, s, h, d) in spec["components"]
        ],
        "include_dirs": ["include"],
        "headers": list(spec["headers"]),
        "libs": [],
        "assets": [],
        "docs": list(spec["docs"]),
        "examples": [],
    }


def header_entries(spec, version):
    entries = {}
    for dst, src in spec["copy"]:
        if not Path(src).is_file():
            fail("package %s: missing %s" % (spec["key"], src))
        entries[dst] = read_bytes(src)
    for doc in spec["docs"]:
        source = spec.get("doc_sources", {}).get(doc, doc)
        full = ROOT / source
        if not full.is_file():
            fail("package %s: missing doc %s" % (spec["key"], source))
        entries[doc] = read_bytes(full)
    return finalize_entries(entries, header_manifest(spec, version))


def bundle_entries(vqg_ver, layers, specs, sdk_version, external=()):
    entries = {}
    entries["README.md"] = read_bytes(ROOT / "README.md")
    docs = ["docs/VQE.md", "docs/VQGRAPHIES.md"]
    for doc in docs:
        entries[doc] = read_bytes(ROOT / doc)
    entries["examples/smoke.c"] = read_bytes(ROOT / "sdk" / "tools" / "vqe_smoke.c")

    members = []
    deps = []
    all_pkgs = [(layer["file"], layer["id"], vqg_ver) for layer in layers]
    all_pkgs += [(spec["file"], spec["id"], sdk_version) for spec in specs]
    for pkg_path, manifest in external:
        if manifest["kind"] != "bundle":
            all_pkgs.append((pkg_path.name, manifest["id"], manifest["version"]))
    for filename, pid, version in all_pkgs:
        path = "payload/" + filename
        entries[path] = read_bytes(DIST_DIR / filename)
        members.append({"id": pid, "version": version, "path": path})
        deps.append({"id": pid, "version": "=" + version})

    manifest = {
        "format": FORMAT_NAME,
        "format_version": FORMAT_VERSION,
        "id": "org.vqeafengine",
        "name": "VQEAFEngine libraries",
        "version": sdk_version,
        "kind": "bundle",
        "description": "Every VQEAFEngine library as one bundle: the five "
                       "VQGraphies layers (engine, vqg, qeaf, amber, vqeabi) and "
                       "the QEAF framework header libraries.",
        "architecture": [ARCH],
        "target": TARGET,
        "dependencies": deps,
        "members": members,
        "components": [],
        "include_dirs": [],
        "headers": [],
        "libs": [],
        "assets": [],
        "docs": docs,
        "examples": ["examples/smoke.c"],
    }
    return finalize_entries(entries, manifest)


# ---------------------------------------------------------------------------
# container: manifest, checksums, zip
# ---------------------------------------------------------------------------

def finalize_entries(entries, manifest):
    out = dict(entries)
    out[MANIFEST_NAME] = (json.dumps(manifest, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    sums = []
    for name in sorted(out):
        sums.append(f"{hashlib.sha256(out[name]).hexdigest()}  {name}")
    out[CHECKSUMS_NAME] = ("\n".join(sums) + "\n").encode("utf-8")
    return out


def write_vqe(path, entries):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    order = [MANIFEST_NAME]
    order += sorted(k for k in entries if k not in (MANIFEST_NAME, CHECKSUMS_NAME))
    order += [CHECKSUMS_NAME]
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for name in order:
            info = zipfile.ZipInfo(name, date_time=ZIP_DATE)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.create_system = 3
            info.external_attr = (0o100644 & 0xFFFF) << 16
            z.writestr(info, entries[name])


def check_entry_name(name, label):
    if name.startswith("/") or "\\" in name or ":" in name:
        fail(f"{label}: unsafe entry name {name!r}")
    if any(p in ("", ".", "..") for p in name.split("/")):
        fail(f"{label}: unsafe entry name {name!r}")


def read_zip_bytes(data, label):
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
    except zipfile.BadZipFile as e:
        fail(f"{label}: not a zip/.vqe archive ({e})")
    with z:
        bad = z.testzip()
        if bad is not None:
            fail(f"{label}: corrupt entry {bad!r}")
        names = z.namelist()
        if len(set(names)) != len(names):
            fail(f"{label}: duplicate zip entries")
        entries = {}
        for n in names:
            if n.endswith("/"):
                continue
            check_entry_name(n, label)
            entries[n] = z.read(n)
        return entries


def read_zip_file(path, label=None):
    label = label or os.path.basename(str(path))
    if not Path(path).is_file():
        fail(f"no such package: {path}")
    return read_zip_bytes(read_bytes(path), label)


def parse_checksums(data, label):
    out = {}
    for i, line in enumerate(data.decode("utf-8").splitlines(), 1):
        if not line.strip():
            continue
        m = CHECKSUM_RE.match(line)
        if not m:
            fail(f"{label}: {CHECKSUMS_NAME}:{i}: malformed line")
        if m.group(2) in out:
            fail(f"{label}: {CHECKSUMS_NAME}: duplicate entry {m.group(2)}")
        out[m.group(2)] = m.group(1)
    return out


def verify_package(entries, label):
    """Validate a .vqe (manifest, checksums, declared paths). Returns manifest."""
    if MANIFEST_NAME not in entries:
        fail(f"{label}: missing {MANIFEST_NAME}")
    if CHECKSUMS_NAME not in entries:
        fail(f"{label}: missing {CHECKSUMS_NAME}")

    sums = parse_checksums(entries[CHECKSUMS_NAME], label)
    files = set(entries) - {CHECKSUMS_NAME}
    missing = sorted(set(sums) - files)
    extra = sorted(files - set(sums))
    if missing:
        fail(f"{label}: {CHECKSUMS_NAME} lists missing entries: {', '.join(missing)}")
    if extra:
        fail(f"{label}: entries not covered by {CHECKSUMS_NAME}: {', '.join(extra)}")
    for name in sorted(files):
        if hashlib.sha256(entries[name]).hexdigest() != sums[name]:
            fail(f"{label}: checksum mismatch: {name}")

    try:
        manifest = json.loads(entries[MANIFEST_NAME].decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as e:
        fail(f"{label}: {MANIFEST_NAME} is not valid JSON ({e})")
    if not isinstance(manifest, dict):
        fail(f"{label}: {MANIFEST_NAME} must be a JSON object")

    required = ("format", "format_version", "id", "name", "version", "kind",
                "description", "architecture", "target", "dependencies",
                "components", "include_dirs", "headers", "libs", "assets",
                "docs", "examples")
    for key in required:
        if key not in manifest:
            fail(f"{label}: manifest misses '{key}'")
    if manifest["format"] != FORMAT_NAME:
        fail(f"{label}: manifest format must be {FORMAT_NAME!r}")
    if manifest["format_version"] != FORMAT_VERSION or isinstance(manifest["format_version"], bool):
        fail(f"{label}: manifest format_version must be {FORMAT_VERSION}")
    if not isinstance(manifest["id"], str) or not ID_RE.match(manifest["id"]):
        fail(f"{label}: manifest id {manifest['id']!r} is not a reverse-DNS id")
    for key in ("name", "description", "target"):
        if not isinstance(manifest[key], str) or not manifest[key].strip():
            fail(f"{label}: manifest '{key}' must be a non-empty string")
    if not isinstance(manifest["version"], str) or not VERSION_RE.match(manifest["version"]):
        fail(f"{label}: manifest version {manifest['version']!r} is not X.Y.Z")
    kind = manifest["kind"]
    if kind not in KINDS:
        fail(f"{label}: manifest kind must be one of {', '.join(KINDS)}")
    if (not isinstance(manifest["architecture"], list) or not manifest["architecture"]
            or not all(isinstance(a, str) and a for a in manifest["architecture"])):
        fail(f"{label}: manifest architecture must be a non-empty string list")

    def need(path, what):
        if not isinstance(path, str) or path not in entries:
            fail(f"{label}: manifest {what} refers to missing entry {path!r}")

    def str_list(key):
        val = manifest[key]
        if not isinstance(val, list) or not all(isinstance(x, str) for x in val):
            fail(f"{label}: manifest '{key}' must be a string list")
        return val

    deps = manifest["dependencies"]
    if not isinstance(deps, list):
        fail(f"{label}: manifest 'dependencies' must be a list")
    seen_deps = set()
    for dep in deps:
        if not isinstance(dep, dict) or "id" not in dep or "version" not in dep:
            fail(f"{label}: dependency entries need 'id' and 'version'")
        if not isinstance(dep["id"], str) or not ID_RE.match(dep["id"]):
            fail(f"{label}: dependency id {dep['id']!r} is not a reverse-DNS id")
        if not isinstance(dep["version"], str) or not CONSTRAINT_RE.match(dep["version"]):
            fail(f"{label}: dependency {dep['id']} has bad version constraint {dep['version']!r}")
        if dep["id"] in seen_deps:
            fail(f"{label}: duplicate dependency {dep['id']}")
        seen_deps.add(dep["id"])

    for key in ("docs", "examples"):
        for p in str_list(key):
            need(p, key[:-1])

    for inc in str_list("include_dirs"):
        prefix = inc.rstrip("/") + "/"
        if inc in ("", ".", "/") or not any(n.startswith(prefix) for n in entries):
            fail(f"{label}: include_dir {inc!r} holds no entries")

    components = manifest["components"]
    if not isinstance(components, list):
        fail(f"{label}: manifest 'components' must be a list")
    seen_comp = set()
    for comp in components:
        if not isinstance(comp, dict):
            fail(f"{label}: component entries must be objects")
        for field in ("name", "symbol", "header", "summary"):
            if not isinstance(comp.get(field), str) or not comp[field].strip():
                fail(f"{label}: component entry misses '{field}'")
        if comp["name"] in seen_comp:
            fail(f"{label}: duplicate component {comp['name']}")
        seen_comp.add(comp["name"])
        need(comp["header"], f"component {comp['name']} header")

    for h in str_list("headers"):
        need(h, "header")

    libs = manifest["libs"]
    if not isinstance(libs, list):
        fail(f"{label}: manifest 'libs' must be a list")
    for lib in libs:
        if not isinstance(lib, dict):
            fail(f"{label}: lib entries must be objects")
        for field in ("group", "path", "type"):
            if not isinstance(lib.get(field), str) or not lib[field]:
                fail(f"{label}: lib entry misses '{field}'")
        if lib["type"] != "static":
            fail(f"{label}: lib {lib['path']}: unsupported type {lib['type']!r} (only 'static')")
        need(lib["path"], "lib")
        sysflags = lib.get("system", [])
        if not isinstance(sysflags, list) or not all(isinstance(f, str) for f in sysflags):
            fail(f"{label}: lib {lib['path']}: 'system' must be a string list")

    assets = manifest["assets"]
    if not isinstance(assets, list):
        fail(f"{label}: manifest 'assets' must be a list")
    for asset in assets:
        if not isinstance(asset, dict):
            fail(f"{label}: asset entries must be objects")
        for field in ("path", "role", "install"):
            if not isinstance(asset.get(field), str) or not asset[field]:
                fail(f"{label}: asset entry misses '{field}'")
        need(asset["path"], "asset")
        inst = asset["install"]
        if inst.startswith("/") or "\\" in inst or ":" in inst or \
                any(p in ("", ".", "..") for p in inst.split("/")):
            fail(f"{label}: asset install path {inst!r} is unsafe")

    if kind == "bundle":
        if components or libs or manifest["headers"]:
            fail(f"{label}: a bundle carries members, not components, headers or libs")
        members = manifest.get("members")
        if not isinstance(members, list) or not members:
            fail(f"{label}: a bundle needs a non-empty 'members' list")
        seen_mem = set()
        for mem in members:
            if not isinstance(mem, dict):
                fail(f"{label}: member entries must be objects")
            for field in ("id", "version", "path"):
                if not isinstance(mem.get(field), str) or not mem[field]:
                    fail(f"{label}: member entry misses '{field}'")
            if mem["id"] in seen_mem:
                fail(f"{label}: duplicate member {mem['id']}")
            seen_mem.add(mem["id"])
            need(mem["path"], "member")
            child_label = f"{label} -> {mem['path']}"
            child = verify_package(read_zip_bytes(entries[mem["path"]], child_label), child_label)
            if child["id"] != mem["id"] or child["version"] != mem["version"]:
                fail(f"{label}: member {mem['path']} is {child['id']} {child['version']}, "
                     f"manifest says {mem['id']} {mem['version']}")
            if child["kind"] == "bundle":
                fail(f"{label}: member {mem['path']} is a nested bundle")
    else:
        if manifest.get("members"):
            fail(f"{label}: only bundles may declare 'members'")
        if not manifest["headers"]:
            fail(f"{label}: a {kind} package needs at least one header")
        if kind == "header":
            if libs:
                fail(f"{label}: a header package carries no libs")
        elif not libs:
            fail(f"{label}: a {kind} package needs at least one lib")

    return manifest


def verify_file(path):
    entries = read_zip_file(path)
    manifest = verify_package(entries, os.path.basename(str(path)))
    return entries, manifest


# ---------------------------------------------------------------------------
# consumer side: extract + resolve
# ---------------------------------------------------------------------------

class Package:
    def __init__(self, entries, label):
        self.entries = entries
        self.label = label
        verify_package(entries, label)
        self.manifest = json.loads(entries[MANIFEST_NAME].decode("utf-8"))

    @property
    def id(self):
        return self.manifest["id"]

    @property
    def version(self):
        return self.manifest["version"]


def ensure_empty_target(out_dir):
    out_abs = os.path.abspath(out_dir)
    if os.path.exists(out_abs):
        if not os.path.isdir(out_abs):
            fail(f"{out_dir} exists and is not a directory")
        if os.listdir(out_abs):
            fail(f"{out_dir} exists and is not empty")
    os.makedirs(out_abs, exist_ok=True)
    return out_abs


def extract_package(pkg_path, out_dir):
    entries, manifest = verify_file(pkg_path)
    out_abs = ensure_empty_target(out_dir)
    for name in sorted(entries):
        dest = os.path.join(out_abs, *name.split("/"))
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as f:
            f.write(entries[name])
    return manifest


def resolve(pkg_path, out_dir, repo_dir=None):
    """Unpack a package plus transitive dependencies into one consumer tree.

    Returns the lock metadata (also written to <out>/vqe-resolve.json):
    packages in link order (dependents first), libs, system flags, assets.
    """
    index = {}

    def register(pkg):
        if pkg.id in index:
            if index[pkg.id].entries != pkg.entries:
                fail(f"resolve: two different packages claim id {pkg.id}")
            return
        index[pkg.id] = pkg
        for mem in pkg.manifest.get("members", []):
            data = pkg.entries[mem["path"]]
            child = Package(read_zip_bytes(data, f"{pkg.label} -> {mem['path']}"), mem["path"])
            register(child)

    root_abs = os.path.abspath(pkg_path)
    root_pkg = Package(read_zip_file(pkg_path), os.path.basename(pkg_path))
    register(root_pkg)

    repo = os.path.abspath(repo_dir) if repo_dir else os.path.dirname(root_abs)

    def lookup(pid):
        if pid in index:
            return index[pid]
        if os.path.isdir(repo):
            for fn in sorted(os.listdir(repo)):
                if not fn.endswith(".vqe"):
                    continue
                full = os.path.join(repo, fn)
                if os.path.abspath(full) == root_abs:
                    continue
                try:
                    with zipfile.ZipFile(full) as z:
                        m = json.loads(z.read(MANIFEST_NAME).decode("utf-8"))
                except Exception:
                    continue
                if isinstance(m, dict) and m.get("id") == pid:
                    register(Package(read_zip_file(full, fn), fn))
                    return index[pid]
        fail(f"missing dependency: {pid} (not bundled with {root_pkg.id} "
             f"and no .vqe in {repo} provides it)")

    order = []
    seen = set()

    def visit(pid, constraint=None):
        pkg = index.get(pid) or lookup(pid)
        if constraint and not satisfies(pkg.version, constraint):
            fail(f"{root_pkg.id} needs {pid} {constraint}, found {pkg.version}")
        if pid in seen:
            return
        seen.add(pid)
        for dep in pkg.manifest["dependencies"]:
            dp = index.get(dep["id"]) or lookup(dep["id"])
            if not satisfies(dp.version, dep["version"]):
                fail(f"{pid} needs {dep['id']} {dep['version']}, found {dp.version}")
            visit(dep["id"])
        order.append(pid)

    visit(root_pkg.id)
    link_all = list(reversed(order))          # dependents first: link order
    packages = [pid for pid in link_all if index[pid].manifest["kind"] != "bundle"]

    out_abs = ensure_empty_target(out_dir)
    written = {}
    installed_assets = []

    def put(dest, data, source):
        if dest in written:
            if written[dest][0] != data:
                fail(f"resolve: conflict at {dest}: {written[dest][1]} vs {source}")
            return
        written[dest] = (data, source)

    for pid in order:
        pkg = index[pid]
        asset_map = {a["path"]: a["install"] for a in pkg.manifest["assets"]}
        for name, data in pkg.entries.items():
            if name in (MANIFEST_NAME, CHECKSUMS_NAME):
                continue
            if name.startswith("payload/"):
                continue                       # bundle members are already packages
            dest = asset_map.get(name, name)
            put(dest, data, f"{pid}:{name}")
            if name in asset_map:
                installed_assets.append(dest)

    for dest in sorted(written):
        full = os.path.join(out_abs, *dest.split("/"))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, "wb") as f:
            f.write(written[dest][0])

    include_dirs = []
    for pid in packages:
        for inc in index[pid].manifest["include_dirs"]:
            if inc not in include_dirs:
                include_dirs.append(inc)
    libs = []
    system = []
    for pid in packages:
        for lib in index[pid].manifest["libs"]:
            libs.append(lib["path"])
            for flag in lib.get("system", []):
                if flag not in system:
                    system.append(flag)

    meta = {
        "format": "vqe-resolve",
        "format_version": 1,
        "root": {"id": root_pkg.id, "version": root_pkg.version,
                 "kind": root_pkg.manifest["kind"]},
        "packages": [{"id": pid, "version": index[pid].version} for pid in packages],
        "include_dirs": include_dirs,
        "libs": libs,
        "system_libs": system,
        "assets": sorted(installed_assets),
    }
    lock = os.path.join(out_abs, LOCK_NAME)
    with open(lock, "w", encoding="utf-8", newline="\n") as f:
        f.write(json.dumps(meta, indent=2) + "\n")
    meta["out"] = out_abs
    return meta


# ---------------------------------------------------------------------------
# pack verification: compile a consumer against each resolved package
# ---------------------------------------------------------------------------

def _probe_headers(manifest):
    """Public headers a probe should compile against, relative to include/."""
    out = []
    for h in manifest["headers"]:
        if h.startswith("include/"):
            out.append(h[len("include/"):])
    return out


def verify_consumers(zig):
    """Resolve every package and compile a header probe with the resolved tree."""
    files = sorted(p.name for p in DIST_DIR.glob("*.vqe"))
    if not files:
        fail("no .vqe packages to verify")
    reports = []
    for filename in files:
        pkg = DIST_DIR / filename
        entries, manifest = verify_file(pkg)
        with tempfile.TemporaryDirectory(prefix="vqe-consumer-") as temp:
            tree = Path(temp) / "tree"
            resolve(str(pkg), str(tree))
            probe = Path(temp) / "probe.c"
            lines = ["/* generated .vqe consumer probe */"]
            if manifest["kind"] == "bundle":
                if manifest["id"] == "org.vqeafengine":
                    lines += [
                        '#include "vqe.h"',
                        '#include "vqg/vqg.h"',
                        '#include "qeaf/qeaf.h"',
                        '#include "amber/amber.h"',
                        '#include "vqeabi/vqeabi.h"',
                        '#include "qeaf_api.h"',
                        '#include "qeaf_material.h"',
                        '#include "qeaf_design_materials.h"',
                        '#include "qeaf_game.h"',
                        '#include "qeaf_game3d.h"',
                        '#include "qeaf_gamepad_ui.h"',
                        '#include "qeaf_videoplayer.h"',
                        '#include "qeaf_musicplayer.h"',
                        '#include "qeaf_net.h"',
                        '#include "qeaf_os_services.h"',
                        '#include "qeaf_storage.h"',
                        '#include "qeaf_time.h"',
                        '#include "qeaf_volume.h"',
                        '#include "qeaf_fonts.h"',
                    ]
                else:
                    inc = tree / "include"
                    for header in sorted(inc.rglob("*.h")):
                        lines.append('#include "%s"' %
                                     header.relative_to(inc).as_posix())
                lines.append("int vqe_probe(void) { return 0; }")
            else:
                for header in _probe_headers(manifest):
                    lines.append('#include "%s"' % header)
                lines.append("int vqe_probe(void) { return 0; }")
            probe.write_text("\n".join(lines) + "\n", encoding="ascii")
            obj = Path(temp) / "probe.o"
            run([zig, "cc", "-target", TARGET, "-std=c11", "-w",
                 "-I", str(tree / "include"), "-c", str(probe), "-o", str(obj)])
            # Layer packages must carry a non-empty archive that `ar t` lists.
            for lib in manifest["libs"]:
                archive = tree / lib["path"]
                listed = run([zig, "ar", "t", str(archive)]).stdout.split()
                if not listed:
                    fail(f"{filename}: archive {lib['path']} has no objects")
            reports.append((manifest["id"], manifest["version"],
                            manifest["kind"], len(entries)))
    return reports


def cmd_pack(args):
    zig = find_zig()
    vqg_ver = vqg_version()
    layers = vqg_layers(vqg_ver)
    specs = framework_specs(SDK_VERSION)
    DIST_DIR.mkdir(parents=True, exist_ok=True)
    for stale in list(DIST_DIR.glob("*.vqe")) + [DIST_DIR / "SHA256SUMS.txt"]:
        if stale.is_file():
            stale.unlink()

    archives = {}
    for layer in layers:
        archives[layer["key"]] = build_layer(layer, zig)

    written = []
    for layer in layers:
        entries = layer_entries(layer, vqg_ver, archives[layer["key"]])
        path = DIST_DIR / layer["file"]
        write_vqe(path, entries)
        verify_file(path)
        written.append(path)
    for spec in specs:
        entries = header_entries(spec, SDK_VERSION)
        path = DIST_DIR / spec["file"]
        write_vqe(path, entries)
        verify_file(path)
        written.append(path)
    external = []
    if EXTERNAL_OSUI_DIR.is_dir():
        for src in sorted(EXTERNAL_OSUI_DIR.glob("*.vqe")):
            dst = DIST_DIR / src.name
            dst.write_bytes(read_bytes(src))
            _, manifest = verify_file(dst)
            external.append((dst, manifest))
            written.append(dst)
    bundle = DIST_DIR / ("vqeafengine-libraries-%s.vqe" % SDK_VERSION)
    entries = bundle_entries(vqg_ver, layers, specs, SDK_VERSION, external)
    write_vqe(bundle, entries)
    verify_file(bundle)
    written.append(bundle)

    # SHA256SUMS.txt over every package file.
    sums = []
    for path in sorted(set(written)):
        sums.append("%s  %s" % (hashlib.sha256(read_bytes(path)).hexdigest(),
                                path.name))
    (DIST_DIR / "SHA256SUMS.txt").write_text("\n".join(sums) + "\n",
                                             encoding="ascii", newline="\n")

    reports = verify_consumers(zig)
    print("vqe: packed %d packages into %s" % (len(written), DIST_DIR))
    for pid, version, kind, count in reports:
        print("  %-32s %-7s %-9s %d entries" % (pid, version, kind, count))


# ---------------------------------------------------------------------------
# commands
# ---------------------------------------------------------------------------

def cmd_list(args):
    entries, manifest = verify_file(args.package)
    print("%s %s (%s)" % (manifest["id"], manifest["version"], manifest["kind"]))
    print("name:", manifest["name"])
    print("target: %s  architecture: %s" % (
        manifest["target"], ", ".join(manifest["architecture"])))
    print("description:", manifest["description"])
    if manifest["dependencies"]:
        print("dependencies:")
        for dep in manifest["dependencies"]:
            print("  %s %s" % (dep["id"], dep["version"]))
    if manifest["components"]:
        print("components (%d):" % len(manifest["components"]))
        for comp in manifest["components"]:
            print("  %-18s %-28s %s" % (comp["name"], comp["symbol"], comp["header"]))
    if manifest.get("members"):
        print("members:")
        for mem in manifest["members"]:
            print("  %s %s  %s" % (mem["id"], mem["version"], mem["path"]))
    print("entries (%d):" % len(entries))
    for name in sorted(entries):
        print("  %s" % name)
    return 0


def cmd_verify(args):
    rc = 0
    for path in args.packages:
        try:
            entries, manifest = verify_file(path)
        except VqeError as e:
            print("FAIL: %s" % e, file=sys.stderr)
            rc = 1
            continue
        print("OK: %s %s %s, %d entries" % (Path(path).name, manifest["id"],
                                            manifest["version"], len(entries)))
    return rc


def cmd_extract(args):
    manifest = extract_package(args.package, args.out)
    print("extracted %s %s -> %s" % (manifest["id"], manifest["version"], args.out))
    return 0


def cmd_resolve(args):
    meta = resolve(args.package, args.out, args.repo)
    print("resolved %d package(s) -> %s" % (len(meta["packages"]), meta["out"]))
    print("packages (link order, dependents first):")
    for item in meta["packages"]:
        print("  %s %s" % (item["id"], item["version"]))
    if meta["libs"]:
        print("link order: %s %s" % (" ".join(meta["libs"]),
                                     " ".join(meta["system_libs"])))
    return 0


def main(argv=None):
    parser = argparse.ArgumentParser(
        prog="vqe.py", description="VQEAFEngine .vqe library packages (VQE format 1)")
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("pack", help="build and write dist/vqe/*.vqe")
    p.set_defaults(func=cmd_pack)
    p = sub.add_parser("list", help="list manifest and entries of a .vqe")
    p.add_argument("package")
    p.set_defaults(func=cmd_list)
    p = sub.add_parser("verify", help="validate .vqe container, manifest, checksums")
    p.add_argument("packages", nargs="+")
    p.set_defaults(func=cmd_verify)
    p = sub.add_parser("extract", help="unpack one .vqe into an empty directory")
    p.add_argument("package")
    p.add_argument("out")
    p.set_defaults(func=cmd_extract)
    p = sub.add_parser("resolve", help="unpack a package and dependencies into one tree")
    p.add_argument("package")
    p.add_argument("out")
    p.add_argument("--repo", default=None)
    p.set_defaults(func=cmd_resolve)
    args = parser.parse_args(argv)
    try:
        return args.func(args) or 0
    except VqeError as e:
        print("ERROR: %s" % e, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
