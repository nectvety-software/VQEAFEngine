"""Bring the VQEAFEngine window to the foreground, then BitBlt it from the screen.

`PrintWindow` composites a `WA_TranslucentBackground` window onto an opaque DC and
turns the rounded corners black, which reads as a false failure. BitBlt from the
screen descriptor picks up the DWM-composited result, so the true silhouette
(round vs square) is visible.

Usage: python tools/grab_app_screen.py [out.png]
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import sys
import time
from pathlib import Path

OUT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
    r"D:\desktop-webapps\VQEAFEngine\reports\deployed-app.png"
)

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
dwmapi = ctypes.WinDLL("dwmapi", use_last_error=True)

DWMWA_EXTENDED_FRAME_BOUNDS = 9

SRCCOPY = 0x00CC0020
DIB_RGB_COLORS = 0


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


class BITMAPINFO(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", wt.DWORD * 3)]


def find_hwnd(title_part: str) -> tuple[int, str]:
    hits: list[tuple[int, str]] = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum(hwnd, _):
        n = user32.GetWindowTextLengthW(hwnd)
        if n:
            buf = ctypes.create_unicode_buffer(n + 1)
            user32.GetWindowTextW(hwnd, buf, n + 1)
            if title_part.lower() in buf.value.lower() and user32.IsWindowVisible(hwnd):
                hits.append((hwnd, buf.value))
        return True

    user32.EnumWindows(enum, 0)
    if not hits:
        raise SystemExit(f"no visible window matching {title_part!r}")
    return hits[0]


def grab(x: int, y: int, w: int, h: int) -> bytes:
    screen = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(screen)
    bmp = gdi32.CreateCompatibleBitmap(screen, w, h)
    gdi32.SelectObject(mem, bmp)
    gdi32.BitBlt(mem, 0, 0, w, h, screen, x, y, SRCCOPY)

    bi = BITMAPINFO()
    bi.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bi.bmiHeader.biWidth = w
    bi.bmiHeader.biHeight = -h  # top-down
    bi.bmiHeader.biPlanes = 1
    bi.bmiHeader.biBitCount = 32
    bi.bmiHeader.biCompression = 0

    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mem, bmp, 0, h, buf, ctypes.byref(bi), DIB_RGB_COLORS)

    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(0, screen)
    return buf.raw


def write_png(raw: bytes, w: int, h: int, out: Path) -> None:
    from PIL import Image

    img = Image.frombytes("RGBA", (w, h), raw).convert("RGB")
    out.parent.mkdir(parents=True, exist_ok=True)
    img.save(out)


def corner_alphas(raw: bytes, w: int, h: int) -> dict[str, int]:
    """Alpha is not available from a screen BitBlt, so compare against the

    desktop colour instead: a masked-away corner shows the wallpaper, not the
    window background. We report the raw RGB at the four extremes plus a few
    inset pixels so the caller can see whether the window rect really starts
    where we think it does.
    """
    def px(x: int, y: int) -> tuple[int, int, int]:
        i = (y * w + x) * 4
        b, g, r = raw[i], raw[i + 1], raw[i + 2]
        return (r, g, b)

    return {
        "TL(0,0)": px(0, 0),
        "TR(w-1,0)": px(w - 1, 0),
        "BL(0,h-1)": px(0, h - 1),
        "BR(w-1,h-1)": px(w - 1, h - 1),
        "TL+4(4,4)": px(4, 4),
        "centre": px(w // 2, h // 2),
    }  # type: ignore[return-value]


def main() -> None:
    hwnd, title = find_hwnd("VQEAFEngine")
    user32.ShowWindow(hwnd, 9)  # SW_RESTORE
    user32.SetForegroundWindow(hwnd)
    time.sleep(1.2)

    rect = wt.RECT()
    # GetWindowRect includes the invisible DWM resize border (~7-8 px). The
    # visible frame is the extended frame bounds, which is what the rounded
    # silhouette is drawn against.
    dwmapi.DwmGetWindowAttribute(
        wt.HWND(hwnd),
        DWMWA_EXTENDED_FRAME_BOUNDS,
        ctypes.byref(rect),
        ctypes.sizeof(rect),
    )
    x, y = rect.left, rect.top
    w, h = rect.right - rect.left, rect.bottom - rect.top
    print(f"hwnd={hwnd} title={title!r} frame=({x},{y}) {w}x{h}")

    raw = grab(x, y, w, h)
    write_png(raw, w, h, OUT)
    print(f"wrote {OUT}")
    for k, v in corner_alphas(raw, w, h).items():
        print(f"  {k:14s} {v}")


if __name__ == "__main__":
    main()
