#!/usr/bin/env python3
"""Regenerate raw-DEFLATE golden fixtures with Python's zlib (the oracle)."""
from __future__ import annotations

import random
import zipfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
FIXTURES = HERE / "fixtures"


def raw_deflate(data: bytes) -> bytes:
    obj = zlib.compressobj(9, zlib.DEFLATED, -15)
    return obj.compress(data) + obj.flush()


def main() -> int:
    FIXTURES.mkdir(parents=True, exist_ok=True)
    rng = random.Random(42)
    cases = {
        "hello": b"hello hello hello hello\n",
        "lorem": (b"Lorem ipsum dolor sit amet, consectetur adipiscing elit. " * 40),
        "binary": bytes(range(256)) * 8,
        "random": bytes(rng.randrange(256) for _ in range(4096)),
    }
    for name, plain in cases.items():
        packed = raw_deflate(plain)
        (FIXTURES / f"{name}.bin").write_bytes(plain)
        (FIXTURES / f"{name}.deflate").write_bytes(packed)
        print("%-8s %6d -> %6d bytes" % (name, len(plain), len(packed)))

    def write_zip(name, entries):
        with zipfile.ZipFile(FIXTURES / name, "w", zipfile.ZIP_STORED) as archive:
            for entry_name, data, method in entries:
                info = zipfile.ZipInfo(entry_name, (1980, 1, 1, 0, 0, 0))
                info.compress_type = method
                # The product is built on Windows, where ZipInfo defaults to
                # create_system=0 (MS-DOS). Force it so the fixture is identical
                # when regenerated on Linux.
                info.create_system = 0
                # Python 3.12 (the product's interpreter) fills external_attr
                # with 0o600 << 16 in writestr; Python 3.14 changed this. Pin the
                # 3.12 value so the fixture is stable across hosts.
                info.external_attr = 0o600 << 16
                archive.writestr(info, data)
        print("%-20s %6d bytes" % (name, (FIXTURES / name).stat().st_size))

    write_zip("python_stored.zip", [
        ("a.txt", b"hello", zipfile.ZIP_STORED),
        ("b.bin", b"\x00\x01\x02\x03", zipfile.ZIP_STORED),
    ])
    write_zip("mixed.zip", [
        ("manifest.json", b"{\"format\":\"qeapp\"}", zipfile.ZIP_STORED),
        ("big.txt", b"abc" * 1000, zipfile.ZIP_DEFLATED),
        ("empty.txt", b"", zipfile.ZIP_STORED),
    ])
    write_zip("traversal.zip", [("../evil.txt", b"x", zipfile.ZIP_STORED)])
    write_zip("duplicate.zip", [
        ("same.txt", b"one", zipfile.ZIP_STORED),
        ("same.txt", b"two", zipfile.ZIP_STORED),
    ])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
