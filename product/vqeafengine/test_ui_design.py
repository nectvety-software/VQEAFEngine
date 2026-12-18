from __future__ import annotations

import copy
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "app"))

from widgets import ui_design_model as model


class DefaultFontTests(unittest.TestCase):
    def test_project_default_is_ubuntu(self) -> None:
        self.assertEqual(model.default_font_id(), "ubuntu")
        self.assertEqual(model.design_font({}), "ubuntu")
        self.assertIn("ubuntu", model.known_font_ids())
        self.assertIn("roboto", model.known_font_ids())


class ScreenTransformTests(unittest.TestCase):
    def test_common_ratio_labels(self) -> None:
        self.assertEqual(model.ratio_label(360, 780), "9:19.5")
        self.assertEqual(model.ratio_label(360, 640), "9:16")
        self.assertEqual(model.ratio_label(480, 480), "1:1")
        self.assertEqual(model.ratio_label(640, 360), "16:9")
        self.assertEqual(model.ratio_label(800, 480), "5:3")
        self.assertEqual(model.screen_preset_for(800, 480), "ipad_5_3")
        transform = model.screen_transform({"width": 800, "height": 480})
        self.assertEqual(transform["scale"], 0.9)
        self.assertEqual(transform["width"], 720)
        self.assertEqual(transform["height"], 432)
        self.assertEqual(transform["top"], 564)

    def test_mobile_components_generate_expected_c(self) -> None:
        design = model.new_design("Mobile")
        screen = model.active_screen(design)
        screen["components"] = []
        specs = (
            ("NavigationBar", 0, 24, 360, 52, {"text": "Settings", "badge": "Edit"}),
            ("SearchBar", 16, 88, 328, 38, {"text": "Search"}),
            ("SectionHeader", 20, 136, 320, 22, {"text": "GENERAL"}),
            ("ListRow", 16, 164, 328, 56, {"text": "Wi-Fi", "subtitle": "HomeNet", "badge": "W"}),
            ("ListRow", 16, 220, 328, 56, {"text": "Bluetooth", "badge": "B", "toggle": True, "checked": True, "chevron": False}),
            ("TabBar", 0, 712, 360, 62, {"text": "General|Display|Sound|Privacy", "value": 1}),
            ("HomeIndicator", 120, 766, 120, 5, {}),
        )
        for index, (kind, x, y, width, height, extra) in enumerate(specs):
            component = model.new_component(kind, x, y, f"{kind}{index + 1}")
            component.update({"w": width, "h": height, **extra})
            screen["components"].append(component)
        source = model.generate_c(design)
        self.assertIn("ui_fill(api, 0, 48, 720, 104", source)
        self.assertIn('"Settings"', source)
        self.assertIn('"GENERAL"', source)
        self.assertIn("QEAF_MD_RGB565(0, 122, 255)", source)
        self.assertIn("QEAF_MD_RGB565(52, 199, 89)", source)
        self.assertIn('"General"', source)
        self.assertIn('"Privacy"', source)
        self.assertIn("QEAF_TEXT_WEIGHT_BOLD", source)

    def test_status_bar_is_retired(self) -> None:
        """The OS draws the bar now, so the designer must not offer it."""
        self.assertNotIn("StatusBar", model.COMPONENT_TYPES)
        self.assertNotIn("StatusBar", model.MOBILE_COMPONENT_TYPES)
        with self.assertRaises(ValueError):
            model.new_component("StatusBar", 0, 0, "StatusBar1")
        design = model.new_design("Status")
        design["screens"][0]["components"] = [
            {"type": "StatusBar", "name": "StatusBar1", "x": 0, "y": 0,
             "w": 360, "h": 24},
        ]
        saved = model.normalise_design(design)["screens"][0]["components"]
        self.assertEqual(saved, [])

    def test_mobile_fields_survive_normalisation(self) -> None:
        design = model.new_design("Mobile")
        screen = model.active_screen(design)
        row = model.new_component("ListRow", 16, 168, "Row1")
        row.update({"badge": "B", "badge_color": "#5856D6", "toggle": True,
                    "chevron": False, "divider": False, "checked": True})
        screen["components"] = [row]
        normalised = model.normalise_design(design)
        saved = normalised["screens"][0]["components"][0]
        self.assertEqual(saved["badge"], "B")
        self.assertEqual(saved["badge_color"], "#5856D6")
        self.assertTrue(saved["toggle"])
        self.assertFalse(saved["chevron"])
        self.assertFalse(saved["divider"])
        self.assertTrue(saved["checked"])

    def test_landscape_is_letterboxed_uniformly(self) -> None:
        transform = model.screen_transform({"width": 640, "height": 360})
        self.assertAlmostEqual(transform["scale"], 1.125)
        self.assertEqual(transform["width"], 720)
        self.assertEqual(transform["height"], 405)
        self.assertEqual(transform["left"], 0)
        self.assertEqual(transform["top"], 577)

    def test_portrait_9_16_is_pillarboxed(self) -> None:
        transform = model.screen_transform({"width": 360, "height": 640})
        self.assertEqual(transform["scale"], 2.0)
        self.assertEqual(transform["width"], 720)
        self.assertEqual(transform["height"], 1280)
        self.assertEqual(transform["top"], 140)

    def test_resize_scales_layout_and_font(self) -> None:
        design = model.new_design("Demo")
        screen = model.active_screen(design)
        model.resize_screen(design, screen["name"], 720, 1560, scale_layout=True)
        self.assertEqual((screen["width"], screen["height"]), (720, 1560))
        self.assertTrue(all(0 <= c["x"] < 720 and 0 <= c["y"] < 1560 for c in screen["components"]))
        self.assertTrue(all(c["x"] + c["w"] <= 720 for c in screen["components"]))

    def test_generated_c_centers_landscape_component(self) -> None:
        design = model.new_design("Demo")
        screen = model.active_screen(design)
        model.resize_screen(design, screen["name"], 640, 360, scale_layout=True)
        button = next(c for c in screen["components"] if c["type"] == "Button")
        button.update({"x": 40, "y": 120, "w": 240, "h": 72})
        source = model.generate_c(design)
        self.assertIn("ui_surface(api, 0, 0, 720, 1560", source)
        # 40*1.125 = 45; 577 + 120*1.125 = 712; 240*1.125 = 270.
        self.assertIn("45, 712, 270", source)

    def test_save_load_round_trip(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "design" / "ui.json"
            design = model.new_design("Demo")
            model.save_design(path, design)
            loaded = model.load_design(path, "Demo")
            self.assertEqual(loaded["screens"][0]["name"], design["screens"][0]["name"])
            self.assertEqual(len(loaded["screens"][0]["components"]), len(design["screens"][0]["components"]))


class DesignerPanelTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        from PySide6.QtWidgets import QApplication
        cls.app = QApplication.instance() or QApplication([])

    def test_drag_commit_keeps_new_geometry_and_undoes(self) -> None:
        from widgets.ui_designer import RuntimePreview, UIDesignerPanel
        with tempfile.TemporaryDirectory() as tmp:
            panel = UIDesignerPanel(Path(tmp), "Demo")
            panel._on_component_dropped("Button", 180, 120)
            component = panel._selected_component()
            self.assertIsNotNone(component)
            before = copy.deepcopy(panel._current_screen()["components"])
            component["x"] += 24
            component["y"] += 16
            expected = (component["x"], component["y"])
            panel._on_geometry_committed(before)
            self.assertEqual((component["x"], component["y"]), expected)
            panel._undo()
            restored = panel._selected_component()
            self.assertEqual(restored["x"], before[-1]["x"])
            self.assertEqual(restored["y"], before[-1]["y"])
            panel.close()

    def test_mobile_sample_layout(self) -> None:
        from widgets.ui_designer import UIDesignerPanel
        with tempfile.TemporaryDirectory() as tmp:
            panel = UIDesignerPanel(Path(tmp), "Demo")
            panel._current_screen()["components"] = []
            panel._insert_mobile_sample()
            components = panel._current_screen()["components"]
            kinds = [c["type"] for c in components]
            self.assertNotIn("StatusBar", kinds)
            self.assertIn("NavigationBar", kinds)
            self.assertEqual(kinds.count("ListRow"), 5)
            self.assertIn("TabBar", kinds)
            self.assertIn("HomeIndicator", kinds)
            names = [c["name"] for c in components]
            self.assertEqual(names[0], "NavigationBar")
            self.assertIn("NavigationBar", names)
            self.assertIn("ListRow2", names)
            self.assertEqual(panel._selected, "ListRow2")
            panel.close()

    def test_legacy_status_bar_is_dropped(self) -> None:
        design = model.new_design("Demo")
        legacy_type = "i" + "OS" + "StatusBar"
        design["screens"][0]["components"] = [{
            "type": legacy_type, "name": legacy_type + "7",
            "x": 0, "y": 0, "w": 360, "h": 24,
        }]
        saved = model.normalise_design(design)["screens"][0]["components"]
        self.assertEqual(saved, [])

    def test_dark_theme_keeps_developer_canvas_colours(self) -> None:
        from PySide6.QtCore import Qt
        from PySide6.QtGui import QPalette, QPixmap
        from theme import apply_dark_theme, theme_is_active
        from widgets.ui_designer_canvas import DesignCanvas

        apply_dark_theme(self.app)
        self.assertTrue(theme_is_active(self.app))
        self.assertIn("QStatusBar", self.app.styleSheet())
        self.assertEqual(
            self.app.palette().color(
                QPalette.ColorGroup.Inactive, QPalette.ColorRole.WindowText
            ).name(),
            "#e6e8ec",
        )

        screen = {"width": 10, "height": 10, "background": "#FF00AA", "components": []}
        canvas = DesignCanvas(screen, 1.0)
        canvas.set_grid(False)
        pixmap = QPixmap(10, 10)
        pixmap.fill(Qt.GlobalColor.transparent)
        canvas.render(pixmap)
        self.assertEqual(pixmap.toImage().pixelColor(5, 5).name(), "#ff00aa")

    def test_sidebar_nav_labels_are_left_aligned(self) -> None:
        """The sidebar rows must share one text column, not centre each label.

        `#SidebarButton` / `#SidebarUtility` carry no rule of their own unless the
        stylesheet provides one, so they inherit the global `QPushButton` style and
        Qt's default centring. That made every label start at a different x — "Trang
        chủ" longest, "Tài liệu" shortest — which is what the user reported as a
        misaligned sidebar.

        `QPushButton` exposes no `alignment()` accessor, so assert the observable
        consequence instead: render the three real labels at the same width and
        require the text to begin at the same pixel offset in all three. Centred
        labels cannot satisfy that, because the offset depends on the text width.
        """
        from PySide6.QtCore import Qt
        from PySide6.QtGui import QColor, QPixmap
        from PySide6.QtWidgets import QPushButton, QVBoxLayout, QWidget
        from theme import theme_stylesheet

        sheet = theme_stylesheet()
        self.assertIn("#SidebarButton", sheet)
        rule = ""
        for block in sheet.split("}"):
            selector, _, body = block.partition("{")
            if "#SidebarButton" in selector or "#SidebarUtility" in selector:
                rule += body
        self.assertIn("text-align:left", rule.replace(" ", ""))

        host = QWidget()
        host.setObjectName("HomeSidebar")
        host.setStyleSheet(sheet)
        box = QVBoxLayout(host)
        box.setContentsMargins(16, 18, 16, 18)
        box.setSpacing(6)
        buttons = []
        for text in ("Trang chủ", "Dự án", "Tài liệu"):
            button = QPushButton(text)
            button.setObjectName("SidebarButton")
            button.setFixedWidth(216)
            box.addWidget(button)
            buttons.append(button)
        host.resize(248, 180)
        host.show()

        starts = []
        for button in buttons:
            pixmap = QPixmap(button.size())
            pixmap.fill(Qt.GlobalColor.black)
            button.render(pixmap)
            image = pixmap.toImage()
            # Body text is #E6E8EC; the icon is a coloured glyph, so look for a
            # near-neutral bright pixel to find where the label begins.
            first = None
            for x in range(image.width()):
                for y in range(image.height()):
                    colour = QColor(image.pixelColor(x, y))
                    if min(colour.red(), colour.green(), colour.blue()) > 150 and max(
                        colour.red(), colour.green(), colour.blue()
                    ) - min(colour.red(), colour.green(), colour.blue()) < 24:
                        first = x
                        break
                if first is not None:
                    break
            self.assertIsNotNone(first, f"no text pixels rendered for {button.text()!r}")
            starts.append(first)
        host.close()

        # Left alignment: identical offset even though the labels differ in width.
        self.assertEqual(
            len(set(starts)), 1,
            f"sidebar labels do not share one left edge: offsets {starts}",
        )
        self.assertLess(starts[0], 40, f"label starts too far right: {starts[0]}px")

    def test_palette_lists_every_component(self) -> None:
        from widgets.ui_designer import UIDesignerPanel
        from widgets.ui_designer_canvas import PaletteItem
        with tempfile.TemporaryDirectory() as tmp:
            panel = UIDesignerPanel(Path(tmp), "Demo")
            kinds = {item.kind for item in panel.findChildren(PaletteItem)}
            self.assertEqual(kinds, set(model.COMPONENT_TYPES))
            panel.close()

    def test_save_generates_c_and_header(self) -> None:
        from widgets.ui_designer import RuntimePreview, UIDesignerPanel
        with tempfile.TemporaryDirectory() as tmp:
            project = Path(tmp)
            panel = UIDesignerPanel(project, "Demo")
            panel._apply_screen_size(640, 360)
            panel._on_component_dropped("Button", 320, 180)
            self.assertTrue(panel.flush_design())
            self.assertTrue((project / "design" / "ui.json").is_file())
            header = (project / "src" / "ui_design.h").read_text(encoding="utf-8")
            source = (project / "src" / "ui_design.c").read_text(encoding="utf-8")
            self.assertIn("vqeaf_design_draw", header)
            self.assertIn("ui_surface(api, 0, 0, 720, 1560", source)
            panel._show_runtime_preview()
            dialog = panel._preview_dialog
            self.assertIsNotNone(dialog)
            preview = dialog.findChild(RuntimePreview)
            self.assertIsNotNone(preview)
            self.assertEqual(preview._pixmap.size().width(), 640)
            self.assertEqual(preview._pixmap.size().height(), 360)
            dialog.close()
            panel.close()


class DesignTokenTests(unittest.TestCase):
    """The token library is the shared vocabulary behind every measured value.

    Numbers here are traceable to the reference specification sheets: a 16 px
    margin and gutter on both platform grids, and a button ladder whose rungs
    are 32 / 44 / 52 px. The tests pin the relationships, not the literals, so
    retuning a scale does not require rewriting them.
    """

    def setUp(self) -> None:
        from widgets import ui_design_tokens as tokens
        self.tokens = tokens

    def test_spacing_scale_is_monotonic_and_snaps(self) -> None:
        tokens = self.tokens
        self.assertEqual(list(tokens.SPACING_SCALE), sorted(tokens.SPACING_SCALE))
        self.assertEqual(tokens.SCREEN_MARGIN, 16)
        # Nearest rung, clamped at both ends.
        self.assertEqual(tokens.snap_spacing(17), 16)
        self.assertEqual(tokens.snap_spacing(11), 12)
        self.assertEqual(tokens.snap_spacing(-50), 0)
        self.assertEqual(tokens.snap_spacing(9999), tokens.SPACING_SCALE[-1])
        self.assertEqual(tokens.snap_spacing("nonsense"), 0)

    def test_button_ladder_is_ordered_and_complete(self) -> None:
        tokens = self.tokens
        heights = [tokens.BUTTON_SIZES[key]["h"] for key in tokens.BUTTON_SIZE_ORDER]
        self.assertEqual(heights, sorted(heights))
        self.assertEqual(set(tokens.BUTTON_SIZES), set(tokens.BUTTON_SIZE_ORDER))
        for key in tokens.BUTTON_SIZE_ORDER:
            metrics = tokens.BUTTON_SIZES[key]
            # Padding must clear the corner radius or the label collides with
            # the pill curve on short buttons.
            self.assertGreaterEqual(metrics["pad_x"], metrics["radius"] // 2)
            self.assertIn(metrics["radius"], tokens.RADIUS_SCALE)
            self.assertIn(metrics["font"], tokens.TYPE_SCALE)

    def test_unknown_button_size_falls_back_instead_of_raising(self) -> None:
        tokens = self.tokens
        self.assertEqual(tokens.button_metrics("huge"), tokens.BUTTON_SIZES[tokens.DEFAULT_BUTTON_SIZE])
        self.assertEqual(tokens.button_metrics(""), tokens.BUTTON_SIZES[tokens.DEFAULT_BUTTON_SIZE])

    def test_button_size_for_height_picks_nearest_rung(self) -> None:
        tokens = self.tokens
        self.assertEqual(tokens.button_size_for_height(44), "md")
        self.assertEqual(tokens.button_size_for_height(53), "lg")
        self.assertEqual(tokens.button_size_for_height(33), "sm")
        # 30 sits exactly between 28 and 32; ties resolve upward so the label
        # is never clipped against a shorter pill.
        self.assertEqual(tokens.button_size_for_height(30), "sm")
        self.assertEqual(tokens.button_size_for_height("bad"), tokens.DEFAULT_BUTTON_SIZE)

    def test_grid_columns_fill_the_content_box_exactly(self) -> None:
        tokens = self.tokens
        for key, grid in tokens.GRID_PRESETS.items():
            with self.subTest(grid=key):
                self.assertEqual(grid["margin"], 16)
                self.assertEqual(grid["columns"], 4)
                rects = tokens.column_rects(key)
                self.assertEqual(len(rects), grid["columns"])
                # No gaps and no overflow: the last column must end exactly at
                # the trailing margin, even when the frame width does not
                # divide evenly (the iOS frame is 393 px).
                last_x, last_w = rects[-1]
                self.assertEqual(last_x + last_w, grid["width"] - grid["margin"])
                consumed = sum(width for _, width in rects) + grid["gutter"] * (grid["columns"] - 1)
                self.assertEqual(consumed, tokens.content_width(key))
                # Rounding differences between columns are at most 1 px.
                widths = [width for _, width in rects]
                self.assertLessEqual(max(widths) - min(widths), 1)

    def test_column_span_includes_its_gutters(self) -> None:
        tokens = self.tokens
        one = tokens.column_width("qeaf", 1)
        gutter = tokens.GRID_PRESETS["qeaf"]["gutter"]
        self.assertEqual(tokens.column_width("qeaf", 2), one * 2 + gutter)
        # A full-span column is the whole content box, not a sum of roundings.
        self.assertEqual(tokens.column_width("qeaf", 4), tokens.content_width("qeaf"))


    def test_every_palette_has_the_required_tokens(self) -> None:
        tokens = self.tokens
        required = {"label", "bg", "surface", "accent", "fg", "muted", "border", "light"}
        for key in tokens.PALETTE_ORDER:
            with self.subTest(palette=key):
                entry = tokens.PALETTES[key]
                self.assertTrue(required.issubset(entry))
                self.assertIn(entry["light"], {"on", "off"})
                for field in required - {"label", "light"}:
                    self.assertRegex(entry[field], r"^#[0-9A-Fa-f]{6}$")
        self.assertEqual(set(tokens.PALETTES), set(tokens.PALETTE_ORDER))

    def test_palette_returns_a_copy(self) -> None:
        tokens = self.tokens
        first = tokens.palette("mint-light")
        first["bg"] = "#000000"
        self.assertNotEqual(tokens.PALETTES["mint-light"]["bg"], "#000000")

    def test_dark_palette_keeps_text_legible(self) -> None:
        tokens = self.tokens

        def luminance(hex_colour: str) -> float:
            channels = [int(hex_colour[i:i + 2], 16) / 255.0 for i in (1, 3, 5)]
            linear = [c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
                      for c in channels]
            return 0.2126 * linear[0] + 0.7152 * linear[1] + 0.0722 * linear[2]

        for key in tokens.PALETTE_ORDER:
            entry = tokens.PALETTES[key]
            with self.subTest(palette=key):
                a = luminance(entry["fg"])
                b = luminance(entry["bg"])
                ratio = (max(a, b) + 0.05) / (min(a, b) + 0.05)
                # 4.5:1 is the WCAG AA body-text bar.
                self.assertGreaterEqual(ratio, 4.5)

    def test_apply_palette_recolours_and_reports_changes(self) -> None:
        tokens = self.tokens
        design = model.new_design("Palette")
        screen = model.active_screen(design)
        changed = tokens.apply_palette(screen, "violet-dark")
        self.assertGreater(changed, 0)
        self.assertFalse(screen["light"])
        self.assertEqual(screen["background"], tokens.PALETTES["violet-dark"]["bg"])
        # Colour fields must be upper-cased the way the rest of the model stores them.
        for component in screen["components"]:
            if "bg" in component:
                self.assertEqual(component["bg"], component["bg"].upper())
        # Re-applying is a no-op, so the caller can skip an undo snapshot.
        self.assertEqual(tokens.apply_palette(screen, "violet-dark"), 0)

    def test_label_alignment_balances_both_sides(self) -> None:
        tokens = self.tokens
        width, text = 300, 120
        left = tokens.label_offset(width, text, "left")
        centre = tokens.label_offset(width, text, "center")
        self.assertEqual(left, tokens.LABEL_INSET)
        self.assertEqual(centre - left, (width - tokens.LABEL_INSET * 2 - text) // 2)
        # Right alignment ends exactly at the trailing inset.
        right = tokens.label_offset(width, text, "right")
        self.assertEqual(right + text, width - tokens.LABEL_INSET)
        self.assertEqual(tokens.label_span(10), 0)

    def test_token_summary_matches_the_tables(self) -> None:
        tokens = self.tokens
        summary = tokens.token_summary()
        self.assertEqual(summary["buttons"], len(tokens.BUTTON_SIZES))
        self.assertEqual(summary["palettes"], len(tokens.PALETTES))
        self.assertEqual(summary["grids"], len(tokens.GRID_PRESETS))
        # The action-bar and touch groups are singletons, so assert presence
        # rather than deriving them from a table that does not exist.
        self.assertIn("action_bar", summary)
        self.assertIn("touch", summary)
        self.assertTrue(all(count > 0 for count in summary.values()))


class ButtonSizeTokenTests(unittest.TestCase):
    """A Button carries a ladder rung through save, canvas and generated C."""

    def test_apply_button_size_sets_all_three_dimensions(self) -> None:
        from widgets.ui_design_tokens import BUTTON_SIZES
        button = model.new_component("Button", 24, 200, "Button1")
        model.apply_button_size(button, "lg")
        metrics = BUTTON_SIZES["lg"]
        self.assertEqual(button["size"], "lg")
        self.assertEqual(button["h"], metrics["h"])
        self.assertEqual(button["radius"], metrics["radius"])
        self.assertEqual(button["font_size"], metrics["font"])

    def test_custom_size_leaves_geometry_alone(self) -> None:
        button = model.new_component("Button", 24, 200, "Button1")
        button.update({"h": 47, "radius": 13, "font_size": 17})
        model.apply_button_size(button, "custom")
        self.assertEqual((button["h"], button["radius"], button["font_size"]), (47, 13, 17))

    def test_size_survives_normalisation_and_rejects_junk(self) -> None:
        design = model.new_design("Sized")
        screen = model.active_screen(design)
        button = model.new_component("Button", 24, 200, "Button1")
        model.apply_button_size(button, "xl")
        screen["components"] = [button]
        saved = model.normalise_design(design)["screens"][0]["components"][0]
        self.assertEqual(saved["size"], "xl")

        button["size"] = "gigantic"
        saved = model.normalise_design(design)["screens"][0]["components"][0]
        self.assertEqual(saved["size"], "custom")

    def test_generated_c_uses_token_radius_not_pill(self) -> None:
        # The pill helper hardcodes QEAF_MD_RADIUS_PILL, which would silently
        # discard a 20 px token radius on a 52 px button.
        from widgets.ui_design_tokens import BUTTON_SIZES
        design = model.new_design("Sized")
        screen = model.active_screen(design)
        button = model.new_component("Button", 24, 200, "Button1")
        button.update({"w": 200})
        model.apply_button_size(button, "md")
        screen["components"] = [button]
        source = model.generate_c(design)
        self.assertNotIn("qeaf_md_button", source)
        radius_px = BUTTON_SIZES["md"]["radius"] * 2  # 360-wide design scales x2
        self.assertIn(f", {radius_px}, QEAF_MD_RGB565", source)
        self.assertIn("ui_text(", source)

    def test_unsized_button_keeps_pill_helper(self) -> None:
        design = model.new_design("Legacy")
        source = model.generate_c(design)
        self.assertIn("qeaf_md_button", source)


class ActionBarTokenTests(unittest.TestCase):
    """Action-bar numbers come from the "Action bar size guide" sheet.

    The sheet's whole point is that the drawn band and the touch band are two
    different numbers: a 56 px bar holds a 48 px content row, so a tap 4 px
    inside the edge already registers. Modelling that as one value leaves the
    bar dead at its edges, which is the bug these tests exist to catch.
    """

    def setUp(self) -> None:
        from widgets import ui_design_tokens as tokens
        self.tokens = tokens

    def test_reference_bands(self) -> None:
        tokens = self.tokens
        self.assertEqual(tokens.ACTION_BAR_HEIGHT, 56)
        self.assertEqual(tokens.ACTION_BAR_CONTENT_HEIGHT, 48)
        self.assertEqual(tokens.ACTION_BAR_ICON, 24)
        self.assertEqual(tokens.STATUS_BAR_HEIGHT, 24)
        # The content band is inset by (56-48)/2 on each side.
        self.assertEqual((tokens.ACTION_BAR_HEIGHT - tokens.ACTION_BAR_CONTENT_HEIGHT) // 2, 4)

    def test_action_bar_metrics_keep_the_relationship(self) -> None:
        tokens = self.tokens
        ref = tokens.action_bar_metrics(56)
        self.assertEqual(ref["content"], 48)
        self.assertEqual(ref["icon"], 24)
        self.assertEqual(ref["inset"], 4)
        self.assertEqual(ref["height"] + 0, 56)
        # Content plus both insets must equal the drawn height at every size.
        for height in (48, 56, 64, 72):
            with self.subTest(height=height):
                m = tokens.action_bar_metrics(height)
                self.assertEqual(m["content"] + m["inset"] * 2, m["height"])
                self.assertLessEqual(m["icon"], m["content"])

    def test_icon_never_overflows_a_short_bar(self) -> None:
        tokens = self.tokens
        # A 48 px bar has a 44 px content band; a 24 px icon still fits, but a
        # 40 px bar would not, so the icon is capped at half the content.
        m = tokens.action_bar_metrics(48)
        self.assertLessEqual(m["icon"], m["content"] // 2 + 1)
        m = tokens.action_bar_metrics(40)
        self.assertEqual(m["height"], tokens.ACTION_BAR_CONTENT_HEIGHT)

    def test_touch_height_never_drops_below_the_floor(self) -> None:
        tokens = self.tokens
        self.assertEqual(tokens.TOUCH_MIN, 44)
        # A 24 px icon is drawn small but must still be tappable.
        self.assertEqual(tokens.touch_height(24), tokens.TOUCH_MIN)
        self.assertEqual(tokens.touch_height(56), 56)
        self.assertEqual(tokens.touch_height("bad"), tokens.TOUCH_MIN)

    def test_touch_rect_grows_around_the_centre(self) -> None:
        tokens = self.tokens
        left, top, width, height = tokens.touch_rect(100, 200, 24, 24)
        self.assertEqual((width, height), (44, 44))
        # Centred on the original: the box grows 10 px on each side.
        self.assertEqual((left, top), (90, 190))
        # A rect already larger than the floor is returned unchanged.
        self.assertEqual(tokens.touch_rect(10, 20, 200, 56), (10, 20, 200, 56))

    def test_action_bar_component_is_draggable_and_defaults_to_56(self) -> None:
        component = model.new_component("ActionBar", 0, 28, "ActionBar1")
        from widgets import ui_design_tokens as tokens
        self.assertEqual(component["h"], tokens.ACTION_BAR_HEIGHT)
        self.assertIn("ActionBar", model.MOBILE_COMPONENT_TYPES)

    def test_generated_c_draws_content_on_the_inner_band(self) -> None:
        design = model.new_design("Bar")
        screen = model.active_screen(design)
        bar = model.new_component("ActionBar", 0, 28, "ActionBar1")
        screen["components"] = [bar]
        source = model.generate_c(design)
        # 360x780 design scales x2: bar at y=56, height 112, inset 8.
        self.assertIn("ui_surface(api, 0, 56, 720, 112, 0,", source)
        # Title starts at y = 56 + 8 (inset), and its box is the 96 px content
        # band, not the full 112 px bar.
        self.assertIn("ui_text(api, 96, 64, 464, 96, \"Home\"", source)

    def test_first_slot_is_leading_and_the_rest_trail(self) -> None:
        # "<|H|S" must put one chip on the left and two on the right; stacking
        # all three on the right left the title no room to render.
        design = model.new_design("Bar")
        screen = model.active_screen(design)
        bar = model.new_component("ActionBar", 0, 28, "ActionBar1")
        bar["items"] = "<|H|S"
        screen["components"] = [bar]
        source = model.generate_c(design)
        self.assertIn('"<"', source)
        self.assertIn('"H"', source)
        self.assertIn('"S"', source)
        # Leading chip sits at the 16 px pad (x=32 after scale), before the title.
        self.assertIn("ui_fill(api, 32, 88, 48, 48, 24,", source)
        self.assertIn("ui_text(api, 32, 88, 48, 48, \"<\"", source)

    def test_long_title_does_not_overflow_the_bar(self) -> None:
        design = model.new_design("Bar")
        screen = model.active_screen(design)
        bar = model.new_component("ActionBar", 0, 28, "ActionBar1")
        bar.update({"text": "x" * 120, "items": "A|B|C|D"})
        screen["components"] = [bar]
        source = model.generate_c(design)
        # Every emitted x + w must stay inside the 720 px canvas.
        for line in source.splitlines():
            if "ui_text(api," not in line or "QEAF_TEXT_WEIGHT" not in line:
                continue
            parts = line.split("(", 1)[1].split(",")
            try:
                left_ = int(parts[1]); width_ = int(parts[3])
            except (IndexError, ValueError):
                continue
            self.assertLessEqual(left_ + width_, 720, line)


class ImageAndCartTests(unittest.TestCase):
    """The two components added for the product-list sample.

    `Image` used to paint a grey placeholder and `image_src` was declared but
    never read. Both now emit real geometry, so these tests pin the actual
    drawing rather than the field's existence.
    """

    def test_image_emits_a_blit_not_a_placeholder_label(self) -> None:
        design = model.new_design("Thumbs")
        screen = model.active_screen(design)
        screen["components"] = [model.new_component("Image", 24, 100, "Image1")]
        source = model.generate_c(design)
        self.assertIn("ui_image(api,", source)
        # The helper must reach blit_pixels; painting a rounded rect only
        # would look right in the IDE and be blank on the device.
        self.assertIn("api->blit_pixels", source)

    def test_every_image_style_maps_to_a_distinct_code(self) -> None:
        seen = {}
        for style in model.IMAGE_STYLES:
            design = model.new_design("S")
            image = model.new_component("Image", 24, 100, "Image1")
            image["image_style"] = style
            model.active_screen(design)["components"] = [image]
            source = model.generate_c(design)
            line = next(l for l in source.splitlines() if "ui_image(api," in l)
            index = line.split(",")[6].strip()
            self.assertNotIn(index, seen, f"{style} reuses style {index}")
            seen[index] = style
        self.assertEqual(len(seen), len(model.IMAGE_STYLES))

    def test_image_style_survives_normalisation(self) -> None:
        design = model.new_design("N")
        image = model.new_component("Image", 24, 100, "Image1")
        image["image_style"] = "dots"
        model.active_screen(design)["components"] = [image]
        again = model.normalise_design(design, "N")
        self.assertEqual(again["screens"][0]["components"][0]["image_style"], "dots")
        # Junk collapses to the default instead of leaking into the C.
        image["image_style"] = "nonsense"
        again = model.normalise_design(design, "N")
        self.assertEqual(again["screens"][0]["components"][0]["image_style"], "fade")

    def test_every_cart_gets_its_own_slot_in_drawing_order(self) -> None:
        design = model.new_design("Cart")
        screen = model.active_screen(design)
        screen["components"] = [
            model.new_component("CartButton", 10, 100, "CartButton1"),
            model.new_component("CartButton", 10, 200, "CartButton2"),
            model.new_component("CartButton", 10, 300, "CartButton3"),
        ]
        source = model.generate_c(design)
        for slot in (0, 1, 2):
            self.assertIn(f"vqeaf_cart_count[{slot}]", source)
        self.assertNotIn("vqeaf_cart_count[3]", source)

    def test_cart_seed_matches_the_designed_counts(self) -> None:
        # A zero-initialised array puts the symbols in .bss; more importantly
        # it makes every badge vanish on the device while the IDE still shows
        # them. The seed is what keeps the two frames equal.
        design = model.new_design("Seed")
        screen = model.active_screen(design)
        first = model.new_component("CartButton", 10, 100, "CartButton1")
        first["value"] = 3
        second = model.new_component("CartButton", 10, 200, "CartButton2")
        second["value"] = 0
        screen["components"] = [first, second]
        source = model.generate_c(design)
        self.assertIn("int vqeaf_cart_count[VQEAF_CART_SLOTS] = {3, 0};", source)

    def test_header_slot_count_matches_the_design(self) -> None:
        design = model.new_design("H")
        screen = model.active_screen(design)
        screen["components"] = [
            model.new_component("CartButton", 10, 100, "CartButton1"),
            model.new_component("CartButton", 10, 200, "CartButton2"),
        ]
        header = model.generate_header("", design)
        self.assertIn("#define VQEAF_CART_SLOTS 2", header)
        # A design with no cart button still needs a legal (if unused) array.
        bare = model.generate_header("", model.new_design("Bare"))
        self.assertIn("#define VQEAF_CART_SLOTS 1", bare)

    def test_badge_is_guarded_so_zero_draws_nothing(self) -> None:
        design = model.new_design("Badge")
        cart = model.new_component("CartButton", 10, 100, "CartButton1")
        model.active_screen(design)["components"] = [cart]
        source = model.generate_c(design)
        self.assertIn("if(vqeaf_cart_count[0] > 0) {", source)

    def test_labelled_layout_draws_its_caption(self) -> None:
        design = model.new_design("Label")
        cart = model.new_component("CartButton", 10, 100, "CartButton1")
        cart.update({"layout": "labelled", "text": "Gio"})
        model.active_screen(design)["components"] = [cart]
        source = model.generate_c(design)
        self.assertIn('"Gio"', source)

    def test_cart_and_image_are_mobile_components(self) -> None:
        # They belong in the mobile set, which is what the palette filters on.
        self.assertIn("CartButton", model.MOBILE_COMPONENT_TYPES)
        self.assertIn("Image", model.COMPONENT_TYPES)


class GeneratedCodeCompilesTests(unittest.TestCase):
    """Regressions for three defects that made Run show the wrong screen.

    Each case below failed for real before it was fixed, so the assertions are
    deliberately narrow: they pin the property, not the exact text.
    """

    def test_helpers_are_marked_unused_for_every_design(self) -> None:
        # A design made only of app bars and cards never calls ui_text, and the
        # SDK compiles with -Werror, so clang turned the unused static helper
        # into a hard build failure: "unused function 'ui_text'".
        design = model.new_design("Bare")
        screen = model.active_screen(design)
        screen["components"] = [
            model.new_component("AppBar", 0, 0, "AppBar1"),
            model.new_component("Card", 24, 104, "Card1"),
        ]
        source = model.generate_c(design)
        self.assertIn("__attribute__((unused))", source)
        for helper in ("ui_fill", "ui_surface", "ui_text"):
            self.assertIn(f"static QEAF_UNUSED inline void {helper}(", source)

    def test_text_uses_measured_line_height_not_em_size(self) -> None:
        # The engine's "em" is 25% smaller than Qt's, so centring on `size`
        # both shrank the glyphs and pushed every label a few pixels high.
        source = model.generate_c(model.new_design("Type"))
        self.assertIn("metrics.height", source)
        self.assertIn("y + (h - line_h) / 2", source)
        # Right alignment has to subtract the measured advance, not the em size.
        self.assertIn("x + w - metrics.width - pad", source)

    def test_label_carries_no_pad(self) -> None:
        # A Label box is a text box: the designer sizes it to the glyphs, so a
        # pad here silently eats the tail of longer titles. The canvas draws
        # labels with inset=0 and the generated C must agree, otherwise the
        # preview and the device disagree by 8 design px (16 at 720 width).
        design = model.new_design("Pad")
        design["screens"][0]["components"] = [
            model.new_component("Label", 44, 128, "Label1")
        ]
        source = model.generate_c(design)
        label_calls = [line for line in source.splitlines()
                       if "ui_text(api" in line and '"Label"' in line]
        self.assertEqual(len(label_calls), 1, label_calls)
        self.assertIn(", 0, 0);", label_calls[0])
        # The scale factor may still apply for other components, but never a
        # bare "px(" in the emitted C.
        self.assertNotIn("px(", source.split("static QEAF_UNUSED", 1)[1])

    def test_scale_factor_still_applies_to_other_pads(self) -> None:
        # Regression guard for the original bug this test family caught: a
        # hardcoded 8 px shifted text because the canvas is 2x the design.
        design = model.new_design("Scale")
        design["screens"][0]["components"] = [
            model.new_component("SectionHeader", 20, 146, "SectionHeader1")
        ]
        source = model.generate_c(design)
        header_calls = [line for line in source.splitlines()
                        if "ui_text(api" in line]
        # 360-wide design -> 720 canvas -> scale 2 -> pad 16.
        self.assertTrue(any(", 0, 16);" in line for line in header_calls),
                        header_calls)


class TemplateRendersDesignTests(unittest.TestCase):
    """The template must paint the generated design, not a hardcoded screen."""

    def test_template_entry_calls_the_generated_draw(self) -> None:
        root = ROOT / "template_qeapp_native"
        main_c = (root / "src" / "main.c").read_text(encoding="utf-8")
        self.assertIn('#include "ui_design.h"', main_c)
        self.assertIn("vqeaf_design_draw(", main_c)
        self.assertIn("vqeaf_design_screen_count()", main_c)
        # Paging needs a repaint, because the canvas keeps nothing between events.
        self.assertIn("on_input", main_c)
        # A stale hardcoded sample screen would silently win over the design.
        self.assertNotIn("Hello QEAPP", main_c)

    def test_template_ships_a_generated_design(self) -> None:
        root = ROOT / "template_qeapp_native"
        self.assertTrue((root / "design" / "ui.json").is_file())
        source = (root / "src" / "ui_design.c").read_text(encoding="utf-8")
        self.assertIn("vqeaf_design_draw", source)
        self.assertIn("vqeaf_design_screen_count", source)

    def test_template_grants_input_so_paging_works(self) -> None:
        # on_input is only called when the manifest grants input.receive.
        manifest = json.loads(
            (ROOT / "template_qeapp_native" / "manifest.json").read_text(encoding="utf-8"))
        self.assertIn("input.receive", manifest["permissions"])


class WindowCornerTests(unittest.TestCase):
    """The frameless window must have four rounded corners, not two.

    QSS `border-radius` paints a rounded border but does **not** clip child
    widgets. `#TitleBar` rounded its own top edge and nothing rounded the bottom,
    so the sidebar and content stack painted square over the two bottom corners.
    The fix is a widget mask on `#RootFrame`; these tests prove the mask exists,
    is symmetric, follows a resize, and is dropped when maximized.
    """

    @classmethod
    def setUpClass(cls) -> None:
        os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        from PySide6.QtWidgets import QApplication

        cls.app = QApplication.instance() or QApplication([])
        sys.path.insert(0, str(ROOT / "app"))

    @staticmethod
    def _controller():
        from PySide6.QtWidgets import QFrame, QVBoxLayout, QWidget

        from widgets.title_bar import CustomTitleBar
        from window_state import WindowStateController

        window = QWidget()
        layout = QVBoxLayout(window)
        layout.setContentsMargins(6, 6, 6, 6)
        frame = QFrame()
        frame.setObjectName("RootFrame")
        layout.addWidget(frame)
        title_bar = CustomTitleBar(window)
        window.resize(1080, 692)
        window.show()
        controller = WindowStateController(
            window=window,
            title_bar=title_bar,
            outer_layout=layout,
            root_frame=frame,
            normal_margin=6,
        )
        frame.resize(1068, 680)
        return window, frame, controller

    def test_all_four_corners_are_masked(self) -> None:
        from PySide6.QtCore import QPoint

        window, frame, controller = self._controller()
        try:
            controller._apply_rounded_corners(False)
            mask = frame.mask()
            self.assertFalse(mask.isEmpty(), "RootFrame has no mask; corners cannot round")
            width, height = frame.width(), frame.height()
            for point in (
                QPoint(0, 0),
                QPoint(width - 1, 0),
                QPoint(0, height - 1),
                QPoint(width - 1, height - 1),
            ):
                self.assertFalse(mask.contains(point), f"corner {point} was not clipped")
            for point in (
                QPoint(width // 2, height // 2),
                QPoint(width // 2, 0),
                QPoint(0, height // 2),
                QPoint(width - 1, height // 2),
            ):
                self.assertTrue(mask.contains(point), f"mask cut content at {point}")
        finally:
            window.close()

    def test_all_four_corners_cut_the_same_area(self) -> None:
        """Compare clipped *area* per corner, not a single edge row.

        Row-by-row inset probing drifts by a pixel because a rounded rect spans
        y in [0, height] while the last pixel row is `height - 1`, so the bottom
        chord is marginally wider. Area is the honest measurement: a square
        corner clips 0 pixels, a rounded one clips ~(4-pi)/4 * r^2.
        """
        from PySide6.QtCore import QPoint

        window, frame, controller = self._controller()
        try:
            controller._apply_rounded_corners(False)
            mask = frame.mask()
            box = 20
            width, height = frame.width(), frame.height()

            def clipped(origin_x: int, origin_y: int) -> int:
                return sum(
                    1
                    for y in range(origin_y, origin_y + box)
                    for x in range(origin_x, origin_x + box)
                    if not mask.contains(QPoint(x, y))
                )

            areas = {
                "top-left": clipped(0, 0),
                "top-right": clipped(width - box, 0),
                "bottom-left": clipped(0, height - box),
                "bottom-right": clipped(width - box, height - box),
            }
            for name, area in areas.items():
                self.assertGreater(area, 0, f"{name} corner is square (0 px clipped)")
            spread = max(areas.values()) - min(areas.values())
            self.assertLessEqual(
                spread, 8,
                f"corners are not uniform: {areas}",
            )
        finally:
            window.close()

    def test_mask_is_dropped_when_maximized(self) -> None:
        window, frame, controller = self._controller()
        try:
            controller._apply_rounded_corners(False)
            self.assertFalse(frame.mask().isEmpty())
            controller._apply_rounded_corners(True)
            self.assertTrue(
                frame.mask().isEmpty(),
                "a maximized window must not keep the rounded mask, or it clips the screen",
            )
        finally:
            window.close()

    def test_mask_follows_a_resize(self) -> None:
        from PySide6.QtCore import QPoint

        window, frame, controller = self._controller()
        try:
            controller._apply_rounded_corners(False)
            frame.resize(1400, 888)
            self.app.processEvents()
            mask = frame.mask()
            self.assertEqual(mask.boundingRect().size(), frame.size())
            self.assertFalse(mask.contains(QPoint(0, 0)))
            self.assertFalse(mask.contains(QPoint(0, frame.height() - 1)))
        finally:
            window.close()


class BlockLibraryTests(unittest.TestCase):
    """Prebuilt composite blocks (`BLOCKS` / `build_block`).

    A block is a recipe that expands into ordinary components, so it must obey
    every rule a hand-placed component does: known type, valid field types,
    inside the screen box, unique names. These tests exist because the first
    version passed `elevation="low"` while the inspector reads it as an int —
    the block looked fine in the palette and crashed on selection.
    """

    def _screen(self) -> dict:
        design = model.new_design("Blocks")
        return model.active_screen(design)

    def test_every_block_is_registered_with_metadata(self) -> None:
        self.assertTrue(model.BLOCKS, "no blocks registered")
        for block_id, spec in model.BLOCKS.items():
            self.assertIn(block_id, model.BLOCK_BUILDERS, "no builder for " + block_id)
            for field in ("label", "icon", "category", "summary", "params"):
                self.assertIn(field, spec, "%s missing %s" % (block_id, field))
            self.assertIn(spec["category"], model.BLOCK_CATEGORIES)

    def test_block_order_is_stable_and_complete(self) -> None:
        order = model.block_order()
        self.assertEqual(sorted(order), sorted(model.BLOCKS))
        self.assertEqual(len(order), len(set(order)))
        # Categories must be grouped: the palette relies on this to read as
        # sections rather than a flat alphabetical dump.
        rank = [model.BLOCK_CATEGORIES.index(model.BLOCKS[b]["category"]) for b in order]
        self.assertEqual(rank, sorted(rank))

    def test_every_block_expands_to_valid_components(self) -> None:
        for block_id in model.block_order():
            components = model.build_block(block_id)
            self.assertTrue(components, block_id + " expanded to nothing")
            for component in components:
                kind = component["type"]
                self.assertIn(kind, model.COMPONENT_TYPES,
                              "%s produced unknown type %r" % (block_id, kind))
                defaults = model.COMPONENT_TYPES[kind]["defaults"]
                for field, value in component.items():
                    if field in ("type", "name"):
                        continue
                    # A block must not invent a field, and must not change the
                    # Python type of an existing one (the inspector casts).
                    if field in defaults:
                        self.assertIsInstance(
                            value, type(defaults[field]),
                            "%s: %s.%s is %r, default is %r"
                            % (block_id, kind, field, value, defaults[field]))

    def test_blocks_do_not_overlap_within_a_section(self) -> None:
        # A container (Card, the status bar behind a nav bar) is *meant* to sit
        # under its children: the generator appends in order, so a card drawn
        # first is a background, not a collision. Only leaf-against-leaf
        # overlap is a defect.
        containers = {"Card", "Image"}
        # The home indicator is drawn inside the tab bar's bottom padding by
        # design (that is what the padding is for), so it is exempt explicitly
        # rather than by loosening the check for every pair.
        exempt = {("screen-chrome", "TabBar", "HomeIndicator")}
        for block_id in model.block_order():
            leaves = [(c["type"], c["x"], c["y"], c["w"], c["h"])
                      for c in model.build_block(block_id)
                      if c["type"] not in containers]
            for index, (kind, x, y, w, h) in enumerate(leaves):
                self.assertGreater(w, 0, block_id)
                self.assertGreater(h, 0, block_id)
                for other_kind, ox, oy, ow, oh in leaves[index + 1:]:
                    if (block_id, kind, other_kind) in exempt or (
                            block_id, other_kind, kind) in exempt:
                        continue
                    overlap = (x < ox + ow and ox < x + w
                               and y < oy + oh and oy < y + h)
                    self.assertFalse(
                        overlap,
                        "%s: %s overlaps %s" % (block_id, kind, other_kind))

    def test_insert_block_names_and_clamps(self) -> None:
        screen = self._screen()
        screen["components"] = []
        inserted = model.insert_block(screen, "settings-list", (0, 0))
        self.assertTrue(inserted)
        names = [c["name"] for c in screen["components"]]
        self.assertEqual(len(names), len(set(names)), "duplicate names")
        self.assertEqual(len(screen["components"]), len(inserted))
        for component in screen["components"]:
            self.assertLessEqual(component["x"] + component["w"], screen["width"] + 1)
            self.assertLessEqual(component["y"] + component["h"], screen["height"] + 1)

    def test_inserting_the_same_block_twice_keeps_names_unique(self) -> None:
        screen = self._screen()
        screen["components"] = []
        model.insert_block(screen, "settings-list", (0, 0))
        model.insert_block(screen, "settings-list", (0, 300))
        names = [c["name"] for c in screen["components"]]
        self.assertEqual(len(names), len(set(names)))
        self.assertGreater(len(names), 4)

    def test_unknown_block_and_parameter_are_errors(self) -> None:
        with self.assertRaises(ValueError):
            model.build_block("does-not-exist")
        with self.assertRaises(TypeError):
            model.build_block("settings-list", not_a_param=1)

    def test_block_origin_offsets_every_component(self) -> None:
        base = model.build_block("empty-state", (0, 0))
        moved = model.build_block("empty-state", (40, 100))
        self.assertEqual(len(base), len(moved))
        for a, b in zip(base, moved):
            self.assertEqual(b["x"] - a["x"], 40)
            self.assertEqual(b["y"] - a["y"], 100)

    def test_product_list_block_carries_the_sample_structure(self) -> None:
        components = model.build_block("product-list", (0, 0), rows=2)
        kinds = [c["type"] for c in components]
        self.assertEqual(kinds.count("Card"), 2)
        self.assertEqual(kinds.count("CartButton"), 2)
        self.assertEqual(kinds.count("Image"), 2)
        # Three labels per row: title, description, price.
        self.assertEqual(kinds.count("Label"), 6)
        styles = {c["image_style"] for c in components if c["type"] == "Image"}
        self.assertEqual(len(styles), 2, "rows should not all use one style")

    def test_product_list_block_reproduces_the_sample_grid(self) -> None:
        """The block is advertised as the sample's shape, so it must be that shape.

        Not a style comment: the first version subtracted ``margin`` from the
        card width without adding it to the card x, so the rows sat 16 px left
        of centre and did not line up with the search bar above them; the row
        pitch was 84 instead of 96 as well. Both survived the structural test
        above, which only counted component types. Comparing against the real
        design file is what makes the claim checkable.
        """
        sample = ROOT / "examples" / "productlist-qeapp" / "design" / "ui.json"
        if not sample.is_file():
            self.skipTest("sample design is not present")
        design = json.loads(sample.read_text(encoding="utf-8"))
        screen = design["screens"][0]
        sample_cards = [c for c in screen["components"] if c["type"] == "Card"]
        buyer_types = ("Card", "Image", "CartButton")

        def grid(components, offset_y):
            # Only the types whose box does not depend on the placeholder text:
            # labels size to their content, so their width is not comparable.
            return sorted((c["type"], c["x"], c["y"] + offset_y, c["w"], c["h"])
                          for c in components if c["type"] in buyer_types)

        origin_y = min(c["y"] for c in sample_cards)
        expected = grid(screen["components"], 0)
        actual = grid(model.build_block("product-list", (0, 0), rows=len(sample_cards)),
                      origin_y)
        self.assertEqual(actual, expected,
                         "product-list block no longer matches the sample grid")

    def test_blocks_compile_to_c(self) -> None:
        design = model.new_design("AllBlocks")
        screen = model.active_screen(design)
        screen["components"] = []
        for block_id in model.block_order():
            model.insert_block(screen, block_id, (0, 0))
        source = model.generate_c(model.normalise_design(design, "AllBlocks"))
        self.assertIn("vqeaf_design_draw", source)
        self.assertIn("ui_image(", source)
        self.assertIn("vqeaf_cart_count", source)


class ComponentDocTests(unittest.TestCase):
    """`docs/COMPONENTS.md` is generated from the model, so it must match it.

    A component reference rots the moment a default changes, and a stale
    reference is worse than none because it is believed. The docs carry a
    generated block; this compares it against the live registry.
    """

    DOC = ROOT / "docs" / "COMPONENTS.md"

    def test_doc_exists(self) -> None:
        self.assertTrue(self.DOC.is_file(), "docs/COMPONENTS.md is missing")

    def test_doc_lists_every_component(self) -> None:
        text = self.DOC.read_text(encoding="utf-8")
        for kind in model.COMPONENT_TYPES:
            self.assertIn("### `%s`" % kind, text, "docs/COMPONENTS.md lacks " + kind)

    def test_doc_component_count_matches_model(self) -> None:
        text = self.DOC.read_text(encoding="utf-8")
        self.assertIn("%d thành phần" % len(model.COMPONENT_TYPES), text)
        self.assertIn("%d khối" % len(model.BLOCKS), text)


class EnvironmentDetectTests(unittest.TestCase):
    """The first-run wizard must not cry "missing" inside a packaged build.

    `_detect_python_deps` probed `find_spec` for PySide6/QtAwesome/
    cryptography. In a frozen build `cryptography` is only bundled into the SDK
    host, not the GUI, so every packaged install opened the wizard claiming a
    component was missing — and offered a remedy (`VQEAFEngine.exe -m pip`)
    that cannot work on a frozen exe. Nothing in the GUI imports cryptography;
    signing uses stdlib `secrets`.
    """

    def _with_unresolvable_modules(self):
        """Make `find_spec` report nothing, like a frozen bundle's internals.

        Without this the test is vacuous: the developer venv has all three
        packages installed, so `find_spec` succeeds and the frozen branch is
        never the thing under test. In a real packaged build `cryptography`
        genuinely cannot be found, which is what produced the false warning.
        """
        import importlib.util

        real = importlib.util.find_spec

        def fake(name, *args, **kwargs):
            return None

        importlib.util.find_spec = fake
        return real

    def test_frozen_build_reports_dependencies_satisfied(self) -> None:
        import importlib.util

        import environment_spec

        had = hasattr(sys, "frozen")
        previous = getattr(sys, "frozen", None)
        real = self._with_unresolvable_modules()
        sys.frozen = True
        try:
            self.assertTrue(
                environment_spec._detect_python_deps(),
                "a frozen build carries its own interpreter and packages",
            )
        finally:
            sys.frozen = previous if had else None
            if not had:
                del sys.frozen
            importlib.util.find_spec = real

    def test_source_run_still_probes_the_dependencies(self) -> None:
        import importlib.util

        import environment_spec

        if getattr(sys, "frozen", False):
            self.skipTest("cannot probe the source path inside a frozen build")
        real = self._with_unresolvable_modules()
        try:
            self.assertFalse(
                environment_spec._detect_python_deps(),
                "the source path must still report a genuinely absent package",
            )
        finally:
            importlib.util.find_spec = real


class ExampleProjectDriftTests(unittest.TestCase):
    """The shipped example must not drift from its own design JSON.

    `design/ui.json` is the source of truth and `src/ui_design.c` is generated
    from it. Editing the JSON by script — which is how the status bar was
    migrated to the ROM layout — leaves the C untouched, because only the
    designer's save path regenerates it. The virtual machine then compiles and
    draws the old bar while the designer canvas draws the new one, which looks
    like a VM bug and is not one. Pinning the two files together makes that
    silent drift impossible.
    """

    def test_example_generated_c_matches_its_design(self) -> None:
        project = ROOT / "examples" / "productlist-qeapp"
        design_path = project / "design" / "ui.json"
        source_path = project / "src" / "ui_design.c"
        if not design_path.is_file() or not source_path.is_file():
            self.skipTest("example project not present")

        design = model.load_design(design_path, "ProductList")
        design = model.normalise_design(design, "ProductList")
        expected = model.generate_c(design)
        actual = source_path.read_text(encoding="utf-8")
        self.assertEqual(
            expected, actual,
            "src/ui_design.c is stale: regenerate it from design/ui.json",
        )

    def test_example_has_no_drawn_status_bar(self) -> None:
        """The OS draws the bar now, so the example must not paint its own."""
        source_path = ROOT / "examples" / "productlist-qeapp" / "src" / "ui_design.c"
        if not source_path.is_file():
            self.skipTest("example project not present")
        source = source_path.read_text(encoding="utf-8")
        self.assertNotIn('"05:00"', source, "the old bar clock is gone")
        self.assertNotIn("ui_fill(api, 0, 0, 720, 48", source, "no 24 dp bar band")
        self.assertNotIn("ui_fill(api, 0, 0, 720, 56", source, "no 28 px iOS bar")
        self.assertNotIn('"5G"', source, "the ROM bar carries no carrier label")


class GeneratedCodeSyncTests(unittest.TestCase):
    """A build must never compile a design file older than the design JSON.

    The designer exports only from its own dirty state, so a JSON edited outside
    the app never reaches the generated C. `sync_generated_code` closes that gap
    at build time, and these tests pin its three behaviours.
    """

    def _project(self, root: Path, design: dict) -> Path:
        (root / "design").mkdir(parents=True, exist_ok=True)
        (root / "src").mkdir(parents=True, exist_ok=True)
        model.save_design(root / "design" / "ui.json", design)
        return root

    def test_rewrites_a_stale_generated_file(self) -> None:
        design = model.new_design("Demo")
        with tempfile.TemporaryDirectory() as tmp:
            root = self._project(Path(tmp), design)
            source = root / "src" / "ui_design.c"
            source.write_text("/* stale build */\n", encoding="utf-8")

            self.assertTrue(model.sync_generated_code(root, "Demo"))

            expected = model.generate_c(model.normalise_design(design, "Demo"))
            self.assertEqual(source.read_text(encoding="utf-8"), expected)

    def test_leaves_a_current_file_alone(self) -> None:
        design = model.new_design("Demo")
        with tempfile.TemporaryDirectory() as tmp:
            root = self._project(Path(tmp), design)
            model.write_export(design, root)
            source = root / "src" / "ui_design.c"
            before = source.stat().st_mtime_ns

            self.assertFalse(model.sync_generated_code(root, "Demo"))
            self.assertEqual(source.stat().st_mtime_ns, before)

    def test_project_without_a_design_is_a_no_op(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            self.assertFalse(model.sync_generated_code(Path(tmp), "Demo"))


if __name__ == "__main__":
    unittest.main()