"""Measure where each sidebar nav label's TEXT begins, on a deployed screenshot.

Each nav row is [icon] [gap] [text]. Scanning columns for bright glyph pixels
yields runs; the run sitting at least ICON_GAP past the previous run's right edge
is the label. All rows must share one x column - that is what "left aligned"
means here, and it is measurable without reading the CSS.

Measuring "first bright pixel" instead would report a spread made of icon widths
(a house vs a folder vs a book), not text alignment - that was a bug worth
keeping out of this script.
"""
from __future__ import annotations

import sys

from PIL import Image

LUM_TEXT = 110.0   # glyph body; button fill ~30, sidebar bg ~15
ICON_GAP = 5       # columns of nothing that separate icon from label


def lum(p: tuple[int, int, int]) -> float:
    r, g, b = p
    return 0.299 * r + 0.587 * g + 0.114 * b


def bright_runs(px, y0: int, y1: int, x0: int = 15, x1: int = 300):
    """Contiguous column ranges containing at least one bright pixel."""
    runs: list[tuple[int, int]] = []
    start = None
    for x in range(x0, x1):
        hit = any(lum(px[x, y]) >= LUM_TEXT for y in range(y0, y1))
        if hit and start is None:
            start = x
        elif not hit and start is not None:
            runs.append((start, x - 1))
            start = None
    if start is not None:
        runs.append((start, x1 - 1))
    return runs


def text_start(px, y0: int, y1: int) -> tuple[int | None, list]:
    runs = bright_runs(px, y0, y1)
    for i in range(1, len(runs)):
        if runs[i][0] - runs[i - 1][1] >= ICON_GAP:
            return runs[i][0], runs
    return None, runs


def main(path: str, rows: list[tuple[str, int, int]]) -> None:
    img = Image.open(path).convert("RGB")
    px = img.load()

    starts = []
    for label, y0, y1 in rows:
        x, runs = text_start(px, y0, y1)
        starts.append((label, x))
        print(f"  {label:12s} runs={runs[:4]}  text_x={x}")

    xs = [x for _, x in starts if x is not None]
    if len(xs) != len(starts):
        print("FAIL (label not located in one row)")
        return
    spread = max(xs) - min(xs)
    print(f"\ntext_x = {xs}  spread={spread}px  (<=2 px = one shared column)")
    print("PASS" if spread <= 2 else "FAIL")


if __name__ == "__main__":
    p = sys.argv[1] if len(sys.argv) > 1 else \
        r"D:\desktop-webapps\VQEAFEngine\reports\deployed-app.png"
    main(p, [("Trang chu", 82, 97), ("Du an", 126, 141), ("Tai lieu", 174, 189)])
