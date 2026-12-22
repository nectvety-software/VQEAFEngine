"""Tests for Night Racer (examples/night-racer-qeapp-native).

A 3D night city racing game on qeaf_game3d.h. Host runs use the x86_64 build
(the manifest targets the arm64 phone) and read the PPM snapshot.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source drives qeaf_game3d, qeaf_fonts and qeaf_visual_feedback;
  * headless snapshots: throttle changes the frame, steering changes it again,
    braking differs from full throttle, reset logs;
  * the app's own render timer stays inside the frame budget.
"""
import hashlib
import importlib.util
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile


PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
HOST = REPO / "sdk" / "simulator" / "win32" / "build" / "qeaf-run-host.exe"

ACCEL = (200, 500)
BRAKE = (200, 700)
LEFT = (100, 600)
RESET = (1438, 130)


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


def hold(x, y):
    return f"{x},{y},1"


class NightRacerTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="night-racer-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["abi_version"], 8)
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["orientation"], "landscape")
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertEqual(self.qen.validate_module(module, "arm64"), [])

    def test_release_and_debug_packages(self):
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder
                                 / "night-racer.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_the_engine_and_ui_libraries(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_game3d.h"',
                       '#include "qeaf_fonts.h"',
                       '#include "qeaf_visual_feedback.h"',
                       "qeaf_g3_begin(",
                       "qeaf_g3_draw_mesh(",
                       "qeaf_g3_draw_billboards(",
                       "qeaf_fonts_draw_text(",
                       "qeaf_vf_touch_begin(",
                       "update_race(",
                       "render();"):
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
                              timeout=180)
        self.assertEqual(proc.returncode, 0,
                         "host failed for %s\n%s\n%s"
                         % (name, proc.stdout, proc.stderr))
        raw = snapshot.read_bytes()
        return hashlib.sha256(raw).hexdigest(), proc.stdout + proc.stderr

    @unittest.skipUnless(HOST.is_file(), "qeaf-run-host.exe not built")
    def test_headless_snapshots_and_budget(self):
        package = self.compiler.compile_project(self.project, "release", self.sdk,
                                                target="x86_64")
        baseline, base_log = self._snapshot(package, "baseline")
        self.assertIn("racer: start", base_log)

        throttled, log = self._snapshot(package, "throttled", hold(*ACCEL),
                                        ticks=60)
        self.assertNotEqual(throttled, baseline)

        steered, _ = self._snapshot(
            package, "steered", hold(*ACCEL) + ";" + hold(*LEFT), ticks=60)
        self.assertNotEqual(steered, throttled,
                            "steering must change the driven line")

        braked, _ = self._snapshot(
            package, "braked", hold(*ACCEL) + ";" + hold(*BRAKE), ticks=30)
        accel_only, _ = self._snapshot(package, "accel-only", hold(*ACCEL),
                                        ticks=30)
        self.assertNotEqual(braked, accel_only,
                            "brake must change the speed")

        _, reset_log = self._snapshot(package, "reset",
                                       tap(*RESET) + ";" + hold(*ACCEL),
                                       ticks=2)
        self.assertIn("racer: reset", reset_log)

        frames = int(re.search(r"racer frames (\d+)", log).group(1))
        render_ms = int(re.search(r"racer render_ms (\d+)", log).group(1))
        average = render_ms / frames
        p95 = int(re.search(r"racer fps p95 (\d+)", log).group(1))
        self.assertIn("racer fps pass 1", log)
        self.assertLessEqual(p95, 16)
        print(f"\nNight Racer: {average:.2f} ms/frame, p95 {p95} ms")
        self.assertLess(average, 8.0, f"render {average:.2f} ms/frame over budget")


if __name__ == "__main__":
    unittest.main()
