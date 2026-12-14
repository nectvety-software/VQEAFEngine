"""Repair PC-relative relocation in the staged SDK's minimal .qen linker.

``qenlink.link_objects`` resolves every symbol to an **image-relative** address
(``bases[cat] + sec.base + value``), but it patches the relocation at the
**blob-local** offset ``sec.base + r_offset`` and then does the PC-relative
arithmetic with that blob-local number. For ``.text`` the two spaces coincide
because ``bases["code"] == 0``, so all ordinary code relocations were correct.
For ``.rodata`` and ``.data`` they do not: ``bases[cat]`` equals the length of
the code section, so every PC-relative slot inside a data blob was written
short by exactly ``len(code)``.

The symptom is a pointer table that looks plausible and is off by a constant.
``vqeaf_design_screen_name`` emits ``static const char *names[]``, which clang
turns into a 4-byte self-relative table. With three screens the linker wrote
``1111/1103/1095`` where the object (and a real ELF link) says ``55/47/39``;
the module then read at ``code + len(code) + 55`` and the process died on the
first page switch. Two screens only appeared to work because the bad read
landed in zeroed padding and returned "".

The fix is to keep the blob offset for the write and use the image address for
the relative maths. This script rewrites both the x86_64 and aarch64 relocation
paths, is idempotent, and refuses to run silently when the anchors are missing
so a future SDK bump cannot hide the defect.
"""
from __future__ import annotations

import sys
from pathlib import Path

# --- x86_64: both relative forms need the image address ---------------------
X86_SIG = "def _apply_x86(buf, place, rtype, sym_val, addend):\n"
X86_DOC = (
    "def _apply_x86(buf, place, rtype, sym_val, addend, image_place=None):\n"
    "    if image_place is None:\n"
    "        image_place = place\n"
)
X86_PC32_OLD = "        _patch32(buf, place, sym_val + addend - place)\n"
X86_PC32_NEW = "        _patch32(buf, place, sym_val + addend - image_place)\n"
# The GOTPCREL 8B/reg form shares `_patch32(buf, place, ...)` with PC32, so the
# replacement below is done globally: every relative slot inside a blob must
# use the image address. The 0xFF (call/jmp) form already subtracts its own
# instruction address, so it needs `place - 1` and is left alone.

# --- aarch64: page/adr/branch deltas are computed in image space -------------
A64_SIG = "def _apply_aarch64(buf, place, rtype, sym_val, addend):\n"
A64_DOC = (
    "def _apply_aarch64(buf, place, rtype, sym_val, addend, image_place=None):\n"
    "    if image_place is None:\n"
    "        image_place = place\n"
)

# --- call site --------------------------------------------------------------
CALL_OLD = (
    "            place = sec.base + r_offset\n"
    "            value = sym_value(obj, sym_index)\n"
    "            apply_reloc(blob, place, rtype, value, r_addend)\n"
)
CALL_NEW = (
    "            place = sec.base + r_offset\n"
    "            value = sym_value(obj, sym_index)\n"
    "            # `value` is image-relative while `place` indexes into this\n"
    "            # blob, so a PC-relative relocation must measure from the\n"
    "            # image address of the slot, not its blob offset. For .text\n"
    "            # bases['code'] is 0 and the two agree; for .rodata/.data\n"
    "            # they differ by len(code), which silently truncated every\n"
    "            # stored pointer such as a const char * table.\n"
    "            image_place = place + bases[cat]\n"
    "            apply_reloc(blob, place, rtype, value, r_addend, image_place)\n"
)

MARKER = "image_place = place + bases[cat]"

# Every place-relative delta inside _apply_aarch64 must use image_place.
A64_DELTAS = (
    ("        delta = (target >> 12) - (place >> 12)\n",
     "        delta = (target >> 12) - (image_place >> 12)\n"),
    ("        delta = target - place\n", "        delta = target - image_place\n"),
)


def patch(path: Path) -> str:
    text = path.read_text(encoding="utf-8")
    if MARKER in text:
        return "already"

    for label, needle in (("x86 signature", X86_SIG), ("call site", CALL_OLD)):
        if text.count(needle) != 1:
            raise SystemExit(
                f"{path}: expected exactly one {label}, found {text.count(needle)}. "
                "The SDK linker changed; re-verify the PC-relative fix by hand."
            )

    text = text.replace(X86_SIG, X86_DOC, 1)
    if text.count(X86_PC32_OLD) != 2:
        raise SystemExit(
            f"{path}: expected two `_patch32(buf, place, ...)` sites "
            f"(PC32 + GOTPCREL 8B form), found {text.count(X86_PC32_OLD)}"
        )
    text = text.replace(X86_PC32_OLD, X86_PC32_NEW)
    if "sym_val + addend - place)" in text:
        raise SystemExit(f"{path}: a blob-local relative slot survived the patch")

    if text.count(A64_SIG) != 1:
        raise SystemExit(f"{path}: aarch64 signature is not unique")
    text = text.replace(A64_SIG, A64_DOC, 1)
    for old, new in A64_DELTAS:
        if text.count(old) < 1:
            raise SystemExit(f"{path}: aarch64 delta anchor missing: {old.strip()}")
        text = text.replace(old, new)

    if text.count(CALL_OLD) != 1:
        raise SystemExit(f"{path}: relocation call site is not unique")
    text = text.replace(CALL_OLD, CALL_NEW, 1)

    path.write_text(text, encoding="utf-8")
    return "patched"


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        raise SystemExit("usage: patch_sdk_qenlink.py <sdk/compiler/qenlink.py>")
    target = Path(argv[1])
    if not target.is_file():
        raise SystemExit(f"not found: {target}")
    state = patch(target)
    text = target.read_text(encoding="utf-8")
    for required in (
        MARKER,
        "apply_reloc(blob, place, rtype, value, r_addend, image_place)",
        "def _apply_x86(buf, place, rtype, sym_val, addend, image_place=None):",
        "def _apply_aarch64(buf, place, rtype, sym_val, addend, image_place=None):",
    ):
        if required not in text:
            raise SystemExit(f"{target}: fix incomplete, missing {required!r}")
    print(f"QENLINK_{state.upper()} {target}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
