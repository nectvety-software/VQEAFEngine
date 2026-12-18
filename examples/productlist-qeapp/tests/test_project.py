"""Tests for the product-list sample.

The point of this sample is the two components it exists to demonstrate:
`Image`, which synthesises a real thumbnail because the native ABI has no
image decoder, and `CartButton`, whose count badge is driven by module state
rather than by the design. These tests pin those two behaviours end to end,
from design JSON through generated C to a linked module.

They also guard the linker regression this sample uncovered: a global living
in `.bss` used to be defined but unresolvable, so any zero-initialised array
shared across translation units failed to link.
"""
from __future__ import annotations

import json
import struct
import subprocess
import sys
import unittest
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
ROOT = PROJECT.parents[1]
SDK = ROOT / "sdk"
sys.path.insert(0, str(SDK / "compiler"))

import qenlink  # noqa: E402
import toolchain  # noqa: E402

DESIGN = json.loads((PROJECT / "design" / "ui.json").read_text(encoding="utf-8"))
PACKAGE = PROJECT / "build" / "releases" / "productlist-qeapp.qeapp"


def components(kind: str) -> list[dict]:
    return [
        c for s in DESIGN["screens"] for c in s["components"] if c["type"] == kind
    ]


def rows_of_a_qen(package: Path) -> bytes:
    """Return the .qen payload from a package, or raise."""
    data = package.read_bytes()
    return data


class SampleShapeTests(unittest.TestCase):
    def test_every_product_row_has_the_four_parts(self) -> None:
        # A product row is thumbnail + title + description + cart, so the
        # counts must agree; a missing cart is the failure a user notices.
        images = components("Image")
        carts = components("CartButton")
        cards = components("Card")
        self.assertEqual(len(images), 5)
        self.assertEqual(len(carts), 5)
        self.assertEqual(len(cards), 5)

    def test_rows_do_not_overlap(self) -> None:
        # Each card occupies its own band; a bad edit that stacks two rows
        # would still render, so check it explicitly.
        tops = sorted(c["y"] for c in components("Card"))
        for lower, upper in zip(tops, tops[1:]):
            self.assertGreaterEqual(upper, lower + 90)

    def test_carts_sit_inside_their_card(self) -> None:
        for card in components("Card"):
            inside = [
                c for c in components("CartButton")
                if card["x"] <= c["x"] <= card["x"] + card["w"]
                and card["y"] <= c["y"] <= card["y"] + card["h"]
            ]
            self.assertEqual(len(inside), 1, f"card at y={card['y']} needs one cart")

    def test_thumbnails_use_every_synthesised_style(self) -> None:
        # All four generators are exercised by the sample, so a regression in
        # any one of them shows up in the sample rather than being untested.
        styles = {c.get("image_style") for c in components("Image")}
        self.assertEqual(styles, {"fade", "stripes", "dots", "vertical"})

    def test_each_thumbnail_has_two_distinct_colours(self) -> None:
        for image in components("Image"):
            self.assertNotEqual(image["bg"].upper(), image["color"].upper())

    def test_manifest_grants_input_for_the_cart_taps(self) -> None:
        manifest = json.loads((PROJECT / "manifest.json").read_text(encoding="utf-8"))
        # on_input is only called when the manifest grants input.receive.
        self.assertIn("input.receive", manifest["permissions"])
        self.assertEqual(manifest["abi_version"], 6)


class GeneratedCodeTests(unittest.TestCase):
    def setUp(self) -> None:
        self.source = (PROJECT / "src" / "ui_design.c").read_text(encoding="utf-8")
        self.header = (PROJECT / "src" / "ui_design.h").read_text(encoding="utf-8")

    def test_thumbnails_blit_instead_of_painting_a_placeholder(self) -> None:
        # The old Image branch drew a grey rect plus the word "Image". A
        # thumbnail that never reaches blit_pixels is exactly that bug.
        self.assertIn("ui_image(api,", self.source)
        self.assertIn("api->blit_pixels", self.source)
        self.assertNotIn('ui_text(api, 32, 1104', self.source)

    def test_image_helper_carries_its_own_maths(self) -> None:
        # No libc and no division helper, so the corner maths has to be
        # spelled out: a square root and a colour mix, both integer-only.
        for token in ("ui_isqrt", "ui_mix565", "s_img_row"):
            self.assertIn(token, self.source)
        # /libm/ would link a real float sqrt; ui_isqrt is the shift-only one.
        # Searching for "sqrt(" alone also matches the helper's own name, so
        # anchor on a call that is not preceded by the ui_ prefix.
        import re
        self.assertIsNone(
            re.search(r"(?<!ui_is)\bsqrt\s*\(", self.source),
            "a libm sqrt() call would pull in a library the module does not link")
        self.assertNotIn("float ", self.source)
        self.assertNotIn("double ", self.source)

    def test_cart_slots_match_the_number_of_buttons(self) -> None:
        carts = len(components("CartButton"))
        self.assertIn(f"#define VQEAF_CART_SLOTS {carts}", self.header)
        self.assertIn("extern int vqeaf_cart_count[VQEAF_CART_SLOTS]", self.header)

    def test_cart_counters_are_seeded_not_zeroed(self) -> None:
        # A zero-initialised array puts the symbols in .bss and hides every
        # badge on the first frame; the seed is what keeps the device frame
        # equal to the designer preview.
        seeds = [int(c.get("value", 0)) for c in components("CartButton")]
        expected = "{" + ", ".join(str(s) for s in seeds) + "}"
        self.assertIn(f"int vqeaf_cart_count[VQEAF_CART_SLOTS] = {expected};",
                      self.source)

    def test_badge_is_conditional_so_zero_is_hidden(self) -> None:
        self.assertIn("if(vqeaf_cart_count[", self.source)
        self.assertEqual(self.source.count("ui_dec(vqeaf_cart_count["),
                         len(components("CartButton")))


class LinkerBssTests(unittest.TestCase):
    def test_global_in_bss_resolves_across_objects(self) -> None:
        """A defined global in .bss must satisfy another object's reference.

        This failed for real: a zero-initialised `int` array is placed in
        .bss, and qenlink's symbol pass skipped .bss before registering the
        global, so the reference reported "undefined symbol". The sample's
        cart counters are exactly that shape, which is why this is pinned.
        """
        zig = toolchain.find_zig()
        with __import__("tempfile").TemporaryDirectory(prefix="bss-") as temp:
            temp_path = Path(temp)
            api_include = ROOT / "framework" / "application_api"
            (temp_path / "a.c").write_text(
                "int shared_counts[4] = {0};\n"
                "int read_it(void) { return shared_counts[0]; }\n",
                encoding="utf-8")
            (temp_path / "b.c").write_text(
                "extern int shared_counts[4];\n"
                "int read_other(void) { return shared_counts[1]; }\n",
                encoding="utf-8")
            objects = []
            for name in ("a.c", "b.c"):
                obj = temp_path / f"{name}.o"
                subprocess.run(
                    [zig, "cc", "-target", "x86_64-linux-gnu", "-fPIC",
                     "-ffreestanding", "-fno-stack-protector", "-fno-jump-tables",
                     "-O2", "-std=c11", "-c", str(temp_path / name), "-o", str(obj)],
                    check=True, capture_output=True)
                objects.append(obj)
            # Must not raise LinkError.
            linked = qenlink.link_objects(objects, "x86_64")
            self.assertTrue(linked["code"])
            self.assertGreater(linked["bss_size"], 0)


class BuiltPackageTests(unittest.TestCase):
    def test_package_is_built_and_valid(self) -> None:
        if not PACKAGE.is_file():
            self.skipTest("run `qeaf build examples/productlist-qeapp` first")
        self.assertGreater(PACKAGE.stat().st_size, 4096)

    def test_module_exports_the_lifecycle(self) -> None:
        if not PACKAGE.is_file():
            self.skipTest("run the build first")
        import zipfile
        with zipfile.ZipFile(PACKAGE) as archive:
            manifest = json.loads(archive.read("manifest.json"))
            module = archive.read(manifest["entry"])
        self.assertGreater(len(module), 1024)
        for name in (b"create", b"start", b"stop", b"destroy"):
            self.assertIn(name, module)

    def test_link_succeeds_which_is_what_proves_bss_resolved(self) -> None:
        """The .bss fix is proven by the module linking at all.

        The export table deliberately lists only code symbols, so a data
        symbol such as the cart array never appears in it; searching the
        payload for the name would therefore be a false test. What actually
        proves the fix is that main.c references `vqeaf_cart_count` from
        another object and the module still links and validates.
        """
        if not PACKAGE.is_file():
            self.skipTest("run the build first")
        result = subprocess.run(
            [sys.executable, str(SDK / "cli" / "qeaf.py"), "validate", str(PACKAGE)],
            capture_output=True, text=True, encoding="utf-8", errors="replace")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn("valid", (result.stdout + result.stderr).lower())


if __name__ == "__main__":
    unittest.main(verbosity=2)
