#!/usr/bin/env python3
"""Redraw the DOOM QEAPP runtime icon from the 512x512 key art.

The launcher reads assets/icon.rgba: 64x64, 8-bit BGRA, straight alpha,
exactly 16384 bytes (enforced by sdk/compiler/qecompile.py and
sdk/qeapp/device.py). This script rebuilds it from design/icon-512.png, the
Play Store key art, in premultiplied float space so the squircle edge stays
clean:

  1. premultiply the 512x512 RGBA source;
  2. Lanczos-resample each premultiplied channel to 64x64 in float32;
  3. apply a mild unsharp mask to the premultiplied colour only, clamped to
     the alpha channel so no halo can spill past the squircle edge;
  4. unpremultiply back to straight alpha and write BGRA.

assets/icon-64.png is decoded from the exact bytes written to icon.rgba, so
the preview cannot drift from what the device shows.

Usage:
    python tools/make_icon.py
    python tools/make_icon.py --source design/icon-512.png --sharpen 0.45
"""

import argparse
import hashlib
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parents[1]
ICON_SIZE = 64
ICON_BYTES = ICON_SIZE * ICON_SIZE * 4


def resample(channel, size):
    """Lanczos-resample one float32 channel to size x size."""
    img = Image.fromarray(channel.astype(np.float32), mode="F")
    return np.asarray(img.resize((size, size), Image.Resampling.LANCZOS),
                      dtype=np.float32)


def gaussian_blur(channel, sigma):
    """Separable Gaussian blur of a 2-D float32 array with edge padding."""
    radius = max(1, int(round(sigma * 3.0)))
    taps = np.arange(-radius, radius + 1, dtype=np.float32)
    kernel = np.exp(-(taps * taps) / (2.0 * sigma * sigma))
    kernel /= kernel.sum()
    h, w = channel.shape
    padded = np.pad(channel, ((radius, radius), (0, 0)), mode="edge")
    tmp = np.zeros_like(channel)
    for i, weight in enumerate(kernel):
        tmp += weight * padded[i:i + h, :]
    padded = np.pad(tmp, ((0, 0), (radius, radius)), mode="edge")
    out = np.zeros_like(channel)
    for i, weight in enumerate(kernel):
        out += weight * padded[:, i:i + w]
    return out


def build_icon(source, sharpen=0.45, sigma=0.7):
    """Return (rgba_64x64_uint8, stats) for the runtime icon."""
    src = Image.open(source).convert("RGBA")
    if src.width != src.height or src.width < ICON_SIZE:
        raise SystemExit("source must be a square image at least %dx%d" %
                         (ICON_SIZE, ICON_SIZE))
    rgba = np.asarray(src, dtype=np.float32) / 255.0
    alpha_full = rgba[..., 3:4]
    premul = np.concatenate([rgba[..., :3] * alpha_full, alpha_full], axis=-1)

    small = np.stack([resample(premul[..., c], ICON_SIZE) for c in range(4)],
                     axis=-1)
    alpha = np.clip(small[..., 3], 0.0, 1.0)
    colour = np.clip(small[..., :3], 0.0, alpha[..., None])

    if sharpen > 0.0:
        for c in range(3):
            blurred = gaussian_blur(colour[..., c], sigma)
            colour[..., c] = np.clip(
                colour[..., c] + sharpen * (colour[..., c] - blurred),
                0.0, alpha)

    safe = np.maximum(alpha[..., None], 1e-4)
    straight = np.where(alpha[..., None] > 1e-4, colour / safe, 0.0)
    straight = np.clip(straight, 0.0, 1.0)

    out = np.empty((ICON_SIZE, ICON_SIZE, 4), dtype=np.uint8)
    out[..., 0] = np.rint(straight[..., 0] * 255.0)
    out[..., 1] = np.rint(straight[..., 1] * 255.0)
    out[..., 2] = np.rint(straight[..., 2] * 255.0)
    out[..., 3] = np.rint(alpha * 255.0)

    opaque = out[..., 3] == 255
    partial = (out[..., 3] > 0) & (out[..., 3] < 255)
    stats = {
        "source": src.size,
        "opaque": int(opaque.sum()),
        "partial": int(partial.sum()),
        "transparent": int((out[..., 3] == 0).sum()),
        "mean_rgb": tuple(int(v) for v in out[..., :3][opaque].mean(axis=0)),
        "distinct": int(len(np.unique(out.reshape(-1, 4), axis=0))),
    }
    return out, stats


def write_outputs(rgba, output, preview):
    output.parent.mkdir(parents=True, exist_ok=True)
    bgra = np.ascontiguousarray(rgba[..., [2, 1, 0, 3]]).tobytes()
    if len(bgra) != ICON_BYTES:
        raise SystemExit("icon is %d bytes, expected %d" % (len(bgra), ICON_BYTES))
    output.write_bytes(bgra)

    # Decode the bytes just written, so the preview is the runtime pixels.
    raw = np.frombuffer(output.read_bytes(), dtype=np.uint8)
    decoded = raw.reshape(ICON_SIZE, ICON_SIZE, 4)[..., [2, 1, 0, 3]]
    preview.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.ascontiguousarray(decoded), "RGBA").save(preview)
    return hashlib.sha256(bgra).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--source", type=Path, default=HERE / "design" / "icon-512.png")
    parser.add_argument("--output", type=Path, default=HERE / "assets" / "icon.rgba")
    parser.add_argument("--preview", type=Path, default=HERE / "assets" / "icon-64.png")
    parser.add_argument("--sharpen", type=float, default=0.45,
                        help="unsharp amount (0 disables)")
    parser.add_argument("--sigma", type=float, default=0.7,
                        help="unsharp blur radius in 64px pixels")
    args = parser.parse_args()

    rgba, stats = build_icon(args.source, args.sharpen, args.sigma)
    digest = write_outputs(rgba, args.output, args.preview)
    print("source   %dx%d %s" % (stats["source"][0], stats["source"][1], args.source))
    print("icon     %d bytes  %dx%d BGRA  sha256 %s" %
          (ICON_BYTES, ICON_SIZE, ICON_SIZE, digest[:16]))
    print("pixels   opaque %d  partial %d  transparent %d  distinct %d" %
          (stats["opaque"], stats["partial"], stats["transparent"], stats["distinct"]))
    print("average  #%02X%02X%02X over opaque pixels" % stats["mean_rgb"])


if __name__ == "__main__":
    main()
