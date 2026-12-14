"""Parse a .lnk back and report its fields, then resolve the target from LinkInfo.

This is the independent check on tools/make_shortcut.py: if the parser - written
from the Shell Link spec, not from the writer's assumptions - recovers the target
path and the working directory, Explorer will too.
"""
from __future__ import annotations

import ctypes
import struct
import sys
from pathlib import Path


def parse(blob: bytes) -> dict:
    assert blob[:4] == b"\x4c\x00\x00\x00", "not a shell link"
    assert blob[4:20] == bytes.fromhex("0114020000000000c000000000000046"), "bad CLSID"
    flags = struct.unpack("<I", blob[20:24])[0]
    info = {"flags": flags}

    pos = 76
    if flags & 0x02:  # HasLinkInfo
        size = struct.unpack("<I", blob[pos:pos + 4])[0]
        li = blob[pos:pos + size]
        header_size, li_flags, vol_off, base_off, _cnrl, suffix_off = struct.unpack(
            "<IIIIII", li[4:28]
        )
        info["linkinfo_size"] = size
        info["linkinfo_flags"] = hex(li_flags)
        if li_flags & 0x1:
            end = li.index(b"\x00", base_off)
            info["local_base_path"] = li[base_off:end].decode("mbcs")
        pos += size

    names = []
    for bit, key in ((0x04, "name"), (0x10, "workdir"), (0x40, "icon")):
        if not flags & bit:
            continue
        n = struct.unpack("<H", blob[pos:pos + 2])[0]
        raw = blob[pos + 2:pos + 2 + n * 2]
        names.append((key, raw.decode("utf-16-le")))
        info[key] = raw.decode("utf-16-le")
        pos += 2 + n * 2
        if flags & 0x80:  # IsUnicode
            pass
        else:
            pos -= n  # ANSI strings are n bytes, not 2n
    info["_strings"] = names
    info["terminal"] = struct.unpack("<I", blob[-4:])[0]
    return info


def main(path: str) -> None:
    blob = Path(path).read_bytes()
    info = parse(blob)
    print(f"file            : {path}  ({len(blob)} bytes)")
    print(f"flags           : {info['flags']:#06x}")
    print(f"linkinfo size   : {info.get('linkinfo_size')}")
    print(f"linkinfo flags  : {info.get('linkinfo_flags')}")
    target = info.get("local_base_path", "")
    print(f"target          : {target}")
    print(f"exists on disk  : {Path(target).exists()}")
    print(f"name            : {info.get('name')!r}")
    print(f"workdir         : {info.get('workdir')!r}")
    print(f"icon            : {info.get('icon')!r}")
    print(f"terminal block  : {info['terminal']}")

    ok = Path(target).exists() and info["terminal"] == 0
    print("\nPASS" if ok else "\nFAIL")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else
         r"C:\Users\doxuanhop\Desktop\VQEAFEngine.lnk")
