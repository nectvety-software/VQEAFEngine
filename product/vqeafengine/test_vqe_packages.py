"""`.vqe` library packages: the standard library format of QEAF (VQE format 1).

`sdk/tools/vqe.py` packs every library VQEAFEngine ships into `.vqe` packages
modelled on VQGraphies (`D:\\os-system\\LibraryS\\VQGraphies\\docs\\VQE.md`):

  * the five VQGraphies layers (engine, vqg, qeaf, amber, vqeabi) rebuilt from
    `libs/vqgraphies` with zig, keeping the upstream ids, file names and layout;
  * thirty-eight header-only QEAF framework packages (`org.vqeafengine.*`, kind
    `header`) copied from `framework/application_api` and `framework/render`,
    plus the JSON library from `libs/qeafjson`;
  * the suite bundle `org.vqeafengine` carrying all forty-three as
    `payload/*.vqe`.

What is covered:
  * `pack` writes 56 verified packages plus `SHA256SUMS.txt`: the 44 QEAF
    packages plus the eleven NovaLinux OS UI/audio/scrolling/home-indicator/
    flashlight component packages synced from LinuxViolet `tools/ui-kit`
    (home-indicator, clipboard, gesture, volume, media-volume, alert, ui,
    statusbar, keyboard, scrolling, flashlight) and their
    `org.novalinux.osui` bundle;
  * layer identity/version against the vendored VQGraphies, header packages and
    the bundle manifest;
  * `verify` rejects a changed byte, an uncovered entry, an unsafe name and a
    missing file; a `header` package may not carry a lib;
  * `resolve` builds a merged consumer tree for a single header package and
    for the whole bundle (link order, assets, fonts);
  * the bundle's own `examples/smoke.c` builds against the resolved tree with
    only the merged include dir and the resolved archives, and runs.
"""
from __future__ import annotations

import contextlib
import hashlib
import importlib.util
import io
import json
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOL = REPO / "sdk" / "tools" / "vqe.py"

LAYER_IDS = [
    "org.vqgraphies.engine",
    "org.vqgraphies.vqg",
    "org.vqgraphies.qeaf",
    "org.vqgraphies.amber",
    "org.vqgraphies.vqeabi",
]
HEADER_IDS = [
    "org.vqeafengine.qeaf",
    "org.vqeafengine.material",
    "org.vqeafengine.button-effects",
    "org.vqeafengine.box-shadow",
    "org.vqeafengine.popup-notify",
    "org.vqeafengine.radio",
    "org.vqeafengine.design-materials",
    "org.vqeafengine.date-picker",
    "org.vqeafengine.time-picker",
    "org.vqeafengine.menu",
    "org.vqeafengine.anti-aliasing",
    "org.vqeafengine.shore-ui",
    "org.vqeafengine.sfx",
    "org.vqeafengine.fps",
    "org.vqeafengine.floating-view",
    "org.vqeafengine.plyr",
    "org.vqeafengine.flubber",
    "org.vqeafengine.http",
    "org.vqeafengine.dynamic-components",
    "org.vqeafengine.game2d",
    "org.vqeafengine.game3d",
    "org.vqeafengine.render",
    "org.vqeafengine.gamepad-ui",
    "org.vqeafengine.media",
    "org.vqeafengine.audiofy",
    "org.vqeafengine.net",
    "org.vqeafengine.os-services",
    "org.vqeafengine.cellular",
    "org.vqeafengine.permissions",
    "org.vqeafengine.json",
    "org.vqeafengine.volume",
    "org.vqeafengine.fonts",
    "org.vqeafengine.visual-feedback",
    "org.vqeafengine.haptic",
    "org.vqeafengine.download-pill",
    "org.vqeafengine.moments",
    "org.vqeafengine.motion",
    "org.vqeafengine.responsive",
]
OS_IDS = [
    "org.novalinux.home-indicator",
    "org.novalinux.clipboard",
    "org.novalinux.gesture",
    "org.novalinux.volume",
    "org.novalinux.alert",
    "org.novalinux.media-volume",
    "org.novalinux.ui",
    "org.novalinux.statusbar",
    "org.novalinux.keyboard",
    "org.novalinux.scrolling",
    "org.novalinux.flashlight",
]
OS_BUNDLE_ID = "org.novalinux.osui"
OS_BUNDLE_FILE = "novalinux-osui-0.1.0.vqe"
OS_LIBS = ["lib/libnova-status.a", "lib/libnova-scroll.a",
           "lib/libnova-media-volume.a", "lib/libnova-keyboard.a",
           "lib/libnova-ui.a", "lib/libnova-gesture.a",
           "lib/libnova-home-indicator.a", "lib/libnova-flashlight.a",
           "lib/libnova-clipboard.a", "lib/libnova-alert.a",
           "lib/libnova-volume.a"]
BUNDLE_ID = "org.vqeafengine"
BUNDLE_FILE = "vqeafengine-libraries-0.1.0.vqe"
LIB_ORDER = ["lib/libvqeabi.a", "lib/libamber.a", "lib/libqeaf.a",
             "lib/libvqg.a", "lib/libvqe.a"]


def _load_vqe():
    spec = importlib.util.spec_from_file_location("vqe_pack_tool", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


vqe = _load_vqe()


def _zig():
    try:
        return vqe.find_zig()
    except ValueError:
        return None


@unittest.skipUnless(_zig(), "zig toolchain not available for .vqe packing")
class VqePackTests(unittest.TestCase):
    """Packs once into a temporary dist directory, then checks the result."""

    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory(prefix="vqe-pack-")
        cls.tmp = Path(cls._tmp.name)
        cls.dist = cls.tmp / "dist"
        cls.work = cls.tmp / "build"
        cls._old_dist = vqe.DIST_DIR
        cls._old_build = vqe.BUILD_DIR
        vqe.DIST_DIR = cls.dist
        vqe.BUILD_DIR = cls.work
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out):
                rc = vqe.main(["pack"])
        finally:
            vqe.DIST_DIR = cls._old_dist
            vqe.BUILD_DIR = cls._old_build
        cls.pack_output = out.getvalue()
        cls.pack_rc = rc

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def _packages(self):
        return sorted(self.dist.glob("*.vqe"))

    def test_pack_succeeds_and_reports_every_package(self):
        self.assertEqual(self.pack_rc, 0, self.pack_output)
        self.assertIn("vqe: packed 56 packages into", self.pack_output)
        for pid in LAYER_IDS + HEADER_IDS + OS_IDS + [OS_BUNDLE_ID, BUNDLE_ID]:
            self.assertIn(pid, self.pack_output)

    def test_pack_writes_fifty_six_packages_and_sha256sums(self):
        files = self._packages()
        self.assertEqual(len(files), 56)
        expected = {
            "vqgraphies-engine-0.2.0.vqe", "vqgraphies-vqg-0.2.0.vqe",
            "vqgraphies-qeaf-0.2.0.vqe", "vqgraphies-amber-0.2.0.vqe",
            "vqgraphies-vqeabi-0.2.0.vqe",
            "vqeafengine-qeaf-0.1.0.vqe", "vqeafengine-material-0.1.0.vqe",
            "vqeafengine-button-effects-0.1.0.vqe",
            "vqeafengine-box-shadow-0.1.0.vqe",
            "vqeafengine-popup-notify-0.1.0.vqe",
            "vqeafengine-radio-0.1.0.vqe",
            "vqeafengine-design-materials-0.1.0.vqe",
            "vqeafengine-date-picker-0.1.0.vqe",
            "vqeafengine-time-picker-0.1.0.vqe",
            "vqeafengine-menu-0.1.0.vqe",
            "vqeafengine-anti-aliasing-0.1.0.vqe",
            "vqeafengine-shore-ui-0.1.0.vqe",
            "vqeafengine-sfx-0.1.0.vqe",
            "vqeafengine-fps-0.1.0.vqe",
            "vqeafengine-floating-view-0.1.0.vqe",
            "vqeafengine-plyr-0.1.0.vqe",
            "vqeafengine-flubber-0.1.0.vqe",
            "vqeafengine-http-0.1.0.vqe",
            "vqeafengine-dynamic-components-0.1.0.vqe",
            "vqeafengine-game2d-0.1.0.vqe", "vqeafengine-game3d-0.1.0.vqe",
            "vqeafengine-render-0.1.0.vqe",
            "vqeafengine-gamepad-ui-0.1.0.vqe", "vqeafengine-media-0.1.0.vqe",
            "vqeafengine-audiofy-0.1.0.vqe",
            "vqeafengine-cellular-0.1.0.vqe",
            "vqeafengine-net-0.1.0.vqe", "vqeafengine-os-services-0.1.0.vqe",
            "vqeafengine-permissions-0.1.0.vqe",
            "vqeafengine-json-0.1.0.vqe",
            "vqeafengine-volume-0.1.0.vqe",
            "vqeafengine-fonts-0.1.0.vqe",
            "vqeafengine-visual-feedback-0.1.0.vqe",
            "vqeafengine-haptic-0.1.0.vqe",
            "vqeafengine-download-pill-0.1.0.vqe",
            "vqeafengine-moments-0.1.0.vqe",
            "vqeafengine-motion-0.1.0.vqe",
            "vqeafengine-responsive-0.1.0.vqe",
            "novalinux-home-indicator-0.1.0.vqe",
            "novalinux-clipboard-0.1.0.vqe",
            "novalinux-gesture-0.1.0.vqe",
            "novalinux-volume-0.1.0.vqe",
            "novalinux-media-volume-0.1.0.vqe",
            "novalinux-alert-0.1.0.vqe",
            "novalinux-ui-0.1.0.vqe",
            "novalinux-statusbar-0.1.0.vqe",
            "novalinux-keyboard-0.1.0.vqe",
            "novalinux-scrolling-0.1.0.vqe",
            "novalinux-flashlight-0.1.0.vqe",
            OS_BUNDLE_FILE,
            BUNDLE_FILE,
        }
        self.assertEqual({p.name for p in files}, expected)

        sums_file = self.dist / "SHA256SUMS.txt"
        self.assertTrue(sums_file.is_file())
        sums = {}
        for line in sums_file.read_text(encoding="ascii").splitlines():
            digest, name = line.split("  ", 1)
            sums[name] = digest
        self.assertEqual(set(sums), expected)
        for path in files:
            self.assertEqual(
                sums[path.name], hashlib.sha256(path.read_bytes()).hexdigest(),
                path.name)

    def test_every_package_passes_verify(self):
        kinds = {}
        for path in self._packages():
            entries, manifest = vqe.verify_file(path)
            kinds[manifest["id"]] = manifest["kind"]
            self.assertEqual(manifest["format"], "vqe")
            self.assertEqual(manifest["format_version"], 1)
        for pid in LAYER_IDS:
            self.assertIn(kinds[pid], ("engine", "component"))
        self.assertEqual(kinds["org.vqgraphies.engine"], "engine")
        for pid in HEADER_IDS:
            self.assertEqual(kinds[pid], "header")
        self.assertEqual(kinds[BUNDLE_ID], "bundle")

    def test_layers_keep_the_upstream_identity_and_layout(self):
        expected = {
            "org.vqgraphies.engine": ("vqgraphies-engine-0.2.0.vqe", "engine",
                                      [], "lib/libvqe.a", 5),
            "org.vqgraphies.vqg": ("vqgraphies-vqg-0.2.0.vqe", "component",
                                   ["org.vqgraphies.engine"], "lib/libvqg.a", 19),
            "org.vqgraphies.qeaf": ("vqgraphies-qeaf-0.2.0.vqe", "component",
                                    ["org.vqgraphies.engine"], "lib/libqeaf.a", 18),
            "org.vqgraphies.amber": ("vqgraphies-amber-0.2.0.vqe", "component",
                                     ["org.vqgraphies.engine", "org.vqgraphies.qeaf"],
                                     "lib/libamber.a", 14),
            "org.vqgraphies.vqeabi": ("vqgraphies-vqeabi-0.2.0.vqe", "component",
                                      ["org.vqgraphies.engine", "org.vqgraphies.qeaf"],
                                      "lib/libvqeabi.a", 5),
        }
        for pid, (filename, kind, deps, lib, ncomp) in expected.items():
            entries, manifest = vqe.verify_file(self.dist / filename)
            self.assertEqual(manifest["id"], pid)
            self.assertEqual(manifest["kind"], kind)
            self.assertEqual(manifest["version"], "0.2.0")
            self.assertEqual([d["id"] for d in manifest["dependencies"]], deps)
            self.assertEqual([d["version"] for d in manifest["dependencies"]],
                             ["=0.2.0"] * len(deps))
            self.assertEqual([l["path"] for l in manifest["libs"]], [lib])
            self.assertEqual(len(manifest["components"]), ncomp)
            self.assertIn("include", manifest["include_dirs"])
            self.assertIn(lib, entries)
            self.assertTrue(manifest["headers"])
            for header in manifest["headers"]:
                self.assertIn(header, entries)

        engine, _ = vqe.verify_file(self.dist / "vqgraphies-engine-0.2.0.vqe")
        self.assertIn("include/vqe.h", engine)
        self.assertIn("assets/fonts/Montserrat-Medium.ttf", engine)
        self.assertIn("src/vqe_internal.h", engine)
        self.assertIn("src/vendor/stb_truetype.h", engine)

        vqeabi, _ = vqe.verify_file(self.dist / "vqgraphies-vqeabi-0.2.0.vqe")
        self.assertIn("include/vqeabi/vqeabi.h", vqeabi)
        self.assertIn("include/vqeabi/qeaf_api.h", vqeabi)
        # The freestanding runtime ships in src/ but is never archived.
        self.assertIn("src/vqeabi_rt.c", vqeabi)

    def test_volume_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-volume-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.volume")
        self.assertEqual(manifest["docs"], ["docs/VOLUME.md"])
        self.assertEqual(
            entries["src/volume.rs"],
            (REPO / "libs" / "volume" / "rust" / "volume.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_volume.h"],
            (REPO / "framework" / "application_api" / "qeaf_volume.h").read_bytes())
        self.assertIn("docs/VOLUME.md", entries)

    def test_fonts_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-fonts-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.fonts")
        self.assertEqual(manifest["docs"], ["docs/FONTS_LIBRARY.md"])
        self.assertEqual(manifest["headers"], ["include/qeaf_fonts.h"])
        self.assertEqual(
            entries["src/fonts.rs"],
            (REPO / "libs" / "fonts" / "rust" / "fonts.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_fonts.h"],
            (REPO / "framework" / "application_api" / "qeaf_fonts.h").read_bytes())
        self.assertIn("docs/FONTS_LIBRARY.md", entries)
        self.assertEqual(
            entries["docs/FONTS_LIBRARY.md"],
            (REPO / "docs" / "FONTS_LIBRARY.md").read_bytes())

    def test_render_package_ships_the_backend_headers_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-render-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.render")
        self.assertEqual(manifest["headers"],
                         ["include/qeaf_render.h", "include/backend_soft.h",
                          "include/backend_gpu.h"])
        for header in ("qeaf_render.h", "backend_soft.h", "backend_gpu.h"):
            self.assertEqual(
                entries["include/" + header],
                (REPO / "framework" / "render" / header).read_bytes())
        self.assertIn("docs/RENDER_BACKEND.md", entries)

    def test_permissions_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-permissions-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.permissions")
        self.assertEqual(manifest["headers"], ["include/qeaf_permissions.h"])
        self.assertEqual(
            entries["src/permissions.rs"],
            (REPO / "libs" / "permissions" / "rust" / "permissions.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_permissions.h"],
            (REPO / "framework" / "application_api" / "qeaf_permissions.h").read_bytes())
        self.assertIn("docs/PERMISSIONS.md", entries)

    def test_audiofy_package_ships_the_media_model_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-audiofy-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.audiofy")
        self.assertEqual(manifest["headers"], ["include/qeaf_audiofy.h"])
        self.assertEqual(
            entries["include/qeaf_audiofy.h"],
            (REPO / "framework" / "application_api" / "qeaf_audiofy.h").read_bytes())
        self.assertIn("docs/AUDIOFY.md", entries)

    def test_cellular_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-cellular-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.cellular")
        self.assertEqual(manifest["headers"], ["include/qeaf_cellular.h"])
        self.assertEqual(
            entries["src/cellular.rs"],
            (REPO / "libs" / "cellular" / "rust" / "cellular.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_cellular.h"],
            (REPO / "framework" / "application_api" / "qeaf_cellular.h").read_bytes())
        self.assertIn("docs/CELLULAR.md", entries)

    def test_visual_feedback_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-visual-feedback-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.visual-feedback")
        self.assertEqual(manifest["headers"], ["include/qeaf_visual_feedback.h"])
        self.assertEqual(
            entries["include/qeaf_visual_feedback.h"],
            (REPO / "framework" / "application_api" /
             "qeaf_visual_feedback.h").read_bytes())
        self.assertIn("docs/VISUAL_FEEDBACK.md", entries)

    def test_haptic_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-haptic-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.haptic")
        self.assertEqual(manifest["headers"], ["include/qeaf_haptic.h"])
        self.assertEqual(
            entries["include/qeaf_haptic.h"],
            (REPO / "framework" / "application_api" / "qeaf_haptic.h").read_bytes())
        self.assertIn("docs/HAPTIC_AUDIO.md", entries)

    def test_design_materials_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-design-materials-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.design-materials")
        self.assertEqual(manifest["kind"], "header")
        self.assertEqual(manifest["docs"], ["docs/DESIGN_MATERIALS.md"])
        self.assertEqual(manifest["headers"], ["include/qeaf_design_materials.h"])
        self.assertEqual(
            entries["src/design_materials.rs"],
            (REPO / "libs" / "design-materials" / "rust" /
             "design_materials.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_design_materials.h"],
            (REPO / "framework" / "application_api" /
             "qeaf_design_materials.h").read_bytes())
        self.assertEqual(
            entries["docs/DESIGN_MATERIALS.md"],
            (REPO / "docs" / "DESIGN_MATERIALS.md").read_bytes())
        self.assertEqual([d["id"] for d in manifest["dependencies"]],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.responsive"])
        symbols = {c["symbol"] for c in manifest["components"]}
        for symbol in ("qeaf_dm_theme_light", "qeaf_dm_draw_button",
                       "qeaf_dm_draw_navbar", "qeaf_dm_responsive_from_metrics",
                       "qeaf_dm_draw_chat_row",
                       "qeaf_dm_draw_linear_progress", "qeaf_dm_draw_snackbar"):
            self.assertIn(symbol, symbols)

    def test_date_picker_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-date-picker-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.date-picker")
        self.assertEqual(manifest["headers"], ["include/qeaf_date_picker.h"])
        self.assertEqual(
            entries["include/qeaf_date_picker.h"],
            (REPO / "framework" / "application_api" /
             "qeaf_date_picker.h").read_bytes())
        self.assertIn("docs/DATE_PICKER.md", entries)
        self.assertEqual([d["id"] for d in manifest["dependencies"]],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.fonts",
                          "org.vqeafengine.os-services"])
        symbols = {c["symbol"] for c in manifest["components"]}
        for symbol in ("qeaf_date_weekday", "qeaf_cal_day_at",
                       "qeaf_cal_hit_test", "qeaf_cal_touch", "qeaf_cal_draw",
                       "qeaf_cal_edit_begin"):
            self.assertIn(symbol, symbols)

    def test_time_picker_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-time-picker-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.time-picker")
        self.assertEqual(manifest["headers"], ["include/qeaf_time_picker.h"])
        self.assertEqual(
            entries["include/qeaf_time_picker.h"],
            (REPO / "framework" / "application_api" /
             "qeaf_time_picker.h").read_bytes())
        self.assertIn("docs/TIME_PICKER.md", entries)
        self.assertEqual([d["id"] for d in manifest["dependencies"]],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.fonts",
                          "org.vqeafengine.os-services"])
        symbols = {c["symbol"] for c in manifest["components"]}
        for symbol in ("qeaf_time_normalize", "qeaf_tp_unit", "qeaf_tp_hit_test",
                       "qeaf_tp_touch", "qeaf_tp_draw", "qeaf_tp_edit_begin"):
            self.assertIn(symbol, symbols)

    def test_menu_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-menu-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.menu")
        self.assertEqual(manifest["headers"], ["include/qeaf_menu.h"])
        self.assertEqual(
            entries["include/qeaf_menu.h"],
            (REPO / "framework" / "application_api" / "qeaf_menu.h").read_bytes())
        self.assertIn("docs/MENUS.md", entries)
        self.assertEqual([d["id"] for d in manifest["dependencies"]],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.fonts"])
        symbols = {c["symbol"] for c in manifest["components"]}
        for symbol in ("qeaf_select_draw", "qeaf_menu_add", "qeaf_menu_layout",
                       "qeaf_menu_hit", "qeaf_menu_touch", "qeaf_menu_draw"):
            self.assertIn(symbol, symbols)

    def test_anti_aliasing_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-anti-aliasing-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.anti-aliasing")
        self.assertEqual(manifest["headers"], ["include/qeaf_aa.h"])
        self.assertEqual(
            entries["include/qeaf_aa.h"],
            (REPO / "framework" / "application_api" / "qeaf_aa.h").read_bytes())
        self.assertIn("docs/AA_GRAPHICS.md", entries)
        self.assertEqual([d["id"] for d in manifest["dependencies"]],
                         ["org.vqeafengine.qeaf"])

    def test_shore_ui_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-shore-ui-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.shore-ui")
        self.assertEqual(manifest["headers"], ["include/qeaf_shore.h"])
        self.assertEqual(
            entries["src/shore_ui.rs"],
            (REPO / "libs" / "shore-ui" / "rust" / "shore_ui.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_shore.h"],
            (REPO / "framework" / "application_api" / "qeaf_shore.h").read_bytes())
        self.assertIn("docs/SHORE_UI.md", entries)

    def test_sfx_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-sfx-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.sfx")
        self.assertEqual(manifest["headers"], ["include/qeaf_sfx.h"])
        self.assertEqual(
            entries["include/qeaf_sfx.h"],
            (REPO / "framework" / "application_api" / "qeaf_sfx.h").read_bytes())
        self.assertEqual(
            entries["src/sfx.rs"],
            (REPO / "libs" / "sfx" / "rust" / "sfx.rs").read_bytes())
        self.assertIn("docs/SFX.md", entries)
        symbols = {c["symbol"] for c in manifest["components"]}
        for symbol in ("qeaf_sfx_osc", "qeaf_sfx_render", "qeaf_sfx_preset",
                       "qeaf_sfx_wav"):
            self.assertIn(symbol, symbols)

    def test_fps_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-fps-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.fps")
        self.assertEqual(manifest["headers"], ["include/qeaf_fps.h"])
        self.assertEqual(
            entries["include/qeaf_fps.h"],
            (REPO / "framework" / "application_api" / "qeaf_fps.h").read_bytes())
        self.assertIn("docs/FPS.md", entries)

    def test_download_pill_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-download-pill-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.download-pill")
        self.assertEqual(manifest["headers"], ["include/qeaf_download_pill.h"])
        self.assertEqual(
            entries["include/qeaf_download_pill.h"],
            (REPO / "framework" / "application_api" /
             "qeaf_download_pill.h").read_bytes())
        self.assertIn("docs/DOWNLOAD_PILL.md", entries)

    def test_moments_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-moments-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.moments")
        self.assertEqual(manifest["headers"], ["include/qeaf_moments.h"])
        self.assertEqual(
            entries["src/moments.rs"],
            (REPO / "libs" / "moments" / "rust" / "moments.rs").read_bytes())
        self.assertEqual(
            entries["include/qeaf_moments.h"],
            (REPO / "framework" / "application_api" / "qeaf_moments.h").read_bytes())
        self.assertIn("docs/MOMENTS.md", entries)

    def test_motion_package_ships_header_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-motion-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.motion")
        self.assertEqual(manifest["headers"], ["include/qeaf_motion.h"])
        self.assertEqual(
            entries["include/qeaf_motion.h"],
            (REPO / "framework" / "application_api" / "qeaf_motion.h").read_bytes())
        self.assertIn("docs/MOTION_GRAPHICS.md", entries)

    def test_responsive_package_ships_header_rust_source_and_doc(self):
        entries, manifest = vqe.verify_file(
            self.dist / "vqeafengine-responsive-0.1.0.vqe")
        self.assertEqual(manifest["id"], "org.vqeafengine.responsive")
        self.assertEqual(manifest["headers"], ["include/qeaf_responsive.h"])
        self.assertEqual(
            entries["include/qeaf_responsive.h"],
            (REPO / "framework" / "application_api" /
             "qeaf_responsive.h").read_bytes())
        self.assertEqual(
            entries["src/responsive.rs"],
            (REPO / "libs" / "responsive" / "rust" /
             "responsive.rs").read_bytes())
        self.assertIn("docs/RESPONSIVE.md", entries)
        self.assertEqual(
            entries["docs/RESPONSIVE.md"],
            (REPO / "docs" / "RESPONSIVE.md").read_bytes())

    def test_engine_assets_install_to_the_default_font_directory(self):
        _, manifest = vqe.verify_file(self.dist / "vqgraphies-engine-0.2.0.vqe")
        install = {a["path"]: a["install"] for a in manifest["assets"]}
        self.assertEqual(
            install["assets/fonts/Montserrat-Medium.ttf"],
            "engine/fonts/Montserrat-Medium.ttf")
        self.assertEqual([l["system"] for l in manifest["libs"]], [["-lm"]])

    def test_header_packages_are_header_only_and_depend_on_qeaf(self):
        direct = {}
        for pid in HEADER_IDS:
            filename = "vqeafengine-%s-0.1.0.vqe" % pid.rsplit(".", 1)[1]
            entries, manifest = vqe.verify_file(self.dist / filename)
            self.assertEqual(manifest["id"], pid, filename)
            self.assertEqual(manifest["kind"], "header")
            self.assertEqual(manifest["version"], "0.1.0")
            self.assertEqual(manifest["libs"], [])
            self.assertEqual(manifest["target"], "any")
            self.assertTrue(manifest["headers"], pid)
            for header in manifest["headers"]:
                self.assertTrue(header.startswith("include/"), header)
                self.assertIn(header, entries)
            self.assertTrue(manifest["components"], pid)
            direct[pid] = [d["id"] for d in manifest["dependencies"]]
        self.assertEqual(direct["org.vqeafengine.volume"], ["org.vqeafengine.qeaf"])
        self.assertEqual(direct["org.vqeafengine.fonts"], ["org.vqeafengine.qeaf"])
        self.assertEqual(direct["org.vqeafengine.date-picker"],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.fonts",
                          "org.vqeafengine.os-services"])
        self.assertEqual(direct["org.vqeafengine.time-picker"],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.fonts",
                          "org.vqeafengine.os-services"])
        self.assertEqual(direct["org.vqeafengine.menu"],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.fonts"])
        self.assertEqual(direct["org.vqeafengine.anti-aliasing"],
                         ["org.vqeafengine.qeaf"])
        self.assertEqual(direct["org.vqeafengine.shore-ui"], [])
        self.assertEqual(direct["org.vqeafengine.sfx"], [])
        self.assertEqual(direct["org.vqeafengine.fps"], [])
        self.assertEqual(direct["org.vqeafengine.qeaf"], [])
        self.assertEqual(direct["org.vqeafengine.json"], [])  # self-contained
        self.assertEqual(direct["org.vqeafengine.audiofy"], [])  # model only
        self.assertEqual(direct["org.vqeafengine.cellular"], [])  # model only
        self.assertEqual(direct["org.vqeafengine.visual-feedback"],
                         ["org.vqeafengine.qeaf"])
        self.assertEqual(direct["org.vqeafengine.haptic"],
                         ["org.vqeafengine.qeaf"])
        self.assertEqual(direct["org.vqeafengine.download-pill"],
                         ["org.vqeafengine.qeaf"])
        self.assertEqual(direct["org.vqeafengine.moments"], [])  # maths only
        self.assertEqual(direct["org.vqeafengine.motion"], [])   # maths only
        self.assertEqual(direct["org.vqeafengine.responsive"], [])  # maths only
        self.assertEqual(direct["org.vqeafengine.game3d"], ["org.vqeafengine.game2d"])
        self.assertEqual(direct["org.vqeafengine.render"],
                         ["org.vqeafengine.qeaf", "org.vqeafengine.game3d"])
        self.assertEqual(direct["org.vqeafengine.permissions"],
                         ["org.vqeafengine.qeaf"])
        for pid in HEADER_IDS:
            if pid in ("org.vqeafengine.qeaf", "org.vqeafengine.json",
                       "org.vqeafengine.audiofy", "org.vqeafengine.cellular",
                       "org.vqeafengine.moments", "org.vqeafengine.motion",
                       "org.vqeafengine.responsive", "org.vqeafengine.shore-ui",
                       "org.vqeafengine.sfx", "org.vqeafengine.fps"):
                continue
            seen, stack = set(), list(direct[pid])
            while stack:
                dep = stack.pop()
                if dep in seen:
                    continue
                seen.add(dep)
                stack.extend(direct.get(dep, []))
            self.assertIn("org.vqeafengine.qeaf", seen, pid)

    def test_bundle_carries_all_twenty_six_packages(self):
        entries, manifest = vqe.verify_file(self.dist / BUNDLE_FILE)
        self.assertEqual(manifest["id"], BUNDLE_ID)
        self.assertEqual(manifest["kind"], "bundle")
        self.assertEqual(manifest["version"], "0.1.0")
        members = {m["id"]: m for m in manifest["members"]}
        self.assertEqual(sorted(members),
                         sorted(LAYER_IDS + HEADER_IDS + OS_IDS))
        self.assertEqual(len(members), 54)
        for pid, mem in members.items():
            self.assertTrue(mem["path"].startswith("payload/"), mem["path"])
            self.assertIn(mem["path"], entries)
            if pid in LAYER_IDS:
                self.assertEqual(mem["version"], "0.2.0")
            else:
                self.assertEqual(mem["version"], "0.1.0")
            self.assertEqual(entries[mem["path"]],
                             (self.dist / Path(mem["path"]).name).read_bytes())
        for name in ("examples/smoke.c", "docs/VQE.md", "docs/VQGRAPHIES.md",
                     "README.md", "checksums.sha256", "manifest.vqe.json"):
            self.assertIn(name, entries)
        self.assertEqual(manifest["examples"], ["examples/smoke.c"])

    def test_verify_rejects_tampered_and_malformed_packages(self):
        src = self.dist / "vqgraphies-amber-0.2.0.vqe"
        bad = self.dist.parent / "tampered"
        bad.mkdir(exist_ok=True)

        with zipfile.ZipFile(src) as z:
            original = {n: z.read(n) for n in z.namelist()}

        def write(name, entries):
            path = bad / name
            with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
                for key, data in entries.items():
                    z.writestr(key, data)
            return path

        changed = dict(original)
        changed["include/amber/amber.h"] += b"\n/* changed */\n"
        with self.assertRaisesRegex(vqe.VqeError, "checksum mismatch"):
            vqe.verify_file(write("changed.vqe", changed))

        extra = dict(original)
        extra["extra.txt"] = b"x"
        with self.assertRaisesRegex(vqe.VqeError, "not covered by checksums"):
            vqe.verify_file(write("extra.vqe", extra))

        unsafe = dict(original)
        unsafe["../escape.txt"] = b"x"
        with self.assertRaisesRegex(vqe.VqeError, "unsafe entry name"):
            vqe.verify_file(write("unsafe.vqe", unsafe))

        notzip = bad / "notzip.vqe"
        notzip.write_bytes(b"not a package")
        with self.assertRaisesRegex(vqe.VqeError, "not a zip"):
            vqe.verify_file(notzip)

        with self.assertRaisesRegex(vqe.VqeError, "no such package"):
            vqe.verify_file(bad / "missing.vqe")

        # CLI exit code and message.
        captured = io.StringIO()
        with contextlib.redirect_stderr(captured):
            rc = vqe.main(["verify", str(bad / "changed.vqe")])
        self.assertEqual(rc, 1)
        self.assertIn("FAIL: changed.vqe: checksum mismatch", captured.getvalue())

    def test_header_kind_cannot_carry_a_lib_and_other_kinds_need_one(self):
        def make_entries(kind, libs, headers, members=None, files=None):
            entries = dict(files or {})
            manifest = {
                "format": "vqe", "format_version": 1,
                "id": "org.vqeafengine.probe", "name": "Probe",
                "version": "0.1.0", "kind": kind, "description": "probe",
                "architecture": ["x86_64"], "target": "any", "dependencies": [],
                "components": [], "include_dirs": ["include"],
                "headers": headers, "libs": libs, "assets": [],
                "docs": [], "examples": [],
            }
            if members is not None:
                manifest["members"] = members
            return vqe.finalize_entries(entries, manifest)

        header = {"include/probe.h": b"int probe(void);\n"}
        lib = {"lib/libprobe.a": b"!<arch>\n"}

        # A valid header package passes.
        vqe.verify_package(
            make_entries("header", [], ["include/probe.h"], files=header), "ok")

        with self.assertRaisesRegex(vqe.VqeError, "header package carries no libs"):
            vqe.verify_package(
                make_entries("header", [{"group": "probe", "path": "lib/libprobe.a",
                                         "type": "static", "system": []}],
                             ["include/probe.h"], files={**header, **lib}), "bad")

        with self.assertRaisesRegex(vqe.VqeError, "needs at least one lib"):
            vqe.verify_package(
                make_entries("component", [], ["include/probe.h"], files=header),
                "bad")

        with self.assertRaisesRegex(vqe.VqeError, "needs at least one header"):
            vqe.verify_package(
                make_entries("header", [], [], files=header), "bad")

        with self.assertRaisesRegex(vqe.VqeError, "needs a non-empty 'members' list"):
            vqe.verify_package(
                make_entries("bundle", [], [], files=header), "bad")

        with self.assertRaisesRegex(vqe.VqeError, "bundle carries members"):
            vqe.verify_package(
                make_entries("bundle", [], ["include/probe.h"], files=header), "bad")

    def test_resolve_header_package_pulls_only_its_dependencies(self):
        out = self.tmp / "tree-material"
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            rc = vqe.main(["resolve", str(self.dist / "vqeafengine-material-0.1.0.vqe"),
                           str(out), "--repo", str(self.dist)])
        self.assertEqual(rc, 0, captured.getvalue())
        lock = json.loads((out / "vqe-resolve.json").read_text(encoding="utf-8"))
        self.assertEqual(lock["root"]["id"], "org.vqeafengine.material")
        self.assertEqual(lock["root"]["kind"], "header")
        self.assertEqual([p["id"] for p in lock["packages"]],
                         ["org.vqeafengine.material", "org.vqeafengine.qeaf"])
        self.assertEqual(lock["libs"], [])
        self.assertEqual(lock["include_dirs"], ["include"])
        self.assertTrue((out / "include" / "qeaf_material.h").is_file())
        self.assertTrue((out / "include" / "qeaf_api.h").is_file())
        self.assertTrue((out / "include" / "qeaf_native_abi.h").is_file())
        self.assertFalse((out / "lib").exists())
        self.assertFalse((out / "include" / "qeaf_game.h").exists())

    def test_resolve_reports_a_missing_dependency(self):
        iso = self.tmp / "isolated"
        iso.mkdir(exist_ok=True)
        shutil.copy(self.dist / "vqgraphies-amber-0.2.0.vqe", iso)
        captured = io.StringIO()
        with contextlib.redirect_stderr(captured):
            rc = vqe.main(["resolve", str(iso / "vqgraphies-amber-0.2.0.vqe"),
                           str(self.tmp / "tree-missing")])
        self.assertEqual(rc, 1)
        self.assertIn("missing dependency: org.vqgraphies.engine",
                      captured.getvalue())

    def test_resolve_bundle_compiles_and_runs_the_bundled_smoke(self):
        zig = _zig()
        out = self.tmp / "tree-bundle"
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            rc = vqe.main(["resolve", str(self.dist / BUNDLE_FILE), str(out)])
        self.assertEqual(rc, 0, captured.getvalue())
        self.assertIn("resolved 54 package(s)", captured.getvalue())

        lock = json.loads((out / "vqe-resolve.json").read_text(encoding="utf-8"))
        self.assertEqual(lock["root"]["id"], BUNDLE_ID)
        self.assertEqual(lock["root"]["kind"], "bundle")
        self.assertEqual(len(lock["packages"]), 54)
        self.assertEqual(lock["libs"], OS_LIBS + LIB_ORDER)
        self.assertEqual(lock["system_libs"], ["-lm"])

        for rel in ("include/vqe.h", "include/vqg/vqg.h",
                    "include/qeaf/qeaf.h", "include/amber/amber.h",
                    "include/vqeabi/vqeabi.h", "include/qeaf_api.h",
                    "include/qeaf_material.h", "include/qeaf_button_effects.h",
                    "include/qeaf_box_shadow.h", "include/qeaf_popup_notify.h", "include/qeaf_radio.h",
                    "include/qeaf_design_materials.h",
                    "include/qeaf_floating_view.h", "include/qeaf_plyr.h",
                    "include/qeaf_flubber.h",
                    "include/qeaf_http.h",
                    "include/qeaf_http2.h", "include/qeaf_dynamic_components.h",
                    "include/qeaf_game.h",
                    "include/qeaf_game3d.h", "include/qeaf_gamepad_ui.h",
                    "include/qeaf_render.h", "include/backend_soft.h",
                    "include/backend_gpu.h",
                    "include/qeaf_videoplayer.h", "include/qeaf_musicplayer.h",
                    "include/qeaf_net.h", "include/qeaf_os_services.h",
                    "include/qeaf_responsive.h",
                    "include/qeaf_storage.h", "include/qeaf_time.h",
                    "include/qeaf_volume.h", "include/qeaf_fonts.h",
                    "engine/fonts/Montserrat-Medium.ttf",
                    "examples/smoke.c", "docs/VQE.md", "README.md"):
            self.assertTrue((out / rel).is_file(), rel)

        exe = self.tmp / "smoke-smoke.exe"
        cmd = [zig, "cc", "-target", "x86_64-windows-gnu", "-std=c11", "-O2",
               "-I", str(out / "include"), str(out / "examples" / "smoke.c")]
        cmd += [str(out / lib) for lib in LIB_ORDER]
        cmd += ["-lm", "-o", str(exe)]
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertTrue(exe.is_file())
        # The consumer links every layer, so the link order is proved too.
        if sys.platform == "win32":
            run = subprocess.run([str(exe)], cwd=str(out), capture_output=True,
                                 text=True, encoding="utf-8", errors="replace",
                                 timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("smoke: vqg 0.2.0,", run.stdout)
            self.assertIn("vqeabi v6/v9 bands ok", run.stdout)
            self.assertIn("framework headers ok", run.stdout)

    def test_novalinux_osui_packages_ship_components_and_bundle(self):
        entries, manifest = vqe.verify_file(self.dist / OS_BUNDLE_FILE)
        self.assertEqual(manifest["id"], OS_BUNDLE_ID)
        self.assertEqual(manifest["kind"], "bundle")
        self.assertEqual(sorted(m["id"] for m in manifest["members"]),
                         sorted(OS_IDS))
        for pid in OS_IDS:
            manifest_pkg = next(m for m in manifest["members"]
                                if m["id"] == pid)
            path = self.dist / Path(manifest_pkg["path"]).name
            pkg_entries, pkg_manifest = vqe.verify_file(path)
            self.assertEqual(pkg_manifest["id"], pid)
            self.assertEqual(pkg_manifest["kind"], "component")
            self.assertEqual(pkg_manifest["version"], "0.1.0")
            self.assertEqual(pkg_manifest["architecture"], ["arm64"])
            self.assertEqual(len(pkg_manifest["libs"]), 1)
            self.assertEqual(pkg_manifest["libs"][0]["type"], "static")
            self.assertIn(pkg_manifest["libs"][0]["path"], pkg_entries)
            self.assertTrue(pkg_manifest["headers"])
            for h in pkg_manifest["headers"]:
                self.assertIn(h, pkg_entries)
            self.assertIn("checksums.sha256", pkg_entries)
            self.assertEqual(entries[manifest_pkg["path"]], path.read_bytes())

        # The resolved OS bundle includes the shared status bar/keyboard/
        # clipboard headers and archives.
        out = self.tmp / "tree-osui"
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            rc = vqe.main(["resolve", str(self.dist / OS_BUNDLE_FILE),
                           str(out), "--repo", str(self.dist)])
        self.assertEqual(rc, 0, captured.getvalue())
        for rel in ("include/nova-status.h", "include/nova-kb.h",
                    "include/nova-clipboard.h", "include/nova-ui.h",
                    "include/nova-gesture.h", "include/nova-volume.h",
                    "include/nova-alert.h", "include/nova-media-volume.h",
                    "include/nova-scroll.h", "include/nova-home-indicator.h",
                    "include/nova-flashlight.h",
                    "lib/libnova-status.a", "lib/libnova-keyboard.a",
                    "lib/libnova-flashlight.a",
                    "lib/libnova-clipboard.a", "lib/libnova-volume.a",
                    "lib/libnova-alert.a", "lib/libnova-media-volume.a",
                    "lib/libnova-scroll.a"):
            self.assertTrue((out / rel).is_file(), rel)

    def test_cli_list_and_extract_commands(self):
        pkg = self.dist / "vqgraphies-vqg-0.2.0.vqe"
        captured = io.StringIO()
        with contextlib.redirect_stdout(captured):
            rc = vqe.main(["list", str(pkg)])
        self.assertEqual(rc, 0)
        text = captured.getvalue()
        self.assertIn("org.vqgraphies.vqg 0.2.0 (component)", text)
        self.assertIn("components (19):", text)
        self.assertIn("include/vqg/vqg.h", text)

        out = self.tmp / "extract-vqg"
        with contextlib.redirect_stdout(io.StringIO()):
            rc = vqe.main(["extract", str(pkg), str(out)])
        self.assertEqual(rc, 0)
        self.assertTrue((out / "manifest.vqe.json").is_file())
        self.assertTrue((out / "lib" / "libvqg.a").is_file())
        self.assertTrue((out / "checksums.sha256").is_file())


if __name__ == "__main__":
    unittest.main(verbosity=2)
