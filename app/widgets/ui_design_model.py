"""Data model and C code generation for the VQEAF UI Designer.

The designer stores a small, versioned JSON document under design/ui.json.
It intentionally stays independent from Qt so the generator can be tested
without starting a GUI. Coordinates are logical pixels on the design screen. The native QEAF canvas
is 720x1560; other aspect ratios are uniformly scaled and centered so the
design never stretches on one axis.
"""
from __future__ import annotations

import copy
import json
import math
import re
from pathlib import Path
from typing import Any

from .ui_design_tokens import (
    ACTION_BAR_HEIGHT,
    ACTION_BAR_PAD_X,
    BUTTON_SIZE_ORDER,
    DEFAULT_BUTTON_SIZE,
    RADIUS_2XL,
    RADIUS_LG,
    RADIUS_MD,
    SCREEN_MARGIN,
    SPACE_2XS,
    SPACE_2XL,
    SPACE_LG,
    SPACE_MD,
    SPACE_SM,
    SPACE_XS,
    STATUS_BAR_HEIGHT,
    TYPE_BODY,
    TYPE_CAPTION,
    TYPE_FOOTNOTE,
    TYPE_SUBHEAD,
    TYPE_TITLE,
    action_bar_metrics,
    button_metrics,
    button_size_for_height,
)

DESIGN_FORMAT = "vqeaf-ui-design"
DESIGN_VERSION = 1
DESIGN_RELATIVE = Path("design") / "ui.json"
DEFAULT_WIDTH = 360
DEFAULT_HEIGHT = 780
TARGET_WIDTH = 720
TARGET_HEIGHT = 1560

# Font ids come from fonts/font_catalog.json. The list below is only a guard so
# this module stays Qt-free and testable on its own; font_manager is consulted
# first and wins whenever it is importable.
FONT_IDS = (
    "google-sans-flex",
    "roboto",
    "ubuntu",
    "kanit",
    "prompt",
    "bitcount-single",
    "montserrat",
    "tiktok-sans",
    "noto-sans-cuneiform",
    "be-vietnam-pro",
    "inter",
    "open-sans",
    "noto-sans",
    "oswald",
    "playfair-display",
)
DEFAULT_FONT_ID = "ubuntu"


def known_font_ids() -> tuple[str, ...]:
    try:  # pragma: no cover - depends on the bundled catalog being present
        from font_manager import font_id_choices
    except ImportError:
        return FONT_IDS
    ids = font_id_choices()
    return ids or FONT_IDS


def default_font_id() -> str:
    try:  # pragma: no cover
        from font_manager import catalog_default
    except ImportError:
        return DEFAULT_FONT_ID
    return catalog_default() or DEFAULT_FONT_ID


def design_font(design: dict[str, Any] | None) -> str:
    """Font id stored on a design document, always a valid catalog id."""
    value = str((design or {}).get("font") or "").strip().lower()
    ids = known_font_ids()
    return value if value in ids else default_font_id()


def apply_font_to_manifest(project_root: str | Path, font_id: str) -> bool:
    """Write ``"font": <id>`` into the project manifest so the build reads it.

    Returns False when the manifest is missing, unreadable, or is not a QEAPP
    manifest; the design still keeps the choice so the next save can retry.
    """
    manifest_path = Path(project_root) / "manifest.json"
    try:
        raw = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return False
    if not isinstance(raw, dict):
        return False
    resolved = str(font_id or "").strip().lower()
    if resolved not in known_font_ids():
        resolved = default_font_id()
    if raw.get("font") == resolved:
        return True
    raw["font"] = resolved
    temporary = manifest_path.with_name(manifest_path.name + ".tmp")
    try:
        temporary.write_text(json.dumps(raw, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
        temporary.replace(manifest_path)
    except OSError:
        return False
    return True

MOBILE_COMPONENT_TYPES = (
    "NavigationBar",
    "ActionBar",
    "SearchBar",
    "SectionHeader",
    "ListRow",
    "CartButton",
    "TabBar",
    "HomeIndicator",
)

# Thumbnail patterns the generator can synthesise (see Image generation).
IMAGE_STYLES = ("fade", "stripes", "vertical", "dots")

# Cart button arrangements: icon-only pill, or pill plus caption.
CART_LAYOUTS = ("compact", "labelled")

_LEGACY_PREFIX = "i" + "OS"
LEGACY_COMPONENT_TYPES = {f"{_LEGACY_PREFIX}{kind}": kind for kind in MOBILE_COMPONENT_TYPES}


def strip_legacy_component_title(value: Any) -> str:
    """Bỏ tiền tố cũ khỏi tên thành phần, giữ nguyên số thứ tự."""
    text = str(value or "")
    for legacy, canonical in LEGACY_COMPONENT_TYPES.items():
        if text == legacy:
            return canonical
        if text.startswith(legacy) and text[len(legacy):].isdigit():
            return canonical + text[len(legacy):]
    return text


COMPONENT_TYPES: dict[str, dict[str, Any]] = {
    # Mobile-style building blocks modelled after the Homo-OS application UI.
    "NavigationBar": {
        "label": "Nav Bar",
        "icon": "fa5s.chevron-left",
        "defaults": {
            "x": 0, "y": 28, "w": 360, "h": 52,
            "text": "Settings", "subtitle": "Back", "badge": "Edit",
            "bg": "#F2F2F7", "fg": "#111114", "color": "#007AFF",
            "font_size": 20, "bold": True,
        },
    },
    "SearchBar": {
        "label": "Search",
        "icon": "fa5s.search",
        "defaults": {
            "x": 16, "y": 92, "w": 328, "h": 38,
            "text": "Search",
            "bg": "#E3E3E8", "fg": "#8E8E93", "color": "#8E8E93",
            "radius": 10, "font_size": 14,
        },
    },
    "SectionHeader": {
        "label": "Section",
        "icon": "fa5s.header",
        "defaults": {
            "x": 20, "y": 140, "w": 320, "h": 22,
            "text": "GENERAL", "color": "#6C6C70",
            "font_size": 12, "bold": True,
        },
    },
    "ListRow": {
        "label": "List Row",
        "icon": "fa5s.list",
        "defaults": {
            "x": 16, "y": 168, "w": 328, "h": 56,
            "text": "Wi-Fi", "subtitle": "HomeNet",
            "badge": "W", "badge_color": "#007AFF",
            "bg": "#FFFFFF", "fg": "#111114", "color": "#34C759",
            "font_size": 16, "radius": 14,
            "chevron": True, "toggle": False, "divider": True, "checked": False,
        },
    },
    "TabBar": {
        "label": "Tab Bar",
        "icon": "fa5s.window-maximize",
        "defaults": {
            "x": 0, "y": 718, "w": 360, "h": 62,
            "text": "General|Display|Sound|Privacy", "value": 0,
            "bg": "#F9F9FB", "fg": "#8E8E93", "color": "#007AFF",
            "font_size": 10,
        },
    },
    "HomeIndicator": {
        "label": "Home Bar",
        "icon": "fa5s.minus",
        "defaults": {
            "x": 120, "y": 766, "w": 120, "h": 5,
            "bg": "#111114", "radius": 3,
        },
    },
    "AppBar": {
        "label": "App Bar",
        "icon": "fa5s.bars",
        "defaults": {
            "x": 0, "y": 0, "w": 360, "h": 72,
            "text": "Ứng dụng", "subtitle": "Thiết kế bằng VQEAFEngine",
            "bg": "#0B57D0", "fg": "#FFFFFF",
        },
    },
    "Label": {
        "label": "Label",
        "icon": "fa5s.font",
        "defaults": {
            "x": 24, "y": 112, "w": 312, "h": 36,
            "text": "Label", "color": "#1B1B1F", "font_size": 22,
            "bold": False, "align": "left",
        },
    },
    "Button": {
        "label": "Button",
        "icon": "fa5s.mouse-pointer",
        "defaults": {
            "x": 24, "y": 200, "w": 312, "h": 50,
            "text": "Button", "bg": "#0B57D0", "fg": "#FFFFFF", "filled": True,
            # ``size`` selects a rung of ui_design_tokens.BUTTON_SIZES, which
            # then drives height, radius and label size together. "custom"
            # means the geometry is whatever the user dragged, which is the
            # pre-token behaviour and stays the default so existing designs
            # open with identical numbers.
            "size": "custom",
        },
    },
    "TextBox": {
        "label": "Text Box",
        "icon": "fa5s.i-cursor",
        "defaults": {
            "x": 24, "y": 270, "w": 312, "h": 52,
            "text": "Nhập văn bản…", "bg": "#FFFFFF", "fg": "#5F6368",
        },
    },
    "CheckBox": {
        "label": "Check Box",
        "icon": "fa5s.check-square",
        "defaults": {
            "x": 24, "y": 344, "w": 312, "h": 32,
            "text": "Tùy chọn", "checked": True, "color": "#1B1B1F",
        },
    },
    "Switch": {
        "label": "Switch",
        "icon": "fa5s.toggle-on",
        "defaults": {
            "x": 24, "y": 392, "w": 56, "h": 32,
            "checked": True, "bg": "#0B57D0", "fg": "#FFFFFF",
        },
    },
    "Slider": {
        "label": "Slider",
        "icon": "fa5s.sliders-h",
        "defaults": {
            "x": 24, "y": 440, "w": 312, "h": 32,
            "value": 60, "bg": "#D9DDE4", "color": "#0B57D0",
        },
    },
    "Card": {
        "label": "Card",
        "icon": "fa5s.square",
        "defaults": {
            "x": 24, "y": 104, "w": 312, "h": 164,
            "bg": "#FFFFFF", "radius": 18, "elevation": 1,
        },
    },
    "Divider": {
        "label": "Divider",
        "icon": "fa5s.minus",
        "defaults": {
            "x": 24, "y": 500, "w": 312, "h": 2, "bg": "#DADCE0",
        },
    },
    "Progress": {
        "label": "Progress",
        "icon": "fa5s.tasks",
        "defaults": {
            "x": 24, "y": 520, "w": 312, "h": 8,
            "value": 45, "bg": "#E3E8EF", "color": "#0B57D0",
        },
    },
    "Image": {
        "label": "Image",
        "icon": "fa5s.image",
        "defaults": {
            "x": 24, "y": 552, "w": 312, "h": 132,
            "bg": "#EEF2F7", "color": "#8A95AD", "text": "Image", "image_src": "",
            # The native ABI has no image decoder, so a thumbnail is
            # synthesised: two colours and a pattern, blitted as RGB565.
            # "image_style" picks the gradient; "color" is the far colour.
            "image_style": "fade",
        },
    },
    "CartButton": {
        "label": "Cart Button",
        "icon": "fa5s.shopping-cart",
        "defaults": {
            "x": 268, "y": 96, "w": 68, "h": 44,
            "text": "Giỏ hàng", "bg": "#0B57D0", "fg": "#FFFFFF",
            "color": "#FFFFFF", "font_size": 13, "radius": 22,
            "value": 0, "bold": False,
            # "compact" draws the round icon-only button; "labelled" adds the
            # caption underneath, which is what a list row usually wants.
            "layout": "compact",
        },
    },
    "Spacer": {
        "label": "Spacer",
        "icon": "fa5s.arrows-alt-v",
        "defaults": {"x": 24, "y": 700, "w": 312, "h": 24},
    },
    "ActionBar": {
        "label": "Action Bar",
        "icon": "fa5s.window-maximize",
        "defaults": {
            # Measured from the "Action bar size guide": a 56 px drawn band
            # holding a 48 px content row, so the last 4 px at each edge are
            # tap area rather than drawing area.
            "x": 0, "y": 28, "w": 360, "h": 56,
            "text": "Home", "bg": "#017AFF", "fg": "#FFFFFF",
            "color": "#FFFFFF", "font_size": 18, "bold": True,
            # "|" separates icon slots: a leading "back" glyph, the title, then
            # trailing glyphs. One letter each, drawn as a rounded chip, since
            # the ABI has no icon font.
            "items": "<|H|S|", "value": 0,
            "touch": True,
        },
    },
}

SCREEN_DEFAULTS: dict[str, Any] = {
    "width": DEFAULT_WIDTH,
    "height": DEFAULT_HEIGHT,
    "background": "#F8FAFD",
    "title": "Màn hình",
    "light": True,
}

COLOR_RE = re.compile(r"^#[0-9A-Fa-f]{6}$")

# Kích thước màn hình logic của QEAPP. Canvas phía runtime luôn là 720×1560;
# khi tỉ lệ thiết kế khác tỉ lệ đích, phần vẽ được thu phóng ĐỒNG NHẤT và căn
# giữa (letterbox) thay vì kéo giãn theo từng trục.
DEVICE_PRESETS: tuple[dict[str, Any], ...] = (
    {"key": "phone_9_19_5", "label": "Điện thoại · 9:19.5", "width": 360, "height": 780},
    {"key": "phone_9_16", "label": "Điện thoại · 9:16", "width": 360, "height": 640},
    {"key": "phone_9_21", "label": "Điện thoại · 9:21", "width": 360, "height": 840},
    {"key": "ipad_5_3", "label": "iPad · 5:3", "width": 800, "height": 480},
    {"key": "tablet_3_4", "label": "Máy tính bảng · 3:4", "width": 480, "height": 640},
    {"key": "tablet_4_3", "label": "Máy tính bảng · 4:3", "width": 640, "height": 480},
    {"key": "square_1_1", "label": "Vuông · 1:1", "width": 480, "height": 480},
    {"key": "wide_16_9", "label": "Màn hình ngang · 16:9", "width": 640, "height": 360},
    {"key": "qeaf_native", "label": "QEAF gốc · 720×1560", "width": 720, "height": 1560},
)
SCREEN_MIN_WIDTH = 240
SCREEN_MAX_WIDTH = 800
SCREEN_MIN_HEIGHT = 320
SCREEN_MAX_HEIGHT = 1800


def ratio_label(width: int, height: int) -> str:
    """Return a compact, human-readable ratio such as 9:19.5."""
    width = max(1, int(width))
    height = max(1, int(height))
    actual = height / width
    for label, reference in (
        ("9:19.5", 19.5 / 9),
        ("9:21", 21 / 9),
        ("9:16", 16 / 9),
        ("5:3", 3 / 5),
        ("3:4", 4 / 3),
        ("4:3", 3 / 4),
        ("1:1", 1.0),
        ("16:9", 9 / 16),
    ):
        if abs(actual - reference) <= 0.012:
            return label
    divisor = math.gcd(width, height)
    left = width // divisor
    right = height // divisor
    if right > 40:
        return f"1:{actual:.2f}".replace(".", ",")
    return f"{left}:{right}"


def screen_transform(screen: dict[str, Any]) -> dict[str, float]:
    """Map a logical screen rect into the fixed 720×1560 QEAPP canvas.

    A single scale factor is used on both axes, so a design with any aspect
    ratio keeps its proportions. The result is centered and the surrounding
    area is painted with the screen background.
    """
    width = max(1, int(screen.get("width", DEFAULT_WIDTH)))
    height = max(1, int(screen.get("height", DEFAULT_HEIGHT)))
    scale = min(TARGET_WIDTH / width, TARGET_HEIGHT / height)
    draw_width = max(1, int(round(width * scale)))
    draw_height = max(1, int(round(height * scale)))
    return {
        "left": float((TARGET_WIDTH - draw_width) // 2),
        "top": float((TARGET_HEIGHT - draw_height) // 2),
        "width": float(draw_width),
        "height": float(draw_height),
        "scale": float(scale),
    }


def screen_preset_for(width: int, height: int) -> str:
    for preset in DEVICE_PRESETS:
        if int(preset["width"]) == int(width) and int(preset["height"]) == int(height):
            return str(preset["key"])
    return "custom"


def unique_component_name(screen: dict[str, Any], base: str) -> str:
    used = {str(item.get("name") or "") for item in screen.get("components", [])}
    stem = _name(base, "Component")
    candidate = stem
    index = 2
    while candidate in used:
        candidate = f"{stem}{index}"
        index += 1
    return candidate


def clamp_component(component: dict[str, Any], screen: dict[str, Any]) -> None:
    width = max(8, int(screen.get("width", DEFAULT_WIDTH)))
    height = max(2, int(screen.get("height", DEFAULT_HEIGHT)))
    component["x"] = max(0, min(int(component.get("x", 0)), max(0, width - 8)))
    component["y"] = max(0, min(int(component.get("y", 0)), max(0, height - 2)))
    component["w"] = max(8, min(int(component.get("w", 120)), max(8, width - int(component["x"]))))
    component["h"] = max(2, min(int(component.get("h", 40)), max(2, height - int(component["y"]))))


def resize_screen(
    design: dict[str, Any],
    screen_name: str,
    width: int,
    height: int,
    *,
    scale_layout: bool = True,
) -> dict[str, Any]:
    """Resize one design screen and optionally remap its children.

    ``scale_layout`` remaps each component by the horizontal/vertical ratio so
    the composition keeps its relative placement when switching device aspect
    ratios. Font sizes use the smaller ratio to stay inside their boxes.
    """
    screen = screen_by_name(design, screen_name)
    old_width = max(1, int(screen.get("width", DEFAULT_WIDTH)))
    old_height = max(1, int(screen.get("height", DEFAULT_HEIGHT)))
    new_width = max(SCREEN_MIN_WIDTH, min(SCREEN_MAX_WIDTH, int(width)))
    new_height = max(SCREEN_MIN_HEIGHT, min(SCREEN_MAX_HEIGHT, int(height)))
    factor_x = new_width / old_width
    factor_y = new_height / old_height
    if scale_layout and (new_width != old_width or new_height != old_height):
        font_factor = min(factor_x, factor_y)
        for component in screen.get("components", []):
            component["x"] = int(round(int(component.get("x", 0)) * factor_x))
            component["y"] = int(round(int(component.get("y", 0)) * factor_y))
            component["w"] = int(round(int(component.get("w", 1)) * factor_x))
            component["h"] = int(round(int(component.get("h", 1)) * factor_y))
            if "font_size" in component:
                component["font_size"] = max(8, int(round(int(component.get("font_size", 20)) * font_factor)))
            if "radius" in component:
                component["radius"] = max(0, int(round(int(component.get("radius", 0)) * font_factor)))
            clamp_component(component, {"width": new_width, "height": new_height})
    screen["width"] = new_width
    screen["height"] = new_height
    if not scale_layout:
        for component in screen.get("components", []):
            clamp_component(component, screen)
    return screen


def set_active_screen(design: dict[str, Any], name: str) -> None:
    if any(screen.get("name") == name for screen in design.get("screens", [])):
        design["active_screen"] = name


def _colour(value: Any, fallback: str) -> str:
    text = str(value or "").strip()
    return text.upper() if COLOR_RE.match(text) else fallback


def _clamp(value: Any, low: int, high: int, fallback: int) -> int:
    try:
        number = int(value)
    except (TypeError, ValueError):
        return fallback
    return max(low, min(high, number))


def _name(value: Any, fallback: str, max_length: int = 48) -> str:
    text = " ".join(str(value or "").split()).strip()
    return text[:max_length] or fallback


def new_component(kind: str, x: int, y: int, name: str) -> dict[str, Any]:
    kind = LEGACY_COMPONENT_TYPES.get(kind, kind)
    if kind not in COMPONENT_TYPES:
        raise ValueError(f"Unknown component type: {kind}")
    component = copy.deepcopy(COMPONENT_TYPES[kind]["defaults"])
    component.update({"type": kind, "name": name, "x": int(x), "y": int(y), "visible": True})
    return component


def apply_button_size(component: dict[str, Any], size: str, *, resize_width: bool = False) -> dict[str, Any]:
    """Snap a Button component onto one rung of the size ladder.

    Height, label size and corner radius come from the ladder together, which
    is the point of the token set: a "lg" button is 52 px tall with a 20 px
    radius everywhere, instead of whatever the drag produced. Width is left
    alone unless ``resize_width`` is set, because a designer usually wants to
    keep a stretched button full-width while only changing its height.
    """
    if str(component.get("type") or "") != "Button":
        return component
    key = str(size or "").lower()
    if key not in BUTTON_SIZE_ORDER:
        component["size"] = "custom"
        return component
    metrics = button_metrics(key)
    component["size"] = key
    component["h"] = int(metrics["h"])
    component["radius"] = int(metrics["radius"])
    component["font_size"] = int(metrics["font"])
    if resize_width:
        component["w"] = max(int(component.get("w", 1)), 8)
    return component


def screen_by_name(design: dict[str, Any], name: str) -> dict[str, Any]:
    for screen in design.get("screens", []):
        if screen.get("name") == name:
            return screen
    return design["screens"][0]


def active_screen(design: dict[str, Any]) -> dict[str, Any]:
    return screen_by_name(design, str(design.get("active_screen") or ""))


def new_design(project_name: str = "Ứng dụng") -> dict[str, Any]:
    screen = _normalise_screen({
        "name": "Screen1",
        "title": project_name,
        "width": DEFAULT_WIDTH,
        "height": DEFAULT_HEIGHT,
        "background": "#F8FAFD",
        "light": True,
        "components": [
            new_component("AppBar", 0, 0, "AppBar1"),
            new_component("Card", 24, 104, "Card1"),
            new_component("Label", 44, 128, "Label1"),
            new_component("Label", 44, 178, "Label2"),
            new_component("Button", 44, 224, "Button1"),
        ],
    }, 0)
    components = screen["components"]
    components[0].update({"text": project_name, "subtitle": "Thiết kế giao diện kéo thả"})
    components[1].update({"h": 180})
    components[2].update({"text": "Chào mừng!", "font_size": 28, "bold": True,
                          "w": 272, "h": 38, "y": 128})
    components[3].update({"text": "Kéo thành phần từ Palette vào màn hình.",
                          "font_size": 15, "w": 272, "h": 32, "y": 174})
    components[4].update({"text": "Bắt đầu", "w": 272, "h": 48, "y": 226})
    return {
        "format": DESIGN_FORMAT,
        "version": DESIGN_VERSION,
        "font": default_font_id(),
        "active_screen": "Screen1",
        "screens": [screen],
    }


def _normalise_component(raw: dict[str, Any], screen: dict[str, Any], index: int) -> dict[str, Any] | None:
    kind = str(raw.get("type") or "")
    kind = LEGACY_COMPONENT_TYPES.get(kind, kind)
    if kind not in COMPONENT_TYPES:
        return None
    default_name = f"{kind}{index + 1}"
    base = new_component(kind, 0, 0, str(raw.get("name") or default_name))
    for key, value in raw.items():
        if key in base or key == "name":
            base[key] = value
    base["type"] = kind
    base["name"] = _name(strip_legacy_component_title(base.get("name")), default_name)
    base["x"] = _clamp(base.get("x"), 0, max(0, int(screen["width"]) - 8), 0)
    base["y"] = _clamp(base.get("y"), 0, max(0, int(screen["height"]) - 8), 0)
    base["w"] = _clamp(base.get("w"), 8, max(8, int(screen["width"])), 120)
    base["h"] = _clamp(base.get("h"), 2, max(2, int(screen["height"])), 40)
    base["w"] = min(int(base["w"]), max(8, int(screen["width"]) - int(base["x"])))
    base["h"] = min(int(base["h"]), max(2, int(screen["height"]) - int(base["y"])))
    base["visible"] = bool(base.get("visible", True))
    if "text" in base:
        base["text"] = str(base.get("text") or "")[:2000]
    if "subtitle" in base:
        base["subtitle"] = str(base.get("subtitle") or "")[:500]
    if "badge" in base:
        base["badge"] = str(base.get("badge") or "")[:4]
    if "font_size" in base:
        base["font_size"] = _clamp(base.get("font_size"), 8, 96, 22)
    if "radius" in base:
        base["radius"] = _clamp(base.get("radius"), 0, 80, 18)
    if "elevation" in base:
        base["elevation"] = _clamp(base.get("elevation"), 0, 3, 1)
    if "value" in base:
        base["value"] = _clamp(base.get("value"), 0, 100, 50)
    if "align" in base:
        base["align"] = str(base.get("align") or "left").lower()
        if base["align"] not in {"left", "center", "right"}:
            base["align"] = "left"
    for key, fallback in (("color", "#1B1B1F"), ("bg", "#FFFFFF"), ("fg", "#FFFFFF"),
                          ("badge_color", "#007AFF")):
        if key in base:
            base[key] = _colour(base.get(key), fallback)
    if "filled" in base:
        base["filled"] = bool(base.get("filled"))
    if "checked" in base:
        base["checked"] = bool(base.get("checked"))
    if "bold" in base:
        base["bold"] = bool(base.get("bold"))
    for key in ("chevron", "toggle", "divider", "wifi", "charging"):
        if key in base:
            base[key] = bool(base.get(key))
    if "signals" in base:
        # The launcher draws four bars; anything past four would fall outside
        # the icon block, so the count is clamped rather than trusted.
        base["signals"] = _clamp(base.get("signals"), 0, 4, 4)
    if "size" in base:
        # Only an exact ladder rung survives; anything else collapses to
        # "custom" so a stale design never silently resizes on load.
        value = str(base.get("size") or "").lower()
        base["size"] = value if value in BUTTON_SIZE_ORDER else "custom"
    if "items" in base:
        base["items"] = str(base.get("items") or "")[:48]
    if "touch" in base:
        base["touch"] = bool(base.get("touch", True))
    if "image_style" in base:
        style = str(base.get("image_style") or "fade").lower()
        base["image_style"] = style if style in IMAGE_STYLES else "fade"
    if "layout" in base:
        layout = str(base.get("layout") or "compact").lower()
        base["layout"] = layout if layout in CART_LAYOUTS else "compact"
    return base


def _normalise_screen(raw: dict[str, Any], index: int) -> dict[str, Any]:
    raw = raw if isinstance(raw, dict) else {}
    width = _clamp(raw.get("width"), SCREEN_MIN_WIDTH, SCREEN_MAX_WIDTH, DEFAULT_WIDTH)
    height = _clamp(raw.get("height"), SCREEN_MIN_HEIGHT, SCREEN_MAX_HEIGHT, DEFAULT_HEIGHT)
    screen = {
        "name": _name(raw.get("name"), f"Screen{index + 1}", 40),
        "title": _name(raw.get("title"), f"Màn hình {index + 1}", 80),
        "width": width,
        "height": height,
        "background": _colour(raw.get("background"), SCREEN_DEFAULTS["background"]),
        "light": bool(raw.get("light", True)),
        "components": [],
    }
    used: set[str] = set()
    for component_index, item in enumerate(raw.get("components") or []):
        if not isinstance(item, dict):
            continue
        component = _normalise_component(item, screen, component_index)
        if component is None:
            continue
        original = component["name"]
        suffix = 2
        while component["name"] in used:
            component["name"] = f"{original}{suffix}"
            suffix += 1
        used.add(component["name"])
        screen["components"].append(component)
    return screen


def normalise_design(raw: Any, project_name: str = "Ứng dụng") -> dict[str, Any]:
    if not isinstance(raw, dict) or not isinstance(raw.get("screens"), list) or not raw["screens"]:
        return new_design(project_name)
    screens: list[dict[str, Any]] = []
    used: set[str] = set()
    for index, item in enumerate(raw["screens"]):
        if not isinstance(item, dict):
            continue
        screen = _normalise_screen(item, index)
        original = screen["name"]
        suffix = 2
        while screen["name"] in used:
            screen["name"] = f"{original}{suffix}"
            suffix += 1
        used.add(screen["name"])
        screens.append(screen)
    if not screens:
        return new_design(project_name)
    requested = str(raw.get("active_screen") or "")
    active = requested if any(s["name"] == requested for s in screens) else screens[0]["name"]
    return {
        "format": DESIGN_FORMAT,
        "version": DESIGN_VERSION,
        "font": design_font(raw),
        "active_screen": active,
        "screens": screens,
    }


def load_design(path: Path, project_name: str = "Ứng dụng") -> dict[str, Any]:
    try:
        raw = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return new_design(project_name)
    return normalise_design(raw, project_name)


def save_design(path: Path, design: dict[str, Any]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_text(json.dumps(design, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    temporary.replace(path)


def rgb565(value: str) -> tuple[int, int, int]:
    colour = _colour(value, "#000000")
    red = int(colour[1:3], 16)
    green = int(colour[3:5], 16)
    blue = int(colour[5:7], 16)
    return red, green, blue


def c_colour(value: str) -> str:
    red, green, blue = rgb565(value)
    return f"QEAF_MD_RGB565({red}, {green}, {blue})"


def c_string(value: Any) -> str:
    data = str(value or "").encode("utf-8")
    output: list[str] = []
    for byte in data:
        character = chr(byte)
        if 32 <= byte < 127 and character not in {"\\", chr(34)}:
            output.append(character)
        elif character == "\\":
            output.append("\\\\")
        elif character == chr(34):
            output.append(chr(92) + chr(34))
        else:
            output.append("\\%03o" % byte)
    return chr(34) + "".join(output) + chr(34)


def _scaled(value: float, target: int, source: int) -> int:
    return max(0, round(float(value) * target / max(1, source)))


def _draw_component(component: dict[str, Any], screen: dict[str, Any], lines: list[str], indent: str) -> None:
    if not component.get("visible", True):
        return
    kind = str(component.get("type"))
    transform = screen_transform(screen)
    left = int(transform["left"])
    top = int(transform["top"])
    scale = float(transform["scale"])
    def px(value: Any) -> int:
        try:
            return max(0, int(round(float(value) * scale)))
        except (TypeError, ValueError):
            return 0
    x = left + px(component.get("x", 0))
    y = top + px(component.get("y", 0))
    w = max(1, px(component.get("w", 1)))
    h = max(1, px(component.get("h", 1)))
    bg = c_colour(component.get("background") or component.get("bg") or screen["background"])
    screen_bg = c_colour(screen["background"])
    text = c_string(component.get("text", ""))
    font = max(8, px(component.get("font_size", 20)))
    weight = "QEAF_TEXT_WEIGHT_BOLD" if component.get("bold") else "QEAF_TEXT_WEIGHT_REGULAR"
    align = {"left": 0, "center": 1, "right": 2}.get(str(component.get("align") or "left"), 0)
    # StatusBar is retired: the OS draws the bar, so this is a no-op.
    if kind == "StatusBar":
        return
    elif kind == "NavigationBar":
        fg = c_colour(component.get("fg") or "#111114")
        accent = c_colour(component.get("color") or "#007AFF")
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, 0, {bg});")
        chevron_size = max(20, font + 2)
        lines.append(f"{indent}qeaf_md_text(api, {x + px(14)}, {y + (h - chevron_size) // 2}, \"<\", {chevron_size}, {weight}, {accent}, {bg});")
        if component.get("subtitle"):
            lines.append(f"{indent}ui_text(api, {x + px(30)}, {y}, {px(74)}, {h}, {c_string(component.get('subtitle'))}, {max(10, font - 7)}, 0, {accent}, {bg}, 0, {px(8)});")
        lines.append(f"{indent}ui_text(api, {x + px(100)}, {y}, {max(1, w - px(200))}, {h}, {text}, {font}, {weight}, {fg}, {bg}, 1, {px(8)});")
        if component.get("badge"):
            lines.append(f"{indent}ui_text(api, {x + w - px(88)}, {y}, {px(76)}, {h}, {c_string(component.get('badge'))}, {max(10, font - 7)}, 0, {accent}, {bg}, 2, {px(8)});")
    elif kind == "SearchBar":
        fg = c_colour(component.get("fg") or "#8E8E93")
        radius = max(0, px(component.get("radius", 10)))
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {radius}, {bg});")
        dot = max(10, min(h - px(12), px(16)))
        dot_x = x + px(12)
        dot_y = y + (h - dot) // 2
        inner = max(2, dot - px(4))
        lines.append(f"{indent}ui_fill(api, {dot_x}, {dot_y}, {dot}, {dot}, {dot // 2}, {fg});")
        lines.append(f"{indent}ui_fill(api, {dot_x + (dot - inner) // 2}, {dot_y + (dot - inner) // 2}, {inner}, {inner}, {inner // 2}, {bg});")
        handle = max(1, px(3))
        for step in range(3):
            lines.append(f"{indent}ui_fill(api, {dot_x + dot - px(2) + step * handle}, {dot_y + dot - px(5) + step * handle}, {handle}, {handle}, 1, {fg});")
        lines.append(f"{indent}ui_text(api, {x + px(36)}, {y}, {max(1, w - px(48))}, {h}, {text}, {font}, 0, {fg}, {bg}, 0, {px(8)});")
    elif kind == "SectionHeader":
        fg = c_colour(component.get("color") or "#6C6C70")
        lines.append(f"{indent}ui_text(api, {x + px(4)}, {y}, {max(1, w - px(4))}, {h}, {text}, {font}, {weight}, {fg}, {screen_bg}, 0, {px(8)});")
    elif kind == "ListRow":
        fg = c_colour(component.get("fg") or "#111114")
        accent = c_colour(component.get("color") or "#34C759")
        value_fg = c_colour("#8E8E93")
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {max(0, px(component.get('radius', 14)))}, {bg});")
        if component.get("divider", True):
            lines.append(f"{indent}ui_fill(api, {x + px(14)}, {y + h - max(1, px(1))}, {max(1, w - px(28))}, {max(1, px(1))}, 0, {c_colour('#D1D1D6')});")
        badge = str(component.get("badge") or "")
        badge_size = max(18, min(h - px(16), px(34)))
        badge_x = x + px(12)
        badge_y = y + (h - badge_size) // 2
        if badge:
            badge_bg = c_colour(component.get("badge_color") or "#007AFF")
            lines.append(f"{indent}ui_fill(api, {badge_x}, {badge_y}, {badge_size}, {badge_size}, {max(4, badge_size // 4)}, {badge_bg});")
            lines.append(f"{indent}ui_text(api, {badge_x}, {badge_y}, {badge_size}, {badge_size}, {c_string(badge)}, {max(9, badge_size // 2)}, QEAF_TEXT_WEIGHT_BOLD, {c_colour('#FFFFFF')}, {badge_bg}, 1, {px(8)});")
        text_x = x + px(14) + (badge_size + px(12) if badge else 0)
        right_block = px(62) if component.get("toggle") else px(22) if component.get("chevron") else px(8)
        content_right = x + w - right_block
        value_width = min(px(112), max(px(48), w // 3))
        value_x = content_right - value_width
        title_right = value_x - px(8) if component.get("subtitle") else content_right
        title_width = max(1, title_right - text_x)
        title_size = max(10, font)
        lines.append(f"{indent}ui_text(api, {text_x}, {y}, {title_width}, {h}, {text}, {title_size}, QEAF_TEXT_WEIGHT_BOLD, {fg}, {bg}, 0, {px(8)});")
        if component.get("subtitle"):
            lines.append(f"{indent}ui_text(api, {value_x}, {y}, {value_width}, {h}, {c_string(component.get('subtitle'))}, {max(9, font - 4)}, 0, {value_fg}, {bg}, 2, {px(8)});")
        if component.get("toggle"):
            switch_w = max(30, px(50))
            switch_h = max(18, px(30))
            switch_x = x + w - switch_w - px(12)
            switch_y = y + (h - switch_h) // 2
            switch_on = c_colour(component.get('color') or '#34C759') if component.get('checked') else c_colour('#E5E5EA')
            knob = max(12, switch_h - px(4))
            knob_x = switch_x + switch_w - knob - px(2) if component.get("checked") else switch_x + px(2)
            lines.append(f"{indent}ui_fill(api, {switch_x}, {switch_y}, {switch_w}, {switch_h}, {switch_h // 2}, {switch_on});")
            lines.append(f"{indent}ui_fill(api, {knob_x}, {switch_y + max(1, px(2))}, {knob}, {knob}, {knob // 2}, {c_colour('#FFFFFF')});")
        elif component.get("chevron"):
            lines.append(f"{indent}ui_text(api, {x + w - px(20)}, {y}, {px(12)}, {h}, \">\", {max(12, font + 2)}, 0, {c_colour('#C7C7CC')}, {bg}, 2, {px(8)});")
    elif kind == "TabBar":
        fg = c_colour(component.get("fg") or "#8E8E93")
        accent = c_colour(component.get("color") or "#007AFF")
        items = [item.strip() for item in str(component.get("text", "")).split("|") if item.strip()][:5]
        if not items:
            items = [""]
        try:
            active = int(component.get("value", 0))
        except (TypeError, ValueError):
            active = 0
        active = max(0, min(len(items) - 1, active))
        item_w = max(1, w // len(items))
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, 0, {bg});")
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {max(1, px(1))}, 0, {c_colour('#D1D1D6')});")
        icon_size = max(12, px(22))
        icon_y = y + px(7)
        label_y = y + px(35)
        for index, item in enumerate(items):
            item_x = x + index * item_w
            active_item = index == active
            icon_bg = accent if active_item else c_colour("#E5E5EA")
            icon_fg = c_colour("#FFFFFF") if active_item else c_colour("#6C6C70")
            icon_x = item_x + (item_w - icon_size) // 2
            lines.append(f"{indent}ui_fill(api, {icon_x}, {icon_y}, {icon_size}, {icon_size}, {icon_size // 2}, {icon_bg});")
            letter = c_string(item[:1] if item else "?")
            lines.append(f"{indent}ui_text(api, {icon_x}, {icon_y}, {icon_size}, {icon_size}, {letter}, {max(8, icon_size // 2)}, QEAF_TEXT_WEIGHT_BOLD, {icon_fg}, {icon_bg}, 1, {px(8)});")
            lines.append(f"{indent}ui_text(api, {item_x}, {label_y}, {item_w}, {max(10, px(18))}, {c_string(item)}, {max(8, font)}, 0, {accent if active_item else fg}, {bg}, 1, {px(8)});")
    elif kind == "HomeIndicator":
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {max(1, h // 2)}, {bg});")
    elif kind == "AppBar":
        fg = c_colour(component.get("fg") or "#FFFFFF")
        subtitle = c_string(component.get("subtitle", ""))
        lines.append(f"{indent}ui_surface(api, {left}, {top}, {int(transform['width'])}, {max(1, h)}, 0, {bg});")
        lines.append(f"{indent}qeaf_md_text(api, {left + px(24)}, {top + px(16)}, {text}, {max(18, font)}, {weight}, {fg}, {bg});")
        if component.get("subtitle"):
            subtitle_font = max(12, round(font * 0.55))
            lines.append(f"{indent}qeaf_md_text(api, {left + px(24)}, {top + px(48)}, {subtitle}, {subtitle_font}, 0, {fg}, {bg});")
    elif kind == "ActionBar":
        # Action bar: a 56 px drawn band whose inner 48 px carries the content,
        # so the outer 4 px at each edge are tap area only. The title and the
        # icon chips are vertically centred on that inner band, not on `h`.
        fg = c_colour(component.get("fg") or "#FFFFFF")
        metrics = action_bar_metrics(int(component.get("h", 56)))
        inset = px(metrics["inset"])
        content_h = max(1, h - inset * 2)
        content_y = y + inset
        icon = px(metrics["icon"])
        pad = px(ACTION_BAR_PAD_X)
        lines.append(f"{indent}ui_surface(api, {x}, {y}, {w}, {h}, 0, {bg});")
        items = [part.strip() for part in str(component.get("items", "")).split("|") if part.strip()]
        # First slot is a leading glyph (a back chevron), the rest are trailing
        # icons. Splitting them this way is what stops "&lt;|H|S" from stacking
        # three chips on the right and leaving the title nowhere to go.
        leading = items[:1] if len(items) > 1 else []
        trailing = items[1:] if len(items) > 1 else []
        title = c_string(component.get("text", ""))
        title_font = max(8, px(component.get("font_size", 18)))
        cursor = x + pad
        if leading:
            lead = leading[0][:1]
            lines.append(f"{indent}ui_fill(api, {cursor}, {content_y + (content_h - icon) // 2}, {icon}, {icon}, {max(2, icon // 2)}, {fg});")
            lines.append(
                f"{indent}ui_text(api, {cursor}, {content_y + (content_h - icon) // 2}, {icon}, {icon}, "
                f"{c_string(lead)}, {max(8, icon // 2)}, QEAF_TEXT_WEIGHT_BOLD, {bg}, {fg}, 1, 0);")
            cursor += icon + px(8)
        right_reserve = min(w // 2, len(trailing) * (icon + px(8)))
        title_w = max(1, (x + w - pad) - cursor - right_reserve)
        lines.append(
            f"{indent}ui_text(api, {cursor}, {content_y}, {title_w}, {content_h}, "
            f"{title}, {title_font}, {weight}, {fg}, {bg}, 0, {px(4)});")
        # Trailing icons are drawn right-to-left as rounded chips holding their
        # first letter; the ABI has no icon font, so a chip is the honest
        # representation of a glyph slot.
        icon_x = x + w - pad - icon
        for slot in reversed(trailing):
            if icon_x < cursor + title_w:
                break
            lines.append(f"{indent}ui_fill(api, {icon_x}, {content_y + (content_h - icon) // 2}, {icon}, {icon}, {max(2, icon // 2)}, {fg});")
            lines.append(
                f"{indent}ui_text(api, {icon_x}, {content_y + (content_h - icon) // 2}, {icon}, {icon}, "
                f"{c_string(slot[:1])}, {max(8, icon // 2)}, QEAF_TEXT_WEIGHT_BOLD, {bg}, {fg}, 1, 0);")
            icon_x -= icon + px(8)
        # The 56 px band is also the touch band; a wider bar keeps its drawn
        # height as the hit area rather than inventing a second number.
        if component.get("touch", True):
            lines.append(f"{indent}/* touch band: {metrics['height']} px tall, tap anywhere on it */")
    elif kind == "Card":

        lines.append(f"{indent}ui_surface(api, {x}, {y}, {w}, {h}, {px(component.get('radius', 16))}, {bg});")
    elif kind == "Label":
        fg = c_colour(component.get("color") or "#1B1B1F")
        # A label box is a text box: the designer sizes it to the glyphs, so
        # padding it by 8 px ate the tail of longer titles ("Tai nghe
        # Bluetooth" came out "Tai nghe Bluetoo"). Pad 0 keeps the declared
        # box, and the canvas draws labels the same way.
        lines.append(f"{indent}ui_text(api, {x}, {y}, {w}, {h}, {text}, {font}, {weight}, {fg}, s_design_bg, {align}, 0);")
    elif kind == "Button":
        fg = c_colour(component.get("fg") or "#FFFFFF")
        filled = 1 if component.get("filled") else 0
        size_key = str(component.get("size") or "custom").lower()
        if size_key in BUTTON_SIZE_ORDER:
            # A ladder rung carries its own corner radius, so the pill helper
            # would ignore it. Emit the surface and the label separately to
            # honour the token, keeping the same centred-text behaviour.
            radius = px(component.get("radius", button_metrics(size_key)["radius"]))
            label_size = max(8, px(component.get("font_size", button_metrics(size_key)["font"])))
            if filled:
                lines.append(f"{indent}ui_surface(api, {x}, {y}, {w}, {h}, {radius}, {bg});")
                text_bg = bg
            else:
                # Outline button. The canvas paints `bg` as the stroke over the
                # screen colour, so the C must match: lay the stroke colour
                # down, punch the interior back to the screen, then draw the
                # label on that interior. Filling the interior with `bg`
                # instead would leave the label on the stroke colour.
                border = max(1, px(2))
                lines.append(f"{indent}ui_surface(api, {x}, {y}, {w}, {h}, {radius}, {screen_bg});")
                lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {radius}, {bg});")
                lines.append(f"{indent}ui_fill(api, {x + border}, {y + border}, {max(1, w - border * 2)}, {max(1, h - border * 2)}, {max(0, radius - border)}, {screen_bg});")
                text_bg = screen_bg
                # Inside an outline button the only legible colour is the
                # stroke itself; `fg` is the on-accent colour (usually white)
                # and would disappear against the light interior.
                fg = bg
            lines.append(f"{indent}ui_text(api, {x}, {y}, {w}, {h}, {text}, {label_size}, QEAF_TEXT_WEIGHT_BOLD, {fg}, {text_bg}, 1, 0);")
        else:
            lines.append(f"{indent}qeaf_md_button(api, {x}, {y}, {w}, {h}, {text}, {filled}, {fg}, {bg});")



    elif kind == "TextBox":
        radius = px(8)
        fg = c_colour(component.get("fg") or "#5F6368")
        border = max(1, px(2))
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {radius}, {c_colour('#DADCE0')});")
        lines.append(f"{indent}ui_fill(api, {x + border}, {y + border}, {max(1, w - border * 2)}, {max(1, h - border * 2)}, {max(0, radius - border)}, {bg});")
        lines.append(f"{indent}ui_text(api, {x + px(16)}, {y}, {max(1, w - px(32))}, {h}, {text}, {max(8, font - 4)}, 0, {fg}, {bg}, 0, {px(8)});")
    elif kind == "CheckBox":
        box = min(h, max(12, px(22)))
        fg = c_colour(component.get("color") or "#1B1B1F")
        lines.append(f"{indent}ui_fill(api, {x}, {y + (h - box) // 2}, {box}, {box}, {px(4)}, {c_colour('#0B57D0') if component.get('checked') else c_colour('#FFFFFF')});")
        if component.get("checked"):
            lines.append(f"{indent}ui_fill(api, {x + box // 4}, {y + (h - box) // 2 + box // 4}, {max(1, box // 2)}, {max(1, box // 2)}, {px(2)}, {c_colour('#FFFFFF')});")
        lines.append(f"{indent}ui_text(api, {x + box + px(12)}, {y}, {max(1, w - box - px(12))}, {h}, {text}, {max(8, font - 2)}, 0, {fg}, {screen_bg}, 0, {px(8)});")
    elif kind == "Switch":
        inset = max(1, px(3))
        knob = max(6, h - inset * 2)
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {h // 2}, {c_colour('#0B57D0') if component.get('checked') else c_colour('#C4C7CF')});")
        knob_x = x + w - knob - inset if component.get("checked") else x + inset
        lines.append(f"{indent}ui_fill(api, {knob_x}, {y + (h - knob) // 2}, {knob}, {knob}, {knob // 2}, {c_colour('#FFFFFF')});")
    elif kind == "Slider":
        track = max(2, px(6))
        knob = max(8, h)
        centre = y + h // 2
        value = max(0, min(100, int(component.get("value", 50))))
        lines.append(f"{indent}ui_fill(api, {x}, {centre - track // 2}, {w}, {track}, {track // 2}, {bg});")
        lines.append(f"{indent}ui_fill(api, {x}, {centre - track // 2}, {max(1, w * value // 100)}, {track}, {track // 2}, {c_colour(component.get('color') or '#0B57D0')});")
        knob_x = x + max(0, min(w - knob, w * value // 100 - knob // 2))
        lines.append(f"{indent}ui_fill(api, {knob_x}, {centre - knob // 2}, {knob}, {knob}, {knob // 2}, {c_colour(component.get('color') or '#0B57D0')});")
    elif kind == "Divider":
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {max(1, h)}, 0, {bg});")
    elif kind == "Progress":
        value = max(0, min(100, int(component.get("value", 50))))
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {max(1, h // 2)}, {bg});")
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {max(1, w * value // 100)}, {h}, {max(1, h // 2)}, {c_colour(component.get('color') or '#0B57D0')});")
    elif kind == "Image":
        # Real pixels: two colours and a pattern, synthesised as RGB565 and
        # blitted. There is no image decoder in the ABI and no bitmap in the
        # package, so `image_src` stays a designer-side hint only.
        from_colour = component.get("bg") or "#EEF2F7"
        to_colour = component.get("color") or "#8A95AD"
        style = str(component.get("image_style") or "fade").lower()
        style_index = 3 if style == "dots" else 1 if style == "stripes" else 2 if style == "vertical" else 0
        radius = max(0, px(component.get("radius", 12)))
        lines.append(
            f"{indent}ui_image(api, {x}, {y}, {w}, {h}, {radius}, {style_index}, "
            f"{c_colour(from_colour)}, {c_colour(to_colour)});"
        )
    elif kind == "CartButton":
        # A cart button is a pill with a cart glyph and a count badge. The
        # count comes from vqeaf_cart_count[] rather than the design, so a tap
        # can change it; the design only decides where it sits.
        fg = c_colour(component.get("fg") or "#FFFFFF")
        bg = c_colour(component.get("bg") or "#0B57D0")
        radius = max(0, px(component.get("radius", 22)))
        slot = component.get("_cart_slot", 0)
        labelled = str(component.get("layout") or "compact").lower() == "labelled"
        glyph_w = max(18, min(h - px(8), px(28)))
        glyph_x = x + max(px(6), (w - glyph_w) // 2) if not labelled else x + px(10)
        glyph_y = y + (h - glyph_w) // 2
        lines.append(f"{indent}ui_surface(api, {x}, {y}, {w}, {h}, {radius}, {bg});")
        # Cart body: a rounded box with a handle line above it.
        body_h = max(10, glyph_w - px(8))
        body_y = glyph_y + px(6)
        lines.append(f"{indent}ui_fill(api, {glyph_x}, {body_y}, {glyph_w - px(4)}, {body_h}, {max(1, px(2))}, {fg});")
        lines.append(f"{indent}ui_fill(api, {glyph_x + px(2)}, {body_y + max(2, px(3))}, {max(1, glyph_w - px(8))}, {max(1, body_h - px(6))}, {max(1, px(1))}, {bg});")
        lines.append(f"{indent}ui_fill(api, {glyph_x + px(6)}, {glyph_y}, {max(1, px(2))}, {max(2, px(7))}, 0, {fg});")
        if labelled and component.get("text"):
            caption_size = max(8, font)
            lines.append(f"{indent}ui_text(api, {glyph_x + glyph_w + px(6)}, {y}, {max(1, w - glyph_w - px(12))}, {h}, {text}, {caption_size}, {weight}, {fg}, {bg}, 0, {px(4)});")
        # Count badge, top-right of the pill, hidden at zero so an untouched
        # cart does not read as "0 items".
        badge = max(14, min(px(20), h // 2))
        badge_x = x + w - badge - px(4)
        badge_y = y + px(4)
        badge_bg = c_colour("#E5484D")
        lines.append(f"{indent}if(vqeaf_cart_count[{slot}] > 0) {{")
        lines.append(f"{indent}    ui_fill(api, {badge_x}, {badge_y}, {badge}, {badge}, {badge // 2}, {badge_bg});")
        lines.append(f"{indent}    ui_text(api, {badge_x}, {badge_y}, {badge}, {badge}, ui_dec(vqeaf_cart_count[{slot}]), {max(9, badge // 2)}, QEAF_TEXT_WEIGHT_BOLD, {c_colour('#FFFFFF')}, {badge_bg}, 1, 0);")
        lines.append(f"{indent}}}")
    # Spacer intentionally draws nothing.

def generate_header(font_id: str = "", design: dict[str, Any] | None = None) -> str:
    resolved = str(font_id or "").strip().lower() or default_font_id()
    if resolved not in known_font_ids():
        resolved = default_font_id()
    # One cart counter per CartButton in the whole design, declared `extern` so
    # main.c can total them without owning the array.
    slots = 0
    if isinstance(design, dict):
        for screen in design.get("screens") or []:
            for component in screen.get("components") or []:
                if str(component.get("type") or "") == "CartButton":
                    slots += 1
    slots = max(1, slots)
    return "\n".join([
        "/* Generated by VQEAFEngine UI Designer. */",
        "#ifndef VQEAF_UI_DESIGN_H",
        "#define VQEAF_UI_DESIGN_H",
        "",
        "#include \"qeaf_api.h\"",
        "",
        "#ifdef __cplusplus",
        "extern \"C\" {",
        "#endif",
        "",
        "/* Cart counters, one per CartButton, in drawing order. Bumped by the",
        " * template's on_input(); the design itself only renders them. */",
        f"#define VQEAF_CART_SLOTS {slots}",
        "extern int vqeaf_cart_count[VQEAF_CART_SLOTS];",
        "",
        "/* Font family requested by this design (see fonts/font_catalog.json).",
        " * The host loads the matching face before calling vqeaf_design_draw. */",
        f"#define VQEAF_DESIGN_FONT \"{resolved}\"",
        "",
        "void vqeaf_design_draw(const qeaf_app_api_v6 *api, int screen);",
        "int vqeaf_design_screen_count(void);",
        "const char *vqeaf_design_screen_name(int screen);",
        "",
        "#ifdef __cplusplus",
        "}",
        "#endif",
        "",
        "#endif /* VQEAF_UI_DESIGN_H */",
        "",
    ])


def generate_c(design: dict[str, Any]) -> str:
    # Seed the cart counters with the values the designer renders. Without
    # this a zero-initialised array hides every badge on the device.
    seeds: list[str] = []
    for screen in design.get("screens") or []:
        for component in screen.get("components") or []:
            if str(component.get("type") or "") != "CartButton":
                continue
            try:
                value = int(component.get("value", 0) or 0)
            except (TypeError, ValueError):
                value = 0
            seeds.append(str(max(0, min(99, value))))
    if not seeds:
        seeds = ["0"]
    cart_seed = "{" + ", ".join(seeds) + "}"
    lines: list[str] = [
        "/* Generated by VQEAFEngine UI Designer. Do not edit by hand. */",
        "#include \"qeaf_material.h\"",
        "#include \"ui_design.h\"",
        "",
        "/* Rounded surfaces are painted in painter order, so the background behind",
        " * the text currently being drawn is whatever surface was filled last.",
        " * Labels take their glyph background from this variable instead of the",
        " * screen colour; using the screen colour left a grey box around text that",
        " * sits on a white card. */",
        "static uint16_t s_design_bg;",
        "",
        "/* QEAF_UNUSED keeps the SDK build green for every design. The compiler runs",
        " * with -Werror, and clang reports an unused static function — which really",
        " * happened for a design of only app bars and cards, where ui_text and",
        " * ui_surface are never called and the package would not build at all.",
        " * The attribute is applied per helper instead of removing the helper, so",
        " * the emitted code stays the same whatever components the design uses. */",
        "#if defined(__clang__) || defined(__GNUC__)",
        "#define QEAF_UNUSED __attribute__((unused))",
        "#else",
        "#define QEAF_UNUSED",
        "#endif",
        "",
        "static QEAF_UNUSED inline void ui_fill(const qeaf_app_api_v6 *api, int x, int y, int w, int h, int radius, uint16_t colour)",
        "{",
        "    if(api != NULL && api->fill_rounded_rect != NULL && w > 0 && h > 0)",
        "        (void)api->fill_rounded_rect(x, y, w, h, radius, colour);",
        "}",
        "",
        "/* Fill a surface and remember it as the current text background. */",
        "static QEAF_UNUSED inline void ui_surface(const qeaf_app_api_v6 *api, int x, int y, int w, int h, int radius, uint16_t colour)",
        "{",
        "    ui_fill(api, x, y, w, h, radius, colour);",
        "    s_design_bg = colour;",
        "}",
        "",
        "static QEAF_UNUSED inline void ui_text(const qeaf_app_api_v6 *api, int x, int y, int w, int h,",
        "                    const char *text, uint32_t size, uint32_t weight,",
        "                    uint16_t fg, uint16_t bg, int align, int pad)",
        "{",
        "    if(api == NULL || text == NULL) return;",
        "    if(align == 1) { qeaf_md_text_centered(api, x, y, w, h, text, size, weight, fg, bg); return; }",
        "    /* Vertically centre on the measured line box, not on `size`: the em",
        "     * size and the line height differ (ascent + descent is ~1.25x the em",
        "     * size), so centring on `size` pushed every label a few pixels high. */",
        "    int line_h = (int)size;",
        "    int tx = x + pad;",
        "    qeaf_text_metrics_t metrics;",
        "    /* Right alignment needs a real width. Without measure_text there is no",
        "     * safe way to guess one, so it degrades to left alignment rather than",
        "     * pulling in strlen and a libc the module does not have. */",
        "    if(api->measure_text != NULL && api->measure_text(text, size, &metrics) == 0) {",
        "        line_h = metrics.height;",
        "        if(align == 2) tx = x + w - metrics.width - pad;",
        "    }",
        "    qeaf_md_text(api, tx, y + (h - line_h) / 2, text, size, weight, fg, bg);",
        "}",
        "",
        "/* ---- generated thumbnails --------------------------------------------",
        " * The native ABI has no image decoder and a .qen package carries no",
        " * bitmaps, so an <Image> thumbnail is synthesised as RGB565 and pushed",
        " * through blit_pixels. One static row buffer is reused for every row;",
        " * nothing survives the frame, so no image needs to be cached.",
        " * Rows are blitted individually instead of as one block because that is",
        " * the only way to get a real corner radius: blit_pixels clips to the",
        " * canvas, not to a rounded path. */",
        "static uint16_t s_img_row[720];",
        "",
        "static QEAF_UNUSED inline int ui_isqrt(int value)",
        "{",
        "    /* Bitwise square root: shifts only, so no division helper is needed.",
        "     * A linear search would be 360 iterations per rounded row. */",
        "    int result = 0, bit = 1 << 20, rest = value;",
        "    if(rest <= 0) return 0;",
        "    while(bit > rest) bit >>= 2;",
        "    while(bit != 0) {",
        "        if(rest >= result + bit) {",
        "            rest -= result + bit;",
        "            result = (result >> 1) + bit;",
        "        } else {",
        "            result >>= 1;",
        "        }",
        "        bit >>= 2;",
        "    }",
        "    return result;",
        "}",
        "",
        "/* Blend two RGB565 colours. `t` is 0..255 so the mix needs no division. */",
        "static QEAF_UNUSED inline uint16_t ui_mix565(uint16_t from, uint16_t to, int t)",
        "{",
        "    int r1 = (from >> 11) & 31, g1 = (from >> 5) & 63, b1 = from & 31;",
        "    int r2 = (to >> 11) & 31, g2 = (to >> 5) & 63, b2 = to & 31;",
        "    int r = r1 + (((r2 - r1) * t) >> 8);",
        "    int g = g1 + (((g2 - g1) * t) >> 8);",
        "    int b = b1 + (((b2 - b1) * t) >> 8);",
        "    if(r < 0) r = 0; else if(r > 31) r = 31;",
        "    if(g < 0) g = 0; else if(g > 63) g = 63;",
        "    if(b < 0) b = 0; else if(b > 31) b = 31;",
        "    return (uint16_t)((r << 11) | (g << 5) | b);",
        "}",
        "",
        "/* style: 0 horizontal fade, 1 diagonal stripes, 2 vertical fade, 3 dots. */",
        "static QEAF_UNUSED inline void ui_image(const qeaf_app_api_v6 *api,",
        "        int x, int y, int w, int h, int radius, int style,",
        "        uint16_t from, uint16_t to)",
        "{",
        "    int row, col, inset, dy, span, t, px, py;",
        "    if(api == NULL || api->blit_pixels == NULL) return;",
        "    if(w <= 0 || h <= 0 || w > 720) return;",
        "    if(radius > h / 2) radius = h / 2;",
        "    if(radius > w / 2) radius = w / 2;",
        "    if(radius < 0) radius = 0;",
        "    for(row = 0; row < h; row++) {",
        "        inset = 0;",
        "        if(row < radius) {",
        "            dy = radius - row;",
        "            inset = radius - ui_isqrt(radius * radius - dy * dy);",
        "        } else if(row >= h - radius) {",
        "            dy = radius - (h - 1 - row);",
        "            inset = radius - ui_isqrt(radius * radius - dy * dy);",
        "        }",
        "        span = w - inset * 2;",
        "        if(span <= 0 || span > 720) continue;",
        "        for(col = 0; col < span; col++) {",
        "            px = col + inset;",
        "            py = row;",
        "            if(style == 1) {",
        "                t = ((px + py) & 31) * 8;",
        "            } else if(style == 2) {",
        "                t = h > 1 ? (py * 255) / (h - 1) : 0;",
        "            } else if(style == 3) {",
        "                t = ((px & 16) == 0 && (py & 16) == 0) ? 210 : 40;",
        "            } else {",
        "                t = w > 1 ? (px * 255) / (w - 1) : 0;",
        "            }",
        "            s_img_row[col] = ui_mix565(from, to, t);",
        "        }",
        "        (void)api->blit_pixels(x + inset, y + row, span, 1, 720, s_img_row);",
        "    }",
        "}",
        "",
        "/* ---- cart state -------------------------------------------------------",
        " * The cart counts live in the module, not in the design, so a tap can",
        " * change them without the generator having to emit stateful code. The",
        " * header declares them, so main.c can read the total as well.",
        " * The initial values are the ones the designer shows, so the preview and",
        " * the first frame agree; a zero-initialised array here would make every",
        " * badge vanish on the device while still being visible in the IDE. */",
        "int vqeaf_cart_count[VQEAF_CART_SLOTS] = " + cart_seed + ";",
        "",
        "static QEAF_UNUSED inline const char *ui_dec(int value)",
        "{",
        "    /* Decimal without '/': qenlink links no division helper on the arm64",
        "     * gate, so this peels digits by repeated subtraction. */",
        "    static char text[4];",
        "    int tens = 0, ones;",
        "    if(value < 0) value = 0;",
        "    if(value > 99) value = 99;",
        "    if(value >= 10) {",
        "        ones = value;",
        "        while(ones >= 10) { ones -= 10; tens++; }",
        "        text[0] = (char)('0' + tens);",
        "        text[1] = (char)('0' + ones);",
        "        text[2] = 0;",
        "        return text;",
        "    }",
        "    text[0] = (char)('0' + value);",
        "    text[1] = 0;",
        "    return text;",
        "}",
        "",
    ]
    cart_slot = 0
    for index, screen in enumerate(design["screens"]):
        lines.extend([
            f"/* {screen['name']} — {screen['title']} */",
            f"static void draw_screen_{index}(const qeaf_app_api_v6 *api)",
            "{",
            f"    ui_surface(api, 0, 0, 720, 1560, 0, {c_colour(screen['background'])});",
        ])
        for component in screen["components"]:
            # Cart slots are numbered in drawing order and must match the
            # `VQEAF_CART_SLOTS` the header advertises.
            if str(component.get("type") or "") == "CartButton":
                component = dict(component, _cart_slot=cart_slot)
                cart_slot += 1
            _draw_component(component, screen, lines, "    ")
        lines.append("}")
        lines.append("")
    lines.extend([
        "void vqeaf_design_draw(const qeaf_app_api_v6 *api, int screen)",
        "{",
        "    if(api == NULL) return;",
        "    switch(screen) {",
    ])
    for index, screen in enumerate(design["screens"]):
        lines.append(f"    case {index}: draw_screen_{index}(api); break;")
    lines.extend([
        "    default: break;",
        "    }",
        "}",
        "",
        "int vqeaf_design_screen_count(void)",
        "{",
        f"    return {len(design['screens'])};",
        "}",
        "",
        "const char *vqeaf_design_screen_name(int screen)",
        "{",
        "    static const char *names[] = {",
    ])
    for screen in design["screens"]:
        lines.append(f"        {c_string(screen['name'])},")
    lines.extend([
        "    };",
        "    if(screen < 0 || screen >= (int)(sizeof(names) / sizeof(names[0])))",
        "        return \"\";",
        "    return names[screen];",
        "}",
        "",
    ])
    return "\n".join(lines)


def write_export(design: dict[str, Any], project_root: Path) -> tuple[Path, Path]:
    source_dir = Path(project_root) / "src"
    source_dir.mkdir(parents=True, exist_ok=True)
    header = source_dir / "ui_design.h"
    source = source_dir / "ui_design.c"
    font_id = design_font(design)
    header.write_text(generate_header(font_id, design), encoding="utf-8", newline="\n")
    source.write_text(generate_c(design), encoding="utf-8", newline="\n")
    apply_font_to_manifest(project_root, font_id)
    return header, source


def sync_generated_code(project_root: Path, project_name: str = "Ứng dụng") -> bool:
    """Rewrite src/ui_design.c when it no longer matches design/ui.json.

    The designer only exports from its own dirty state, so a design edited
    outside the app — by a migration script, a merge, or a hand fix — leaves the
    generated file stale, and the next build then silently compiles the old
    layout. That is how the retired status bar survived a rebuild: the canvas
    drew the ROM bar while the package still drew the iOS one.

    The comparison is against the generated text, not a modification time: an
    edit and a rebuild can land in the same second, which an mtime check misses.

    Returns True when the file was rewritten. Raises whatever `load_design`
    raises for an unreadable design, so the caller can report it.
    """
    root = Path(project_root)
    design_path = root / "design" / "ui.json"
    if not design_path.is_file():
        return False
    design = normalise_design(load_design(design_path, project_name), project_name)
    expected = generate_c(design)
    source_path = root / "src" / "ui_design.c"
    actual = source_path.read_text(encoding="utf-8") if source_path.is_file() else ""
    if expected == actual:
        return False
    write_export(design, root)
    return True


def clone_screen(screen: dict[str, Any], name: str) -> dict[str, Any]:
    clone = copy.deepcopy(screen)
    clone["name"] = name
    clone["title"] = f"{screen.get('title', 'Màn hình')} (bản sao)"
    used: set[str] = set()
    for component in clone["components"]:
        base = f"{component['name']}Copy"
        candidate = base
        suffix = 2
        while candidate in used:
            candidate = f"{base}{suffix}"
            suffix += 1
        component["name"] = candidate
        used.add(candidate)
    return clone



# ---------------------------------------------------------------------------
# Composite blocks ("thư viện khối dựng sẵn")
# ---------------------------------------------------------------------------
# A block is a *recipe*, not a component type: it expands into ordinary
# components that the user can select, restyle and delete one by one. That
# choice matters — a real group node would need model, generator, canvas,
# inspector and undo support, and the QEAPP model has no tree. Blocks stay
# plain data so the whole feature is testable without Qt.
#
# Every builder takes a top-left origin in *design* coordinates and returns
# components positioned relative to it. Nothing here reads a screen, so a block
# can be dropped into any design size; the caller clamps to the canvas.
BLOCK_CATEGORIES: tuple[str, ...] = ("List", "Detail", "Compose", "Feedback", "Chrome")


def _block_components(entries: tuple[tuple[Any, ...], ...], origin: tuple[int, int],
                      overrides: dict[str, dict[str, Any]] | None = None) -> list[dict[str, Any]]:
    """Turn ``(kind, dx, dy, w, h, extra)`` tuples into unnamed components.

    Names are assigned by the caller, because uniqueness is a property of the
    target screen and a block must not assume an empty canvas. Keeping the name
    empty until insertion is also what lets a block be previewed without
    touching the design.
    """
    ox, oy = int(origin[0]), int(origin[1])
    overrides = overrides or {}
    out: list[dict[str, Any]] = []
    for entry in entries:
        kind, dx, dy, width, height = entry[0], entry[1], entry[2], entry[3], entry[4]
        extra = dict(entry[5]) if len(entry) > 5 and entry[5] else {}
        component = new_component(str(kind), ox + int(dx), oy + int(dy), "")
        component.update({"w": int(width), "h": int(height)})
        # Per-block overrides let a block express intent (``toggle=True``) while
        # still inheriting every other default from the component registry.
        component.update(overrides.get(str(kind), {}))
        component.update(extra)
        out.append(component)
    return out


def block_product_list(origin: tuple[int, int], *, rows: int = 3,
                       margin: int = SCREEN_MARGIN, gap: int = SPACE_MD,
                       thumb: int = 72, cart_w: int = 76) -> list[dict[str, Any]]:
    """Product rows: thumbnail, title, description, price, cart button.

    This is the shape the `productlist-qeapp` sample uses, generalised so the
    designer can drop the same structure into a new project in one click. Row
    height is derived, not tabulated: the thumbnail plus the vertical inset on
    both sides, so changing ``thumb`` keeps the card from clipping.

    Card geometry has to reproduce the sample exactly, because the sample is
    the thing people copy: 96 px rows on a 96 px pitch, card from ``margin``
    to ``TARGET_WIDTH//2 - margin``. The card used to start at x=0 while its
    width was already reduced by ``margin`` twice, so every row sat 16 px
    left of centre and the column of cards did not line up with the search
    bar above it.
    """
    row_h = thumb + SPACE_MD * 2
    width = TARGET_WIDTH // 2 - margin * 2
    cart_h = button_metrics(DEFAULT_BUTTON_SIZE)["h"]
    entries: list[tuple[Any, ...]] = []
    for index in range(max(1, int(rows))):
        top = index * (row_h + gap)
        # `elevation` is an integer ladder 0..3 in the model (the inspector is a
        # spin box), so a block must not pass a CSS-style keyword here.
        entries.append(("Card", margin, top, width, row_h, {"radius": RADIUS_LG, "elevation": 1}))
        entries.append(("Image", margin + SPACE_MD, top + SPACE_MD, thumb, thumb,
                        {"image_style": IMAGE_STYLES[index % len(IMAGE_STYLES)], "radius": RADIUS_MD}))
        text_x = margin + SPACE_MD * 2 + thumb
        text_w = max(40, width - SPACE_MD * 2 - thumb - cart_w - SPACE_MD)
        entries.append(("Label", text_x, top + SPACE_MD - 2, text_w, 24,
                        {"text": "Product %d" % (index + 1), "font_size": TYPE_BODY, "bold": True,
                         "color": "#111114"}))
        entries.append(("Label", text_x, top + SPACE_MD + 22, text_w, 20,
                        {"text": "Short description", "font_size": TYPE_CAPTION, "color": "#6C6C70"}))
        entries.append(("Label", text_x, top + row_h - SPACE_MD - 24, max(48, text_w * 3 // 4), 24,
                        {"text": "$00.00", "font_size": TYPE_FOOTNOTE, "bold": True,
                         "color": "#111114"}))
        # Bottom-aligned with a 24 px inset, which is where the sample puts it:
        # the button then lines up with the price baseline instead of floating
        # above it.
        entries.append(("CartButton", margin + width - cart_w - SPACE_MD,
                        top + row_h - cart_h - SPACE_2XL,
                        cart_w, cart_h, {"layout": "compact", "value": 0}))
    return _block_components(tuple(entries), origin)


def block_settings_list(origin: tuple[int, int], *, rows: int = 4,
                        margin: int = SCREEN_MARGIN) -> list[dict[str, Any]]:
    """iOS-style settings group: section caption plus toggle/chevron rows."""
    width = TARGET_WIDTH // 2 - margin * 2
    entries: list[tuple[Any, ...]] = [
        ("SectionHeader", SPACE_XS, 0, width - SPACE_XS, 22, {"text": "GENERAL"}),
    ]
    top = 30
    for index in range(max(1, int(rows))):
        row_y = top + index * 56
        entries.append(("ListRow", 0, row_y, width, 56, {
            "text": "Setting %d" % (index + 1),
            "subtitle": "On" if index % 2 else "Off",
            "badge": str(index + 1),
            "toggle": bool(index % 2),
            "checked": bool(index % 2),
            "chevron": not bool(index % 2),
            "divider": index < rows - 1,
        }))
    return _block_components(tuple(entries), origin)


def block_detail_header(origin: tuple[int, int], *, margin: int = SCREEN_MARGIN,
                        hero: int = 180) -> list[dict[str, Any]]:
    """Detail header: nav bar with back, hero image, title. The OS bar sits above."""
    width = TARGET_WIDTH // 2
    return _block_components((
        ("NavigationBar", 0, STATUS_BAR_HEIGHT, width, 52,
         {"text": "Detail", "subtitle": "Back", "badge": ""}),
        ("Image", margin, STATUS_BAR_HEIGHT + 52 + SPACE_MD, width - margin * 2, hero,
         {"image_style": IMAGE_STYLES[0], "radius": RADIUS_LG}),
        ("Label", margin, STATUS_BAR_HEIGHT + 52 + SPACE_MD + hero + SPACE_MD,
          width - margin * 2, 28, {"text": "Title", "font_size": TYPE_TITLE, "bold": True}),
        ("Label", margin, STATUS_BAR_HEIGHT + 52 + SPACE_MD + hero + SPACE_MD + 30,
          width - margin * 2, 40,
         {"text": "Supporting copy for the item", "font_size": TYPE_CAPTION, "color": "#6C6C70"}),
    ), origin)


def block_empty_state(origin: tuple[int, int], *, width: int = 360) -> list[dict[str, Any]]:
    """Centred empty state: an image plate, a headline and a hint."""
    inner = max(120, int(width)) - SCREEN_MARGIN * 2
    plate = min(160, inner)
    left = SCREEN_MARGIN + (inner - plate) // 2
    return _block_components((
        ("Image", left, 0, plate, plate,
         {"image_style": IMAGE_STYLES[3], "radius": RADIUS_2XL}),
        ("Label", SCREEN_MARGIN, plate + SPACE_LG, inner, 24,
         {"text": "Nothing here yet", "font_size": TYPE_SUBHEAD, "bold": True, "align": "center"}),
        ("Label", SCREEN_MARGIN, plate + SPACE_LG + 28, inner, 18,
         {"text": "Add an item to get started", "font_size": TYPE_CAPTION,
          "color": "#6C6C70", "align": "center"}),
    ), origin)


def block_screen_chrome(origin: tuple[int, int], *, width: int = 360, height: int = 780,
                        tabs: str = "Home|Search|Cart|Profile") -> list[dict[str, Any]]:
    """Tab bar + home indicator: the frame around any screen. The OS draws the bar.

    The home indicator is drawn *inside* the tab bar's band, which is the real
    iOS layout (the bar's 34 px bottom padding exists to host it). The two boxes
    therefore overlap by design; the indicator is 5 px tall and the tab bar has
    no content below its labels, so this reads correctly. It is recorded as an
    intentional overlap rather than silently allowed.
    """
    bar_h = 62
    bar_y = max(0, int(height) - bar_h - 4)
    indicator_w = 120
    return _block_components((
        ("TabBar", 0, bar_y, width, bar_h, {"text": tabs, "value": 0}),
        ("HomeIndicator", (int(width) - indicator_w) // 2, int(height) - 10,
         indicator_w, 5, {"w": indicator_w}),
    ), origin)


def block_search_results(origin: tuple[int, int], *, rows: int = 3,
                         margin: int = SCREEN_MARGIN) -> list[dict[str, Any]]:
    """Search field above a short result list, each row with a chevron."""
    width = TARGET_WIDTH // 2 - margin * 2
    entries: list[tuple[Any, ...]] = [
        ("SearchBar", 0, 0, width, 38, {"text": "Search"}),
        ("SectionHeader", SPACE_XS, 50, width - SPACE_XS, 22, {"text": "RESULTS"}),
    ]
    for index in range(max(1, int(rows))):
        entries.append(("ListRow", 0, 80 + index * 56, width, 56, {
            "text": "Result %d" % (index + 1),
            "subtitle": "Matching item",
            "badge": "",
            "chevron": True,
            "divider": index < rows - 1,
        }))
    return _block_components(tuple(entries), origin)


BLOCK_BUILDERS: dict[str, Any] = {
    "product-list": block_product_list,
    "settings-list": block_settings_list,
    "detail-header": block_detail_header,
    "empty-state": block_empty_state,
    "screen-chrome": block_screen_chrome,
    "search-results": block_search_results,
}

# Metadata lives beside the builders so the palette, the docs generator and the
# tests all read one table. `summary` is what the palette tooltip shows.
BLOCKS: dict[str, dict[str, Any]] = {
    "product-list": {
        "label": "Danh sách sản phẩm",
        "icon": "fa5s.th-large",
        "category": "List",
        "summary": "Mỗi dòng: ảnh thu nhỏ, tiêu đề, mô tả, giá, nút giỏ hàng.",
        "tokens": ("SCREEN_MARGIN", "SPACE_MD", "RADIUS_LG", "TYPE_BODY", "IMAGE_STYLES"),
        "params": {"rows": 3, "thumb": 72, "gap": SPACE_MD},
    },
    "settings-list": {
        "label": "Danh sách cài đặt",
        "icon": "fa5s.cog",
        "category": "List",
        "summary": "Nhóm cài đặt kiểu iOS: tiêu đề mục và các dòng bật/tắt hoặc mũi tên.",
        "tokens": ("SPACE_XS", "SPACE_MD", "SCREEN_MARGIN"),
        "params": {"rows": 4},
    },
    "detail-header": {
        "label": "Đầu trang chi tiết",
        "icon": "fa5s.align-left",
        "category": "Detail",
        "summary": "Nav bar có nút lùi, ảnh lớn, tiêu đề và mô tả.",
        "tokens": ("STATUS_BAR_HEIGHT", "SPACE_MD", "RADIUS_LG", "TYPE_TITLE"),
        "params": {"hero": 180},
    },
    "detail-header-alt": {
        "label": "Đầu trang có Action Bar",
        "icon": "fa5s.window-maximize",
        "category": "Detail",
        "summary": "Như đầu trang chi tiết nhưng dùng Action Bar 56 px có vùng chạm riêng.",
        "tokens": ("ACTION_BAR_HEIGHT", "ACTION_BAR_CONTENT_HEIGHT", "SPACE_MD"),
        "params": {"hero": 160},
    },
    "empty-state": {
        "label": "Trạng thái rỗng",
        "icon": "fa5s.inbox",
        "category": "Feedback",
        "summary": "Khối giữa màn hình: ảnh, tiêu đề và gợi ý khi chưa có dữ liệu.",
        "tokens": ("SCREEN_MARGIN", "SPACE_LG", "RADIUS_2XL", "TYPE_SUBHEAD"),
        "params": {"width": 360},
    },
    "screen-chrome": {
        "label": "Khung màn hình",
        "icon": "fa5s.mobile-alt",
        "category": "Chrome",
        "summary": "Tab bar 4 mục và home indicator — khung cho mọi màn hình.",
        "tokens": ("STATUS_BAR_HEIGHT", "SPACE_MD"),
        "params": {"width": 360, "height": 780},
    },
    "search-results": {
        "label": "Kết quả tìm kiếm",
        "icon": "fa5s.search",
        "category": "Compose",
        "summary": "Ô tìm kiếm, tiêu đề mục và danh sách kết quả có mũi tên chuyển trang.",
        "tokens": ("SPACE_XS", "SPACE_MD", "SCREEN_MARGIN"),
        "params": {"rows": 3},
    },
}


def block_detail_header_alt(origin: tuple[int, int], *, margin: int = SCREEN_MARGIN,
                           hero: int = 160) -> list[dict[str, Any]]:
    """Detail header built on the Action Bar instead of the Navigation Bar.

    Kept separate from :func:`block_detail_header` because the two encode a real
    design decision: the nav bar is a drawn 52 px row, while the action bar is a
    56 px band whose tappable area is decoupled from its drawn height.
    """
    width = TARGET_WIDTH // 2
    metrics = action_bar_metrics(ACTION_BAR_HEIGHT)
    bar_y = STATUS_BAR_HEIGHT
    image_y = bar_y + metrics["height"] + SPACE_MD
    return _block_components((
        ("ActionBar", 0, bar_y, width, metrics["height"],
         {"text": "Detail", "value": 0, "touch": True}),
        ("Image", margin, image_y, width - margin * 2, hero,
         {"image_style": IMAGE_STYLES[2], "radius": RADIUS_LG}),
        ("Label", margin, image_y + hero + SPACE_MD, width - margin * 2, 28,
         {"text": "Title", "font_size": TYPE_TITLE, "bold": True}),
        ("Label", margin, image_y + hero + SPACE_MD + 30, width - margin * 2, 40,
         {"text": "Supporting copy for the item", "font_size": TYPE_CAPTION, "color": "#6C6C70"}),
    ), origin)


BLOCK_BUILDERS["detail-header-alt"] = block_detail_header_alt


def block_order() -> tuple[str, ...]:
    """Block ids in palette order: by category, then by insertion in ``BLOCKS``."""
    rank = {name: index for index, name in enumerate(BLOCK_CATEGORIES)}
    return tuple(sorted(BLOCKS, key=lambda key: (rank.get(str(BLOCKS[key]["category"]), 99),
                                                 list(BLOCKS).index(key))))


def block_choices() -> tuple[tuple[str, str], ...]:
    """``(id, label)`` pairs for combo boxes and palette entries."""
    return tuple((key, str(BLOCKS[key]["label"])) for key in block_order())


def build_block(block_id: str, origin: tuple[int, int] = (0, 0), **params: Any
                ) -> list[dict[str, Any]]:
    """Expand one block into components positioned at ``origin``.

    Unknown ids and unknown keyword arguments are errors here, unlike the lenient
    behaviour of :func:`button_metrics`: a block is programmatic input, so a typo
    should fail loudly instead of silently producing the default layout.
    """
    key = str(block_id or "")
    builder = BLOCK_BUILDERS.get(key)
    if builder is None:
        raise ValueError("Unknown block: %r" % block_id)
    accepted = set(BLOCKS[key].get("params", {}))
    extra = set(params) - {"origin"}
    unknown = sorted(extra - accepted)
    if unknown:
        raise TypeError("block %r does not take %s" % (key, ", ".join(unknown)))
    return builder((int(origin[0]), int(origin[1])), **params)


def insert_block(screen: dict[str, Any], block_id: str, origin: tuple[int, int] = (0, 0),
                 **params: Any) -> list[dict[str, Any]]:
    """Append one block's components to ``screen``, naming and clamping each.

    Names are made unique against the screen *after* every component exists, so
    a block that contains two ListRows still gets ``ListRow`` and ``ListRow2``.
    Positions are clamped to the screen box, which keeps a block dropped near an
    edge from producing off-canvas components.
    """
    components = build_block(block_id, origin, **params)
    for component in components:
        component["name"] = unique_component_name(screen, str(component.get("type") or "Component"))
        clamp_component(component, screen)
        screen.setdefault("components", []).append(component)
    return components
