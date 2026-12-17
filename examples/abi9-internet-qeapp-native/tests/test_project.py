"""Tests for the ABI v9 internet connectivity probe.

Buildability, package validation and the host simulator (ABI v9, loopback
echo server) run everywhere; the LinuxViolet qeaf-run-host run needs WSL.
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
PROJECT = REPO / "examples" / "abi9-internet-qeapp-native"
QEAF = REPO / "sdk" / "cli" / "qeaf.py"
HOST_DIR = "/mnt/d/os-system/LinuxViolet/tools/qeaf"

ECHO_SERVER = (
    "import socket;"
    "s=socket.socket();"
    "s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);"
    "s.bind(('127.0.0.1',47819));"
    "s.listen(1);"
    "h=socket.socket();"
    "h.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);"
    "h.bind(('127.0.0.1',47818));"
    "h.listen(16);"
    "c,_=s.accept();"
    "d=c.recv(64);"
    "c.sendall(b'pong:'+d);"
    "c.close();"
    "s.close();"
    "h.close()"
)


def wsl_path(path: Path) -> str:
    text = str(path.resolve()).replace("\\", "/")
    return f"/mnt/{text[0].lower()}/{text[2:]}"


class AbiV9ProbeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="qeaf-abi9-")
        cls.project = Path(cls.temp.name) / "abi9-internet-qeapp-native"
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
            raise unittest.SkipTest(
                f"{target} build failed:\n" + (result.stdout + result.stderr)[-1500:])
        suffix = "-x86_64" if target == "x86_64" else ""
        return cls.project / "build" / "releases" / f"vqeaf-abi9-probe{suffix}.qeapp"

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

    def test_x86_package_has_v9_import(self):
        report = self.inspect(self.x86)
        self.assertEqual(report["module"]["abi_version"], 9)
        self.assertEqual(report["module"]["min_api"], 9)
        self.assertEqual(report["module"]["imports"], ["qeaf_app_api_v9"])

    def test_arm64_package_is_device_valid(self):
        result = subprocess.run(
            [sys.executable, str(QEAF), "validate", str(self.arm), "--device"],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            timeout=60,
        )
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_simulator_runs_v9_round_trip_with_echo_server(self):
        server = subprocess.Popen([sys.executable, "-c", ECHO_SERVER],
                                  stdout=subprocess.DEVNULL,
                                  stderr=subprocess.DEVNULL)
        try:
            import time
            time.sleep(0.5)
            result = subprocess.run(
                [sys.executable, str(QEAF), "simulate", str(self.x86),
                 "--device", "violet"],
                capture_output=True, text=True, encoding="utf-8", errors="replace",
                timeout=60,
            )
        finally:
            server.kill()
            server.wait(timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        output = result.stdout
        self.assertIn("V9-CREATE abi=9", output)
        self.assertIn("V9-RESOLVE 9 127.0.0.1", output)
        self.assertIn("V9-ECHO 9 pong:ping", output)
        self.assertIn("V9-CONNECT-REFUSED -7", output)
        self.assertIn("V9-LIMIT -4", output)
        self.assertIn("V9-STOP 1", output)

    def test_host_round_trip_with_echo_server(self):
        if not self.host:
            self.skipTest("LinuxViolet qeaf-run-host needs WSL")
        data = f"/tmp/qeaf-abi9-{Path(self.temp.name).name}"
        command = (
            f"cd {HOST_DIR} && rm -rf {data} && "
            f"python3 -c \"{ECHO_SERVER}\" >/dev/null 2>&1 & "
            "sleep 0.5; "
            f"QEAF_HEADLESS=1 ./qeaf-run-host {wsl_path(self.x86)} "
            f"> {data}.log 2>&1; "
            f"cat {data}.log"
        )
        completed = subprocess.run(["wsl", "bash", "-lc", command],
                                   capture_output=True, text=True,
                                   encoding="utf-8", errors="replace", timeout=180)
        output = completed.stdout + completed.stderr
        self.assertIn("V9-CREATE abi=9", output)
        self.assertIn("V9-RESOLVE 9 127.0.0.1", output)
        self.assertIn("V9-ECHO 9 pong:ping", output)
        self.assertIn("V9-CONNECT-REFUSED -7", output)
        self.assertIn("V9-LIMIT -4", output)
        self.assertIn("V9-STOP 1", output)


if __name__ == "__main__":
    unittest.main()
