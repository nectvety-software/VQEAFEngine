#!/usr/bin/env python3
"""Bake the Google Fonts catalog into `qeaf_fonts.h` (C11) and `fonts.rs` (no_std).

`fonts/font_catalog.json` is the source of truth for the bundled families and
the three weights (regular, semibold, bold). This script extracts, from the real
TTF files shipped in `fonts/`:

  * glyph outlines (TrueType quadratic contours, normalized to a 1000-unit em,
    with implied on-curve points inserted) for every outline family
    (including Noto Sans Cuneiform, whose three weights share one file);
  * the dot-grid of Bitcount Single (it is a composite grid of a single
    circular `px` glyph per cell, so storing 4x64 contours per glyph would be
    pure waste - the cells plus the weight's dot radius reproduce it exactly);
  * cap height per face (for optical size normalization) and advance widths.

The records are packed into one little-endian byte stream, base64-encoded, and
written between the `@generated fonts data` markers in:

    framework/application_api/qeaf_fonts.h
    libs/fonts/rust/fonts.rs

Usage:
    python libs/fonts/generate.py [--stats]
"""
from __future__ import annotations

import base64
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CATALOG = ROOT / "fonts" / "font_catalog.json"
C_HEADER = ROOT / "framework" / "application_api" / "qeaf_fonts.h"
RUST_SOURCE = ROOT / "libs" / "fonts" / "rust" / "fonts.rs"

C_BEGIN, C_END = "/* @generated fonts data begin */", "/* @generated fonts data end */"
RS_BEGIN, RS_END = "// @generated fonts data begin", "// @generated fonts data end"

WEIGHTS = ("regular", "semibold", "bold")
# Unicode coverage: printable ASCII + Latin-1 Supplement + Vietnamese
# precomposed (U+1EA0..U+1EFF) + the punctuation/currency used by Vietnamese
# UI copy (en/em dash, curly quotes, bullet, ellipsis, dong sign, euro).
EXTRA = (
    0x0102, 0x0103, 0x0110, 0x0111, 0x0128, 0x0129, 0x0168, 0x0169,
    0x01A0, 0x01A1, 0x01AF, 0x01B0,
    0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026,
    0x20AB, 0x20AC,
)
# Cuneiform, Cuneiform Numbers and Punctuation, Early Dynastic Cuneiform.
# Only Noto Sans Cuneiform carries these glyphs; every other face records them
# as missing and falls back (or skips) at draw time.
CUNEIFORM = range(0x12000, 0x12550)
CHARSET = sorted(
    set(range(0x20, 0x7F))
    | set(range(0xA0, 0x100))
    | set(range(0x1EA0, 0x1F00))
    | set(EXTRA)
    | set(CUNEIFORM)
)
UPM_OUT = 1000
MISSING = 0xFFFFFFFF
BITCOUNT_PADS = {"regular": 0, "semibold": 20, "bold": 30}
GRID_MAX_ROWS = 16


def eprint(*args):
    print(*args, file=sys.stderr)


# ---------------------------------------------------------------------------
# extraction

def norm_quad_contours(pen_value, upm):
    """Turn a DecomposingRecordingPen trace into normalized contours.

    Returns a list of contours; each contour is a list of (x, y, on) tuples
    scaled to a 1000-unit em, rotated to start at an on-curve point, with an
    implied on-curve point between every pair of off-curve points.
    """
    scale = lambda v: int(round(v * UPM_OUT / upm))
    raw = []
    cur = None
    for op, args in pen_value:
        if op == "moveTo":
            if cur:
                raw.append(cur)
            cur = [(scale(args[0][0]), scale(args[0][1]), True)]
        elif op == "lineTo":
            if cur is None:
                cur = []
            cur.append((scale(args[0][0]), scale(args[0][1]), True))
        elif op == "qCurveTo":
            if cur is None:
                cur = []
            pts = [None if p is None else (scale(p[0]), scale(p[1])) for p in args]
            if pts[-1] is None:
                offs = pts[:-1]
                n = len(offs)
                for i, p in enumerate(offs):
                    nxt = offs[(i + 1) % n]
                    cur.append((p[0], p[1], False))
                    cur.append(((p[0] + nxt[0]) // 2, (p[1] + nxt[1]) // 2, True))
            else:
                ctrls = pts[:-1]
                end = pts[-1]
                for i, c in enumerate(ctrls):
                    cur.append((c[0], c[1], False))
                    if i < len(ctrls) - 1:
                        nxt = ctrls[i + 1]
                        cur.append(((c[0] + nxt[0]) // 2, (c[1] + nxt[1]) // 2, True))
                cur.append((end[0], end[1], True))
        elif op in ("closePath", "endPath"):
            if cur:
                raw.append(cur)
                cur = None
        elif op == "curveTo":
            raise SystemExit("unexpected cubic curve in font")
        else:
            raise SystemExit("unexpected pen op %r" % (op,))
    if cur:
        raw.append(cur)

    out = []
    for contour in raw:
        c = []
        for p in contour:
            if not c or (p[0], p[1]) != (c[-1][0], c[-1][1]):
                c.append(p)
        if len(c) > 1 and (c[0][0], c[0][1]) == (c[-1][0], c[-1][1]):
            c.pop()
        if not c:
            continue
        if not any(p[2] for p in c):
            # all off-curve closed contour: insert midpoints as on-curve
            n = len(c)
            src = list(c)
            c = []
            for i in range(n):
                a = src[i]
                b = src[(i + 1) % n]
                c.append((a[0], a[1], False))
                c.append(((a[0] + b[0]) // 2, (a[1] + b[1]) // 2, True))
        first_on = next(i for i, p in enumerate(c) if p[2])
        c = c[first_on:] + c[:first_on]
        n = len(c)
        padded = []
        for i, p in enumerate(c):
            padded.append(p)
            if not p[2]:
                nxt = c[(i + 1) % n]
                if not nxt[2]:
                    padded.append(((p[0] + nxt[0]) // 2, (p[1] + nxt[1]) // 2, True))
        if len(padded) >= 2:
            out.append(padded)
    return out


class Blob:
    def __init__(self):
        self.buf = bytearray()
        self.face_offsets = []       # per packed data face: [offset or MISSING]
        self.faces = []              # per packed data face: (cap_units, dot_pad)
        self.face_data = []          # logical face -> packed data face index

    def u8(self, v):
        self.buf += int(v).to_bytes(1, "little", signed=False)

    def u16(self, v):
        self.buf += int(v).to_bytes(2, "little", signed=False)

    def i8(self, v):
        self.buf += int(v).to_bytes(1, "little", signed=True)

    def i16(self, v):
        self.buf += int(v).to_bytes(2, "little", signed=True)


def extract_outline_face(ttf_path, blob, charset):
    from fontTools.ttLib import TTFont
    from fontTools.pens.recordingPen import DecomposingRecordingPen

    font = TTFont(str(ttf_path))
    upm = font["head"].unitsPerEm
    os2 = font["OS/2"]
    cap = getattr(os2, "sCapHeight", None) or 0
    cmap = font.getBestCmap() or {}
    gs = font.getGlyphSet()
    if not cap:
        from fontTools.pens.boundsPen import BoundsPen
        gname = cmap.get(ord("H"))
        bp = BoundsPen(gs)
        if gname:
            gs[gname].draw(bp)
        cap = bp.bounds[3] if bp.bounds else upm * 0.7
    cap_units = int(round(cap * UPM_OUT / upm))

    offsets = []
    stats = {"glyphs": 0, "points": 0, "contours": 0}
    for cp in charset:
        gname = cmap.get(cp)
        if gname is None:
            offsets.append(MISSING)
            continue
        pen = DecomposingRecordingPen(gs)
        gs[gname].draw(pen)
        contours = norm_quad_contours(pen.value, upm)
        advance = int(round(gs[gname].width * UPM_OUT / upm))
        offsets.append(len(blob.buf))
        pts = [p for c in contours for p in c]
        if pts:
            xmin = min(p[0] for p in pts)
            xmax = max(p[0] for p in pts)
            ymin = min(p[1] for p in pts)
            ymax = max(p[1] for p in pts)
        else:
            xmin = ymin = xmax = ymax = 0
        blob.u8(0)                       # kind 0: outline
        blob.u16(max(0, advance))
        blob.i16(xmin)
        blob.i16(ymin)
        blob.i16(xmax)
        blob.i16(ymax)
        blob.u16(len(contours))
        for c in contours:
            blob.u16(len(c))
            for (x, y, on) in c:
                blob.i16(x)
                blob.i16(y)
                blob.u8(1 if on else 0)
        stats["glyphs"] += 1
        stats["points"] += len(pts)
        stats["contours"] += len(contours)
    blob.face_offsets.append(offsets)
    blob.faces.append((cap_units, -1))
    return cap_units, stats


def extract_bitcount_face(ttf_path, blob, charset, weight):
    from fontTools.ttLib import TTFont

    font = TTFont(str(ttf_path))
    upm = font["head"].unitsPerEm
    os2 = font["OS/2"]
    cap = getattr(os2, "sCapHeight", None) or 0
    cmap = font.getBestCmap() or {}
    gs = font.getGlyphSet()
    glyf = font["glyf"]
    cap_units = int(round(cap * UPM_OUT / upm))
    pad = BITCOUNT_PADS[weight]

    offsets = []
    stats = {"glyphs": 0, "cells": 0}
    for cp in charset:
        gname = cmap.get(cp)
        if gname is None:
            offsets.append(MISSING)
            continue
        glyph = glyf[gname]
        cells = set()
        if glyph.numberOfContours == -1:
            for comp in glyph.components:
                if comp.glyphName != "px":
                    raise SystemExit("bitcount %s: unexpected component %s"
                                     % (gname, comp.glyphName))
                if getattr(comp, "transform", None) is not None:
                    raise SystemExit("bitcount %s: component transform" % gname)
                if comp.x % 100 or comp.y % 100:
                    raise SystemExit("bitcount %s: off-grid component" % gname)
                cells.add((comp.x // 100, comp.y // 100))
        elif glyph.numberOfContours > 0:
            raise SystemExit("bitcount %s: plain outline glyph" % gname)
        if cells:
            gx0 = min(c[0] for c in cells)
            gy0 = min(c[1] for c in cells)
            cols = max(c[0] for c in cells) - gx0 + 1
            rows = max(c[1] for c in cells) - gy0 + 1
        else:
            gx0 = gy0 = cols = rows = 0
        if cols > 8 or rows > GRID_MAX_ROWS:
            raise SystemExit("bitcount %s: grid %dx%d out of range" % (gname, cols, rows))
        advance = int(round(gs[gname].width * UPM_OUT / upm))
        offsets.append(len(blob.buf))
        blob.u8(1)                       # kind 1: dot grid
        blob.u16(max(0, advance))
        blob.i8(gx0)
        blob.i8(gy0)
        blob.u8(cols)
        blob.u8(rows)
        for r in range(rows):
            bits = 0
            for c in range(cols):
                if (gx0 + c, gy0 + r) in cells:
                    bits |= 1 << c
            blob.u8(bits)
        stats["glyphs"] += 1
        stats["cells"] += len(cells)
    blob.face_offsets.append(offsets)
    blob.faces.append((cap_units, pad))
    return cap_units, stats


# ---------------------------------------------------------------------------
# writers

def fmt_c_bytes(data, per_line=36):
    lines = []
    for i in range(0, len(data), per_line):
        lines.append("    " + ", ".join("0x%02X" % b for b in data[i:i + per_line]) + ",")
    return "\n".join(lines)


def format_c_array(values, fmt, per_line, indent="    "):
    lines = []
    for i in range(0, len(values), per_line):
        lines.append(indent + ", ".join(fmt % v for v in values[i:i + per_line]) + ",")
    return "\n".join(lines)


def c_data_block(blob, charset, blob_b64):
    out = []
    logical = len(blob.face_data)
    out.append("/* %d code points, %d faces (%d families x 3 weights), %d packed data faces, %d blob bytes."
               % (len(charset), logical, logical // 3, len(blob.faces), len(blob.buf)))
    out.append(" * Regenerated by libs/fonts/generate.py from fonts/font_catalog.json. */")
    out.append("#define QEAF_FONTS_CHARSET_COUNT %du" % len(charset))
    out.append("#define QEAF_FONTS_FACE_COUNT %du" % logical)
    out.append("#define QEAF_FONTS_DATA_FACE_COUNT %du" % len(blob.faces))
    out.append("#define QEAF_FONTS_GRID_MAX_ROWS %d" % GRID_MAX_ROWS)
    out.append("typedef struct {")
    out.append("    uint16_t cap_units; /* cap height per 1000-unit em */")
    out.append("    int16_t dot_pad;    /* Bitcount dot padding, -1 = outline face */")
    out.append("} qeaf_fonts_face_meta_t;")
    out.append("static const uint32_t qeaf_fonts_charset[QEAF_FONTS_CHARSET_COUNT] = {")
    out.append(format_c_array(charset, "0x%04Xu", 8))
    out.append("};")
    out.append("static const qeaf_fonts_face_meta_t qeaf_fonts_face_meta[QEAF_FONTS_FACE_COUNT] = {")
    for i, data in enumerate(blob.face_data):
        cap, pad = blob.faces[data]
        out.append("    { %du, %d }, /* family %d weight %d -> data %d */" % (cap, pad, i // 3, i % 3, data))
    out.append("};")
    out.append("static const uint16_t qeaf_fonts_face_data[QEAF_FONTS_FACE_COUNT] = {")
    for i in range(0, logical, 16):
        out.append("    " + ", ".join("%du" % v for v in blob.face_data[i:i + 16]) + ",")
    out.append("};")
    out.append("static const uint32_t qeaf_fonts_glyph_offsets[QEAF_FONTS_DATA_FACE_COUNT][QEAF_FONTS_CHARSET_COUNT] = {")
    for face, offsets in enumerate(blob.face_offsets):
        out.append("    { /* data face %d */" % face)
        for i in range(0, len(offsets), 12):
            chunk = offsets[i:i + 12]
            out.append("        " + ", ".join(
                "0xFFFFFFFFu" if v == MISSING else "0x%Xu" % v for v in chunk) + ",")
        out.append("    },")
    out.append("};")
    out.append("static const char qeaf_fonts_blob_b64[] =")
    for i in range(0, len(blob_b64), 120):
        out.append('    "%s"' % blob_b64[i:i + 120])
    out[-1] += ";"
    return "\n".join(out)


def rs_data_block(blob, charset, blob_b64):
    out = []
    logical = len(blob.face_data)
    out.append("const CHARSET_COUNT: usize = %d;" % len(charset))
    out.append("const FACE_COUNT: usize = %d;" % logical)
    out.append("const DATA_FACE_COUNT: usize = %d;" % len(blob.faces))
    out.append("const GRID_MAX_ROWS: usize = %d;" % GRID_MAX_ROWS)
    out.append("")
    out.append("#[derive(Clone, Copy)]")
    out.append("struct FaceMeta {")
    out.append("    cap_units: u16,")
    out.append("    dot_pad: i16,")
    out.append("}")
    out.append("")
    out.append("const CHARSET: [u32; CHARSET_COUNT] = [")
    vals = []
    for i in range(0, len(charset), 8):
        vals.append("    " + ", ".join("0x%04X" % v for v in charset[i:i + 8]) + ",")
    out += vals
    out.append("];")
    out.append("")
    out.append("const FACE_META: [FaceMeta; FACE_COUNT] = [")
    for i, data in enumerate(blob.face_data):
        cap, pad = blob.faces[data]
        out.append("    FaceMeta { cap_units: %d, dot_pad: %d }, // family %d weight %d -> data %d"
                   % (cap, pad, i // 3, i % 3, data))
    out.append("];")
    out.append("")
    out.append("const FACE_DATA: [u16; FACE_COUNT] = [")
    for i in range(0, logical, 16):
        out.append("    " + ", ".join("%d" % v for v in blob.face_data[i:i + 16]) + ",")
    out.append("];")
    out.append("")
    out.append("const GLYPH_OFFSETS: [[u32; CHARSET_COUNT]; DATA_FACE_COUNT] = [")
    for face, offsets in enumerate(blob.face_offsets):
        out.append("    [ // data face %d" % face)
        for i in range(0, len(offsets), 12):
            chunk = offsets[i:i + 12]
            out.append("        " + ", ".join(
                "u32::MAX" if v == MISSING else "0x%X" % v for v in chunk) + ",")
        out.append("    ],")
    out.append("];")
    out.append("")
    out.append("const BLOB_B64: &[u8] = b\"\\")
    for i in range(0, len(blob_b64), 120):
        out.append(blob_b64[i:i + 120] + "\\")
    out[-1] = out[-1][:-1] + "\";"
    return "\n".join(out)


def replace_block(path, begin, end, payload):
    text = path.read_text(encoding="utf-8")
    a = text.find(begin)
    b = text.find(end)
    if a < 0 or b < 0 or b < a:
        raise SystemExit("%s: missing %r / %r markers" % (path, begin, end))
    new = text[:a + len(begin)] + "\n" + payload + "\n" + text[b:]
    path.write_text(new, encoding="utf-8", newline="\n")


# ---------------------------------------------------------------------------
# stats (decodes the packed stream with the same rules as the C/Rust readers)

def blob_stats(blob):
    data = bytes(blob.buf)
    def u16(o): return int.from_bytes(data[o:o + 2], "little")
    def i16(o): return int.from_bytes(data[o:o + 2], "little", signed=True)
    max_pts = max_cont = max_contours = max_pts_g = 0
    for offs in blob.face_offsets:
        for off in offs:
            if off == MISSING:
                continue
            p = off
            kind = data[p]; p += 1
            adv = u16(p); p += 2
            if kind == 1:
                p += 4
                cols = data[p - 2]; rows = data[p - 1]
                p += rows
                continue
            # kind 0
            p += 8
            ncont = u16(p); p += 2
            max_contours = max(max_contours, ncont)
            pts = 0; cont = 0
            for _ in range(ncont):
                n = u16(p); p += 2
                max_cont = max(max_cont, n)
                pts += n
                p += n * 5
            max_pts_g = max(max_pts_g, pts)
            assert p <= len(data)
    print("blob: %d bytes raw, %d base64 chars; blob glyph scan max: points/glyph=%d contour_pts=%d contours=%d"
          % (len(data), len(base64.b64encode(data)), max_pts_g, max_cont, max_contours))


def main():
    stats = "--stats" in sys.argv
    cat = json.loads(CATALOG.read_text(encoding="utf-8"))
    blob = Blob()
    summaries = []
    unique = {}
    for fam in cat["families"]:
        for weight in WEIGHTS:
            rel = fam[weight]
            ttf = ROOT / "fonts" / rel
            if not ttf.is_file():
                raise SystemExit("missing font file %s" % ttf)
            key = str(ttf.resolve())
            if key in unique:
                data = unique[key]
                blob.face_data.append(data)
                cap = blob.faces[data][0]
                summaries.append((fam["id"], weight, cap, {"reused": data}))
                continue
            if fam["id"] == "bitcount-single":
                cap, st = extract_bitcount_face(ttf, blob, CHARSET, weight)
            else:
                cap, st = extract_outline_face(ttf, blob, CHARSET)
            data = len(blob.faces) - 1
            unique[key] = data
            blob.face_data.append(data)
            summaries.append((fam["id"], weight, cap, st))
    b64 = base64.b64encode(bytes(blob.buf)).decode("ascii")
    if stats:
        for (fid, weight, cap, st) in summaries:
            eprint("%-18s %-8s cap=%3d %s" % (fid, weight, cap, st))
        eprint("faces=%d data_faces=%d charset=%d raw=%d b64=%d" % (len(blob.face_data), len(blob.faces), len(CHARSET), len(blob.buf), len(b64)))
        blob_stats(blob)
    replace_block(C_HEADER, C_BEGIN, C_END, c_data_block(blob, CHARSET, b64))
    replace_block(RUST_SOURCE, RS_BEGIN, RS_END, rs_data_block(blob, CHARSET, b64))
    print("fonts: baked %d faces x %d code points (%d raw bytes) into header + Rust"
          % (len(blob.faces), len(CHARSET), len(blob.buf)))


if __name__ == "__main__":
    main()
