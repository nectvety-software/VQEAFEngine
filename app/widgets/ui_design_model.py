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
)
DEFAULT_FONT_ID = "google-sans-flex"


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
    "StatusBar",
    "NavigationBar",
    "SearchBar",
    "SectionHeader",
    "ListRow",
    "TabBar",
    "HomeIndicator",
)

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
    "StatusBar": {
        "label": "Status Bar",
        "icon": "fa5s.signal",
        "defaults": {
            "x": 0, "y": 0, "w": 360, "h": 28,
            "text": "9:41", "subtitle": "5G", "value": 82,
            "bg": "#F2F2F7", "fg": "#111114", "font_size": 14,
            "island": True, "bold": True,
        },
    },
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
        },
    },
    "Spacer": {
        "label": "Spacer",
        "icon": "fa5s.arrows-alt-v",
        "defaults": {"x": 24, "y": 700, "w": 312, "h": 24},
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
    for key in ("chevron", "toggle", "divider", "island"):
        if key in base:
            base[key] = bool(base.get(key))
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
    if kind == "StatusBar":
        fg = c_colour(component.get("fg") or "#111114")
        carrier = c_string(component.get("subtitle", ""))
        pct = max(0, min(100, int(component.get("value", 82))))
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, 0, {bg});")
        if component.get("island", True):
            island_w = max(px(64), min(px(84), w // 3))
            island_h = max(px(12), min(px(22), h - px(6)))
            island_x = x + (w - island_w) // 2
            island_y = y + (h - island_h) // 2
            lens = max(2, px(4))
            lines.append(f"{indent}ui_fill(api, {island_x}, {island_y}, {island_w}, {island_h}, {island_h // 2}, {c_colour('#000000')});")
            lines.append(f"{indent}ui_fill(api, {island_x + island_w - lens - px(10)}, {island_y + (island_h - lens) // 2}, {lens}, {lens}, {lens // 2}, {c_colour('#2C2C2E')});")
        lines.append(f"{indent}ui_text(api, {x + px(18)}, {y}, {px(64)}, {h}, {text}, {max(9, font)}, {weight}, {fg}, {bg}, 0, {px(8)});")
        battery_w = max(14, px(24))
        battery_h = max(8, px(12))
        margin = max(8, px(14))
        nub = max(1, px(2))
        battery_x = x + w - margin - battery_w - nub
        battery_y = y + (h - battery_h) // 2
        bar_w = max(1, px(3))
        bar_gap = max(1, px(2))
        bars_w = bar_w * 4 + bar_gap * 3
        carrier_w = max(16, px(28))
        carrier_x = battery_x - px(6) - carrier_w
        bars_x = (carrier_x - px(6) if component.get("subtitle") else battery_x - px(6)) - bars_w
        base = y + h - max(2, px(8))
        for index, bar_height in enumerate((4, 6, 8, 10)):
            bar_h = max(1, px(bar_height))
            lines.append(f"{indent}ui_fill(api, {bars_x + index * (bar_w + bar_gap)}, {base - bar_h}, {bar_w}, {bar_h}, 1, {fg});")
        if component.get("subtitle"):
            lines.append(f"{indent}ui_text(api, {carrier_x}, {y}, {carrier_w}, {h}, {carrier}, {max(8, font - 3)}, 0, {fg}, {bg}, 2, {px(8)});")
        border = max(1, px(1))
        fill_x = battery_x + border + px(1)
        fill_y = battery_y + border + px(1)
        fill_w = min(max(0, battery_w - border * 2 - px(2)), max(0, battery_w - border * 2) * pct // 100)
        fill_h = max(1, battery_h - border * 2 - px(2))
        lines.append(f"{indent}ui_fill(api, {battery_x}, {battery_y}, {battery_w}, {battery_h}, {max(2, battery_h // 3)}, {fg});")
        lines.append(f"{indent}ui_fill(api, {battery_x + border}, {battery_y + border}, {max(1, battery_w - border * 2)}, {max(1, battery_h - border * 2)}, {max(1, battery_h // 4)}, {bg});")
        if fill_w > 0:
            lines.append(f"{indent}ui_fill(api, {fill_x}, {fill_y}, {fill_w}, {fill_h}, {max(1, fill_h // 3)}, {fg});")
        lines.append(f"{indent}ui_fill(api, {battery_x + battery_w}, {battery_y + battery_h // 3}, {nub}, {max(2, battery_h // 3)}, 1, {fg});")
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
    elif kind == "Card":
        lines.append(f"{indent}ui_surface(api, {x}, {y}, {w}, {h}, {px(component.get('radius', 16))}, {bg});")
    elif kind == "Label":
        fg = c_colour(component.get("color") or "#1B1B1F")
        lines.append(f"{indent}ui_text(api, {x}, {y}, {w}, {h}, {text}, {font}, {weight}, {fg}, s_design_bg, {align}, {px(8)});")
    elif kind == "Button":
        fg = c_colour(component.get("fg") or "#FFFFFF")
        filled = 1 if component.get("filled") else 0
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
        fg = c_colour(component.get("color") or "#8A95AD")
        lines.append(f"{indent}ui_fill(api, {x}, {y}, {w}, {h}, {px(12)}, {bg});")
        lines.append(f"{indent}ui_text(api, {x}, {y}, {w}, {h}, {text}, {max(16, font)}, 0, {fg}, {bg}, 1, {px(8)});")
    # Spacer intentionally draws nothing.

def generate_header(font_id: str = "") -> str:
    resolved = str(font_id or "").strip().lower() or default_font_id()
    if resolved not in known_font_ids():
        resolved = default_font_id()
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
    ]
    for index, screen in enumerate(design["screens"]):
        lines.extend([
            f"/* {screen['name']} — {screen['title']} */",
            f"static void draw_screen_{index}(const qeaf_app_api_v6 *api)",
            "{",
            f"    ui_surface(api, 0, 0, 720, 1560, 0, {c_colour(screen['background'])});",
        ])
        for component in screen["components"]:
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
    header.write_text(generate_header(font_id), encoding="utf-8", newline="\n")
    source.write_text(generate_c(design), encoding="utf-8", newline="\n")
    apply_font_to_manifest(project_root, font_id)
    return header, source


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

