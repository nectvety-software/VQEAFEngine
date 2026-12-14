"""Measure the four corner arcs of the deployed window from a screen grab.

Background (desktop) shows through wherever the widget mask cut the corner, so
the corner test is: the extreme corner pixel is NOT the window background, and
the pixel CORNER_RADIUS inward IS. A square (unmasked) window fails the first
half; an unmasked translucent window without a mask fails it too.
"""
from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image

RADIUS = 12


def is_bg(px: tuple[int, int, int], bg: tuple[int, int, int], tol: int = 6) -> bool:
    return all(abs(a - b) <= tol for a, b in zip(px, bg))


def main(path: str) -> None:
    img = Image.open(path).convert("RGB")
    w, h = img.size
    px = img.load()

    # Desktop colour = what the mask exposes. Sample well outside any corner.
    bg = px[w // 2, 0] if not is_bg(px[6, h // 2], px[10, h // 2]) else px[6, h // 2]
    print(f"image {w}x{h}  background={bg}")

    corners = {
        "TL": (0, 0, 1, 1),
        "TR": (w - 1, 0, -1, 1),
        "BL": (0, h - 1, 1, -1),
        "BR": (w - 1, h - 1, -1, -1),
    }
    results = {}
    for name, (cx, cy, dx, dy) in corners.items():
        # Walk the diagonal: the distance at which we leave the background is
        # the corner's inner radius along the 45-degree line.
        first_solid = None
        for i in range(0, RADIUS + 6):
            p = px[min(max(cx + dx * i, 0), w - 1), min(max(cy + dy * i, 0), h - 1)]
            if not is_bg(p, bg):
                first_solid = i
                break
        results[name] = first_solid
        in1 = first_solid is not None and first_solid >= RADIUS - 2
        print(f"  {name}: corner_is_bg={is_bg(px[cx, cy], bg)} "
              f"diagonal_leaves_bg_at={first_solid} rounded={in1}")

    vals = [v for v in results.values() if v is not None]
    ok_rounded = all(v is not None and v >= RADIUS - 2 for v in results.values())
    spread = (max(vals) - min(vals)) if vals else 99
    print(f"\nall_four_rounded={ok_rounded}  diagonal_spread={spread}px")
    print("PASS" if ok_rounded and spread <= 2 else "FAIL")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else
         r"D:\desktop-webapps\VQEAFEngine\reports\deployed-app.png")
