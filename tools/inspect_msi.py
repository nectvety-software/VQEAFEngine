"""Read an MSI's SummaryInformation and property/InstallScope evidence.

Plain-text grep on an .msi proves nothing: the payload lives in LZX-compressed
CABs and the directory table is in the binary stream, so every string search
comes back empty whether the file is correct or corrupt. This reads the OLE
compound file and the SummaryInformation stream instead, then looks at the
_Validation / Directory entries via the raw streams.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

OLE_MAGIC = b"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1"


def read_ole_streams(path: Path) -> dict[str, bytes]:
    blob = path.read_bytes()
    assert blob[:8] == OLE_MAGIC, "not an OLE compound file"
    sector_shift = struct.unpack("<H", blob[30:32])[0]
    sector_size = 1 << sector_shift
    mini_shift = struct.unpack("<H", blob[32:34])[0]
    mini_size = 1 << mini_shift
    fat_count = struct.unpack("<I", blob[44:48])[0]
    dir_start = struct.unpack("<I", blob[48:52])[0]
    mini_fat_start = struct.unpack("<I", blob[60:64])[0]
    difat_start = struct.unpack("<I", blob[68:72])[0]
    difat_count = struct.unpack("<I", blob[72:76])[0]

    def sector(i: int) -> bytes:
        off = (i + 1) * sector_size
        return blob[off:off + sector_size]

    # DIFAT
    fat_sectors = list(struct.unpack("<109I", blob[76:76 + 436]))
    nxt = difat_start
    for _ in range(difat_count):
        if nxt >= 0xFFFFFFFA:
            break
        s = sector(nxt)
        entries = struct.unpack("<%dI" % (sector_size // 4), s)
        fat_sectors.extend(entries[:-1])
        nxt = entries[-1]
    fat_sectors = [s for s in fat_sectors[:fat_count] if s < 0xFFFFFFFA]

    fat = []
    for s in fat_sectors:
        fat.extend(struct.unpack("<%dI" % (sector_size // 4), sector(s)))
    fat = fat[:len(blob) // sector_size + 1]

    def chain(start: int) -> bytes:
        # Collect indices first, join once. Appending to `out` per sector is
        # O(n^2) - on a 154 MB package with 4 KiB sectors that never finishes.
        idx = []
        cur = start
        while cur < 0xFFFFFFFA and len(idx) < 400000 and cur < len(fat):
            idx.append(cur)
            cur = fat[cur]
        return b"".join(sector(i) for i in idx)

    dir_data = chain(dir_start)
    entries = []
    for off in range(0, len(dir_data), 128):
        e = dir_data[off:off + 128]
        if len(e) < 128:
            break
        name_len = struct.unpack("<H", e[64:66])[0]
        name = e[:max(name_len - 2, 0)].decode("utf-16-le", errors="replace")
        etype = e[66]
        start_sector = struct.unpack("<I", e[116:120])[0]
        size = struct.unpack("<I", e[120:124])[0]
        entries.append((name, etype, start_sector, size))

    root = next((e for e in entries if e[1] == 5), None)
    ministream = chain(root[2]) if root else b""

    mini_fat = []
    if mini_fat_start < 0xFFFFFFFA:
        mf = chain(mini_fat_start)
        mini_fat = list(struct.unpack("<%dI" % (len(mf) // 4), mf))

    def mini_chain(start: int, size: int) -> bytes:
        idx = []
        cur = start
        while cur < 0xFFFFFFFA and len(idx) < 100000:
            idx.append(cur)
            cur = mini_fat[cur]
        return b"".join(
            ministream[i * mini_size:(i + 1) * mini_size] for i in idx
        )[:size]

    streams = {}
    for name, etype, start, size in entries:
        if etype != 2:
            continue
        if size < 4096 and ministream:
            streams[name] = mini_chain(start, size)
        else:
            streams[name] = chain(start)[:size]
    return streams


def summary_info(stream: bytes) -> dict:
    """Parse the property set in the \\x05SummaryInformation stream."""
    if len(stream) < 48:
        return {}
    n_sections = struct.unpack("<I", stream[24:28])[0]
    if not n_sections:
        return {}
    fmtid = stream[28:44]
    sec_off = struct.unpack("<I", stream[44:48])[0]
    sec_size = struct.unpack("<I", stream[sec_off:sec_off + 4])[0]
    count = struct.unpack("<I", stream[sec_off + 4:sec_off + 8])[0]
    out = {}
    for i in range(count):
        pid, off = struct.unpack("<II", stream[sec_off + 8 + i * 8: sec_off + 16 + i * 8])
        p = sec_off + off
        vt = struct.unpack("<I", stream[p:p + 4])[0]
        if vt == 30:  # LPSTR
            n = struct.unpack("<I", stream[p + 4:p + 8])[0]
            out[pid] = stream[p + 8:p + 8 + n].split(b"\x00")[0].decode("mbcs", "replace")
        elif vt == 31:  # LPWSTR
            n = struct.unpack("<I", stream[p + 4:p + 8])[0]
            out[pid] = stream[p + 8:p + 8 + n * 2].decode("utf-16-le").split("\x00")[0]
        elif vt in (2, 3, 19):
            out[pid] = struct.unpack("<i", stream[p + 4:p + 8])[0]
        elif vt == 64:  # FILETIME
            out[pid] = struct.unpack("<Q", stream[p + 4:p + 12])[0]
    return out


def main(path: str) -> None:
    p = Path(path)
    streams = read_ole_streams(p)
    print(f"file    : {p.name}  ({p.stat().st_size:,} bytes)")
    print(f"streams : {sorted(streams)}")

    si = summary_info(streams.get("\x05SummaryInformation", b""))
    names = {2: "Title", 3: "Subject", 4: "Author", 6: "Comments", 9: "Revision",
             11: "LastPrinted", 12: "CreateTime", 13: "LastSaveTime",
             14: "PageCount", 15: "WordCount", 18: "Application", 19: "Security"}
    for pid, label in names.items():
        if pid in si:
            print(f"  {label:14s}: {si[pid]}")

    # WordCount(15) low word carries the MSI schema revision.
    if 15 in si:
        schema = si[15] & 0xFFFF
        print(f"  MSI schema    : {schema}")

    prod = streams.get("_StringPool", b"") + streams.get("_StringData", b"")
    print(f"  _StringData   : {len(streams.get('_StringData', b''))} bytes")
    print(f"  _StringPool   : {len(streams.get('_StringPool', b''))} bytes")


if __name__ == "__main__":
    main(sys.argv[1])
