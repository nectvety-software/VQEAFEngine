"""Tests for Shore Lab (examples/shore-ui-qeapp-native).

Reference consumer of `qeaf_shore.h`. Host runs use the x86_64 build (the
manifest targets the arm64 phone) and read the PPM snapshot.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source drives the ShoreUI model core;
  * headless snapshots: tab changes, tide scrubbing, timeline seek, feed add,
    brightness/theme changes and keypad digit/invalid/commit all change the
    frame; logs carry the keypad verdict.
"""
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

NAV_Y = 1476
NAV_COAST = (136, NAV_Y)
NAV_LIGHT = (360, NAV_Y)
NAV_INPUT = (584, NAV_Y)
THEME_DEEP = (272, 88)
TIDE_CURVE = (400, 370)
TIMELINE_CURVE = (360, 600)
FEED_ADD = (536, 846)
LIGHT_BRIGHTNESS = (500, 246)
LIGHT_TEMPERATURE = (200, 346)
LIGHT_POWER = (614, 160)
KEY_5 = (360, 454)
KEY_DEL = (148, 748)
KEY_SIGN = (572, 654)
KEY_OK = (572, 748)


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


class ShoreLabTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="shore-lab-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["abi_version"], 8)
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertEqual(self.qen.validate_module(module, "arm64"), [])

    def test_release_and_debug_packages(self):
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder
                                 / "shore-lab.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_the_shore_model(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_shore.h"',
                       "qeaf_shore_tide(",
                       "qeaf_shore_tide_level(",
                       "qeaf_shore_timeline_seek(",
                       "qeaf_shore_feed_push(",
                       "qeaf_shore_light_warm(",
                       "qeaf_shore_keypad_commit(",
                       "qeaf_shore_layout(",
                       "qeaf_shore_theme("):
            self.assertIn(needle, source)

    def _snapshot(self, package, name, touches=None, ticks=2):
        snapshot = Path(self.temp.name) / (name + ".ppm")
        env = os.environ.copy()
        env["QEAF_HEADLESS"] = "1"
        env["QEAF_SNAPSHOT"] = str(snapshot)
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
                         "host failed for %s\n%s\n%s"
                         % (name, proc.stdout, proc.stderr))
        raw = snapshot.read_bytes()
        return hashlib.sha256(raw).hexdigest(), proc.stdout + proc.stderr

    @unittest.skipUnless(HOST.is_file(), "qeaf-run-host.exe not built")
    def test_headless_snapshots(self):
        package = self.compiler.compile_project(self.project, "release", self.sdk,
                                                target="x86_64")
        coast, log = self._snapshot(package, "coast")
        self.assertIn("shore-lab: start", log)

        scrubbed, _ = self._snapshot(package, "tide", tap(*TIDE_CURVE))
        self.assertNotEqual(scrubbed, coast)

        sought, _ = self._snapshot(package, "timeline", tap(*TIMELINE_CURVE))
        self.assertNotEqual(sought, coast)

        fed, _ = self._snapshot(package, "feed", tap(*FEED_ADD))
        self.assertNotEqual(fed, coast)

        deep, _ = self._snapshot(package, "theme", tap(*THEME_DEEP))
        self.assertNotEqual(deep, coast)

        light, _ = self._snapshot(package, "light", tap(*NAV_LIGHT))
        self.assertNotEqual(light, coast)
        dimmed, _ = self._snapshot(
            package, "dimmed", tap(*NAV_LIGHT) + ";" + tap(*LIGHT_BRIGHTNESS))
        self.assertNotEqual(dimmed, light)
        tempered, _ = self._snapshot(
            package, "tempered", tap(*NAV_LIGHT) + ";" + tap(*LIGHT_TEMPERATURE))
        self.assertNotEqual(tempered, light)
        off, _ = self._snapshot(
            package, "off", tap(*NAV_LIGHT) + ";" + tap(*LIGHT_POWER))
        self.assertNotEqual(off, light)

        entry, _ = self._snapshot(package, "input", tap(*NAV_INPUT))
        self.assertNotEqual(entry, coast)
        typed, _ = self._snapshot(
            package, "typed",
            tap(*NAV_INPUT) + ";" + tap(*KEY_DEL) + ";" + tap(*KEY_5))
        self.assertNotEqual(typed, entry)

        invalid, log = self._snapshot(
            package, "invalid",
            tap(*NAV_INPUT) + ";" + tap(*KEY_SIGN) + ";" + tap(*KEY_OK))
        self.assertIn("shore: reject", log)

        accepted, log = self._snapshot(
            package, "accepted", tap(*NAV_INPUT) + ";" + tap(*KEY_OK))
        self.assertIn("shore: commit -1230", log)


if __name__ == "__main__":
    unittest.main()
