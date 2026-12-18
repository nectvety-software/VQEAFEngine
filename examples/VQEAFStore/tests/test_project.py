import importlib.util
import json
import os
from pathlib import Path
import shutil
import tempfile
import unittest
import zipfile


PROJECT = Path(__file__).resolve().parents[1]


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
        self.temp = tempfile.TemporaryDirectory(prefix="vqeaf-store-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__", "downloads"))
        # native/<arch>/app.qen is a build artifact: a clean checkout has no
        # module, and these tests must behave like one even after a real build.
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        module = self.project / manifest["entry"]
        if module.exists():
            module.unlink()

    def test_manifest_and_module(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        # The .qen is a build artifact, not a checked-in file: this project ships
        # C sources and the compiler always rebuilds the module from them.
        self.assertFalse((self.project / manifest["entry"]).exists(),
                         "a checked-in module would go stale the moment src/ is edited")
        package = self.compiler.compile_project(self.project, "release", self.sdk)
        with zipfile.ZipFile(package) as archive:
            module = archive.read(manifest["entry"])
        self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])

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
                    self.assertFalse(any(name.startswith(("build/", "compiler/", "tests/", "packaging/", "tools/", "data/"))
                                         or name in ("build.py", "README.md", "connect.txt", "connect.enc") for name in names))
                    self.assertTrue(all(item.compress_type == zipfile.ZIP_STORED
                                        for item in archive.infolist()))
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertTrue(manifest["entry"].endswith(".qen"))
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, manifest["architecture"][0]), [])
                    self.assertEqual(len(archive.read(manifest["icon"])), 64 * 64 * 4)
                    self.assertNotIn("src/main.c", names)

    def test_no_credentials_packaged(self):
        token = ""
        connect = PROJECT / "connect.txt"
        if connect.is_file():
            for line in connect.read_text(encoding="utf-8").splitlines():
                if line.strip().upper().startswith("TOKEN"):
                    token = line.partition("=")[2].strip()
        sealed = PROJECT / "connect.enc"
        if not token and sealed.is_file() and os.name == "nt":
            spec = importlib.util.spec_from_file_location(
                "vault_for_test", PROJECT / "tools" / "connect_vault.py")
            vault = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(vault)
            text = vault.unseal(sealed.read_bytes()).decode("utf-8")
            for line in text.splitlines():
                if line.strip().upper().startswith("TOKEN"):
                    token = line.partition("=")[2].strip()
        if not token:
            self.skipTest("no plaintext or sealed connection file")
        package = self.compiler.compile_project(self.project, "release", self.sdk)
        with zipfile.ZipFile(package) as archive:
            names = archive.namelist()
            self.assertNotIn("connect.txt", names)
            self.assertNotIn("connect.enc", names)
            for name in names:
                self.assertNotIn(token.encode("utf-8"), archive.read(name),
                                 f"credentials leaked into {name}")

    def test_missing_module_is_a_hard_error(self):
        """No sources and no prebuilt module must fail, not ship an empty stub."""
        for source in sorted((self.project / "src").glob("*.c")):
            source.unlink()
        with self.assertRaisesRegex(ValueError, "no native sources"):
            self.compiler.compile_project(self.project, "release", self.sdk)


if __name__ == "__main__":
    unittest.main()
