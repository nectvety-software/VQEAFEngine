"""Tests for the CodeEditor QEAPP (ABI v8 native).

Two layers, and neither one substitutes for the other:

* ``tests/host_test.c`` proves the freestanding core that ships in the module:
  the buffer, the tokeniser, the editor state, selection/caret geometry, the
  app-owned editing toolbar and the Linux key map. It is compiled here with
  the same zig the module build uses.
* the tests below prove the *package*: manifest, module structure, both
  architectures, and the release/debug archives.

Rendering is not covered by either. It needs an API table, which the Linux
runtime (`qeaf-run`) provides, so a headless/snapshot run stays the check for
"does it look right".
"""

import importlib.util
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
import zipfile


PROJECT = Path(__file__).resolve().parents[1]

# What the runtime calls. A module missing any of these fails to load.
ENTRY_POINTS = {"create", "start", "pause", "resume", "stop", "destroy",
                "on_input", "on_tick"}

# The freestanding core, compiled into both the module and the host test.
# qeaf_code_libc.c is excluded on purpose: it defines memset/memcpy/strlen,
# which the host C library already provides.
CORE_SOURCES = (
    "qeaf_check.c",
    "qeaf_code_buffer.c",
    "qeaf_code_hl.c",
    "qeaf_editor.c",
    "qeaf_toolbar.c",
    "qeaf_keymap.c",
    "qeaf_samples.c",
)

# Retired code that must stay in legacy/ and never return to src/: the ABI v2
# port and the app-owned input keyboard (text entry is the OS keyboard now).
RETIRED_SOURCES = (
    "qeaf_code_app.c",
    "qeaf_code_app.h",
    "qeaf_code_platform.h",
    "qeaf_code_store.c",
    "qeaf_code_store.h",
    "qeaf_keyboard.c",
    "qeaf_keyboard.h",
)


class CodeEditorProjectTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        spec = importlib.util.spec_from_file_location(
            "project_compiler", PROJECT / "compiler" / "qecompile.py")
        launcher = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(launcher)
        cls.compiler, sdk_path = launcher.load_compiler()
        cls.sdk = cls.compiler.load_sdk(sdk_path)
        cls.qen = cls.compiler.load_qen()

        # qecompile.py sits at <repo>/sdk/compiler/, so parents[2] is the repo
        # root and the API headers are where the real build finds them.
        cls.api_include = (Path(cls.compiler.__file__).resolve().parents[2]
                           / "framework" / "application_api")

        cls.host_dir = tempfile.TemporaryDirectory(prefix="codeeditor-host-")
        cls.addClassCleanup(cls.host_dir.cleanup)
        cls.host_exe = Path(cls.host_dir.name) / "host_test.exe"
        cls._build_host_test()

    @classmethod
    def _build_host_test(cls):
        zig = cls.compiler.find_zig()
        cmd = [str(zig), "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
               "-O1", "-I", str(cls.api_include), "-I", str(PROJECT / "src"),
               "-o", str(cls.host_exe), str(PROJECT / "tests" / "host_test.c")]
        cmd += [str(PROJECT / "src" / name) for name in CORE_SOURCES]
        proc = subprocess.run(cmd, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        if proc.returncode != 0:
            raise AssertionError("host test did not compile:\n%s"
                                 % (proc.stderr or proc.stdout))

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="codeeditor-qeapp-test-")
        self.addCleanup(self.temp.cleanup)
        self.project = Path(self.temp.name).resolve() / "project-copy"
        shutil.copytree(PROJECT, self.project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))

    def manifest(self, root=None):
        root = root or self.project
        return json.loads((root / "manifest.json").read_text(encoding="utf-8"))

    # ---- host proof -----------------------------------------------------

    def test_host_core(self):
        proc = subprocess.run([str(self.host_exe)], capture_output=True,
                              text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("0 failed", proc.stdout)
        # A suite that ran no checks would also print "0 failed".
        passed = int(proc.stdout.split("passed")[0].split()[-1])
        self.assertGreater(passed, 400)

    # ---- manifest -------------------------------------------------------

    def test_manifest(self):
        manifest = self.manifest()
        self.assertEqual(self.sdk.validate_manifest(manifest), [])
        self.assertEqual(manifest["format"], "qeapp")
        self.assertEqual(manifest["format_version"], 2)
        self.assertEqual(manifest["abi_version"], 8)
        self.assertEqual(manifest["runtime"], "native")
        self.assertEqual(manifest["id"], "org.vqeaf.codeeditor")
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")
        self.assertEqual(manifest["architecture"], ["arm64"])
        # v8 gives the editor the shared OS clipboard, the system keyboard and
        # app-private project files (v7 disk storage).
        self.assertEqual(set(manifest["permissions"]),
                         {"ui.display", "input.receive", "storage.read",
                          "storage.write.app"})

    def test_project_file_matches_manifest(self):
        # The IDE reads project.qeapp.json while the compiler reads
        # manifest.json. If the two disagree, the designer shows one entry and
        # the package builds another - the drift that produced the stale
        # status bar in the first place.
        project = json.loads((self.project / "project.qeapp.json")
                             .read_text(encoding="utf-8"))
        manifest = self.manifest()
        self.assertEqual(project["kind"], "qeapp")
        self.assertEqual(project["qeapp"]["id"], manifest["id"])
        self.assertEqual(project["qeapp"]["entry"], manifest["entry"])
        self.assertEqual(project["package_name"], manifest["id"])
        self.assertEqual(project["qeapp"]["format_version"],
                         manifest["format_version"])

    # ---- module ---------------------------------------------------------

    def test_native_module(self):
        manifest = self.manifest()
        module = (self.project / manifest["entry"]).read_bytes()
        self.assertGreater(len(module), 4096)
        self.assertEqual(self.qen.validate_module(module, "arm64"), [])

        imports, exports = self.qen.read_tables(module)
        # A v8 module imports exactly one table. `qeaf_app_api_v6` here would
        # mean an old build is being shipped without the OS services.
        self.assertEqual(imports, ["qeaf_app_api_v8"])
        names = {name for name, _ in exports}
        self.assertTrue(ENTRY_POINTS <= names, sorted(ENTRY_POINTS - names))
        # The pieces the UI actually calls, so a build that linked only main.c
        # (and would draw an empty editor) cannot pass. Binary checks run over
        # printable string runs: matching raw machine code for "5G" is a false
        # positive waiting to happen.
        strings = {part for part in re.split(rb"[^\x20-\x7e]+", module)
                   if len(part) >= 3}
        self.assertTrue(b"PASTE" in module)
        self.assertTrue(b"Tap code for OS keyboard" in module)

        # The ROM-style status bar (fake clock, signal, Wi-Fi, battery) was
        # removed from the layout, so none of its strings may ship - nor the
        # retired iOS ones ("9:41", "5G") it replaced.
        self.assertNotIn(b"05:00", strings)
        self.assertNotIn(b"78%", strings)
        self.assertNotIn(b"9:41", strings)
        self.assertNotIn(b"5G", strings)
        self.assertIn(b"Code Editor", strings)

    def test_arm64_module_is_real(self):
        # The manifest builds one architecture at a time, so this file is a
        # committed build product. It still has to be a real v8 module and not
        # a leftover v6 binary or the compiler's 64-byte stub.
        module = (PROJECT / "native" / "arm64" / "app.qen").read_bytes()
        self.assertGreater(len(module), 4096)
        self.assertEqual(self.qen.validate_module(module, "arm64"), [])
        imports, exports = self.qen.read_tables(module)
        self.assertEqual(imports, ["qeaf_app_api_v8"])
        self.assertTrue(ENTRY_POINTS <= {name for name, _ in exports})

    def test_tampered_module_is_rejected(self):
        manifest = self.manifest()
        shutil.rmtree(self.project / "src")
        module = bytearray((self.project / manifest["entry"]).read_bytes())
        module[49] ^= 0xFF  # payload_hash
        (self.project / manifest["entry"]).write_bytes(module)
        with self.assertRaisesRegex(ValueError, "payload hash mismatch"):
            self.compiler.compile_project(self.project, "release", self.sdk)

    # ---- packaging ------------------------------------------------------

    def test_release_and_debug_packages(self):
        config = json.loads((self.project / "packaging" / "package.json")
                            .read_text(encoding="utf-8"))
        for mode, folder in (("release", "releases"), ("debug", "debug")):
            with self.subTest(mode=mode):
                package = self.compiler.compile_project(self.project, mode,
                                                        self.sdk)
                self.assertEqual(package, self.project / "build" / folder
                                 / (config["name"] + ".qeapp"))
                self.assertEqual(self.sdk.validate_package(package), [])
                with zipfile.ZipFile(package) as archive:
                    self.assertIsNone(archive.testzip())
                    names = archive.namelist()
                    # Sources, tests and the retired port never ship.
                    self.assertFalse(any(
                        name.startswith(("build/", "compiler/", "tests/",
                                         "packaging/", "legacy/"))
                        or name in ("build.py", "README.md") for name in names),
                        names)
                    self.assertTrue(all(item.compress_type == zipfile.ZIP_STORED
                                        for item in archive.infolist()))
                    manifest = json.loads(archive.read("manifest.json"))
                    self.assertEqual(manifest["abi_version"], 8)
                    self.assertTrue(manifest["entry"].endswith(".qen"))
                    module = archive.read(manifest["entry"])
                    self.assertGreater(len(module), 4096)
                    self.assertEqual(
                        self.qen.validate_module(module,
                                                 manifest["architecture"][0]), [])
                    self.assertIn(b"Code Editor", module)
                    self.assertEqual(len(archive.read(manifest["icon"])),
                                     64 * 64 * 4)
                    self.assertNotIn("src/main.qe", names)

    # ---- sources --------------------------------------------------------

    def test_sources_are_the_v8_set(self):
        src = self.project / "src"
        for name in CORE_SOURCES + ("main.c", "qeaf_code_libc.c",
                                    "qeaf_editor.h", "qeaf_toolbar.h",
                                    "qeaf_keymap.h", "qeaf_samples.h",
                                    "qeaf_theme.h", "qeaf_code_types.h",
                                    "qeaf_code_util.h"):
            with self.subTest(name=name):
                self.assertTrue((src / name).is_file())
        self.assertTrue((self.project / "tests" / "host_test.c").is_file())

        for name in RETIRED_SOURCES:
            with self.subTest(retired=name):
                self.assertFalse((src / name).exists(),
                                 "%s belongs in legacy/" % name)
                self.assertTrue((self.project / "legacy" / name).is_file())

    def test_no_v2_or_private_input_symbols_left(self):
        # The v2 port drew through a UI HAL and pulled in LVGL-era names. The
        # old CodeEditor also drew its own keyboard and kept a RAM clipboard;
        # neither may return to src/ now that the OS owns both.
        banned = ("qeaf_app_api_v2", "qeaf_code_ui_t", "VxpRender", "lvgl_",
                  "vm_graphic_", "qeaf_keyboard.h", "qeaf_buffer_copy",
                  "qeaf_buffer_paste", "qeaf_buffer_cut")
        for path in sorted((self.project / "src").glob("*.[ch]")):
            text = path.read_text(encoding="utf-8", errors="replace")
            for token in banned:
                with self.subTest(source=path.name, token=token):
                    self.assertNotIn(token, text)

    def test_every_source_is_ascii(self):
        # The raster maps bytes >= 128 to '?', so a stray accent in a string
        # literal would render as garbage on the device and nowhere else.
        for path in sorted((self.project / "src").glob("*.[ch]")):
            with self.subTest(source=path.name):
                path.read_bytes().decode("ascii")


if __name__ == "__main__":
    unittest.main()
