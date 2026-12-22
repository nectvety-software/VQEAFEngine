"""Tests for the Schedule sample (examples/datetime-picker-qeapp-native).

Uses both component libraries end to end:

  * the Date row opens qeaf_date_picker.h, the Time row opens
    qeaf_time_picker.h;
  * choosing a day, tapping a dial minute and pressing OK update the meeting;
  * Cancel returns to the untouched main screen;
  * the pencil enters edit mode even without a system IME.

Host runs use the x86_64 build (the manifest targets the arm64 phone).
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

DATE_ROW = (360, 225)
TIME_ROW = (360, 310)
DAY_20 = (445, 828)
PENCIL = (644, 376)
MINUTE_BOX = (417, 403)
DIAL_3 = (497, 797)
OK = (650, 1175)
CANCEL = (520, 1175)


def tap(x, y):
    return f"{x},{y},1;{x},{y},0"


class ScheduleTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="schedule-")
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
                                 / "schedule.qeapp")
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["architecture"], ["arm64"])
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, "arm64"), [])
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)

    def test_source_drives_both_picker_libraries(self):
        source = (self.project / "src" / "main.c").read_text(encoding="utf-8")
        for needle in ('#include "qeaf_date_picker.h"',
                       '#include "qeaf_time_picker.h"',
                       "qeaf_cal_touch_api(",
                       "qeaf_tp_touch_api(",
                       "qeaf_cal_edit_poll(",
                       "qeaf_tp_edit_poll(",
                       "qeaf_cal_edit_key(",
                       "qeaf_tp_edit_key(",
                       "qeaf_cal_draw(",
                       "qeaf_tp_draw("):
            self.assertIn(needle, source)

    def _snapshot(self, package, name, touches=None, ticks=30):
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
        baseline, log = self._snapshot(package, "baseline")
        self.assertIn("schedule: start", log)

        opened_date, log = self._snapshot(package, "date-open", tap(*DATE_ROW))
        self.assertNotEqual(opened_date, baseline)
        self.assertIn("schedule: date open", log)

        picked, _ = self._snapshot(
            package, "date-picked", tap(*DATE_ROW) + ";" + tap(*DAY_20))
        self.assertNotEqual(picked, opened_date)

        edited, log = self._snapshot(
            package, "date-edit", tap(*DATE_ROW) + ";" + tap(*PENCIL))
        self.assertNotEqual(edited, opened_date)
        self.assertIn("schedule: edit", log)

        confirmed, log = self._snapshot(
            package, "date-ok",
            tap(*DATE_ROW) + ";" + tap(*DAY_20) + ";" + tap(*OK))
        self.assertNotEqual(confirmed, baseline)
        self.assertIn("schedule: date", log)

        cancelled, _ = self._snapshot(
            package, "date-cancel", tap(*DATE_ROW) + ";" + tap(*CANCEL))
        self.assertEqual(cancelled, baseline,
                         "Cancel must leave the meeting untouched")

        opened_time, log = self._snapshot(package, "time-open", tap(*TIME_ROW))
        self.assertNotEqual(opened_time, baseline)
        self.assertIn("schedule: time open", log)

        dialed, _ = self._snapshot(
            package, "time-dial",
            tap(*TIME_ROW) + ";" + tap(*MINUTE_BOX) + ";" + tap(*DIAL_3))
        self.assertNotEqual(dialed, opened_time)

        time_ok, log = self._snapshot(
            package, "time-ok",
            tap(*TIME_ROW) + ";" + tap(*MINUTE_BOX) + ";" + tap(*DIAL_3) +
            ";" + tap(*OK))
        self.assertIn("schedule: time", log)


if __name__ == "__main__":
    unittest.main()
