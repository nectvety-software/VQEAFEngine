"""make_icon.py - generates assets/icon.rgba (64x64, 8-bit BGRA, straight alpha)
and assets/icon.png (256x256 preview) for the Popup Notify demo.

The glyph is a white bell with a red badge on a blue rounded square, rendered
4x supersampled and downsampled for clean anti-aliased edges.
"""
from pathlib import Path

from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parents[1]
ASSETS = HERE / "assets"
S = 4  # supersample factor
N = 64 * S


def build():
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    blue = (11, 87, 208, 255)
    blue_dark = (8, 64, 160, 255)
    white = (255, 255, 255, 255)
    red = (179, 38, 30, 255)

    # Rounded square background with a subtle two-tone split.
    d.rounded_rectangle([0, 0, N - 1, N - 1], radius=14 * S, fill=blue)
    d.rounded_rectangle([0, N // 2, N - 1, N - 1], radius=14 * S, fill=blue_dark)
    d.rectangle([0, 0, N - 1, N // 2 + 14 * S], fill=blue)

    # Bell: knob, dome, flared skirt, lip and clapper.
    d.ellipse([128 * S - 11 * S, 34 * S, 128 * S + 11 * S, 56 * S], fill=white)
    d.ellipse([69 * S, 44 * S, 187 * S, 190 * S], fill=white)
    d.polygon([(68 * S, 150 * S), (188 * S, 150 * S), (212 * S, 196 * S), (44 * S, 196 * S)], fill=white)
    d.ellipse([40 * S, 182 * S, 216 * S, 208 * S], fill=white)
    d.ellipse([128 * S - 14 * S, 208 * S, 128 * S + 14 * S, 236 * S], fill=white)

    # Red badge with a white ring, top-right.
    cx, cy, r = 190 * S, 62 * S, 24 * S
    d.ellipse([cx - r - 5 * S, cy - r - 5 * S, cx + r + 5 * S, cy + r + 5 * S], fill=white)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=red)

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
