#!/usr/bin/env python3
"""Rasterise Google Fonts Roboto into a 4-bit alpha bitmap font for ESP-SDR.

The QEAF runtime draws text with its own fixed 8x8 face and ignores
``manifest.font``, so an app that wants the LinuxViolet / Google Play look has
to carry the glyphs itself. This tool renders Roboto (the same family the
LinuxViolet shell uses) from the repository's Google Fonts copy
(``fonts/Roboto/static``, SIL Open Font License) at four pixel sizes:

    face 0 - caption  18 px  (regular + bold; status labels, notes, axis)
    face 1 - body     24 px  (regular + bold; buttons, list rows, help)
    face 2 - title    32 px  (bold; app bar and overlay headings)
    face 3 - display  52 px  (bold; the big frequency readout, digits only)

The charset covers ASCII, Latin-1, Vietnamese precomposed letters
(U+1EA0..U+1EF9 plus A-breve, D-stroke, O-horn, U-horn, I/W-tilde) and the
punctuation/currency the UI uses (en/em dash, ellipsis, bullet, curly quotes,
dong sign, euro).  Every glyph is stored as a 4-bit antialiased coverage map
(0 = background, 15 = full foreground); the app blends it onto the pixel
underneath, so text is smooth instead of a thresholded 1-bit bitmap.  This is
NOT a pixel font: the glyphs are the antialiased outlines of Roboto.

The display face only rasterises digits and the minus sign to keep the atlas
small; every other face carries the full charset.

Run with a Python that has PySide6 and fontTools (the VQEAFEngine .venv does):

    D:\\desktop-webapps\\VQEAFEngine\\.venv\\Scripts\\python.exe tools\\make_font.py
"""
from __future__ import annotations

import argparse
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
DEFAULT_REGULAR = REPO / "fonts" / "Roboto" / "static" / "Roboto-Regular.ttf"
DEFAULT_BOLD = REPO / "fonts" / "Roboto" / "static" / "Roboto-Bold.ttf"
DEFAULT_C = PROJECT / "src" / "font_data.c"
DEFAULT_H = PROJECT / "src" / "font_data.h"

# (face id, C macro suffix, pixel size, weights, optional per-face charset)
FACES = (
    ("caption", 18, (("regular", False), ("bold", True)), None),
    ("body", 24, (("regular", False), ("bold", True)), None),
    ("title", 32, (("bold", True),), None),
    ("display", 52, (("bold", True),), "0123456789-"),
)

# Extra code points beyond ASCII / Latin-1 / Vietnamese precomposed block.
EXTRA_CODEPOINTS = (
    0x0102, 0x0103,  # Ă ă
    0x0110, 0x0111,  # Đ đ
    0x0128, 0x0129,  # Ĩ ĩ
    0x0168, 0x0169,  # Ũ ũ
    0x01A0, 0x01A1,  # Ơ ơ
    0x01AF, 0x01B0,  # Ư ư
    0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D,  # – — ‘ ’ “ ”
    0x2022, 0x2026,  # • …
    0x20AB, 0x20AC,  # ₫ €
)


def charset() -> list[int]:
    points = set(range(32, 127))
    points.update(range(160, 256))
    points.update(range(0x1EA0, 0x1EFA))
    points.update(EXTRA_CODEPOINTS)
    return sorted(points)


def supported(font_path: Path, codepoints: list[int]) -> list[int]:
    """Keep only code points that exist in the font's cmap."""
    from fontTools.ttLib import TTFont

    cmap = TTFont(str(font_path)).getBestCmap() or {}
    return [cp for cp in codepoints if cp in cmap]


def render_glyphs(font_path: Path, pixel_size: int, bold: bool,
                  codepoints: list[int]):
    from PySide6.QtGui import (QColor, QFont, QFontDatabase, QFontMetrics,
                               QGuiApplication, QImage, QPainter)

    app = QGuiApplication.instance() or QGuiApplication([])  # noqa: F841
    font_id = QFontDatabase.addApplicationFont(str(font_path))
    families = QFontDatabase.applicationFontFamilies(font_id)
    if not families:
        raise SystemExit(f"cannot load font: {font_path}")
    font = QFont(families[0])
    font.setPixelSize(pixel_size)
    if bold:
        font.setWeight(QFont.Weight.Bold)
    metrics = QFontMetrics(font)
    height = metrics.height()
    ascent = metrics.ascent()

    glyphs = {}
    for cp in codepoints:
        ch = chr(cp)
        advance = metrics.horizontalAdvance(ch)
        if advance <= 0:
            advance = max(1, metrics.averageCharWidth() // 2)
        if advance > 255:
            advance = 255
        image = QImage(advance, height, QImage.Format_ARGB32)
        image.fill(0)
        painter = QPainter(image)
        painter.setFont(font)
        painter.setPen(QColor(255, 255, 255))
        painter.drawText(0, ascent, ch)
        painter.end()
        stride = (advance + 1) // 2
        packed = bytearray(stride * height)
        for y in range(height):
            for x in range(advance):
                alpha = image.pixelColor(x, y).alpha()
                if alpha == 0:
                    continue
                level = (alpha * 15 + 127) // 255
                if level == 0:
                    continue
                shift = 0 if (x & 1) == 0 else 4
                packed[y * stride + (x >> 1)] |= level << shift
        glyphs[cp] = (advance, bytes(packed))
    return height, ascent, glyphs


def hex_rows(data: bytes, per_line: int = 16) -> list[str]:
    lines = []
    for i in range(0, len(data), per_line):
        lines.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + per_line]) + ",")
    return lines


def emit(face_data: list[dict], codepoints: list[int], c_path: Path, h_path: Path) -> None:
    h_path.write_text(
        "/* Generated by tools/make_font.py - do not edit.\n"
        " * Roboto (Google Fonts, SIL Open Font License) rendered as 4-bit\n"
        " * antialiased coverage, Vietnamese charset. Not a pixel font. */\n"
        "#ifndef ESP_SDR_FONT_DATA_H\n"
        "#define ESP_SDR_FONT_DATA_H\n"
        "\n"
        "#include <stdint.h>\n"
        "\n"
        "#define VQ_FONT_FACE_CAPTION 0\n"
        "#define VQ_FONT_FACE_BODY 1\n"
        "#define VQ_FONT_FACE_TITLE 2\n"
        "#define VQ_FONT_FACE_DISPLAY 3\n"
        "#define VQ_FONT_FACE_COUNT 4\n"
        "\n"
        "/* Cell height in pixels for a face (one bitmap row per pixel). */\n"
        "int vq_font_height(int face);\n"
        "/* Distance from the cell top to the baseline. */\n"
        "int vq_font_ascent(int face);\n"
        "/* Horizontal advance of a code point; weight 1 = bold.\n"
        " * 0 means the face does not carry that glyph (digits-only display). */\n"
        "int vq_font_advance(int face, int bold, uint32_t cp);\n"
        "/* 4-bit alpha rows of one glyph: height rows, stride (advance+1)/2 bytes,\n"
        " * low nibble = even column, high nibble = odd column, 0..15 coverage. */\n"
        "const uint8_t *vq_font_alpha(int face, int bold, uint32_t cp);\n"
        "\n"
        "#endif /* ESP_SDR_FONT_DATA_H */\n",
        encoding="utf-8")

    out = [
        "/* Generated by tools/make_font.py from Roboto (Google Fonts, OFL).",
        " * 4-bit antialiased coverage, Vietnamese + Latin charset. Do not edit. */",
        '#include "font_data.h"',
        "",
        f"#define VQ_FONT_GLYPH_COUNT {len(codepoints)}",
        "",
        "static const uint16_t g_codepoints[VQ_FONT_GLYPH_COUNT] = {",
    ]
    cps = codepoints
    for i in range(0, len(cps), 12):
        out.append("    " + ", ".join(f"0x{cp:04x}" for cp in cps[i:i + 12]) + ",")
    out.append("};")
    out.append("")

    for face_index, (name, size, weights, only) in enumerate(FACES):
        allowed = None if only is None else {ord(ch) for ch in only}
        for weight, _bold in weights:
            tag = f"{name}_{weight}"
            entry = next(item for item in face_data if item["tag"] == tag)
            height = entry["height"]
            adv = []
            offsets = []
            bits = bytearray()
            for cp in codepoints:
                if allowed is not None and cp not in allowed:
                    adv.append(0)
                    offsets.append(len(bits))
                    continue
                advance, packed = entry["glyphs"][cp]
                adv.append(advance)
                offsets.append(len(bits))
                bits.extend(packed)
                assert len(packed) == ((advance + 1) // 2) * height
            out.append(f"static const uint8_t g_adv_{tag}[VQ_FONT_GLYPH_COUNT] = {{")
            for i in range(0, len(adv), 20):
                out.append("    " + ", ".join(str(v) for v in adv[i:i + 20]) + ",")
            out.append("};")
            out.append(f"static const uint32_t g_off_{tag}[VQ_FONT_GLYPH_COUNT] = {{")
            for i in range(0, len(offsets), 8):
                out.append("    " + ", ".join(f"{v}u" for v in offsets[i:i + 8]) + ",")
            out.append("};")
            if not bits:
                bits.extend(b"\x00")
            out.append(f"static const uint8_t g_bits_{tag}[{len(bits)}] = {{")
            out.extend(hex_rows(bytes(bits)))
            out.append("};")
            out.append("")

    # No pointer tables in data: .qen modules carry no load-time relocations, so
    # every table is selected from code (switch) and pointers are formed there.
    out.append("static int glyph_index(uint32_t cp)")
    out.append("{")
    out.append("    int lo = 0;")
    out.append("    int hi = VQ_FONT_GLYPH_COUNT - 1;")
    out.append("    while(lo <= hi) {")
    out.append("        int mid = (lo + hi) / 2;")
    out.append("        uint32_t value = g_codepoints[mid];")
    out.append("        if(value == cp) return mid;")
    out.append("        if(value < cp) lo = mid + 1;")
    out.append("        else hi = mid - 1;")
    out.append("    }")
    out.append("    /* fallback: '?' (0x3f) */")
    out.append("    lo = 0; hi = VQ_FONT_GLYPH_COUNT - 1;")
    out.append("    while(lo <= hi) {")
    out.append("        int mid = (lo + hi) / 2;")
    out.append("        uint32_t value = g_codepoints[mid];")
    out.append("        if(value == '?') return mid;")
    out.append("        if(value < '?') lo = mid + 1;")
    out.append("        else hi = mid - 1;")
    out.append("    }")
    out.append("    return 0;")
    out.append("}")
    out.append("")
    out.append("int vq_font_height(int face)")
    out.append("{")
    out.append("    switch(face) {")
    for face_index, (name, _size, weights, _only) in enumerate(FACES):
        entry = next(item for item in face_data if item["tag"] == f"{name}_{weights[0][0]}")
        out.append(f"    case {face_index}: return {entry['height']};")
    out.append(f"    default: return {face_data[0]['height']};")
    out.append("    }")
    out.append("}")
    out.append("")
    out.append("int vq_font_ascent(int face)")
    out.append("{")
    out.append("    switch(face) {")
    for face_index, (name, _size, weights, _only) in enumerate(FACES):
        entry = next(item for item in face_data if item["tag"] == f"{name}_{weights[0][0]}")
        out.append(f"    case {face_index}: return {entry['ascent']};")
    out.append(f"    default: return {face_data[0]['ascent']};")
    out.append("    }")
    out.append("}")
    out.append("")
    out.append("int vq_font_advance(int face, int bold, uint32_t cp)")
    out.append("{")
    out.append("    int i = glyph_index(cp);")
    out.append("    switch(face) {")
    for face_index, (name, _size, weights, _only) in enumerate(FACES):
        tags = [f"{name}_{weight}" for weight, _bold in weights]
        out.append(f"    case {face_index}:")
        if len(tags) == 1:
            out.append("        (void)bold;")
            out.append(f"        return g_adv_{tags[0]}[i];")
        else:
            out.append(f"        return bold ? g_adv_{tags[1]}[i] : g_adv_{tags[0]}[i];")
    out.append(f"    default: return g_adv_{FACES[0][0]}_{FACES[0][2][0][0]}[i];")
    out.append("    }")
    out.append("}")
    out.append("")
    out.append("const uint8_t *vq_font_alpha(int face, int bold, uint32_t cp)")
    out.append("{")
    out.append("    int i = glyph_index(cp);")
    out.append("    switch(face) {")
    for face_index, (name, _size, weights, _only) in enumerate(FACES):
        tags = [f"{name}_{weight}" for weight, _bold in weights]
        out.append(f"    case {face_index}:")
        if len(tags) == 1:
            out.append("        (void)bold;")
            out.append(f"        return g_bits_{tags[0]} + g_off_{tags[0]}[i];")
        else:
            out.append(f"        return bold ? g_bits_{tags[1]} + g_off_{tags[1]}[i]"
                       f" : g_bits_{tags[0]} + g_off_{tags[0]}[i];")
    out.append(f"    default: return g_bits_{FACES[0][0]}_{FACES[0][2][0][0]}"
               f" + g_off_{FACES[0][0]}_{FACES[0][2][0][0]}[i];")
    out.append("    }")
    out.append("}")
    out.append("")
    c_path.write_text("\n".join(out), encoding="utf-8")


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--regular", type=Path, default=DEFAULT_REGULAR,
                        help="Roboto Regular TTF (Google Fonts)")
    parser.add_argument("--bold", type=Path, default=DEFAULT_BOLD,
                        help="Roboto Bold TTF (Google Fonts)")
    parser.add_argument("--c", type=Path, default=DEFAULT_C)
    parser.add_argument("--h", type=Path, default=DEFAULT_H)
    args = parser.parse_args(argv)
    for path in (args.regular, args.bold):
        if not path.is_file():
            raise SystemExit(f"font not found: {path}")

    points = charset()
    for path in (args.regular, args.bold):
        points = supported(path, points)

    face_data = []
    for name, size, weights, only in FACES:
        face_points = points if only is None else [cp for cp in points if chr(cp) in only]
        for weight, bold in weights:
            font_path = args.bold if bold else args.regular
            height, ascent, glyphs = render_glyphs(font_path, size, bold, face_points)
            face_data.append({"tag": f"{name}_{weight}", "height": height,
                              "ascent": ascent, "glyphs": glyphs})
            print(f"{name}/{weight}: {size}px -> cell {height}px, ascent {ascent}, "
                  f"{len(glyphs)} glyphs")
    emit(face_data, points, args.c, args.h)
    total = 0
    for item in face_data:
        total += sum(len(g[1]) for g in item["glyphs"].values())
    print(f"{len(points)} code points, {total} bitmap bytes -> {args.c.name}, {args.h.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
