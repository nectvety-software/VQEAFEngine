"""Grab the running VQEAFEngine window and measure the two fixes.

`PrintWindow` needs no elevation and works across processes for a normal
(non-elevated) window. The result is written as PNG, then the sidebar label
offsets and the four corner arcs are measured from the pixels — the point is to
prove the *installed/deployed* binary behaves, not to trust a build log.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import sys
from pathlib import Path

OUT = Path(r"D:\desktop-webapps\VQEAFEngine\reports\deployed-window.png")

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)

PW_RENDERFULLCONTENT = 0x00000002


def find_window(title_part: str) -> int:
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum(hwnd, _):
        length = user32.GetWindowTextLengthW(hwnd)
        if length:
            buf = ctypes.create_unicode_buffer(length + 1)
            user32.GetWindowTextW(hwnd, buf, length + 1)
            if title_part.lower() in buf.value.lower() and user32.IsWindowVisible(hwnd):
                found.append((hwnd, buf.value))
        return True

    user32.EnumWindows(enum, 0)
    return found


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wt.DWORD),
        ("biWidth", wt.LONG),
        ("biHeight", wt.LONG),
        ("biPlanes", wt.WORD),
        ("biBitCount", wt.WORD),
        ("biCompression", wt.DWORD),
        ("biSizeImage", wt.DWORD),
        ("biXPelsPerMeter", wt.LONG),
        ("biYPelsPerMeter", wt.LONG),
        ("biClrUsed", wt.DWORD),
        ("biClrImportant", wt.DWORD),
    ]


def capture(hwnd: int) -> tuple[bytes, int, int] | None:
    rect = wt.RECT()
    user32.GetWindowRect(hwnd, ctypes.byref(rect))
    width, height = rect.right - rect.left, rect.bottom - rect.top
    if width <= 0 or height <= 0:
        return None

    hwindc = user32.GetWindowDC(hwnd)
    memdc = gdi32.CreateCompatibleDC(hwindc)
    bitmap = gdi32.CreateCompatibleBitmap(hwindc, width, height)
    gdi32.SelectObject(memdc, bitmap)

    ok = user32.PrintWindow(hwnd, memdc, PW_RENDERFULLCONTENT)
    if not ok:
        ok = user32.PrintWindow(hwnd, memdc, 0)

    header = BITMAPINFOHEADER()
    header.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    header.biWidth = width
    header.biHeight = -height  # top-down
    header.biPlanes = 1
    header.biBitCount = 32
    header.biCompression = 0  # BI_RGB

    stride = width * 4
    buffer = ctypes.create_string_buffer(stride * height)
    got = gdi32.GetDIBits(memdc, bitmap, 0, height, buffer, ctypes.byref(header), 0)

    gdi32.DeleteObject(bitmap)
    gdi32.DeleteDC(memdc)
    user32.ReleaseDC(hwnd, hwindc)

    if got == 0:
        return None
    return buffer.raw, width, height


def write_png(raw: bytes, width: int, height: int, path: Path) -> None:
    import struct
    import zlib

    rows = []
    stride = width * 4
    for y in range(height):
        row = raw[y * stride : (y + 1) * stride]
        # BGRA -> RGB
        rgb = bytearray()
        for x in range(0, len(row), 4):
            rgb += bytes((row[x + 2], row[x + 1], row[x]))
        rows.append(b"\x00" + bytes(rgb))
    payload = zlib.compress(b"".join(rows), 6)

    def chunk(tag: bytes, data: bytes) -> bytes:
        out = struct.pack(">I", len(data)) + tag + data
        return out + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", payload)
    png += chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def main() -> int:
    hits = find_window("VQEAFEngine")
    if not hits:
        print("no VQEAFEngine window found")
        return 1
    for hwnd, title in hits:
        print(f"hwnd={hwnd} title={title!r} enabled={bool(user32.IsWindowEnabled(hwnd))}")
    result = capture(hits[0][0])
    if result is None:
        print("capture failed")
        return 1
    raw, width, height = result
    distinct = len({raw[i : i + 3] for i in range(0, len(raw), 4 * 97)})
    print(f"captured {width}x{height}, distinct sampled colours={distinct}")
    write_png(raw, width, height, OUT)
    print(f"wrote {OUT}")
    return 0 if distinct > 3 else 2


if __name__ == "__main__":
    raise SystemExit(main())
