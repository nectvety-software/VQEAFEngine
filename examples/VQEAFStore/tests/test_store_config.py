import importlib.util
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest import mock


PROJECT = Path(__file__).resolve().parents[1]
TEST_C = PROJECT / "tests" / "test_store_config.c"


class StoreConfigTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "project_compiler", PROJECT / "compiler" / "qecompile.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        cls.compiler, cls.sdk_path = launcher.load_compiler()
        cls.zig = cls.compiler.find_zig()

    def test_parse_and_validate_address_host_unit(self):
        with tempfile.TemporaryDirectory(prefix="store-config-test-") as temp:
            exe = Path(temp) / ("test_store_config.exe" if os.name == "nt"
                                else "test_store_config")
            cmd = [self.zig, "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
                   "-I", str(PROJECT / "src"), str(TEST_C), "-o", str(exe)]
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  encoding="utf-8", errors="replace")
            self.assertEqual(proc.returncode, 0,
                             "compile failed:\n" + proc.stderr + proc.stdout)
            run = subprocess.run([str(exe)], capture_output=True, text=True,
                                 encoding="utf-8", errors="replace", timeout=30)
            self.assertEqual(run.returncode, 0, run.stderr + run.stdout)
            self.assertIn("STORE_CONFIG_TEST_PASS", run.stdout)

    def test_build_define_flags_passthrough(self):
        env = {"VQEAF_CFLAGS": '-DSTORE_NET_HOST="192.168.1.20" -DSTORE_NET_PORT=8123'}
        with mock.patch.dict(os.environ, env, clear=False):
            cmd = self.compiler.native_compile_command(
                self.zig, "x86_64", PROJECT / "src" / "main.c",
                Path("main.o"), PROJECT)
        self.assertIn('-DSTORE_NET_HOST="192.168.1.20"', cmd)
        self.assertIn("-DSTORE_NET_PORT=8123", cmd)

    def test_packaged_default_config(self):
        conf = (PROJECT / "assets" / "store.conf").read_text(encoding="utf-8")
        self.assertIn("127.0.0.1:8099", conf)
        # The shipped config has no active host/port so compile-time -D
        # overrides and the 127.0.0.1:8099 fallback still apply by default.
        active = [line.strip() for line in conf.splitlines()
                  if line.strip() and not line.lstrip().startswith("#")]
        self.assertEqual(active, [])


if __name__ == "__main__":
    unittest.main()
