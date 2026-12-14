"""Capture the running window *with* alpha so corner rounding is measurable.

`PrintWindow` composites onto an opaque DC, which flattens the rounded corners
into black -- exactly the false negative that made the corners look square. The
window uses WA_TranslucentBackground, so Qt paints through DWM and the only way
to see the real silhouette is to read the composited desktop pixels where the
window sits, over a known background.

This grabs the window's rect from the screen with GDI BitBlt (which reads the
DWM-composited result, alpha already applied), then measures the corner arcs.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
from pathlib import Path

OUT = Path(r"D:\desktop-webapps\VQEAFEngine\reports\deployed-screen.png")

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)


def find(title: str) -> int | None:
    hits = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum(hwnd, _):
        n = user32.GetWindowTextLengthW(hwnd)
        if n:
            buf = ctypes.create_unicode_buffer(n + 1)
            user32.GetWindowTextW(hwnd, buf, n + 1)
            if buf.value == title and user32.IsWindowVisible(hwnd):
                hits.append(hwnd)
        return True

    user32.EnumWindows(enum, 0)
    return hits[0] if hits else None


class BMIH(ctypes.Structure):
    _fields_ = [
        ("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG),
        ("biPlanes", wt.WORD), ("biBitCount", wt.WORD), ("biCompression", wt.DWORD),
        ("biSizeImage", wt.DWORD), ("biXPelsPerMeter", wt.LONG),
        ("biYPelsPerMeter", wt.LONG), ("biClrUsed", wt.DWORD), ("biClrImportant", wt.DWORD),
    ]


def grab(x: int, y: int, width: int, height: int):
    hdc_screen = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(hdc_screen)
    bmp = gdi32.CreateCompatibleBitmap(hdc_screen, width, height)
    gdi32.SelectObject(mem, bmp)
    ok = gdi32.BitBlt(mem, 0, 0, width, height, hdc_screen, x, y, 0x00CC0020)
    if not ok:
        return None
    hdr = BMIH(ctypes.sizeof(BMIH), width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    stride = width * 4
    buf = ctypes.create_string_buffer(stride * height)
    gdi32.GetDIBits(mem, bmp, 0, height, buf, ctypes.byref(hdr), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(0, hdc_screen)
    return buf.raw, width, height


def png(raw: bytes, width: int, height: int, path: Path) -> None:
    import struct, zlib

    rows = []
    stride = width * 4
    for y in range(height):
        row = raw[y * stride:(y + 1) * stride]
        rgb = bytearray()
        for x in range(0, len(row), 4):
            rgb += bytes((row[x + 2], row[x + 1], row[x]))
        rows.append(b"\x00" + bytes(rgb))

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    data = b"\x89PNG\r\n\x1a\n"
    data += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    data += chunk(b"IDAT", zlib.compress(b"".join(rows), 6))
    data += chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def main() -> int:
    hwnd = find("VQEAFEngine")
    if not hwnd:
        print("window not found")
        return 1
    rect = wt.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    x, y = rect.left, rect.top
    width, height = rect.right - rect.left, rect.bottom - rect.top
    print(f"hwnd={hwnd} rect=({x},{y}) {width}x{height}")
    result = grab(x, y, width, height)
    if result is None:
        print("BitBlt failed")
        return 1
    raw, w, h = result
    png(raw, w, h, OUT)
    print(f"wrote {OUT}")

    def px(cx, cy):
        o = (cy * w + cx) * 4
        b, g, r = raw[o], raw[o + 1], raw[o + 2]
        return r, g, b

    print("corner samples (0,0 / w-1,0 / 0,h-1 / w-1,h-1):")
    for name, (cx, cy) in {
        "TL": (0, 0), "TR": (w - 1, 0), "BL": (0, h - 1), "BR": (w - 1, h - 1),
    }.items():
        print(f"  {name} {px(cx, cy)}")

    def inset(y_row):
        for cx in range(0, 40):
            r, g, b = px(cx, y_row)
            if r + g + b > 60:
                return cx
        return 40

    print("TL insets ", [inset(i) for i in range(0, 12)])
    print("BL insets ", [inset(h - 1 - i) for i in range(0, 12)])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
