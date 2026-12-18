#!/usr/bin/env python3
"""Generate assets/map.bin for the FPS shooter.

The map is one file so the app can genuinely stream *parts* of it with
``api->read_file_part()``: a fixed index at the top says where each sector
lives, and the app reads only the sector the player is standing in.

Layout (little-endian)::

    header 16 bytes
      0  char[4] "QMAP"
      4  u16 version (1)
      6  u16 sector count
      8  u32 index offset
     12  u32 reserved
    index, 24 bytes per sector
      0  u32 sector offset
      4  u32 sector size
      8  i32 min_x, max_x, min_z, max_z
    sector, 32-byte header + walls + enemies
      0  char[4] "QSEC"
      4  u16 id
      6  u16 wall count
      8  u16 enemy count
     10  u16 floor RGB565
     12  u16 ceiling RGB565
     14  u16 reserved
     16  i32 min_x, max_x, min_z, max_z
    wall  20 bytes: i32 x0, z0, x1, z1; i16 height; i16 texture
    enemy 12 bytes: i32 x, z; u16 hp; u16 type

Usage: python examples/fps-shooter-qeapp-native/tools/gen_map.py
"""
from __future__ import annotations

import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets" / "map.bin"
FX = 1 << 16


def fx(value: float) -> int:
    return int(round(value * FX))


def wall(x0: float, z0: float, x1: float, z1: float, tex: int) -> bytes:
    return struct.pack("<iiiihh", fx(x0), fx(z0), fx(x1), fx(z1), 3, tex)


def enemy(x: float, z: float, hp: int = 30, kind: int = 0) -> bytes:
    return struct.pack("<iihh", fx(x), fx(z), hp, kind)


def arena(z0: float, z1: float, floor: int, ceil: int, extra: list[bytes],
          enemies: list[bytes]) -> dict:
    walls = [wall(-8, z0, -8, z1, 0), wall(8, z0, 8, z1, 0)] + extra
    return {
        "min_x": fx(-8), "max_x": fx(8), "min_z": fx(z0), "max_z": fx(z1),
        "floor": floor, "ceil": ceil, "walls": walls, "enemies": enemies,
    }


SECTORS = [
    arena(-8, 8, 0x5AEB, 0x18C3,
          [wall(-8, -8, 8, -8, 0),
           wall(-8, 6, -2, 6, 1), wall(2, 6, 8, 6, 1),
           wall(3, 2, 5, 2, 1), wall(5, 2, 5, 4, 1),
           wall(5, 4, 3, 4, 1), wall(3, 4, 3, 2, 1)],
          [enemy(0, 7), enemy(-3, 7)]),
    arena(8, 20, 0x4228, 0x2104,
          [wall(4, 12, 1, 16, 2)],
          [enemy(1, 16), enemy(-2, 18)]),
    arena(20, 32, 0x52AA, 0x2945,
          [wall(-8, 26, -2, 26, 3), wall(2, 26, 8, 26, 3)],
          [enemy(0, 28), enemy(4, 30)]),
    arena(32, 44, 0x6318, 0x3186,
          [wall(-8, 44, 8, 44, 2)],
          [enemy(0, 38), enemy(-3, 40), enemy(3, 42)]),
]


def main() -> None:
    OUT.parent.mkdir(parents=True, exist_ok=True)
    count = len(SECTORS)
    index_offset = 16
    data_offset = index_offset + count * 24
    blobs = []
    for sid, sec in enumerate(SECTORS):
        head = struct.pack(
            "<4sHHHHHHiiii", b"QSEC", sid, len(sec["walls"]),
            len(sec["enemies"]), sec["floor"], sec["ceil"], 0,
            sec["min_x"], sec["max_x"], sec["min_z"], sec["max_z"])
        blobs.append(head + b"".join(sec["walls"]) + b"".join(sec["enemies"]))
    header = struct.pack("<4sHHII", b"QMAP", 1, count, index_offset, 0)
    index = bytearray()
    offset = data_offset
    for sid, sec in enumerate(SECTORS):
        blob = blobs[sid]
        index += struct.pack("<IIiiii", offset, len(blob), sec["min_x"],
                             sec["max_x"], sec["min_z"], sec["max_z"])
        offset += len(blob)
    OUT.write_bytes(header + bytes(index) + b"".join(blobs))
    print(f"{OUT.relative_to(ROOT)}: {count} sectors, {OUT.stat().st_size} bytes")


if __name__ == "__main__":
    main()
