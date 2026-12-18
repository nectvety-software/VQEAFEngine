#!/usr/bin/env python3
"""Generate the streamed sector meshes for the FPS scene.

Each sector is a tiny binary mesh, not source code: the QEAF module reads it at
runtime with ``api->read_file("assets/sectors/sector_N.msh")`` and evicts it
when the player leaves. Keeping the generator in the repo (instead of only the
binaries) is what makes the format reviewable and the assets reproducible.

Layout (little-endian)::

    header  32 bytes
      0  char[4] "QMSH"
      4  u16 version (1)
      6  u16 sector id
      8  u16 wall count
     10  u16 floor RGB565
     12  u16 ceiling RGB565
     14  u16 reserved
     16  i32 min_x, max_x, min_z, max_z   (Q16.16 world units)
    wall    20 bytes each
      0  i32 x0, z0, x1, z1               (Q16.16)
     16  i16 height (world units, reserved)
     18  i16 texture id

Usage: python examples/game3d-qeapp-native/tools/gen_sectors.py
"""
from __future__ import annotations

import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets" / "sectors"
FX = 1 << 16


def fx(value: float) -> int:
    return int(round(value * FX))


def wall(x0: float, z0: float, x1: float, z1: float, tex: int) -> bytes:
    return struct.pack("<iiiihh", fx(x0), fx(z0), fx(x1), fx(z1), 3, tex)


# (id, z range, floor, ceiling, walls). The corridor is x in [-4, 4]; sector
# boundaries are open so the player walks from one into the next.
SECTORS = [
    (
        0, (-8, 8), 0x3186, 0x0841,
        [
            wall(-4, -8, -4, 8, 0),
            wall(4, -8, 4, 8, 0),
            wall(-4, -8, 4, -8, 0),
            # A free-standing crate the player can walk around.
            wall(1, 2, 2, 2, 1), wall(2, 2, 2, 3, 1),
            wall(2, 3, 1, 3, 1), wall(1, 3, 1, 2, 1),
        ],
    ),
    (
        1, (8, 24), 0x2945, 0x1082,
        [
            wall(-4, 8, -4, 24, 1),
            wall(4, 8, 4, 24, 1),
            # Diagonal cover: leaves a gap on the left to walk through.
            wall(4, 12, 1, 16, 1),
        ],
    ),
    (
        2, (24, 40), 0x4208, 0x18C3,
        [
            wall(-4, 24, -4, 40, 2),
            wall(4, 24, 4, 40, 2),
            wall(-4, 40, 4, 40, 2),
            # Two pillars frame the exit.
            wall(-2, 32, -2, 34, 0), wall(2, 32, 2, 34, 0),
        ],
    ),
]


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for sid, (z0, z1), floor, ceil, walls in SECTORS:
        data = struct.pack(
            "<4sHHHHHHiiii", b"QMSH", 1, sid, len(walls), floor, ceil, 0,
            fx(-4), fx(4), fx(z0), fx(z1),
        ) + b"".join(walls)
        path = OUT / f"sector_{sid}.msh"
        path.write_bytes(data)
        print(f"{path.relative_to(ROOT)}: {len(walls)} walls, {len(data)} bytes")


if __name__ == "__main__":
    main()
