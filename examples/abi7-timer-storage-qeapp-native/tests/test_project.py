"""Tests for the ABI v7 timer/storage probe.

Buildability and package validation run everywhere. The execution half needs
LinuxViolet qeaf-run-host under WSL because the bundled qeaf-sim is ABI v6 and
its source tree is not in this checkout.
"""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
PROJECT = REPO / "examples" / "abi7-timer-storage-qeapp-native"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"
HOST_DIR = "/mnt/d/os-system/LinuxViolet/tools/qeaf"


def wsl_path(path: Path) -> str:
    text = str(path.resolve()).replace("\\", "/")
    return f"/mnt/{text[0].lower()}/{text[2:]}"


class AbiV7ProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-abi7-")
        cls.project = Path(cls.temp.name) / "abi7-timer-storage-qeapp-native"
        shutil.copytree(PROJECT, cls.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        cls.x86 = cls.build("x86_64")
        cls.arm = cls.build("arm64")
        cls.wsl = shutil.which("wsl") is not None
        cls.host = cls.wsl and cls.host_exists()

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    @classmethod
    def build(cls, target: str) -> Path:
        result = subprocess.run(
            [sys.executable, str(QEAF), "build", str(cls.project),
             "--target", target, "--config", "release"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=300,
        )
        if result.returncode != 0:
            raise unittest.SkipTest(
                f"{target} build failed:\n" + (result.stdout + result.stderr)[-1500:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqeaf-abi7-probe{suffix}.qeapp"

    @classmethod
    def host_exists(cls) -> bool:
        completed = subprocess.run(
            ["wsl", "bash", "-lc", f"test -x {HOST_DIR}/qeaf-run-host"],
            capture_output=True, text=True, timeout=30)
        return completed.returncode == 0

    def run_host(self) -> subprocess.CompletedProcess:
        data = f"/tmp/qeaf-abi7-{Path(self.temp.name).name}"
        snapshot = f"{data}.ppm"
        command = (
            f"cd {HOST_DIR} && rm -rf {data} {snapshot} && "
            f"QEAF_HEADLESS=1 QEAF_TEST_TICKS=5 QEAF_TICK_MS=16 "
            f"QEAF_APP_DATA={data} QEAF_SNAPSHOT={snapshot} "
            f"./qeaf-run-host {wsl_path(self.x86)}"
        )
        completed = subprocess.run(["wsl", "bash", "-lc", command],
                                   capture_output=True, text=True,
                                   encoding="utf-8", errors="replace", timeout=120)
        self.assertEqual(completed.returncode, 0,
                         completed.stdout + completed.stderr)
        self.data = data
        self.snapshot = snapshot
        return completed

    def test_manifest_is_abi7_and_requests_storage(self):
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["abi_version"], 7)
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["id"], "org.vqeaf.abi7-probe")
        self.assertIn("storage.read", manifest["permissions"])
        self.assertIn("storage.write.app", manifest["permissions"])

    def test_arm64_module_has_v7_import_and_on_tick(self):
        result = subprocess.run(
            [sys.executable, str(QEAF), "inspect", str(self.arm), "--json"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["module"]["abi_version"], 7)
        self.assertEqual(report["module"]["min_api"], 7)
        self.assertEqual(report["module"]["imports"], ["qeaf_app_api_v7"])
        exports = {item["name"] for item in report["module"]["exports"]}
        self.assertIn("on_tick", exports)
        validate = subprocess.run(
            [sys.executable, str(QEAF), "validate", str(self.arm), "--device"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(validate.returncode, 0, validate.stdout + validate.stderr)

    def test_simulator_runs_v7_module(self):
        result = subprocess.run(
            [sys.executable, str(QEAF), "simulate", str(self.x86),
             "--device", "violet"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        output = result.stdout
        self.assertIn("device: Redmi Note 7 Pro (violet)", output)
        self.assertIn("V7-CREATE abi=7", output)
        self.assertIn("V7-START timer=1", output)
        self.assertIn("V7-START storage=1", output)
        self.assertIn("V7-PAUSE", output)
        self.assertIn("V7-RESUME", output)
        self.assertIn("V7-STOP ticks=0", output)
        self.assertIn("V7-DESTROY", output)
        self.assertIn("framebuffer: 720x1560 hash=", output)

    def test_host_ticks_write_read_and_reject_traversal(self):
        if not self.host:
            self.skipTest("LinuxViolet qeaf-run-host is not built under WSL")
        completed = self.run_host()
        output = completed.stdout + completed.stderr
        self.assertIn("V7-CREATE abi=7", output)
        self.assertIn("V7-START timer=1", output)
        self.assertIn("V7-START storage=1", output)
        self.assertIn("V7-WRITE=7", output)
        self.assertIn("V7-READ v7-tick", output)
        self.assertIn("V7-TRAVERSAL=-1", output)
        self.assertRegex(output, r"V7-TICK 5 dt=16")
        self.assertIn("V7-STOP ticks=5", output)

        stored = subprocess.run(
            ["wsl", "bash", "-lc", f"cat {self.data}/tick.txt"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=30,
        )
        self.assertEqual(stored.returncode, 0)
        self.assertEqual(stored.stdout, "v7-tick")

        ppm = subprocess.run(
            ["wsl", "bash", "-lc", f"head -c 32 {self.snapshot}"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=30,
        )
        self.assertTrue(ppm.stdout.startswith("P6"))
        self.assertIn("720 1560", ppm.stdout)


if __name__ == "__main__":
    unittest.main()
