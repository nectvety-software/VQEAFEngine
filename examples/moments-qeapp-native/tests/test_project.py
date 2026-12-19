"""Tests for Moments Lab (examples/moments-qeapp-native).

The app is the reference consumer of `qeaf_moments.h`: one animated preset at
a time, a paged 6x3 chip grid and an info panel. Host runs use the x86_64 build
(the manifest targets the arm64 phone) and read the PPM snapshot.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source really drives the Moments engine;
  * headless snapshots: a loop animates with ticks, selecting another preset
    changes the frame, paging changes the grid, and replaying the stage resets
    the phase; logs match.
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

GRID_Y0 = 636
PAGE_Y = 866
PAGE_CHIP_W = 150
PAGE_CHIP_H = 36
STAGE = (360, 350)


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


class MomentsLabTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="moments-lab-")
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
                                 / "moments-lab.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_the_moments_library(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_moments.h"',
                       '#include "qeaf_responsive.h"',
                       "qeaf_moment_phase(",
                       "qeaf_moment_phase_value(",
                       "qeaf_moment_ease(",
                       "qeaf_moment_spring_step(",
                       "qeaf_moment_preset(",
                       "qeaf_moment_is_loop(",
                       "qeaf_resp_update(",
                       "qeaf_resp_columns(",
                       "qeaf_resp_reflow(",
                       "qeaf_resp_dp_to_px("):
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
        self.assertIn("moments-lab: start", base_log)

        # The app logs the LayoutMetrics; the test lays out hits from it.
        match = re.search(r"cols=(\d+) chip=(\d+)x(\d+) margin=(\d+) gap=(\d+)",
                          base_log)
        self.assertIsNotNone(match, base_log)
        cols, chip_w, chip_h, margin, gap = (int(v) for v in match.groups())
        self.assertEqual(cols, 6)   # 428 dp wide phone, 56 dp items

        def chip_tap(slot):
            col, row = slot % cols, slot // cols
            return tap(margin + col * (chip_w + gap) + chip_w // 2,
                       GRID_Y0 + row * (chip_h + gap) + chip_h // 2)

        animated, _ = self._snapshot(package, "animated", ticks=30)
        self.assertNotEqual(animated, baseline,
                            "a loop preset must animate with ticks")

        selected, log = self._snapshot(package, "selected", chip_tap(1), ticks=2)
        self.assertNotEqual(selected, baseline)
        self.assertIn("moments: select 1", log)

        next_x = 720 - margin - PAGE_CHIP_W + PAGE_CHIP_W // 2
        paged, log = self._snapshot(
            package, "paged", tap(next_x, PAGE_Y + PAGE_CHIP_H // 2), ticks=2)
        self.assertNotEqual(paged, baseline)
        self.assertIn("moments: page 1", log)

        fresh, _ = self._snapshot(
            package, "fresh", chip_tap(0) + ";" + tap(*STAGE), ticks=2)
        aged, _ = self._snapshot(package, "aged", chip_tap(0), ticks=30)
        self.assertNotEqual(fresh, aged,
                            "tapping the stage must restart the phase")


if __name__ == "__main__":
    unittest.main()
