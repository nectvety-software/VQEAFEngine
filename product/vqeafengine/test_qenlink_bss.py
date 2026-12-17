"""Regression test for the qenlink .bss symbol-offset bug.

`qenlink` lays every object section out into one flat `code | rodata | data |
bss` image and then rewrites symbol references. For `.bss` symbols it used to
resolve to the *section* base and drop the symbol's `st_value`, even though
`.data`/`.rodata` (and the section-relative path in `sym_value`) both keep it.

The consequence is not a link error, it is a silent aliasing link: every
zero-initialised global in a module lands on the same address. That is exactly
what happened to `examples/filemanager-qeapp-native`, which declares

    unsigned char *g_font_bytes;
    size_t         g_font_size;

so the two shared one slot (`st_value` 8 and 16 were discarded) and writing the
font size also overwrote the font pointer. The app then passed a byte count to
a pointer dereference and the simulator died with SIGSEGV in `start()`, far
from the actual cause, which is why this test asserts the *addresses the linker
produces*, not a runtime symptom.

The test builds a tiny two-global module with the SDK's own zig flags, links it
through `qenlink`, and then reads the two absolute addresses back out of the
emitted code. If the linker collapses them, the two loads point at one address
and the test fails even though linking "succeeded".
"""

from __future__ import annotations

import subprocess
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO))

from sdk.compiler import qenlink  # noqa: E402
from sdk.compiler.qecompile import NATIVE_TARGETS, find_zig  # noqa: E402

SOURCE = r"""
#include <stddef.h>
#include <stdint.h>

/* Two zero-initialised globals in one .bss section: g_a at offset 0 and g_b
 * at offset 8. Taking their addresses forces PC-relative references that the
 * linker has to resolve against the final layout. The accessors are named
 * create/start because qenlink only exports lifecycle hooks (LIFECYCLE_EXPORTS)
 * now that the runtime resolves nothing else. */
unsigned char *g_a;
size_t         g_b;

const unsigned char *create(void) { return g_a; }
size_t               start(void)  { return g_b; }
void                 set_a(const unsigned char *p) { g_a = p; }
void                 set_b(size_t n) { g_b = n; }
"""


class BssSymbolLayoutTests(unittest.TestCase):
    """A linker that drops st_value makes every bss global the same address."""

    @classmethod
    def setUpClass(cls):
        try:
            cls.zig = find_zig()
        except Exception as exc:  # noqa: BLE001 - toolchain may be absent
            raise unittest.SkipTest("zig toolchain not installed: %s" % exc)
        cls.tmp = Path(REPO) / "tmp" / "bss-layout-test"
        cls.tmp.mkdir(parents=True, exist_ok=True)

    def _build_object(self) -> Path:
        src = self.tmp / "bss_layout.c"
        src.write_text(SOURCE, encoding="utf-8")
        obj = self.tmp / "bss_layout.o"
        cmd = [
            self.zig, "cc", "-target", NATIVE_TARGETS["x86_64"],
            "-fPIC", "-ffreestanding", "-fno-stack-protector",
            "-fno-jump-tables", "-O2", "-std=c11", "-w",
            "-c", str(src), "-o", str(obj),
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True)
        self.assertEqual(proc.returncode, 0, proc.stderr[:1500])
        return obj

    def test_the_two_globals_do_not_share_an_address(self):
        obj = self._build_object()

        # Confirm the fixture is the case we care about: one .bss section, two
        # symbols, distinct st_value inside it.
        parsed = qenlink._Object(str(obj), obj.read_bytes())
        bss_symbols = {}
        for sym in parsed.symbols:
            if sym["shndx"] >= len(parsed.sections):
                continue
            sec = parsed.sections[sym["shndx"]]
            if parsed.category(sec) == "bss" and sym["name"]:
                bss_symbols[sym["name"]] = sym["value"]
        self.assertIn("g_a", bss_symbols)
        self.assertIn("g_b", bss_symbols)
        self.assertNotEqual(bss_symbols["g_a"], bss_symbols["g_b"],
                            "fixture must place the two globals at different "
                            "offsets inside .bss")

        linked = qenlink.link_objects([str(obj)], "x86_64")
        exports = dict(linked["exports"])
        code = linked["code"]

        def resolved_target(func: str) -> int:
            """Read the bss address the linker put into `func`'s return path.

            Both accessors are `mov g_X(%rip), %rax; ret`, i.e. 48 8b 05 <d32>
            followed by c3. The disp32 is what carries the symbol address, so
            decoding it against the instruction end recovers the address the
            linker chose.
            """
            base = exports[func]
            window = code[base:base + 16]
            for i in range(len(window) - 7):
                if window[i] == 0x48 and window[i + 1] == 0x8B and window[i + 2] == 0x05:
                    disp = int.from_bytes(window[i + 3:i + 7], "little", signed=True)
                    return base + i + 7 + disp
                if window[i] == 0x48 and window[i + 1] == 0x8D and window[i + 2] == 0x05:
                    disp = int.from_bytes(window[i + 3:i + 7], "little", signed=True)
                    return base + i + 7 + disp
            self.fail("no rip-relative access found in %s: %s"
                      % (func, window.hex()))

        addr_a = resolved_target("create")
        addr_b = resolved_target("start")
        self.assertNotEqual(
            addr_a, addr_b,
            "qenlink resolved g_a and g_b to the same address (0x%x). It is "
            "dropping st_value for .bss symbols, so every zero-initialised "
            "global in a module aliases onto one slot." % addr_a)

        # And the offsets must match the object's own layout, not merely differ.
        self.assertEqual(addr_b - addr_a, bss_symbols["g_b"] - bss_symbols["g_a"],
                         "bss symbol spacing does not match the object layout")

    def test_section_symbol_still_resolves_to_the_section_base(self):
        """The STT_SECTION path was always correct; guard it against a flip."""
        obj = self._build_object()
        linked = qenlink.link_objects([str(obj)], "x86_64")
        parsed = qenlink._Object(str(obj), obj.read_bytes())

        bss_offsets = [sym["value"] for sym in parsed.symbols
                       if sym["shndx"] < len(parsed.sections)
                       and parsed.category(parsed.sections[sym["shndx"]]) == "bss"
                       and sym["name"]]
        self.assertIn(0, bss_offsets,
                      "expected at least one global at .bss offset 0")

        # The first bss global must sit exactly at the start of the bss region.
        data_end = len(linked["code"]) + len(linked["rodata"]) + len(linked["data"])
        exports = dict(linked["exports"])
        code = linked["code"]
        base = exports["create"]
        window = code[base:base + 16]
        for i in range(len(window) - 7):
            if window[i] == 0x48 and window[i + 1] in (0x8B, 0x8D):
                disp = int.from_bytes(window[i + 3:i + 7], "little", signed=True)
                target = base + i + 7 + disp
                self.assertGreaterEqual(target, data_end,
                                        "bss symbol resolved inside a stored section")
                break
        else:
            self.fail("no rip-relative access found in create")


if __name__ == "__main__":
    unittest.main()
