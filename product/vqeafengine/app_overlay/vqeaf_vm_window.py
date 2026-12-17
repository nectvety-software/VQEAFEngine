"""Redmi Note 7 Pro (violet) shell for Máy ảo VQEAF's real framebuffer window."""
from __future__ import annotations

import shutil
import sys
import tempfile
from pathlib import Path

from PySide6.QtCore import (
    QDateTime, QProcess, QRectF, QSize, QStandardPaths, Qt, QTimer, QUrl, Signal,
)
from PySide6.QtGui import (
    QBrush, QColor, QDesktopServices, QFont, QGuiApplication, QLinearGradient,
    QPainter, QPen, QPixmap,
)
from PySide6.QtWidgets import (
    QHBoxLayout, QLabel, QToolButton, QVBoxLayout, QWidget,
)

import native_window
import vqeaf_touch
import ffmpeg_tool
from .custom_dialog import FilePickerDialog
from .icons import icon

# The QEAFIVELS-Os canvas is 720x1560. Show the device at the compact size in
# the user's reference: roughly 80% of the desktop height, parked on the right,
# while the pixmap is rasterised at the monitor's real pixel density so the
# smaller window stays sharp.
CANVAS_W, CANVAS_H = 720, 1560
VM_HEIGHT_FRACTION = 0.78
VM_WIDTH_FRACTION = 0.25
# QPainter frame around the embedded framebuffer. The simulator's window is a
# native child widget, so Qt cannot paint on top of it: the frame lives in the
# padding around the glass. The screen itself keeps its exact SCREEN_W x
# SCREEN_H size, because the drawn pixels must stay 1:1 with the canvas.
FRAME_PAD = 12
FRAME_RADIUS = 22
FRAME_GLASS_RADIUS = 10
FRAME_TOP = QColor("#1d2636")
FRAME_BOTTOM = QColor("#0a0e14")
FRAME_EDGE = QColor("#3d4b63")
FRAME_HIGHLIGHT = QColor(255, 255, 255, 30)


def display_size() -> QSize:
    screen = QGuiApplication.primaryScreen()
    if screen is None:
        return QSize(296, 642)
    available = screen.availableGeometry()
    ratio = min(1.0,
                (available.height() * VM_HEIGHT_FRACTION) / CANVAS_H,
                (available.width() * VM_WIDTH_FRACTION) / CANVAS_W)
    return QSize(max(1, int(CANVAS_W * ratio)), max(1, int(CANVAS_H * ratio)))


SCREEN_SIZE = display_size()
SCREEN_W, SCREEN_H = SCREEN_SIZE.width(), SCREEN_SIZE.height()
DEVICE_NAME = "Redmi Note 7 Pro"
DEVICE_ID = "violet"


def os_asset(name: str) -> Path:
    """Resolve a QEAFIVELS-Os asset from source or the frozen one-file layout."""
    frozen = Path(getattr(sys, "_MEIPASS", ""))
    here = Path(__file__).resolve().parent.parent  # widgets/ -> overlay root
    for candidate in (frozen / "os_assets" / name, here / "os_assets" / name):
        if candidate.is_file():
            return candidate
    return here / "os_assets" / name


class OsLauncherView(QWidget):
    """LinuxViolet's VQE shell lock -> home sequence, with real .qeapp taps.

    The ROM ships no boot animation, so the shell opens straight on the lock
    screen and a tap unlocks it (the device swipes up; the VM takes a tap).
    """

    launch_requested = Signal(str)
    LOCK_STAGE = 0
    HOME_STAGE = 1
    APPS_STAGE = 2
    CONTROL_STAGE = 3
    SETTINGS_STAGE = 4
    RECENTS_STAGE = 5
    POWER_STAGE = 6
    # Every surface the VQE shell renders (tools/shell/preview.sh writes
    # out/vqg-demo/shell-<name>.ppm for the tools/shell-vq screens); all
    # seven are reachable from the stage machine below.
    SCREENS = ("apps", "control", "home", "lock", "power", "recents",
               "settings")

    # Hit zones are native 720x1560 canvas pixels. The shell renders at
    # 1080x2340 — the canvas is exactly 2/3 of that — and its own helpers are
    # SDP(n) = 2n and vq_hw(v) = vq_hh(v) = v * 720 / 390, so every figure
    # below is the tools/shell-vq figure scaled by 2/3:
    #   home grid (screens_home.c home_grid/home_cell): icon 60dp = 110,
    #     gap 32dp = 59, cols = 4, margin = (720 - 4*110 - 3*59)/2 = 51,
    #     first0 = first 79dp 145 + widgets SDP(3*(118+20)) 828 = 973,
    #     pitch 107dp = 197 -> two rows on page 0. The cell box is
    #     (x-16, y-16, 110+16, 110+16+SDP(44)=214): the 8dp overhang plus the
    #     label strip under the plate, stored here as its top-left corner.
    #     The host render has three widgets (weather, calendar, clock), so
    #     row 1 (plates 1170..1280) runs under the search pill; the pill is
    #     drawn last and wins the tap, exactly like the shell's node order.
    #   dock: cx = dm 14 + (720-28)*(2s+1)/8 -> 100/273/446/619,
    #     cy = dock_top 1373 + (dock_h 151 - icon 110)/2 = 1393, box 110x110.
    #   search pill: pill_h 40dp = 73, pill_y = 1373 - 26dp 48 - 73 = 1252,
    #     pill_w = 200 + 12dp 22 + two page dots 36 = 258 -> x 231..489.
    #   apps drawer (vq_build_apps): y0 115dp = 212, row_h 107dp = 197,
    #     cell y offset 12dp = 22, same columns and cell box as the home grid.
    #   control centre (screens_system.c vq_build_control, portrait): panel
    #     top = status 48 + SDP(4) 8 = 56, margin 32, gap 20, small circles
    #     cellw 164 with hit box 164x148, wide buttons 318x104; the settings
    #     gear is (SW - pad - SDP(32), hy - SDP(7), SDP(40), dh + SDP(12)).
    HOME_X = (51, 220, 389, 558)
    HOME_Y = (957, 1154)       # cell box tops (plate top - 16)
    APPS_X = HOME_X
    APPS_Y = (218, 415, 612)   # y0 + row*pitch + 22 - 16
    CELL_DX, CELL_W, CELL_H = 16, 126, 214
    DOCK_X = (100, 273, 446, 619)
    DOCK_Y = 1448              # box centre: 1393 + 110/2
    DOCK_R = 55
    SEARCH_X0, SEARCH_X1 = 231, 489
    SEARCH_Y, SEARCH_H = 1252, 73
    CC_GEAR = (624, 106, 704, 182)
    CC_RECENTS_TILE = (524, 576, 688, 724)
    CC_RECENTS_BTN = (32, 1032, 350, 1136)
    CC_SETTINGS_BTN = (370, 1032, 688, 1136)
    CC_POWER_BTN = (370, 1156, 688, 1260)
    SWIPE_PX = 90
    APPS = ("hello.qeapp", "inputprobe.qeapp", "layout.qeapp", "weight.qeapp",
            "probe.qeapp", "hello-x86_64.qeapp")

    def __init__(self, parent=None) -> None:
        super().__init__(parent)
        self.setFixedSize(SCREEN_W, SCREEN_H)
        self.stage = self.LOCK_STAGE
        self._press: tuple[int, int] | None = None
        self._screens: dict[str, QPixmap] = {}
        self._apps = [str(os_asset(f"apps/{name}")) for name in self.APPS]

    def _screen(self, name: str) -> QPixmap:
        """Rasterise a surface on first use; the ROM ships seven, all wired."""
        pixmap = self._screens.get(name)
        if pixmap is None:
            pixmap = self._load_screen(name)
            self._screens[name] = pixmap
        return pixmap

    @staticmethod
    def _load_screen(name: str) -> QPixmap:
        """Rasterise once at the monitor's native pixel density."""
        source = QPixmap(str(os_asset(f"screens/{name}.png")))
        if source.isNull():
            return source
        screen = QGuiApplication.primaryScreen()
        ratio = screen.devicePixelRatio() if screen is not None else 1.0
        pixels = QSize(round(SCREEN_W * ratio), round(SCREEN_H * ratio))
        image = source.toImage().scaled(
            pixels,
            Qt.AspectRatioMode.IgnoreAspectRatio,
            Qt.TransformationMode.SmoothTransformation,
        )
        pixmap = QPixmap.fromImage(image)
        pixmap.setDevicePixelRatio(ratio)
        return pixmap

    def reset(self) -> None:
        self.stage = self.LOCK_STAGE
        self._press = None
        self.show()
        self.update()

    def paintEvent(self, _event) -> None:
        keys = {
            self.LOCK_STAGE: "lock",
            self.HOME_STAGE: "home",
            self.APPS_STAGE: "apps",
            self.CONTROL_STAGE: "control",
            self.SETTINGS_STAGE: "settings",
            self.RECENTS_STAGE: "recents",
            self.POWER_STAGE: "power",
        }
        pixmap = self._screen(keys[self.stage])
        if pixmap.isNull():
            return
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform)
        painter.drawPixmap(self.rect(), pixmap)

    def _app_for(self, index: int) -> str:
        return self._apps[index % len(self._apps)]

    def _native_pos(self, point) -> tuple[int, int]:
        """Map widget coordinates to the OS's native 720x1560 canvas."""
        return (int(point.x() * CANVAS_W / SCREEN_W),
                int(point.y() * CANVAS_H / SCREEN_H))

    def _go(self, stage: int) -> None:
        if self.stage != stage:
            self.stage = stage
            self.update()

    @classmethod
    def _cell_at(cls, x: int, y: int, xs, ys) -> int:
        """Index of the shell cell box under (x, y); -1 in the gutters."""
        for row, top in enumerate(ys):
            if not top <= y <= top + cls.CELL_H:
                continue
            for col, cx in enumerate(xs):
                left = cx - cls.CELL_DX
                if left <= x <= left + cls.CELL_W:
                    return row * len(xs) + col
        return -1

    @staticmethod
    def _in_rect(x: int, y: int, rect) -> bool:
        x0, y0, x1, y1 = rect
        return x0 <= x <= x1 and y0 <= y <= y1

    def _tap(self, x: int, y: int) -> None:
        """Tap the VQE shell: launch a real .qeapp or follow a control."""
        index = -1
        if self.stage == self.HOME_STAGE:
            if self.SEARCH_X0 <= x <= self.SEARCH_X1 and \
                    self.SEARCH_Y <= y <= self.SEARCH_Y + self.SEARCH_H:
                self._go(self.APPS_STAGE)  # search pill opens the app drawer
                return
            for col, cx in enumerate(self.DOCK_X):
                if abs(x - cx) <= self.DOCK_R and abs(y - self.DOCK_Y) <= self.DOCK_R:
                    if col == len(self.DOCK_X) - 1:
                        self._go(self.SETTINGS_STAGE)  # dock settings plate
                        return
                    index = col
                    break
            if index < 0:
                index = self._cell_at(x, y, self.HOME_X, self.HOME_Y)
        elif self.stage == self.APPS_STAGE:
            index = self._cell_at(x, y, self.APPS_X, self.APPS_Y)
        elif self.stage == self.CONTROL_STAGE:
            if self._in_rect(x, y, self.CC_GEAR) or \
                    self._in_rect(x, y, self.CC_SETTINGS_BTN):
                self._go(self.SETTINGS_STAGE)
            elif self._in_rect(x, y, self.CC_RECENTS_TILE) or \
                    self._in_rect(x, y, self.CC_RECENTS_BTN):
                self._go(self.RECENTS_STAGE)
            elif self._in_rect(x, y, self.CC_POWER_BTN):
                self._go(self.POWER_STAGE)
            else:
                self._go(self.HOME_STAGE)  # a tap outside the buttons dismisses
            return
        else:
            self._go(self.HOME_STAGE)  # lock, recents, settings, power dismiss
            return
        if index >= 0:
            self.launch_requested.emit(self._app_for(index))

    def mousePressEvent(self, event) -> None:
        if self.stage < self.HOME_STAGE:
            self._go(self.HOME_STAGE)  # swipe-to-unlock, represented by a tap
            self._press = None  # do not re-interpret the same tap on release
        else:
            self._press = self._native_pos(event.position())
        event.accept()

    def mouseReleaseEvent(self, event) -> None:
        if self._press is None:
            return
        start = self._press
        self._press = None
        if self.stage < self.HOME_STAGE:
            return
        x, y = self._native_pos(event.position())
        dx, dy = x - start[0], y - start[1]

        if self.stage == self.CONTROL_STAGE:
            if abs(dx) <= self.SWIPE_PX and abs(dy) <= self.SWIPE_PX:
                self._tap(x, y)  # the sheet's buttons still work on a tap
            else:
                self._go(self.HOME_STAGE)  # SCROLL_UP / BACK closes the sheet
            return
        if self.stage in (self.SETTINGS_STAGE, self.RECENTS_STAGE,
                          self.POWER_STAGE):
            self._go(self.HOME_STAGE)  # BACK returns to home
            return
        if dy > self.SWIPE_PX and start[1] < 150:
            self._go(self.CONTROL_STAGE)  # swipe down from the status bar
            return
        if dy < -self.SWIPE_PX and start[1] > 1200:
            self._go(self.APPS_STAGE)  # SCROLL_UP on home opens the drawer
            return
        if self.stage == self.APPS_STAGE and dy > self.SWIPE_PX:
            self._go(self.HOME_STAGE)  # SCROLL_DOWN in the drawer returns home
            return
        if abs(dx) <= self.SWIPE_PX and abs(dy) <= self.SWIPE_PX:
            self._tap(x, y)


class TouchScreenHost(QWidget):
    touch = Signal(int, int, bool)

    def __init__(self, parent=None) -> None:
        super().__init__(parent)
        self.setAttribute(Qt.WidgetAttribute.WA_NativeWindow, True)
        self.setAttribute(Qt.WidgetAttribute.WA_DontCreateNativeAncestors, True)
        self.setFixedSize(SCREEN_W, SCREEN_H)
        self.setCursor(Qt.CursorShape.CrossCursor)
        self.message = "Đang chờ Máy ảo VQEAF…"
        self.live = False
        self.pressed = False
        self.os_view = OsLauncherView(self)
        self.os_view.setGeometry(0, 0, SCREEN_W, SCREEN_H)
        self.os_view.show()

    def _send(self, event, pressed: bool) -> None:
        ratio = self.devicePixelRatioF()
        pos = event.position()
        x = int(pos.x() * ratio)
        y = int(pos.y() * ratio)
        self.touch.emit(x, y, pressed)

    def mousePressEvent(self, event) -> None:
        if self.live and event.button() == Qt.MouseButton.LeftButton:
            self.pressed = True
            self._send(event, True)
            event.accept()
            return
        super().mousePressEvent(event)

    def mouseMoveEvent(self, event) -> None:
        if self.live and self.pressed and (event.buttons() & Qt.MouseButton.LeftButton):
            self._send(event, True)
            event.accept()
            return
        super().mouseMoveEvent(event)

    def mouseReleaseEvent(self, event) -> None:
        if self.pressed and event.button() == Qt.MouseButton.LeftButton:
            self.pressed = False
            self._send(event, False)
            event.accept()
            return
        super().mouseReleaseEvent(event)

    def paintEvent(self, _event) -> None:
        painter = QPainter(self)
        painter.fillRect(self.rect(), QColor("#05070a"))
        if self.live:
            return
        painter.setPen(QColor("#57d38c"))
        painter.setFont(QFont("Segoe UI", 11, QFont.Weight.Bold))
        painter.drawText(self.rect().adjusted(8, 210, -8, -440),
                         Qt.AlignmentFlag.AlignCenter, DEVICE_NAME.upper())
        painter.setPen(QColor("#7f8fa6"))
        painter.setFont(QFont("Segoe UI", 9))
        painter.drawText(self.rect().adjusted(14, 250, -14, -390),
                         Qt.AlignmentFlag.AlignHCenter | Qt.TextFlag.TextWordWrap,
                         DEVICE_ID + "\n\n" + self.message)


class PhoneBody(QWidget):
    """Device canvas: a painted frame around the simulator's framebuffer.

    No branding text and no decorative nav bar; the frame is only a rounded
    body with a recessed glass edge, so the screen keeps every pixel.
    """

    def __init__(self, parent=None) -> None:
        super().__init__(parent)
        self.screen = TouchScreenHost(self)
        self.screen.setGeometry(FRAME_PAD, FRAME_PAD, SCREEN_W, SCREEN_H)
        self.setFixedSize(SCREEN_W + 2 * FRAME_PAD, SCREEN_H + 2 * FRAME_PAD)

    def glass_rect(self) -> QRectF:
        """The glass area in body coordinates, for tests and future overlays."""
        return QRectF(self.screen.geometry())

    def paintEvent(self, _event) -> None:
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing)
        outer = QRectF(self.rect()).adjusted(0.5, 0.5, -0.5, -0.5)
        gradient = QLinearGradient(outer.topLeft(), outer.bottomRight())
        gradient.setColorAt(0.0, FRAME_TOP)
        gradient.setColorAt(1.0, FRAME_BOTTOM)
        painter.setPen(QPen(FRAME_EDGE, 1.0))
        painter.setBrush(QBrush(gradient))
        painter.drawRoundedRect(outer, FRAME_RADIUS, FRAME_RADIUS)

        glass = self.glass_rect()
        # Recessed glass: stacked translucent rings, darkest next to the screen,
        # because a native child window cannot cast a Qt shadow of its own.
        painter.setPen(Qt.PenStyle.NoPen)
        for grow, alpha in ((5.0, 22), (3.0, 44), (1.5, 80)):
            painter.setBrush(QColor(0, 0, 0, alpha))
            radius = FRAME_GLASS_RADIUS + grow
            painter.drawRoundedRect(glass.adjusted(-grow, -grow, grow, grow),
                                    radius, radius)
        painter.setBrush(Qt.BrushStyle.NoBrush)
        painter.setPen(QPen(FRAME_HIGHLIGHT, 1.0))
        painter.drawRoundedRect(glass.adjusted(-0.5, -0.5, 0.5, 0.5),
                                FRAME_GLASS_RADIUS, FRAME_GLASS_RADIUS)


class VqeafVmWindow(QWidget):
    restart_requested = Signal()
    stop_requested = Signal()
    load_requested = Signal(str)

    def __init__(self, parent=None) -> None:
        super().__init__(parent, Qt.WindowType.Window)
        self.setWindowFlags(self.windowFlags() | Qt.WindowType.FramelessWindowHint)
        self.setWindowTitle(f"{DEVICE_NAME} — Máy ảo VQEAF")
        self.setObjectName("VqeafVmPhoneWindow")
        self._pid = 0
        self._hwnd: int | None = None
        self._attempts = 0
        self._artifact = ""
        self._positioned = False
        self._closing_for_shutdown = False
        self._record_dir: Path | None = None
        self._record_frame = 0
        self._record_output: Path | None = None
        self._encoder: QProcess | None = None

        self._attach_timer = QTimer(self)
        self._attach_timer.setInterval(300)
        self._attach_timer.timeout.connect(self._try_attach)
        self._fit_timer = QTimer(self)
        self._fit_timer.setInterval(400)
        self._fit_timer.timeout.connect(self._fit)
        self._record_timer = QTimer(self)
        self._record_timer.setInterval(100)
        self._record_timer.timeout.connect(self._capture_record_frame)

        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(0)
        # No title bar / text: the device screen fills the window.
        # Phone on the left, vertical tool rail on the right (LDPlayer-style).
        stage_host = QWidget()
        stage_host_layout = QHBoxLayout(stage_host)
        stage_host_layout.setContentsMargins(0, 0, 0, 0)
        stage_host_layout.setSpacing(0)

        stage = QWidget()
        stage_layout = QVBoxLayout(stage)
        stage_layout.setContentsMargins(0, 0, 0, 0)
        self.body = PhoneBody(self)
        self.body.screen.touch.connect(self._send_touch)
        self.body.screen.os_view.launch_requested.connect(self.load_requested.emit)
        stage_layout.addWidget(self.body, 0, Qt.AlignmentFlag.AlignCenter)
        stage_host_layout.addWidget(stage, 1)

        tools = QWidget()
        tools.setObjectName("PhoneToolBar")
        tools_layout = QVBoxLayout(tools)
        tools_layout.setContentsMargins(4, 8, 10, 8)
        tools_layout.setSpacing(7)
        tools_layout.setAlignment(Qt.AlignmentFlag.AlignTop)

        def tool_button(icon_name: str, tooltip: str, callback, color: str = "#aab4c6") -> QToolButton:
            button = QToolButton()
            button.setIcon(icon(icon_name, color))
            button.setIconSize(QSize(18, 18))
            button.setFixedSize(38, 38)
            button.setToolTip(tooltip)
            button.clicked.connect(callback)
            tools_layout.addWidget(button)
            return button

        self.run_button = tool_button("fa5s.play", "Chạy / dừng QEAPP hiện tại", self._toggle_run, "#65dc96")
        self.import_button = tool_button("fa5s.download", "Nạp một tệp .qeapp khác", self._choose_qeapp)
        self.screenshot_button = tool_button("fa5s.camera", "Chụp màn hình QEAPP", self.capture_screenshot)
        self.open_shots_button = tool_button("fa5s.folder-open", "Mở thư mục ảnh/video đã chụp", self.open_capture_folder)
        self.record_button = tool_button("fa5s.video", "Bắt đầu/dừng quay video", self.toggle_recording, "#fb7185")
        self.record_button.setCheckable(True)
        self.fullscreen_button = tool_button("fa5s.expand-alt", "Toàn màn hình", self.toggle_fullscreen)
        tools_layout.addStretch()
        stage_host_layout.addWidget(tools, 0)
        root.addWidget(stage_host, 1)

        # Kept for API compatibility with the inherited window calls, but not
        # shown: the user asked for no text lines around the device.
        self.status = QLabel("")
        self.status.hide()

        self.setStyleSheet("""
            #VqeafVmPhoneWindow, #PhoneToolBar { background:#0d121b; color:#dce7f7; }
            QToolButton { background:#171f2c; color:#cbd7e8; border:1px solid #2c394e;
                          border-radius:5px; padding:5px 9px; }
            QToolButton:hover { background:#202b3c; }
        """)
        self._fit_shell()

    def showEvent(self, event) -> None:
        super().showEvent(event)
        if self._positioned or self.isFullScreen():
            return
        screen = self.screen() or QGuiApplication.primaryScreen()
        if screen is None:
            return
        available = screen.availableGeometry()
        self.move(available.right() - self.width() - 24,
                  available.top() + max(0, (available.height() - self.height()) // 2))
        self._positioned = True

    def _send_touch(self, x: int, y: int, pressed: bool) -> None:
        if self._hwnd:
            vqeaf_touch.send_touch(self._hwnd, x, y, pressed)

    def set_orientation(self, _orientation: str) -> None:
        """Compatibility no-op: the device canvas is always portrait violet."""

    def attach_process(self, artifact: str, pid: int) -> None:
        self._pid, self._hwnd, self._attempts = int(pid), None, 0
        self._artifact = str(artifact)
        self.run_button.setIcon(icon("fa5s.stop", "#fb7185"))
        self.body.screen.live = False
        self.body.screen.message = "Đang khởi động Máy ảo VQEAF…"
        self.status.setText(f"{Path(artifact).name} · PID {pid}")
        self.show()
        self.raise_()
        self.activateWindow()
        self._attach_timer.start()

    def _try_attach(self) -> None:
        self._attempts += 1
        hwnd = native_window.find_main_window(self._pid)
        if hwnd and native_window.embed(hwnd, int(self.body.screen.winId()),
                                        self.body.screen.width(), self.body.screen.height()):
            self._hwnd = hwnd
            self._attach_timer.stop()
            self._fit_timer.start()
            self.body.screen.live = True
            self.body.screen.os_view.hide()
            self.body.screen.update()
            self._fit()
            width, height = native_window.client_size(int(self.body.screen.winId()),
                                                      self.body.screen.width(),
                                                      self.body.screen.height())
            self.status.setText(f"Đang chạy · {DEVICE_NAME} · {width}×{height}")
        elif self._attempts >= 50:
            self._attach_timer.stop()
            self.status.setText("Không tìm thấy cửa sổ Máy ảo VQEAF")

    def _fit_shell(self) -> None:
        self.setMinimumSize(0, 0)
        self.setMaximumSize(16777215, 16777215)
        self.body.updateGeometry()
        stage = self.body.parentWidget()
        if stage is not None:
            if stage.layout() is not None:
                stage.layout().invalidate()
            stage.updateGeometry()
        self.layout().invalidate()
        self.layout().activate()
        self.setFixedSize(self.sizeHint())

    def _fit(self) -> None:
        if self._hwnd:
            native_window.fit(
                self._hwnd,
                self.body.screen.width(),
                self.body.screen.height(),
                int(self.body.screen.winId()),
            )

    def _toggle_run(self) -> None:
        if self._pid:
            self.stop_requested.emit()
        else:
            self.restart_requested.emit()

    def _choose_qeapp(self) -> None:
        start = Path(self._artifact).parent if self._artifact else Path.home()
        selected = FilePickerDialog.get_open_file_name(
            self, "Nạp ứng dụng QEAPP", start, "Ứng dụng QEAPP (*.qeapp)"
        )
        if selected:
            self.load_requested.emit(selected)

    @staticmethod
    def capture_directory() -> Path:
        pictures = QStandardPaths.writableLocation(QStandardPaths.StandardLocation.PicturesLocation)
        target = Path(pictures or str(Path.home() / "Pictures")) / "Máy ảo VQEAF"
        target.mkdir(parents=True, exist_ok=True)
        return target

    def _grab_screen(self):
        screen = self.body.screen.screen() or QGuiApplication.primaryScreen()
        return screen.grabWindow(int(self.body.screen.winId())) if screen is not None else None

    def capture_screenshot(self) -> None:
        pixmap = self._grab_screen()
        if pixmap is None or pixmap.isNull():
            self.status.setText("Không chụp được màn hình Máy ảo VQEAF")
            return
        stamp = QDateTime.currentDateTime().toString("yyyyMMdd-HHmmss")
        output = self.capture_directory() / f"{DEVICE_NAME}-{stamp}.png"
        self.status.setText(f"Đã chụp · {output.name}" if pixmap.save(str(output), "PNG")
                            else "Lưu ảnh chụp thất bại")

    def open_capture_folder(self) -> None:
        QDesktopServices.openUrl(QUrl.fromLocalFile(str(self.capture_directory())))

    def toggle_recording(self) -> None:
        if self._record_timer.isActive():
            self._stop_recording()
            return
        if not self._hwnd:
            self.record_button.setChecked(False)
            self.status.setText("Hãy chạy QEAPP trước khi quay")
            return
        if ffmpeg_tool.ffmpeg_path() is None:
            self.record_button.setChecked(False)
            self.status.setText("Không tìm thấy ffmpeg để quay video")
            return
        self._record_dir = Path(tempfile.mkdtemp(prefix="vqeaf-vm-record-"))
        self._record_frame = 0
        stamp = QDateTime.currentDateTime().toString("yyyyMMdd-HHmmss")
        self._record_output = self.capture_directory() / f"{DEVICE_NAME}-{stamp}.mp4"
        self.record_button.setChecked(True)
        self._record_timer.start()
        self.status.setText("Đang quay · 10 FPS")

    def _capture_record_frame(self) -> None:
        if self._record_dir is None:
            return
        pixmap = self._grab_screen()
        if pixmap is not None and not pixmap.isNull():
            self._record_frame += 1
            pixmap.save(str(self._record_dir / f"frame-{self._record_frame:06d}.png"), "PNG")

    def _stop_recording(self) -> None:
        self._record_timer.stop()
        self.record_button.setChecked(False)
        if self._record_dir is None or self._record_output is None or self._record_frame == 0:
            self._discard_recording()
            return
        ffmpeg = ffmpeg_tool.ffmpeg_path()
        if ffmpeg is None:
            self._discard_recording()
            return
        self.status.setText("Đang lưu video…")
        encoder = QProcess(self)
        encoder.setProgram(str(ffmpeg))
        encoder.setArguments([
            "-y", "-framerate", "10", "-i", str(self._record_dir / "frame-%06d.png"),
            "-c:v", "libx264", "-pix_fmt", "yuv420p", str(self._record_output),
        ])
        encoder.finished.connect(self._recording_encoded)
        self._encoder = encoder
        encoder.start()

    def _recording_encoded(self, code: int, _status) -> None:
        output = self._record_output
        ok = code == 0 and output is not None and output.is_file()
        self._discard_recording()
        self.status.setText(f"Đã lưu · {output.name}" if ok and output else "Lưu video thất bại")

    def _discard_recording(self) -> None:
        if self._record_dir is not None:
            shutil.rmtree(self._record_dir, ignore_errors=True)
        self._record_dir = None
        self._record_output = None
        self._record_frame = 0
        self._encoder = None

    def toggle_fullscreen(self) -> None:
        if self.isFullScreen():
            self.showNormal()
            self._fit_shell()
            self.fullscreen_button.setIcon(icon("fa5s.expand-alt", "#aab4c6"))
            self.fullscreen_button.setToolTip("Toàn màn hình")
        else:
            self.setMinimumSize(0, 0)
            self.setMaximumSize(16777215, 16777215)
            self.showFullScreen()
            self.fullscreen_button.setIcon(icon("fa5s.compress-alt", "#aab4c6"))
            self.fullscreen_button.setToolTip("Thoát toàn màn hình")

    def process_stopped(self, code: int) -> None:
        self._attach_timer.stop()
        self._fit_timer.stop()
        self._pid, self._hwnd = 0, None
        self.body.screen.live = False
        self.body.screen.pressed = False
        self.body.screen.message = "Máy ảo VQEAF đã dừng"
        self.body.screen.os_view.reset()
        self.body.screen.update()
        self.run_button.setIcon(icon("fa5s.play", "#65dc96"))
        if self._record_timer.isActive():
            self._stop_recording()
        self.status.setText(f"Đã dừng · code {code}")

    def closeEvent(self, event) -> None:
        if not self._closing_for_shutdown and self._pid:
            self.stop_requested.emit()
        event.accept()

    def shutdown(self) -> None:
        self._closing_for_shutdown = True
        self._attach_timer.stop()
        self._fit_timer.stop()
        self._record_timer.stop()
        self._discard_recording()
        self.close()
