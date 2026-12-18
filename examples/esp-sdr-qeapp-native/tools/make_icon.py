#!/usr/bin/env python3
"""make_icon.py - generates assets/icon.rgba (64x64, 8-bit BGRA, straight alpha)
and assets/icon.png (256x256 preview) for ESP-SDR.

The glyph is a dark rounded square holding a small waterfall heatmap (blue ->
cyan -> green -> yellow blocks) crossed by a green spectrum trace with a yellow
peak-hold dot, echoing the app's black/blue/cyan/green/yellow/red palette.
Rendered 4x supersampled and downsampled.
"""
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parents[1]
ASSETS = HERE / "assets"
S = 4  # supersample factor
N = 64 * S


def px(v):
    """Design units are 64x64; scale to the supersampled canvas."""
    return int(round(v * S))


def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


STOPS = [
    (0, 0, 0), (0, 0, 140), (0, 150, 220), (0, 220, 80),
    (250, 230, 0), (255, 60, 0), (255, 255, 255),
]


def heat(t):
    f = max(0.0, min(1.0, t)) * (len(STOPS) - 1)
    k = min(int(f), len(STOPS) - 2)
    return lerp(STOPS[k], STOPS[k + 1], f - k)


def build():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    top = (18, 24, 38, 255)
    bottom = (7, 10, 18, 255)

    # Rounded square with a subtle top-to-bottom two-tone.
    d.rounded_rectangle([0, 0, N - 1, N - 1], radius=px(15), fill=top)
    d.rounded_rectangle([0, px(32), N - 1, N - 1], radius=px(15), fill=bottom)
    d.rectangle([0, 0, N - 1, px(32) + px(15)], fill=top)
    d.rounded_rectangle([px(2), px(2), N - 1 - px(2), N - 1 - px(2)],
                        radius=px(13), outline=(44, 60, 84, 255), width=px(1.5))

    # Waterfall heatmap: columns of varying intensity, newest rows at the top.
    cols = 12
    rows = 9
    x0, y0 = px(10), px(24)
    cw = (N - px(20)) // cols
    rh = (N - px(24) - px(10)) // rows
    profile = [0.55, 0.30, 0.20, 0.75, 0.95, 0.45, 0.25, 0.65, 0.90, 0.50, 0.35, 0.22]
    for r in range(rows):
        for c in range(cols):
            base = profile[c]
            # Fade older rows toward the top and add a little column noise.
            fade = 0.35 + 0.65 * (r / max(1, rows - 1))
            jitter = ((c * 37 + r * 19) % 11) / 55.0
            t = base * fade - jitter * 0.35
            col = heat(t)
            X0 = x0 + c * cw
            Y0 = y0 + r * rh
            d.rectangle([X0, Y0, X0 + cw - px(0.7), Y0 + rh - px(0.7)],
                        fill=(col[0], col[1], col[2], 255))

    # Spectrum trace across the waterfall, with a spike and a peak dot.
    pts = []
    for i in range(cols * 4 + 1):
        t = i / (cols * 4)
        x = x0 + t * (N - px(20))
        base_y = 0.42
        for centre, height, width in ((0.34, 0.30, 0.055), (0.66, 0.36, 0.05), (0.84, 0.20, 0.045)):
            base_y -= height * max(0.0, 1.0 - abs(t - centre) / width)
        y = y0 + base_y * (rows * rh)
        y = max(y0 + px(1.0), min(y0 + rows * rh - px(1.0), y))
        pts.append((x, y))
    d.line(pts, fill=(70, 255, 140, 255), width=px(2.0), joint="curve")
    peak = min(pts, key=lambda p: p[1])
    d.ellipse([peak[0] - px(2.6), peak[1] - px(3.4), peak[0] + px(2.6), peak[1] + px(1.8)],
              fill=(255, 190, 0, 255))

    # Small frequency-axis ticks along the bottom.
    for c in range(cols + 1):
        x = x0 + c * (N - px(20)) // cols
        d.rectangle([x - px(0.5), N - px(10), x + px(0.5), N - px(7)],
                    fill=(130, 140, 150, 255))
    return img


def main():
    ASSETS.mkdir(parents=True, exist_ok=True)
    big = build()
    small = big.resize((64, 64), Image.LANCZOS)
    bgra = bytearray()
    for r, g, b, a in small.getdata():
        bgra += bytes((b, g, r, a))
    assert len(bgra) == 64 * 64 * 4
    (ASSETS / "icon.rgba").write_bytes(bytes(bgra))
    big.save(ASSETS / "icon.png")
    print("wrote", ASSETS / "icon.rgba", len(bgra), "bytes; icon.png", big.size)


if __name__ == "__main__":
    main()
