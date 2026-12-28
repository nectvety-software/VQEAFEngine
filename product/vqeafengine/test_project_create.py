"""Tạo dự án qua IDE: kiểm key `qeapp-rust` và các bẫy của nó.

Ba thứ hay hỏng mà không ai thấy cho tới khi user bấm Create:

* dialog thêm mục Rust nhưng `ProjectStore.create_project` không nhận key đó,
* project Rust sinh ra kèm `design/ui.json`, và vì thế designer sinh
  `src/ui_design.c` -> `qecompile` bác "cannot mix C and Rust",
* template không được stage vào bản đóng gói -> dialog ném Missing template.

Test này chạy `create_project` thật rồi kiểm cây file, chứ không đọc hằng số.
"""

import json
import os
from pathlib import Path
import shutil
import sys
import tempfile
import unittest

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / "app"))

from project_store import PROJECT_TEMPLATES, ProjectStore  # noqa: E402
import qeapp_sdk  # noqa: E402


class RustProjectCreationTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="ide-create-rust-")
        self.addCleanup(self.temp.cleanup)
        self.store = ProjectStore()

    def create(self, key, name="Rust Demo"):
        project = self.store.create_project(name, self.temp.name, template_key=key,
                                            package_name="org.vqeaf.rust_demo")
        return project, Path(project.path)

    # ---- the template is registered -------------------------------------

    def test_rust_is_a_registered_template(self):
        self.assertIn("qeapp-rust", PROJECT_TEMPLATES)
        self.assertIn("qeapp-native", PROJECT_TEMPLATES)
        self.assertIn("qeapp", PROJECT_TEMPLATES)

    def test_template_directory_exists_in_the_repo(self):
        """The store resolves template_qeapp_rust next to app/, not in the SDK.

        If the directory is renamed or left unstaged, this is the failure the
        user sees as "Missing template" at Create time.
        """
        self.assertTrue((REPO / "template_qeapp_rust").is_dir())
        self.assertTrue((REPO / "template_qeapp_rust" / "src" / "main.rs").is_file())

    # ---- what gets created ----------------------------------------------

    def test_created_project_is_rust_and_has_no_c_sources(self):
        project, root = self.create("qeapp-rust")

        self.assertEqual(project.template_key, "qeapp-rust")
        self.assertEqual(project.language, "Rust (native .qen)")
        self.assertIn("v6", project.platform)

        # Exactly one source, and it is Rust.
        sources = sorted(p.relative_to(root).as_posix()
                         for p in (root / "src").rglob("*") if p.is_file())
        self.assertEqual(sources, ["src/main.rs"])

        config = json.loads((root / "packaging" / "package.json")
                            .read_text(encoding="utf-8"))
        self.assertEqual(config["language"], "rust")
        self.assertEqual(config["name"], "rust-demo")

        manifest = json.loads((root / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["abi_version"], 6)
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        self.assertTrue(manifest["entry"].endswith(".qen"))

    def test_created_project_has_no_design_file(self):
        """No design/ui.json -> the designer cannot emit ui_design.c.

        This is the guard that keeps a Rust project buildable after someone
        opens the UI designer tab.
        """
        _project, root = self.create("qeapp-rust")
        self.assertFalse((root / "design" / "ui.json").exists())
        self.assertFalse((root / "src" / "ui_design.c").exists())

    def test_created_project_ships_no_prebuilt_module(self):
        """The .qen is a build artifact; a shipped one goes stale silently."""
        _project, root = self.create("qeapp-rust")
        self.assertFalse((root / "native" / "x86_64" / "app.qen").exists())
        self.assertFalse((root / "native" / "arm64" / "app.qen").exists())
        self.assertTrue((root / "sdk" / "rust" / "src" / "lib.rs").is_file())

    def test_cargo_points_at_the_vendored_sdk(self):
        """`path = "../../rust"` is the sdk/templates form and does not resolve
        inside a user's project directory."""
        _project, root = self.create("qeapp-rust")
        cargo = (root / "Cargo.toml").read_text(encoding="utf-8")
        self.assertIn('path = "sdk/rust"', cargo)
        self.assertNotIn('"../../rust"', cargo)

    def test_package_path_tracks_the_ide_run_target(self):
        """The IDE scaffolds arm64 but Run builds x86_64 for qeaf-sim."""
        _project, root = self.create("qeapp-rust")
        self.assertEqual(qeapp_sdk.package_path(root).name, "rust-demo.vqg")
        self.assertEqual(
            qeapp_sdk.package_path(root, target="arm64").name,
            "rust-demo.vqg")
        self.assertEqual(
            qeapp_sdk.package_path(root, target="aarch64").name,
            "rust-demo.vqg")
        self.assertEqual(
            qeapp_sdk.package_path(root, target="x86_64").name,
            "rust-demo-x86_64.vqg")

    def test_script_package_path_uses_qeapp_extension(self):
        """Legacy format_version 1 script builds stay .qeapp (not .vqg)."""
        _project, root = self.create("qeapp")
        self.assertEqual(qeapp_sdk.package_path(root).name, "rust-demo.qeapp")

    # ---- the C path still behaves --------------------------------------

    def test_c_template_still_creates_c_project(self):
        project, root = self.create("qeapp-native", name="C Demo")
        self.assertEqual(project.template_key, "qeapp-native")
        self.assertEqual(project.language, "C (native .qen)")
        self.assertTrue((root / "src" / "main.c").is_file())
        config = json.loads((root / "packaging" / "package.json")
                            .read_text(encoding="utf-8"))
        self.assertNotIn("language", config)

    # ---- registering an existing Rust project ---------------------------

    def test_register_existing_detects_rust(self):
        """Entry path is `.qen` for C and Rust alike, so detection must look at
        the sources rather than the manifest."""
        _project, root = self.create("qeapp-rust")
        registered = self.store.register_existing(str(root))
        self.assertEqual(registered.template_key, "qeapp-rust")
        self.assertEqual(registered.language, "Rust (native .qen)")


if __name__ == "__main__":
    unittest.main()
