import importlib.util
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
PACKAGE = PROJECT / "dist" / "qeafjson-0.1.0.vqe"
VERSION = "0.1.0"


def resolve_sdk() -> Path:
    env = os.environ.get("VQEAF_SDK")
    candidates = [Path(env)] if env else []
    candidates += [parent / "sdk" / "cli" / "qeaf.py" for parent in PROJECT.parents]
    for raw in candidates:
        path = raw.expanduser()
        if path.is_file() and path.name == "qeaf.py":
            return path.parent.parent
        if (path / "tools" / "vqe.py").is_file():
            return path
    raise unittest.SkipTest("VQEAF SDK not found (set VQEAF_SDK)")


def load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class JsonLibraryTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sdk = resolve_sdk()
        cls.vqe = load_module("sdk_vqe", cls.sdk / "tools" / "vqe.py")
        cls.pack = load_module("json_pack", PROJECT / "tools" / "pack.py")
        cls.zig = cls.vqe.find_zig()
        cls.temp = tempfile.TemporaryDirectory(prefix="qeafjson-test-")
        cls.addClassCleanup(cls.temp.cleanup)
        cls.package = Path(cls.temp.name) / "qeafjson.vqe"
        rc = cls.pack.main(["--sdk", str(cls.sdk), "--out", str(cls.package)])
        if rc != 0:
            raise RuntimeError("pack failed")
        cls.tree = Path(cls.temp.name) / "tree"
        cls.vqe.extract_package(cls.package, cls.tree)

    def compile_probe(self, source: Path, name: str, run: bool):
        exe = Path(self.temp.name) / (name + ".exe")
        cmd = [str(self.zig), "cc", "-target", "x86_64-windows-gnu",
               "-std=c11", "-Wall", "-Wextra", "-Werror",
               "-I", str(self.tree / "include"), str(source), "-o", str(exe)]
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        if not run:
            return ""
        done = subprocess.run([str(exe)], capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)
        return done.stdout

    def test_package_is_valid_vqe(self):
        self.assertTrue(self.package.is_file())
        _, manifest = self.vqe.verify_file(self.package)
        self.assertEqual(manifest["format"], "vqe")
        self.assertEqual(manifest["kind"], "header")
        self.assertEqual(manifest["version"], VERSION)
        self.assertEqual(manifest["headers"], ["include/qeaf_json.h"])
        self.assertEqual(manifest["libs"], [])

    def test_header_compiles_without_warnings(self):
        source = Path(self.temp.name) / "include_only.c"
        source.write_text('#include "qeaf_json.h"\nint main(void) { return 0; }\n',
                          encoding="utf-8")
        self.compile_probe(source, "include_only", run=True)

    def test_parse_probe(self):
        out = self.compile_probe(PROJECT / "tests" / "probe_json.c", "probe", run=True)
        self.assertIn("JSON probe OK", out)

    def test_example_runs(self):
        out = self.compile_probe(PROJECT / "examples" / "json_demo.c", "demo", run=True)
        self.assertIn("name = VPN X-95", out)
        self.assertIn("version = 3", out)
        self.assertIn("tag[1] = sstp", out)


if __name__ == "__main__":
    unittest.main()
