"""Tests for the Multi-Screen UI demo (examples/multiscreen-ui-qeapp-native).

Three screens share one app: Phone keypad, VPN dashboard (Home/Config/More)
and Calculator. Host runs use the x86_64 build (the manifest targets the arm64
phone) and read the PPM snapshot.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source drives qeaf_fonts.h and qeaf_visual_feedback.h;
  * headless snapshots: digits change the dialer, the call action logs the
    number, the VPN tabs and outbound row change the frame, and the calculator
    computes 7 + 5 = 12 (logged).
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

KEY_X0, KEY_Y0, KEY_W, KEY_H, KEY_GX, KEY_GY = 36, 230, 208, 118, 12, 14
CALC_X0, CALC_Y0, CALC_STEP, CALC_R = 90, 400, 180, 76


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


def phone_key(index):
    col, row = index % 3, index // 3
    return tap(KEY_X0 + col * (KEY_W + KEY_GX) + KEY_W // 2,
               KEY_Y0 + row * (KEY_H + KEY_GY) + KEY_H // 2)


def calc_key(index):
    col, row = index % 4, index // 4
    return tap(CALC_X0 + col * CALC_STEP, CALC_Y0 + row * (CALC_STEP - 12))


class MultiScreenTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="multiscreen-")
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
                                 / "multiscreen-ui.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_fonts_and_visual_feedback(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_fonts.h"',
                       '#include "qeaf_visual_feedback.h"',
                       "qeaf_fonts_draw_text(",
                       "qeaf_vf_touch_begin(",
                       "qeaf_vf_touch_end(",
                       "qeaf_vf_touch_paint(",
                       "draw_phone(", "draw_vpn(", "draw_calc("):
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
        baseline, base_log = self._snapshot(package, "baseline")
        self.assertIn("multiscreen-ui: start", base_log)

        digits, _ = self._snapshot(
            package, "digits", phone_key(0) + ";" + phone_key(4))
        self.assertNotEqual(digits, baseline)

        call, log = self._snapshot(
            package, "call", phone_key(0) + ";" + phone_key(4) + ";" +
            tap(360, 830))
        self.assertNotEqual(call, digits)
        self.assertIn("phone: call 15", log)

        vpn, log = self._snapshot(package, "vpn", tap(360, 46))
        self.assertNotEqual(vpn, baseline)
        self.assertIn("ui: switch app", log)

        vpn_config, _ = self._snapshot(
            package, "vpn-config", tap(360, 46) + ";" + tap(360, 1450))
        self.assertNotEqual(vpn_config, vpn)

        vpn_more, _ = self._snapshot(
            package, "vpn-more", tap(360, 46) + ";" + tap(584, 1450))
        self.assertNotEqual(vpn_more, vpn)

        vpn_direct, _ = self._snapshot(
            package, "vpn-direct", tap(360, 46) + ";" + tap(360, 436))
        self.assertNotEqual(vpn_direct, vpn)

        calc, _ = self._snapshot(package, "calc", tap(588, 46))
        self.assertNotEqual(calc, baseline)

        result, log = self._snapshot(
            package, "calc-result",
            tap(588, 46) + ";" + calc_key(4) + ";" + calc_key(15) + ";" +
            calc_key(9) + ";" + calc_key(19))
        self.assertNotEqual(result, calc)
        self.assertIn("calc: result 12", log)


if __name__ == "__main__":
    unittest.main()
