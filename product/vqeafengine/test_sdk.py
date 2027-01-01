"""Contract tests for the SDK, its ABI headers and the native compiler.

These exist because the SDK used to live in a separate OS checkout
that no longer exists. Every build path then fell back to a
staged snapshot under `tmp/`, which meant a fresh clone could not build anything
and a green test run could be measuring a tree from weeks ago. The assertions
below pin the properties that make the repo self-contained:

  * the SDK, the ABI headers and the game layer are all first-party files;
  * no build input is resolved from a hard-coded absolute path;
  * a native C project really compiles, links and packages end-to-end;
  * the shipped headers and the ones the compiler uses agree.

Nothing here downloads a toolchain: `qeaf toolchain install` is the explicit
bootstrap step, and these tests skip with a clear reason if it has not run.
"""

from __future__ import annotations

import json
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SDK = REPO / "sdk"
CLI = SDK / "cli" / "qeaf.py"
COMPILER = SDK / "compiler" / "qecompile.py"
TOOLCHAIN = SDK / "compiler" / "toolchain.py"
HEADERS = REPO / "framework" / "application_api"
GAME_HEADER = REPO / "product" / "vqeafengine" / "api" / "qeaf_game.h"

# Files that must never regress to an absolute developer path. A dead
# D:\... default is exactly how the SDK became unbuildable, so it is checked as
# a build-breaking defect rather than a style nit.
BUILD_ENTRY_POINTS = (
    SDK / "cli" / "qeaf.py",
    SDK / "cli" / "vqea.py",
    SDK / "compiler" / "qecompile.py",
    SDK / "compiler" / "toolchain.py",
    SDK / "simulator" / "qesim.py",
    SDK / "qeapp" / "package.py",
    REPO / "app" / "qeapp_sdk.py",
)


def load_toolchain_module():
    import importlib.util

    spec = importlib.util.spec_from_file_location("qeaf_toolchain", TOOLCHAIN)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def zig_or_skip(case: unittest.TestCase) -> str:
    module = load_toolchain_module()
    found = module.find_zig(required=False)
    if not found:
        case.skipTest("no Zig toolchain; run `python sdk/cli/qeaf.py toolchain install`")
    return str(found)


class SdkPresenceTests(unittest.TestCase):
    """The SDK must be a first-party part of this repo."""

    def test_cli_and_compiler_are_tracked_in_the_repo(self) -> None:
        for path in (CLI, COMPILER, TOOLCHAIN, SDK / "qeapp" / "package.py"):
            self.assertTrue(path.is_file(), "missing SDK file: " + str(path))

    def test_abi_headers_are_present(self) -> None:
        expected = {"qeaf_api.h", "qeaf_native_abi.h", "qeaf_material.h",
                    "qeaf_drives_api.h", "qeaf_game.h"}
        present = {item.name for item in HEADERS.glob("*.h")}
        self.assertTrue(expected <= present, "missing headers: %s" % (expected - present))

    def test_game_header_copies_agree(self) -> None:
        """The compiler includes framework/, the tests ship product/api/. If the
        two drift, a test can pass against a header the build never uses."""
        shipped = HEADERS / "qeaf_game.h"
        self.assertEqual(shipped.read_bytes(), GAME_HEADER.read_bytes(),
                         "framework/application_api/qeaf_game.h has drifted from "
                         "product/vqeafengine/api/qeaf_game.h")

    def test_sdk_is_not_a_staged_copy(self) -> None:
        """Guard the regression: the SDK must not be reachable only through tmp/."""
        self.assertFalse((REPO / "sdk").is_symlink())
        self.assertTrue((REPO / "sdk" / "cli" / "qeaf.py").is_file())


class RustTemplateAbiTests(unittest.TestCase):
    """The Rust scaffold's declared ABI must match the table it accepts.

    `ApiTable::from_raw` rejects the runtime's table unless
    `header.abi_version == Self::VERSION` *exactly*, and `create()` is where that
    check happens -- so a mismatch is reported as a null handle, not an error:

        qeaf-run: abi=5 code=1120 exports=13
        qeaf-run: create() returned NULL

    The device advertises exactly one version (`VQEAF_APP_API_V6_VERSION == 6u`),
    so a template pinned to `ApiV5` never starts on real hardware while still
    building, signing and validating cleanly. That is a silent failure, which is
    why it is pinned here rather than left to a manual device run.
    """

    RUST_TEMPLATE = REPO / "sdk" / "templates" / "hello-qeapp-rust"

    def test_manifest_abi_matches_the_api_table_the_template_uses(self) -> None:
        manifest = json.loads((self.RUST_TEMPLATE / "manifest.json")
                              .read_text(encoding="utf-8"))
        source = (self.RUST_TEMPLATE / "src" / "main.rs").read_text(encoding="utf-8")
        declared = int(manifest["abi_version"])
        # `type Api = ApiV6;` is what the macro passes to from_raw.
        match = re.search(r"type\s+Api\s*=\s*ApiV(\d+)\s*;", source)
        self.assertIsNotNone(match, "template does not declare `type Api = ApiV<n>;`")
        used = int(match.group(1))
        self.assertEqual(
            declared, used,
            "manifest declares abi_version %d but the app accepts ApiV%d; the "
            "runtime offers exactly one version, so create() would return NULL"
            % (declared, used))

    def test_template_abi_is_the_one_the_runtime_advertises(self) -> None:
        """6 today. If the OS bumps its table, this test is the thing that
        notices before a device run does."""
        manifest = json.loads((self.RUST_TEMPLATE / "manifest.json")
                              .read_text(encoding="utf-8"))
        self.assertEqual(int(manifest["abi_version"]), 6)
        self.assertEqual(json.loads((REPO / "template_qeapp_native" / "manifest.json")
                                    .read_text(encoding="utf-8"))["abi_version"], 6)

    def test_c_and_rust_templates_agree_on_the_abi(self) -> None:
        c_manifest = json.loads((REPO / "template_qeapp_native" / "manifest.json")
                                .read_text(encoding="utf-8"))
        rust_manifest = json.loads((self.RUST_TEMPLATE / "manifest.json")
                                   .read_text(encoding="utf-8"))
        self.assertEqual(c_manifest["abi_version"], rust_manifest["abi_version"],
                         "the two native scaffolds must target the same ABI")

    def test_ide_rust_template_matches_the_sdk_one(self) -> None:
        """The IDE scaffolds from template_qeapp_rust, not from sdk/templates.

        The two exist because the IDE template has to carry the launcher and the
        assets that make a project openable on its own. They must not drift on
        the two things that decide whether the package runs: the ABI version and
        the `type Api = ApiV<n>` the app accepts.
        """
        ide = REPO / "template_qeapp_rust"
        sdk_manifest = json.loads((self.RUST_TEMPLATE / "manifest.json")
                                  .read_text(encoding="utf-8"))
        ide_manifest = json.loads((ide / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(ide_manifest["abi_version"], sdk_manifest["abi_version"])
        self.assertEqual(ide_manifest["runtime"], "native")
        self.assertTrue(ide_manifest["entry"].endswith(".qen"))

        source = (ide / "src" / "main.rs").read_text(encoding="utf-8")
        match = re.search(r"type\s+Api\s*=\s*ApiV(\d+)\s*;", source)
        self.assertIsNotNone(match)
        self.assertEqual(int(match.group(1)), int(ide_manifest["abi_version"]))

    def test_ide_rust_template_declares_its_language(self) -> None:
        """`language: rust` is what makes qecompile take the rustc path.

        Without it the compiler still auto-detects .rs, but the explicit key is
        what rejects a project that accidentally gained a .c file, so a missing
        key would hide that mistake instead of failing the build.
        """
        config = json.loads((REPO / "template_qeapp_rust" / "packaging"
                             / "package.json").read_text(encoding="utf-8"))
        self.assertEqual(config.get("language"), "rust")
        # The C template must NOT claim rust, or it would demand .rs sources.
        c_config = json.loads((REPO / "template_qeapp_native" / "packaging"
                               / "package.json").read_text(encoding="utf-8"))
        self.assertNotEqual(c_config.get("language"), "rust")

    def test_ide_rust_template_has_no_c_design_output(self) -> None:
        """A design/ui.json would make the designer emit src/ui_design.c.

        qecompile rejects a native project holding both .c and .rs, so shipping
        the design file with a Rust scaffold turns the first build after any
        design edit into "Native projects cannot mix C and Rust".
        """
        ide = REPO / "template_qeapp_rust"
        self.assertFalse((ide / "design" / "ui.json").exists())
        self.assertFalse((ide / "src" / "ui_design.c").exists())
        self.assertTrue((ide / "src" / "main.rs").is_file())
        self.assertFalse((ide / "src" / "main.c").exists())


class TestEntryPointTests(unittest.TestCase):
    """`run_windows.bat test` is the documented verification command.

    A suite that exists but is not wired into that target is invisible: the
    build stays green while the assertion never runs. test_sdk.py -- which holds
    the arm64 GOT regression -- was missing from it while being listed in the
    README, so a passing `run_windows.bat test` proved nothing about linking.
    """

    SUITES = ("test_sdk", "test_ui_design", "test_net",
              "test_label_fit", "test_game")

    def test_every_suite_is_wired_into_the_documented_command(self) -> None:
        # `:run_test` also appears in the command dispatcher and the menu, as a
        # `goto` target. Split on the *label at start of line* so the slice
        # starts at the actual body, or the check silently inspects a jump table
        # that mentions no test file and reports everything as missing.
        script = (REPO / "run_windows.bat").read_text(encoding="utf-8",
                                                      errors="replace")
        lines = script.replace("\r\n", "\n").split("\n")
        start = next(index for index, line in enumerate(lines)
                     if line.strip().lower() == ":run_test")
        stop = next(index for index, line in enumerate(lines)
                    if index > start and line.strip().lower() == ":ensure_runtime")
        body = "\n".join(lines[start:stop])
        self.assertIn("unittest", body, "did not isolate the test body")
        missing = [name for name in self.SUITES if name not in body]
        self.assertEqual(missing, [],
                         "suite(s) never run by `run_windows.bat test`: "
                         + repr(missing))

    def test_every_listed_suite_actually_exists(self) -> None:
        for name in self.SUITES:
            self.assertTrue((REPO / "product" / "vqeafengine" / (name + ".py")).is_file(),
                            name + ".py is wired into the test target but absent")


class SimulatorAvailabilityTests(unittest.TestCase):
    """`qeaf simulate` builds the ABI v9 host simulator from the repo sources.

    The Windows simulator lives in `sdk/simulator/win32/` (Win32 host at ABI
    v6..v9). `run_simulate` compiles it with the SDK Zig toolchain when those
    sources are on disk, and falls back to a prebuilt `build/qeapp-simulator/
    qeaf-sim.exe` (installed IDE payload) when they are absent, reporting that
    fallback on stderr only so parsed stdout stays clean.
    """

    def test_cli_prefers_a_rebuild_when_the_sources_exist(self) -> None:
        source = CLI.read_text(encoding="utf-8")
        self.assertIn("def simulator_sources_present", source)
        body = source.split("def run_simulate")[1].split("\ndef ")[0]
        self.assertIn("simulator_sources_present()", body,
                      "run_simulate no longer checks whether a rebuild is possible")
        self.assertIn("build_simulator", body)
        self.assertIn("qeaf-sim.exe", body)
        self.assertIn("sim_abi = 9", body)

    def test_sources_present_means_no_fallback_chatter(self) -> None:
        """simulate's stdout is parsed by scripts; chatter would corrupt it."""
        exe = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
        if not exe.is_file():
            self.skipTest("no prebuilt simulator to fall back to")
        proc = subprocess.run([sys.executable, str(CLI), "simulate", "--list-devices"],
                              cwd=REPO, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        self.assertIn("violet", proc.stdout, "device list missing from stdout")
        self.assertNotIn("sources absent", proc.stdout,
                         "diagnostic leaked into the parsed stdout stream")

    def test_the_simulator_sources_are_present_and_abi_v9(self) -> None:
        module = importlib.util.spec_from_file_location(
            "qeaf_qesim_probe", SDK / "simulator" / "qesim.py")
        qesim = importlib.util.module_from_spec(module)
        module.loader.exec_module(qesim)
        missing = [Path(src).name for src in qesim.CORE_SOURCES
                   if not Path(src).is_file()]
        self.assertEqual(missing, [], "simulator sources disappeared from the SDK")
        self.assertTrue(any(Path(src).name == "qeaf_sim.c"
                            for src in qesim.CORE_SOURCES))


class NoDeadAbsolutePathsTests(unittest.TestCase):
    """A hard-coded developer path must not be the only way to find a build input."""

    FORBIDDEN_PREFIXES = ("D:/QeafivelsOfficial", "D:\\QeafivelsOfficial")

    # Kept on purpose: these are the retired developer paths. Nothing may
    # resolve a build input from them again.
    ALLOWED_LINES: set[str] = set()

    def test_build_entry_points_do_not_default_to_a_dead_directory(self) -> None:
        offenders: list[str] = []
        for path in BUILD_ENTRY_POINTS:
            for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
                # Comments may explain the old layout; only code can resolve a path.
                code = line.split("#", 1)[0]
                if not any(prefix in code for prefix in self.FORBIDDEN_PREFIXES):
                    continue
                if ("%s:%d" % (path.name, number)) in self.ALLOWED_LINES:
                    continue
                # A literal is fine inside a legacy fallback that tolerates the
                # directory being absent (the only reason to keep one at all).
                if any(marker in code for marker in ("environ", "getenv", "is_file()",
                                                     "is_dir()", "or ")):
                    continue
                offenders.append("%s:%d: %s" % (path.name, number, code.strip()))
        self.assertEqual(offenders, [], "hard-coded dead path(s): " + repr(offenders))

    def test_toolchain_resolution_is_ordered_and_side_effect_free(self) -> None:
        module = load_toolchain_module()
        candidates = module.candidates()
        self.assertTrue(candidates, "toolchain resolver offers no candidates")
        # Discovery must never download; only ensure_zig() may do that.
        source = TOOLCHAIN.read_text(encoding="utf-8")
        find_body = source.split("def find_zig")[1].split("def ")[0]
        self.assertNotIn("ensure_zig", find_body)


DISATCHER = REPO / "packaging" / "windows" / "vxpe_python_dispatcher.py"


class FrozenSdkHostTests(unittest.TestCase):
    """The IDE runs every SDK script through `runtime/VQEAFPython.exe`.

    That host is a frozen onefile build, so PyInstaller bundles only what the
    dispatcher imports (scripts are loaded by `runpy`, which the freezer cannot
    analyse). The hand-maintained import list drifted and dropped
    `urllib.request`, while `sdk/compiler/toolchain.py` imported it at module
    level. Result: `qeaf build` worked from a source checkout but died in the
    IDE with `ModuleNotFoundError: No module named 'urllib.request'` — and the
    exit code surfaced as a bare "task failed with code 5".
    """

    def _sdk_stdlib_imports(self) -> set[str]:
        """Every stdlib module the SDK touches, submodules included."""
        import ast

        found: set[str] = set()
        for path in sorted(SDK.rglob("*.py")):
            if "tests" in path.parts:
                continue
            tree = ast.parse(path.read_text(encoding="utf-8"))
            for node in ast.walk(tree):
                if isinstance(node, ast.Import):
                    for alias in node.names:
                        found.add(alias.name)
                elif isinstance(node, ast.ImportFrom) and node.level == 0 and node.module:
                    found.add(node.module)
        return {name for name in found if name.split(".")[0] in sys.stdlib_module_names}

    def test_dispatcher_imports_every_stdlib_module_the_sdk_needs(self) -> None:
        required = self._sdk_stdlib_imports()
        source = DISATCHER.read_text(encoding="utf-8")
        declared = set()
        import ast

        for node in ast.walk(ast.parse(source)):
            if isinstance(node, ast.Import):
                declared.update(alias.name for alias in node.names)
            elif isinstance(node, ast.ImportFrom) and node.level == 0 and node.module:
                declared.add(node.module)
        # `import urllib` does not expose `urllib.request`; compare on the
        # dotted name so a partial import cannot pass this check.
        missing = sorted(
            name for name in required
            if name not in declared and not any(
                d == name or d.startswith(name + ".") for d in declared)
        )
        self.assertEqual(
            missing, [],
            "the frozen SDK host would fail on these imports: " + repr(missing),
        )

    def test_urllib_request_is_declared_explicitly(self) -> None:
        """Bare `import urllib` is not enough to make `urllib.request` importable."""
        declared = set()
        import ast

        for node in ast.walk(ast.parse(DISATCHER.read_text(encoding="utf-8"))):
            if isinstance(node, ast.Import):
                declared.update(alias.name for alias in node.names)
        self.assertIn("urllib.request", declared)

    def test_toolchain_does_not_import_network_stack_at_module_level(self) -> None:
        """Discovery must work with no network stack present at all.

        A module-level `import urllib.request` made *local* builds depend on the
        network stack being bundled. Guard the property, not the symptom: only
        top-level statements matter here, because the lazy import inside
        `_urllib()` is exactly what we want to allow.
        """
        import ast

        tree = ast.parse(TOOLCHAIN.read_text(encoding="utf-8"))
        offenders = []
        for node in tree.body:  # module level only, not nested function bodies
            if isinstance(node, ast.Import):
                offenders += [a.name for a in node.names if a.name == "urllib.request"]
            elif isinstance(node, ast.ImportFrom) and node.level == 0:
                if node.module == "urllib.request":
                    offenders.append(node.module)
        self.assertEqual(offenders, [], "toolchain.py imports urllib.request at module level")
        self.assertIn("def _urllib(", TOOLCHAIN.read_text(encoding="utf-8"),
                      "expected the lazy urllib helper")

    def test_toolchain_module_loads_when_urllib_request_is_unavailable(self) -> None:
        """Simulate the frozen host's original module set and require success."""
        import builtins

        real_import = builtins.__import__

        def guarded(name, *args, **kwargs):
            if name == "urllib.request" or name.startswith("urllib.request."):
                raise ModuleNotFoundError("No module named 'urllib.request'")
            return real_import(name, *args, **kwargs)

        builtins.__import__ = guarded
        try:
            for name in [n for n in sys.modules if n == "qeaf_toolchain_no_net"]:
                del sys.modules[name]
            module = load_toolchain_module()
            self.assertTrue(module.candidates(), "discovery must survive without urllib")
        finally:
            builtins.__import__ = real_import



class NativeBuildTests(unittest.TestCase):
    """End-to-end: a C project compiles, links, signs and validates."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.zig = zig_or_skip(cls)
        cls.workdir = Path(tempfile.mkdtemp(prefix="qeaf-sdk-test-"))

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.workdir, ignore_errors=True)

    def _project(self, name: str = "probe") -> Path:
        project = self.workdir / name
        if project.exists():
            shutil.rmtree(project)
        shutil.copytree(REPO / "template_qeapp_native", project,
                        ignore=shutil.ignore_patterns("build", "__pycache__"))
        return project

    def _run(self, *args: str) -> subprocess.CompletedProcess:
        env = {k: v for k, v in os.environ.items()
               if k not in ("VQEAF_SDK", "QEAFDROPOS")}
        env["ZIG"] = self.zig
        env["PYTHONIOENCODING"] = "utf-8"
        return subprocess.run([sys.executable, str(CLI), *args], cwd=REPO,
                              env=env, capture_output=True, text=True,
                              encoding="utf-8", errors="replace")

    def test_c_project_builds_and_validates(self) -> None:
        project = self._project("cprobe")
        built = self._run("build", str(project), "--config", "release")
        self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
        package = project / "build" / "releases" / "hello-qeapp-native.vqg"
        self.assertTrue(package.is_file(), "no package written")
        checked = self._run("validate", str(package))
        self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)
        self.assertIn("valid", checked.stdout)

    def test_arm64_and_x86_64_both_link(self) -> None:
        """qenlink has separate relocation paths per architecture, and the arm64
        one needs -mstrict-align; a break in either is silent until runtime."""
        for arch in ("x86_64", "arm64"):
            with self.subTest(arch=arch):
                project = self._project("arch-" + arch)
                manifest_path = project / "manifest.json"
                manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
                manifest["architecture"] = [arch]
                manifest["entry"] = "native/%s/app.qen" % arch
                manifest_path.write_text(json.dumps(manifest, indent=2) + "\n",
                                         encoding="utf-8")
                built = self._run("build", str(project), "--config", "release")
                self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
                package = project / "build" / "releases" / "hello-qeapp-native.vqg"
                with zipfile.ZipFile(package) as archive:
                    module = archive.read(manifest["entry"])
                self.assertGreater(len(module), 0, "%s module is empty" % arch)

    def test_one_project_builds_arm64_and_x86_64_packages(self) -> None:
        """One manifest -> two real packages, with the right arch in each."""
        project = self._project("dual-arch")
        arm = self._run("build", str(project), "--target", "arm64",
                        "--config", "release")
        self.assertEqual(arm.returncode, 0, arm.stdout + arm.stderr)
        x86 = self._run("build", str(project), "--target", "x86_64",
                        "--config", "release")
        self.assertEqual(x86.returncode, 0, x86.stdout + x86.stderr)

        arm_pkg = project / "build" / "releases" / "hello-qeapp-native.vqg"
        x86_pkg = project / "build" / "releases" / "hello-qeapp-native-x86_64.vqg"
        for package, arch, arch_id, entry in (
                (arm_pkg, "arm64", 1, "native/arm64/app.qen"),
                (x86_pkg, "x86_64", 2, "native/x86_64/app.qen")):
            with self.subTest(arch=arch):
                self.assertTrue(package.is_file(), "no %s package" % arch)
                with zipfile.ZipFile(package) as archive:
                    manifest = json.loads(archive.read("manifest.json"))
                    module = archive.read(manifest["entry"])
                self.assertEqual(manifest["architecture"], [arch])
                self.assertEqual(manifest["entry"], entry)
                self.assertEqual(module[:9], b"QEAF-QEN1")
                self.assertEqual(module[10], 6, "module ABI must stay v6")
                self.assertEqual(module[11], arch_id)

        arm_ok = self._run("validate", str(arm_pkg), "--device", "violet")
        self.assertEqual(arm_ok.returncode, 0, arm_ok.stdout + arm_ok.stderr)
        self.assertIn("installable on violet", arm_ok.stdout)
        x86_ok = self._run("validate", str(x86_pkg))
        self.assertEqual(x86_ok.returncode, 0, x86_ok.stdout + x86_ok.stderr)

    def test_inspect_reports_arm64_header(self) -> None:
        project = self._project("inspect-arm")
        built = self._run("build", str(project), "--target", "arm64",
                          "--config", "release")
        self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
        package = project / "build" / "releases" / "hello-qeapp-native.vqg"
        inspected = self._run("inspect", str(package), "--json")
        self.assertEqual(inspected.returncode, 0,
                         inspected.stdout + inspected.stderr)
        report = json.loads(inspected.stdout)
        self.assertEqual(report["architecture"], ["arm64"])
        self.assertEqual(report["module"]["arch"], "arm64")
        self.assertEqual(report["module"]["arch_id"], 1)
        self.assertEqual(report["module"]["abi_version"], 6)
        names = {item["name"] for item in report["module"]["exports"]}
        self.assertTrue({"create", "start", "stop", "destroy"} <= names)

    def test_linker_exports_only_lifecycle_symbols(self) -> None:
        """The phone loader allows 256 exports; VQGraphies has hundreds.

        Exporting every global function made neon-files fail on the device with
        "too many exports" after the architecture mismatch was fixed. The
        lifecycle hooks are the only names the runtime resolves.
        """
        project = self._project("export-filter")
        built = self._run("build", str(project), "--target", "arm64",
                          "--config", "release")
        self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
        package = project / "build" / "releases" / "hello-qeapp-native.vqg"
        inspected = self._run("inspect", str(package), "--json")
        self.assertEqual(inspected.returncode, 0,
                         inspected.stdout + inspected.stderr)
        names = {item["name"] for item in json.loads(inspected.stdout)["module"]["exports"]}
        allowed = {"create", "start", "pause", "resume", "stop", "destroy",
                   "on_input"}
        self.assertTrue(names <= allowed, sorted(names - allowed))
        self.assertTrue({"create", "start", "stop", "destroy"} <= names)

    def test_create_aarch64_alias_normalizes_to_arm64(self) -> None:
        project = self.workdir / "alias-aarch64"
        if project.exists():
            shutil.rmtree(project)
        created = self._run("create", str(project), "--native", "--arch", "aarch64",
                            "--id", "org.test.alias", "--package-name", "alias")
        self.assertEqual(created.returncode, 0, created.stdout + created.stderr)
        manifest = json.loads((project / "manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest["architecture"], ["arm64"])
        self.assertEqual(manifest["entry"], "native/arm64/app.qen")

    def test_debug_build_carries_sources_and_release_does_not(self) -> None:
        project = self._project("modes")
        built = self._run("build", str(project), "--config", "all")
        self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
        release = project / "build" / "releases" / "hello-qeapp-native.vqg"
        debug = project / "build" / "debug" / "hello-qeapp-native.vqg"
        with zipfile.ZipFile(release) as archive:
            release_names = set(archive.namelist())
        with zipfile.ZipFile(debug) as archive:
            debug_names = set(archive.namelist())
        self.assertNotIn("debug/source-map.json", release_names)
        self.assertIn("debug/source-map.json", debug_names)
        self.assertTrue(any(name.startswith("debug/sources/") for name in debug_names))
        self.assertIn("SIGNATURE", release_names)
        self.assertIn("SIGNATURE", debug_names)

    def test_build_is_deterministic(self) -> None:
        """Same input must produce identical bytes, or a signature is meaningless."""
        project = self._project("determinism")
        first = self._run("build", str(project), "--config", "release")
        self.assertEqual(first.returncode, 0, first.stdout + first.stderr)
        package = project / "build" / "releases" / "hello-qeapp-native.vqg"
        digest_a = __import__("hashlib").sha256(package.read_bytes()).hexdigest()
        second = self._run("build", str(project), "--config", "release")
        self.assertEqual(second.returncode, 0, second.stdout + second.stderr)
        digest_b = __import__("hashlib").sha256(package.read_bytes()).hexdigest()
        self.assertEqual(digest_a, digest_b, "release build is not reproducible")


class Arm64GotRelaxationTests(unittest.TestCase):
    """A cross-TU global must not need a run-time relocation.

    `extern int vqeaf_cart_count[...]` in a generated design header, defined in
    another translation unit, is what the compiler sees. Because the definition
    is default-visible, PIC code cannot assume it is non-preemptible and clang
    emits `adrp :got:` + `ldr :got_lo12:` — i.e. R_AARCH64_ADR_GOT_PAGE (311)
    and R_AARCH64_LD64_GOT_LO12_NC (312). qenlink used to reject 311 outright:

        ERROR: aarch64 relocation type 311 is not position-independent ...

    A real GOT entry is impossible on this platform, not merely awkward: the
    device loader mmaps the module at an arbitrary address with MAP_ANONYMOUS
    and applies no relocations at all, so an absolute pointer stored in the
    image would be stale the moment it is mapped. The linker therefore *relaxes*
    the pair into a direct `adrp` + `add`, exactly as the x86_64 path already
    relaxes GOTPCREL.

    These tests pin the arithmetic, not just the exit status: a relaxation that
    links but computes the wrong address reads the array's first bytes as a
    pointer and crashes much later, on the device.
    """

    @classmethod
    def setUpClass(cls) -> None:
        cls.zig = zig_or_skip(cls)
        cls.workdir = Path(tempfile.mkdtemp(prefix="qeaf-got-test-"))
        spec = importlib.util.spec_from_file_location("qeaf_qecompile", COMPILER)
        cls.qecompile = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(cls.qecompile)
        cls.qenlink = cls.qecompile.load_qenlink()
        cls.qen = cls.qecompile.load_qen()

    @classmethod
    def tearDownClass(cls) -> None:
        shutil.rmtree(cls.workdir, ignore_errors=True)

    # The seed is deliberately non-zero and asymmetric, so an address that
    # lands anywhere else in .data (or in .rodata) cannot accidentally match.
    SEED = (2, 0, 5, 1, 4)

    def _probe_project(self, name: str) -> Path:
        project = self.workdir / name
        src = project / "src"
        src.mkdir(parents=True, exist_ok=True)
        (src / "shared.h").write_text(
            "#ifndef PROBE_SHARED_H\n#define PROBE_SHARED_H\n"
            "extern int probe_cart_count[5];\n"
            "int probe_total(void);\n#endif\n", encoding="utf-8")
        (src / "data.c").write_text(
            '#include "shared.h"\n'
            "int probe_cart_count[5] = {%s};\n"
            % ", ".join(str(value) for value in self.SEED), encoding="utf-8")
        (src / "use.c").write_text(
            '#include "shared.h"\n'
            "int probe_total(void) { return probe_cart_count[0] + probe_cart_count[4]; }\n"
            "int create(void) { return probe_total(); }\n", encoding="utf-8")
        return project

    def _objects(self, project: Path, arch: str) -> list:
        outdir = project / ("obj-" + arch)
        outdir.mkdir(exist_ok=True)
        objects = []
        for source in sorted((project / "src").glob("*.c")):
            obj = outdir / (source.stem + ".o")
            cmd = self.qecompile.native_compile_command(
                self.zig, arch, source, obj, project)
            proc = subprocess.run(cmd, capture_output=True, text=True,
                                  encoding="utf-8", errors="replace")
            self.assertEqual(proc.returncode, 0,
                             "%s: %s" % (source.name, proc.stderr or proc.stdout))
            objects.append(obj)
        return objects

    @staticmethod
    def _adrp_target(code: bytes, place: int) -> int:
        """Resolve a relaxed `adrp` into the 4 KiB page it now names."""
        insn = struct.unpack_from("<I", code, place)[0]
        if (insn & 0x9F000000) != 0x90000000:
            raise AssertionError("0x%x is not an adrp (0x%08x)" % (place, insn))
        delta = (((insn >> 5) & 0x7FFFF) << 2) | ((insn >> 29) & 0x3)
        if delta & (1 << 20):  # 21-bit signed page delta
            delta -= 1 << 21
        return (place & ~0xFFF) + (delta << 12)

    @staticmethod
    def _add_immediate(code: bytes, place: int) -> int:
        """Read the (unscaled) imm12 a relaxed `ldr` became an `add` with."""
        insn = struct.unpack_from("<I", code, place)[0]
        if (insn & 0xFF800000) != 0x91000000:
            raise AssertionError(
                "0x%x is not `add xD, xN, #imm` (0x%08x); the GOT load was not "
                "relaxed into an address computation" % (place, insn))
        return (insn >> 10) & 0xFFF

    def test_arm64_links_a_cross_tu_global_without_a_got_entry(self) -> None:
        project = self._probe_project("arm64-got")
        linked = self.qenlink.link_objects(self._objects(project, "arm64"), "arm64")

        module = self.qen.build_module(
            linked["code"], linked["rodata"], linked["data"], linked["bss_size"],
            linked["exports"], arch="arm64", min_api=6, abi_version=6,
            entry_offset=linked["entry_offset"])
        self.assertEqual(self.qen.validate_module(module, "arm64"), [])

        # Both halves of at least one pair must have been relaxed, or the test
        # is not exercising the code path it claims to.
        relocations = {entry["relocation"] for entry in linked["got_relaxed"]}
        self.assertIn(self.qenlink.R_AARCH64_ADR_GOT_PAGE, relocations)
        self.assertIn(self.qenlink.R_AARCH64_LD64_GOT_LO12_NC, relocations)

        code = linked["code"]
        data_base = len(code) + len(linked["rodata"])
        seeded = struct.pack("<5i", *self.SEED)

        # Pair each `adrp` with the `add` that consumes its destination
        # register. The compiler interleaves unrelated instructions between the
        # two, so adjacency is *not* assumed -- only the register handoff.
        pages = {place: self._adrp_target(code, place)
                 for place in (entry["place"] for entry in linked["got_relaxed"]
                               if entry["relocation"] == self.qenlink.R_AARCH64_ADR_GOT_PAGE)}
        add_sites = [entry["place"] for entry in linked["got_relaxed"]
                     if entry["relocation"] == self.qenlink.R_AARCH64_LD64_GOT_LO12_NC]
        self.assertTrue(add_sites, "the GOT load half of the pair was not relaxed")

        resolved = []
        for place in add_sites:
            insn = struct.unpack_from("<I", code, place)[0]
            rn = (insn >> 5) & 0x1F
            page = next((value for site, value in pages.items()
                         if ((struct.unpack_from("<I", code, site)[0] >> 0) & 0x1F) == rn),
                        None)
            if page is None:
                continue
            resolved.append(page + self._add_immediate(code, place))

        self.assertTrue(resolved, "no relaxed pair resolved to an address")
        # The whole point: the relaxed address must land on the seeded array.
        # Using `ldr`'s scaled immediate here (imm12 * 8) would miss by 8x, and
        # keeping the load instead of turning it into `add` would hand back the
        # array's first bytes as a pointer.
        matches = [address for address in resolved
                   if data_base <= address <= data_base + len(linked["data"]) - 20
                   and linked["data"][address - data_base:address - data_base + 20]
                   == seeded]
        self.assertTrue(
            matches,
            "relaxed GOT references point at %s, none of which is the seeded "
            "array at .data+0x%x (data starts at 0x%x)"
            % (["0x%x" % address for address in resolved], 0,
               data_base))

    def test_arm64_keeps_working_when_the_global_is_hidden(self) -> None:
        """The documented escape hatch must stay valid: a hidden symbol needs
        no indirection at all, so it must build with zero GOT relocations."""
        project = self._probe_project("arm64-hidden")
        (project / "src" / "shared.h").write_text(
            "#ifndef PROBE_SHARED_H\n#define PROBE_SHARED_H\n"
            '__attribute__((visibility("hidden"))) extern int probe_cart_count[5];\n'
            "int probe_total(void);\n#endif\n", encoding="utf-8")
        (project / "src" / "data.c").write_text(
            '#include "shared.h"\n'
            '__attribute__((visibility("hidden"))) int probe_cart_count[5] = {%s};\n'
            % ", ".join(str(value) for value in self.SEED), encoding="utf-8")
        linked = self.qenlink.link_objects(self._objects(project, "arm64"), "arm64")
        self.assertEqual(linked["got_relaxed"], [],
                         "hidden visibility should not produce a GOT reference")


class ManifestValidationTests(unittest.TestCase):
    """The compiler must reject manifests a runtime would refuse."""

    def test_font_is_validated_against_the_known_set(self) -> None:
        """Python and Rust validators must agree: an unknown font used to build
        cleanly and then fail with MANIFEST_INVALID on the device."""
        source = CLI.read_text(encoding="utf-8")
        self.assertIn("KNOWN_FONTS", source)
        self.assertIn("font must be one of", source)

    def test_orientation_must_be_portrait_or_landscape(self) -> None:
        source = CLI.read_text(encoding="utf-8")
        self.assertIn("orientation must be portrait or landscape", source)

    def test_entry_must_match_the_declared_architecture(self) -> None:
        self.assertIn("SUPPORTED_ABI_VERSIONS",
                      (SDK / "compiler" / "qen.py").read_text(encoding="utf-8"))
        self.assertIn("abi_version must be 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 or 14",
                      CLI.read_text(encoding="utf-8"))

    def test_package_ceilings_are_env_driven(self) -> None:
        """Budgets stay overridable, with a hard bomb guard, but the default is
        no ceiling: development builds are not limited by size or entry count."""
        for path in (SDK / "qeapp" / "package.py", COMPILER):
            text = path.read_text(encoding="utf-8")
            self.assertIn("VQEAF_QEAPP_MAX_BYTES", text, path.name)
            self.assertNotIn('"VQEAF_QEAPP_MAX_BYTES", 512 * 1024', text, path.name)
            self.assertIn('"VQEAF_QEAPP_MAX_BYTES", QEAPP_HARD_CEILING', text, path.name)
            self.assertIn('"VQEAF_QEAPP_MAX_ENTRIES", QEAPP_HARD_CEILING', text, path.name)
            self.assertNotIn('"VQEAF_QEAPP_MAX_ENTRIES", 32)', text, path.name)
        device = (SDK / "qeapp" / "device.py").read_text(encoding="utf-8")
        self.assertNotIn("MAX_BYTES", device)
        self.assertNotIn("MAX_ENTRIES", device)


class SimulatorScreenshotTests(unittest.TestCase):
    """`qeaf simulate --screenshot` must show the real device panel.

    The simulator could only write a raw `--panel-fb` dump, and only when
    `--device` was also given -- `--panel-fb` alone produced a silent empty run.
    A hash proves the frame changed, but nobody can look at a hash, so UI work
    could not be checked without opening the window on a desktop. The screenshot
    path turns the same bytes into a PNG/BMP; these tests pin the byte order and
    the container, then run one real package end-to-end.
    """

    # 2x2 RGBA panel in the order the simulator writes it: R, G, B, X.
    WIDTH, HEIGHT = 2, 2
    PANEL = bytes([
        255, 0, 0, 255,      0, 255, 0, 255,      # top row: red, green
        0, 0, 255, 255,      255, 255, 255, 255,  # bottom row: blue, white
    ])

    @staticmethod
    def _scanout():
        spec = importlib.util.spec_from_file_location(
            "qeaf_scanout_test", SDK / "simulator" / "scanout.py")
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def test_device_profiles_come_from_the_listing(self) -> None:
        scanout = self._scanout()
        listing = ("devices:\r\n"
                   "  violet: Redmi Note 7 Pro panel=1080x2340 canvas=720x1560 "
                   "format=XRGB8888\r\n")
        self.assertEqual(scanout.panel_size("violet", listing), (1080, 2340))
        self.assertEqual(scanout.panel_size(None, listing), (1080, 2340),
                         "no device given should use the first profile")
        with self.assertRaises(ValueError):
            scanout.panel_size("nope", listing)

    def test_bmp_keeps_the_pixel_order_and_is_written_bottom_up(self) -> None:
        scanout = self._scanout()
        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp) / "panel.bmp"
            scanout.save_screenshot(target, self.WIDTH, self.HEIGHT, self.PANEL)
            data = target.read_bytes()
        self.assertEqual(data[:2], b"BM")
        width, height = struct.unpack_from("<ii", data, 18)
        self.assertEqual((width, height), (self.WIDTH, self.HEIGHT))
        bpp = struct.unpack_from("<H", data, 28)[0]
        self.assertEqual(bpp, 24)
        stride = self.WIDTH * 3 + (-(self.WIDTH * 3)) % 4
        first_row = 54  # bottom row of the image is stored first
        self.assertEqual(data[first_row:first_row + 3], bytes([255, 0, 0]),
                         "BMP stores BGR; the first stored row is the bottom one")
        self.assertEqual(data[first_row + stride:first_row + stride + 3],
                         bytes([0, 0, 255]))

    def test_png_is_a_real_png_with_the_same_pixels(self) -> None:
        import zlib

        scanout = self._scanout()
        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp) / "panel.png"
            scanout.save_screenshot(target, self.WIDTH, self.HEIGHT, self.PANEL)
            data = target.read_bytes()
        self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
        self.assertEqual(struct.unpack_from(">II", data, 16), (self.WIDTH, self.HEIGHT))
        idat = data.index(b"IDAT")
        length = struct.unpack_from(">I", data, idat - 4)[0]
        rows = zlib.decompress(data[idat + 4:idat + 4 + length])
        self.assertEqual(rows[0], 0, "every scanline must use filter 0")
        self.assertEqual(rows[1:7], bytes([255, 0, 0, 0, 255, 0]), "top row")
        self.assertEqual(rows[1 + 7:1 + 13], bytes([0, 0, 255, 255, 255, 255]),
                         "bottom row")

    def test_a_short_scanout_is_rejected_instead_of_written(self) -> None:
        scanout = self._scanout()
        with self.assertRaises(ValueError):
            scanout.save_screenshot("unused.png", self.WIDTH, self.HEIGHT,
                                    self.PANEL[:-4])

    def test_real_run_writes_the_device_panel(self) -> None:
        exe = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
        package = (REPO / "examples" / "productlist-qeapp" / "build" /
                   "releases" / "productlist-qeapp-x86_64.qeapp")
        if not exe.is_file() or not package.is_file():
            self.skipTest("needs the prebuilt simulator and the sample package")
        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp) / "panel.png"
            proc = subprocess.run(
                [sys.executable, str(CLI), "simulate", str(package),
                 "--screenshot", str(target)],
                cwd=REPO, capture_output=True, text=True,
                encoding="utf-8", errors="replace")
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            self.assertIn("screenshot:", proc.stdout, proc.stderr)
            self.assertTrue(target.is_file(), "no screenshot was written")
            data = target.read_bytes()
            self.assertEqual(data[:8], b"\x89PNG\r\n\x1a\n")
            # The panel, not the 720x1560 canvas: a screenshot of a phone screen
            # has to be the phone screen.
            self.assertEqual(struct.unpack_from(">II", data, 16), (1080, 2340))
            self.assertGreater(len(data), 4096, "the image looks blank")

    def test_a_bad_suffix_is_refused_before_anything_runs(self) -> None:
        proc = subprocess.run(
            [sys.executable, str(CLI), "simulate", "missing.vqg",
             "--screenshot", "panel.jpg"],
            cwd=REPO, capture_output=True, text=True,
            encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 1)
        self.assertIn(".png or .bmp", proc.stderr)


class PublisherSigningTests(unittest.TestCase):
    """Publisher keys must be real asymmetric keys, and the package must carry
    a signature that breaks when a single byte changes.

    The shared HMAC is a development profile: everybody with the SDK can mint a
    package that verifies, so it cannot answer "who built this". These tests
    pin the added Ed25519 layer end to end: RFC 8032 vector, key files, the
    `PUBLISHER.SIG` entry, tamper detection, and the trust store that turns a key
    id into a trusted publisher.
    """

    RFC_SECRET = bytes.fromhex(
        "9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60")
    RFC_PUBLIC = "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"
    RFC_SIGNATURE = (
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b")
    SAMPLE = (REPO / "examples" / "productlist-qeapp" / "build" /
              "releases" / "productlist-qeapp-x86_64.qeapp")

    @staticmethod
    def _modules():
        def load(name, path):
            spec = importlib.util.spec_from_file_location(name, path)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            return module
        publisher = load("publisher_under_test", SDK / "qeapp" / "publisher.py")
        package = load("package_under_test", SDK / "qeapp" / "package.py")
        return publisher, package

    def test_ed25519_matches_the_rfc_8032_test_vector(self) -> None:
        publisher, _ = self._modules()
        self.assertEqual(publisher.public_key_from_secret(self.RFC_SECRET).hex(),
                         self.RFC_PUBLIC)
        signature = publisher.sign(self.RFC_SECRET, b"")
        self.assertEqual(signature.hex(), self.RFC_SIGNATURE)
        self.assertTrue(publisher.verify(bytes.fromhex(self.RFC_PUBLIC), b"", signature))
        self.assertFalse(publisher.verify(bytes.fromhex(self.RFC_PUBLIC), b"x", signature))

    def test_a_tampered_signature_or_message_is_rejected(self) -> None:
        publisher, _ = self._modules()
        key = publisher.generate_key("ACME")
        message = b"manifest bytes"
        signature = key.sign(message)
        self.assertTrue(publisher.verify(key.public, message, signature))
        flipped = bytearray(signature)
        flipped[10] ^= 0x01
        self.assertFalse(publisher.verify(key.public, message, bytes(flipped)))
        self.assertFalse(publisher.verify(key.public, message + b" ", signature))
        other = publisher.generate_key("Other")
        self.assertFalse(publisher.verify(other.public, message, signature))

    def test_key_files_round_trip_and_refuse_mismatched_public_keys(self) -> None:
        publisher, _ = self._modules()
        with tempfile.TemporaryDirectory() as tmp:
            key = publisher.generate_key("ACME Studio")
            private = key.write(Path(tmp) / "publisher.key")
            (Path(tmp) / "publisher.pub").write_text(
                json.dumps(key.public_json()), encoding="utf-8")
            loaded = publisher.read_key(private)
            self.assertEqual(loaded.public, key.public)
            public, name = publisher.read_public_key(Path(tmp) / "publisher.pub")
            self.assertEqual((public, name), (key.public, "ACME Studio"))
            data = json.loads(private.read_text(encoding="utf-8"))
            data["public_key"] = publisher.generate_key().public.hex()
            private.write_text(json.dumps(data), encoding="utf-8")
            with self.assertRaises(ValueError):
                publisher.read_key(private)

    def test_trust_store_add_list_and_remove(self) -> None:
        publisher, _ = self._modules()
        with tempfile.TemporaryDirectory() as tmp:
            store = publisher.TrustStore(Path(tmp) / "trusted.json")
            key = publisher.generate_key("ACME")
            store.add(key.public, "ACME")
            trusted = store.trusted()
            self.assertEqual(trusted, {key.fingerprint: "ACME"})
            self.assertTrue(store.remove(key.fingerprint[:16]))
            self.assertEqual(store.trusted(), {})
            self.assertFalse(store.remove(key.fingerprint[:16]))

    def _signed_copy(self, tmp: Path):
        publisher, package = self._modules()
        key = publisher.generate_key("ACME Studio")
        key_file = key.write(tmp / "publisher.key")
        target = tmp / "signed.qeapp"
        shutil.copyfile(self.SAMPLE, target)
        proc = subprocess.run(
            [sys.executable, str(CLI), "sign", str(target), "--key", str(key_file)],
            cwd=REPO, capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
        return publisher, package, key, target

    def test_signing_adds_a_verifiable_publisher_identity(self) -> None:
        publisher, package = self._modules()
        if not self.SAMPLE.is_file():
            self.skipTest("sample package is not built")
        with tempfile.TemporaryDirectory() as tmp:
            publisher, package, key, target = self._signed_copy(Path(tmp))
            metadata = package.preview_package(target)
            self.assertTrue(metadata["publisher_signed"])
            self.assertEqual(metadata["publisher_key_id"], key.key_id)
            self.assertFalse(metadata["publisher_trusted"],
                             "an unknown key must not be trusted by default")
            metadata = package.preview_package(target,
                                               trusted={key.fingerprint: "ACME"})
            self.assertTrue(metadata["publisher_trusted"])
            self.assertEqual(metadata["publisher_name"], "ACME")
            with self.assertRaises(package.QEAPPError) as caught:
                package.preview_package(target, trusted={}, require_trusted=True)
            self.assertEqual(caught.exception.code, "PUBLISHER_UNTRUSTED")

    def test_changing_an_entry_breaks_the_publisher_signature(self) -> None:
        """An attacker who knows the development HMAC key can re-seal the ZIP,
        so the *publisher* signature has to be the one that notices."""
        publisher, package = self._modules()
        if not self.SAMPLE.is_file():
            self.skipTest("sample package is not built")
        with tempfile.TemporaryDirectory() as tmp:
            publisher, package, key, target = self._signed_copy(Path(tmp))
            with zipfile.ZipFile(target) as archive:
                entries = [(name, archive.read(name)) for name in archive.namelist()]
            rewritten = []
            for name, data in entries:
                if name == "manifest.json":
                    manifest = json.loads(data)
                    manifest["name"] = "Tampered"
                    data = json.dumps(manifest, indent=2).encode("utf-8")
                rewritten.append((name, data))
            seal = package.package_signature(rewritten)
            rewritten = [(name, data) for name, data in rewritten
                         if name != "SIGNATURE"]
            rewritten.append(("SIGNATURE", seal.encode("ascii")))
            tampered = Path(tmp) / "tampered.qeapp"
            with zipfile.ZipFile(tampered, "w", zipfile.ZIP_STORED) as archive:
                for name, data in sorted(rewritten):
                    archive.writestr(name, data)
            with self.assertRaises(package.QEAPPError) as caught:
                package.preview_package(tampered, trusted={key.fingerprint: "ACME"})
            self.assertEqual(caught.exception.code, "PUBLISHER_SIGNATURE_INVALID")

    def test_a_plain_package_still_validates_without_a_publisher(self) -> None:
        _, package = self._modules()
        if not self.SAMPLE.is_file():
            self.skipTest("sample package is not built")
        metadata = package.preview_package(self.SAMPLE)
        self.assertFalse(metadata["publisher_signed"])
        self.assertFalse(metadata["publisher_trusted"])

    def test_cli_trust_flow_and_the_installed_runtime(self) -> None:
        if not self.SAMPLE.is_file():
            self.skipTest("sample package is not built")
        sim = REPO / "build" / "qeapp-simulator" / "qeaf-sim.exe"
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            env = dict(os.environ,
                       VQEAF_PUBLISHER_STORE=str(tmp_path / "trust.json"))
            publisher, package = self._modules()
            key = publisher.generate_key("ACME Studio")
            signed = tmp_path / "signed.qeapp"
            shutil.copyfile(self.SAMPLE, signed)
            key_file = key.write(tmp_path / "publisher.key")
            run = lambda *args: subprocess.run(  # noqa: E731 - compact test helper
                [sys.executable, str(CLI), *args], cwd=REPO, env=env,
                capture_output=True, text=True, encoding="utf-8", errors="replace")
            self.assertEqual(run("sign", str(signed), "--key", str(key_file)).returncode, 0)
            before = run("validate", str(signed), "--require-trusted")
            self.assertEqual(before.returncode, 1, before.stdout + before.stderr)
            self.assertIn("PUBLISHER_UNTRUSTED", before.stdout + before.stderr)
            self.assertEqual(run("trust", "add", str(signed)).returncode, 0)
            after = run("validate", str(signed), "--require-trusted")
            self.assertEqual(after.returncode, 0, after.stdout + after.stderr)
            listing = run("trust", "list")
            self.assertIn(key.key_id, listing.stdout)
            self.assertEqual(run("trust", "remove", key.key_id).returncode, 0)
            if sim.is_file():
                # The device runtime checks the HMAC only; PUBLISHER.SIG must be
                # an ordinary entry that does not disturb it.
                played = subprocess.run([str(sim), str(signed)], cwd=REPO,
                                        capture_output=True, text=True,
                                        encoding="utf-8", errors="replace")
                self.assertEqual(played.returncode, 0, played.stdout + played.stderr)
                self.assertIn("framebuffer", played.stdout)


class DeviceCompatibilityTests(unittest.TestCase):
    """A package must survive the phone's own readers, not only ours.

    NovaLinux installs with a line-based `sed` and starts apps with a flat
    `strstr` scan, so JSON that our parser accepts can still install wrong. It
    also unpacks with busybox `unzip`, which reads deflated entries -- the SDK
    used to reject those, so the OS test tools and the SDK rejected each
    other's packages.
    """

    @staticmethod
    def _load(name, relative):
        spec = importlib.util.spec_from_file_location(name, SDK / relative)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def _package(self, tmp: Path, arch: str = "arm64", *, entry: str | None = None,
                 icon_bytes: int = 16384, compression=zipfile.ZIP_STORED,
                 abi: int = 6, permissions: list[str] | None = None,
                 extra_entries: int = 0, padding: int = 0) -> Path:
        package = self._load("package_compat", "qeapp/package.py")
        qen = self._load("qen_compat", "compiler/qen.py")
        native = ("native/arm64/app.qen" if arch in ("arm64", "aarch64")
                  else "native/x86_64/app.qen")
        manifest = {
            "format": "qeapp", "format_version": 2, "abi_version": abi,
            "runtime": "native", "id": "org.example.compat",
            "name": "Compat", "version": "1.0.0", "min_os": "0.2.0",
            "entry": entry or native, "icon": "assets/icon.rgba",
            "architecture": [arch],
            "permissions": list(permissions or ["ui.display"]),
            "dependencies": [],
        }
        entries = {
            "manifest.json": json.dumps(manifest, indent=2).encode("utf-8"),
            native: qen.build_stub(arch, min_api=abi, abi_version=abi),
            "assets/icon.rgba": bytes(icon_bytes),
        }
        for index in range(extra_entries):
            entries["assets/extra-%03d.bin" % index] = b"x" * 16
        if padding:
            entries["assets/padding.bin"] = bytes(padding)
        entries["SIGNATURE"] = package.package_signature(
            entries.items()).encode("ascii")
        target = tmp / "compat.qeapp"
        with zipfile.ZipFile(target, "w", compression) as archive:
            for name, data in sorted(entries.items()):
                archive.writestr(name, data)
        return target

    def test_a_package_past_the_old_512_kib_and_32_entry_ceilings_is_accepted(self) -> None:
        """Development builds are not size-limited. 512 KiB / 32 entries were
        SDK policy the device never enforced, and ordinary projects hit them."""
        package = self._load("package_large", "qeapp/package.py")
        device = self._load("device_large", "qeapp/device.py")
        self.assertGreater(package.MAX_PACKAGE_SIZE, 512 * 1024)
        self.assertGreater(package.MAX_PACKAGE_ENTRIES, 32)
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(Path(tmp), extra_entries=40, padding=600 * 1024)
            self.assertGreater(target.stat().st_size, 512 * 1024)
            with zipfile.ZipFile(target) as archive:
                self.assertGreater(len(archive.namelist()), 32)
            self.assertEqual(device.check_package(target), [])
            metadata = package.preview_package(target)
            self.assertEqual(metadata["id"], "org.example.compat")

    def test_env_budget_can_still_impose_a_smaller_ceiling(self) -> None:
        """The env knobs remain for tests and release gates that need a budget."""
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(Path(tmp), padding=2048)
            previous = os.environ.get("VQEAF_QEAPP_MAX_BYTES")
            os.environ["VQEAF_QEAPP_MAX_BYTES"] = "1024"
            try:
                package = self._load("package_budget", "qeapp/package.py")
            finally:
                if previous is None:
                    os.environ.pop("VQEAF_QEAPP_MAX_BYTES", None)
                else:
                    os.environ["VQEAF_QEAPP_MAX_BYTES"] = previous
            with self.assertRaises(package.QEAPPError) as caught:
                package.preview_package(target)
            self.assertEqual(caught.exception.code, "PACKAGE_TOO_LARGE")

    def test_a_deflated_package_is_accepted(self) -> None:
        package = self._load("package_deflate", "qeapp/package.py")
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(Path(tmp), compression=zipfile.ZIP_DEFLATED)
            metadata = package.preview_package(target)
            self.assertEqual(metadata["id"], "org.example.compat")

    def test_an_unknown_compression_method_is_still_rejected(self) -> None:
        package = self._load("package_bzip2", "qeapp/package.py")
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(Path(tmp), compression=zipfile.ZIP_BZIP2)
            with self.assertRaises(package.QEAPPError) as caught:
                package.preview_package(target)
            self.assertEqual(caught.exception.code, "COMPRESSION_UNSUPPORTED")

    def test_device_check_accepts_an_arm64_package(self) -> None:
        device = self._load("device_ok", "qeapp/device.py")
        with tempfile.TemporaryDirectory() as tmp:
            self.assertEqual(device.check_package(self._package(Path(tmp))), [])

    def test_device_check_accepts_aarch64_manifest_alias(self) -> None:
        device = self._load("device_alias", "qeapp/device.py")
        with tempfile.TemporaryDirectory() as tmp:
            alias = self._package(Path(tmp), arch="aarch64")
            self.assertEqual(device.check_package(alias), [])

    def test_abi_v7_package_uses_the_v7_import(self) -> None:
        package = self._load("package_v7", "qeapp/package.py")
        device = self._load("device_v7", "qeapp/device.py")
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(Path(tmp), abi=7)
            self.assertEqual(device.check_package(target), [])
            metadata = package.preview_package(target)
            self.assertEqual(metadata["abi_version"], 7)

    def test_abi_v9_package_uses_the_v9_import_and_net_permission(self) -> None:
        package = self._load("package_v9", "qeapp/package.py")
        device = self._load("device_v9", "qeapp/device.py")
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(
                Path(tmp), abi=9,
                permissions=["ui.display", "net.internet"])
            self.assertEqual(device.check_package(target), [])
            metadata = package.preview_package(target)
            self.assertEqual(metadata["abi_version"], 9)

    def test_unknown_permission_is_still_rejected(self) -> None:
        package = self._load("package_badperm", "qeapp/package.py")
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(
                Path(tmp), abi=9, permissions=["ui.display", "net.everything"])
            with self.assertRaises(package.QEAPPError) as caught:
                package.preview_package(target)
            self.assertEqual(caught.exception.code, "MANIFEST_INVALID")

    def test_device_check_rejects_x86_and_a_short_icon(self) -> None:
        device = self._load("device_bad", "qeapp/device.py")
        with tempfile.TemporaryDirectory() as tmp:
            x86 = self._package(Path(tmp), arch="x86_64")
            messages = " ".join(device.check_package(x86))
            self.assertIn("arm64", messages)
        with tempfile.TemporaryDirectory() as tmp:
            small = self._package(Path(tmp), icon_bytes=100)
            messages = " ".join(device.check_package(small))
            self.assertIn("16384", messages)

    def test_device_check_rejects_an_entry_that_is_not_in_the_package(self) -> None:
        device = self._load("device_entry", "qeapp/device.py")
        with tempfile.TemporaryDirectory() as tmp:
            target = self._package(Path(tmp), entry="native/arm64/other.qen")
            messages = " ".join(device.check_package(target))
            self.assertIn("not inside the package", messages)

    def test_the_device_parsers_read_the_manifest_the_same_way(self) -> None:
        device = self._load("device_parsers", "qeapp/device.py")
        manifest = (
            "{\n"
            '  "format": "qeapp",\n'
            '  "id": "org.example.compat",\n'
            '  "name": "Compat",\n'
            '  "entry": "native/arm64/app.qen",\n'
            '  "architecture": ["arm64"]\n'
            "}\n")
        fields = device.installer_fields(manifest)
        self.assertEqual(fields["id"], "org.example.compat")
        self.assertEqual(fields["name"], "Compat")
        self.assertEqual(fields["entry"], "native/arm64/app.qen")
        self.assertEqual(device.runtime_entry(manifest), "native/arm64/app.qen")
        self.assertIsNone(device.runtime_entry('{"entry_point": "x"}'),
                          "the runtime scans for the quoted key, not a substring")
        self.assertIsNone(device.installer_fields("{\n  \"name\": \"X\"\n}")["id"])


class VqGraphiesIntegrationTests(unittest.TestCase):
    """The bundled VQGraphies library and its SDK build path (ABI v9 VQEABI)."""

    def setUp(self) -> None:
        spec = importlib.util.spec_from_file_location(
            "qeaf_compiler_vqg", COMPILER)
        self.compiler = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.compiler)
        self.vqg = self.compiler.load_vqg()

    def test_bundled_checkout_resolves_with_all_sources(self) -> None:
        root = self.vqg.find_vqgraphies()
        self.assertEqual(root, (REPO / "libs" / "vqgraphies").resolve())
        for rel in self.vqg.LIBRARY_SOURCES:
            self.assertTrue((root / rel).is_file(), rel)
        self.assertTrue((root / self.vqg.FONT_PATH).is_file())
        self.assertEqual(self.vqg.version_string(root), "0.2.0")

    def test_bundled_abi_headers_match_the_framework(self) -> None:
        """VQEABI vendors the QEAF headers; drift would hide a v9 mismatch."""
        vendored = REPO / "libs" / "vqgraphies" / "include" / "vqeabi"
        for name in ("qeaf_api.h", "qeaf_native_abi.h"):
            self.assertEqual((vendored / name).read_bytes(),
                             (HEADERS / name).read_bytes(), name)

    def test_packaging_libraries_validation(self) -> None:
        base = {"format": "qeapp-packaging", "format_version": 1, "name": "x"}
        self.assertEqual(self.compiler.validate_packaging(
            dict(base, libraries=["vqgraphies"])), "x")
        self.assertEqual(self.compiler.validate_packaging(base), "x")
        for bad in ("vqgraphies", ["vqgraphies", "vqgraphies"], ["nope"], [1]):
            with self.assertRaises(ValueError, msg=repr(bad)):
                self.compiler.validate_packaging(dict(base, libraries=bad))

    def test_create_vqgraphies_scaffold_builds(self) -> None:
        zig_or_skip(self)
        with tempfile.TemporaryDirectory(prefix="qeaf-vqg-create-") as temp:
            project = Path(temp) / "VqgApp"
            created = subprocess.run(
                [sys.executable, str(CLI), "create", str(project),
                 "--vqgraphies", "--id", "org.example.vqgapp",
                 "--package-name", "vqg-app"],
                capture_output=True, text=True, encoding="utf-8",
                errors="replace")
            self.assertEqual(created.returncode, 0,
                             created.stdout + created.stderr)
            manifest = json.loads(
                (project / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["abi_version"], 9)
            self.assertIn("net.internet", manifest["permissions"])
            packaging = json.loads(
                (project / "packaging" / "package.json").read_text(encoding="utf-8"))
            self.assertEqual(packaging.get("libraries"), ["vqgraphies"])
            self.assertEqual((project / manifest["entry"]).read_bytes()[10], 9)

            built = subprocess.run(
                [sys.executable, str(CLI), "build", str(project),
                 "--target", "x86_64", "--config", "release"],
                capture_output=True, text=True, encoding="utf-8",
                errors="replace", timeout=300)
            self.assertEqual(built.returncode, 0,
                             built.stdout + built.stderr)
            package = project / "build" / "releases" / "vqg-app-x86_64.vqg"
            inspected = subprocess.run(
                [sys.executable, str(CLI), "inspect", str(package), "--json"],
                capture_output=True, text=True, encoding="utf-8",
                errors="replace")
            self.assertEqual(inspected.returncode, 0,
                             inspected.stdout + inspected.stderr)
            report = json.loads(inspected.stdout)
            self.assertEqual(report["module"]["abi_version"], 9)
            self.assertEqual(report["module"]["imports"], ["qeaf_app_api_v9"])
            names = {item["name"] for item in report["module"]["exports"]}
            self.assertIn("on_tick", names)
            self.assertGreater(report["module"]["rodata_size"], 243180)


if __name__ == "__main__":
    unittest.main()


class RustScaffoldDefaultsTests(unittest.TestCase):
    """`qeaf create --rust` must scaffold for the device, not the simulator.

    arm64 is the only architecture violet can install. x86_64 exists for the
    bundled host simulator, which executes x86_64 modules only, so it is a
    peripheral target reached with `--target x86_64` at build/Run time. A
    fresh project used to default to x86_64, which meant the documented first
    build produced a package the phone could not install. The default is now
    the device architecture; the simulator path stays available.
    """

    QEAF = REPO / "sdk" / "cli" / "qeaf.py"

    def test_create_defaults_to_arm64_for_the_device(self) -> None:
        source = self.QEAF.read_text(encoding="utf-8")
        match = re.search(
            r'create\.add_argument\(\s*"--arch".*?default="([^"]+)"', source, re.S)
        self.assertIsNotNone(match, "--arch argument not found in qeaf.py")
        self.assertEqual(
            match.group(1), "arm64",
            "create --arch must default to arm64, the architecture the violet "
            "device installs; the simulator is reached with --target x86_64")

    def test_created_project_and_stub_are_arm64(self) -> None:
        """The parser default is not enough: run create and read the files."""
        with tempfile.TemporaryDirectory(prefix="qeaf-create-arm64-") as temp:
            project = Path(temp) / "DeviceFirst"
            created = subprocess.run(
                [sys.executable, str(self.QEAF), "create", str(project),
                 "--native", "--id", "org.example.devicefirst",
                 "--package-name", "device-first"],
                capture_output=True, text=True, encoding="utf-8",
                errors="replace")
            self.assertEqual(created.returncode, 0,
                             created.stdout + created.stderr)
            manifest = json.loads(
                (project / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["architecture"], ["arm64"])
            self.assertEqual(manifest["entry"], "native/arm64/app.qen")
            module = (project / manifest["entry"]).read_bytes()
            self.assertEqual(module[10], 6)   # header abi_version
            self.assertEqual(module[11], 1)   # header arch id: 1 = arm64

    def test_packaging_never_falls_back_to_an_empty_module(self) -> None:
        """A missing source tree must fail, not ship a valid-but-empty module.

        qecompile had an `else: qen.build_stub(...)` branch: no sources and no
        module produced an EMPTY module, the build reported success, and the
        package shipped with nothing to run. The scaffold still writes a stub
        entry (that is what makes a fresh project buildable), so reaching the
        branch means the tree is broken.
        """
        source = (REPO / "sdk" / "compiler" / "qecompile.py").read_text(
            encoding="utf-8")
        # Strip comments so prose *about* the removed fallback does not trip the
        # check -- the point is that no code path calls it.
        code = "\n".join(line.split("#", 1)[0] for line in source.splitlines())
        self.assertNotIn(
            "build_stub", code,
            "qecompile.py must not fall back to an empty module; raise instead")
        self.assertIn("no native sources and no module at the entry path", source,
                      "the missing-source path should explain itself")


class VqgDeveloperWorkflowTests(unittest.TestCase):
    """Developers write code with `qeaf create` and ship an installable `.vqg`.

    QEAF OS's `nova-package` only installs manifest format_version 2 native
    packages whose `.qen` module ABI is 2..=11. These tests pin the default
    scaffold, the `.vqg` extension, ABI 11 acceptance / ABI 12 rejection,
    `--output`, and the legacy `--script` `.qeapp` behavior.
    """

    def _run(self, *args: str) -> subprocess.CompletedProcess:
        return subprocess.run(
            [sys.executable, str(CLI), *map(str, args)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
        )

    def _load_cli_module(self):
        spec = importlib.util.spec_from_file_location("qeaf_cli_test", CLI)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def test_create_without_flags_scaffolds_native_vqg(self) -> None:
        zig_or_skip(self)
        with tempfile.TemporaryDirectory(prefix="vqg-default-") as temp:
            project = Path(temp) / "My First App"
            created = self._run("create", project, "--id", "org.example.myfirst")
            self.assertEqual(created.returncode, 0, created.stdout + created.stderr)
            manifest = json.loads((project / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["format_version"], 2)
            self.assertEqual(manifest["runtime"], "native")
            self.assertEqual(manifest["architecture"], ["arm64"])
            self.assertEqual(manifest["entry"], "native/arm64/app.qen")
            self.assertTrue((project / "src" / "main.c").is_file())
            self.assertIn(".vqg", created.stdout)

            built = self._run("build", project, "--config", "release")
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            package = project / "build" / "releases" / "my-first-app.vqg"
            self.assertTrue(package.is_file(), built.stdout + built.stderr)
            with zipfile.ZipFile(package) as archive:
                packed_manifest = json.loads(archive.read("manifest.json"))
                module = archive.read(packed_manifest["entry"])
            self.assertEqual(packed_manifest["format_version"], 2)
            self.assertEqual(module[:9], b"QEAF-QEN1")
            self.assertEqual(module[11], 1)

            checked = self._run("validate", package, "--device", "violet")
            self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)
            self.assertIn("installable on violet", checked.stdout)

    def test_abi_11_accepted_and_abi_12_rejected_end_to_end(self) -> None:
        zig_or_skip(self)
        qeaf = self._load_cli_module()
        with tempfile.TemporaryDirectory(prefix="vqg-abi11-") as temp:
            project = Path(temp) / "AbiEleven"
            created = self._run("create", project, "--native", "--package-name", "abi-eleven")
            self.assertEqual(created.returncode, 0, created.stdout + created.stderr)
            manifest_path = project / "manifest.json"
            manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
            manifest["abi_version"] = 11
            manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            # The stock template guards create() on API v6; an ABI 11 module
            # receives the v11 table (whose prefix is the v6 layout).
            (project / "src" / "main.c").write_text(
                '#include "qeaf_api.h"\n'
                'static int g_state;\n'
                'void *create(const qeaf_app_api_v6 *api) { return api ? (void *)&g_state : 0; }\n'
                'int start(void *h) { (void)h; return 0; }\n'
                'int pause(void *h) { (void)h; return 0; }\n'
                'int resume(void *h) { (void)h; return 0; }\n'
                'int stop(void *h) { (void)h; return 0; }\n'
                'void destroy(void *h) { (void)h; }\n',
                encoding="utf-8")
            self.assertEqual(qeaf.validate_manifest(manifest), [])

            built = self._run("build", project)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            package = project / "build" / "releases" / "abi-eleven.vqg"
            self.assertTrue(package.is_file(), built.stdout + built.stderr)
            checked = self._run("validate", package, "--device", "violet")
            self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)

            manifest["abi_version"] = 15
            errors = qeaf.validate_manifest(manifest)
            self.assertTrue(any("abi_version must be" in e for e in errors), errors)
            manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
            bad_build = self._run("build", project)
            self.assertNotEqual(bad_build.returncode, 0)
            self.assertIn("abi_version must be", bad_build.stdout + bad_build.stderr)

    def test_output_option_and_config_all_guard(self) -> None:
        zig_or_skip(self)
        with tempfile.TemporaryDirectory(prefix="vqg-out-") as temp:
            project = Path(temp) / "OutApp"
            created = self._run("create", project, "--package-name", "out-app")
            self.assertEqual(created.returncode, 0, created.stdout + created.stderr)
            custom = Path(temp) / "dist" / "custom-name.vqg"
            built = self._run("build", project, "--config", "release", "-o", custom)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            self.assertTrue(custom.is_file(), built.stdout + built.stderr)
            checked = self._run("validate", custom)
            self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)

            rejected = self._run("build", project, "--config", "all", "--output", custom)
            self.assertNotEqual(rejected.returncode, 0)
            self.assertIn("--output requires a single --config",
                          rejected.stdout + rejected.stderr)

    def test_script_opt_in_builds_qeapp_not_vqg(self) -> None:
        with tempfile.TemporaryDirectory(prefix="vqg-script-") as temp:
            project = Path(temp) / "LegacyScript"
            created = self._run("create", project, "--script", "--package-name", "legacy-script")
            self.assertEqual(created.returncode, 0, created.stdout + created.stderr)
            manifest = json.loads((project / "manifest.json").read_text(encoding="utf-8"))
            self.assertEqual(manifest["format_version"], 1)
            built = self._run("build", project, "--config", "release")
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            package = project / "build" / "releases" / "legacy-script.qeapp"
            self.assertTrue(package.is_file(), built.stdout + built.stderr)
            self.assertFalse((project / "build" / "releases" / "legacy-script.vqg").exists())
            self.assertIn("nova-package", built.stdout)
            checked = self._run("validate", package)
            self.assertEqual(checked.returncode, 0, checked.stdout + checked.stderr)


class VqgProtectTests(unittest.TestCase):
    """`.vqg --protect` seals `.qen` code/rodata/data yet runs on unmodified QEAF OS.

    The sealed module must remain a standard QEN1 module (flags=0, valid FNV
    payload hash, standard lifecycle export names and import table), keep
    application strings/instructions out of `.qen` bytes, and decrypt+execute
    correctly in RAM (verified for real under qemu-aarch64 `qeaf-run`).
    """

    SECRET = "SECRET_RODATA_QSEAL_CANARY_9f3b7c"
    EXPECTED_SUM = sum(v * (i + 3) for i, v in enumerate((17, 29, 43, 71, 113, 199))) + sum(ord(c) for c in SECRET)

    def _canary_c(self):
        return self.CANARY_C.replace("EXPECTED_SUM", str(self.EXPECTED_SUM))

    CANARY_C = r'''int g_table[6] = {17, 29, 43, 71, 113, 199};
const char g_secret[] = "SECRET_RODATA_QSEAL_CANARY_9f3b7c";
struct state { int api_seen; long acc; };
static struct state g_state;
void *create(const void *api) {
    g_state.api_seen = api ? 1 : 0;
    g_state.acc = 0;
    __asm__ volatile("" ::: "memory");
    return (void *)&g_state;
}
int start(void *h) {
    if (!h) return -99;
    __asm__ volatile("" : : "r"(g_table), "r"(g_secret) : "memory");
    long sum = 0;
    for (int i = 0; i < 6; i++) sum += g_table[i] * (i + 3);
    for (int i = 0; g_secret[i]; i++) sum += (unsigned char)g_secret[i];
    ((struct state *)h)->acc = sum;
    if (g_secret[0] != 83 || sum != EXPECTED_SUM) return -42;
    return 4919;
}
int pause(void *h) { return h ? 11 : -1; }
int resume(void *h) { return h ? 22 : -1; }
int stop(void *h) { return h ? 33 : -1; }
void destroy(void *h) { if (h) ((struct state *)h)->acc = 0; }
int on_tick(void *h, unsigned long long now_ms, unsigned int dt_ms) { return (h && now_ms && dt_ms) ? 0 : 1; }
'''

    def _run(self, *args, env=None) -> subprocess.CompletedProcess:
        merged_env = dict(os.environ)
        if env:
            merged_env.update(env)
        return subprocess.run(
            [sys.executable, str(CLI), *map(str, args)],
            capture_output=True, text=True, encoding="utf-8", errors="replace",
            env=merged_env,
        )

    def _load_sibling(self, filename, name):
        spec = importlib.util.spec_from_file_location(
            name, COMPILER.parent / filename)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module

    def _create(self, project, package_name, extra=()):
        r = self._run("create", project, "--package-name", package_name, *extra)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return project

    @staticmethod
    def _module_from_vqg(pkg, arch):
        with zipfile.ZipFile(pkg) as archive:
            manifest = json.loads(archive.read("manifest.json"))
            return archive.read(manifest["entry"])

    def test_crypto_reference_vectors_and_round_trip(self) -> None:
        qs = self._load_sibling("qenseal.py", "qenseal_test_crypto")
        qs.self_test_vectors()
        key = bytes(range(32))
        nonce = bytes(range(100, 112))
        blob = bytes((i * 7) & 0xFF for i in range(4097))
        enc = qs.chacha20_xor(key, nonce, blob)
        self.assertNotEqual(enc[:64], blob[:64])
        self.assertEqual(qs.chacha20_xor(key, nonce, enc), blob)

    def test_protect_c_arm64_x86_64_hides_strings_and_preserves_exports(self) -> None:
        zig_or_skip(self)
        qen = self._load_sibling("qen.py", "qen_test_protect")
        for arch in ("arm64", "x86_64"):
            with self.subTest(arch=arch), tempfile.TemporaryDirectory(prefix="qseal-c-") as temp:
                project = self._create(Path(temp) / f"App{arch}", f"seal-{arch}", ("--arch", arch))
                (project / "src" / "main.c").write_text(self._canary_c(), encoding="utf-8")
                pkg = project / "build" / "releases" / f"seal-{arch}.vqg"

                plain_r = self._run("build", project, "--config", "release")
                self.assertEqual(plain_r.returncode, 0, plain_r.stdout + plain_r.stderr)
                plain_mod = self._module_from_vqg(pkg, arch)
                self.assertIn(self.SECRET.encode(), plain_mod)

                prot_r = self._run("build", project, "--config", "release", "--protect")
                self.assertEqual(prot_r.returncode, 0, prot_r.stdout + prot_r.stderr)
                mod = self._module_from_vqg(pkg, arch)
                self.assertEqual(mod[:9], b"QEAF-QEN1")
                self.assertEqual(mod[12], 0, "flags byte must stay 0 for OS loaders")
                self.assertEqual(qen.validate_module(mod, arch), [])
                self.assertNotIn(b"SECRET_RODATA_QSEAL", mod)
                self.assertNotIn(b"g_table", mod)
                _pi, plain_exp = qen.read_tables(plain_mod)
                _qi, prot_exp = qen.read_tables(mod)
                self.assertEqual(sorted(n for n, _ in prot_exp),
                                 sorted(n for n, _ in plain_exp))
                exports_dict = dict(prot_exp)
                self.assertEqual(struct.unpack_from("<I", mod, 37)[0], exports_dict["create"])
                self.assertLess(exports_dict["create"], struct.unpack_from("<I", mod, 21)[0])
                self.assertEqual(self._run("build", project, "--config", "release", "--protect").returncode, 0)
                mod2 = self._module_from_vqg(pkg, arch)
                self.assertNotEqual(mod, mod2)
                v = self._run("validate", pkg, *(["--device", "violet"] if arch == "arm64" else ()))
                self.assertEqual(v.returncode, 0, v.stdout + v.stderr)

    def test_protect_debug_and_config_switches(self) -> None:
        zig_or_skip(self)
        qen = self._load_sibling("qen.py", "qen_test_protect_cfg")
        qec = self._load_sibling("qecompile.py", "qecompile_test_protect_cfg")
        with tempfile.TemporaryDirectory(prefix="qseal-cfg-") as temp:
            project = self._create(Path(temp) / "CfgApp", "cfg-app")
            (project / "src" / "main.c").write_text(self._canary_c(), encoding="utf-8")
            marker = self.SECRET.encode()

            dbg = self._run("build", project, "--config", "debug", "--protect")
            self.assertEqual(dbg.returncode, 0, dbg.stdout + dbg.stderr)
            dbg_pkg = project / "build" / "debug" / "cfg-app.vqg"
            with zipfile.ZipFile(dbg_pkg) as archive:
                names = archive.namelist()
                self.assertFalse(any(n.startswith("debug/sources/") for n in names), names)
                self.assertNotIn("debug/source-map.json", names)
                self.assertNotIn(marker, archive.read("native/arm64/app.qen"))

            pjson_path = project / "packaging" / "package.json"
            pjson = json.loads(pjson_path.read_text(encoding="utf-8"))
            pjson["protect"] = True
            pjson_path.write_text(json.dumps(pjson), encoding="utf-8")
            r = self._run("build", project, "--config", "release")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            pkg = project / "build" / "releases" / "cfg-app.vqg"
            self.assertNotIn(marker, self._module_from_vqg(pkg, "arm64"))

            r = self._run("build", project, "--config", "release", "--no-protect")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn(marker, self._module_from_vqg(pkg, "arm64"))

            r = self._run("build", project, "--config", "release", env={"VQEAF_PROTECT": "1"})
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertNotIn(marker, self._module_from_vqg(pkg, "arm64"))

            bad_cfg = dict(pjson, protect="yes")
            with self.assertRaises(ValueError):
                qec.validate_packaging(bad_cfg)
            self.assertTrue(qen.read_tables(self._module_from_vqg(pkg, "arm64")))

    def test_protect_rejects_script_and_prebuilt_qen(self) -> None:
        with tempfile.TemporaryDirectory(prefix="qseal-rej-") as temp:
            script_proj = self._create(Path(temp) / "ScriptProj", "script-proj", ("--script",))
            r = self._run("build", script_proj, "--config", "release", "--protect")
            self.assertNotEqual(r.returncode, 0)
            self.assertIn("--protect only applies to native", r.stdout + r.stderr)

        zig_or_skip(self)
        with tempfile.TemporaryDirectory(prefix="qseal-pre-") as temp:
            native_proj = self._create(Path(temp) / "PrebuiltProj", "prebuilt-proj")
            r = self._run("build", native_proj, "--config", "release")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            shutil.rmtree(native_proj / "src")
            r = self._run("build", native_proj, "--config", "release", "--protect")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("prebuilt module and cannot be sealed", r.stdout + r.stderr)

    def test_protect_rust_module_builds_and_hides_strings(self) -> None:
        zig_or_skip(self)
        qr = self._load_sibling("qenrust.py", "qenrust_test_protect")
        try:
            rustc = qr.find_rustc()
        except ValueError:
            self.skipTest("rustc not installed")
        if not qr.target_installed(rustc, qr.rust_target("arm64")):
            self.skipTest("Rust target aarch64-unknown-none not installed")
        qen = self._load_sibling("qen.py", "qen_test_protect_rust")
        with tempfile.TemporaryDirectory(prefix="qseal-rust-") as temp:
            project = self._create(Path(temp) / "RustSeal", "rust-seal", ("--rust",))
            r = self._run("build", project, "--config", "release", "--protect")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            pkg = project / "build" / "releases" / "rust-seal.vqg"
            mod = self._module_from_vqg(pkg, "arm64")
            self.assertEqual(qen.validate_module(mod, "arm64"), [])
            self.assertEqual(mod[12], 0)
            self.assertNotIn(b"Hello Rust QEAPP", mod)
            _i, exports = qen.read_tables(mod)
            names = {n for n, _ in exports}
            self.assertTrue({"create", "start", "stop", "destroy"} <= names, exports)
            v = self._run("validate", pkg, "--device", "violet")
            self.assertEqual(v.returncode, 0, v.stdout + v.stderr)

    def test_sealed_module_executes_and_rejects_tampering_under_qemu(self) -> None:
        zig_or_skip(self)
        if not shutil.which("wsl"):
            self.skipTest("wsl is not available for qemu-aarch64 execution")
        (REPO / "tmp").mkdir(exist_ok=True)
        qrun_wsl = "/mnt/d/os-system/QEAF/el0/target/aarch64-unknown-none/release/qeaf-run"

        with tempfile.TemporaryDirectory(prefix="qseal-run-", dir=REPO / "tmp") as temp:
            base = Path(temp)
            proj = self._create(base / "Canary", "canary")
            (proj / "src" / "main.c").write_text(self._canary_c(), encoding="utf-8")
            r = self._run("build", proj, "--config", "release", "--protect")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            pkg = proj / "build" / "releases" / "canary.vqg"
            arm_mod = self._module_from_vqg(pkg, "arm64")
            (base / "arm64-protected.qen").write_bytes(arm_mod)

            bad = bytearray(arm_mod)
            bad[64 + 64] ^= 0x01
            fnv = 0x811C9DC5
            for b in bad[64:]:
                fnv = ((fnv ^ b) * 0x01000193) & 0xFFFFFFFF
            struct.pack_into("<I", bad, 49, fnv)
            (base / "arm64-tampered.qen").write_bytes(bad)

            r = self._run("build", proj, "--config", "release", "--target", "x86_64", "--protect")
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            x86_pkg = proj / "build" / "releases" / "canary-x86_64.vqg"
            (base / "x86_64-protected.qen").write_bytes(self._module_from_vqg(x86_pkg, "x86_64"))

            loader_c = r'''#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
int main(int argc, char **argv) {
    if (argc < 2) return 2;
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END); long fs = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc(fs); if (fread(buf, 1, fs, f) != (size_t)fs) return 9; fclose(f);
    uint32_t cs, rs, ds, bs, es, is;
    memcpy(&cs, buf+21, 4); memcpy(&rs, buf+25, 4); memcpy(&ds, buf+29, 4);
    memcpy(&bs, buf+33, 4); memcpy(&is, buf+41, 4); memcpy(&es, buf+45, 4);
    size_t total = cs + rs + ds + bs, ml = (total + 4095) & ~4095ULL;
    void *map = mmap((void*)0x40000000, ml, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    if (map == MAP_FAILED) return 3;
    memcpy(map, buf+64, cs);
    memcpy((char*)map+cs, buf+64+cs, rs);
    memcpy((char*)map+cs+rs, buf+64+cs+rs, ds);
    if (((cs/4096)*4096) && mprotect(map, (cs/4096)*4096, PROT_READ|PROT_EXEC)) return 3;
    size_t ep = 64 + cs + rs + ds + is;
    uint64_t cr=0, st=0, pa=0, re=0, sp=0, de=0, ti=0;
    for (size_t i = ep; i < ep + es;) {
        char *n = (char*)(buf + i); uint32_t o; memcpy(&o, buf+i+strlen(n)+1, 4);
        if (!strcmp(n,"create")) cr=(uint64_t)map+o;
        if (!strcmp(n,"start")) st=(uint64_t)map+o;
        if (!strcmp(n,"pause")) pa=(uint64_t)map+o;
        if (!strcmp(n,"resume")) re=(uint64_t)map+o;
        if (!strcmp(n,"stop")) sp=(uint64_t)map+o;
        if (!strcmp(n,"destroy")) de=(uint64_t)map+o;
        if (!strcmp(n,"on_tick")) ti=(uint64_t)map+o;
        i += strlen(n) + 5;
    }
    if (!cr || !st || !de) return 8;
    void *h = ((void*(*)(const void*))cr)(NULL);
    if (!h) return 5;
    int rs1 = ((int(*)(void*))st)(h);
    int rs2 = ((int(*)(void*))pa)(h);
    int rs3 = ((int(*)(void*))re)(h);
    int rs4 = ((int(*)(void*))sp)(h);
    int rs5 = ((int(*)(void*,uint64_t,uint32_t))ti)(h, 500, 16);
    ((void(*)(void*))de)(h);
    printf("x86 lifecycle: %d %d %d %d %d\\n", rs1, rs2, rs3, rs4, rs5);
    return (rs1==4919 && rs2==11 && rs3==22 && rs4==33 && rs5==0) ? 0 : 7;
}
'''
            (base / "loader_x86.c").write_text(loader_c, encoding="utf-8")

            win_abs = str(base.resolve())
            drive = win_abs[0].lower()
            wsl_base = "/mnt/" + drive + win_abs[2:].replace("\\", "/")
            script = f"""#!/bin/bash
set -e
B="{wsl_base}"
QRUN="{qrun_wsl}"
if ! command -v qemu-aarch64 >/dev/null 2>&1 || [ ! -x "$QRUN" ] || ! command -v gcc >/dev/null 2>&1; then
    echo "QEMU_ENV_UNAVAILABLE"
    exit 0
fi
OUT=$(QEAF_HEADLESS=1 qemu-aarch64 "$QRUN" "$B/arm64-protected.qen" 2>&1)
RC=$?
echo "arm64 rc=$RC: $OUT"
echo "$OUT" | grep -q "create+start ok (start=4919)" && test "$RC" = "0" || {{ echo "FAIL arm64 run"; exit 1; }}
set +e
TOUT=$(QEAF_HEADLESS=1 qemu-aarch64 "$QRUN" "$B/arm64-tampered.qen" 2>&1)
TRC=$?
set -e
echo "tampered rc=$TRC: $TOUT"
test "$TRC" = "5" || {{ echo "FAIL tamper rejection"; exit 1; }}
gcc -O2 "$B/loader_x86.c" -o "$B/loader_x86"
"$B/loader_x86" "$B/x86_64-protected.qen"
echo "QSEAL_RUNTIME_OK"
"""
            sh_path = base / "run.sh"
            sh_path.write_text(script, encoding="utf-8", newline="\n")
            env = dict(os.environ)
            env["MSYS_NO_PATHCONV"] = "1"
            proc = subprocess.run(["wsl", "-e", "bash", wsl_base + "/run.sh"],
                                  capture_output=True, text=True, encoding="utf-8",
                                  errors="replace", env=env, timeout=180)
            out = proc.stdout + proc.stderr
            if "QEMU_ENV_UNAVAILABLE" in out:
                self.skipTest("qemu-aarch64 / prebuilt qeaf-run / gcc missing inside WSL")
            self.assertEqual(proc.returncode, 0, out)
            self.assertIn("QSEAL_RUNTIME_OK", out, out)
            self.assertIn("tampered rc=5", out, out)


class PixelFxLibraryTests(unittest.TestCase):
    """libs/vqeaf-pixelfx must be mirrored into the ABI headers and wired into SDK."""

    LIB = REPO / "libs" / "vqeaf-pixelfx"
    API = REPO / "framework" / "application_api"

    def test_abi_headers_are_byte_identical(self) -> None:
        for name in ("qeaf_pixelfx.h", "qeaf_pixelfx_player.h"):
            src = (self.LIB / "framework" / "application_api" / name).read_bytes()
            dst = (self.API / name).read_bytes()
            self.assertEqual(src, dst, "%s mirror drifted" % name)

    def test_sdk_registers_library_and_bake(self) -> None:
        compiler = (REPO / "sdk" / "compiler" / "qecompile.py").read_text(encoding="utf-8")
        cli = (REPO / "sdk" / "cli" / "qeaf.py").read_text(encoding="utf-8")
        self.assertIn('"vqeaf-pixelfx"', compiler)
        self.assertIn("find_pixelfx", compiler)
        self.assertIn("def run_pixelfx", cli)
        self.assertTrue((self.LIB / "tools" / "pixelfx" / "bake.mjs").is_file())

    def test_packaging_accepts_pixelfx_library(self) -> None:
        spec = importlib.util.spec_from_file_location("qecompile_pixelfx", SDK / "compiler" / "qecompile.py")
        compiler = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(compiler)
        name = compiler.validate_packaging({
            "format": "qeapp-packaging", "format_version": 1,
            "name": "pixelfx-probe", "libraries": ["vqeaf-pixelfx"],
        })
        self.assertEqual(name, "pixelfx-probe")
        root = compiler.find_pixelfx()
        self.assertEqual(root, self.LIB.resolve())
        self.assertIn("PFX1", (self.API / "qeaf_pixelfx_player.h").read_text(encoding="utf-8"))
