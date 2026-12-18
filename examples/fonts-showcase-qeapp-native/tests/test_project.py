import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile


PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
HOST = REPO / "sdk" / "simulator" / "win32" / "build" / "qeaf-run-host.exe"

PPM_HEADER = b"P6\n720 1560\n255\n"
PPM_BYTES = 720 * 1560 * 3

# Layout constants mirrored from src/main.c.
CARD_X = 24
CARD_Y0 = 126
CARD_STRIDE = 126
CARD_H = 116
PAGE_ROW_Y = 888
PAGE_CHIP_H = 36
PAGE_CHIP_W = 150
WEIGHT_CHIP_Y = 1186
WEIGHT_CHIP_H = 48
WEIGHT_CHIP_W = 192
WEIGHT_CHIP_GAP = 16
SIZE_CHIP_Y = 1246
SIZE_CHIP_H = 48
SIZE_CHIP_W = 112
SIZE_CHIP_GAP = 14
PANEL_LEFT = 48
PANEL_RIGHT = 672


def family_touch(slot):
    x = CARD_X + 360
    y = CARD_Y0 + slot * CARD_STRIDE + CARD_H // 2
    return f"{x},{y},1;{x},{y},0"


def page_touch(next_page):
    if next_page:
        x = PANEL_RIGHT - PAGE_CHIP_W // 2
    else:
        x = PANEL_LEFT + PAGE_CHIP_W // 2
    y = PAGE_ROW_Y + PAGE_CHIP_H // 2
    return f"{x},{y},1;{x},{y},0"


def weight_touch(index):
    x = PANEL_LEFT + index * (WEIGHT_CHIP_W + WEIGHT_CHIP_GAP) + WEIGHT_CHIP_W // 2
    y = WEIGHT_CHIP_Y + WEIGHT_CHIP_H // 2
    return f"{x},{y},1;{x},{y},0"


def size_touch(index):
    x = PANEL_LEFT + index * (SIZE_CHIP_W + SIZE_CHIP_GAP) + SIZE_CHIP_W // 2
    y = SIZE_CHIP_Y + SIZE_CHIP_H // 2
    return f"{x},{y},1;{x},{y},0"


class NativeProjectTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "project_compiler", PROJECT / "compiler" / "qecompile.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        cls.compiler, sdk_path = launcher.load_compiler()
        cls.sdk = cls.compiler.load_sdk(sdk_path)
        cls.qen = cls.compiler.load_qen()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="qeapp-native-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["abi_version"], 8)
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])

    def test_release_and_debug_packages(self):
        config = json.loads((self.project / "packaging" / "package.json").read_text(encoding="utf-8"))
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder / (config["name"] + ".qeapp"))
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    self.assertIsNone(archive.testzip())
                    names = archive.namelist()
                    self.assertFalse(any(name.startswith(("build/", "compiler/", "tests/", "packaging/"))
                                         or name in ("build.py", "README.md") for name in names))
                    self.assertTrue(all(item.compress_type == zipfile.ZIP_STORED
                                        for item in archive.infolist()))
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertTrue(manifest["entry"].endswith(".qen"))
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
                    self.assertEqual(len(archive.read(manifest["icon"])), 64 * 64 * 4)
                    self.assertNotIn("src/main.qe", names)

    def test_missing_prebuilt_module_is_rebuilt_from_source(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        package = self.compiler.compile_project(self.project, "release", self.sdk)
        with zipfile.ZipFile(package) as archive:
            module = archive.read(manifest["entry"])
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])

    def test_tampered_prebuilt_module_is_rejected(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        shutil.rmtree(self.project / "src")
        module = bytearray((self.project / manifest["entry"]).read_bytes())
        module[49] ^= 0xFF  # payload_hash
        (self.project / manifest["entry"]).write_bytes(module)
        with self.assertRaisesRegex(ValueError, "payload hash mismatch"):
            self.compiler.compile_project(self.project, "release", self.sdk)

    def test_source_uses_fonts_library_and_v8_scale(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ("#include \"qeaf_fonts.h\"",
                       "qeaf_fonts_draw_text(",
                       "qeaf_fonts_measure(",
                       "qeaf_fonts_missing_count(",
                       "qeaf_font_scale_percent(",
                       "qeaf_fonts_scaled_size(",
                       "QEAF_FONTS_FAMILY_COUNT",
                       "Xin chào QEAF ₫",
                       "Ăn cơm chưa? 0123 ₫"):
            self.assertIn(needle, source)

    def _snapshot(self, package, name, touches=None, ticks=40):
        snapshot = Path(self.temp.name) / (name + ".ppm")
        env = os.environ.copy()
        env["QEAF_HEADLESS"] = "1"
        env["QEAF_SNAPSHOT"] = str(snapshot)
        # Splash-first: the UI finishes over several bounded on_tick steps.
        env["QEAF_TEST_TICKS"] = str(ticks)
        env["QEAF_TICK_MS"] = "16"
        if touches:
            env["QEAF_TEST_TOUCHES"] = touches
        else:
            env.pop("QEAF_TEST_TOUCHES", None)
        proc = subprocess.run([str(HOST), str(package)], env=env,
                              capture_output=True, text=True, errors="replace",
                              timeout=120)
        self.assertEqual(proc.returncode, 0,
                         "host failed for %s\nstdout:\n%s\nstderr:\n%s"
                         % (name, proc.stdout, proc.stderr))
        self.assertIn("start() = 0", proc.stderr)
        raw = snapshot.read_bytes()
        self.assertTrue(raw.startswith(PPM_HEADER), name)
        self.assertEqual(len(raw), len(PPM_HEADER) + PPM_BYTES, name)
        return hashlib.sha256(raw[len(PPM_HEADER):]).hexdigest()

    @unittest.skipUnless(HOST.is_file(), "qeaf-run-host.exe not built")
    def test_headless_snapshots_show_families_and_controls(self):
        # The manifest targets the phone (arm64); the host executes x86_64 only.
        package = self.compiler.compile_project(self.project, "release", self.sdk,
                                                target="x86_64")
        baseline = self._snapshot(package, "baseline")
        family_hashes = []
        for slot in range(6):
            family_hashes.append(
                self._snapshot(package, "family-%d" % slot, family_touch(slot)))
        self.assertEqual(len(set(family_hashes)), 6)
        # Default selection is Ubuntu (family index 2, page 0 slot 2).
        self.assertEqual(family_hashes[2], baseline)

        # Paging reaches Montserrat (index 6, page 1 slot 0) and Noto Sans
        # Cuneiform (index 8, page 1 slot 2).
        page1 = self._snapshot(package, "page-1", page_touch(True))
        self.assertNotEqual(page1, baseline)
        montserrat = self._snapshot(package, "montserrat",
                                    page_touch(True) + ";" + family_touch(0))
        self.assertNotEqual(montserrat, page1)
        cuneiform = self._snapshot(package, "cuneiform",
                                   page_touch(True) + ";" + family_touch(2))
        self.assertNotEqual(cuneiform, page1)
        self.assertNotEqual(cuneiform, montserrat)

        bold_64 = (family_touch(3) + ";" + weight_touch(2) + ";" + size_touch(4))
        touched = self._snapshot(package, "kanit-bold-64", bold_64)
        self.assertNotEqual(touched, baseline)
        self.assertNotEqual(touched, family_hashes[3])

        ubuntu_regular_16 = (family_touch(2) + ";" + weight_touch(0) + ";" + size_touch(0))
        ubuntu = self._snapshot(package, "ubuntu-regular-16", ubuntu_regular_16)
        self.assertNotEqual(ubuntu, baseline)
        self.assertNotEqual(ubuntu, family_hashes[2])


    @unittest.skipUnless(HOST.is_file(), "qeaf-run-host.exe not built")
    def test_first_frame_is_splash_not_the_finished_ui(self):
        package = self.compiler.compile_project(self.project, "release", self.sdk,
                                                target="x86_64")
        splash = self._snapshot(package, "splash", ticks=1)
        ready = self._snapshot(package, "ready", ticks=40)
        self.assertNotEqual(splash, ready,
                            "tick 1 must still show the splash, tick 40 the UI")


if __name__ == "__main__":
    unittest.main()
