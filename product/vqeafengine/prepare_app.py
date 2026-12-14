"""Build a QEAPP-only VQEAFEngine app overlay from the VXPEngine UI.

The VXPEngine source tree is left untouched. This script copies it into
product/vqeafengine/build/app and applies the small, strict patches that turn the
shell into the VQEAFEngine product: new branding, version 1.0.0, QEAPP-only
project templates/targets, and the packaged restricted Python host path.
"""
from __future__ import annotations

import importlib.util
import os
import re
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "app"
OVERLAY_ASSETS = Path(__file__).resolve().parent / "app_overlay"
OS_ASSETS = OVERLAY_ASSETS / "os_assets"
DST = Path(os.environ.get(
    "VQEAFENGINE_OVERLAY_DIR",
    str(ROOT / "product" / "vqeafengine" / "build" / "app"),
))


def patch(path: Path, old: str, new: str) -> None:
    text = path.read_text(encoding="utf-8")
    if old not in text:
        raise SystemExit(f"Overlay patch anchor missing in {path.name}: {old[:80]!r}")
    path.write_text(text.replace(old, new, 1), encoding="utf-8")


def patch_all(path: Path, old: str, new: str) -> int:
    text = path.read_text(encoding="utf-8")
    count = text.count(old)
    if count == 0:
        raise SystemExit(f"Overlay patch anchor missing in {path.name}: {old[:80]!r}")
    path.write_text(text.replace(old, new), encoding="utf-8")
    return count


def patch_regex(path: Path, pattern: str, repl: str) -> None:
    text = path.read_text(encoding="utf-8")
    updated, count = re.subn(pattern, repl, text, count=1, flags=re.MULTILINE)
    if count != 1:
        raise SystemExit(f"Overlay regex anchor missing in {path.name}: {pattern}")
    path.write_text(updated, encoding="utf-8")


def stage_fonts(destination: Path) -> None:
    """Copy the curated UI faces, their licences and the catalog."""
    spec = importlib.util.spec_from_file_location("vqeaf_font_manager", SRC / "font_manager.py")
    if spec is None or spec.loader is None:
        raise SystemExit("Cannot load app/font_manager.py for font staging")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    source = ROOT / "fonts"
    missing = [rel for rel in module.BUNDLED_FILES if not (source / rel).is_file()]
    if missing:
        raise SystemExit(f"Bundled font source is incomplete: {', '.join(missing)}")
    for relative in module.BUNDLED_FILES:
        target = destination / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source / relative, target)
    # font_catalog.json is the single source of truth shared with the Rust core
    # and the manifest validator; without it the frozen IDE falls back to a
    # hard-coded list and new families silently disappear.
    catalog = source / "font_catalog.json"
    if not catalog.is_file():
        raise SystemExit(f"Missing font catalog: {catalog}")
    shutil.copy2(catalog, destination / "font_catalog.json")
    print(f"FONTS_OK files={len(module.BUNDLED_FILES)} catalog=1 root={destination}")


# Ordered: identifiers first, then user-visible text, then generic leftovers.
REBRAND = (
    ("VxpEmuWindow", "VqeafVmWindow"),
    ("VxpEmuPanel", "VqeafVmPanel"),
    ("vxpemu_window", "vqeaf_vm_window"),
    ("vxpemu_panel", "vqeaf_vm_panel"),
    ("vxpemu_output", "vqeaf_vm_output"),
    ("vxpemu_started", "vqeaf_vm_started"),
    ("vxpemu_stopped", "vqeaf_vm_stopped"),
    ("run_vxpemu", "run_vqeaf_vm"),
    ("stop_vxpemu", "stop_vqeaf_vm"),
    ("launch_vxpemu_artifact", "launch_vqeaf_vm_artifact"),
    ("vxpemu", "vqeaf_vm"),
    ("VxpRunner", "VqeafVmRunner"),
    ("vxp_runner", "vqeaf_vm_runner"),
    ("VXP_APPID", "VQEAF_APPID"),
    ("VXP_CERTID", "VQEAF_CERTID"),
    ("VXP_CERT", "VQEAF_CERT"),
    ("project.vxp.json", "project.qeapp.json"),
    (".vxp", ".qeapp"),
    # Capitalized forms must be listed too, and *before* the all-caps rules:
    # the original table only had lowercase entries, so "Story HUD / Coremre"
    # and the COREMRE_VERSION constant survived into the shipped build and the
    # user saw the old engine name. Longest/most specific first.
    ("COREMRE_VERSION", "CORE_VERSION"),
    ("COREMRE_PACKAGE_DIR", "CORE_PACKAGE_DIR"),
    ("VxpeFontStyle", "QeafFontStyle"),
    ("VxpeStoryHudStyle", "QeafStoryHudStyle"),
    ("VxpeEvenOddStyle", "QeafEvenOddStyle"),
    ("VxpEvenOddStyle", "QeafEvenOddStyle"),
    ("VxpDesignComponent", "QeafDesignComponent"),
    ("VxpScene25D", "Scene25D"),
    ("VxpStory2D", "QEAPPStory2D"),
    ("VxpPixelFont", "QEAFPixelFont"),
    ("VxpEmu", "QeappVm"),
    ("Coremre", "QEAPP"),
    ("VXPEmu", "Máy ảo VQEAF"),
    ("VXP", "QEAPP"),
    ("vxp", "qeapp"),
    ("coremre", "core"),
    ("QEAPPEMU", "VM"),
    ("QEAPPE", "QEAPP"),
    ("core core", "core"),
    ("MRE QVGA", "QEAPP"),
    ("MRE QEAPP", "QEAPP"),
    ("MRE SDK", "QEAPP SDK"),
    ("MRE API SDK", "QEAPP API SDK"),
    # Only the user-facing labels, never the toolchain: `MRE_SDK` is a real
    # CMake define and env var that the ARM build reads, and the D:/MRE paths
    # are where the SDK actually lives. Renaming either breaks the build.
    ("Background MRE ngang", "Background QEAPP ngang"),
    ("Background MRE dọc", "Background QEAPP dọc"),
    ("Quét res/ MRE cũ", "Quét res/ cũ"),
    ("Nhập thư mục res/ MRE cũ", "Nhập thư mục res/ cũ"),
    ("thông tin heap MRE", "thông tin heap QEAPP"),
    ("MRE application heap", "QEAPP application heap"),
    ("bàn phím MRE", "bàn phím thiết bị"),
    ("thread của thiết bị; MRE chạy", "thread của thiết bị; QEAPP chạy"),
    (" (D:\\\\MRE\\\\QEAPPEngine\\\\libs)", ""),
    (" (D:\\\\MRE\\\\VQEAFEngine\\\\libs)", ""),
    ("ARM QEAPP", "QEAPP"),
)
REBRAND_SUFFIXES = {".py", ".qss", ".md", ".json"}
RENAMED_FILES = (
    ("vxp_runner.py", "vqeaf_vm_runner.py"),
    ("widgets/vxpemu_panel.py", "widgets/vqeaf_vm_panel.py"),
    ("widgets/vxpemu_window.py", "widgets/vqeaf_vm_window.py"),
)


def first_party_files(root: Path):
    for file in root.rglob("*"):
        if not file.is_file() or file.suffix not in REBRAND_SUFFIXES:
            continue
        if "vendor" in file.relative_to(root).parts:
            continue
        yield file


def rebrand_tree(root: Path) -> None:
    """Strip VXP/VXPEmu/coremre naming from the shipped VQEAFEngine UI."""
    for file in first_party_files(root):
        text = file.read_text(encoding="utf-8")
        updated = text
        for old, new in REBRAND:
            updated = updated.replace(old, new)
        if updated != text:
            file.write_text(updated, encoding="utf-8")
    for old_name, new_name in RENAMED_FILES:
        source = root / old_name
        if source.exists():
            source.rename(root / new_name)


def assert_no_legacy_naming(root: Path) -> None:
    # The case-insensitive check is the important part: the old list compared
    # exact lowercase tokens, so "Coremre" passed while "coremre" failed.
    forbidden = ("VXP", "vxp", "VXPEmu", "vxpemu", "coremre", "project.vxp.json", ".vxp")
    for file in first_party_files(root):
        text = file.read_text(encoding="utf-8")
        lowered = text.lower()
        for token in forbidden:
            if token.lower() in lowered:
                raise SystemExit(f"Legacy VXP naming survived overlay: {token} in {file.relative_to(root)}")
    for old_name, _ in RENAMED_FILES:
        if (root / old_name).exists():
            raise SystemExit(f"Legacy VXP filename survived overlay: {old_name}")


def main() -> int:
    if not SRC.is_dir():
        raise SystemExit(f"Missing UI source: {SRC}")
    if DST.exists():
        raise SystemExit(f"Overlay directory already exists, refusing to mix builds: {DST}")
    shutil.copytree(SRC, DST, ignore=shutil.ignore_patterns("__pycache__", "*.pyc"))
    # Own the simulator module inside the overlay instead of importing the
    # shared VXPEngine source at freeze time, so its VXP wording can be removed.
    shutil.copy2(ROOT / "simulator" / "frame_simulator_qt.py", DST / "frame_simulator_qt.py")

    # Branding first, so the exact anchors applied below stay predictable.
    for file in DST.rglob("*.py"):
        text = file.read_text(encoding="utf-8")
        if "VXPEngine" in text:
            file.write_text(text.replace("VXPEngine", "VQEAFEngine"), encoding="utf-8")

    store = DST / "project_store.py"
    patch(store, 'ENGINE_VERSION = "2.0.0"', 'ENGINE_VERSION = "1.0.0"')
    patch(store, 'framework: str = "VQEAFEngine/MRE"', 'framework: str = "VQEAF QEAPP"')
    patch(store, 'platform: str = "MRE VXP (240x320)"', 'platform: str = "QEAPP host"')
    patch(store, 'return base/"VXP Projects"', 'return base/"VQEAF Projects"')

    runner = DST / "qeapp_sdk.py"
    patch(runner,
          'DEFAULT_SDK_CLI = Path("D:/QEAFIVELS-Os/sdk/cli/qeaf.py")',
          'DEFAULT_SDK_CLI = Path("D:/QEAFIVELS-Os/sdk/cli/qeaf.py")\n'
          'DEFAULT_DEVICE_PROFILE = "violet"  # Redmi Note 7 Pro')

    runner_ui = DST / "qeapp_runner.py"
    patch(runner_ui, 'Máy ảo qeaf-sim đã chạy', 'Máy ảo VQEAF đã chạy')
    patch(runner_ui, '"Máy ảo QEAPP"', '"Máy ảo VQEAF (Redmi Note 7 Pro)"')
    # The simulator only exposes an embeddable framebuffer with --ui. Without
    # it Run compiles but leaves no window for VqeafVmWindow to attach to.
    patch(runner_ui, 'self._sim.setArguments([str(package)])',
          'self._sim.setArguments('
          '[str(package), "--device", qeapp_sdk.DEFAULT_DEVICE_PROFILE, "--ui"])')
    patch(runner_ui,
          'self.output.emit(f"$ {display_command(exe, [str(package)])}")',
          'self.output.emit(f"$ {display_command(exe, [str(package), '
          "'--device', qeapp_sdk.DEFAULT_DEVICE_PROFILE, '--ui'])}" + '")')
    patch(runner_ui, '[str(cli), "simulate", str(package)]',
          '[str(cli), "simulate", str(package), "--device", '
          'qeapp_sdk.DEFAULT_DEVICE_PROFILE, "--ui"]')
    patch(runner_ui,
          '            self._sim.start()\n        elif cli is not None:',
          '            self._sim.start()\n'
          '            if self._sim.waitForStarted(5000):\n'
          '                self.vxpemu_started.emit(str(package), int(self._sim.processId()))\n'
          '        elif cli is not None:')
    patch(runner_ui,
          '    def _on_sim_finished(self, code: int, status) -> None:\n'
          '        success = code == 0 and status == QProcess.ExitStatus.NormalExit\n',
          '    def _on_sim_finished(self, code: int, status) -> None:\n'
          '        success = code == 0 and status == QProcess.ExitStatus.NormalExit\n'
          '        self.vxpemu_stopped.emit(code)\n')
    # OS launcher icon taps must be able to run another .qeapp in the same VM.
    patch(runner_ui,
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
''')
    patch(runner_ui, "Không khởi động được máy ảo qeaf-sim.",
          "Không khởi động được Máy ảo VQEAF.")
    # Android-Studio-style live sync: the designer autosaves JSON + generated C,
    # then this reload path rebuilds the package and relaunches the same VM.
    patch(runner_ui,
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
''')
    runner_ui_text = runner_ui.read_text(encoding="utf-8")
    if not all(token in runner_ui_text for token in (
            '"--ui"', "vxpemu_started.emit", "vxpemu_stopped.emit",
            "def launch_vxpemu_artifact", "def is_vm_running", "def reload_qeapp")):
        raise SystemExit("QEAPP runner does not drive the attachable VM window")

    layout = DST / "sdk_layout.py"
    patch(layout, '''def vxpemu_executable() -> Path:
    configured = os.environ.get("VXPE_VXPEMU", "").strip()
    candidates = [
        SDK_ROOT / "vxpemu" / "VXPEmu.exe",
        Path(configured) if configured else SDK_ROOT / "vxpemu" / "VXPEmu.exe",
        Path("D:/MRE/VXPEmu/deploy/VXPEmu.exe"),
        Path("D:/MRE/VXPEmu/build/Release/VXPEmu.exe"),
    ]
    return _first_file(candidates)
''', '''def vqeaf_vm_executable() -> Path:
    configured = os.environ.get("QEAPP_VM", "").strip()
    if configured:
        return Path(configured)
    base = Path(sys.executable).parent if getattr(sys, "frozen", False) else ENGINE_ROOT
    return base / "build" / "qeapp-simulator" / "qeaf-sim.exe"
''')

    main_py = DST / "main.py"
    # Live design sync: designer saves feed a debounced VM reload for the
    # currently open project. The IDE preview itself updates on every edit.
    patch(main_py, 'from widgets.ui_designer import UIDesignerPanel\n',
          'from widgets.ui_designer import UIDesignerPanel\n'
          'from live_design_sync import LiveDesignSync\n')
    patch(main_py, '        self.qeapp_runner = QeappRunner(self)\n',
          '        self.qeapp_runner = QeappRunner(self)\n'
          '        self.live_design_sync = LiveDesignSync(self, self)\n')
    patch(main_py,
          '                self.ui_designer = UIDesignerPanel(Path(project.path), project.name, self)\n',
          '                self.ui_designer = UIDesignerPanel(Path(project.path), project.name, self)\n'
          '                self.ui_designer.designSaved.connect(self.live_design_sync.on_design_saved)\n')
    patch(main_py,
          '            self.ui_designer = UIDesignerPanel(root, project.name, self)\n',
          '            self.ui_designer = UIDesignerPanel(root, project.name, self)\n'
          '            self.ui_designer.designSaved.connect(self.live_design_sync.on_design_saved)\n')
    patch(main_py, '''BUILD_TARGETS = (
    ("Build ARM (.vxp)", "fa5s.microchip", "arm"),
    ("Build ARM Signed", "fa5s.certificate", "arm_signed"),
    ("Run VXPEmu", "fa5s.play", "run_vxpemu"),
    ("Clean", "fa5s.broom", "clean"),
)
''', '''BUILD_TARGETS = (
    ("Build .qeapp", "fa5s.box", "qeapp_build"),
    ("Run Máy ảo VQEAF", "fa5s.play", "qeapp_run"),
    ("Build .vqea", "fa5s.file-archive", "vqea_build"),
    ("Validate .qeapp", "fa5s.check-circle", "qeapp_validate"),
    ("Clean", "fa5s.broom", "clean"),
)
''')
    patch(main_py, '''QEAPP_BUILD_TARGETS = (
    ("Build .qeapp", "fa5s.box", "qeapp_build"),
    ("Run máy ảo QEAPP", "fa5s.play", "qeapp_run"),
    ("Validate .qeapp", "fa5s.check-circle", "qeapp_validate"),
    ("Clean", "fa5s.broom", "clean"),
)
''', '''QEAPP_BUILD_TARGETS = (
    ("Build .qeapp", "fa5s.box", "qeapp_build"),
    ("Run Máy ảo VQEAF", "fa5s.play", "qeapp_run"),
    ("Build .vqea", "fa5s.file-archive", "vqea_build"),
    ("Validate .qeapp", "fa5s.check-circle", "qeapp_validate"),
    ("Clean", "fa5s.broom", "clean"),
)
''')
    patch(main_py,
          '''                elif command == "qeapp_validate":
                    ok = self.runner.validate_qeapp(path)
''',
          '''                elif command == "qeapp_validate":
                    ok = self.runner.validate_qeapp(path)
                elif command == "vqea_build":
                    ok = self.runner.build_vqea(path)
''')
    patch(main_py,
          '# VXPEmu is the only runtime emulator. It consumes the same ARM .vxp artifact\n'
          '# that is deployed to a phone; VXPEmu is the only runtime emulator.\n',
          '# Máy ảo VQEAF is the QEAPP runtime. It consumes the .qeapp artifact built by\n'
          '# the bundled SDK; the legacy ARM runtime is not part of this product.\n')
    # Let the release verifier boot the frozen shell headlessly and quit after
    # the main window is constructed. A missing frozen import (for example
    # frame_simulator_qt) leaves a PyInstaller error dialog up instead, so the
    # verifier's timeout now correctly fails the build.
    patch(main_py,
          '    window.show_initial()\n    exit_code = app.exec()\n',
          '''    window.show_initial()
    if os.environ.get("VQEAFENGINE_SMOKE_EXIT") == "1":
        smoke_file = os.environ.get("VQEAFENGINE_SMOKE_FILE")
        if smoke_file:
            font_status = load_bundled_fonts()
            Path(smoke_file).write_text(json.dumps({
                "default_projects_dir": str(ProjectStore.default_projects_directory()),
                "run_target": BUILD_TARGETS[1][0],
                "vm_window": VqeafVmWindow.__name__,
                "fonts_loaded": font_status["loaded"],
                "fonts_missing": font_status["missing"],
                "app_icon_null": app.windowIcon().isNull(),
                "app_icon_sizes": [[s.width(), s.height()]
                                    for s in app.windowIcon().availableSizes()],
            }, ensure_ascii=False), encoding="utf-8")
        QTimer.singleShot(0, app.quit)
    exit_code = app.exec()
''')
    patch_regex(main_py,
                r'^        run_vxpemu = QAction[\s\S]*?^        run_menu\.addAction\(build_arm_signed\)\r?\n',
                "")
    # The toolbar Run button already calls qeapp_run, but the split build button
    # still defaults to the first entry ("Build .qeapp"). Make the VM the default
    # action on the QEAPP editor page so one click builds and opens the device.
    patch_regex(
        main_py,
        r'(def _build_qeapp_editor_page\(self, project: ProjectInfo\) -> QWidget:'
        r'[\s\S]*?self\._selected_build_target_index = )0',
        r'\g<1>1',
    )
    patch(main_py,
          '"RunBtn", "Run", "fa5s.play", "Build .qeapp rồi chạy máy ảo QEAPP (F6)"',
          '"RunBtn", "Run", "fa5s.play", "Chạy Máy ảo VQEAF (F6)"')

    # Live IDE preview: the designer pane and the runtime-size dialog both
    # follow the canvas immediately, including during a live drag.
    designer = DST / "widgets" / "ui_designer.py"
    patch(designer, '    designSaved = Signal(str)\n',
          '    designChanged = Signal(object)\n'
          '    designSaved = Signal(str)\n')
    patch(designer, 'class RuntimePreviewDialog(QDialog):\n',
          '''class LiveRuntimePreview(RuntimePreview):
    """Compact always-on preview embedded in the designer inspector."""

    def __init__(self, screen: dict[str, Any], parent: QWidget | None = None) -> None:
        super().__init__(screen, parent)
        self.setFixedSize(176, 382)

    def set_screen(self, screen: dict[str, Any]) -> None:
        self.screen = copy.deepcopy(screen)
        self._pixmap = self._render_screen()
        self.update()


class RuntimePreviewDialog(QDialog):
''')
    patch(designer,
          '        layout.addWidget(self.inspector_subtitle)\n',
          '        layout.addWidget(self.inspector_subtitle)\n'
          '        self._add_section(layout, "XEM TRỰC TIẾP")\n'
          '        self.live_preview = LiveRuntimePreview(active_screen(self.design), body)\n'
          '        layout.addWidget(self.live_preview, 0, Qt.AlignmentFlag.AlignHCenter)\n')
    patch(designer,
          '        layout.addWidget(RuntimePreview(screen), 0, Qt.AlignmentFlag.AlignCenter)\n',
          '        self.preview = RuntimePreview(screen)\n'
          '        layout.addWidget(self.preview, 0, Qt.AlignmentFlag.AlignCenter)\n')
    patch(designer,
          '        layout.addWidget(close_button, 0, Qt.AlignmentFlag.AlignRight)\n\n'
          'class UIDesignerPanel(QWidget):\n',
          '        layout.addWidget(close_button, 0, Qt.AlignmentFlag.AlignRight)\n\n'
          '    def set_screen(self, screen: dict[str, Any]) -> None:\n'
          '        self.preview.set_screen(screen)\n\n\n'
          'class UIDesignerPanel(QWidget):\n')
    # RuntimePreview itself needs a refresh entry point for the live panes.
    patch(designer,
          '    def paintEvent(self, event) -> None:\n'
          '        del event\n'
          '        painter = QPainter(self)\n',
          '    def set_screen(self, screen: dict[str, Any]) -> None:\n'
          '        self.screen = copy.deepcopy(screen)\n'
          '        self._pixmap = self._render_screen()\n'
          '        self.update()\n\n'
          '    def paintEvent(self, event) -> None:\n'
          '        del event\n'
          '        painter = QPainter(self)\n')
    patch(designer,
          '    def _mark_dirty(self) -> None:\n',
          '''    def _publish_design_change(self) -> None:
        screen = copy.deepcopy(self._current_screen())
        live = getattr(self, "live_preview", None)
        if live is not None:
            live.set_screen(screen)
        dialog = getattr(self, "_preview_dialog", None)
        if dialog is not None and hasattr(dialog, "set_screen"):
            dialog.set_screen(screen)
        self.designChanged.emit(screen)

    def _mark_dirty(self) -> None:
''')
    patch(designer,
          '        self.canvas.set_grid(self.grid_button.isChecked())\n'
          '        self._refresh_screen_combo()\n'
          '        self._refresh_font_combo()\n'
          '        self._refresh_layers()\n'
          '        self._refresh_inspector()\n',
          '        self.canvas.set_grid(self.grid_button.isChecked())\n'
          '        self._refresh_screen_combo()\n'
          '        self._refresh_font_combo()\n'
          '        self._refresh_layers()\n'
          '        self._refresh_inspector()\n'
          '        self._publish_design_change()\n')
    patch(designer,
          '        self.h_spin.setValue(int(component.get("h", 1)))\n'
          '        self._updating = False\n',
          '        self.h_spin.setValue(int(component.get("h", 1)))\n'
          '        self._updating = False\n'
          '        self._publish_design_change()\n')
    patch(designer,
          '        self.status_label.style().polish(self.status_label)\n'
          '        self._save_timer.start()\n',
          '        self.status_label.style().polish(self.status_label)\n'
          '        self._save_timer.start()\n'
          '        self._publish_design_change()\n')
    patch(designer,
          '    def focus_component(self, name: str) -> None:\n',
          '''    def set_sync_status(self, message: str) -> None:
        """Show VM reload progress without disturbing the design data."""
        self.status_label.setText(message)
        self.status_label.setProperty("state", "saved")
        self.status_label.style().unpolish(self.status_label)
        self.status_label.style().polish(self.status_label)

    def focus_component(self, name: str) -> None:
''')
    designer_text = designer.read_text(encoding="utf-8")
    if not all(token in designer_text for token in (
            "designChanged = Signal(object)", "class LiveRuntimePreview",
            "self.live_preview", "def set_sync_status", "def _publish_design_change")):
        raise SystemExit("UI designer does not expose real-time preview sync")

    dialog = DST / "widgets" / "new_project_dialog.py"
    patch(dialog, 'self.edit_path.setPlaceholderText("D:/VXP Projects")',
          'self.edit_path.setPlaceholderText("D:/VQEAF Projects")')
    patch(main_py, "thư mục VXP Projects mặc định", "thư mục VQEAF Projects mặc định")

    # Guard against a partial overlay: these must never survive into the product.
    guards = {
        dialog: ('"blank":',),
        store: ('"blank": {',),
    }
    for file, tokens in guards.items():
        text = file.read_text(encoding="utf-8")
        if any(token in text for token in tokens):
            raise SystemExit(f"Legacy VXP route survived overlay in {file.name}")
    main_text = main_py.read_text(encoding="utf-8")
    if "BUILD ARM Signed" in main_text:
        raise SystemExit("Legacy ARM actions survived overlay in main.py")
    targets_block = main_text.split("BUILD_TARGETS = (", 1)[1].split(")\n", 1)[0]
    qeapp_targets_block = main_text.split("QEAPP_BUILD_TARGETS = (", 1)[1].split(")\n", 1)[0]
    if not all(token in targets_block for token in (
            "qeapp_build", "qeapp_run", "qeapp_validate", "vqea_build")):
        raise SystemExit("Default build targets are not QEAPP-only")
    if "vqea_build" not in qeapp_targets_block:
        raise SystemExit("QEAPP build targets do not expose .vqea")
    if "build_vqea(path)" not in main_text:
        raise SystemExit(".vqea build target is not wired in main.py")
    if not all(token in main_text for token in (
            "from live_design_sync import LiveDesignSync",
            "self.live_design_sync = LiveDesignSync(self, self)",
            "designSaved.connect(self.live_design_sync.on_design_saved)")):
        raise SystemExit("Live design -> VM sync is not wired in main.py")
    qeapp_page = main_text.split("def _build_qeapp_editor_page(", 1)[1].split("def ", 1)[0]
    if "self._selected_build_target_index = 1" not in qeapp_page:
        raise SystemExit("QEAPP build button does not default to running the VM")
    rebrand_tree(DST)

    # The inherited VXPEmu launcherflags are rejected by qeaf-sim (exit 2).
    # The real VM must open its Win32 framebuffer window with the violet
    # profile so the Redmi shell can embed it and forward touch input.
    vm_runner = DST / "vqeaf_vm_runner.py"
    patch(vm_runner, "from sdk_layout import (\n",
          "from qeapp_sdk import DEFAULT_DEVICE_PROFILE\nfrom sdk_layout import (\n")
    patch(vm_runner,
          '[str(artifact), "--autostart", "--testapi", "--screen-only"]',
          '[str(artifact), "--device", DEFAULT_DEVICE_PROFILE, "--ui"]')
    vm_runner_text = vm_runner.read_text(encoding="utf-8")
    if '"--ui"' not in vm_runner_text or "DEFAULT_DEVICE_PROFILE" not in vm_runner_text:
        raise SystemExit("VM runner does not launch the violet touchscreen simulator")
    for stale in ("--autostart", "--testapi", "--screen-only"):
        if stale in vm_runner_text:
            raise SystemExit(f"Legacy VM launch flag survived overlay: {stale}")

    # Replace the inherited feature-phone shell after the legacy filename
    # rename above, so the new Redmi Note 7 Pro widget owns that path.
    if not OVERLAY_ASSETS.is_dir():
        raise SystemExit(f"Missing overlay assets: {OVERLAY_ASSETS}")
    shutil.copy2(OVERLAY_ASSETS / "vqeaf_touch.py", DST / "vqeaf_touch.py")
    shutil.copy2(OVERLAY_ASSETS / "live_design_sync.py", DST / "live_design_sync.py")
    shutil.copy2(OVERLAY_ASSETS / "vqeaf_vm_window.py",
                 DST / "widgets" / "vqeaf_vm_window.py")
    # Screens rendered by the LinuxViolet ROM (`tools/launcher/preview.sh`,
    # which compiles preview.c -> PPM -> ppm2png.py). The ROM draws at
    # 1080x2340 and the canvas is a fixed 720x1560, so the staging step
    # resamples by exactly 2/3. This replaces the retired VQEAFOS vqscene set.
    OS_SCREENS = ("appinfo", "browser", "busy", "confirm", "files", "home",
                  "home_apps", "home_charge", "home_drag", "home_full",
                  "home_low", "keyboard", "lock", "quick", "recents", "result",
                  "setting_battery", "setting_wifi", "settings", "sheet_app",
                  "sheet_pkg", "sheet_shortcuts", "store", "view", "wifi",
                  "wifi_password")
    # Wallpaper is no longer a separate asset: the ROM paints the
    # gradient/bloom background inside each rendered surface, so a legacy
    # `wallpaper.png` is not staged and must not be required.
    required_os_assets = ("apps/hello.qeapp",) + tuple(
        f"screens/{name}.png" for name in OS_SCREENS)
    missing = [name for name in required_os_assets if not (OS_ASSETS / name).is_file()]
    if not OS_ASSETS.is_dir() or missing:
        raise SystemExit(f"Missing QEAF OS launcher assets: {', '.join(missing)}")
    for name in OS_SCREENS:
        with (OS_ASSETS / "screens" / f"{name}.png").open("rb") as image:
            header = image.read(24)
        if header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", header[16:24]) != (720, 1560):
            raise SystemExit(f"OS screen {name}.png must be a native 720x1560 PNG")
    # The overlay guard above normally hands us a fresh directory, so this
    # rmtree is belt-and-braces; the assertion after the copy is the real
    # safety net. Together they stop a screen retired from OS_SCREENS from
    # surviving in the build and staying loadable by name.
    shutil.rmtree(DST / "os_assets" / "screens", ignore_errors=True)
    shutil.copytree(OS_ASSETS, DST / "os_assets", dirs_exist_ok=True)
    staged_screens = {p.stem for p in (DST / "os_assets" / "screens").glob("*.png")}
    if staged_screens != set(OS_SCREENS):
        raise SystemExit("staged OS screens drifted from OS_SCREENS: "
                         f"extra={sorted(staged_screens - set(OS_SCREENS))} "
                         f"missing={sorted(set(OS_SCREENS) - staged_screens)}")
    stage_fonts(DST / "resources" / "fonts")
    if not (DST / "resources" / "fonts" / "Google_Sans_Flex" / "static"
            / "GoogleSansFlex_36pt-Regular.ttf").is_file():
        raise SystemExit("Google Sans Flex was not staged into the overlay")
    sync_module = (DST / "live_design_sync.py").read_text(encoding="utf-8")
    if "class LiveDesignSync" not in sync_module or "reload_qeapp" not in sync_module:
        raise SystemExit("Live design sync module is incomplete")
    vm_widget = (DST / "widgets" / "vqeaf_vm_window.py").read_text(encoding="utf-8")
    if "Redmi Note 7 Pro" not in vm_widget or "Nokia" in vm_widget:
        raise SystemExit("VM shell is not the Redmi Note 7 Pro touchscreen shell")
    # The launcher must drive the staged surfaces, so assert the stage machine
    # and the DPI-sharp loader are present. The LinuxViolet refresh dropped the
    # boot frames (the ROM has no boot animation) and the `home2` page, so the
    # lock screen is now stage 0 and `SEARCH_Y` is the search-bar centre.
    if not all(token in vm_widget for token in ("OsLauncherView", "launch_requested",
                                                "FramelessWindowHint", "screens/{name}.png",
                                                "display_size()", "devicePixelRatio",
                                                "APPS_STAGE", "CONTROL_STAGE",
                                                "SETTINGS_STAGE", "SEARCH_Y",
                                                "LOCK_STAGE = 0")):
        raise SystemExit("VM shell is missing the real-OS fullscreen launcher or DPI-sharp rendering")
    if "PhoneWindowBar" in vm_widget or "Chạm vào màn hình để thao tác" in vm_widget:
        raise SystemExit("VM shell still has a title bar or text line around the device")
    assert_no_legacy_naming(DST)

    print(f"OVERLAY_OK files={sum(1 for _ in DST.rglob('*.py'))} root={DST}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
