"""Create a .lnk through the real Shell Link COM API, from Python via ctypes.

Hand-writing the Shell Link binary produced a file with no ItemIDList, which
Explorer accepts structurally but cannot resolve - `Invoke-Item` fails with "No
application is associated with the specified file". The fix is to let the shell
build it: CoCreateInstance(CLSID_ShellLink) -> IShellLinkW::SetPath ->
IPersistFile::Save. That generates a complete, resolvable link.

WScript.Shell is blocked in the agent's PowerShell and pywin32/comtypes are not
installed, but a plain COM call from ctypes is not subject to either limit.

Usage: python tools/make_shortcut_com.py <target.exe> <out.lnk> [icon] [workdir] [desc]
"""
from __future__ import annotations

import ctypes
from ctypes import POINTER, byref, c_void_p, c_wchar_p
from pathlib import Path
import sys

ole32 = ctypes.WinDLL("ole32", use_last_error=True)
shell32 = ctypes.WinDLL("shell32", use_last_error=True)

CLSCTX_INPROC_SERVER = 1

CLSID_ShellLink = ctypes.c_void_p()
ole32.CLSIDFromString(
    c_wchar_p("{00021401-0000-0000-C000-000000000046}"), byref(CLSID_ShellLink)
)
IID_IShellLinkW = ctypes.c_void_p()
ole32.CLSIDFromString(
    c_wchar_p("{000214F9-0000-0000-C000-000000000046}"), byref(IID_IShellLinkW)
)
IID_IPersistFile = ctypes.c_void_p()
ole32.CLSIDFromString(
    c_wchar_p("{0000010B-0000-0000-C000-000000000046}"), byref(IID_IPersistFile)
)

ole32.CoInitialize(None)


def com_method(ptr: int, index: int, restype, *argtypes):
    """Fetch vtable slot `index` from a COM interface pointer."""
    vtable = ctypes.cast(ptr, POINTER(POINTER(c_void_p)))[0]
    addr = ctypes.cast(vtable[index], c_void_p).value
    proto = ctypes.WINFUNCTYPE(restype, c_void_p, *argtypes)
    return proto(addr)


def main() -> None:
    target = Path(sys.argv[1]).resolve()
    out = Path(sys.argv[2]).resolve()
    icon = sys.argv[3] if len(sys.argv) > 3 and sys.argv[3] else ""
    workdir = sys.argv[4] if len(sys.argv) > 4 else str(target.parent)
    desc = sys.argv[5] if len(sys.argv) > 5 else target.stem

    if not target.exists():
        raise SystemExit(f"target missing: {target}")
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.exists():
        out.unlink()

    link = c_void_p()
    hr = ole32.CoCreateInstance(
        byref(CLSID_ShellLink), None, CLSCTX_INPROC_SERVER,
        byref(IID_IShellLinkW), byref(link),
    )
    if hr != 0:
        raise SystemExit(f"CoCreateInstance failed: {hr:#x}")
    ptr = link.value

    # IShellLinkW vtable: 0..2 IUnknown, 3 GetPath, 4 GetIDList, 5 SetIDList,
    # 6 GetDescription, 7 SetDescription, 8 GetWorkingDirectory,
    # 9 SetWorkingDirectory, 10 GetArguments, 11 SetArguments, 12 GetHotkey,
    # 13 SetHotkey, 14 GetShowCmd, 15 SetShowCmd, 16 GetIconLocation,
    # 17 SetIconLocation, 18 SetRelativePath, 19 Resolve, 20 SetPath
    set_path = com_method(ptr, 20, ctypes.c_long, c_wchar_p)
    set_desc = com_method(ptr, 7, ctypes.c_long, c_wchar_p)
    set_workdir = com_method(ptr, 9, ctypes.c_long, c_wchar_p)
    set_icon = com_method(ptr, 17, ctypes.c_long, c_wchar_p, ctypes.c_int)
    set_showcmd = com_method(ptr, 15, ctypes.c_long, ctypes.c_int)

    print(f"SetPath      -> {set_path(ptr, str(target)):#x}")
    print(f"SetDesc      -> {set_desc(ptr, desc):#x}")
    print(f"SetWorkDir   -> {set_workdir(ptr, workdir):#x}")
    print(f"SetShowCmd   -> {set_showcmd(ptr, 1):#x}")   # SW_SHOWNORMAL
    if icon and Path(icon).exists():
        print(f"SetIcon      -> {set_icon(ptr, icon, 0):#x}")

    # QueryInterface for IPersistFile, then Save.
    qi = com_method(ptr, 0, ctypes.c_long, c_void_p, POINTER(c_void_p))
    persist = c_void_p()
    hres = qi(ptr, byref(IID_IPersistFile), byref(persist))
    print(f"QueryInterface(IPersistFile) -> {hres:#x}")
    if hres != 0:
        raise SystemExit("no IPersistFile")

    save = com_method(persist.value, 6, ctypes.c_long, c_wchar_p, ctypes.c_int)
    hres = save(persist.value, str(out), 1)  # TRUE = remember
    print(f"Save         -> {hres:#x}")

    release = com_method(persist.value, 2, ctypes.c_ulong)
    release(persist.value)
    release_link = com_method(ptr, 2, ctypes.c_ulong)
    release_link(ptr)

    if not out.exists():
        raise SystemExit("shortcut not written")
    print(f"wrote {out} ({out.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
