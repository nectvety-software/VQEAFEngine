"""Dismiss the first-run setup dialog, then capture the main window.

The first-run dialog is modal and disables the main window, so `PrintWindow` on it
returns a grey placeholder. Close the dialog by clicking its button, then wait for
the main window to re-enable.
"""
from __future__ import annotations

import ctypes
import ctypes.wintypes as wt
import time

user32 = ctypes.WinDLL("user32", use_last_error=True)

BM_CLICK = 0x00F5


def windows() -> list[tuple[int, str, bool]]:
    out = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum(hwnd, _):
        length = user32.GetWindowTextLengthW(hwnd)
        if length:
            buf = ctypes.create_unicode_buffer(length + 1)
            user32.GetWindowTextW(hwnd, buf, length + 1)
            if user32.IsWindowVisible(hwnd):
                out.append((hwnd, buf.value, bool(user32.IsWindowEnabled(hwnd))))
        return True

    user32.EnumWindows(enum, 0)
    return out


def children(hwnd: int) -> list[tuple[int, str, str]]:
    out = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def enum(child, _):
        cls = ctypes.create_unicode_buffer(256)
        user32.GetClassNameW(child, cls, 256)
        text = ctypes.create_unicode_buffer(512)
        user32.GetWindowTextW(child, text, 512)
        out.append((child, cls.value, text.value))
        return True

    user32.EnumChildWindows(hwnd, enum, 0)
    return out


for hwnd, title, enabled in windows():
    if "VQEAFEngine" not in title:
        continue
    print(f"{hwnd}  {title!r}  enabled={enabled}")
    for child, cls, text in children(hwnd):
        if cls.startswith("Button") or cls.startswith("QPushButton"):
            print(f"    button {child} cls={cls} text={text!r}")

print("--- clicking buttons inside the first-run dialog ---")
for hwnd, title, enabled in windows():
    if "Thiết lập" in title or "setup" in title.lower():
        for child, cls, text in children(hwnd):
            if "Button" in cls and text:
                print(f"  click {text!r}")
                user32.SendMessageW(child, BM_CLICK, 0, 0)
        time.sleep(2)

time.sleep(2)
print("--- after ---")
for hwnd, title, enabled in windows():
    if "VQEAFEngine" in title:
        print(f"{hwnd}  {title!r}  enabled={enabled}")
