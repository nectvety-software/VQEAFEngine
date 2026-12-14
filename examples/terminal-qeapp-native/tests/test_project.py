import importlib.util
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile


PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
SIMULATOR = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"


class NativeProjectTests(unittest.TestCase):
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
        self.temp = tempfile.TemporaryDirectory(prefix="qeapp-terminal-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    def package(self, target=None, mode="release"):
        return self.compiler.compile_project(self.project, mode, self.sdk,
                                             target=target)

    def simulator_package(self):
        """The phone build is arm64; qeaf-sim only executes x86_64 modules."""
        package = self.package(target="x86_64")
        self.assertEqual(package.name, "terminal-qeapp-native-x86_64.qeapp")
        return package

    def run_simulator(self, package, *args):
        if not SIMULATOR.is_file():
            self.skipTest(f"simulator not built: {SIMULATOR}")
        proc = subprocess.run(
            [str(SIMULATOR), str(package), "--device", "violet", *args],
            capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stderr or proc.stdout)
        return proc.stdout

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        self.assertIn("input.receive", manifest["permissions"])
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
        self.assertEqual(module[11], 1)  # header arch id: 1 = arm64

    def test_release_and_debug_packages(self):
        config = json.loads((self.project / "packaging" / "package.json").read_text(encoding="utf-8"))
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder / (config["name"] + ".qeapp"))
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    self.assertIsNone(archive.testzip())
                    names = archive.namelist()
                    self.assertFalse(any(name.startswith(("build/", "compiler/", "tests/", "packaging/"))
                                         or name in ("build.py", "README.md") for name in names))
                    self.assertTrue(all(item.compress_type == zipfile.ZIP_STORED
                                        for item in archive.infolist()))
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertTrue(manifest["entry"].endswith(".qen"))
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
                    self.assertEqual(len(archive.read(manifest["icon"])), 64 * 64 * 4)

    def test_keys_type_help(self):
        package = self.simulator_package()
        output = self.run_simulator(package, "--keys", "35,18,38,25,28")
        self.assertIn("terminal: cmd help", output)
        self.assertIn("input delivered: 5", output)
        self.assertIn("framebuffer: 720x1560 hash=", output)

    def test_soft_keyboard_types_help(self):
        package = self.simulator_package()
        # h, e, l, p, ENTER on the QEAF OS keyboard; panel = canvas * 1.5.
        output = self.run_simulator(
            package, "--touches",
            "638,1923,1;270,1761,1;953,1923,1;1005,1761,1;978,2247,1")
        self.assertIn("terminal: tap 0 104", output)
        self.assertIn("terminal: cmd help", output)
        self.assertIn("input delivered: 5", output)

    def test_soft_keyboard_telex_echo(self):
        package = self.simulator_package()
        # VI, e c h o, SPACE, c h a o f, ENTER -> "echo chào".
        output = self.run_simulator(
            package, "--touches",
            "218,2247,1;270,1761,1;428,2085,1;638,1923,1;900,1761,1;"
            "585,2247,1;428,2085,1;638,1923,1;113,1923,1;900,1761,1;"
            "428,1923,1;978,2247,1")
        self.assertIn("terminal: tap 4 0", output)
        self.assertIn("terminal: cmd echo chào", output)

    def test_soft_keyboard_shift(self):
        package = self.simulator_package()
        # SHIFT, h, ENTER -> command "H".
        output = self.run_simulator(
            package, "--touches", "86,2085,1;638,1923,1;978,2247,1")
        self.assertIn("terminal: tap 1 0", output)
        self.assertIn("terminal: cmd H", output)

    def test_soft_keyboard_symbols_page(self):
        package = self.simulator_package()
        # 123, 1, ENTER -> command "1".
        output = self.run_simulator(
            package, "--touches", "86,2247,1;60,1761,1;978,2247,1")
        self.assertIn("terminal: tap 3 0", output)
        self.assertIn("terminal: cmd 1", output)

    def test_missing_prebuilt_module_is_rebuilt_from_source(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        (self.project / manifest["entry"]).unlink()
        package = self.compiler.compile_project(self.project, "release", self.sdk)
        with zipfile.ZipFile(package) as archive:
            module = archive.read(manifest["entry"])
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])

    def test_tampered_prebuilt_module_is_rejected(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        # The compiler rebuilds from src/ when sources exist, so remove them to
        # force the prebuilt-module path this test is about.
        shutil.rmtree(self.project / "src")
        module = bytearray((self.project / manifest["entry"]).read_bytes())
        module[49] ^= 0xFF  # payload_hash
        (self.project / manifest["entry"]).write_bytes(module)
        with self.assertRaisesRegex(ValueError, "payload hash mismatch"):
            self.compiler.compile_project(self.project, "release", self.sdk)


if __name__ == "__main__":
    unittest.main()
