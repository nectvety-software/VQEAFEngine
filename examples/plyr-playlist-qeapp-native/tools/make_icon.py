#!/usr/bin/env python3
"""make_icon.py - generates assets/icon.rgba (64x64, 8-bit BGRA, straight alpha)
and assets/icon.png (256x256 preview) for the Playlist Player app.

The glyph is a coral play triangle above three white playlist lines on a dark
rounded square, rendered 4x supersampled and downsampled for clean edges.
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

    top = (29, 38, 51, 255)
    bottom = (12, 17, 24, 255)
    coral = (255, 95, 82, 255)
    white = (243, 246, 249, 255)
    muted = (147, 161, 176, 255)

    # Rounded square with a subtle top-to-bottom two-tone.
    d.rounded_rectangle([0, 0, N - 1, N - 1], radius=px(15), fill=top)
    d.rounded_rectangle([0, px(32), N - 1, N - 1], radius=px(15), fill=bottom)
    d.rectangle([0, 0, N - 1, px(32) + px(15)], fill=top)
    # Soft inner rim.
    d.rounded_rectangle([px(2), px(2), N - 1 - px(2), N - 1 - px(2)],
                        radius=px(13), outline=(58, 72, 89, 255), width=px(1.5))

    # Coral play triangle, centred slightly above the midpoint.
    d.polygon([(px(22), px(13)), (px(22), px(37)), (px(44), px(25))], fill=coral)

    # Three playlist lines below it (the first is the "now playing" accent).
    for i, (y, x1, colour) in enumerate((
        (43.5, 44, coral),
        (50.5, 44, white),
        (57.0, 34, muted),
    )):
        d.rounded_rectangle([px(10), px(y - 1.8), px(x1), px(y + 1.8)],
                            radius=px(1.8), fill=colour)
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
