"""Debounced bridge between the UI designer and the running VQEAF VM.

The QEAPP runtime has no hot-swap IPC: generated C is compiled into the
.qen module. Live sync therefore does the next honest thing -- after the
designer finishes its autosave, stop the running simulator, rebuild the
package and relaunch it in the same VM window. Design-only edits in the IDE
preview are immediate; the VM follows after one short debounce.
"""
from __future__ import annotations

from pathlib import Path

from PySide6.QtCore import QObject, QTimer


class LiveDesignSync(QObject):
    """Watch designer saves and reload the VM for the current project."""

    RELOAD_DELAY_MS = 250
    RETRY_DELAY_MS = 400
    MAX_RETRIES = 8

    def __init__(self, host: QObject, parent: QObject | None = None) -> None:
        super().__init__(parent)
        self._host = host
        self._design_path: Path | None = None
        self._retries = 0
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.setInterval(self.RELOAD_DELAY_MS)
        self._timer.timeout.connect(self._reload)

    @property
    def design_path(self) -> Path | None:
        return self._design_path

    def cancel(self) -> None:
        self._timer.stop()
        self._retries = 0

    def on_design_saved(self, design_path: str) -> None:
        """Called by UIDesignerPanel.designSaved after JSON + C are written."""
        self._design_path = Path(design_path).expanduser().resolve()
        self._retries = 0
        self._timer.start(self.RELOAD_DELAY_MS)

    def _runner(self):
        return getattr(self._host, "qeapp_runner", None)

    def _current_project_root(self) -> Path | None:
        project = getattr(self._host, "current_project", None)
        if project is None:
            return None
        return Path(str(getattr(project, "path", ""))).expanduser().resolve()

    def _status(self, message: str) -> None:
        runner = self._runner()
        if runner is not None and hasattr(runner, "output"):
            runner.output.emit(f"[Live Sync] {message}")
        designer = getattr(self._host, "ui_designer", None)
        if designer is not None and hasattr(designer, "set_sync_status"):
            designer.set_sync_status(message)

    def _reload(self) -> None:
        runner = self._runner()
        if runner is None or self._design_path is None:
            return
        if not hasattr(runner, "is_vm_running") or not runner.is_vm_running():
            return
        root = self._current_project_root()
        if root is None:
            return
        # design/ui.json -> project root; ignore saves from another project tab.
        if self._design_path.parent.parent != root:
            return
        if not runner.reload_qeapp(str(root)):
            if self._retries < self.MAX_RETRIES:
                self._retries += 1
                self._status("đang chờ build trước đó kết thúc…")
                self._timer.start(self.RETRY_DELAY_MS)
            else:
                self._status("không thể tải lại: build đang bận")
                self._retries = 0
            return
        self._retries = 0
        self._status(f"đã đồng bộ máy ảo · {self._design_path.parent.name}")


def create_live_design_sync(host: QObject, parent: QObject | None = None) -> LiveDesignSync:
    return LiveDesignSync(host, parent)
