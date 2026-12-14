"""Prove the corners are masked, by differencing against the desktop behind.

Contrast-based corner detection is unreliable when the wallpaper and the window
chrome are both dark: a masked corner and a square corner can both read as
(8,8,8). This test removes the ambiguity by capturing the SAME rectangle twice -
once with the window hidden, once shown - and comparing pixels.

  pixel changed   -> the window paints there -> corner is SQUARE
  pixel identical -> the window is masked away -> corner is ROUNDED

The centre must always differ (sanity check that the geometry is right).
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import sys
import time
from pathlib import Path

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
dwmapi = ctypes.WinDLL("dwmapi", use_last_error=True)

SRCCOPY = 0x00CC0020
DWMWA_EXTENDED_FRAME_BOUNDS = 9
RADIUS = 12


class BITMAPINFOHEADER(ctypes.Structure):
    _fields_ = [
        ("biSize", wt.DWORD), ("biWidth", wt.LONG), ("biHeight", wt.LONG),
        ("biPlanes", wt.WORD), ("biBitCount", wt.WORD), ("biCompression", wt.DWORD),
        ("biSizeImage", wt.DWORD), ("biXPelsPerMeter", wt.LONG),
        ("biYPelsPerMeter", wt.LONG), ("biClrUsed", wt.DWORD),
        ("biClrImportant", wt.DWORD),
    ]


class BITMAPINFO(ctypes.Structure):
    _fields_ = [("bmiHeader", BITMAPINFOHEADER), ("bmiColors", wt.DWORD * 3)]


def find_hwnd(fragment: str) -> int:
    hits = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum(h, _):
        n = user32.GetWindowTextLengthW(h)
        if n:
            b = ctypes.create_unicode_buffer(n + 1)
            user32.GetWindowTextW(h, b, n + 1)
            if fragment.lower() in b.value.lower() and user32.IsWindowVisible(h):
                hits.append(h)
        return True

    user32.EnumWindows(enum, 0)
    if not hits:
        raise SystemExit(f"no window matching {fragment!r}")
    return hits[0]


def grab(x, y, w, h) -> bytes:
    screen = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(screen)
    bmp = gdi32.CreateCompatibleBitmap(screen, w, h)
    gdi32.SelectObject(mem, bmp)
    gdi32.BitBlt(mem, 0, 0, w, h, screen, x, y, SRCCOPY)
    bi = BITMAPINFO()
    bi.bmiHeader.biSize = ctypes.sizeof(BITMAPINFOHEADER)
    bi.bmiHeader.biWidth = w
    bi.bmiHeader.biHeight = -h
    bi.bmiHeader.biPlanes = 1
    bi.bmiHeader.biBitCount = 32
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mem, bmp, 0, h, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp)
    gdi32.DeleteDC(mem)
    user32.ReleaseDC(0, screen)
    return buf.raw


def px(raw, w, x, y):
    i = (y * w + x) * 4
    return raw[i], raw[i + 1], raw[i + 2]


def main() -> None:
    mode = sys.argv[1] if len(sys.argv) > 1 else "with"

    if mode == "with":
        hwnd = find_hwnd("VQEAFEngine")
        user32.ShowWindow(hwnd, 9)
        user32.SetForegroundWindow(hwnd)
        time.sleep(1.0)
        rect = wt.RECT()
        dwmapi.DwmGetWindowAttribute(
            wt.HWND(hwnd), DWMWA_EXTENDED_FRAME_BOUNDS,
            ctypes.byref(rect), ctypes.sizeof(rect),
        )
        x, y = rect.left, rect.top
        w, h = rect.right - x, rect.bottom - y
        raw = grab(x, y, w, h)
        Path(sys.argv[2]).write_bytes(raw)
        print(f"{x} {y} {w} {h}")
        return

    # compare mode: argv[2] = with-window raw, argv[3] = backdrop raw, argv[4] = w,h
    with_raw = Path(sys.argv[2]).read_bytes()
    back_raw = Path(sys.argv[3]).read_bytes()
    w, h = map(int, sys.argv[4].split(","))

    corners = {"TL": (0, 0), "TR": (w - 1, 0), "BL": (0, h - 1), "BR": (w - 1, h - 1)}
    print(f"comparing {w}x{h}\n")
    verdict = {}
    for name, (cx, cy) in corners.items():
        a = px(with_raw, w, cx, cy)
        b = px(back_raw, w, cx, cy)
        changed = a != b
        verdict[name] = "SQUARE" if changed else "ROUNDED"
        print(f"  {name} ({cx},{cy})  window={a}  backdrop={b}  -> {verdict[name]}")

    ca = px(with_raw, w, w // 2, h // 2)
    cb = px(back_raw, w, w // 2, h // 2)
    print(f"\n  centre  window={ca} backdrop={cb} changed={ca != cb} (must be True)")

    all_rounded = all(v == "ROUNDED" for v in verdict.values())
    print("\n" + ("PASS - all four corners masked" if all_rounded
                  else f"FAIL - {verdict}"))
    if ca == cb:
        print("WARNING: centre also unchanged - geometry is wrong, ignore result")


if __name__ == "__main__":
    main()
