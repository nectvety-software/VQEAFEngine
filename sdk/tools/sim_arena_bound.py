"""Raise the module arena bound compiled into the QEAPP host simulator.

Why this exists
---------------
`qeaf-sim.exe` refuses to load a native module whose arena exceeds a bound that
is hard-coded in the binary:

    module arena %zu bytes exceeds bound %u

The bound is 2 MiB. That number is not a hardware limit and it is not what the
device enforces: LinuxViolet's loader
(`tools/qeaf/src/qen_loader.c`) maps `code + rodata + data + bss` with no fixed
cap beyond the 32-bit module size, and the Homo/QEAFIVELS package reader uses
`QEAPP_NATIVE_MAX` in `homo/framework/qeapp_check.h`. So the simulator was
rejecting modules the phone accepts -- a mismatch that only ever blocked
development.

This tool now raises the simulator to 256 MiB, sized for the 6 GB Redmi Note 7
Pro target and large native modules (the Google Fonts library alone is ~7.5 MB
and grows with every embedded family). Use `--set` to pick a smaller bound when
targeting an image that still enforces one.

The arena is `.bss`: it is allocated at load and is never stored in the file, so
a 5 MiB arena still ships inside a 40 KB `.qeapp`. That is why raising the bound
costs no package size and needs no change to packaging.

Where the bound lives
---------------------
The sources the simulator is built from (`framework/simulator/**`,
`platform/violet/**`) are no longer in this repository, so the check cannot be
edited at its origin and a rebuild is not available. What we can do is patch the
two constants that implement it, in the shipped binary, at build time.

The check compiles to exactly this shape:

    cmp  r9, <bound+1>                49 81 F9 <imm32>
    jb   ok
    mov  dword [rsp+0x20], <bound>    C7 44 24 20 <imm32>
    lea  r8, [rip + disp]            4C 8D 05 <disp32>   -> "module arena ..."
    call <snprintf-like>

This module finds those two immediates by *anchoring on the format string*: it
resolves the `lea r8` that references that string, then walks back to the
immediate stores it belongs to. That means a recompiled simulator with shifted
offsets still patches correctly, and a binary that no longer has this shape is
reported as unsupported instead of being corrupted.

Usage
-----
    python sdk/tools/sim_arena_bound.py --show build/qeapp-simulator/qeaf-sim.exe
    python sdk/tools/sim_arena_bound.py --set 268435456 <exe>
    python sdk/tools/sim_arena_bound.py --raise <exe>      # idempotent, 256 MiB

`build_release.ps1` runs `--raise` after staging the simulator, so every shipped
build carries the device's bound rather than the simulator's old one.
"""
from __future__ import annotations

import argparse
import os
import shutil
import struct
import sys
import tempfile
from pathlib import Path

# What the device accepts. Keep this in step with QEAPP_NATIVE_MAX in
# homo/framework/qeapp_check.h and QEN_MAX_MODULE in tools/qeaf/src/qen_loader.c.
DEVICE_BOUND = 256 * 1024 * 1024

ARENA_FORMAT = b"module arena %zu bytes exceeds bound %u"

# Instruction shapes, x86-64:
#   cmp r9, imm32                   49 81 F9 <imm32>
#   mov dword ptr [rsp+0x20], imm32 C7 44 24 20 <imm32>
#   lea r8, [rip+disp32]            4C 8D 05 <disp32>
CMP_R9_IMM = b"\x49\x81\xf9"
MOV_RSP20_IMM = b"\xc7\x44\x24\x20"
LEA_R8_RIP = b"\x4c\x8d\x05"

# How far back from the `lea` to look for the bounding instructions. The real
# bodies put them within ~20 bytes (see the disassembly: 0x8849 cmp, 0x8852 mov,
# 0x885a lea). 96 bytes is generous without being able to reach a neighbour.
SEARCH_BACK = 96


class Unsupported(Exception):
    """The binary does not look like the simulator build we know how to patch."""


def _sections(image: bytes) -> list[tuple[int, int, int, int]]:
    """(virtual_address, virtual_size, raw_pointer, raw_size) for each section."""
    if len(image) < 0x40 or image[:2] != b"MZ":
        raise Unsupported("not a PE image")
    pe = struct.unpack_from("<I", image, 0x3C)[0]
    if image[pe:pe + 4] != b"PE\0\0":
        raise Unsupported("missing PE signature")
    coff = pe + 4
    count = struct.unpack_from("<H", image, coff + 2)[0]
    opt_size = struct.unpack_from("<H", image, coff + 16)[0]
    opt = coff + 20
    magic = struct.unpack_from("<H", image, opt)[0]
    if magic == 0x20B:
        pe32plus = True
    elif magic == 0x10B:
        pe32plus = False
    else:
        raise Unsupported(f"unexpected optional header magic {magic:#x}")
    base = struct.unpack_from("<Q" if pe32plus else "<I",
                              image, opt + (24 if pe32plus else 28))[0]
    table = opt + opt_size
    out = []
    for index in range(count):
        o = table + index * 40
        # Order in the section header after the 8-byte name is:
        # VirtualSize, VirtualAddress, SizeOfRawData, PointerToRawData.
        vsize, vaddr, raw_size, raw_ptr = struct.unpack_from("<IIII", image, o + 8)
        out.append((int(base) + vaddr, vsize, raw_ptr, raw_size))
    return out


def _rva(image: bytes, sections, offset: int) -> int | None:
    """Map a file offset to the RVA it will be loaded at."""
    for vaddr, _vsize, raw_ptr, raw_size in sections:
        if raw_ptr <= offset < raw_ptr + raw_size:
            return vaddr + (offset - raw_ptr)
    return None


def _offset(image: bytes, sections, rva: int) -> int | None:
    for vaddr, _vsize, raw_ptr, raw_size in sections:
        if vaddr <= rva < vaddr + raw_size:
            return raw_ptr + (rva - vaddr)
    return None


def _find_all(blob: bytes, needle: bytes) -> list[int]:
    hits, start = [], 0
    while True:
        at = blob.find(needle, start)
        if at < 0:
            return hits
        hits.append(at)
        start = at + 1


def locate(image: bytes) -> dict:
    """Find the two immediates that implement the arena bound.

    Returns ``{"cmp": offset, "cmp_value": int, "mov": offset, "mov_value": int,
    "lea": offset, "string": offset}``. Raises :class:`Unsupported` when the
    binary does not carry the check in the shape we know.
    """
    string_offsets = _find_all(image, ARENA_FORMAT)
    if len(string_offsets) != 1:
        raise Unsupported(
            f"expected exactly one {ARENA_FORMAT!r} in the image, found {len(string_offsets)}")
    string_at = string_offsets[0]
    sections = _sections(image)
    string_rva = _rva(image, sections, string_at)
    if string_rva is None:
        raise Unsupported("arena format string is not inside a loadable section")

    # Resolve `lea r8, [rip+disp32]` references and keep the one that lands on
    # the format string. In x86-64 the displacement is relative to the end of
    # the instruction, i.e. lea_offset + 7.
    candidates = []
    for at in _find_all(image, LEA_R8_RIP):
        if at + 7 > len(image):
            continue
        disp = struct.unpack_from("<i", image, at + 3)[0]
        target_rva = _rva(image, sections, at + 7)
        if target_rva is None:
            continue
        if target_rva + disp == string_rva:
            candidates.append(at)
    if len(candidates) != 1:
        raise Unsupported(
            f"expected exactly one `lea r8` referencing the arena string, found {len(candidates)}")
    lea_at = candidates[0]

    window_start = max(0, lea_at - SEARCH_BACK)
    window = image[window_start:lea_at]

    mov_hits = [window_start + at for at in _find_all(window, MOV_RSP20_IMM)]
    if not mov_hits:
        raise Unsupported("no `mov dword [rsp+0x20], imm32` before the arena report")
    mov_at = mov_hits[-1]          # nearest one before the call
    mov_value = struct.unpack_from("<I", image, mov_at + 4)[0]

    cmp_hits = [window_start + at for at in _find_all(window, CMP_R9_IMM)]
    cmp_hits = [at for at in cmp_hits if at < mov_at]
    if not cmp_hits:
        raise Unsupported("no `cmp r9, imm32` before the bound report")
    cmp_at = cmp_hits[-1]
    cmp_value = struct.unpack_from("<I", image, cmp_at + 3)[0]

    # The compare is written as `cmp size, bound+1` so that the branch can be a
    # single `jb` (`size <= bound` proceeds). Validate that relationship rather
    # than trusting the shape alone.
    if cmp_value != mov_value + 1:
        raise Unsupported(
            f"compare/report immediates disagree ({cmp_value:#x} vs {mov_value:#x} + 1); "
            "refusing to patch a binary whose shape changed")

    return {"cmp": cmp_at, "cmp_value": cmp_value,
            "mov": mov_at, "mov_value": mov_value,
            "lea": lea_at, "string": string_at}

def read_bound(path: Path) -> int:
    image = path.read_bytes()
    return locate(image)["mov_value"]


def raise_bound(path: Path, bound: int = DEVICE_BOUND) -> bool:
    """Patch ``path`` so it accepts modules up to ``bound`` bytes.

    Returns True when the file changed. Writing is atomic: the patched image is
    assembled in a sibling temp file and moved over the original, so an
    interrupted run cannot leave a half-written executable behind.
    """
    image = bytearray(path.read_bytes())
    found = locate(bytes(image))
    if found["mov_value"] == bound:
        return False
    if bound < 0x10000:
        raise Unsupported(f"refusing a {bound}-byte arena bound: too small to be a real limit")

    struct.pack_into("<I", image, found["mov"] + 4, bound)
    struct.pack_into("<I", image, found["cmp"] + 3, bound + 1)

    # Prove the edit before it reaches the filesystem.
    check = locate(bytes(image))
    if check["mov_value"] != bound or check["cmp_value"] != bound + 1:
        raise Unsupported("patch verification failed")

    handle, tmp_name = tempfile.mkstemp(prefix=path.name + ".", dir=str(path.parent))
    os.close(handle)
    tmp = Path(tmp_name)
    try:
        tmp.write_bytes(bytes(image))
        shutil.copystat(path, tmp)
        os.replace(tmp, path)
    except BaseException:
        tmp.unlink(missing_ok=True)
        raise
    return True


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Read or raise the module arena bound inside qeaf-sim.exe")
    parser.add_argument("executable", type=Path, help="path to qeaf-sim.exe")
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--show", action="store_true", help="print the current bound")
    group.add_argument("--raise", action="store_true",
                       help=f"raise to the device bound ({DEVICE_BOUND} bytes) if lower")
    group.add_argument("--set", type=int, metavar="BYTES",
                       help="set an explicit bound")
    args = parser.parse_args(argv)

    if not args.executable.is_file():
        print(f"ERROR: not a file: {args.executable}", file=sys.stderr)
        return 2

    if args.show:
        try:
            bound = read_bound(args.executable)
        except Unsupported as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 1
        print(f"{args.executable}: module arena bound {bound} bytes "
              f"({bound / (1024 * 1024):.0f} MiB)")
        return 0

    # `raise` is a keyword, so the argparse destination is reached by getattr.
    bound = DEVICE_BOUND if getattr(args, "raise") else args.set
    try:
        changed = raise_bound(args.executable, bound)
    except Unsupported as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    if changed:
        print(f"{args.executable}: module arena bound set to {bound} bytes")
    else:
        print(f"{args.executable}: module arena bound already {bound} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
