"""Build/run pipeline for QEAPP projects (SDK VQEAF: qeaf CLI + qeaf-sim).

Mirrors the VxpRunner signal surface so the IDE can swap runners per project
kind. Build delegates to the shared SDK compiler; Run launches the native
host simulator with the packaged .qeapp.
"""
from __future__ import annotations

import shutil
from pathlib import Path

from PySide6.QtCore import QObject, QProcess, QProcessEnvironment, Signal

import qeapp_sdk
from process_command import display_command

# The SDK's on-device ceilings, lifted for desktop builds. "0" means no ceiling;
# the SDK substitutes a 4 GiB sanity guard so a corrupt length field is still
# caught. vqea.py honours the same pair, so a .vqea and the .qeapp inside it agree.
BUILD_LIMIT_ENV = (
    "VQEAF_QEAPP_MAX_BYTES",
    "VQEAF_QEAPP_MAX_ENTRIES",
    "VQEAF_VQEA_MAX_BUNDLE",
    "VQEAF_VQEA_MAX_ENTRIES",
    "VQEAF_VQEA_MAX_ENTRY",
)


class QeappRunner(QObject):
    output = Signal(str)
    started = Signal(str)
    finished = Signal(int, bool)
    running_changed = Signal(bool)
    project_structure_changed = Signal(str)
    diagnostic = Signal(dict)
    artifact_found = Signal(str)
    phase_changed = Signal(str)
    debugger_output = Signal(str)
    debugger_state = Signal(str)
    environment_checked = Signal(dict)
    environment_install_completed = Signal(bool)
    vxpemu_output = Signal(str)
    vxpemu_started = Signal(str, int)
    vxpemu_stopped = Signal(int)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.last_error = ""
        self._project: Path | None = None
        self._post_action = ""
        self._target: str | None = None
        self._vqea_output: Path | None = None
        self._proc = QProcess(self)
        self._sim = QProcess(self)
        for proc in (self._proc, self._sim):
            proc.setProcessChannelMode(QProcess.ProcessChannelMode.MergedChannels)
        self._proc.readyReadStandardOutput.connect(lambda: self._drain(self._proc))
        self._proc.finished.connect(self._on_proc_finished)
        self._proc.errorOccurred.connect(self._on_proc_error)
        self._sim.readyReadStandardOutput.connect(lambda: self._drain(self._sim))
        self._sim.started.connect(
            lambda: self.output.emit(f"[QEAPP] Máy ảo qeaf-sim đã chạy (pid {int(self._sim.processId())}).")
        )
        self._sim.finished.connect(self._on_sim_finished)
        self._sim.errorOccurred.connect(self._on_sim_error)

    @property
    def is_running(self) -> bool:
        return (self._proc.state() != QProcess.ProcessState.NotRunning
                or self._sim.state() != QProcess.ProcessState.NotRunning)

    def _emit_running(self) -> None:
        self.running_changed.emit(self.is_running)

    def _drain(self, proc: QProcess) -> None:
        data = bytes(proc.readAllStandardOutput()).decode("utf-8", "replace")
        if data:
            self.output.emit(data.rstrip("\n"))

    def _fail_early(self, message: str) -> bool:
        self.last_error = message
        self.output.emit(message)
        self.finished.emit(1, False)
        self._emit_running()
        return False

    def _sdk_cli(self, project_path: str) -> Path | None:
        cli = qeapp_sdk.resolve_sdk_cli(project_path)
        if cli is None:
            self._fail_early(
                "[QEAPP] Không tìm thấy SDK VQEAF (sdk/cli/qeaf.py). "
                "SDK nằm trong kho mã tại sdk/cli/qeaf.py; nếu chạy bản đóng gói, "
                "hãy cài lại VQEAFEngine hoặc đặt biến môi trường VQEAF_SDK."
            )
        return cli

    def _environment(self, cli: Path) -> QProcessEnvironment:
        env = QProcessEnvironment.systemEnvironment()
        env.insert("VQEAF_SDK", str(cli))
        env.insert("PYTHONIOENCODING", "utf-8")
        zig = qeapp_sdk.bundled_zig(cli)
        if zig is not None:
            env.insert("ZIG", str(zig))
        # Lift the on-device .qeapp ceilings. They describe a package held in the
        # device's RAM; here the package is a file, and a project that carries an
        # image library is far larger than 512 KiB. 0 means "no ceiling" and the
        # SDK substitutes its own 4 GiB sanity guard. vqea.py reads the same pair.
        for name in BUILD_LIMIT_ENV:
            env.insert(name, "0")
        library = qeapp_sdk.default_asset_library()
        if library is not None:
            env.insert("VQEAF_ASSET_LIBRARY", str(library))
        return env

    def _start_proc(self, program: str, args: list[str], cwd: Path, cli: Path, phase: str) -> None:
        self._proc.setProgram(program)
        self._proc.setArguments(args)
        self._proc.setWorkingDirectory(str(cwd))
        self._proc.setProcessEnvironment(self._environment(cli))
        self.phase_changed.emit(phase)
        self.output.emit(f"$ {display_command(program, args)}")
        self._proc.start()
        self._emit_running()

    def build_qeapp(self, project_path: str, config: str = "all",
                    post_action: str = "", target: str | None = None,
                    protect: bool = False) -> bool:
        self.last_error = ""
        if self.is_running:
            return self._fail_early("[QEAPP] Một tác vụ build/run khác đang chạy.")
        self._target = None
        root = Path(project_path).resolve()
        if qeapp_sdk.read_manifest(root) is None:
            return self._fail_early(f"[QEAPP] {root} không phải dự án QEAPP (thiếu manifest.json format=qeapp).")
        cli = self._sdk_cli(str(root))
        if cli is None:
            return False
        self._project = root
        self._post_action = post_action
        self._target = "arm64" if target == "aarch64" else target
        suffix = "" if not target else f", {self._target}"
        label = f"Build .vqg ({config}{suffix})"
        if protect:
            label = f"Build .vqg bảo mật ({config}{suffix})"
        self.started.emit(label)
        args = [str(cli), "build", str(root), "--config", config]
        if target:
            args += ["--target", target]
        if protect:
            args.append("--protect")
        self._start_proc(qeapp_sdk.sdk_python(), args,
                         root, cli, label + " — SDK VQEAF")
        return True

    def build_vqea(self, project_path: str, config: str = "release") -> bool:
        """Build a normal .qeapp and wrap it in an advanced .vqea bundle."""
        self.last_error = ""
        if self.is_running:
            return self._fail_early("[VQEA] Một tác vụ build/run khác đang chạy.")
        self._target = None
        root = Path(project_path).resolve()
        if qeapp_sdk.read_manifest(root) is None:
            return self._fail_early(f"[VQEA] {root} không phải dự án QEAPP (thiếu manifest.json).")
        cli = self._sdk_cli(str(root))
        if cli is None:
            return False
        compiler = cli.with_name("vqea.py")
        if not compiler.is_file():
            return self._fail_early(
                "[VQEA] Không tìm thấy trình biên dịch vqea.py cạnh SDK qeaf.py. "
                "Cài lại VQEAFEngine hoặc đặt vqea.py trong sdk/cli."
            )
        self._project = root
        self._post_action = "vqea"
        self._vqea_output = (root / "build" / ("releases" if config == "release" else config)
                             / f"{qeapp_sdk.package_name(root)}.vqea")
        self.started.emit(f"Build .vqea ({config})")
        args = [str(compiler), "build", str(root), "--config", config, "--sdk", str(cli)]
        # The bundle is extracted to disk by the OS before the app starts, so the
        # in-RAM .qeapp ceilings do not apply to it. Without this a project that
        # carries the image library is rejected at 96 entries / 16 MiB.
        args.append("--unlimited")
        library = qeapp_sdk.default_asset_library()
        if library is not None:
            args.extend(["--library-dir", str(library)])
            self.output.emit(f"[VQEA] Thư viện hình ảnh: {library}")
        self._start_proc(
            qeapp_sdk.sdk_python(), args,
            root, cli, "Build gói nâng cao .vqea",
        )
        return True

    def run_qeapp(self, project_path: str) -> bool:
        manifest = qeapp_sdk.read_manifest(project_path) or {}
        if manifest.get("format_version") == 1:
            return self._fail_early(
                "[QEAPP] Máy ảo host (qeaf-sim) chỉ chạy QEAPP native ABI v2 (.qen). "
                "Gói .qe v1 chạy trên thiết bị violet — dùng Build/Validate cho dự án này, "
                "hoặc tạo dự án 'QEAPP native' để chạy máy ảo trên host."
            )
        return self.build_qeapp(project_path, config="release", post_action="run",
                                target="x86_64")

    def validate_qeapp(self, project_path: str) -> bool:
        root = Path(project_path).resolve()
        package = qeapp_sdk.package_path(root, "release")
        if package.is_file() and not self.is_running:
            cli = self._sdk_cli(str(root))
            if cli is None:
                return False
            self.last_error = ""
            self._project = root
            self._post_action = ""
            self.started.emit("Validate .vqg")
            args = [str(cli), "validate", str(package)]
            manifest = qeapp_sdk.read_manifest(root) or {}
            if manifest.get("format_version") != 1 and manifest.get("architecture") == ["arm64"]:
                args += ["--device", "violet"]
            self._start_proc(qeapp_sdk.sdk_python(), args,
                             root, cli, "Validate gói .vqg")
            return True
        return self.build_qeapp(project_path, config="release", post_action="validate")

    def clean(self, project_path: str) -> bool:
        self.last_error = ""
        root = Path(project_path).resolve()
        self.started.emit("Clean .vqg")
        removed = 0
        for folder in ("releases", "debug"):
            target = root / "build" / folder
            if target.is_dir():
                shutil.rmtree(target, ignore_errors=True)
                target.mkdir(parents=True, exist_ok=True)
                removed += 1
        self.output.emit(f"[QEAPP] Đã dọn build/releases và build/debug ({removed} thư mục).")
        self.finished.emit(0, True)
        self._emit_running()
        return True

    def stop(self) -> None:
        for proc in (self._proc, self._sim):
            if proc.state() != QProcess.ProcessState.NotRunning:
                proc.kill()

    def stop_vxpemu(self) -> None:
        if self._sim.state() != QProcess.ProcessState.NotRunning:
            self._sim.kill()

    def check_environment(self, project_path: str) -> None:
        cli = qeapp_sdk.resolve_sdk_cli(project_path)
        missing_required = [] if cli else ["SDK VQEAF (sdk/cli/qeaf.py)"]
        missing_optional = []
        if cli:
            if qeapp_sdk.simulator_executable(cli) is None:
                missing_optional.append("qeaf-sim.exe (sẽ tự build bằng zig ở lần chạy đầu)")
        report = {
            "missing_required": missing_required,
            "missing_optional": missing_optional,
            "sdk_cli": str(cli) if cli else "",
            "python": qeapp_sdk.sdk_python(),
        }
        self.environment_checked.emit(report)

    def _on_proc_finished(self, code: int, status) -> None:
        success = code == 0 and status == QProcess.ExitStatus.NormalExit
        root = self._project
        post = self._post_action
        target = self._target
        self._post_action = ""
        self._target = None
        if not success and post == "vqea":
            self._vqea_output = None
        if success and post == "vqea" and self._vqea_output is not None:
            if self._vqea_output.is_file():
                self.artifact_found.emit(str(self._vqea_output))
                self.output.emit(f"[VQEA] Gói nâng cao: {self._vqea_output}")
            else:
                success = False
                self.last_error = "[VQEA] Build báo thành công nhưng không thấy tệp .vqea."
            self._vqea_output = None
            self.finished.emit(0 if success else 1, success)
            self._emit_running()
            return
        if success and root is not None:
            package = qeapp_sdk.package_path(root, "release", target=target)
            if package.is_file():
                self.artifact_found.emit(str(package))
            if post == "run":
                self._launch_simulator(root, package)
                return
            if post == "validate" and package.is_file():
                cli = qeapp_sdk.resolve_sdk_cli(str(root))
                if cli is not None:
                    self.phase_changed.emit("Validate gói .vqg")
                    args = [str(cli), "validate", str(package)]
                    manifest = qeapp_sdk.read_manifest(root) or {}
                    if manifest.get("format_version") != 1 and manifest.get("architecture") == ["arm64"]:
                        args += ["--device", "violet"]
                    self._start_proc(qeapp_sdk.sdk_python(), args,
                                     root, cli, "Validate gói .vqg")
                    return
        if not success:
            self.last_error = self.last_error or f"[QEAPP] Tiến trình dừng với mã {code}."
        self.finished.emit(code, success)
        self._emit_running()

    def _launch_simulator(self, root: Path, package: Path) -> None:
        if not package.is_file():
            self.finished.emit(1, False)
            self._emit_running()
            return
        cli = qeapp_sdk.resolve_sdk_cli(str(root))
        exe = qeapp_sdk.simulator_executable(cli) if cli else None
        self.phase_changed.emit("Máy ảo QEAPP")
        if exe is not None:
            self._sim.setProgram(str(exe))
            self._sim.setArguments([str(package)])
            self._sim.setWorkingDirectory(str(root))
            self.output.emit(f"$ {display_command(exe, [str(package)])}")
            self._sim.start()
        elif cli is not None:
            # Chưa có exe dựng sẵn: để SDK tự build simulator (cần zig).
            self._start_proc(qeapp_sdk.sdk_python(), [str(cli), "simulate", str(package)],
                             root, cli, "Build + chạy máy ảo QEAPP (zig)")
        else:
            self.finished.emit(1, False)
        self._emit_running()

    def _on_sim_finished(self, code: int, status) -> None:
        success = code == 0 and status == QProcess.ExitStatus.NormalExit
        self.output.emit(f"[QEAPP] Máy ảo đã đóng (mã {code}).")
        self.finished.emit(code, success)
        self._emit_running()

    def _on_proc_error(self, error) -> None:
        if error == QProcess.ProcessError.FailedToStart:
            self._target = None
            self.last_error = "[QEAPP] Không khởi động được tiến trình build (thiếu Python/SDK?)."
            self.finished.emit(1, False)
            self._emit_running()

    def _on_sim_error(self, error) -> None:
        if error == QProcess.ProcessError.FailedToStart:
            self.last_error = "[QEAPP] Không khởi động được máy ảo qeaf-sim."
            self.finished.emit(1, False)
            self._emit_running()