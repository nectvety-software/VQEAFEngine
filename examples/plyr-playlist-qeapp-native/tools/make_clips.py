#!/usr/bin/env python3
"""Render three synthetic QVF clips for the Playlist Player demo.

QVF (docs/MEDIA_LIBRARIES.md, framework/application_api/qeaf_videoplayer.h) is
the native QEAF video container: header 32 bytes + per-frame entry
(u32 raw_size, u32 comp_size) + an LZ4 block per frame of RGB565 pixels.

The scenes below are drawn with numpy into 240x135 RGB565 frames and
compressed with a real LZ4 block encoder (greedy hash table). Nothing is
downloaded and no external video tool is needed, so `qeaf build` can always
reproduce the same `assets/media/clip*.qvf` byte for byte.

Run with the repository venv (numpy is required):

    D:\\desktop-webapps\\VQEAFEngine\\.venv\\Scripts\\python.exe tools\\make_clips.py
"""
from __future__ import annotations

import argparse
from pathlib import Path

import numpy as np

PROJECT = Path(__file__).resolve().parents[1]
DEFAULT_OUT = PROJECT / "assets" / "media"

W, H, FPS = 240, 135, 12
QVF_HEADER = 32
QVF_MAX_COMP = 128 * 1024


# ---------------------------------------------------------------- RGB565

def rgb(hex_value: int) -> np.ndarray:
    """0xRRGGBB -> uint16 RGB565 scalar (5-6-5)."""
    r = (hex_value >> 16) & 0xFF
    g = (hex_value >> 8) & 0xFF
    b = hex_value & 0xFF
    return np.uint16(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))


def gradient_rows(top: int, bottom: int, y0: int, y1: int) -> np.ndarray:
    """Constant rows from y0 (top colour) to y1-1 (bottom colour)."""
    t = np.linspace(0.0, 1.0, max(1, y1 - y0))[:, None]
    a = np.array([(top >> 16) & 0xFF, (top >> 8) & 0xFF, top & 0xFF], dtype=np.float32)
    b = np.array([(bottom >> 16) & 0xFF, (bottom >> 8) & 0xFF, bottom & 0xFF], dtype=np.float32)
    mix = (a[None, :] * (1.0 - t) + b[None, :] * t).round().astype(np.int32)
    return ((mix[:, 0] & 0xF8) << 8) | ((mix[:, 1] & 0xFC) << 3) | (mix[:, 2] >> 3)


def paste(frame: np.ndarray, x0: int, y0: int, x1: int, y1: int, colour: int) -> None:
    x0 = max(0, x0)
    y0 = max(0, y0)
    x1 = min(W, x1)
    y1 = min(H, y1)
    if x1 > x0 and y1 > y0:
        frame[y0:y1, x0:x1] = rgb(colour)


def disc(frame: np.ndarray, cx: int, cy: int, radius: int, colour: int) -> None:
    yy, xx = np.ogrid[0:H, 0:W]
    mask = (xx - cx) ** 2 + (yy - cy) ** 2 <= radius * radius
    frame[mask] = rgb(colour)


def ellipse(frame: np.ndarray, cx: int, cy: int, rx: int, ry: int, colour: int) -> None:
    yy, xx = np.ogrid[0:H, 0:W]
    mask = ((xx - cx) / float(rx)) ** 2 + ((yy - cy) / float(ry)) ** 2 <= 1.0
    frame[mask] = rgb(colour)


def triangle(frame: np.ndarray, apex_x: int, apex_y: int, base_y: int, half_w: int,
             colour: int, x_limit: int = W) -> None:
    for y in range(max(0, apex_y), min(H, base_y)):
        frac = (y - apex_y) / max(1, base_y - apex_y)
        half = int(half_w * frac)
        paste(frame, apex_x - half, y, min(x_limit, apex_x + half + 1), y + 1, colour)


# ---------------------------------------------------------------- LZ4 block

def lz4_compress_block(src: bytes) -> bytes:
    """Minimal spec-conformant LZ4 block encoder (greedy 4-byte hash)."""
    n = len(src)
    out = bytearray()
    table: dict[bytes, int] = {}
    anchor = 0
    pos = 0
    limit = n - 12  # last match may not start inside the last 12 bytes
    while pos < limit:
        key = src[pos:pos + 4]
        cand = table.get(key)
        table[key] = pos
        if cand is not None and pos - cand <= 65535 and src[cand:cand + 4] == key:
            length = 4
            max_len = n - 5 - pos  # keep the last 5 bytes literal
            while length < max_len and src[cand + length] == src[pos + length]:
                length += 1
            lit = pos - anchor
            ml = length - 4
            token = (min(lit, 15) << 4) | min(ml, 15)
            out.append(token)
            if lit >= 15:
                rest = lit - 15
                while rest >= 255:
                    out.append(255)
                    rest -= 255
                out.append(rest)
            out += src[anchor:pos]
            offset = pos - cand
            out.append(offset & 0xFF)
            out.append((offset >> 8) & 0xFF)
            if ml >= 15:
                rest = ml - 15
                while rest >= 255:
                    out.append(255)
                    rest -= 255
                out.append(rest)
            pos += length
            anchor = pos
            continue
        pos += 1
    # Final literal-only sequence (also covers blocks with no match at all).
    lit = n - anchor
    out.append(min(lit, 15) << 4)
    if lit >= 15:
        rest = lit - 15
        while rest >= 255:
            out.append(255)
            rest -= 255
        out.append(rest)
    out += src[anchor:n]
    return bytes(out)


def lz4_decompress_block(src: bytes, raw_size: int) -> bytes:
    """Reference decoder mirroring qeaf_vp_lz4() to self-check every frame."""
    out = bytearray()
    ip = 0
    n = len(src)
    while ip < n:
        token = src[ip]
        ip += 1
        lit = token >> 4
        if lit == 15:
            while True:
                add = src[ip]
                ip += 1
                lit += add
                if add != 255:
                    break
        out += src[ip:ip + lit]
        ip += lit
        if ip >= n:
            break
        offset = src[ip] | (src[ip + 1] << 8)
        ip += 2
        if offset == 0 or offset > len(out):
            raise ValueError("bad lz4 offset")
        mlen = token & 0x0F
        if mlen == 15:
            while True:
                add = src[ip]
                ip += 1
                mlen += add
                if add != 255:
                    break
        mlen += 4
        start = len(out) - offset
        for k in range(mlen):
            out.append(out[start + k])
    if len(out) != raw_size:
        raise ValueError("lz4 size mismatch: %d != %d" % (len(out), raw_size))
    return bytes(out)


# ---------------------------------------------------------------- scenes

def clip_sunrise(frame_index: int, count: int) -> np.ndarray:
    """Clip 1 - sunrise over a bay: rising sun, island silhouettes, reflection."""
    t = frame_index / max(1, count - 1)          # 0..1 across the clip
    frame = np.zeros((H, W), dtype=np.uint16)
    horizon = 86
    frame[:horizon] = gradient_rows(0x1B2440, 0xFF9E5E, 0, horizon)[:, None]
    frame[horizon:] = gradient_rows(0x11607F, 0x083650, horizon, H)[:, None]

    sun_x = 158
    sun_y = 92 - int(round(t * 36))              # rises from the horizon
    # Soft halo rings then the disc (flat colours keep LZ4 happy).
    disc(frame, sun_x, sun_y, 20, 0xF08A4B)
    if sun_y < horizon:
        paste(frame, sun_x - 22, horizon, sun_x + 22, horizon + 1, 0x11607F)
    disc(frame, sun_x, sun_y, 14, 0xFFD27A)

    # Islands: flat trapezoid silhouettes sitting on the horizon.
    for x in range(20, 108):
        hgt = 10 - abs(x - 64) // 8
        if hgt > 0 and hgt < 10:
            paste(frame, x, horizon - hgt, x + 1, horizon, 0x142C40)
    for x in range(150, 232):
        hgt = 7 - abs(x - 192) // 10
        if hgt > 0 and hgt < 7:
            paste(frame, x, horizon - hgt, x + 1, horizon, 0x16324A)

    # Reflection column under the sun with a shimmering width.
    shimmer = 4 + int(round(3.0 * np.sin(t * 6.28 * 3.0)))
    for y in range(horizon, H):
        depth = y - horizon
        half = max(2, shimmer + depth // 9)
        if (depth // 3) % 2 == 0:
            paste(frame, sun_x - half, y, sun_x + half, y + 1, 0xFFB35C)
        else:
            paste(frame, sun_x - half + 2, y, sun_x + half - 2, y + 1, 0xF08A4B)

    # Wave dashes row by row, sliding sideways.
    slide = (frame_index * 3) % 60
    for row, y in enumerate(range(horizon + 4, H, 8)):
        colour = 0x6FC7D8 if row % 2 == 0 else 0x2C86A0
        x0 = (slide + row * 17) % (W + 40) - 40
        paste(frame, x0, y, x0 + 26, y + 1, colour)
        paste(frame, x0 + 90, y, x0 + 118, y + 1, colour)
    return frame


def clip_city(frame_index: int, count: int) -> np.ndarray:
    """Clip 2 - city at night: lit windows appear, a car light crosses the road."""
    t = frame_index / max(1, count - 1)
    frame = np.zeros((H, W), dtype=np.uint16)
    ground = 90
    frame[:ground] = gradient_rows(0x0B1026, 0x1D2748, 0, ground)[:, None]
    frame[ground:] = rgb(0x0E1220)

    # Moon and a handful of flat stars.
    disc(frame, 196, 26, 11, 0xD9DDF0)
    disc(frame, 200, 22, 9, 0x0B1026)
    for sx, sy in ((24, 18), (60, 34), (96, 14), (132, 28), (170, 12), (222, 40), (46, 52)):
        paste(frame, sx, sy, sx + 1, sy + 1, 0xE8ECF8)

    # Buildings from left to right: (x, width, height, colour).
    towers = (
        (6, 30, 58, 0x151C34), (38, 24, 84, 0x1A2342), (64, 34, 48, 0x121830),
        (100, 26, 92, 0x1D2848), (128, 30, 66, 0x151C34), (160, 22, 80, 0x1A2342),
        (184, 30, 52, 0x121830), (216, 22, 70, 0x1C2646),
    )
    for bx, bw, bh, colour in towers:
        paste(frame, bx, ground - bh, bx + bw, ground, colour)

    # Windows switch on over the clip; the pattern is fixed once lit.
    lit_ratio = 0.15 + 0.85 * t
    for bi, (bx, bw, bh, _) in enumerate(towers):
        cols = (bw - 6) // 7
        rows = (bh - 6) // 9
        for r in range(rows):
            for c in range(cols):
                seed = (bi * 73 + r * 31 + c * 17) % 97
                if seed / 97.0 > lit_ratio:
                    continue
                warm = seed % 3 != 0
                colour = 0xFFD166 if warm else 0x8FD8FF
                wx = bx + 4 + c * 7
                wy = ground - bh + 4 + r * 9
                paste(frame, wx, wy, wx + 3, wy + 4, colour)

    # Car light travelling along the road strip near the bottom.
    road_y = 124
    paste(frame, 0, road_y, W, road_y + 2, 0x232A3C)
    car_x = int((frame_index * 4) % (W + 24)) - 24
    paste(frame, car_x, road_y - 2, car_x + 12, road_y, 0xFFE08A)
    paste(frame, car_x - 4, road_y - 1, car_x, road_y + 1, 0xFF6B5C)
    return frame


def clip_hills(frame_index: int, count: int) -> np.ndarray:
    """Clip 3 - autumn hills: drifting clouds and falling leaves."""
    t = frame_index / max(1, count - 1)
    frame = np.zeros((H, W), dtype=np.uint16)
    frame[:] = gradient_rows(0xF2D3A0, 0xFCEFD6, 0, H)[:, None]
    disc(frame, 58, 30, 16, 0xFFF1C4)

    # Three flat hill bands drawn as rows of ellipse caps.
    for cx, cy, rx, ry, colour in ((74, 126, 130, 70, 0xC97B3C),
                                   (190, 138, 120, 78, 0x9C5A2A)):
        yy, xx = np.ogrid[0:H, 0:W]
        mask = ((xx - cx) / float(rx)) ** 2 + ((yy - cy) / float(ry)) ** 2 <= 1.0
        frame[mask] = rgb(colour)

    # Drifting clouds: two flat blobs wrapping around the frame.
    for offset, y, scale in ((0, 26, 1.0), (130, 46, 0.75)):
        cx = int((offset + frame_index * 1.5) % (W + 120)) - 60
        ellipse(frame, cx, y, int(26 * scale), int(8 * scale), 0xFFF7E8)
        ellipse(frame, cx + int(16 * scale), y - int(3 * scale), int(18 * scale),
                int(8 * scale), 0xFFF7E8)
        ellipse(frame, cx - int(18 * scale), y + int(2 * scale), int(14 * scale),
                int(6 * scale), 0xF6EEDC)

    # Pine trees on the near slope (flat triangles + trunks).
    for tx, base, half in ((36, 124, 10), (58, 130, 12), (150, 136, 13),
                           (176, 142, 15), (210, 148, 13)):
        paste(frame, tx - 1, base - 12, tx + 2, base, 0x4A2A14)
        triangle(frame, tx, base - 46, base - 8, half, 0x2F4A2E)
        triangle(frame, tx, base - 38, base - 4, half + 3, 0x24402A)

    # Leaves drifting down with a sway.
    for i in range(7):
        phase = i * 0.9
        ly = int((20 + i * 17 + t * 120) % (H + 10))
        lx = int((30 + i * 31 + 14 * np.sin(t * 6.28 * 2.0 + phase)) % W)
        paste(frame, lx, ly, lx + 3, ly + 2, 0xE07B28 if i % 2 == 0 else 0xD9552B)
    return frame


SCENES = (
    ("clip1.qvf", clip_sunrise, 96),
    ("clip2.qvf", clip_city, 108),
    ("clip3.qvf", clip_hills, 84),
)


# ---------------------------------------------------------------- writer

def encode_clip(path: Path, scene, count: int) -> dict:
    # QVF layout expected by qeaf_videoplayer_open(): header, then one
    # [entry (u32 raw_size, u32 comp_size)][LZ4 block] record per frame, so the
    # next entry immediately follows the compressed payload of the previous one.
    body = bytearray()
    compressed_sizes = []
    for index in range(count):
        frame = scene(index, count)
        raw = frame.astype("<u2").tobytes()
        assert len(raw) == W * H * 2, len(raw)
        comp = lz4_compress_block(raw)
        if len(comp) > QVF_MAX_COMP:
            raise ValueError("frame %d compressed to %d bytes" % (index, len(comp)))
        # Self-check with the same decoder semantics the app uses.
        if lz4_decompress_block(comp, len(raw)) != raw:
            raise ValueError("lz4 round-trip failed at frame %d" % index)
        body += len(raw).to_bytes(4, "little") + len(comp).to_bytes(4, "little")
        body += comp
        compressed_sizes.append(len(comp))

    header = bytearray(QVF_HEADER)
    header[0:4] = b"QVF1"
    header[4:6] = (1).to_bytes(2, "little")           # version
    header[6:8] = (1).to_bytes(2, "little")           # codec LZ4_RGB565
    header[8:12] = W.to_bytes(4, "little")
    header[12:16] = H.to_bytes(4, "little")
    header[16:18] = FPS.to_bytes(2, "little")
    header[20:24] = count.to_bytes(4, "little")
    header[24:28] = (0).to_bytes(4, "little")         # flags
    blob = bytes(header) + bytes(body)
    check_qvf_layout(blob, count)
    path.write_bytes(blob)
    return {
        "path": path,
        "bytes": path.stat().st_size,
        "frames": count,
        "fps": FPS,
        "min_comp": min(compressed_sizes),
        "max_comp": max(compressed_sizes),
        "avg_comp": sum(compressed_sizes) // len(compressed_sizes),
    }


def check_qvf_layout(blob: bytes, count: int) -> None:
    """Walk the container exactly like qeaf_videoplayer_open() does."""
    raw_need = W * H * 2
    off = QVF_HEADER
    for i in range(count):
        if off + 8 > len(blob):
            raise ValueError("frame table truncated at frame %d" % i)
        raw = int.from_bytes(blob[off:off + 4], "little")
        comp = int.from_bytes(blob[off + 4:off + 8], "little")
        if raw != raw_need or comp == 0 or comp > QVF_MAX_COMP:
            raise ValueError("bad frame entry at frame %d: raw=%d comp=%d" % (i, raw, comp))
        off += 8 + comp
    if off != len(blob):
        raise ValueError("trailing bytes: parsed %d of %d" % (off, len(blob)))


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate the demo QVF playlist clips")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for name, scene, count in SCENES:
        info = encode_clip(args.out / name, scene, count)
        print("%s: %d frames @%d fps, %d bytes (compressed frame avg %d, max %d)"
              % (name, info["frames"], info["fps"], info["bytes"],
                 info["avg_comp"], info["max_comp"]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
