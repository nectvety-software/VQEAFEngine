"""Tests for the Rust native QEAPP scaffold the IDE creates.

The C scaffold has its own copy of these; this one exists because a Rust
project can fail in ways a C project cannot: rustc may be absent, the target
for the requested architecture may not be installed, or the source may drift
back into the combined-crate form the compiler does not accept on its own.

Skipped, not failed, when rustc is unavailable: the scaffold is still valid in
that case, it just cannot be built on this machine.
"""

import importlib.util
import json
from pathlib import Path
import re
import shutil
import tempfile
import unittest
import zipfile


PROJECT = Path(__file__).resolve().parents[1]


class RustTemplateTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "project_compiler", PROJECT / "compiler" / "qecompile.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        cls.compiler, sdk_path = launcher.load_compiler()
        cls.sdk = cls.compiler.load_sdk(sdk_path)
        cls.qen = cls.compiler.load_qen()
        cls.rust = cls.compiler.load_qenrust()
        try:
            cls.rustc = cls.rust.find_rustc()
        except ValueError:
            cls.rustc = None

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="qeapp-rust-ide-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    # ---- the scaffold is what it claims to be ---------------------------

    def test_it_is_a_rust_project_and_not_a_c_one(self):
        """Both languages are legal native projects; the packaging key decides.

        If a .c file ever appears under src/ next to main.rs, qecompile stops
        with "cannot mix C and Rust" and the scaffold becomes unbuildable. That
        happens for real when the UI designer writes ui_design.c, which is why
        this asserts the absence rather than assuming it.
        """
        config = json.loads((self.project / "packaging" / "package.json")
                            .read_text(encoding="utf-8"))
        self.assertEqual(config["language"], "rust")
        sources = sorted(p.suffix for p in (self.project / "src").rglob("*")
                         if p.is_file())
        self.assertEqual(sources, [".rs"])
        self.assertFalse((self.project / "design" / "ui.json").exists())

    def test_manifest_matches_the_api_the_source_accepts(self):
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        source = (self.project / "src" / "main.rs").read_text(encoding="utf-8")
        match = re.search(r"type\s+Api\s*=\s*ApiV(\d+)\s*;", source)
        self.assertIsNotNone(match)
        self.assertEqual(int(match.group(1)), int(manifest["abi_version"]))
        self.assertTrue(manifest["entry"].endswith(".qen"))
        # The module is a build artifact, exactly as in the C scaffold. A
        # checked-in one would go stale the moment main.rs is edited, and the
        # compiler would then ship old code under a new manifest.
        self.assertFalse((self.project / manifest["entry"]).exists(),
                         "template must not ship a prebuilt module")

    def test_source_is_freestanding(self):
        """No std, no allocator: the module has no libc to link against.

        `core::str::from_utf8` is the trap here -- it validates through a
        symbol the freestanding link cannot resolve, so the unchecked form is
        the only one that builds. Pinning both keeps that from regressing.
        """
        source = (self.project / "src" / "main.rs").read_text(encoding="utf-8")
        self.assertIn("no_std", source)
        cargo = (self.project / "Cargo.toml").read_text(encoding="utf-8")
        self.assertIn('panic = "abort"', cargo)
        # The SDK has to be vendored, not referenced out of the install tree:
        # `path = "../../rust"` is the sdk/templates form, which does not exist
        # in a project the IDE creates.
        self.assertIn('path = "sdk/rust"', cargo)
        self.assertTrue((self.project / "sdk" / "rust" / "src" / "lib.rs").is_file())
        self.assertNotIn("from_utf8(", source.replace("from_utf8_unchecked(", ""))
        self.assertNotIn("format!(", source)
        self.assertNotIn("std::", source)

    # ---- it builds -----------------------------------------------------

    def test_release_and_debug_packages(self):
        if self.rustc is None:
            raise unittest.SkipTest("rustc not available")
        manifest = json.loads((self.project / "manifest.json").read_text(encoding="utf-8"))
        arch = manifest["architecture"][0]
        if not self.rust.target_installed(self.rustc, self.rust.rust_target(arch)):
            raise unittest.SkipTest("Rust target %s not installed"
                                    % self.rust.rust_target(arch))
        config = json.loads((self.project / "packaging" / "package.json")
                            .read_text(encoding="utf-8"))
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode, self.sdk)
                self.assertEqual(package, self.project / "build" / folder
                                 / (config["name"] + ".qeapp"))
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    names = archive.namelist()
                    self.assertFalse(any(name.startswith(("build/", "compiler/",
                                                          "tests/", "packaging/"))
                                         or name in ("build.py", "README.md")
                                         for name in names))
                    # Sources only ride along in the debug package, as a
                    # "debug/sources/..." entry for the source map. A release
                    # package carries the module and the assets, nothing else.
                    if mode == "debug":
                        self.assertIn("debug/sources/src/main.rs", names)
                    else:
                        self.assertNotIn("src/main.rs", names)
                    module = archive.read(manifest["entry"])
                    self.assertEqual(self.qen.validate_module(module, arch), [])
                    # A Rust module must carry the six lifecycle exports; an
                    # empty stub would validate too, so check for real code.
                    self.assertGreater(len(module), 512)

    def test_a_c_file_in_a_rust_project_is_rejected(self):
        """The guard that makes the designer-sync skip necessary."""
        (self.project / "src" / "ui_design.c").write_text("int x;\n", encoding="utf-8")
        with self.assertRaises(ValueError) as caught:
            self.compiler.compile_project(self.project, "release", self.sdk)
        self.assertIn("mix C and Rust", str(caught.exception))


if __name__ == "__main__":
    unittest.main()
