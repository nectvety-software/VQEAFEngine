"""Kéo-thả UI Designer cho dự án QEAPP.

Màn hình thiết kế dùng toạ độ logic (mặc định 360×780) và xuất ra
design/ui.json + src/ui_design.c/h. Khi tỉ lệ màn hình khác tỉ lệ canvas
runtime 720×1560, model thu phóng đồng nhất và căn giữa.
"""
from __future__ import annotations

import copy
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from PySide6.QtCore import QRectF, QSize, Qt, QTimer, Signal
from PySide6.QtGui import QColor, QPainter, QPen, QPixmap
from PySide6.QtWidgets import (
    QCheckBox,
    QComboBox,
    QDialog,
    QGridLayout,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QPushButton,
    QScrollArea,
    QSizePolicy,
    QSpinBox,
    QSplitter,
    QToolButton,
    QVBoxLayout,
    QWidget,
)

from .custom_dialog import ConfirmDialog, NoticeDialog, TextInputDialog
from .icons import icon
from .ui_design_model import (
    BLOCKS,
    COMPONENT_TYPES,
    DEFAULT_HEIGHT,
    DEFAULT_WIDTH,
    DESIGN_RELATIVE,
    DEVICE_PRESETS,
    MOBILE_COMPONENT_TYPES,
    SCREEN_MAX_HEIGHT,
    SCREEN_MAX_WIDTH,
    SCREEN_MIN_HEIGHT,
    SCREEN_MIN_WIDTH,
    active_screen,
    apply_button_size,
    apply_font_to_manifest,
    block_order,
    build_block,
    clamp_component,
    clone_screen,
    design_font,
    insert_block,
    load_design,
    new_component,
    normalise_design,
    ratio_label,
    resize_screen,
    save_design,
    screen_by_name,
    screen_preset_for,
    screen_transform,
    unique_component_name,
    write_export,
)
from .ui_design_tokens import (
    BUTTON_SIZE_ORDER,
    DEFAULT_PALETTE,
    PALETTE_ORDER,
    PALETTES,
    apply_palette as palette_apply,
    button_metrics,
    palette as palette_colours,
)
from .ui_designer_canvas import ColorButton, DesignCanvas, PaletteItem



def _font_choices() -> tuple[tuple[str, str], ...]:
    """(id, label) pairs from the bundled catalog, defaulting to the fallback."""
    try:
        from font_manager import font_catalog, font_labels
    except ImportError:
        return (("google-sans-flex", "Google Sans Flex"),)
    labels = font_labels()
    return tuple((family["id"], labels.get(family["id"], family["label"])) for family in font_catalog())


class DesignerScrollArea(QScrollArea):
    """ScrollArea phát tín hiệu sau khi viewport đổi kích thước."""

    resized = Signal()

    def resizeEvent(self, event) -> None:
        super().resizeEvent(event)
        self.resized.emit()


def _tool_button(
    icon_name: str,
    tooltip: str,
    slot: Callable[[], None],
    *,
    checkable: bool = False,
    text: str = "",
) -> QToolButton:
    button = QToolButton()
    button.setIcon(icon(icon_name, "#B9C4D6", "#FFFFFF"))
    button.setIconSize(QSize(15, 15))
    button.setToolTip(tooltip)
    button.setAutoRaise(True)
    button.setCheckable(checkable)
    if text:
        button.setText(text)
        button.setToolButtonStyle(Qt.ToolButtonStyle.ToolButtonTextBesideIcon)
    else:
        button.setFixedSize(28, 28)
    button.clicked.connect(lambda _checked=False: slot())
    return button


def _separator() -> QWidget:
    line = QWidget()
    line.setFixedWidth(1)
    line.setFixedHeight(20)
    line.setStyleSheet("background:#2A3445;")
    return line


class RuntimePreview(QWidget):
    """Mô phỏng canvas runtime 720×1560 với letterbox đúng tỉ lệ."""

    def __init__(self, screen: dict[str, Any], parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.screen = copy.deepcopy(screen)
        self.setObjectName("DesignerRuntimePreview")
        self.setFixedSize(300, 650)
        self._pixmap = self._render_screen()

    def _render_screen(self) -> QPixmap:
        width = max(1, int(self.screen.get("width", DEFAULT_WIDTH)))
        height = max(1, int(self.screen.get("height", DEFAULT_HEIGHT)))
        canvas = DesignCanvas(self.screen, 1.0)
        canvas.set_grid(False)
        canvas.selected = ""
        canvas.resize(width, height)
        pixmap = QPixmap(width, height)
        pixmap.fill(Qt.GlobalColor.transparent)
        canvas.render(pixmap)
        return pixmap

    def paintEvent(self, event) -> None:
        del event
        painter = QPainter(self)
        painter.setRenderHint(QPainter.RenderHint.SmoothPixmapTransform, True)
        painter.fillRect(self.rect(), QColor("#05070B"))
        transform = screen_transform(self.screen)
        scale = min(self.width() / 720.0, self.height() / 1560.0)
        offset_x = (self.width() - 720 * scale) / 2.0
        offset_y = (self.height() - 1560 * scale) / 2.0
        target = QRectF(
            offset_x + transform["left"] * scale,
            offset_y + transform["top"] * scale,
            transform["width"] * scale,
            transform["height"] * scale,
        )
        painter.fillRect(target, QColor(str(self.screen.get("background") or "#FFFFFF")))
        painter.drawPixmap(target, self._pixmap, QRectF(self._pixmap.rect()))
        painter.setPen(QPen(QColor("#3A4A66"), 1))
        painter.drawRect(target.adjusted(0, 0, -1, -1))
        painter.end()


class RuntimePreviewDialog(QDialog):
    """Cửa sổ xem trước tĩnh, không thay đổi dữ liệu thiết kế."""

    def __init__(self, screen: dict[str, Any], parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.setObjectName("DesignerPreviewDialog")
        self.setWindowTitle("Xem ở khung runtime 720×1560")
        self.setModal(False)
        self.setAttribute(Qt.WidgetAttribute.WA_DeleteOnClose, True)
        self.setFixedSize(344, 754)
        layout = QVBoxLayout(self)
        layout.setContentsMargins(12, 12, 12, 12)
        layout.setSpacing(8)
        title = QLabel("KHUNG RUNTIME QEAPP")
        title.setObjectName("DesignerSection")
        layout.addWidget(title)
        info = QLabel(
            f"{screen.get('width', DEFAULT_WIDTH)}×{screen.get('height', DEFAULT_HEIGHT)}"
            f" · {ratio_label(int(screen.get('width', DEFAULT_WIDTH)), int(screen.get('height', DEFAULT_HEIGHT)))}"
            " · thu phóng đồng nhất, căn giữa"
        )
        info.setObjectName("DesignerMuted")
        info.setWordWrap(True)
        layout.addWidget(info)
        layout.addWidget(RuntimePreview(screen), 0, Qt.AlignmentFlag.AlignCenter)
        close_button = QPushButton("Đóng")
        close_button.clicked.connect(self.close)
        layout.addWidget(close_button, 0, Qt.AlignmentFlag.AlignRight)

class UIDesignerPanel(QWidget):
    """Trang thiết kế UI kéo-thả được nhúng vào editor QEAPP."""

    designSaved = Signal(str)

    def __init__(self, project_root: str | Path, project_name: str, parent: QWidget | None = None) -> None:
        super().__init__(parent)
        self.setObjectName("DesignerRoot")
        self.project_root = Path(project_root)
        self.project_name = project_name or "Ứng dụng"
        self.design_path = self.project_root / DESIGN_RELATIVE
        self.design: dict[str, Any] = load_design(self.design_path, self.project_name)
        self.design = normalise_design(self.design, self.project_name)
        self._has_saved_file = self.design_path.is_file()
        self._dirty = False
        self._updating = False
        self._fitting = False
        self._auto_fit = True
        self._selected = ""
        self._undo_stack: list[dict[str, Any]] = []
        self._redo_stack: list[dict[str, Any]] = []
        self._field_rows: dict[str, QWidget] = {}

        self._save_timer = QTimer(self)
        self._save_timer.setSingleShot(True)
        self._save_timer.setInterval(600)
        self._save_timer.timeout.connect(self._autosave)

        self._build_ui()
        self._wire_canvas()
        self._refresh_all(keep_selection=False)
        self.canvas.set_font(design_font(self.design))
        self._refresh_history_buttons()
        QTimer.singleShot(0, self._fit_canvas)

    def showEvent(self, event) -> None:
        super().showEvent(event)
        if self._auto_fit:
            QTimer.singleShot(0, self._fit_canvas)

    # ------------------------------------------------------------------ UI
    def _build_ui(self) -> None:
        root = QVBoxLayout(self)
        root.setContentsMargins(0, 0, 0, 0)
        root.setSpacing(0)
        root.addWidget(self._build_header())

        splitter = QSplitter(Qt.Orientation.Horizontal, self)
        splitter.setObjectName("DesignerSplitter")
        splitter.setChildrenCollapsible(False)
        splitter.setHandleWidth(1)
        splitter.addWidget(self._build_left_panel())
        splitter.addWidget(self._build_canvas_panel())
        splitter.addWidget(self._build_inspector())
        splitter.setSizes([250, 640, 340])
        splitter.setStretchFactor(0, 0)
        splitter.setStretchFactor(1, 1)
        splitter.setStretchFactor(2, 0)
        self.splitter = splitter
        root.addWidget(splitter, 1)

    def _build_header(self) -> QWidget:
        header = QWidget()
        header.setObjectName("DesignerHeader")
        layout = QHBoxLayout(header)
        layout.setContentsMargins(10, 6, 10, 6)
        layout.setSpacing(6)

        title = QLabel("UI DESIGNER")
        title.setObjectName("DesignerTitle")
        layout.addWidget(title)
        layout.addWidget(_separator())

        layout.addWidget(QLabel("Màn hình"))
        self.screen_combo = QComboBox()
        self.screen_combo.setObjectName("DesignerScreenCombo")
        self.screen_combo.setMinimumWidth(150)
        self.screen_combo.setToolTip("Chọn màn hình đang thiết kế")
        self.screen_combo.currentIndexChanged.connect(self._on_screen_combo)
        layout.addWidget(self.screen_combo)

        layout.addWidget(_tool_button("fa5s.plus", "Thêm màn hình (sao chép bố cục hiện tại)", self._add_screen))
        layout.addWidget(_tool_button("fa5s.copy", "Nhân bản màn hình hiện tại", self._duplicate_screen))
        layout.addWidget(_tool_button("fa5s.pen", "Đổi tên màn hình", self._rename_screen))
        layout.addWidget(_tool_button("fa5s.trash-alt", "Xoá màn hình hiện tại", self._delete_screen))
        layout.addWidget(_separator())

        layout.addWidget(QLabel("Font"))
        self.font_combo = QComboBox()
        self.font_combo.setObjectName("DesignerFontCombo")
        self.font_combo.setMinimumWidth(150)
        self.font_combo.setToolTip(
            "Font của ứng dụng. Ghi vào design/ui.json và manifest.json (trường font), "
            "được biên dịch thành VQEAF_DESIGN_FONT trong src/ui_design.h."
        )
        for font_id, label in _font_choices():
            self.font_combo.addItem(label, font_id)
        self.font_combo.currentIndexChanged.connect(self._on_font_combo)
        layout.addWidget(self.font_combo)

        layout.addStretch(1)

        self.undo_button = _tool_button("fa5s.undo", "Hoàn tác (Ctrl+Z)", self._undo)
        self.redo_button = _tool_button("fa5s.redo", "Làm lại (Ctrl+Y)", self._redo)
        layout.addWidget(self.undo_button)
        layout.addWidget(self.redo_button)
        layout.addWidget(_separator())
        layout.addWidget(_tool_button("fa5s.magic", "Tạo bố cục mẫu giao diện di động",
                                      self._insert_mobile_sample))
        self.save_button = _tool_button("fa5s.save", "Lưu thiết kế và sinh mã C", self._save_clicked, text="Lưu & sinh C")
        self.save_button.setObjectName("DesignerSaveButton")
        layout.addWidget(self.save_button)
        self.status_label = QLabel("Sẵn sàng")
        self.status_label.setObjectName("DesignerStatus")
        self.status_label.setMinimumWidth(130)
        self.status_label.setAlignment(Qt.AlignmentFlag.AlignRight | Qt.AlignmentFlag.AlignVCenter)
        layout.addWidget(self.status_label)
        return header

    def _build_left_panel(self) -> QWidget:
        panel = QWidget()
        panel.setObjectName("DesignerPanel")
        panel.setMinimumWidth(250)
        panel.setMaximumWidth(310)
        layout = QVBoxLayout(panel)
        layout.setContentsMargins(8, 8, 8, 8)
        layout.setSpacing(6)

        heading = QLabel("THÀNH PHẦN")
        heading.setObjectName("DesignerSection")
        layout.addWidget(heading)

        palette_scroll = QScrollArea()
        palette_scroll.setObjectName("DesignerPaletteScroll")
        palette_scroll.setWidgetResizable(True)
        palette_scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        palette_scroll.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        palette_scroll.setMinimumHeight(350)
        palette_content = QWidget()
        palette_content.setObjectName("DesignerPaletteContent")
        palette_layout = QGridLayout(palette_content)
        palette_layout.setContentsMargins(0, 0, 0, 0)
        palette_layout.setSpacing(3)
        row = 0
        groups = (
            ("DI ĐỘNG", MOBILE_COMPONENT_TYPES),
            ("CƠ BẢN", tuple(kind for kind in COMPONENT_TYPES if kind not in MOBILE_COMPONENT_TYPES)),
        )
        for caption, kinds in groups:
            group_label = QLabel(caption)
            group_label.setObjectName("DesignerPaletteGroup")
            palette_layout.addWidget(group_label, row, 0, 1, 2)
            row += 1
            column = 0
            for kind in kinds:
                item = PaletteItem(kind)
                item.setFixedHeight(23)
                item.setSizePolicy(QSizePolicy.Policy.Expanding, QSizePolicy.Policy.Fixed)
                palette_layout.addWidget(item, row, column)
                column += 1
                if column == 2:
                    column = 0
                    row += 1
            if column:
                row += 1
        palette_layout.setRowStretch(row, 1)
        palette_scroll.setWidget(palette_content)
        layout.addWidget(palette_scroll, 0)

        blocks_heading = QLabel("THƯ VIỆN KHỐI")
        blocks_heading.setObjectName("DesignerSection")
        layout.addWidget(blocks_heading)

        self.block_list = QListWidget()
        self.block_list.setObjectName("DesignerBlockList")
        self.block_list.setFixedHeight(132)
        self.block_list.setAlternatingRowColors(False)
        for block_id in block_order():
            spec = BLOCKS[block_id]
            item = QListWidgetItem(spec["label"])
            item.setIcon(icon(str(spec["icon"])))
            # The summary doubles as the tooltip: the list is too narrow to
            # show it inline, and a block is only worth inserting if the
            # designer knows what it expands to.
            item.setToolTip("%s\n%s" % (spec["summary"],
                                        "%d thành phần" % len(build_block(block_id))))
            item.setData(Qt.ItemDataRole.UserRole, block_id)
            self.block_list.addItem(item)
        self.block_list.itemDoubleClicked.connect(
            lambda _item: self._insert_selected_block())
        layout.addWidget(self.block_list, 0)

        insert_block_button = QPushButton("Chèn khối vào màn hình")
        insert_block_button.setObjectName("DesignerInsertBlock")
        insert_block_button.clicked.connect(self._insert_selected_block)
        layout.addWidget(insert_block_button, 0)

        hint = QLabel("Kéo thành phần vào màn hình.\nGiữ Shift khi kéo cạnh để giữ tỉ lệ.")
        hint.setObjectName("DesignerHint")
        hint.setWordWrap(True)
        layout.addWidget(hint)

        heading_layers = QLabel("LỚP")
        heading_layers.setObjectName("DesignerSection")
        layout.addWidget(heading_layers)
        self.layers = QListWidget()
        self.layers.setObjectName("DesignerLayers")
        self.layers.setMinimumHeight(112)
        self.layers.setHorizontalScrollBarPolicy(Qt.ScrollBarPolicy.ScrollBarAlwaysOff)
        self.layers.setToolTip("Chọn lớp để chỉnh thuộc tính")
        self.layers.currentItemChanged.connect(self._on_layer_selected)
        layout.addWidget(self.layers, 1)

        self.layer_meta = QLabel("0 thành phần")
        self.layer_meta.setObjectName("DesignerMuted")
        layout.addWidget(self.layer_meta)
        return panel

    def _build_canvas_panel(self) -> QWidget:
        panel = QWidget()
        panel.setObjectName("DesignerCanvasPanel")
        layout = QVBoxLayout(panel)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(0)
        layout.addWidget(self._build_device_bar())

        self.scroll = DesignerScrollArea()
        self.scroll.setObjectName("DesignerScroll")
        self.scroll.setWidgetResizable(True)
        self.scroll.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        self.scroll.resized.connect(self._on_scroll_resized)

        self.surface = QWidget()
        self.surface.setObjectName("DesignerSurface")
        surface_layout = QVBoxLayout(self.surface)
        surface_layout.setContentsMargins(34, 28, 34, 28)
        surface_layout.setSpacing(0)
        surface_layout.addStretch(1)
        row = QHBoxLayout()
        row.setSpacing(0)
        row.addStretch(1)
        self.canvas = DesignCanvas(active_screen(self.design), 1.0)
        self.canvas.setObjectName("DesignCanvas")
        row.addWidget(self.canvas, 0, Qt.AlignmentFlag.AlignCenter)
        row.addStretch(1)
        surface_layout.addLayout(row)
        surface_layout.addStretch(1)
        self.scroll.setWidget(self.surface)
        layout.addWidget(self.scroll, 1)
        return panel

    def _build_device_bar(self) -> QWidget:
        bar = QWidget()
        bar.setObjectName("DesignerDeviceBar")
        layout = QHBoxLayout(bar)
        layout.setContentsMargins(8, 5, 8, 5)
        layout.setSpacing(5)

        layout.addWidget(QLabel("Thiết bị"))
        self.preset_combo = QComboBox()
        self.preset_combo.setObjectName("DesignerPresetCombo")
        self.preset_combo.setMinimumWidth(172)
        self.preset_combo.setToolTip("Tỉ lệ màn hình. Bố cục được co giãn theo tỉ lệ nếu bật tùy chọn.")
        for preset in DEVICE_PRESETS:
            self.preset_combo.addItem(str(preset["label"]), str(preset["key"]))
        self.preset_combo.addItem("Tùy chỉnh…", "custom")
        self.preset_combo.currentIndexChanged.connect(self._on_preset_changed)
        layout.addWidget(self.preset_combo)

        self.width_spin = QSpinBox()
        self.width_spin.setRange(SCREEN_MIN_WIDTH, SCREEN_MAX_WIDTH)
        self.width_spin.setSuffix(" px")
        self.width_spin.setFixedWidth(84)
        self.width_spin.setToolTip("Chiều rộng màn hình logic")
        self.width_spin.editingFinished.connect(self._on_size_spins)
        layout.addWidget(self.width_spin)
        layout.addWidget(QLabel("×"))
        self.height_spin = QSpinBox()
        self.height_spin.setRange(SCREEN_MIN_HEIGHT, SCREEN_MAX_HEIGHT)
        self.height_spin.setSuffix(" px")
        self.height_spin.setFixedWidth(88)
        self.height_spin.setToolTip("Chiều cao màn hình logic")
        self.height_spin.editingFinished.connect(self._on_size_spins)
        layout.addWidget(self.height_spin)
        layout.addWidget(_tool_button("fa5s.sync-alt", "Xoay ngang/dọc (đổi chỗ rộng × cao)", self._rotate_screen))
        self.ratio_label = QLabel("")
        self.ratio_label.setObjectName("DesignerMuted")
        self.ratio_label.setMinimumWidth(58)
        layout.addWidget(self.ratio_label)
        layout.addStretch(1)

        self.grid_button = _tool_button("fa5s.th", "Bật/tắt lưới 8 px", self._toggle_grid, checkable=True)
        self.grid_button.setChecked(True)
        layout.addWidget(self.grid_button)
        layout.addWidget(_separator())
        layout.addWidget(_tool_button("fa5s.search-minus", "Thu nhỏ canvas", lambda: self._zoom_by(0.9)))
        self.zoom_label = QLabel("100%")
        self.zoom_label.setObjectName("DesignerZoomLabel")
        self.zoom_label.setAlignment(Qt.AlignmentFlag.AlignCenter)
        self.zoom_label.setFixedWidth(46)
        layout.addWidget(self.zoom_label)
        layout.addWidget(_tool_button("fa5s.search-plus", "Phóng to canvas", lambda: self._zoom_by(1.1)))
        layout.addWidget(_tool_button("fa5s.expand", "Vừa khung", self._fit_canvas))
        layout.addWidget(_tool_button("fa5s.mobile-alt", "Xem ở khung runtime 720×1560", self._show_runtime_preview))
        return bar

    def _build_inspector(self) -> QWidget:
        scroll = QScrollArea()
        scroll.setObjectName("DesignerInspectorScroll")
        scroll.setWidgetResizable(True)
        scroll.setFrameShape(QScrollArea.Shape.NoFrame)
        scroll.setMinimumWidth(320)
        scroll.setMaximumWidth(390)
        body = QWidget()
        body.setObjectName("DesignerInspector")
        layout = QVBoxLayout(body)
        layout.setContentsMargins(10, 9, 10, 12)
        layout.setSpacing(7)

        self.inspector_title = QLabel("Màn hình")
        self.inspector_title.setObjectName("DesignerInspectorTitle")
        layout.addWidget(self.inspector_title)
        self.inspector_subtitle = QLabel("")
        self.inspector_subtitle.setObjectName("DesignerMuted")
        self.inspector_subtitle.setWordWrap(True)
        layout.addWidget(self.inspector_subtitle)

        self._add_section(layout, "MÀN HÌNH")
        self.screen_name_edit = QLineEdit()
        self.screen_name_edit.setPlaceholderText("Tên màn hình")
        self.screen_name_edit.editingFinished.connect(self._on_screen_renamed)
        layout.addWidget(self._labeled_row("Tên", self.screen_name_edit))
        self.screen_title_edit = QLineEdit()
        self.screen_title_edit.setPlaceholderText("Tiêu đề hiển thị")
        self.screen_title_edit.editingFinished.connect(self._on_screen_title_changed)
        layout.addWidget(self._labeled_row("Tiêu đề", self.screen_title_edit))
        self.screen_bg = ColorButton("#F8FAFD")
        self.screen_bg.colorChanged.connect(self._on_screen_background)
        layout.addWidget(self._labeled_row("Nền", self.screen_bg))

        # Palette presets: pixel-measured backgrounds and accents. Applying one
        # repaints every component that already owns a colour field, so a
        # screen can be rethemed without touching it component by component.
        self.palette_combo = QComboBox()
        for palette_key, palette_label in ((key, PALETTES[key]["label"]) for key in PALETTE_ORDER):
            self.palette_combo.addItem(palette_label, palette_key)
        self.palette_combo.setToolTip(
            "Bảng màu lấy số đo từ bộ ảnh tham chiếu. Áp dụng sẽ đổi nền màn hình "
            "và tô lại mọi thành phần đang có trường màu."
        )
        self.palette_combo.activated.connect(
            lambda _index: self._apply_palette(self.palette_combo.currentData()))
        layout.addWidget(self._labeled_row("Bảng màu", self.palette_combo))

        self.screen_info = QLabel("")
        self.screen_info.setObjectName("DesignerMuted")
        self.screen_info.setWordWrap(True)
        layout.addWidget(self.screen_info)
        self.scale_layout_check = QCheckBox("Co giãn bố cục khi đổi tỉ lệ")
        self.scale_layout_check.setChecked(True)
        self.scale_layout_check.setToolTip("Bật: thành phần co giãn theo tỉ lệ mới. Tắt: giữ kích thước tuyệt đối.")
        layout.addWidget(self.scale_layout_check)

        self._add_section(layout, "THÀNH PHẦN")
        self.no_selection_label = QLabel("Chọn một thành phần trên canvas hoặc trong danh sách lớp.")
        self.no_selection_label.setObjectName("DesignerHint")
        self.no_selection_label.setWordWrap(True)
        layout.addWidget(self.no_selection_label)

        self.component_box = QWidget()
        self.component_box.setObjectName("DesignerComponentBox")
        component_layout = QVBoxLayout(self.component_box)
        component_layout.setContentsMargins(0, 0, 0, 0)
        component_layout.setSpacing(6)

        self.component_type_label = QLabel("")
        self.component_type_label.setObjectName("DesignerTypeBadge")
        component_layout.addWidget(self.component_type_label)
        self.name_edit = QLineEdit()
        self.name_edit.editingFinished.connect(self._on_component_renamed)
        component_layout.addWidget(self._labeled_row("Tên", self.name_edit))
        self.visible_check = QCheckBox("Hiển thị")
        self.visible_check.toggled.connect(lambda value: self._update_component("visible", bool(value)))
        component_layout.addWidget(self.visible_check)

        # Size ladder for buttons. A rung drives height, radius and label size
        # together so every "lg" button in a design is identical; "custom"
        # keeps hand-dragged geometry and is what older designs load as.
        self.size_combo = QComboBox()
        for size_key in BUTTON_SIZE_ORDER:
            metrics = button_metrics(size_key)
            self.size_combo.addItem(
                f"{size_key.upper()} · {metrics['h']} px", size_key)
        self.size_combo.addItem("Tự do", "custom")
        self.size_combo.currentIndexChanged.connect(
            lambda _index: self._on_button_size_changed(self.size_combo.currentData()))
        self._field_rows["size"] = self._labeled_row("Cỡ nút", self.size_combo)
        component_layout.addWidget(self._field_rows["size"])

        # A thumbnail is synthesised from two colours plus a pattern, because
        # the native ABI has no image decoder.
        self.image_style_combo = QComboBox()
        for style_key, style_label in (("fade", "Chuyển sắc ngang"),
                                       ("vertical", "Chuyển sắc dọc"),
                                       ("stripes", "Sọc chéo"),
                                       ("dots", "Chấm lưới")):
            self.image_style_combo.addItem(style_label, style_key)
        self.image_style_combo.currentIndexChanged.connect(
            lambda _index: self._update_component("image_style", self.image_style_combo.currentData()))
        self._field_rows["image_style"] = self._labeled_row("Kiểu ảnh", self.image_style_combo)
        component_layout.addWidget(self._field_rows["image_style"])

        self.layout_combo = QComboBox()
        self.layout_combo.addItem("Chỉ biểu tượng", "compact")
        self.layout_combo.addItem("Kèm nhãn", "labelled")
        self.layout_combo.currentIndexChanged.connect(
            lambda _index: self._update_component("layout", self.layout_combo.currentData()))
        self._field_rows["layout"] = self._labeled_row("Bố cục", self.layout_combo)
        component_layout.addWidget(self._field_rows["layout"])

        geometry = QWidget()
        geometry_layout = QGridLayout(geometry)
        geometry_layout.setContentsMargins(0, 0, 0, 0)
        geometry_layout.setHorizontalSpacing(5)
        geometry_layout.setVerticalSpacing(4)
        self.x_spin = self._geometry_spin("x", 0, SCREEN_MAX_WIDTH)
        self.y_spin = self._geometry_spin("y", 0, SCREEN_MAX_HEIGHT)
        self.w_spin = self._geometry_spin("w", 8, SCREEN_MAX_WIDTH)
        self.h_spin = self._geometry_spin("h", 2, SCREEN_MAX_HEIGHT)
        geometry_layout.addWidget(QLabel("X"), 0, 0)
        geometry_layout.addWidget(self.x_spin, 0, 1)
        geometry_layout.addWidget(QLabel("Y"), 0, 2)
        geometry_layout.addWidget(self.y_spin, 0, 3)
        geometry_layout.addWidget(QLabel("W"), 1, 0)
        geometry_layout.addWidget(self.w_spin, 1, 1)
        geometry_layout.addWidget(QLabel("H"), 1, 2)
        geometry_layout.addWidget(self.h_spin, 1, 3)
        component_layout.addWidget(self._labeled_row("Kích thước", geometry))

        self._add_text_field(component_layout, "text", "Nội dung", "text")
        self._add_text_field(component_layout, "subtitle", "Phụ đề", "subtitle")
        self._add_color_field(component_layout, "bg", "Nền", "bg")
        self._add_color_field(component_layout, "fg", "Chữ", "fg")
        self._add_color_field(component_layout, "color", "Màu nhấn", "color")
        self._add_text_field(component_layout, "badge", "Biểu tượng", "badge")
        self._add_text_field(component_layout, "items", "Icon (a|b|c)", "items")
        self._badge_color = ColorButton("#007AFF")
        self._field_rows["badge_color"] = self._labeled_row("Màu icon", self._badge_color)
        component_layout.addWidget(self._field_rows["badge_color"])
        self._badge_color.colorChanged.connect(lambda value: self._update_component("badge_color", value))

        self.font_size_spin = QSpinBox()
        self.font_size_spin.setRange(8, 96)
        self.font_size_spin.setSuffix(" px")
        self.font_size_spin.valueChanged.connect(lambda value: self._update_component("font_size", int(value)))
        self._field_rows["font_size"] = self._labeled_row("Cỡ chữ", self.font_size_spin)
        component_layout.addWidget(self._field_rows["font_size"])
        self.bold_check = QCheckBox("In đậm")
        self.bold_check.toggled.connect(lambda value: self._update_component("bold", bool(value)))
        self._field_rows["bold"] = self.bold_check
        component_layout.addWidget(self.bold_check)
        self.align_combo = QComboBox()
        self.align_combo.addItem("Trái", "left")
        self.align_combo.addItem("Giữa", "center")
        self.align_combo.addItem("Phải", "right")
        self.align_combo.currentIndexChanged.connect(lambda _index: self._update_component("align", self.align_combo.currentData()))
        self._field_rows["align"] = self._labeled_row("Căn chữ", self.align_combo)
        component_layout.addWidget(self._field_rows["align"])
        self.checked_check = QCheckBox("Đang chọn")
        self.checked_check.toggled.connect(lambda value: self._update_component("checked", bool(value)))
        self._field_rows["checked"] = self.checked_check
        component_layout.addWidget(self.checked_check)
        self.filled_check = QCheckBox("Nền đặc")
        self.filled_check.toggled.connect(lambda value: self._update_component("filled", bool(value)))
        self._field_rows["filled"] = self.filled_check
        component_layout.addWidget(self.filled_check)
        self.toggle_check = QCheckBox("Có công tắc")
        self.toggle_check.toggled.connect(lambda value: self._update_component("toggle", bool(value)))
        self._field_rows["toggle"] = self.toggle_check
        component_layout.addWidget(self.toggle_check)
        self.chevron_check = QCheckBox("Mũi tên chuyển trang")
        self.chevron_check.toggled.connect(lambda value: self._update_component("chevron", bool(value)))
        self._field_rows["chevron"] = self.chevron_check
        component_layout.addWidget(self.chevron_check)
        self.divider_check = QCheckBox("Đường chia")
        self.divider_check.toggled.connect(lambda value: self._update_component("divider", bool(value)))
        self._field_rows["divider"] = self.divider_check
        component_layout.addWidget(self.divider_check)
        # Status bar glyphs, mirroring `status_bar()` in the OS launcher. The
        # old `island` toggle drew a Dynamic Island, which the device has no
        # concept of; these three are what the ROM actually varies.
        self.wifi_check = QCheckBox("Wi-Fi")
        self.wifi_check.toggled.connect(lambda value: self._update_component("wifi", bool(value)))
        self._field_rows["wifi"] = self.wifi_check
        component_layout.addWidget(self.wifi_check)
        self.charging_check = QCheckBox("Đang sạc")
        self.charging_check.toggled.connect(lambda value: self._update_component("charging", bool(value)))
        self._field_rows["charging"] = self.charging_check
        component_layout.addWidget(self.charging_check)
        self.signals_spin = QSpinBox()
        self.signals_spin.setRange(0, 4)
        self.signals_spin.setSuffix(" vạch")
        self.signals_spin.valueChanged.connect(lambda value: self._update_component("signals", int(value)))
        self._field_rows["signals"] = self._labeled_row("Sóng", self.signals_spin)
        component_layout.addWidget(self._field_rows["signals"])
        self.value_spin = QSpinBox()
        self.value_spin.setRange(0, 100)
        self.value_spin.setSuffix(" %")
        self.value_spin.valueChanged.connect(lambda value: self._update_component("value", int(value)))
        self._field_rows["value"] = self._labeled_row("Giá trị", self.value_spin)
        component_layout.addWidget(self._field_rows["value"])
        self.radius_spin = QSpinBox()
        self.radius_spin.setRange(0, 80)
        self.radius_spin.setSuffix(" px")
        self.radius_spin.valueChanged.connect(lambda value: self._update_component("radius", int(value)))
        self._field_rows["radius"] = self._labeled_row("Bo góc", self.radius_spin)
        component_layout.addWidget(self._field_rows["radius"])
        self.elevation_spin = QSpinBox()
        self.elevation_spin.setRange(0, 3)
        self.elevation_spin.valueChanged.connect(lambda value: self._update_component("elevation", int(value)))
        self._field_rows["elevation"] = self._labeled_row("Độ nổi", self.elevation_spin)
        component_layout.addWidget(self._field_rows["elevation"])

        actions = QHBoxLayout()
        actions.setSpacing(6)
        duplicate = QPushButton("Nhân bản")
        duplicate.setIcon(icon("fa5s.copy", "#C7D0E0"))
        duplicate.clicked.connect(self._duplicate_component)
        delete = QPushButton("Xoá")
        delete.setIcon(icon("fa5s.trash-alt", "#FCA5A5"))
        delete.setObjectName("DesignerDeleteButton")
        delete.clicked.connect(self._delete_component)
        actions.addWidget(duplicate, 1)
        actions.addWidget(delete, 1)
        component_layout.addLayout(actions)
        layout.addWidget(self.component_box)
        layout.addStretch(1)
        scroll.setWidget(body)
        return scroll

    def _add_section(self, layout: QVBoxLayout, text: str) -> None:
        heading = QLabel(text)
        heading.setObjectName("DesignerSection")
        layout.addWidget(heading)

    def _labeled_row(self, text: str, widget: QWidget) -> QWidget:
        row = QWidget()
        row.setObjectName("DesignerFieldRow")
        box = QHBoxLayout(row)
        box.setContentsMargins(0, 0, 0, 0)
        box.setSpacing(6)
        label = QLabel(text)
        label.setObjectName("DesignerFieldLabel")
        label.setFixedWidth(72)
        box.addWidget(label)
        box.addWidget(widget, 1)
        return row

    def _geometry_spin(self, key: str, minimum: int, maximum: int) -> QSpinBox:
        spin = QSpinBox()
        spin.setRange(minimum, maximum)
        spin.setFixedWidth(62)
        spin.setKeyboardTracking(False)
        spin.valueChanged.connect(lambda value: self._update_component(key, int(value)))
        return spin

    def _add_text_field(self, layout: QVBoxLayout, key: str, label: str, property_name: str) -> None:
        edit = QLineEdit()
        row = self._labeled_row(label, edit)
        self._field_rows[key] = row
        layout.addWidget(row)
        edit.editingFinished.connect(lambda: self._update_component(property_name, edit.text()))
        setattr(self, f"_{key}_edit", edit)

    def _add_color_field(self, layout: QVBoxLayout, key: str, label: str, property_name: str) -> None:
        button = ColorButton("#FFFFFF")
        row = self._labeled_row(label, button)
        self._field_rows[key] = row
        layout.addWidget(row)
        button.colorChanged.connect(lambda value: self._update_component(property_name, value))
        setattr(self, f"_{key}_color", button)

    # -------------------------------------------------------------- canvas
    def _wire_canvas(self) -> None:
        self.canvas.componentSelected.connect(self._on_component_selected)
        self.canvas.geometryLive.connect(self._on_geometry_live)
        self.canvas.geometryCommitted.connect(self._on_geometry_committed)
        self.canvas.componentDropped.connect(self._on_component_dropped)
        self.canvas.deleteRequested.connect(self._delete_component)
        self.canvas.duplicateRequested.connect(self._duplicate_component)
        self.canvas.zoomRequested.connect(self._on_zoom_requested)

    def _current_screen(self) -> dict[str, Any]:
        return active_screen(self.design)

    def _selected_component(self) -> dict[str, Any] | None:
        for component in self._current_screen().get("components", []):
            if component.get("name") == self._selected:
                return component
        return None

    def _refresh_all(self, *, keep_selection: bool = True) -> None:
        screen = self._current_screen()
        if not keep_selection:
            self._selected = ""
        if self._selected and not any(c.get("name") == self._selected for c in screen.get("components", [])):
            self._selected = ""
        self.canvas.set_screen(screen)
        self.canvas.set_selected(self._selected)
        self.canvas.set_grid(self.grid_button.isChecked())
        self._refresh_screen_combo()
        self._refresh_font_combo()
        self._refresh_layers()
        self._refresh_inspector()

    def _refresh_font_combo(self) -> None:
        if not hasattr(self, "font_combo"):
            return
        self._updating = True
        self.font_combo.blockSignals(True)
        target = design_font(self.design)
        index = self.font_combo.findData(target)
        if index >= 0:
            self.font_combo.setCurrentIndex(index)
        self.font_combo.blockSignals(False)
        self._updating = False

    def _on_font_combo(self, _index: int) -> None:
        if self._updating:
            return
        font_id = str(self.font_combo.currentData() or "")
        if not font_id or font_id == design_font(self.design):
            return
        before = self._snapshot_before()
        self.design["font"] = font_id
        self.canvas.set_font(font_id)
        self.canvas.update()
        self._record_before(before)
        apply_font_to_manifest(self.project_root, font_id)
        self.status_label.setToolTip(
            f"design/ui.json → font={font_id}\nmanifest.json → font={font_id}\n"
            "src/ui_design.h → #define VQEAF_DESIGN_FONT"
        )

    def _refresh_screen_combo(self) -> None:
        self._updating = True
        self.screen_combo.blockSignals(True)
        self.screen_combo.clear()
        for screen in self.design.get("screens", []):
            self.screen_combo.addItem(str(screen.get("name", "")), str(screen.get("name", "")))
        index = self.screen_combo.findData(str(self.design.get("active_screen") or ""))
        if index >= 0:
            self.screen_combo.setCurrentIndex(index)
        self.screen_combo.blockSignals(False)
        self._updating = False

    def _refresh_layers(self) -> None:
        self._updating = True
        self.layers.blockSignals(True)
        self.layers.clear()
        components = self._current_screen().get("components", [])
        for component in reversed(components):
            kind = str(component.get("type", ""))
            label = str(component.get("name") or kind)
            spec = COMPONENT_TYPES.get(kind, {})
            item = QListWidgetItem(icon(str(spec.get("icon", "fa5s.square")), "#8FA2BE"), label)
            item.setData(Qt.ItemDataRole.UserRole, str(component.get("name") or ""))
            item.setToolTip(f"{kind}: {label}")
            self.layers.addItem(item)
            if component.get("name") == self._selected:
                self.layers.setCurrentItem(item)
        self.layers.blockSignals(False)
        self.layer_meta.setText(f"{len(components)} thành phần · {len(self.design.get('screens', []))} màn hình")
        self._updating = False

    def _refresh_inspector(self) -> None:
        screen = self._current_screen()
        component = self._selected_component()
        self._updating = True
        self.screen_name_edit.setText(str(screen.get("name", "")))
        self.screen_title_edit.setText(str(screen.get("title", "")))
        self.screen_bg.set_value(str(screen.get("background", "#F8FAFD")))
        # Show which palette owns this background, so the picker is not a
        # blind button: it reads back the preset that matches the colour.
        matched = next((key for key, entry in PALETTES.items()
                        if entry["bg"].upper() == str(screen.get("background", "")).upper()), "")
        if matched:
            index = self.palette_combo.findData(matched)
            self.palette_combo.setCurrentIndex(max(0, index))

        width = int(screen.get("width", DEFAULT_WIDTH))
        height = int(screen.get("height", DEFAULT_HEIGHT))
        self.screen_info.setText(f"{width} × {height} px  •  tỉ lệ {ratio_label(width, height)}  •  xuất vào canvas 720×1560")
        self._update_size_controls(width, height)
        self.ratio_label.setText(ratio_label(width, height))
        self.inspector_title.setText(str(screen.get("title") or screen.get("name") or "Màn hình"))
        if component is None:
            self.inspector_subtitle.setText("Chưa chọn thành phần")
            self.no_selection_label.setVisible(True)
            self.component_box.setVisible(False)
        else:
            kind = str(component.get("type", ""))
            self.inspector_subtitle.setText(f"{kind} · {component.get('name', '')}")
            self.no_selection_label.setVisible(False)
            self.component_box.setVisible(True)
            self.component_type_label.setText(kind)
            self.name_edit.setText(str(component.get("name", "")))
            self.visible_check.setChecked(bool(component.get("visible", True)))
            self.x_spin.setMaximum(max(1, width - 8))
            self.y_spin.setMaximum(max(1, height - 2))
            self.w_spin.setMaximum(width)
            self.h_spin.setMaximum(height)
            self.x_spin.setValue(int(component.get("x", 0)))
            self.y_spin.setValue(int(component.get("y", 0)))
            self.w_spin.setValue(int(component.get("w", 1)))
            self.h_spin.setValue(int(component.get("h", 1)))
            self._text_edit.setText(str(component.get("text", "")))
            self._subtitle_edit.setText(str(component.get("subtitle", "")))
            self._bg_color.set_value(str(component.get("bg") or screen.get("background", "#FFFFFF")))
            self._fg_color.set_value(str(component.get("fg") or "#FFFFFF"))
            self._color_color.set_value(str(component.get("color") or "#0B57D0"))
            self._badge_edit.setText(str(component.get("badge", "")))
            self._items_edit.setText(str(component.get("items", "")))
            self._badge_color.set_value(str(component.get("badge_color") or "#007AFF"))
            self.font_size_spin.setValue(int(component.get("font_size", 20)))
            self.bold_check.setChecked(bool(component.get("bold")))
            self.checked_check.setChecked(bool(component.get("checked")))
            self.filled_check.setChecked(bool(component.get("filled")))
            self.toggle_check.setChecked(bool(component.get("toggle")))
            self.chevron_check.setChecked(bool(component.get("chevron")))
            self.divider_check.setChecked(bool(component.get("divider")))
            self.wifi_check.setChecked(bool(component.get("wifi", True)))
            self.charging_check.setChecked(bool(component.get("charging", False)))
            self.signals_spin.setValue(int(component.get("signals", 4)))
            if kind == "TabBar":
                tab_count = len([part for part in str(component.get("text", "")).split("|") if part.strip()][:5])
                self.value_spin.setRange(0, max(0, tab_count - 1))
            else:
                self.value_spin.setRange(0, 100)
            self.value_spin.setValue(int(component.get("value", 50)))
            self.radius_spin.setValue(int(component.get("radius", 16)))
            self.elevation_spin.setValue(int(component.get("elevation", 1)))
            align_index = self.align_combo.findData(str(component.get("align", "left")))
            self.align_combo.setCurrentIndex(max(0, align_index))
            size_index = self.size_combo.findData(str(component.get("size") or "custom"))
            self.size_combo.setCurrentIndex(max(0, size_index))
            style_index = self.image_style_combo.findData(str(component.get("image_style") or "fade"))
            self.image_style_combo.setCurrentIndex(max(0, style_index))
            layout_index = self.layout_combo.findData(str(component.get("layout") or "compact"))
            self.layout_combo.setCurrentIndex(max(0, layout_index))
            self._apply_field_visibility(kind)
        self._updating = False

    def _update_size_controls(self, width: int, height: int) -> None:
        self.width_spin.blockSignals(True)
        self.height_spin.blockSignals(True)
        self.width_spin.setValue(width)
        self.height_spin.setValue(height)
        self.width_spin.blockSignals(False)
        self.height_spin.blockSignals(False)
        key = screen_preset_for(width, height)
        self.preset_combo.blockSignals(True)
        index = self.preset_combo.findData(key)
        self.preset_combo.setCurrentIndex(max(0, index))
        self.preset_combo.blockSignals(False)

    def _apply_field_visibility(self, kind: str) -> None:
        visible = {
            "text": {"AppBar", "ActionBar", "Label", "Button", "TextBox", "CheckBox", "Image",
                     "NavigationBar", "SearchBar", "SectionHeader",
                     "ListRow", "TabBar", "CartButton"},
            "subtitle": {"AppBar", "NavigationBar", "ListRow"},
            "badge": {"NavigationBar", "ListRow"},
            "badge_color": {"ListRow"},
            "items": {"ActionBar"},
            "bg": {"AppBar", "ActionBar", "Button", "TextBox", "Card", "Slider", "Divider",
                   "Progress", "Image", "CartButton",
                   "NavigationBar", "SearchBar", "ListRow", "TabBar",
                   "HomeIndicator"},
            "fg": {"AppBar", "ActionBar", "Button", "TextBox", "NavigationBar",
                   "SearchBar", "ListRow", "TabBar", "CartButton"},
            "color": {"Label", "CheckBox", "Slider", "Progress", "Image", "NavigationBar",
                      "SectionHeader", "ListRow", "TabBar"},
            "font_size": {"Label", "Image", "NavigationBar", "SearchBar",
                          "SectionHeader", "ListRow", "TabBar", "ActionBar", "CartButton"},
            "bold": {"Label", "NavigationBar", "SectionHeader", "ActionBar"},
            "align": {"Label"},
            "checked": {"CheckBox", "Switch", "ListRow"},
            "filled": {"Button"},
            "toggle": {"ListRow"},
            "chevron": {"ListRow"},
            "divider": {"ListRow"},
            "value": {"Slider", "Progress", "TabBar", "CartButton"},
            "radius": {"Card", "SearchBar", "ListRow", "HomeIndicator", "Button",
                       "CartButton", "Image"},
            "elevation": {"Card"},
            "size": {"Button"},
            "image_style": {"Image"},
            "layout": {"CartButton"},
        }
        self.value_spin.setSuffix(" mục" if kind == "TabBar" else " %")
        for key, row in self._field_rows.items():
            row.setVisible(kind in visible.get(key, set()))

    # ------------------------------------------------------------- actions
    def _snapshot_before(self) -> dict[str, Any]:
        return copy.deepcopy(self.design)

    def _record_before(self, before: dict[str, Any]) -> None:
        if before == self.design:
            return
        self._undo_stack.append(before)
        if len(self._undo_stack) > 120:
            self._undo_stack.pop(0)
        self._redo_stack.clear()
        self._refresh_history_buttons()
        self._mark_dirty()

    def _mark_dirty(self) -> None:
        self._dirty = True
        self.status_label.setText("Đang lưu…")
        self.status_label.setProperty("state", "dirty")
        self.status_label.style().unpolish(self.status_label)
        self.status_label.style().polish(self.status_label)
        self._save_timer.start()

    def _refresh_history_buttons(self) -> None:
        self.undo_button.setEnabled(bool(self._undo_stack))
        self.redo_button.setEnabled(bool(self._redo_stack))

    def _undo(self) -> None:
        if not self._undo_stack:
            return
        current = copy.deepcopy(self.design)
        previous = self._undo_stack.pop()
        self._redo_stack.append(current)
        self.design = previous
        selected = self._selected
        if not any(c.get("name") == selected for c in self._current_screen().get("components", [])):
            selected = ""
        self._selected = selected
        self._refresh_all()
        self._refresh_history_buttons()
        self._mark_dirty()

    def _redo(self) -> None:
        if not self._redo_stack:
            return
        current = copy.deepcopy(self.design)
        following = self._redo_stack.pop()
        self._undo_stack.append(current)
        self.design = following
        selected = self._selected
        if not any(c.get("name") == selected for c in self._current_screen().get("components", [])):
            selected = ""
        self._selected = selected
        self._refresh_all()
        self._refresh_history_buttons()
        self._mark_dirty()

    def _on_component_selected(self, name: str) -> None:
        self._selected = name
        self._select_layer_row(name)
        self._refresh_inspector()

    def _select_layer_row(self, name: str) -> None:
        self.layers.blockSignals(True)
        for index in range(self.layers.count()):
            item = self.layers.item(index)
            if item.data(Qt.ItemDataRole.UserRole) == name:
                self.layers.setCurrentItem(item)
                break
        self.layers.blockSignals(False)

    def _on_layer_selected(self, current: QListWidgetItem | None, _previous: QListWidgetItem | None) -> None:
        if self._updating or current is None:
            return
        name = str(current.data(Qt.ItemDataRole.UserRole) or "")
        self._selected = name
        self.canvas.set_selected(name)
        self._refresh_inspector()

    def _on_geometry_live(self, _name: str) -> None:
        component = self._selected_component()
        if component is None or self._updating:
            return
        self._updating = True
        self.x_spin.setValue(int(component.get("x", 0)))
        self.y_spin.setValue(int(component.get("y", 0)))
        self.w_spin.setValue(int(component.get("w", 1)))
        self.h_spin.setValue(int(component.get("h", 1)))
        self._updating = False

    def _on_geometry_committed(self, before_components: list[dict[str, Any]]) -> None:
        # Canvas đã áp dụng thay đổi vào self.design; bản snapshot chỉ dùng để
        # dựng trạng thái "trước" cho undo, không được ghi đè hình học hiện tại.
        before = copy.deepcopy(self.design)
        screen = screen_by_name(before, str(before.get("active_screen") or ""))
        screen["components"] = copy.deepcopy(before_components)
        self._record_before(before)
        self._refresh_layers()
        self._refresh_inspector()

    def _on_component_dropped(self, kind: str, x: int, y: int) -> None:
        if kind not in COMPONENT_TYPES:
            return
        before = self._snapshot_before()
        screen = self._current_screen()
        defaults = COMPONENT_TYPES[kind].get("defaults") or {}
        width = int(defaults.get("w", 120))
        height = int(defaults.get("h", 40))
        component = new_component(kind, x - width // 2, y - height // 2,
                                  unique_component_name(screen, kind))
        clamp_component(component, screen)
        screen.setdefault("components", []).append(component)
        self._selected = str(component.get("name", ""))
        self._record_before(before)
        self._refresh_all()
        self.canvas.setFocus()

    def _on_button_size_changed(self, size_key: Any) -> None:
        """Snap the selected Button onto a size-ladder rung."""
        if self._updating:
            return
        component = self._selected_component()
        if component is None or str(component.get("type")) != "Button":
            return
        key = str(size_key or "custom")
        if component.get("size") == key:
            return
        before = self._snapshot_before()
        apply_button_size(component, key)
        clamp_component(component, self._current_screen())
        self._record_before(before)
        self.canvas.update()
        self._refresh_inspector()

    def _apply_palette(self, palette_key: Any) -> None:
        """Repaint the current screen from a measured palette."""
        key = str(palette_key or DEFAULT_PALETTE)
        screen = self._current_screen()
        before = self._snapshot_before()
        changed = palette_apply(screen, key)
        if changed == 0 and screen.get("background") == palette_colours(key)["bg"]:
            return
        self._record_before(before)
        self._refresh_all()
        self.status_label.setText(f"Bảng màu: {palette_colours(key)['label']}")

    def _update_component(self, key: str, value: Any) -> None:
        if self._updating:
            return
        component = self._selected_component()
        if component is None:
            return
        if key in {"x", "y", "w", "h"}:
            value = int(value)
        if component.get(key) == value:
            return
        before = self._snapshot_before()
        component[key] = value
        clamp_component(component, self._current_screen())
        self._record_before(before)
        self.canvas.update()
        if key == "name":
            self._refresh_layers()
            self._select_layer_row(str(component.get("name", "")))
            self._selected = str(component.get("name", ""))
        self._refresh_inspector()

    def _on_component_renamed(self) -> None:
        component = self._selected_component()
        if component is None:
            return
        name = self.name_edit.text().strip()
        if not name:
            self._refresh_inspector()
            return
        others = [c for c in self._current_screen().get("components", []) if c is not component]
        if any(c.get("name") == name for c in others):
            NoticeDialog("Tên đã tồn tại", f"Đã có thành phần tên “{name}”. Hãy chọn tên khác.", self, warning=True).exec()
            self._refresh_inspector()
            return
        if name != component.get("name"):
            self._update_component("name", name)

    def _duplicate_component(self) -> None:
        component = self._selected_component()
        if component is None:
            return
        before = self._snapshot_before()
        screen = self._current_screen()
        clone = copy.deepcopy(component)
        clone["name"] = unique_component_name(screen, f"{component.get('name', 'Component')}Copy")
        clone["x"] = int(clone.get("x", 0)) + 12
        clone["y"] = int(clone.get("y", 0)) + 12
        clamp_component(clone, screen)
        screen.setdefault("components", []).append(clone)
        self._selected = str(clone.get("name", ""))
        self._record_before(before)
        self._refresh_all()

    def _delete_component(self) -> None:
        component = self._selected_component()
        if component is None:
            return
        before = self._snapshot_before()
        screen = self._current_screen()
        screen["components"] = [c for c in screen.get("components", []) if c is not component]
        self._selected = ""
        self._record_before(before)
        self._refresh_all()

    # ------------------------------------------------------------- screens
    def _on_screen_combo(self, _index: int) -> None:
        if self._updating:
            return
        name = str(self.screen_combo.currentData() or "")
        if not name or name == self.design.get("active_screen"):
            return
        self.design["active_screen"] = name
        self._selected = ""
        self._refresh_all(keep_selection=False)
        self._mark_dirty()
        self._fit_canvas()

    def _prompt_screen_name(self, title: str, initial: str) -> str | None:
        name, accepted = TextInputDialog.get_text(self, title, "Tên màn hình:", text=initial)
        if not accepted:
            return None
        name = " ".join(name.split()).strip()[:40]
        if not name:
            return None
        if any(screen.get("name") == name for screen in self.design.get("screens", [])):
            NoticeDialog("Tên đã tồn tại", f"Đã có màn hình tên “{name}”.", self, warning=True).exec()
            return None
        return name

    def _suggest_screen_name(self) -> str:
        used = {str(screen.get("name") or "") for screen in self.design.get("screens", [])}
        index = 2
        while f"Screen{index}" in used:
            index += 1
        return f"Screen{index}"

    def _add_screen(self) -> None:
        name = self._prompt_screen_name("Thêm màn hình", self._suggest_screen_name())
        if not name:
            return
        before = self._snapshot_before()
        clone = clone_screen(self._current_screen(), name)
        clone["title"] = name
        self.design.setdefault("screens", []).append(clone)
        self.design["active_screen"] = name
        self._selected = ""
        self._record_before(before)
        self._refresh_all(keep_selection=False)
        self._fit_canvas()

    def _duplicate_screen(self) -> None:
        before = self._snapshot_before()
        name = self._suggest_screen_name()
        clone = clone_screen(self._current_screen(), name)
        self.design.setdefault("screens", []).append(clone)
        self.design["active_screen"] = name
        self._selected = ""
        self._record_before(before)
        self._refresh_all(keep_selection=False)
        self._fit_canvas()

    def _rename_screen(self) -> None:
        screen = self._current_screen()
        old = str(screen.get("name", ""))
        name = self._prompt_screen_name("Đổi tên màn hình", old)
        if not name or name == old:
            return
        before = self._snapshot_before()
        screen["name"] = name
        self.design["active_screen"] = name
        self._record_before(before)
        self._refresh_all()

    def _insert_selected_block(self) -> None:
        """Insert the block chosen in the library list into the current screen.

        Origin is ``(0, bottom of existing content + gap)`` rather than the
        cursor: a block is a whole section, and stacking it below what is
        already there is the only placement that does not silently overlap
        existing components. The user can drag it afterwards.
        """
        item = self.block_list.currentItem()
        if item is None:
            NoticeDialog(
                "Chưa chọn khối",
                "Chọn một khối trong danh sách THƯ VIỆN KHỐI trước.",
                self,
                warning=True,
            ).exec()
            return
        block_id = str(item.data(Qt.ItemDataRole.UserRole) or "")
        if block_id not in BLOCKS:
            return
        screen = self._current_screen()
        before = self._snapshot_before()
        used = [int(component.get("y", 0)) + int(component.get("h", 0))
                for component in screen.get("components", [])]
        origin_y = (max(used) + 16) if used else 0
        inserted = insert_block(screen, block_id, (0, origin_y))
        if not inserted:
            return
        self._selected = str(inserted[0].get("name") or "")
        self._record_before(before)
        self._refresh_all()
        self._fit_canvas()

    def _insert_mobile_sample(self) -> None:
        screen = self._current_screen()
        if screen.get("components"):
            if not ConfirmDialog.ask(
                "Bố cục mẫu",
                "Thay thế các thành phần hiện có bằng bố cục mẫu?",
                self,
                confirm_text="Thay thế",
            ):
                return
        before = self._snapshot_before()
        screen["width"] = 360
        screen["height"] = 780
        screen["background"] = "#F2F2F7"
        screen["components"] = []
        specs = (
            ("NavigationBar", 0, 24, 360, 52, {"text": "Settings", "subtitle": "Back", "badge": "Edit"}),
            ("SearchBar", 16, 88, 328, 38, {"text": "Search"}),
            ("SectionHeader", 20, 136, 320, 22, {"text": "GENERAL"}),
            ("ListRow", 16, 164, 328, 56, {"text": "Wi-Fi", "subtitle": "HomeNet", "badge": "W", "badge_color": "#007AFF"}),
            ("ListRow", 16, 224, 328, 56, {"text": "Bluetooth", "subtitle": "On", "badge": "B", "badge_color": "#5856D6", "toggle": True, "checked": True, "chevron": False}),
            ("ListRow", 16, 280, 328, 56, {"text": "Cellular", "subtitle": "Off", "badge": "C", "badge_color": "#34C759", "toggle": True, "checked": False, "chevron": False}),
            ("SectionHeader", 20, 356, 320, 22, {"text": "APPEARANCE"}),
            ("ListRow", 16, 384, 328, 56, {"text": "Display", "subtitle": "Light", "badge": "D", "badge_color": "#FF9500"}),
            ("ListRow", 16, 440, 328, 56, {"text": "Sounds", "subtitle": "On", "badge": "S", "badge_color": "#FF3B30", "toggle": True, "checked": True, "chevron": False}),
            ("TabBar", 0, 712, 360, 62, {"text": "General|Display|Sound|Privacy", "value": 0}),
            ("HomeIndicator", 120, 766, 120, 5, {}),
        )
        for kind, x, y, width, height, extra in specs:
            component = new_component(kind, x, y,
                                     unique_component_name(screen, kind))
            component.update({"w": width, "h": height, **extra})
            screen["components"].append(component)
        self._selected = "ListRow2"
        self._record_before(before)
        self._refresh_all()
        self._fit_canvas()

    def _delete_screen(self) -> None:
        screens = self.design.get("screens", [])
        if len(screens) <= 1:
            NoticeDialog("Không thể xoá", "Thiết kế cần ít nhất một màn hình.", self, warning=True).exec()
            return
        at = max(0, min(len(screens) - 1, self.screen_combo.currentIndex()))
        target = str(screens[at].get("name", ""))
        if not ConfirmDialog.ask(
            "Xoá màn hình",
            f"Xoá “{target}”?",
            self,
            confirm_text="Xoá",
            danger=True,
        ):
            return
        before = self._snapshot_before()
        del screens[at]
        self.design["active_screen"] = str(screens[max(0, at - 1)].get("name", ""))
        self._selected = ""
        self._record_before(before)
        self._refresh_all(keep_selection=False)
        self._fit_canvas()

    def _on_screen_renamed(self) -> None:
        screen = self._current_screen()
        name = self.screen_name_edit.text().strip()
        old = str(screen.get("name", ""))
        if not name or name == old:
            self._refresh_inspector()
            return
        if any(other is not screen and other.get("name") == name for other in self.design.get("screens", [])):
            NoticeDialog("Tên đã tồn tại", f"Đã có màn hình tên “{name}”.", self, warning=True).exec()
            self._refresh_inspector()
            return
        before = self._snapshot_before()
        screen["name"] = name[:40]
        self.design["active_screen"] = screen["name"]
        self._record_before(before)
        self._refresh_all()

    def _on_screen_title_changed(self) -> None:
        screen = self._current_screen()
        title = self.screen_title_edit.text().strip() or str(screen.get("name", "Màn hình"))
        if title == screen.get("title"):
            return
        before = self._snapshot_before()
        screen["title"] = title[:80]
        self._record_before(before)
        self._refresh_inspector()

    def _on_screen_background(self, value: str) -> None:
        if self._updating:
            return
        screen = self._current_screen()
        value = value.upper()
        if value == screen.get("background"):
            return
        before = self._snapshot_before()
        screen["background"] = value
        screen["light"] = QColor(value).lightness() > 150
        self._record_before(before)
        self.canvas.update()
        self._refresh_inspector()

    # -------------------------------------------------------------- device
    def _on_preset_changed(self, _index: int) -> None:
        if self._updating:
            return
        key = str(self.preset_combo.currentData() or "")
        if key == "custom":
            return
        preset = next((item for item in DEVICE_PRESETS if item["key"] == key), None)
        if preset is None:
            return
        self._apply_screen_size(int(preset["width"]), int(preset["height"]))

    def _on_size_spins(self) -> None:
        if self._updating:
            return
        self._apply_screen_size(self.width_spin.value(), self.height_spin.value())

    def _rotate_screen(self) -> None:
        self._apply_screen_size(self.height_spin.value(), self.width_spin.value())

    def _apply_screen_size(self, width: int, height: int) -> None:
        screen = self._current_screen()
        old_width = int(screen.get("width", DEFAULT_WIDTH))
        old_height = int(screen.get("height", DEFAULT_HEIGHT))
        width = max(SCREEN_MIN_WIDTH, min(SCREEN_MAX_WIDTH, int(width)))
        height = max(SCREEN_MIN_HEIGHT, min(SCREEN_MAX_HEIGHT, int(height)))
        if width == old_width and height == old_height:
            self._refresh_inspector()
            return
        before = self._snapshot_before()
        resize_screen(
            self.design,
            str(screen.get("name", "")),
            width,
            height,
            scale_layout=self.scale_layout_check.isChecked(),
        )
        self._record_before(before)
        self._refresh_all()
        self._fit_canvas()

    def _toggle_grid(self) -> None:
        self.canvas.set_grid(self.grid_button.isChecked())

    def _show_runtime_preview(self) -> None:
        dialog = RuntimePreviewDialog(self._current_screen(), self)
        dialog.finished.connect(lambda _result: setattr(self, "_preview_dialog", None))
        self._preview_dialog = dialog
        dialog.show()
        dialog.raise_()

    # --------------------------------------------------------------- zoom
    def _on_zoom_requested(self, delta: int) -> None:
        self._zoom_by(1.08 if delta > 0 else 1 / 1.08)

    def _zoom_by(self, factor: float) -> None:
        self._auto_fit = False
        self._set_zoom(self.canvas.zoom * factor)

    def _set_zoom(self, zoom: float) -> None:
        self.canvas.set_zoom(max(0.35, min(1.6, float(zoom))))
        self.zoom_label.setText(f"{int(round(self.canvas.zoom * 100))}%")

    def _fit_canvas(self) -> None:
        if self._fitting:
            return
        self._auto_fit = True
        viewport = self.scroll.viewport().size()
        screen = self._current_screen()
        width = max(1, int(screen.get("width", DEFAULT_WIDTH)))
        height = max(1, int(screen.get("height", DEFAULT_HEIGHT)))
        available_w = max(120, viewport.width() - 76)
        available_h = max(120, viewport.height() - 64)
        self._fitting = True
        self._set_zoom(min(available_w / width, available_h / height))
        self._fitting = False

    def _on_scroll_resized(self) -> None:
        if self._auto_fit and not self._fitting:
            QTimer.singleShot(0, self._fit_canvas)

    # ---------------------------------------------------------------- save
    def _save_clicked(self) -> None:
        self._save_now(force=True, show_errors=True)

    def _autosave(self) -> None:
        self._save_now(force=False, show_errors=False)

    def _save_now(self, *, force: bool = False, show_errors: bool = False) -> bool:
        if not (force or self._dirty):
            return True
        if self._save_timer.isActive():
            self._save_timer.stop()
        selected = self._selected
        try:
            self.design = normalise_design(self.design, self.project_name)
            save_design(self.design_path, self.design)
            write_export(self.design, self.project_root)
        except (OSError, ValueError, TypeError) as error:
            self.status_label.setText("Lỗi khi lưu")
            self.status_label.setToolTip(str(error))
            self.status_label.setProperty("state", "error")
            self.status_label.style().unpolish(self.status_label)
            self.status_label.style().polish(self.status_label)
            if show_errors:
                NoticeDialog("Không thể lưu thiết kế", str(error), self, error=True).exec()
            return False
        self._has_saved_file = True
        self._dirty = False
        self._selected = selected
        stamp = datetime.now().strftime("%H:%M:%S")
        self.status_label.setText(f"Đã lưu {stamp}")
        self.status_label.setToolTip(f"{self.design_path}\nsrc/ui_design.c\nsrc/ui_design.h")
        self.status_label.setProperty("state", "saved")
        self.status_label.style().unpolish(self.status_label)
        self.status_label.style().polish(self.status_label)
        self.designSaved.emit(str(self.design_path))
        return True

    def flush_design(self) -> bool:
        """Ghi các thay đổi còn treo; dùng khi đóng tab/dự án."""
        if self._save_timer.isActive():
            self._save_timer.stop()
        if not self._dirty:
            return True
        return self._save_now(force=True, show_errors=True)

    def focus_component(self, name: str) -> None:
        self._selected = name
        self.canvas.set_selected(name)
        self._select_layer_row(name)
        self._refresh_inspector()


def create_designer(project_root: str | Path, project_name: str, parent: QWidget | None = None) -> UIDesignerPanel:
    return UIDesignerPanel(project_root, project_name, parent)


