"""Create a Windows .lnk shortcut by writing the Shell Link binary format.

`WScript.Shell`/COM is blocked in this session and neither pywin32 nor comtypes
is installed, so the shortcut is emitted directly. Format: ShellLinkHeader +
LinkInfo (VolumeIDAndLocalBasePath) + StringData(WORKING_DIR, ICON_LOCATION) +
TerminalBlock. Windows resolves the target from LinkInfo, so no IDList is needed.

Usage: python tools/make_shortcut.py <target.exe> <lnk> [icon] [workdir] [desc]
"""
from __future__ import annotations

import ctypes
import struct
import sys
from pathlib import Path

# ShellLinkHeader.LinkFlags
HAS_LINK_INFO = 0x00000002
HAS_NAME = 0x00000004
HAS_WORKING_DIR = 0x00000010
HAS_ICON_LOCATION = 0x00000040
IS_UNICODE = 0x00000080

CLSID_SHELL_LINK = bytes.fromhex("0114020000000000c000000000000046")


def drive_serial(path: Path) -> tuple[int, str]:
    root = f"{path.drive}\\"
    serial = ctypes.c_ulong(0)
    max_len = ctypes.c_ulong(0)
    flags = ctypes.c_ulong(0)
    label = ctypes.create_unicode_buffer(261)
    fs = ctypes.create_unicode_buffer(261)
    ok = ctypes.windll.kernel32.GetVolumeInformationW(
        ctypes.c_wchar_p(root), label, 261, ctypes.byref(serial),
        ctypes.byref(max_len), ctypes.byref(flags), fs, 261,
    )
    return (serial.value if ok else 0), (label.value if ok else "")


def cstr(text: str) -> bytes:
    return text.encode("mbcs", errors="replace") + b"\x00"


def unicode_string(text: str) -> bytes:
    data = text.encode("utf-16-le")
    return struct.pack("<H", len(text)) + data


def build(target: Path, icon: str | None, workdir: str | None, desc: str | None) -> bytes:
    flags = HAS_LINK_INFO | IS_UNICODE
    if workdir:
        flags |= HAS_WORKING_DIR
    if icon:
        flags |= HAS_ICON_LOCATION
    if desc:
        flags |= HAS_NAME

    header = struct.pack(
        "<I16sII8s8s8sIiIHHII",
        0x4C,                                    # HeaderSize
        CLSID_SHELL_LINK,
        flags,
        0,                                       # FileAttributes
        b"\x00" * 8,                             # CreationTime
        b"\x00" * 8,                             # AccessTime
        b"\x00" * 8,                             # WriteTime
        0,                                       # FileSize
        0,                                       # IconIndex
        1,                                       # ShowCommand = SW_SHOWNORMAL
        0,                                       # HotKey
        0,                                       # Reserved
        0,                                       # Reserved2
        0,                                       # Reserved3
    )
    assert len(header) == 76, len(header)

    serial, label = drive_serial(target)
    # Shell Link stores native paths; forward slashes here make Explorer fall
    # back to a search instead of resolving the target directly.
    local_base = str(target).replace("/", "\\")

    volume_id = struct.pack("<IIII", 0, 3, serial, 0x10) + cstr(label)
    volume_id = struct.pack("<I", len(volume_id)) + volume_id[4:]      # VolumeIDSize
    volume_id += b"\x00" * (len(volume_id) % 4 and 4 - len(volume_id) % 4)

    base = cstr(local_base)
    suffix = b"\x00"

    vol_off = 0x1C
    base_off = vol_off + len(volume_id)
    suffix_off = base_off + len(base)
    total = suffix_off + len(suffix)

    link_info = struct.pack(
        "<IIIIIII",
        total,
        0x1C,
        0x1,                # VolumeIDAndLocalBasePath
        vol_off,
        base_off,
        0,                  # CommonNetworkRelativeLinkOffset
        suffix_off,
    ) + volume_id + base + suffix

    strings = b""
    if desc:
        strings += unicode_string(desc)
    if workdir:
        strings += unicode_string(workdir)
    if icon:
        strings += unicode_string(icon)

    return header + link_info + strings + struct.pack("<I", 0)


def main() -> None:
    target = Path(sys.argv[1]).resolve()
    out = Path(sys.argv[2])
    icon = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] else None
    workdir = sys.argv[4] if len(sys.argv) > 4 else str(target.parent)
    desc = sys.argv[5] if len(sys.argv) > 5 else target.stem
    workdir = workdir.replace("/", "\\")
    if icon:
        icon = icon.replace("/", "\\")

    if not target.exists():
        raise SystemExit(f"target missing: {target}")

    blob = build(target, icon, workdir, desc)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(blob)
    print(f"wrote {out} ({len(blob)} bytes) -> {target}")


if __name__ == "__main__":
    main()
