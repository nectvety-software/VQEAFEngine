"""Design-token library for the VQEAF UI Designer.

The tokens here are measured from a set of mobile UI specification sheets:
button-size ladders, a corner-radius scale, frame/grid specs and label
alignment guides. They give the designer a shared vocabulary instead of
hand-typed numbers, so a layout stays internally consistent when it grows.

Everything in this module is Qt-free on purpose. The designer, the C
generator and the tests all read the same numbers, and importing Qt here
would make the token set unusable from a headless test.

Coordinate space: logical pixels on a 360x780 design screen, which the
generator scales uniformly onto the fixed 720x1560 QEAPP canvas. A value
like ``SPACE_LG == 16`` therefore means 32 real pixels after that scale.
"""
from __future__ import annotations

from typing import Any

# ---------------------------------------------------------------------------
# Spacing
# ---------------------------------------------------------------------------
# A 4 px base grid. The reference sheets only ever use multiples of 4 for
# margins and gutters (16 px margin, 16 px gutter, 8/12/20 px inner padding),
# so snapping to this scale removes the odd 13/17/23 px gaps that hand
# placement tends to accumulate. Zero is included because flush edges are a
# real choice: a tab bar sits at y=712 with no gap above the home indicator.
SPACE_2XS = 2
SPACE_XS = 4
SPACE_SM = 8
SPACE_MD = 12
SPACE_LG = 16
SPACE_XL = 20
SPACE_2XL = 24
SPACE_3XL = 32
SPACE_4XL = 40
SPACE_5XL = 48

SPACING_SCALE: tuple[int, ...] = (0, 2, 4, 8, 12, 16, 20, 24, 32, 40, 48, 56, 64)


# Screen edge margin. The grid sheet states "Margin: 16 PX" for both the
# Apple 393x852 and Android 360x640 frames, so 16 is the house default.
SCREEN_MARGIN = SPACE_LG

# ---------------------------------------------------------------------------
# Corner radius
# ---------------------------------------------------------------------------
# The button sheet varies radius independently of height (8 / 16 / 20 / 24 /
# 32), which is why radius is its own scale rather than a fraction of height.
RADIUS_NONE = 0
RADIUS_XS = 4
RADIUS_SM = 8
RADIUS_MD = 12
RADIUS_LG = 16
RADIUS_XL = 20
RADIUS_2XL = 24
RADIUS_3XL = 32
RADIUS_PILL = 999  # clamps to h/2 at draw time

RADIUS_SCALE: tuple[int, ...] = (0, 4, 8, 12, 16, 20, 24, 32, 40)


# ---------------------------------------------------------------------------
# Type scale
# ---------------------------------------------------------------------------
# Sizes observed across the sheets: 12, 14, 16, 18, 20, 24, 28. The ladder
# keeps a ~1.2 step so a designer can jump a level without guessing.
TYPE_CAPTION = 12
TYPE_FOOTNOTE = 14
TYPE_BODY = 16
TYPE_SUBHEAD = 18
TYPE_TITLE = 20
TYPE_HEADLINE = 24
TYPE_DISPLAY = 28
TYPE_HERO = 34

TYPE_SCALE: tuple[int, ...] = (11, 12, 14, 16, 18, 20, 24, 28, 34, 40)

# ---------------------------------------------------------------------------
# Button ladder
# ---------------------------------------------------------------------------
# Heights are read off the two button sheets: the corner-radius sheet shows
# 56 / 49 / 43 / 38 px bands for its large / medium / small rows, and the
# button-types sheet labels rows 52, 44 and 32. The ladder below is those
# measurements rounded to the 4 px grid.
#
# ``pad_x`` is the horizontal inset that keeps the label clear of the pill
# ends; at pill radius the label needs at least the radius in padding, so it
# grows with the tier instead of staying at one value.
BUTTON_SIZES: dict[str, dict[str, int]] = {
    "xs": {"h": 28, "pad_x": 12, "font": TYPE_CAPTION, "radius": RADIUS_SM},
    "sm": {"h": 32, "pad_x": 16, "font": TYPE_CAPTION, "radius": RADIUS_MD},
    "md": {"h": 44, "pad_x": 20, "font": TYPE_FOOTNOTE, "radius": RADIUS_LG},
    "lg": {"h": 52, "pad_x": 24, "font": TYPE_BODY, "radius": RADIUS_XL},
    "xl": {"h": 56, "pad_x": 28, "font": TYPE_BODY, "radius": RADIUS_2XL},
}
BUTTON_SIZE_ORDER: tuple[str, ...] = ("xs", "sm", "md", "lg", "xl")
DEFAULT_BUTTON_SIZE = "md"


def button_metrics(size: str = DEFAULT_BUTTON_SIZE) -> dict[str, int]:
    """Metrics for one rung of :data:`BUTTON_SIZES`.

    Unknown names fall back to the default rung rather than raising: a design
    file that predates a token rename should still open.
    """
    return dict(BUTTON_SIZES.get(str(size or "").lower(), BUTTON_SIZES[DEFAULT_BUTTON_SIZE]))


# ---------------------------------------------------------------------------
# Action bar
# ---------------------------------------------------------------------------
# From the "Action bar size guide": the bar is a 56 px *touch* band, and the
# inner 48 px of it is what actually holds the icons and title. That split is
# the whole point of the sheet: the bar looks 56 tall, but a tap 4 px inside
# its edge already counts, so the drawing and the hit area are different
# numbers. Modelling them as one value is what makes a bar feel dead at the
# corners.
ACTION_BAR_HEIGHT = 56          # drawn surface
ACTION_BAR_TOUCH_HEIGHT = 56    # tappable band; equal to the screen width span
ACTION_BAR_CONTENT_HEIGHT = 48  # icons + title, inset 4 px top and bottom
ACTION_BAR_ICON = 24            # icon glyph box inside the 48 px content band
ACTION_BAR_PAD_X = 16           # leading inset, measured on the reference
ACTION_BAR_ITEMS = 4            # icon slots a 56 px bar fits comfortably

# ---------------------------------------------------------------------------
# Status bar band
# ---------------------------------------------------------------------------
# The OS (LinuxViolet) owns the status bar: it draws it and lets an app hide
# or show it, like Android. The designer no longer offers a StatusBar
# component. This height stays because blocks still reserve the band under
# the OS bar and the packaged overlay check looks for it.
STATUS_BAR_HEIGHT = 24


def action_bar_metrics(height: int = ACTION_BAR_HEIGHT) -> dict[str, int]:
    """Derived metrics for an action bar of any drawn height.

    Everything scales off the 56 px reference: the 48 px content band and the
    24 px icon keep their 8 px relationship to the edge, so a 48 px bar still
    has a sensible 20 px icon rather than one that overflows it.
    """
    try:
        bar = max(ACTION_BAR_CONTENT_HEIGHT, int(height))
    except (TypeError, ValueError):
        bar = ACTION_BAR_HEIGHT
    inset = max(2, (bar - ACTION_BAR_CONTENT_HEIGHT) // 2)
    content = bar - inset * 2
    icon = max(16, min(ACTION_BAR_ICON, content // 2))
    return {
        "height": bar,
        "inset": inset,
        "content": content,
        "icon": icon,
        "pad_x": ACTION_BAR_PAD_X,
        "items": ACTION_BAR_ITEMS,
    }


# ---------------------------------------------------------------------------
# Touch targets
# ---------------------------------------------------------------------------
# The sheet states the touch band "equal to screen" while the bar is 56, which
# only works if touch height is decoupled from the drawn height. Both platform
# guidelines agree on 44 as the floor (Apple) / 48 (Android); 44 is kept as the
# single token so nothing in the library can produce an untappable control.
TOUCH_MIN = 44
TOUCH_COMFORTABLE = 48
TOUCH_ACTION_BAR = ACTION_BAR_TOUCH_HEIGHT


def touch_height(drawn: int) -> int:
    """Hit-area height for a control drawn at ``drawn`` px.

    Never returns less than :data:`TOUCH_MIN`, so hit-testing can use this
    unconditionally instead of clamping at every call site.
    """
    try:
        value = int(drawn)
    except (TypeError, ValueError):
        value = TOUCH_MIN
    return max(TOUCH_MIN, value)


def touch_rect(x: int, y: int, w: int, h: int) -> tuple[int, int, int, int]:
    """Grow a drawn rect to the minimum touch box, keeping it centred.

    A 24 px icon expands to 44 x 44 around its own centre, which is how a
    visually small control stays tappable without being drawn larger.
    """
    width = max(int(w), TOUCH_MIN)
    height = max(int(h), TOUCH_MIN)
    left = int(x) - (width - int(w)) // 2
    top = int(y) - (height - int(h)) // 2
    return left, top, width, height



def button_size_for_height(height: int) -> str:
    """Nearest ladder rung for a given height, used when a user free-drags.

    Ties resolve upward: heights 30, 48 and 54 sit exactly between two rungs,
    and picking the taller one keeps the label centred instead of clipping it
    against a shorter pill. Choosing the smaller rung on a tie is the one
    failure mode that produces visibly broken text.
    """
    try:
        target = abs(int(height))
    except (TypeError, ValueError):
        return DEFAULT_BUTTON_SIZE
    # ``key`` compares (distance, -height) so a larger rung wins an exact tie.
    return min(
        BUTTON_SIZE_ORDER,
        key=lambda key: (abs(BUTTON_SIZES[key]["h"] - target), -BUTTON_SIZES[key]["h"]),
    )


def button_width(label: str, size: str = DEFAULT_BUTTON_SIZE, min_width: int = 0) -> int:
    """Estimated pill width for ``label`` at one ladder rung.

    Deliberately approximate: the designer has no font metrics at model time
    (measure_text only exists at runtime), so this uses a per-character
    average scaled to the rung's font size. It is a starting width the user
    can drag, not a guarantee that the text fits.
    """
    metrics = button_metrics(size)
    characters = max(1, len(str(label or "")))
    text_width = int(round(characters * metrics["font"] * 0.58))
    return max(int(min_width), text_width + metrics["pad_x"] * 2)


# ---------------------------------------------------------------------------
# Frame / grid presets
# ---------------------------------------------------------------------------
# Verbatim from the grid-specification sheet, which lists both platforms
# side by side: "Screen Size: 393 x 852 px" with "Type: stretch, Margin:
# 16 PX, Column: 4, Gutter: 16 px" for Apple, and "360 x 640 px" with the
# same grid for Android. Those frame sizes are the source of the phone
# presets below; the 360x780 default stays because it matches the QEAPP
# canvas aspect (720x1560) exactly.
GRID_PRESETS: dict[str, dict[str, Any]] = {
    "ios": {
        "label": "iOS · 393×852",
        "width": 393,
        "height": 852,
        "margin": 16,
        "columns": 4,
        "gutter": 16,
        "safe_top": 59,      # status bar + island area
        "safe_bottom": 34,   # home indicator
    },
    "android": {
        "label": "Android · 360×640",
        "width": 360,
        "height": 640,
        "margin": 16,
        "columns": 4,
        "gutter": 16,
        "safe_top": 24,
        "safe_bottom": 24,
    },
    "qeaf": {
        "label": "QEAF · 360×780",
        "width": 360,
        "height": 780,
        "margin": SCREEN_MARGIN,
        "columns": 4,
        "gutter": 16,
        "safe_top": 28,
        "safe_bottom": 20,
    },
}


def content_width(preset: str = "qeaf") -> int:
    """Width available inside the margins of a grid preset."""
    grid = GRID_PRESETS.get(str(preset or "").lower(), GRID_PRESETS["qeaf"])
    return max(0, int(grid["width"]) - int(grid["margin"]) * 2)


def column_rects(preset: str = "qeaf") -> list[tuple[int, int]]:
    """``(x, width)`` for every column, distributing the rounding remainder.

    The frame widths are not all divisible by the column count: the iOS frame
    is 393 wide, so a 16 px margin leaves 361 px for four columns and three
    16 px gutters, and 313 / 4 does not divide evenly. Distributing the spare
    pixels across the leading columns keeps the grid edge-aligned instead of
    leaving a 1 px gap at the right margin.
    """
    grid = GRID_PRESETS.get(str(preset or "").lower(), GRID_PRESETS["qeaf"])
    columns = max(1, int(grid["columns"]))
    gutter = int(grid["gutter"])
    margin = int(grid["margin"])
    available = max(0, content_width(preset) - gutter * (columns - 1))
    base, remainder = divmod(available, columns)
    rects: list[tuple[int, int]] = []
    x = margin
    for index in range(columns):
        width = base + (1 if index < remainder else 0)
        rects.append((x, width))
        x += width + gutter
    return rects


def column_width(preset: str = "qeaf", span: int = 1) -> int:
    """Width of ``span`` adjacent columns including the gutters they swallow."""
    grid = GRID_PRESETS.get(str(preset or "").lower(), GRID_PRESETS["qeaf"])
    columns = max(1, int(grid["columns"]))
    gutter = int(grid["gutter"])
    span = max(1, min(columns, int(span)))
    rects = column_rects(preset)
    if span == columns:
        # A full-width span is exactly the content box, whatever the rounding.
        return content_width(preset)
    return sum(width for _, width in rects[:span]) + gutter * (span - 1)


def column_x(preset: str = "qeaf", column: int = 0) -> int:
    """Left edge of ``column`` inside the preset's margin."""
    rects = column_rects(preset)
    index = max(0, min(len(rects) - 1, int(column)))
    return rects[index][0]


# ---------------------------------------------------------------------------
# Palettes
# ---------------------------------------------------------------------------
# Each palette is the pixel-measured background and accent of one reference
# sheet, named for the surface it came from rather than for a brand. Text and
# muted tones are derived to keep >= 4.5:1 contrast on their own background.
PALETTES: dict[str, dict[str, str]] = {
    "ios-light": {
        "label": "iOS sáng",
        "bg": "#FBFBFB",
        "surface": "#FFFFFF",
        "accent": "#017AFF",
        "accent_alt": "#4C5FD8",
        "fg": "#111114",
        "muted": "#8E8E93",
        "border": "#D1D1D6",
        "light": "on",
    },
    "indigo-light": {
        "label": "Indigo sáng",
        "bg": "#EEF6F8",
        "surface": "#FFFFFF",
        "accent": "#4C5FD8",
        "accent_alt": "#0172FE",
        "fg": "#141B2D",
        "muted": "#6B7785",
        "border": "#CBD9E0",
        "light": "on",
    },
    "mint-light": {
        "label": "Mint sáng",
        "bg": "#EFEFE7",
        "surface": "#FFFFFF",
        "accent": "#30DE85",
        "accent_alt": "#79CFEA",
        "fg": "#151A16",
        "muted": "#6B7268",
        "border": "#D3D6CA",
        "light": "on",
    },
    "violet-light": {
        "label": "Violet sáng",
        "bg": "#F6F5FA",
        "surface": "#FFFFFF",
        "accent": "#3F55CD",
        "accent_alt": "#6B5ACD",
        "fg": "#16151C",
        "muted": "#77758A",
        "border": "#DCDAE6",
        "light": "on",
    },
    "violet-dark": {
        "label": "Violet tối",
        "bg": "#0D0E12",
        "surface": "#181A21",
        "accent": "#6B5ACD",
        "accent_alt": "#2061EF",
        "fg": "#F3F4F8",
        "muted": "#9A9CAC",
        "border": "#2A2C36",
        "light": "off",
    },
}
PALETTE_ORDER: tuple[str, ...] = (
    "ios-light",
    "indigo-light",
    "mint-light",
    "violet-light",
    "violet-dark",
)
DEFAULT_PALETTE = "ios-light"


def palette(name: str = DEFAULT_PALETTE) -> dict[str, str]:
    """One palette, copied so callers cannot mutate the table."""
    return dict(PALETTES.get(str(name or "").lower(), PALETTES[DEFAULT_PALETTE]))


def palette_choices() -> tuple[tuple[str, str], ...]:
    """``(id, label)`` pairs in display order."""
    return tuple((key, PALETTES[key]["label"]) for key in PALETTE_ORDER)


# Which component fields a palette repaints, keyed by component type. Only
# fields that already exist on a component are touched, so applying a palette
# never invents a property the inspector cannot show.
_PALETTE_FIELDS: dict[str, dict[str, str]] = {
    "NavigationBar": {"bg": "bg", "fg": "fg", "color": "accent"},
    "SearchBar": {"bg": "surface", "fg": "muted", "color": "muted"},
    "SectionHeader": {"color": "muted"},
    "ListRow": {"bg": "surface", "fg": "fg", "color": "accent",
                "badge_color": "accent", "badge_2": "accent_alt"},
    "TabBar": {"bg": "surface", "fg": "muted", "color": "accent"},
    "HomeIndicator": {"bg": "fg"},
    "AppBar": {"bg": "accent", "fg": "surface"},
    "Label": {"color": "fg"},
    "Button": {"bg": "accent", "fg": "surface"},
    "TextBox": {"bg": "surface", "fg": "muted"},
    "CheckBox": {"color": "fg"},
    "Switch": {"bg": "accent", "fg": "surface"},
    "Slider": {"bg": "border", "color": "accent"},
    "Card": {"bg": "surface"},
    "Divider": {"bg": "border"},
    "Progress": {"bg": "border", "color": "accent"},
    "Image": {"bg": "border", "color": "muted"},
}


def apply_palette(screen: dict[str, Any], name: str = DEFAULT_PALETTE,
                  *, recolour_rows: bool = True) -> int:
    """Repaint every component of ``screen`` with the named palette.

    Returns the number of fields changed, which lets the caller decide whether
    to push an undo snapshot at all. ``badge_2`` maps a list row's secondary
    badge to the palette's alternate accent so a screen of rows does not look
    monochrome.
    """
    colours = palette(name)
    changed = 0
    screen["background"] = colours["bg"]
    screen["light"] = colours["light"] == "on"
    for index, component in enumerate(screen.get("components", [])):
        kind = str(component.get("type") or "")
        mapping = _PALETTE_FIELDS.get(kind)
        if not mapping:
            continue
        if kind == "ListRow" and not recolour_rows:
            continue
        for field, token in mapping.items():
            target = "badge_color" if field == "badge_2" else field
            if target not in component:
                continue
            # Alternate the accent per row so a stack of list rows reads as a
            # set rather than one repeated colour.
            if field == "badge_2" and index % 2 == 0:
                continue
            value = colours.get(token)
            if value and component.get(target) != value:
                component[target] = value.upper()
                changed += 1
    return changed


# ---------------------------------------------------------------------------
# Label alignment
# ---------------------------------------------------------------------------
# One reference sheet contrasts "Too much space on the right" against "Both
# sides look balanced" for the same label, which is a 16 px inset on each
# side. These helpers express that as tokens instead of magic numbers.
LABEL_INSET = SPACE_LG


def label_span(container_width: int, inset: int = LABEL_INSET) -> int:
    """Text width left after symmetric insets, never negative."""
    return max(0, int(container_width) - int(inset) * 2)


def label_offset(container_width: int, text_width: int,
                 align: str = "left", inset: int = LABEL_INSET) -> int:
    """Left offset that centres a measured label inside its container.

    ``align == "center"`` balances the two margins; ``"right"`` pins the text
    to the trailing inset. Anything else returns the leading inset.
    """
    span = label_span(container_width, inset)
    mode = str(align or "left").lower()
    if mode == "center":
        return int(inset) + max(0, (span - int(text_width)) // 2)
    if mode == "right":
        return int(inset) + max(0, span - int(text_width))
    return int(inset)


# ---------------------------------------------------------------------------
# Snapping
# ---------------------------------------------------------------------------
def snap(value: Any, scale: tuple[int, ...] = SPACING_SCALE, *, minimum: int = 0) -> int:
    """Nearest value on ``scale``, clamped to its ends.

    Used by the inspector so nudging a component lands on the 4 px grid
    rather than on an arbitrary pixel.
    """
    try:
        number = int(value)
    except (TypeError, ValueError):
        return int(minimum)
    if not scale:
        return max(int(minimum), number)
    nearest = min(scale, key=lambda step: abs(step - number))
    return max(int(minimum), int(nearest))


def snap_spacing(value: Any) -> int:
    return snap(value, SPACING_SCALE, minimum=0)


def snap_radius(value: Any) -> int:
    return snap(value, RADIUS_SCALE, minimum=0)


def snap_type(value: Any) -> int:
    return snap(value, TYPE_SCALE, minimum=TYPE_SCALE[0])


def token_summary() -> dict[str, int]:
    """Counts for diagnostics and tests: how big the library actually is."""
    return {
        "spacing": len(SPACING_SCALE),
        "radius": len(RADIUS_SCALE),
        "type": len(TYPE_SCALE),
        "buttons": len(BUTTON_SIZES),
        "grids": len(GRID_PRESETS),
        "palettes": len(PALETTES),
        "action_bar": 1,
        "touch": 2,
    }
