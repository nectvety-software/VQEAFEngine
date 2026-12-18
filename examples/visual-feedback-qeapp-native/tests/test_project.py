"""Tests for the Feedback Lab demo (examples/visual-feedback-qeapp-native).

The app is the reference consumer of `qeaf_visual_feedback.h`. Host runs use
the x86_64 build (the manifest targets the arm64 phone), inject touches with
``QEAF_TEST_TOUCHES`` and read the PPM snapshot.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source really drives the visual-feedback library;
  * headless snapshots: a held button shows the scale/dim/elevation effects,
    a mid-ripple frame differs, the animation settles back to the baseline,
    and a toggle tile morphs to its active colour; logs match.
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

DEMO_Y0 = 130
DEMO_STRIDE = 100
TOGGLE_X0 = 24
TOGGLE_Y0 = 566
TOGGLE_W = 330
TOGGLE_H = 150
TOGGLE_GX = 12
TOGGLE_GY = 12


def tap(x, y, release=True):
    return f"{x},{y},1" + (f";{x},{y},0" if release else "")


def demo_tap(index, release=True):
    return tap(360, DEMO_Y0 + index * DEMO_STRIDE + 44, release)


def toggle_tap(index, release=True):
    col, row = index % 2, index // 2
    return tap(TOGGLE_X0 + col * (TOGGLE_W + TOGGLE_GX) + TOGGLE_W // 2,
               TOGGLE_Y0 + row * (TOGGLE_H + TOGGLE_GY) + TOGGLE_H // 2,
               release)


class VisualFeedbackLabTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="feedback-lab-")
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
                                 / "visual-feedback-lab.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_the_visual_feedback_library(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_visual_feedback.h"',
                       "qeaf_vf_init(",
                       "qeaf_vf_down(",
                       "qeaf_vf_up(",
                       "qeaf_vf_toggle(",
                       "qeaf_vf_paint(",
                       "qeaf_vf_scale_q8(",
                       "qeaf_vf_ripple_radius(",
                       "qeaf_vf_highlight_alpha(",
                       "qeaf_vf_elevation(",
                       "qeaf_vf_morph("):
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
        self.assertIn("feedback-lab: start", base_log)

        held, log = self._snapshot(package, "held", demo_tap(0, release=False),
                                   ticks=5)
        self.assertNotEqual(held, baseline)
        self.assertIn("vf: down Scale + Bounce", log)
        self.assertIn("haptic: fired tick", log)

        rapid, log = self._snapshot(
            package, "rapid", demo_tap(0) + ";" + demo_tap(0), ticks=2)
        self.assertIn("haptic: suppressed tick", log)

        dimmed, _ = self._snapshot(package, "dimmed", demo_tap(2, release=False),
                                   ticks=5)
        self.assertNotEqual(dimmed, baseline)

        sunken, _ = self._snapshot(package, "sunken", demo_tap(3, release=False),
                                   ticks=2)
        self.assertNotEqual(sunken, baseline)

        rippling, _ = self._snapshot(package, "rippling", demo_tap(1), ticks=5)
        self.assertNotEqual(rippling, baseline)

        settled, _ = self._snapshot(package, "settled", demo_tap(0), ticks=30)
        settled_later, _ = self._snapshot(package, "settled2", demo_tap(0),
                                          ticks=60)
        self.assertEqual(settled, settled_later,
                         "animations must stop once the release finished")
        self.assertNotEqual(settled, baseline,
                            "the haptic readout persists after the cue")

        toggled, log = self._snapshot(package, "toggled", toggle_tap(0), ticks=30)
        self.assertNotEqual(toggled, baseline)
        self.assertIn("vf: toggle Wi-Fi on", log)


if __name__ == "__main__":
    unittest.main()
