"""Re-apply prepare_app.py's overlay patches after a file was copied in raw.

`prepare_app.py` does not merely copy `app/` -> overlay; it then rewrites two files:

* `qeapp_sdk.py` gains `DEFAULT_DEVICE_PROFILE`, which the runner and the VM window
  read to select the Redmi Note 7 Pro panel.
* `qeapp_runner.py` gains the `--ui` simulator arguments, the started/stopped
  signals, `launch_vxpemu_artifact`, `is_vm_running` and `reload_qeapp`.

Copying the pre-patch source files (`app/qeapp_sdk.py`, `app/qeapp_runner.py`) over
the overlay — which is the natural way to propagate an edit — silently destroys
those additions, and the installed app then dies at startup with
"cannot import name 'DEFAULT_DEVICE_PROFILE'". This script restores them and
verifies the result, so that mistake is recoverable in seconds instead of a
15-minute repack.

Anchors are the `app/` originals, so this is safe to run on a freshly generated
overlay too: anything already patched simply fails its anchor and is skipped.

Usage: python restore_overlay_patches.py [overlay-dir]
Exits 0 and prints what it did; exits 1 if a required token is still missing.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_OVERLAY = HERE / "build" / "app"

# (old, new) pairs for qeapp_sdk.py
SDK_PATCHES = (
    (
        'DEFAULT_SDK_CLI = Path("D:/QEAFIVELS-Os/sdk/cli/qeaf.py")',
        'DEFAULT_SDK_CLI = Path("D:/QEAFIVELS-Os/sdk/cli/qeaf.py")\n'
        'DEFAULT_DEVICE_PROFILE = "violet"  # Redmi Note 7 Pro',
    ),
)

# (old, new) pairs for qeapp_runner.py, in the order prepare_app applies them.
RUNNER_PATCHES = (
    ('Máy ảo qeaf-sim đã chạy', 'Máy ảo VQEAF đã chạy'),
    ('"Máy ảo QEAPP"', '"Máy ảo VQEAF (Redmi Note 7 Pro)"'),
    (
        'self._sim.setArguments([str(package)])',
        'self._sim.setArguments('
        '[str(package), "--device", qeapp_sdk.DEFAULT_DEVICE_PROFILE, "--ui"])',
    ),
    (
        'self.output.emit(f"$ {display_command(exe, [str(package)])}")',
        'self.output.emit(f"$ {display_command(exe, [str(package), '
        "'--device', qeapp_sdk.DEFAULT_DEVICE_PROFILE, '--ui'])}" + '")',
    ),
    (
        '[str(cli), "simulate", str(package)]',
        '[str(cli), "simulate", str(package), "--device", '
        'qeapp_sdk.DEFAULT_DEVICE_PROFILE, "--ui"]',
    ),
    (
        '            self._sim.start()\n        elif cli is not None:',
        '            self._sim.start()\n'
        '            if self._sim.waitForStarted(5000):\n'
        '                self.vxpemu_started.emit(str(package), int(self._sim.processId()))\n'
        '        elif cli is not None:',
    ),
    (
        '    def _on_sim_finished(self, code: int, status) -> None:\n'
        '        success = code == 0 and status == QProcess.ExitStatus.NormalExit\n',
        '    def _on_sim_finished(self, code: int, status) -> None:\n'
        '        success = code == 0 and status == QProcess.ExitStatus.NormalExit\n'
        '        self.vxpemu_stopped.emit(code)\n',
    ),
    (
        '    def stop_vxpemu(self) -> None:\n',
        '''    def launch_vxpemu_artifact(self, artifact_path: str) -> bool:
        """Load a .qeapp from the OS launcher into the Redmi VM window."""
        artifact = Path(str(artifact_path)).expanduser().resolve()
        if artifact.suffix.lower() != ".qeapp" or not artifact.is_file():
            self.last_error = f"[QEAPP] Không tìm thấy gói: {artifact}"
            self.output.emit(self.last_error)
            return False
        root = artifact.parent
        for parent in (artifact.parent, *artifact.parent.parents):
            if (parent / "project.qeapp.json").is_file() or (parent / "qeapp.json").is_file():
                root = parent
                break
        if self._sim.state() != QProcess.ProcessState.NotRunning:
            self._sim.kill()
        self.last_error = ""
        self._project = root
        self._post_action = ""
        self._launch_simulator(root, artifact)
        return True

    def stop_vxpemu(self) -> None:
''',
    ),
    ("Không khởi động được máy ảo qeaf-sim.", "Không khởi động được Máy ảo VQEAF."),
    (
        '    def stop_vxpemu(self) -> None:\n'
        '        if self._sim.state() != QProcess.ProcessState.NotRunning:\n'
        '            self._sim.kill()\n',
        '''    def is_vm_running(self) -> bool:
        return self._sim.state() != QProcess.ProcessState.NotRunning

    def reload_qeapp(self, project_path: str) -> bool:
        """Stop the active VM, rebuild the design changes, relaunch the VM."""
        if self._proc.state() != QProcess.ProcessState.NotRunning:
            return False
        if self._sim.state() != QProcess.ProcessState.NotRunning:
            self._sim.kill()
            if not self._sim.waitForFinished(2000):
                return False
            self.vxpemu_stopped.emit(0)
        return self.build_qeapp(project_path, config="release", post_action="run")

    def stop_vxpemu(self) -> None:
        if self._sim.state() != QProcess.ProcessState.NotRunning:
            self._sim.kill()
''',
    ),
)

# Tokens that must exist AFTER the rebrand pass has run. prepare_app applies the
# patches first and rebrands second, so the shipped identifiers are the rebranded
# ones; checking the pre-rebrand names here would be checking for text that the
# pipeline is designed to remove.
RUNNER_TOKENS = (
    '"--ui"',
    "vqeaf_vm_started.emit",
    "vqeaf_vm_stopped.emit",
    "def launch_vqeaf_vm_artifact",
    "def is_vm_running",
    "def reload_qeapp",
)


def _rebranded(text: str) -> str:
    """Apply prepare_app.REBRAND to a patch fragment.

    The `new` half of every patch is written in pre-rebrand spelling, but the file
    on disk has already been through the rebrand pass. Comparing them directly made
    the "already patched" test fail every time, so patch 6 re-applied on each run
    and stacked `self.vxeaf...emit(code)` lines. Normalising both sides first means
    the test is a real idempotency check.
    """
    import prepare_app

    for old, new in prepare_app.REBRAND:
        text = text.replace(old, new)
    return text


def apply(path: Path, pairs) -> tuple[int, int]:
    text = path.read_text(encoding="utf-8")
    applied = 0
    for old, new in pairs:
        if _rebranded(new) in text:
            continue  # already patched (in the rebranded spelling it ships as)
        if old not in text:
            print(f"  skip (anchor gone) {path.name}: {old[:60]!r}")
            continue
        text = text.replace(old, new, 1)
        applied += 1
    path.write_text(text, encoding="utf-8")
    return applied, len(pairs)


def rebrand(overlay: Path) -> None:
    """Run prepare_app.py's REBRAND table over the overlay.

    prepare_app applies the patch anchors FIRST and then rebrands the whole tree,
    so `vxpemu_started` becomes `vqeaf_vm_started` and `run_vxpemu` becomes
    `run_vqeaf_vm`. Without this step the restored patches use the pre-rebrand
    identifiers and `main.py` fails with
    "QeappRunner object has no attribute 'vqeaf_vm_output'".
    """
    import prepare_app  # local import: needs no side effects on module load

    table = prepare_app.REBRAND
    suffixes = prepare_app.REBRAND_SUFFIXES
    changed = 0
    for file in overlay.rglob("*"):
        if not file.is_file() or file.suffix not in suffixes:
            continue
        text = file.read_text(encoding="utf-8")
        updated = text
        for old, new in table:
            if old in updated:
                updated = updated.replace(old, new)
        if updated != text:
            file.write_text(updated, encoding="utf-8")
            changed += 1
    print(f"rebranded {changed} file(s) via prepare_app.REBRAND")


def main(overlay: Path) -> int:
    if not (overlay / "main.py").is_file():
        print(f"not an overlay: {overlay}")
        return 1
    sdk = overlay / "qeapp_sdk.py"
    runner = overlay / "qeapp_runner.py"
    for path, pairs in ((sdk, SDK_PATCHES), (runner, RUNNER_PATCHES)):
        if not path.is_file():
            print(f"missing {path}")
            return 1
        applied, total = apply(path, pairs)
        print(f"{path.name}: applied {applied}/{total}")

    rebrand(overlay)

    sdk_text = sdk.read_text(encoding="utf-8")
    runner_text = runner.read_text(encoding="utf-8")
    problems = []
    if "DEFAULT_DEVICE_PROFILE" not in sdk_text:
        problems.append("qeapp_sdk.py still lacks DEFAULT_DEVICE_PROFILE")
    missing = [tok for tok in RUNNER_TOKENS if tok not in runner_text]
    if missing:
        problems.append("qeapp_runner.py lacks " + ", ".join(missing))
    # main.py must be able to reach the runner's rebranded signal surface.
    main_text = (overlay / "main.py").read_text(encoding="utf-8")
    for attr in ("vqeaf_vm_output", "vqeaf_vm_started", "vqeaf_vm_stopped"):
        if attr in main_text and attr not in runner_text:
            problems.append(f"main.py connects {attr} but the runner does not declare it")
    # My own additions must survive: verify they were not clobbered again.
    for token in ("BUILD_LIMIT_ENV", "default_asset_library", "--unlimited"):
        if token not in sdk_text and token not in runner_text:
            problems.append(f"new capability lost: {token}")
    for problem in problems:
        print(f"PROBLEM: {problem}")
    return 1 if problems else 0


if __name__ == "__main__":
    target = Path(sys.argv[1]).expanduser() if len(sys.argv) > 1 else DEFAULT_OVERLAY
    raise SystemExit(main(target.resolve()))
