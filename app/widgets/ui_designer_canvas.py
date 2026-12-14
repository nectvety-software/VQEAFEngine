"""Canvas and small controls for the VQEAFEngine UI Designer."""
from __future__ import annotations

import copy
from typing import Any

from PySide6.QtCore import QMimeData, QPoint, QPointF, QRectF, QSize, Qt, Signal
from PySide6.QtGui import (QColor, QDrag, QFont, QFontMetrics, QLinearGradient,
                           QPainter, QPainterPath, QPen, QPixmap, QPolygonF)
from PySide6.QtWidgets import QMenu, QPushButton, QToolButton, QWidget

from .custom_dialog import ColorPickerDialog
from .icons import icon
from .ui_design_model import COMPONENT_TYPES
from .ui_design_tokens import (BUTTON_SIZE_ORDER, BUTTON_SIZES, action_bar_metrics)

MIME_TYPE = "application/x-vqeaf-ui-component"
GRID = 4


def _qcolor(value: Any, fallback: str = "#000000") -> QColor:
    color = QColor(str(value or ""))
    return color if color.isValid() else QColor(fallback)


class PaletteItem(QToolButton):
    """A palette entry that starts a real drag when the pointer moves."""

    def __init__(self, kind: str, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        spec = COMPONENT_TYPES[kind]
        self.kind = kind
        self._press: QPoint | None = None
        self.setText(str(spec["label"]))
        self.setIcon(icon(str(spec["icon"]), "#9AA8BD", "#FFFFFF"))
        self.setIconSize(QSize(16, 16))
        self.setToolButtonStyle(Qt.ToolButtonStyle.ToolButtonTextBesideIcon)
        self.setCursor(Qt.CursorShape.OpenHandCursor)
        self.setToolTip(f"Kéo {spec['label']} vào màn hình")
        self.setProperty("componentKind", kind)
        self.setObjectName("DesignerPaletteItem")

    def mousePressEvent(self, event) -> None:
        if event.button() == Qt.MouseButton.LeftButton:
            self._press = event.position().toPoint()
        super().mousePressEvent(event)

    def mouseMoveEvent(self, event) -> None:
        if self._press is None or not (event.buttons() & Qt.MouseButton.LeftButton):
            return super().mouseMoveEvent(event)
        if (event.position().toPoint() - self._press).manhattanLength() < 8:
            return
        drag = QDrag(self)
        mime = QMimeData()
        mime.setData(MIME_TYPE, self.kind.encode("utf-8"))
        drag.setMimeData(mime)
        pixmap = self.grab()
        if not pixmap.isNull():
            drag.setPixmap(pixmap.scaled(180, 40, Qt.AspectRatioMode.KeepAspectRatio,
                                         Qt.TransformationMode.SmoothTransformation))
            drag.setHotSpot(QPoint(12, 20))
        drag.exec(Qt.DropAction.CopyAction)
        self._press = None

    def mouseReleaseEvent(self, event) -> None:
        self._press = None
        super().mouseReleaseEvent(event)


class ColorButton(QPushButton):
    """A color swatch that opens the dark custom colour picker."""

    colorChanged = Signal(str)

    def __init__(self, value: str, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self._value = value.upper() if value else "#000000"
        self.setObjectName("DesignerColorButton")
        self.setCursor(Qt.CursorShape.PointingHandCursor)
        self.setFixedHeight(28)
        self.clicked.connect(self._pick)
        self._apply_swatch()

    def value(self) -> str:
        return self._value

    def set_value(self, value: str) -> None:
        color = QColor(str(value or ""))
        if color.isValid():
            self._value = color.name(QColor.NameFormat.HexRgb).upper()
            self._apply_swatch()

    def _apply_swatch(self) -> None:
        color = _qcolor(self._value)
        text_color = "#111827" if color.lightness() > 150 else "#FFFFFF"
        self.setText(self._value)
        self.setStyleSheet(
            f"QPushButton#DesignerColorButton {{ background:{self._value}; color:{text_color};"
            f" border:1px solid #3A4A66; border-radius:5px; padding:3px 8px; text-align:left; }}"
        )

    def _pick(self) -> None:
        color = ColorPickerDialog.get_color(_qcolor(self._value), self, title="Chọn màu")
        if color.isValid():
            self.set_value(color.name())
            self.colorChanged.emit(self._value)


class DesignCanvas(QWidget):
    """Scaled, immediate-mode rendering of one design screen."""

    componentSelected = Signal(str)
    geometryLive = Signal(str)
    geometryCommitted = Signal(object)
    componentDropped = Signal(str, int, int)
    deleteRequested = Signal()
    duplicateRequested = Signal()
    zoomRequested = Signal(int)

    def __init__(self, screen: dict[str, Any], zoom: float = 1.0, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.setObjectName("DesignCanvas")
        self.setMouseTracking(True)
        self.setAcceptDrops(True)
        self.setFocusPolicy(Qt.FocusPolicy.StrongFocus)
        self.screen = screen
        self.zoom = max(0.35, min(1.6, float(zoom)))
        self.selected = ""
        self.show_grid = True
        self._drag: dict[str, Any] | None = None
        self._guides: list[tuple[str, int]] = []
        self._hover_handle = False
        self._snapshot: list[dict[str, Any]] | None = None
        self._font_family = ""
        self._refresh_size()

    def _refresh_size(self) -> None:
        width = max(1, int(round(int(self.screen.get("width", 360)) * self.zoom)))
        height = max(1, int(round(int(self.screen.get("height", 780)) * self.zoom)))
        self.setFixedSize(width, height)

    def set_screen(self, screen: dict[str, Any], zoom: float | None = None) -> None:
        self.screen = screen
        if zoom is not None:
            self.zoom = max(0.35, min(1.6, float(zoom)))
        self.selected = ""
        self._refresh_size()
        self.update()

    def set_zoom(self, zoom: float) -> None:
        self.zoom = max(0.35, min(1.6, float(zoom)))
        self._refresh_size()
        self.update()

    def set_selected(self, name: str) -> None:
        if self.selected != name:
            self.selected = name
            self.update()

    def set_grid(self, visible: bool) -> None:
        self.show_grid = bool(visible)
        self.update()

    def set_font(self, font_id: str | None) -> None:
        """Switch the preview face to a catalog id (``kanit``, ``roboto``…)."""
        try:
            from font_manager import qt_font_family_for_id
        except ImportError:
            self._font_family = ""
            return
        self._font_family = qt_font_family_for_id(font_id)
        self.update()

    def _text_font(self, size: int, bold: bool) -> QFont:
        font = QFont(self.font())
        if self._font_family:
            font.setFamily(self._font_family)
        font.setPixelSize(max(7, int(size)))
        font.setBold(bool(bold))
        return font

    def _to_logical(self, point: QPointF) -> QPointF:
        return QPointF(point.x() / self.zoom, point.y() / self.zoom)

    def _component_at(self, point: QPointF) -> dict[str, Any] | None:
        for component in reversed(self.screen.get("components", [])):
            if not component.get("visible", True):
                continue
            rect = QRectF(float(component.get("x", 0)), float(component.get("y", 0)),
                          float(component.get("w", 1)), float(component.get("h", 1)))
            if rect.contains(point):
                return component
        return None

    def _selected_component(self) -> dict[str, Any] | None:
        for component in self.screen.get("components", []):
            if component.get("name") == self.selected:
                return component
        return None

    def _handle_rect(self, component: dict[str, Any]) -> QRectF:
        size = 12 / max(0.35, self.zoom)
        return QRectF(float(component.get("x", 0)) + float(component.get("w", 1)) - size,
                      float(component.get("y", 0)) + float(component.get("h", 1)) - size,
                      size, size)

    def _snap(self, x: float, y: float, w: float, h: float,
              disabled: bool = False) -> tuple[int, int, list[tuple[str, int]]]:
        screen_w = int(self.screen.get("width", 360))
        screen_h = int(self.screen.get("height", 780))
        x = max(0.0, min(float(screen_w) - w, x))
        y = max(0.0, min(float(screen_h) - h, y))
        guides: list[tuple[str, int]] = []
        if disabled:
            return round(x), round(y), guides
        x = round(x / GRID) * GRID
        y = round(y / GRID) * GRID
        for line in (0, screen_w // 2, screen_w):
            if abs(x + w / 2 - line) <= GRID:
                x = line - w / 2
                guides.append(("v", line))
            if abs(x - line) <= GRID:
                x = line
                guides.append(("v", line))
            if abs(x + w - line) <= GRID:
                x = line - w
                guides.append(("v", line))
        for line in (0, screen_h // 2, screen_h):
            if abs(y + h / 2 - line) <= GRID:
                y = line - h / 2
                guides.append(("h", line))
            if abs(y - line) <= GRID:
                y = line
                guides.append(("h", line))
            if abs(y + h - line) <= GRID:
                y = line - h
                guides.append(("h", line))
        x = max(0.0, min(float(screen_w) - w, x))
        y = max(0.0, min(float(screen_h) - h, y))
        return round(x), round(y), guides

    def mousePressEvent(self, event) -> None:
        if event.button() == Qt.MouseButton.RightButton:
            component = self._component_at(self._to_logical(event.position()))
            if component is not None:
                self.selected = str(component.get("name", ""))
                self.componentSelected.emit(self.selected)
                self.update()
            return
        if event.button() != Qt.MouseButton.LeftButton:
            return super().mousePressEvent(event)
        self.setFocus()
        point = self._to_logical(event.position())
        selected = self._selected_component()
        if selected is not None and self._handle_rect(selected).contains(point):
            self._snapshot = copy.deepcopy(self.screen.get("components", []))
            self._drag = {"mode": "resize", "start": point, "x": selected["x"], "y": selected["y"],
                          "w": selected["w"], "h": selected["h"], "name": selected["name"]}
            return
        component = self._component_at(point)
        if component is None:
            self.selected = ""
            self.componentSelected.emit("")
            self.update()
            return
        self.selected = str(component.get("name", ""))
        self._snapshot = copy.deepcopy(self.screen.get("components", []))
        self._drag = {"mode": "move", "start": point, "x": component["x"], "y": component["y"],
                      "w": component["w"], "h": component["h"], "name": component["name"]}
        self.componentSelected.emit(self.selected)
        self.setCursor(Qt.CursorShape.ClosedHandCursor)
        self.update()

    def mouseMoveEvent(self, event) -> None:
        point = self._to_logical(event.position())
        if self._drag is None:
            component = self._selected_component()
            over_handle = component is not None and self._handle_rect(component).contains(point)
            if over_handle != self._hover_handle:
                self._hover_handle = over_handle
                self.setCursor(Qt.CursorShape.SizeFDiagCursor if over_handle else Qt.CursorShape.ArrowCursor)
            return
        component = next((item for item in self.screen.get("components", [])
                          if item.get("name") == self._drag.get("name")), None)
        if component is None:
            return
        dx = point.x() - self._drag["start"].x()
        dy = point.y() - self._drag["start"].y()
        disabled = bool(event.modifiers() & Qt.KeyboardModifier.AltModifier)
        if self._drag["mode"] == "move":
            x, y, guides = self._snap(self._drag["x"] + dx, self._drag["y"] + dy,
                                      component["w"], component["h"], disabled)
            component["x"], component["y"] = x, y
        else:
            w = max(8, round((self._drag["w"] + dx) / GRID) * GRID)
            h = max(8, round((self._drag["h"] + dy) / GRID) * GRID)
            max_w = int(self.screen.get("width", 360)) - int(component["x"])
            max_h = int(self.screen.get("height", 780)) - int(component["y"])
            if event.modifiers() & Qt.KeyboardModifier.ShiftModifier:
                start_w = max(8.0, float(self._drag["w"]))
                start_h = max(8.0, float(self._drag["h"]))
                aspect = start_w / start_h
                if abs(dx) * start_h >= abs(dy) * start_w:
                    h = max(8, round((w / aspect) / GRID) * GRID)
                else:
                    w = max(8, round((h * aspect) / GRID) * GRID)
                if w > max_w:
                    w = max_w
                    h = max(8, round((w / aspect) / GRID) * GRID)
                if h > max_h:
                    h = max_h
                    w = max(8, round((h * aspect) / GRID) * GRID)
            w = min(w, max_w)
            h = min(h, max_h)
            component["w"], component["h"] = w, h
            guides = [("v", int(component["x"]) + w), ("h", int(component["y"]) + h)]
        self._guides = guides
        self.geometryLive.emit(str(component.get("name", "")))
        self.update()

    def mouseReleaseEvent(self, event) -> None:
        if self._drag is not None and self._snapshot is not None:
            self._guides = []
            self._drag = None
            self.setCursor(Qt.CursorShape.ArrowCursor)
            self.geometryCommitted.emit(self._snapshot)
            self._snapshot = None
            self.update()
            return
        super().mouseReleaseEvent(event)

    def mouseDoubleClickEvent(self, event) -> None:
        component = self._component_at(self._to_logical(event.position()))
        if component is not None:
            self.componentSelected.emit(str(component.get("name", "")))
        super().mouseDoubleClickEvent(event)

    def contextMenuEvent(self, event) -> None:
        component = self._component_at(self._to_logical(event.pos()))
        if component is None:
            return
        self.selected = str(component.get("name", ""))
        self.componentSelected.emit(self.selected)
        menu = QMenu(self)
        duplicate = menu.addAction(icon("fa5s.clone"), "Nhân bản")
        delete = menu.addAction(icon("fa5s.trash"), "Xóa")
        menu.addSeparator()
        front = menu.addAction(icon("fa5s.layer-group"), "Đưa lên trên")
        back = menu.addAction(icon("fa5s.layer-group"), "Đưa xuống dưới")
        chosen = menu.exec(event.globalPos())
        if chosen == duplicate:
            self.duplicateRequested.emit()
        elif chosen == delete:
            self.deleteRequested.emit()
        elif chosen in (front, back):
            self._reorder_to_end(chosen == front)

    def _reorder_to_end(self, front: bool) -> None:
        components = self.screen.get("components", [])
        index = next((i for i, item in enumerate(components) if item.get("name") == self.selected), -1)
        if index < 0:
            return
        before = copy.deepcopy(components)
        item = components.pop(index)
        if front:
            components.append(item)
        else:
            components.insert(0, item)
        self.geometryCommitted.emit(before)
        self.update()

    def keyPressEvent(self, event) -> None:
        component = self._selected_component()
        if event.key() in (Qt.Key.Key_Delete, Qt.Key.Key_Backspace) and component is not None:
            self.deleteRequested.emit()
            return
        if event.key() in (Qt.Key.Key_Up, Qt.Key.Key_Down, Qt.Key.Key_Left, Qt.Key.Key_Right) and component is not None:
            step = 8 if event.modifiers() & Qt.KeyboardModifier.ShiftModifier else 1
            dx = -step if event.key() == Qt.Key.Key_Left else step if event.key() == Qt.Key.Key_Right else 0
            dy = -step if event.key() == Qt.Key.Key_Up else step if event.key() == Qt.Key.Key_Down else 0
            before = copy.deepcopy(self.screen.get("components", []))
            component["x"] = max(0, min(int(self.screen.get("width", 360)) - component["w"], component["x"] + dx))
            component["y"] = max(0, min(int(self.screen.get("height", 780)) - component["h"], component["y"] + dy))
            self.geometryLive.emit(str(component.get("name", "")))
            self.geometryCommitted.emit(before)
            self.update()
            return
        if event.key() == Qt.Key.Key_Escape:
            self.selected = ""
            self.componentSelected.emit("")
            self.update()
            return
        super().keyPressEvent(event)

    def dragEnterEvent(self, event) -> None:
        if event.mimeData().hasFormat(MIME_TYPE):
            event.acceptProposedAction()
            return
        super().dragEnterEvent(event)

    def dragMoveEvent(self, event) -> None:
        if event.mimeData().hasFormat(MIME_TYPE):
            event.acceptProposedAction()
            return
        super().dragMoveEvent(event)

    def dropEvent(self, event) -> None:
        if not event.mimeData().hasFormat(MIME_TYPE):
            return super().dropEvent(event)
        kind = bytes(event.mimeData().data(MIME_TYPE)).decode("utf-8", errors="ignore")
        point = self._to_logical(event.position())
        self.componentDropped.emit(kind, int(point.x()), int(point.y()))
        event.acceptProposedAction()

    def wheelEvent(self, event) -> None:
        if event.modifiers() & Qt.KeyboardModifier.ControlModifier:
            self.zoomRequested.emit(5 if event.angleDelta().y() > 0 else -5)
            event.accept()
            return
        event.ignore()

    def _paint_text(self, painter: QPainter, rect: QRectF, text: str,
                    color: QColor, size: int, bold: bool = False,
                    align: str = "left", inset: float = 8) -> None:
        """Draw text inside ``rect``, inset from the edges by ``inset``.

        A ``Label`` is a bare text box: the designer sizes it to the glyphs, so
        an inset there silently eats the last characters ("Tai nghe Bluetooth"
        rendered as "Tai nghe Bluetoo"). Callers that own padding pass it
        explicitly; a label passes 0 and gets exactly the box it declares.
        """
        painter.setFont(self._text_font(size, bold))
        painter.setPen(color)
        flag = {"left": Qt.AlignmentFlag.AlignLeft,
                "center": Qt.AlignmentFlag.AlignHCenter,
                "right": Qt.AlignmentFlag.AlignRight}.get(align, Qt.AlignmentFlag.AlignLeft)
        target = rect.adjusted(inset, 0, -inset, 0) if inset else rect
        painter.drawText(target, flag | Qt.AlignmentFlag.AlignVCenter,
                         str(text).replace("\n", " "))

    def _paint_text_raw(self, painter: QPainter, rect: QRectF, text: str,
                        color: QColor, size: int, bold: bool = False,
                        align: str = "left") -> None:
        painter.setFont(self._text_font(size, bold))
        painter.setPen(color)
        flag = {"left": Qt.AlignmentFlag.AlignLeft,
                "center": Qt.AlignmentFlag.AlignHCenter,
                "right": Qt.AlignmentFlag.AlignRight}.get(align, Qt.AlignmentFlag.AlignLeft)
        painter.drawText(rect, flag | Qt.AlignmentFlag.AlignVCenter, str(text).replace("\n", " "))
    def _paint_component(self, painter: QPainter, component: dict[str, Any]) -> None:
        if not component.get("visible", True):
            return
        kind = str(component.get("type", ""))
        x, y, w, h = (float(component.get("x", 0)), float(component.get("y", 0)),
                      float(component.get("w", 1)), float(component.get("h", 1)))
        rect = QRectF(x, y, w, h)
        bg = _qcolor(component.get("bg"), "#FFFFFF")
        screen_bg = _qcolor(self.screen.get("background"), "#F8FAFD")
        # StatusBar is retired: the OS draws the bar, so this is a no-op.
        if kind == "StatusBar":
            return
        elif kind == "NavigationBar":
            painter.fillRect(rect, bg)
            fg = _qcolor(component.get("fg"), "#111114")
            accent = _qcolor(component.get("color"), "#007AFF")
            painter.setPen(QPen(accent, 2, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap,
                                Qt.PenJoinStyle.RoundJoin))
            painter.setBrush(Qt.BrushStyle.NoBrush)
            path = QPainterPath()
            path.moveTo(x + 22, y + h / 2 - 6)
            path.lineTo(x + 16, y + h / 2)
            path.lineTo(x + 22, y + h / 2 + 6)
            painter.drawPath(path)
            if component.get("subtitle"):
                self._paint_text_raw(painter, QRectF(x + 30, y, 74, h),
                                     str(component.get("subtitle")), accent,
                                     max(10, int(component.get("font_size", 20)) - 7))
            self._paint_text_raw(painter, QRectF(x + 100, y, max(1, w - 200), h),
                                 str(component.get("text", "")), fg,
                                 int(component.get("font_size", 20)), True, "center")
            if component.get("badge"):
                self._paint_text_raw(painter, QRectF(x + w - 88, y, 76, h),
                                     str(component.get("badge")), accent,
                                     max(10, int(component.get("font_size", 20)) - 7), False, "right")
        elif kind == "SearchBar":
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            painter.drawRoundedRect(rect, min(h / 2, 12), min(h / 2, 12))
            fg = _qcolor(component.get("fg"), "#8E8E93")
            dot = min(16.0, h - 12)
            dot_x, dot_y = x + 12, y + (h - dot) / 2
            painter.setBrush(fg)
            painter.drawEllipse(QRectF(dot_x, dot_y, dot, dot))
            painter.setBrush(bg)
            painter.drawEllipse(QRectF(dot_x + 2, dot_y + 2, dot - 4, dot - 4))
            painter.setPen(QPen(fg, 2, Qt.PenStyle.SolidLine, Qt.PenCapStyle.RoundCap))
            painter.drawLine(QPointF(dot_x + dot - 3, dot_y + dot - 3),
                             QPointF(dot_x + dot + 3, dot_y + dot + 3))
            self._paint_text_raw(painter, QRectF(x + 36, y, max(1, w - 48), h),
                                 str(component.get("text", "Search")), fg,
                                 int(component.get("font_size", 14)))
        elif kind == "SectionHeader":
            self._paint_text_raw(painter, QRectF(x + 4, y, max(1, w - 4), h),
                                 str(component.get("text", "")), _qcolor(component.get("color"), "#6C6C70"),
                                 int(component.get("font_size", 12)), True)
        elif kind == "ListRow":
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            radius = min(h / 2, float(component.get("radius", 14)))
            painter.drawRoundedRect(rect, radius, radius)
            if component.get("divider", True):
                painter.fillRect(QRectF(x + 14, y + h - 1, max(1, w - 28), 1), QColor("#D1D1D6"))
            fg = _qcolor(component.get("fg"), "#111114")
            accent = _qcolor(component.get("color"), "#34C759")
            badge = str(component.get("badge") or "")
            badge_size = max(18.0, min(h - 16, 34.0))
            badge_x = x + 12
            badge_y = y + (h - badge_size) / 2
            if badge:
                badge_bg = _qcolor(component.get("badge_color"), "#007AFF")
                painter.setBrush(badge_bg)
                painter.drawRoundedRect(QRectF(badge_x, badge_y, badge_size, badge_size),
                                        max(4, badge_size / 4), max(4, badge_size / 4))
                self._paint_text_raw(painter, QRectF(badge_x, badge_y, badge_size, badge_size),
                                     badge, QColor("#FFFFFF"), max(9, int(badge_size / 2)), True, "center")
            text_x = x + 14 + (badge_size + 12 if badge else 0)
            right_block = 62.0 if component.get("toggle") else 22.0 if component.get("chevron") else 8.0
            content_right = x + w - right_block
            value_width = min(112.0, max(48.0, w / 3))
            value_x = content_right - value_width
            title_right = value_x - 8 if component.get("subtitle") else content_right
            title_width = max(1.0, title_right - text_x)
            painter.setPen(fg)
            self._paint_text_raw(painter, QRectF(text_x, y, title_width, h),
                                 str(component.get("text", "")), fg,
                                 int(component.get("font_size", 16)), True)
            if component.get("subtitle"):
                self._paint_text_raw(painter, QRectF(value_x, y, value_width, h),
                                     str(component.get("subtitle")), QColor("#8E8E93"),
                                     max(9, int(component.get("font_size", 16)) - 4), False, "right")
            if component.get("toggle"):
                switch_w, switch_h = 50.0, 30.0
                switch_x = x + w - switch_w - 12
                switch_y = y + (h - switch_h) / 2
                painter.setPen(Qt.PenStyle.NoPen)
                painter.setBrush(accent if component.get("checked") else QColor("#E5E5EA"))
                painter.drawRoundedRect(QRectF(switch_x, switch_y, switch_w, switch_h),
                                        switch_h / 2, switch_h / 2)
                knob = switch_h - 4
                knob_x = switch_x + switch_w - knob - 2 if component.get("checked") else switch_x + 2
                painter.setBrush(QColor("#FFFFFF"))
                painter.drawEllipse(QRectF(knob_x, switch_y + 2, knob, knob))
            elif component.get("chevron"):
                self._paint_text_raw(painter, QRectF(x + w - 20, y, 12, h), ">",
                                     QColor("#C7C7CC"), max(12, int(component.get("font_size", 16)) + 2),
                                     False, "right")
        elif kind == "TabBar":
            painter.fillRect(rect, bg)
            painter.fillRect(QRectF(x, y, w, 1), QColor("#D1D1D6"))
            fg = _qcolor(component.get("fg"), "#8E8E93")
            accent = _qcolor(component.get("color"), "#007AFF")
            items = [item.strip() for item in str(component.get("text", "")).split("|") if item.strip()][:5]
            items = items or [""]
            active = max(0, min(len(items) - 1, int(component.get("value", 0))))
            item_w = w / len(items)
            icon_size = 22.0
            for index, item in enumerate(items):
                item_x = x + index * item_w
                active_item = index == active
                icon_x = item_x + (item_w - icon_size) / 2
                painter.setPen(Qt.PenStyle.NoPen)
                painter.setBrush(accent if active_item else QColor("#E5E5EA"))
                painter.drawEllipse(QRectF(icon_x, y + 7, icon_size, icon_size))
                self._paint_text_raw(painter, QRectF(icon_x, y + 7, icon_size, icon_size),
                                     item[:1] or "?",
                                     QColor("#FFFFFF") if active_item else QColor("#6C6C70"),
                                     max(8, int(icon_size / 2)), True, "center")
                self._paint_text_raw(painter, QRectF(item_x, y + 35, item_w, 18), item,
                                     accent if active_item else fg,
                                     int(component.get("font_size", 10)), False, "center")
        elif kind == "HomeIndicator":
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            painter.drawRoundedRect(rect, h / 2, h / 2)
        elif kind == "AppBar":
            painter.fillRect(rect, bg)
            fg = _qcolor(component.get("fg"), "#FFFFFF")
            self._paint_text(painter, QRectF(x + 20, y + 8, w - 40, 32),
                             str(component.get("text", "")), fg, 24, True)
            if component.get("subtitle"):
                self._paint_text(painter, QRectF(x + 20, y + 40, w - 40, 24),
                                 str(component.get("subtitle", "")),
                                 QColor(fg.red(), fg.green(), fg.blue(), 200), 12)
        elif kind == "ActionBar":
            # 56 px band, content centred on the inner 48 px, matching the C.
            metrics = action_bar_metrics(int(component.get("h", 56)))
            inset = float(metrics["inset"])
            content_h = max(1.0, h - inset * 2)
            icon_sz = float(metrics["icon"])
            pad = float(metrics["pad_x"])
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            painter.drawRect(rect)
            slots = [s.strip() for s in str(component.get("items", "")).split("|") if s.strip()]
            leading = slots[:1] if len(slots) > 1 else []
            trailing = slots[1:] if len(slots) > 1 else []
            cursor = x + pad
            fg_colour = _qcolor(component.get("fg"), "#FFFFFF")
            if leading:
                chip = QRectF(cursor, y + inset + (content_h - icon_sz) / 2, icon_sz, icon_sz)
                painter.setBrush(fg_colour)
                painter.drawRoundedRect(chip, icon_sz / 2, icon_sz / 2)
                self._paint_text(painter, chip, leading[0][:1], bg,
                                 max(8, int(icon_sz / 2)), True, "center")
                cursor += icon_sz + 8
            right_reserve = min(w / 2, len(trailing) * (icon_sz + 8))
            title_rect = QRectF(cursor, y + inset,
                                max(1.0, (x + w - pad) - cursor - right_reserve), content_h)
            self._paint_text(painter, title_rect, str(component.get("text", "")),
                             fg_colour,
                             int(component.get("font_size", 18)),
                             bool(component.get("bold", True)), "left")
            icon_x = x + w - pad - icon_sz
            for slot in reversed(trailing):
                if icon_x < cursor + title_rect.width():
                    break
                chip = QRectF(icon_x, y + inset + (content_h - icon_sz) / 2, icon_sz, icon_sz)
                painter.setBrush(fg_colour)
                painter.drawRoundedRect(chip, icon_sz / 2, icon_sz / 2)
                self._paint_text(painter, chip, slot[:1], bg,
                                 max(8, int(icon_sz / 2)), True, "center")
                icon_x -= icon_sz + 8
        elif kind == "Card":

            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(QColor(0, 0, 0, 28))
            painter.drawRoundedRect(rect.translated(0, 3), float(component.get("radius", 16)),
                                    float(component.get("radius", 16)))
            painter.setBrush(bg)
            painter.drawRoundedRect(rect, float(component.get("radius", 16)),
                                    float(component.get("radius", 16)))
            painter.setPen(QPen(QColor(215, 220, 228), 1))
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.drawRoundedRect(rect, float(component.get("radius", 16)),
                                    float(component.get("radius", 16)))
        elif kind == "Label":
            # No inset: the label box is the text box. The generated C uses a
            # zero pad for labels too, so canvas and device stay identical.
            self._paint_text(painter, rect, str(component.get("text", "")),
                             _qcolor(component.get("color"), "#1B1B1F"),
                             int(component.get("font_size", 22)), bool(component.get("bold")),
                             str(component.get("align", "left")), inset=0)
        elif kind == "Button":
            size_key = str(component.get("size") or "custom").lower()
            if size_key in BUTTON_SIZE_ORDER:
                # Token-sized buttons keep their own corner radius instead of
                # the pill default, so the canvas matches the generated C.
                radius = float(component.get("radius", BUTTON_SIZES[size_key]["radius"]))
            else:
                radius = h / 2
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg if component.get("filled", True) else QColor(screen_bg))
            painter.drawRoundedRect(rect, radius, radius)
            if not component.get("filled", True):
                painter.setPen(QPen(bg, 1.2))
                painter.setBrush(Qt.BrushStyle.NoBrush)
                painter.drawRoundedRect(rect.adjusted(0.7, 0.7, -0.7, -0.7), radius, radius)
            # An outline button has the screen colour inside, so its label has
            # to take the stroke colour; the on-accent `fg` is usually white
            # and would vanish against a light interior.
            label_colour = (_qcolor(component.get("fg"), "#FFFFFF")
                            if component.get("filled", True) else bg)
            self._paint_text(painter, rect, str(component.get("text", "")),
                             label_colour,
                             int(component.get("font_size", 16)),
                             True, "center")
        elif kind == "TextBox":
            painter.setPen(QPen(QColor(218, 220, 224), 1.2))
            painter.setBrush(bg)
            painter.drawRoundedRect(rect, 8, 8)
            self._paint_text(painter, rect.adjusted(12, 0, -12, 0), str(component.get("text", "")),
                             _qcolor(component.get("fg"), "#5F6368"), 15)
        elif kind == "CheckBox":
            box = min(h, 22.0)
            box_rect = QRectF(x, y + (h - box) / 2, box, box)
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(QColor("#0B57D0") if component.get("checked") else QColor("#FFFFFF"))
            painter.drawRoundedRect(box_rect, 4, 4)
            if not component.get("checked"):
                painter.setPen(QPen(QColor("#9AA3B2"), 1))
                painter.setBrush(Qt.BrushStyle.NoBrush)
                painter.drawRoundedRect(box_rect, 4, 4)
            else:
                path = QPainterPath()
                path.moveTo(x + box * 0.24, y + (h - box) / 2 + box * 0.52)
                path.lineTo(x + box * 0.43, y + (h - box) / 2 + box * 0.72)
                path.lineTo(x + box * 0.78, y + (h - box) / 2 + box * 0.30)
                painter.setPen(QPen(QColor("#FFFFFF"), max(1.5, box * 0.10), Qt.PenStyle.SolidLine,
                                    Qt.PenCapStyle.RoundCap, Qt.PenJoinStyle.RoundJoin))
                painter.drawPath(path)
            self._paint_text(painter, QRectF(x + box + 8, y, w - box - 8, h),
                             str(component.get("text", "")), _qcolor(component.get("color"), "#1B1B1F"), 15)
        elif kind == "Switch":
            checked = bool(component.get("checked"))
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(_qcolor("#0B57D0") if checked else QColor("#C4C7CF"))
            painter.drawRoundedRect(rect, h / 2, h / 2)
            knob = max(8.0, h - 6)
            knob_x = x + w - knob - 3 if checked else x + 3
            painter.setBrush(QColor("#FFFFFF"))
            painter.drawEllipse(QRectF(knob_x, y + (h - knob) / 2, knob, knob))
        elif kind == "Slider":
            value = max(0, min(100, int(component.get("value", 50))))
            centre = y + h / 2
            track_h = max(4.0, h * 0.16)
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            painter.drawRoundedRect(QRectF(x, centre - track_h / 2, w, track_h), track_h / 2, track_h / 2)
            accent = _qcolor(component.get("color"), "#0B57D0")
            painter.setBrush(accent)
            painter.drawRoundedRect(QRectF(x, centre - track_h / 2, w * value / 100, track_h),
                                    track_h / 2, track_h / 2)
            knob = max(12.0, h)
            knob_x = x + max(0, min(w - knob, w * value / 100 - knob / 2))
            painter.drawEllipse(QRectF(knob_x, centre - knob / 2, knob, knob))
        elif kind == "Divider":
            painter.fillRect(rect, bg)
        elif kind == "Progress":
            value = max(0, min(100, int(component.get("value", 50))))
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            painter.drawRoundedRect(rect, h / 2, h / 2)
            painter.setBrush(_qcolor(component.get("color"), "#0B57D0"))
            painter.drawRoundedRect(QRectF(x, y, w * value / 100, h), h / 2, h / 2)
        elif kind == "Image":
            # Mirror ui_image() in the generated C: two colours and a pattern.
            # Keeping both paths structurally identical is what stops the
            # designer preview and the device frame from drifting apart.
            from_colour = _qcolor(component.get("bg"), "#EEF2F7")
            to_colour = _qcolor(component.get("color"), "#8A95AD")
            style = str(component.get("image_style") or "fade").lower()
            radius = min(h / 2, float(component.get("radius", 12)))
            path = QPainterPath()
            path.addRoundedRect(rect, radius, radius)
            painter.save()
            painter.setClipPath(path)
            if style == "stripes":
                band = 16.0
                index = 0
                offset = -h
                while offset < w + h:
                    shade = QColor(from_colour) if index % 2 == 0 else QColor(to_colour)
                    painter.setBrush(shade)
                    painter.setPen(Qt.PenStyle.NoPen)
                    painter.drawPolygon(QPolygonF([
                        QPointF(x + offset, y + h),
                        QPointF(x + offset + band, y + h),
                        QPointF(x + offset + band + h, y),
                        QPointF(x + offset + h, y),
                    ]))
                    offset += band
                    index += 1
            elif style == "dots":
                painter.fillRect(rect, from_colour)
                painter.setPen(Qt.PenStyle.NoPen)
                painter.setBrush(to_colour)
                step = 16.0
                dot = 6.0
                gy = 0.0
                while gy < h:
                    gx = 0.0
                    while gx < w:
                        painter.drawEllipse(QRectF(x + gx, y + gy, dot, dot))
                        gx += step
                    gy += step
            else:
                # Fade: Qt has a real gradient, so use it rather than faking
                # bands the way the C has to.
                gradient = QLinearGradient(
                    QPointF(x, y) if style == "vertical" else QPointF(x, y),
                    QPointF(x, y + h) if style == "vertical" else QPointF(x + w, y))
                gradient.setColorAt(0.0, from_colour)
                gradient.setColorAt(1.0, to_colour)
                painter.fillRect(rect, gradient)
            painter.restore()
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.setPen(QPen(QColor(0, 0, 0, 28), 1))
            painter.drawRoundedRect(rect, radius, radius)
        elif kind == "CartButton":
            # Same construction as the C: pill, cart glyph, count badge.
            fg = _qcolor(component.get("fg"), "#FFFFFF")
            radius = min(h / 2, float(component.get("radius", 22)))
            labelled = str(component.get("layout") or "compact").lower() == "labelled"
            glyph_w = max(18.0, min(h - 8, 28.0))
            glyph_x = x + max(6.0, (w - glyph_w) / 2) if not labelled else x + 10
            glyph_y = y + (h - glyph_w) / 2
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(bg)
            painter.drawRoundedRect(rect, radius, radius)
            body_h = max(10.0, glyph_w - 8)
            body_y = glyph_y + 6
            painter.setBrush(fg)
            painter.drawRoundedRect(QRectF(glyph_x, body_y, glyph_w - 4, body_h), 2, 2)
            painter.setBrush(bg)
            painter.drawRoundedRect(QRectF(glyph_x + 2, body_y + 3,
                                           max(1.0, glyph_w - 8), max(1.0, body_h - 6)), 1, 1)
            painter.setBrush(fg)
            painter.drawRect(QRectF(glyph_x + 6, glyph_y, 2, max(2.0, 7.0)))
            if labelled and component.get("text"):
                self._paint_text_raw(
                    painter, QRectF(glyph_x + glyph_w + 6, y, max(1.0, w - glyph_w - 12), h),
                    str(component.get("text")), fg, int(component.get("font_size", 13)), False)
            count = max(0, min(99, int(component.get("value", 0) or 0)))
            if count > 0:
                badge = max(14.0, min(20.0, h / 2))
                badge_x = x + w - badge - 4
                badge_y = y + 4
                painter.setBrush(QColor("#E5484D"))
                painter.setPen(Qt.PenStyle.NoPen)
                painter.drawEllipse(QRectF(badge_x, badge_y, badge, badge))
                self._paint_text_raw(painter, QRectF(badge_x, badge_y, badge, badge),
                                     str(count), QColor("#FFFFFF"), max(9, int(badge / 2)), True, "center")
        elif kind == "Spacer":
            painter.setPen(QPen(QColor(120, 140, 170, 80), 1, Qt.PenStyle.DashLine))
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.drawRect(rect)

    def paintEvent(self, event) -> None:
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.Antialiasing, True)
        painter.scale(self.zoom, self.zoom)
        width = int(self.screen.get("width", 360))
        height = int(self.screen.get("height", 780))
        painter.fillRect(QRectF(0, 0, width, height), _qcolor(self.screen.get("background"), "#F8FAFD"))
        if self.show_grid:
            painter.setPen(QPen(QColor(95, 114, 145, 34), 0.6))
            for gx in range(0, width + 1, 8):
                painter.drawLine(gx, 0, gx, height)
            for gy in range(0, height + 1, 8):
                painter.drawLine(0, gy, width, gy)
        for component in self.screen.get("components", []):
            self._paint_component(painter, component)
        if not self.screen.get("components"):
            painter.setPen(QColor(120, 138, 166, 180))
            font = self._text_font(16, False)
            painter.setFont(font)
            painter.drawText(QRectF(24, height / 2 - 24, width - 48, 48),
                             Qt.AlignmentFlag.AlignCenter, "Kéo thành phần vào màn hình")
        selected = self._selected_component()
        if selected is not None:
            rect = QRectF(float(selected.get("x", 0)), float(selected.get("y", 0)),
                          float(selected.get("w", 1)), float(selected.get("h", 1)))
            painter.setPen(QPen(QColor("#7C9CFF"), 1.4, Qt.PenStyle.SolidLine))
            painter.setBrush(Qt.BrushStyle.NoBrush)
            painter.drawRect(rect)
            handle = self._handle_rect(selected)
            painter.setPen(QPen(QColor("#7C9CFF"), 1.2))
            painter.setBrush(QColor("#FFFFFF"))
            painter.drawRect(handle)
            selected_name = str(selected.get("name", ""))
            label = f"{selected_name}  {int(selected.get('w', 0))}×{int(selected.get('h', 0))}"
            painter.setFont(QFont(self.font().family(), 8))
            metrics = QFontMetrics(painter.font())
            badge = QRectF(rect.left(), max(0, rect.top() - 18), metrics.horizontalAdvance(label) + 10, 16)
            painter.setPen(Qt.PenStyle.NoPen)
            painter.setBrush(QColor(38, 51, 74, 230))
            painter.drawRoundedRect(badge, 3, 3)
            painter.setPen(QColor("#DDE6FF"))
            painter.drawText(badge.adjusted(5, 0, -3, 0), Qt.AlignmentFlag.AlignVCenter, label)
        for direction, position in self._guides:
            painter.setPen(QPen(QColor("#4FD1C5"), 1, Qt.PenStyle.DashLine))
            if direction == "v":
                painter.drawLine(position, 0, position, height)
            else:
                painter.drawLine(0, position, width, position)
        painter.end()
