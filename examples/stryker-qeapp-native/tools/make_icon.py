#!/usr/bin/env python3
"""make_icon.py - generates assets/icon.rgba (64x64, 8-bit BGRA, straight alpha)
and assets/icon.png (256x256 preview) for StrykerApp.

The glyph is a teal shield with a dark inner field and a white terminal prompt
(`>_`), on a dark rounded square. Rendered 4x supersampled and downsampled.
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


def build():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    top = (22, 32, 42, 255)
    bottom = (9, 13, 18, 255)
    accent = (43, 176, 149, 255)
    accent_d = (20, 70, 62, 255)
    inner = (10, 21, 24, 255)
    white = (240, 247, 245, 255)

    # Rounded square with a subtle top-to-bottom two-tone.
    d.rounded_rectangle([0, 0, N - 1, N - 1], radius=px(15), fill=top)
    d.rounded_rectangle([0, px(32), N - 1, N - 1], radius=px(15), fill=bottom)
    d.rectangle([0, 0, N - 1, px(32) + px(15)], fill=top)
    d.rounded_rectangle([px(2), px(2), N - 1 - px(2), N - 1 - px(2)],
                        radius=px(13), outline=(48, 66, 78, 255), width=px(1.5))

    # Shield: pointed bottom, flat shoulders.
    outer = [(px(32), px(7)), (px(53), px(14)), (px(53), px(32)),
             (px(46), px(45)), (px(32), px(57)), (px(18), px(45)),
             (px(11), px(32)), (px(11), px(14))]
    d.polygon(outer, fill=accent)
    inner_pts = [(px(32), px(12)), (px(49), px(17.5)), (px(49), px(31)),
                 (px(43.5), px(42)), (px(32), px(51.5)), (px(20.5), px(42)),
                 (px(15), px(31)), (px(15), px(17.5))]
    d.polygon(inner_pts, fill=inner)
    # A low accent bar at the bottom of the shield for depth.
    d.polygon([(px(32), px(46)), (px(20), px(38)), (px(44), px(38))],
              fill=accent_d)

    # Terminal prompt ">_" in white.
    d.line([(px(22), px(24)), (px(30), px(31)), (px(22), px(38))],
           fill=white, width=px(4), joint="curve")
    d.rounded_rectangle([px(33), px(35.5), px(44), px(39.5)],
                        radius=px(1.5), fill=white)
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
