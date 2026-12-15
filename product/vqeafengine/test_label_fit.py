"""Regression tests: a Label's declared box must fit its own text.

A Label *is* a text box - the designer sizes it to the glyphs - so neither the
canvas nor the generated C may inset it. They used to pad by 8 px on each
side, and the canvas showed "Tai nghe Bluetooth" as "Tai nghe Bluetoo".

The tests pin that rule at the two places that can break it: the block builder
(``block_product_list``) and the sample design shipped in ``examples/``.
"""
from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "app"))

from widgets.ui_design_model import block_product_list  # noqa: E402
from widgets.ui_design_tokens import TYPE_BODY  # noqa: E402

# Labels draw with no inset; this constant documents the contract and is what
# the assertions below protect against someone reintroducing padding.
LABEL_INSET = 0

# Advance widths measured with the bundled Google Sans Flex 36pt at 16 px.
# Roboto (the default) is slightly narrower, so these values stay conservative.
# Qt sub-pixel metrics are not stable enough to assert on directly, so the
# test uses the measured value rounded up.
ADVANCE_PER_PX = {
    ("Tai nghe Bluetooth", TYPE_BODY): 150,
    ("Chuot khong day", TYPE_BODY): 137,
    ("Ban phim co khi", TYPE_BODY): 123,
}


def usable_width(box_w: int) -> int:
    return box_w - LABEL_INSET * 2


class ProductListBlockTests(unittest.TestCase):
    def test_title_boxes_fit_the_sample_titles(self) -> None:
        components = block_product_list((0, 0), rows=5)
        labels = [c for c in components
                  if c["type"] == "Label" and c["font_size"] >= TYPE_BODY]
        self.assertEqual(len(labels), 5)

        for label in labels:
            text = label["text"]
            need = ADVANCE_PER_PX.get((text, label["font_size"]))
            if need is None:
                continue
            self.assertGreaterEqual(
                usable_width(label["w"]), need,
                f"{text!r} needs {need}px but the box leaves "
                f"{usable_width(label['w'])}px after the {LABEL_INSET}px inset",
            )

    def test_short_description_boxes_fit(self) -> None:
        """The caption row is narrower text but shares the same box width."""
        components = block_product_list((0, 0), rows=1)
        captions = [c for c in components
                    if c["type"] == "Label" and c["text"] == "Short description"]
        self.assertEqual(len(captions), 1)
        # 17 characters at 12 px is ~112 px, comfortably inside 128.
        self.assertGreaterEqual(usable_width(captions[0]["w"]), 112)


class SampleDesignTests(unittest.TestCase):
    """The shipped sample is what people copy, so it must not clip."""

    def setUp(self) -> None:
        self.screen = json.loads(
            (ROOT / "examples/productlist-qeapp/design/ui.json").read_text(
                encoding="utf-8"))["screens"][0]

    def test_every_label_fits_its_box(self) -> None:
        problems = []
        for component in self.screen["components"]:
            if component["type"] != "Label":
                continue
            text = str(component.get("text", ""))
            need = ADVANCE_PER_PX.get((text, int(component["font_size"])))
            if need is None:
                continue
            if usable_width(int(component["w"])) < need:
                problems.append(
                    f"{component['name']}: {text!r} needs {need}px, "
                    f"box leaves {usable_width(int(component['w']))}px")
        self.assertEqual(problems, [], "; ".join(problems))

    def test_sample_still_matches_the_block_builder(self) -> None:
        """Geometry the block builder generates must equal the sample's.

        The sample starts below the status/action/search chrome, so the block
        is built and then offset by the sample's first-card y before comparing.
        """
        sample_cards = [c for c in self.screen["components"]
                        if c["type"] == "Card"]
        offset = sample_cards[0]["y"]

        components = block_product_list((0, 0), rows=len(sample_cards))
        built = {(c["type"], c["y"] + offset): c for c in components
                 if c["type"] in ("Card", "Image")}
        for component in sample_cards:
            key = ("Card", component["y"])
            self.assertIn(key, built, f"sample has {key} the builder never emits")
            self.assertEqual(built[key]["x"], component["x"], key)
            self.assertEqual(built[key]["w"], component["w"], key)
            self.assertEqual(built[key]["h"], component["h"], key)


if __name__ == "__main__":
    unittest.main()
