#!/usr/bin/env python3
"""Render the HPACK static and Huffman tables from RFC 7541 into the sources.

The RFC text (Appendix A and B) is parsed and the tables are written between
the `@generated hpack` markers of:

    framework/application_api/qeaf_http2.h
    libs/http/rust/http2.rs        (once it exists)

Usage:
    python libs/http/hpack_tables.py <rfc7541.txt>
"""
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
C_HEADER = ROOT / "framework" / "application_api" / "qeaf_http2.h"
RUST_SOURCE = ROOT / "libs" / "http" / "rust" / "http2.rs"
C_BEGIN, C_END = "/* @generated hpack begin */", "/* @generated hpack end */"
RS_BEGIN, RS_END = "// @generated hpack begin", "// @generated hpack end"


def parse_static(text):
    entries = {}
    for line in text.splitlines():
        match = re.match(r"^\s*\|\s*(\d+)\s*\|\s*(\S+)\s*\|\s*(.*?)\s*\|\s*$", line)
        if match:
            entries[int(match.group(1))] = (match.group(2), match.group(3))
    return [entries[i] for i in range(1, len(entries) + 1)]


def parse_huffman(text):
    entries = {}
    for line in text.splitlines():
        match = re.search(r"\(\s*(\d+)\)\s*\|([01|]+)\s*([0-9a-fA-F]+)\s*\[\s*(\d+)\]",
                          line)
        if match:
            symbol = int(match.group(1))
            bits = match.group(2).replace("|", "")
            code = int(match.group(3), 16)
            length = int(match.group(4))
            assert int(bits, 2) == code and len(bits) == length, line
            entries[symbol] = (code, length)
    return [entries[i] for i in range(len(entries))]


def c_block(static, huffman):
    lines = ["static const qeaf_h2_static_entry_t qeaf_h2_static_table[QEAF_H2_STATIC_COUNT] = {"]
    for name, value in static:
        lines.append('    { "%s", "%s" },' % (name, value))
    lines.append("};")
    lines.append("")
    lines.append("static const qeaf_h2_huffman_code_t qeaf_h2_huffman_table[QEAF_H2_HUFFMAN_COUNT] = {")
    for code, bits in huffman:
        lines.append("    { 0x%08Xu, %d }," % (code, bits))
    lines.append("};")
    return "\n".join(lines)


def rust_block(static, huffman):
    lines = ["pub static HPACK_STATIC: [(&str, &str); %d] = [" % len(static)]
    for name, value in static:
        lines.append('    ("%s", "%s"),' % (name, value))
    lines.append("];")
    lines.append("")
    lines.append("pub static HPACK_HUFFMAN: [HuffmanCode; %d] = [" % len(huffman))
    for code, bits in huffman:
        lines.append("    HuffmanCode { code: 0x%08X, bits: %d }," % (code, bits))
    lines.append("];")
    return "\n".join(lines)


def replace_block(path, begin, end, block):
    text = path.read_text(encoding="utf-8")
    start = text.index(begin) + len(begin)
    stop = text.index(end, start)
    path.write_text(text[:start] + "\n" + block + "\n" + text[stop:], encoding="utf-8")
    print("updated", path)


def main():
    rfc = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "tmp" / "h2" / "rfc7541.txt")
    text = rfc.read_text(encoding="utf-8", errors="replace")
    a_start = text.rfind("Appendix A.")
    b_start = text.rfind("Appendix B.")
    c_start = text.rfind("Appendix C.")
    static = parse_static(text[a_start:b_start])
    huffman = parse_huffman(text[b_start:c_start])
    if len(static) != 61 or len(huffman) != 257:
        raise SystemExit("unexpected table sizes: %d static, %d huffman"
                         % (len(static), len(huffman)))
    replace_block(C_HEADER, C_BEGIN, C_END, c_block(static, huffman))
    if RUST_SOURCE.is_file():
        replace_block(RUST_SOURCE, RS_BEGIN, RS_END, rust_block(static, huffman))
    print("static:", len(static), "huffman:", len(huffman))


if __name__ == "__main__":
    main()
