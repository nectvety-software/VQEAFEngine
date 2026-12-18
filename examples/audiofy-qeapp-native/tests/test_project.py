"""Tests for the Audiofy model demo (examples/audiofy-qeapp-native).

The app is the reference consumer of `qeaf_audiofy.h`: a queue, a transport
that advances with ticks, track chips and settings chips. The host runs the
x86_64 build (the manifest targets the arm64 phone), injects touches with
``QEAF_TEST_TOUCHES`` and reads the PPM snapshot from ``QEAF_SNAPSHOT``.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source really drives the Audiofy library (not a hand-rolled copy);
  * headless snapshots: play changes the frame, play+pause returns to the
    baseline, next/queue/track/settings each change it, and touch lock ignores
    the transport;
  * log lines prove the state changes the snapshots imply.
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

# Layout mirrored from src/main.c (canvas 720x1560).
PLAY = (288, 520)
NEXT = (408, 520)
QUEUE_ROW_Y = 618
QUEUE_ROW_H = 76
QUEUE_GAP = 6
TRACK_Y = 1032
TRACK_CHIP_W = 208
TRACK_CHIP_H = 44
TRACK_GAP = 14
SET_Y0 = 1112
SET_CHIP_W = 336
SET_CHIP_H = 52
SET_GAP_X = 12
SET_GAP_Y = 8


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


def queue_tap(row):
    return tap(360, QUEUE_ROW_Y + row * (QUEUE_ROW_H + QUEUE_GAP) + QUEUE_ROW_H // 2)


def track_tap(index):
    return tap(24 + index * (TRACK_CHIP_W + TRACK_GAP) + TRACK_CHIP_W // 2,
               TRACK_Y + TRACK_CHIP_H // 2)


def setting_tap(index):
    col, row = index % 2, index // 2
    return tap(24 + col * (SET_CHIP_W + SET_GAP_X) + SET_CHIP_W // 2,
               SET_Y0 + row * (SET_CHIP_H + SET_GAP_Y) + SET_CHIP_H // 2)


class AudiofyProjectTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="audiofy-project-")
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
                                 / "audiofy-qeapp.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    self.assertEqual(manifest["entry"], "native/arm64/app.qen")
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_the_audiofy_library(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_audiofy.h"',
                       "qeaf_afy_init(",
                       "qeaf_afy_enqueue(",
                       "qeaf_afy_advance(",
                       "qeaf_afy_select_track(",
                       "qeaf_afy_disable_subtitles(",
                       "qeaf_afy_set_repeat(",
                       "qeaf_afy_set_shuffle(",
                       "qeaf_afy_set_speed(",
                       "qeaf_afy_set_resize(",
                       "qeaf_afy_set_eq(",
                       "qeaf_afy_toggle_touch_lock("):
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
        # The manifest targets the phone; the host executes x86_64 only.
        package = self.compiler.compile_project(self.project, "release", self.sdk,
                                                target="x86_64")

        baseline, _ = self._snapshot(package, "baseline")
        playing, play_log = self._snapshot(package, "playing",
                                           tap(*PLAY), ticks=30)
        self.assertNotEqual(playing, baseline)
        self.assertIn("audiofy: play", play_log)

        paused, _ = self._snapshot(package, "paused",
                                   tap(*PLAY) + ";" + tap(*PLAY), ticks=30)
        self.assertEqual(paused, baseline)

        following, _ = self._snapshot(package, "next", tap(*NEXT))
        self.assertNotEqual(following, baseline)

        selected, select_log = self._snapshot(package, "queue", queue_tap(2))
        self.assertNotEqual(selected, baseline)
        self.assertIn("audiofy: select 2", select_log)

        track, _ = self._snapshot(package, "track", track_tap(1))
        self.assertNotEqual(track, baseline)

        setting, _ = self._snapshot(package, "setting", setting_tap(0))
        self.assertNotEqual(setting, baseline)

        locked, _ = self._snapshot(package, "locked", setting_tap(5))
        locked_play, locked_log = self._snapshot(
            package, "locked-play", setting_tap(5) + ";" + tap(*PLAY), ticks=30)
        self.assertEqual(locked_play, locked)
        self.assertNotIn("audiofy: play", locked_log)


if __name__ == "__main__":
    unittest.main()
