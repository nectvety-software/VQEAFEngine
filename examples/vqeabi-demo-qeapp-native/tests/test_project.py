"""Tests for the VQGraphies/VQEABI demo (ABI v9, bundled library).

Buildability, package validation and the simulator refusal run everywhere.
The execution half needs LinuxViolet qeaf-run-host under WSL because the
bundled qeaf-sim is ABI v6 and cannot load an ABI v9 module.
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
PROJECT = REPO / "examples" / "vqeabi-demo-qeapp-native"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"
HOST_DIR = "/mnt/d/os-system/LinuxViolet/tools/qeaf"


def wsl_path(path: Path) -> str:
    text = str(path.resolve()).replace("\\", "/")
    return f"/mnt/{text[0].lower()}/{text[2:]}"


class VqGraphiesDemoTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-vqeabi-")
        cls.project = Path(cls.temp.name) / "vqeabi-demo-qeapp-native"
        shutil.copytree(PROJECT, cls.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        cls.x86 = cls.build("x86_64")
        cls.arm = cls.build("arm64")
        cls.host = cls.host_exists()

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
            raise AssertionError(
                f"{target} build failed:/n" + (result.stdout + result.stderr)[-2000:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqgraphies-demo{suffix}.qeapp"

    @classmethod
    def host_exists(cls) -> bool:
        if shutil.which("wsl") is None:
            return False
        try:
            completed = subprocess.run(
                ["wsl", "bash", "-lc", f"test -x {HOST_DIR}/qeaf-run-host"],
                capture_output=True, text=True, timeout=30)
        except (OSError, subprocess.SubprocessError):
            return False
        return completed.returncode == 0

    def inspect(self, package: Path) -> dict:
        result = subprocess.run(
            [sys.executable, str(QEAF), "inspect", str(package), "--json"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        return json.loads(result.stdout)

    def test_manifest_is_abi9_and_requests_internet(self):
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["abi_version"], 9)
        self.assertIn("net.internet", manifest["permissions"])
        packaging = json.loads(
            (PROJECT / "packaging" / "package.json").read_text(encoding="utf-8"))
        self.assertEqual(packaging.get("libraries"), ["vqgraphies"])

    def test_library_is_bundled_in_the_repo(self):
        root = REPO / "libs" / "vqgraphies"
        self.assertTrue((root / "include" / "vqeabi" / "vqeabi.h").is_file())
        self.assertTrue((root / "src" / "vqeabi.c").is_file())
        self.assertTrue((root / "engine" / "vqe.c").is_file())
        self.assertTrue(
            (root / "engine" / "fonts" / "Montserrat-Medium.ttf").is_file())

    def test_x86_package_links_vqg_and_v9(self):
        report = self.inspect(self.x86)
        module = report["module"]
        self.assertEqual(module["abi_version"], 9)
        self.assertEqual(module["min_api"], 9)
        self.assertEqual(module["imports"], ["qeaf_app_api_v9"])
        self.assertEqual(module["arch"], "x86_64")
        names = {entry["name"] for entry in module["exports"]}
        self.assertTrue(
            {"create", "start", "pause", "resume", "stop", "destroy",
             "on_input", "on_tick"} <= names)
        # VQEABI's default lifecycle exports + the embedded Montserrat TTF
        # (243180 bytes) prove the library and font really were linked.
        self.assertGreater(module["rodata_size"], 243180)

    def test_arm64_package_is_device_valid(self):
        result = subprocess.run(
            [sys.executable, str(QEAF), "validate", str(self.arm), "--device"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_simulator_runs_v9_demo(self):
        result = subprocess.run(
            [sys.executable, str(QEAF), "simulate", str(self.x86),
             "--device", "violet"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        output = result.stdout
        self.assertIn("vqg demo: create", output)
        self.assertIn("vqg demo: font mounted: Montserrat-Medium.ttf", output)
        self.assertIn("vqg-demo: ui card@", output)
        self.assertIn("vqg-demo: localhost -> 127.0.0.1 (ABI v9)", output)
        self.assertIn("framebuffer: 720x1560 hash=", output)

    def test_host_run_logs_page_and_net_resolve(self):
        if not self.host:
            self.skipTest("LinuxViolet qeaf-run-host needs WSL")
        completed = subprocess.run(
            ["wsl", "bash", "-lc",
             f"cd {HOST_DIR} && QEAF_HEADLESS=1 ./qeaf-run-host "
             f"{wsl_path(self.x86)} 2>&1"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=180)
        output = completed.stdout + completed.stderr
        self.assertIn("vqg demo: create", output)
        self.assertIn("vqg demo: font mounted: Montserrat-Medium.ttf", output)
        self.assertIn("vqg demo: started", output)
        self.assertIn("vqg-demo: ui card@", output)
        self.assertIn("vqg-demo: localhost -> 127.0.0.1 (ABI v9)", output)


if __name__ == "__main__":
    unittest.main()
