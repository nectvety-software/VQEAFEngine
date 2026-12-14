"""Convert a qeaf-sim framebuffer dump (XRGB8888, 720x1560) to a PNG.

The simulator writes raw little-endian XRGB8888 with a 4-byte padding channel;
this turns it into a viewable PNG without pulling in Pillow, so the conversion
also works with the restricted host Python that ships inside the product.
"""
from __future__ import annotations

import struct
import sys
import zlib
from pathlib import Path

WIDTH = 720
HEIGHT = 1560


def raw_to_png(raw: Path, out: Path, width: int = WIDTH, height: int = HEIGHT) -> dict:
    data = raw.read_bytes()
    expect = width * height * 4
    if len(data) != expect:
        raise SystemExit(f"{raw}: {len(data)} bytes, expected {expect} ({width}x{height} XRGB8888)")

    rows = []
    for y in range(height):
        off = y * width * 4
        line = bytearray(b"\x00")  # PNG filter type 0 (None)
        for x in range(width):
            base = off + x * 4
            b, g, r = data[base], data[base + 1], data[base + 2]
            line += bytes((r, g, b))
        rows.append(bytes(line))

    def chunk(tag: bytes, payload: bytes) -> bytes:
        return (struct.pack(">I", len(payload)) + tag + payload
                + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(b"".join(rows), 6))
    png += chunk(b"IEND", b"")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(png)

    # A frame that failed to render is 100% one colour; report the real count
    # so the caller can assert on it instead of trusting the file size.
    colours = {data[i:i + 3] for i in range(0, len(data), 4 * 97)}
    return {"output": str(out), "bytes": out.stat().st_size,
            "sampled_colours": len(colours)}


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit("usage: fb_to_png.py in.raw out.png")
    print(raw_to_png(Path(sys.argv[1]), Path(sys.argv[2])))
