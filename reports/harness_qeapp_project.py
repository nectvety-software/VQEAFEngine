"""Gate: new QEAPP projects scaffold like examples/*-qeapp, build .qeapp and run the VM.

Run:  python reports/harness_qeapp_project.py
Offscreen IDE harness + real SDK build + qeaf-sim smoke. Cleans up its registry
entries and temp projects on exit.
"""
from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
os.environ.setdefault("PYTHONIOENCODING", "utf-8")

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO / "app"))

from PySide6.QtWidgets import QApplication  # noqa: E402

app = QApplication.instance() or QApplication([])

import qeapp_sdk  # noqa: E402
from project_store import ProjectStore  # noqa: E402
from qeapp_runner import QeappRunner  # noqa: E402
from widgets.new_project_dialog import NewProjectDialog  # noqa: E402
import main as ide_main  # noqa: E402

CHECKS: list[tuple[str, bool, str]] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    CHECKS.append((name, bool(ok), detail))
    print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  [{detail}]" if detail else ""))


def spin_until(predicate, timeout_s: float) -> bool:
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        app.processEvents()
        if predicate():
            return True
        time.sleep(0.02)
    return False


def expected_layout(example: Path) -> set[str]:
    result = set()
    for p in example.rglob("*"):
        if not p.is_file():
            continue
        rel = p.relative_to(example)
        if "__pycache__" in rel.parts or rel.parts[0] == "build":
            continue
        result.add(rel.as_posix())
    return result


def cli_build(cli: Path, project: Path, config: str = "all") -> subprocess.CompletedProcess:
    env = dict(os.environ, VQEAF_SDK=str(cli), PYTHONIOENCODING="utf-8")
    return subprocess.run([sys.executable, str(cli), "build", str(project), "--config", config],
                          capture_output=True, text=True, encoding="utf-8", errors="replace",
                          env=env, cwd=str(project), timeout=180)


def cli_validate(cli: Path, package: Path) -> subprocess.CompletedProcess:
    env = dict(os.environ, VQEAF_SDK=str(cli), PYTHONIOENCODING="utf-8")
    return subprocess.run([sys.executable, str(cli), "validate", str(package)],
                          capture_output=True, text=True, encoding="utf-8", errors="replace",
                          env=env, timeout=60)


def main() -> int:
    cli = qeapp_sdk.resolve_sdk_cli()
    check("sdk-resolve", cli is not None, str(cli))
    if cli is None:
        return finish()
    store = ProjectStore()
    base = Path(tempfile.mkdtemp(prefix="qeapp_gate_"))
    created: list[Path] = []
    window = None
    try:
        # 1. Scaffold declarative QEAPP via the store (same call the dialog makes).
        info = store.create_project("Gate QEAPP", str(base), package_name="org.vqeaf.gate_qeapp",
                                    template_key="qeapp")
        proj = Path(info.path)
        created.append(proj)
        check("create-kind", info.kind == "qeapp")
        want = expected_layout(REPO / "examples" / "hello-qeapp")
        got = {p.relative_to(proj).as_posix() for p in proj.rglob("*")
               if p.is_file() and "__pycache__" not in p.parts}
        missing = sorted(want - got)
        check("layout-matches-example", not missing, f"missing={missing}" if missing else f"{len(want)} files")
        manifest = qeapp_sdk.read_manifest(proj)
        check("manifest-id", manifest is not None and manifest["id"] == "org.vqeaf.gate-qeapp",
              str(manifest and manifest.get("id")))
        check("manifest-name", manifest is not None and manifest["name"] == "Gate QEAPP")
        entry_text = (proj / "src" / "main.qe").read_text(encoding="utf-8")
        check("entry-script", entry_text.startswith("app GateQEAPP"), entry_text.splitlines()[0])
        check("packaging-name", qeapp_sdk.package_name(proj) == "gate-qeapp")
        check("icon-bytes", (proj / "assets" / "icon.rgba").stat().st_size == 16384)

        # 2. register_existing recognizes the QEAPP folder.
        again = store.register_existing(proj)
        check("register-existing", again.kind == "qeapp" and again.path == info.path)

        # 3. Real SDK build + validate (release and debug).
        proc = cli_build(cli, proj)
        check("cli-build", proc.returncode == 0, (proc.stderr or proc.stdout)[-200:])
        release = qeapp_sdk.package_path(proj, "release")
        debug = qeapp_sdk.package_path(proj, "debug")
        check("artifacts-exist", release.is_file() and debug.is_file(),
              f"{release.stat().st_size if release.is_file() else 0} B")
        for label, package in (("release", release), ("debug", debug)):
            verdict = cli_validate(cli, package)
            check(f"validate-{label}", verdict.returncode == 0, verdict.stdout.strip()[-120:])

        # 4. Native template scaffolds and builds too.
        native = store.create_project("Gate Native", str(base), template_key="qeapp-native")
        nproj = Path(native.path)
        created.append(nproj)
        nwant = expected_layout(REPO / "examples" / "terminal-qeapp")
        ngot = {p.relative_to(nproj).as_posix() for p in nproj.rglob("*")
                if p.is_file() and "__pycache__" not in p.parts}
        # The example targets arm64 (device); the IDE template targets x86_64
        # so the host VM can run it. Same shape, different arch folder.
        def norm(paths):
            return {re.sub(r"^native/(arm64|x86_64)/", "native/ARCH/", p) for p in paths}
        nmissing = sorted(norm(nwant) - norm(ngot))
        check("native-layout", not nmissing, f"missing={nmissing}" if nmissing else f"{len(nwant)} files")
        nproc = cli_build(cli, nproj)
        check("native-build", nproc.returncode == 0, (nproc.stderr or nproc.stdout)[-200:])
        nverdict = cli_validate(cli, qeapp_sdk.package_path(nproj, "release"))
        check("native-validate", nverdict.returncode == 0, nverdict.stdout.strip()[-120:])
        env = dict(os.environ, VQEAF_SDK=str(cli), PYTHONIOENCODING="utf-8")
        tests = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", "tests"],
                               capture_output=True, text=True, encoding="utf-8", errors="replace",
                               env=env, cwd=str(nproj), timeout=300)
        check("native-app-tests", tests.returncode == 0, (tests.stderr or tests.stdout)[-200:])

        # 5. Dialog defaults to QEAPP native (host-VM runnable) and follows the prefix.
        dialog = NewProjectDialog(str(base))
        check("dialog-default-qeapp", dialog.template_key == "qeapp-native")
        dialog.edit_name.setText("Tro Choi Moi")
        check("dialog-package-prefix", dialog.package_name == "org.vqeaf.tro_choi_moi", dialog.package_name)
        check("dialog-hides-vxp-cards", dialog.ratio_card.isHidden() and dialog.native_box.isHidden())
        dialog.kind_combo.setCurrentText("MRE VXP — C/coremre (cũ)")
        check("dialog-vxp-mode", dialog.template_key == "blank" and not dialog.ratio_card.isHidden())
        dialog.deleteLater()

        # 6. IDE opens the native QEAPP project with the QEAPP runner and builds from the UI.
        window = ide_main.MainWindow()
        window._open_project(native)
        check("ide-runner-swap", isinstance(window.runner, QeappRunner))
        check("ide-code-tabs", window.center_tabs is not None and window.center_tabs.count() >= 3,
              f"tabs={window.center_tabs.count() if window.center_tabs else 0}")
        check("ide-build-targets", window._build_targets == ide_main.QEAPP_BUILD_TARGETS)
        window._build_target("qeapp_build")
        done = spin_until(lambda: not window.runner.is_running, 120)
        check("ide-build-done", done)
        check("ide-build-artifact", window._last_artifact is not None
              and Path(str(window._last_artifact)).is_file(), str(window._last_artifact))

        # 6b. Run on a v1 (.qe) project must refuse with the SDK contract explained.
        v1_ok = window.runner.run_qeapp(str(proj))
        check("v1-run-guard", not v1_ok and "native ABI v2" in window.runner.last_error,
              window.runner.last_error[:100])

        # 7. Run the VM from the UI. qeaf-sim is run-to-completion: it executes
        # the app lifecycle, prints log/draws/framebuffer and exits 0 on success.
        vm_output: list[str] = []
        vm_results: list[tuple[int, bool]] = []
        window.qeapp_runner.output.connect(lambda line: vm_output.append(line))
        window.qeapp_runner.finished.connect(lambda code, ok: vm_results.append((code, ok)))
        window._build_target("qeapp_run")
        # Build+run is one pipeline: a single finished event fires at the end.
        done = spin_until(lambda: not window.runner.is_running and len(vm_results) >= 1, 120)
        check("ide-vm-finished", done, f"results={vm_results}")
        text = "\n".join(vm_output)
        check("ide-vm-app-log", "Hello Native QEAPP" in text,
              next((line for line in vm_output if "Hello Native" in line), "no app log"))
        check("ide-vm-lifecycle", "lifecycle:" in text and "create" in text and "start" in text)
        check("ide-vm-exit-zero", bool(vm_results) and vm_results[-1] == (0, True), str(vm_results[-1:]))
        check("ide-vm-framebuffer", "framebuffer:" in text)

        # 8. Regression: the legacy MRE VXP path still scaffolds and opens.
        vxp = store.create_project("Gate VXP", str(base), template_key="blank")
        vproj = Path(vxp.path)
        created.append(vproj)
        check("vxp-legacy-scaffold", vxp.kind == "vxp" and (vproj / "CMakeLists.txt").is_file()
              and (vproj / "src" / "main.c").is_file())
        window._open_project(vxp)
        check("vxp-ide-regression", isinstance(window.runner, ide_main.VxpRunner)
              and window.viewport_2d is not None)
        window.close()
        window.deleteLater()
        app.processEvents()
    finally:
        for path in created:
            try:
                store.remove(str(path))
            except Exception:
                pass
        shutil.rmtree(base, ignore_errors=True)
    return finish()


def finish() -> int:
    failed = [name for name, ok, _detail in CHECKS if not ok]
    print(f"\n{len(CHECKS) - len(failed)}/{len(CHECKS)} checks passed")
    if failed:
        print("FAILED:", ", ".join(failed))
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())