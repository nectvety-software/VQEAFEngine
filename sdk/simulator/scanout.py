"""Turn a `qeaf-sim --panel-fb` scanout into an image file a human can look at.

The simulator dumps the device panel as XRGB8888, and the dump it writes is
byte-ordered **R, G, B, X** per pixel (checked against the designer's colours:
the orange `#F2803C` action bar arrives as `F2 80 3C`). A run could
print a pixel hash, but there was no way to actually see the frame without
opening the window, which is useless on CI or on a machine without a display.

`qeaf simulate --screenshot out.png` uses this module to convert that scanout to
a PNG (easy to view anywhere) or a BMP (the format the rest of the project uses
as proof). Nothing here decodes or scales: it is a byte reorder plus a small
container, so the image is exactly the device framebuffer.
"""
from __future__ import annotations

import re
import struct
import zlib
from pathlib import Path

# `qeaf-sim --list-devices` prints one line per profile, e.g.
#   violet: Redmi Note 7 Pro panel=1080x2340 canvas=720x1560 format=XRGB8888
DEVICE_PANEL_RE = re.compile(
    r"^\s*([A-Za-z0-9_.-]+):.*?\bpanel=(\d+)x(\d+)", re.MULTILINE
)

BMP_SUFFIXES = (".bmp", ".dib")
PNG_SUFFIXES = (".png",)


def parse_device_panels(listing: str) -> dict[str, tuple[int, int]]:
    """Map profile name -> (panel width, panel height) from `--list-devices`."""
    panels: dict[str, tuple[int, int]] = {}
    for match in DEVICE_PANEL_RE.finditer(listing or ""):
        panels[match.group(1)] = (int(match.group(2)), int(match.group(3)))
    return panels


def panel_size(device: str | None, listing: str) -> tuple[int, int]:
    """Panel size for `device` (or the first profile when it is not given)."""
    panels = parse_device_panels(listing)
    if not panels:
        raise ValueError("the simulator printed no device profiles")
    if device is None:
        return next(iter(panels.values()))
    if device not in panels:
        known = ", ".join(sorted(panels))
        raise ValueError(f"unknown device '{device}' (known: {known})")
    return panels[device]


def _check(raw: bytes, width: int, height: int) -> None:
    expected = width * height * 4
    if width <= 0 or height <= 0:
        raise ValueError("screenshot size must be positive")
    if len(raw) != expected:
        raise ValueError(
            f"scanout is {len(raw)} bytes, expected {expected} for {width}x{height} XRGB8888"
        )


def _row(raw: bytes, offset: int, width: int, bgr: bool = False) -> bytearray:
    """Strip the X byte from one scanline, optionally swapping R and B.

    PNG stores R, G, B; BMP stores B, G, R. Reusing the PNG row order for BMP
    is how the first version shipped a blue image of a red pixel.
    """
    row = raw[offset:offset + width * 4]
    out = bytearray(width * 3)
    if bgr:
        out[0::3] = row[2::4]
        out[1::3] = row[1::4]
        out[2::3] = row[0::4]
    else:
        out[0::3] = row[0::4]
        out[1::3] = row[1::4]
        out[2::3] = row[2::4]
    return out


def write_bmp(path: Path | str, width: int, height: int, raw: bytes) -> None:
    """Write a 24-bit bottom-up BMP from an XRGB8888 scanout."""
    _check(raw, width, height)
    stride = width * 3 + (-(width * 3)) % 4
    body = bytearray(stride * height)
    for y in range(height):
        source = y * width * 4
        # BMP rows are stored bottom-up.
        target = (height - 1 - y) * stride
        body[target:target + width * 3] = _row(raw, source, width, bgr=True)
    header = struct.pack("<2sIHHI", b"BM", 14 + 40 + len(body), 0, 0, 54)
    dib = struct.pack(
        "<IiiHHIIiiII", 40, width, height, 1, 24, 0, len(body), 2835, 2835, 0, 0
    )
    Path(path).write_bytes(header + dib + bytes(body))


def write_png(path: Path | str, width: int, height: int, raw: bytes) -> None:
    """Write a true-colour PNG from an XRGB8888 scanout."""
    _check(raw, width, height)
    scanlines = bytearray()
    for y in range(height):
        scanlines.append(0)  # filter type 0: none
        scanlines += _row(raw, y * width * 4, width)

    def chunk(tag: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    payload = (b"\x89PNG\r\n\x1a\n"
               + chunk(b"IHDR", ihdr)
               + chunk(b"IDAT", zlib.compress(bytes(scanlines), 6))
               + chunk(b"IEND", b""))
    Path(path).write_bytes(payload)


def save_screenshot(path: Path | str, width: int, height: int, raw: bytes) -> str:
    """Write `raw` as PNG or BMP, chose by the file suffix. Returns the suffix."""
    target = Path(path)
    suffix = target.suffix.lower()
    if suffix in PNG_SUFFIXES:
        write_png(target, width, height, raw)
    elif suffix in BMP_SUFFIXES:
        write_bmp(target, width, height, raw)
    else:
        raise ValueError("screenshot path must end with .png or .bmp")
    return suffix
