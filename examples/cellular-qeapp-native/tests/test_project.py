"""Tests for the Carrier Lab demo (examples/cellular-qeapp-native).

The app is the reference consumer of `qeaf_cellular.h` and of the QMI /
modem-step / call / MBHC vocabulary shared with the Redmi Note 7 Pro driver
stack. Host runs use the x86_64 build (the manifest targets the arm64 phone),
inject touches with ``QEAF_TEST_TOUCHES`` and read the PPM snapshot.

What is covered:
  * manifest/module are valid and the committed arm64 module matches;
  * release and debug packages build for the device target;
  * the source really drives the cellular library;
  * headless snapshots: airplane, roaming, data, IMS, dial, jack routing and a
    second of connected time each change the frame; action logs match.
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

ACTION_Y = 610
ACTION_W = 216
ACTION_H = 54
ACTION_GX = 12
ACTION_GY = 8
NET_ROW_Y = 462
NET_ROW_H = 64
NET_GAP = 6
CHIP_Y = 864
CHIP_W = 160
CHIP_H = 42
CHIP_GAP = 8


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


def action_tap(index):
    col, row = index % 3, index // 3
    return tap(24 + col * (ACTION_W + ACTION_GX) + ACTION_W // 2,
               ACTION_Y + row * (ACTION_H + ACTION_GY) + ACTION_H // 2)


def network_tap(row):
    return tap(360, NET_ROW_Y + row * (NET_ROW_H + NET_GAP) + NET_ROW_H // 2)


def chip_tap(index):
    return tap(24 + index * (CHIP_W + CHIP_GAP) + CHIP_W // 2,
               CHIP_Y + CHIP_H // 2)


class CellularLabTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="cellular-lab-")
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
                                 / "cellular-lab.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_the_cellular_library(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_cellular.h"',
                       "qeaf_cell_init(",
                       "qeaf_cell_register(",
                       "qeaf_cell_attach_data(",
                       "qeaf_cell_ims_register(",
                       "qeaf_cell_handover(",
                       "qeaf_cell_call_handle(",
                       "qeaf_cell_jack_classify(",
                       "qeaf_cell_apply_jack(",
                       "qeaf_cell_modem_step_name(",
                       "QEAF_CELL_QMI_UIM"):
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
        self.assertIn("carrier-lab: start", base_log)

        airplane, log = self._snapshot(package, "airplane", action_tap(0))
        self.assertNotEqual(airplane, baseline)
        self.assertIn("cell: airplane 1", log)

        roaming, log = self._snapshot(package, "roaming", network_tap(1))
        self.assertNotEqual(roaming, baseline)
        self.assertIn("cell: select roam", log)

        data, _ = self._snapshot(package, "data", action_tap(4))
        self.assertNotEqual(data, baseline)

        ims, _ = self._snapshot(package, "ims", action_tap(5))
        self.assertNotEqual(ims, baseline)

        dial, log = self._snapshot(package, "dial", action_tap(7))
        self.assertNotEqual(dial, baseline)
        self.assertIn("cell: dial", log)

        jack, _ = self._snapshot(package, "jack", chip_tap(1))
        self.assertNotEqual(jack, baseline)

        incoming, log = self._snapshot(
            package, "call", action_tap(8) + ";" + action_tap(8))
        self.assertNotEqual(incoming, baseline)
        self.assertIn("cell: incoming", log)
        self.assertIn("cell: answer", log)

        timed, _ = self._snapshot(package, "timed", ticks=70)
        self.assertNotEqual(timed, baseline)


if __name__ == "__main__":
    unittest.main()
