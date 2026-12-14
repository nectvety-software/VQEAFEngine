"""Win32 touch bridge for the embedded Redmi Note 7 Pro VM screen."""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt

user32 = ctypes.WinDLL("user32", use_last_error=True)
user32.PostMessageW.argtypes = (wt.HWND, wt.UINT, wt.WPARAM, wt.LPARAM)

WM_LBUTTONDOWN = 0x0201
WM_LBUTTONUP = 0x0202


def _lparam(x: int, y: int) -> int:
    return ((max(0, int(y)) & 0xFFFF) << 16) | (max(0, int(x)) & 0xFFFF)


def send_touch(hwnd: int, x: int, y: int, pressed: bool) -> None:
    """Post a touch down/up to the simulator window in client coordinates."""
    if not hwnd:
        return
    message = WM_LBUTTONDOWN if pressed else WM_LBUTTONUP
    user32.PostMessageW(int(hwnd), message, 1 if pressed else 0, _lparam(x, y))
