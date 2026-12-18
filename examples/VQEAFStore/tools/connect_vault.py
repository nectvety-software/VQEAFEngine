#!/usr/bin/env python3
"""Encrypt the Airtable connection file (API id + personal access token).

``connect.txt`` holds a long-lived Airtable token in clear text. This tool
seals it with Windows DPAPI (``CryptProtectData``), which derives the key from
the current Windows user profile: the ciphertext cannot be opened by another
user or on another machine, and no password has to be stored next to it.
That protects copies, backups and other accounts - it cannot stop malware
running as the same user, which is true of any at-rest scheme.

The sealed file is ``connect.enc`` (magic line ``VQVLT1`` + base64 DPAPI blob).
``tools/airtable_sync.py`` reads it automatically when ``connect.txt`` is
absent; environment variables ``AIRTABLE_API``/``AIRTABLE_TOKEN`` still win.

Usage:
    python tools\\connect_vault.py encrypt            # connect.txt -> connect.enc
    python tools\\connect_vault.py encrypt --remove   # ... and delete the plaintext
    python tools\\connect_vault.py decrypt            # connect.enc -> connect.txt
    python tools\\connect_vault.py show --connect connect.enc   # print (masked)
"""
from __future__ import annotations

import argparse
import base64
import ctypes
import os
import sys
from ctypes import wintypes
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
DEFAULT_CONNECT = PROJECT / "connect.txt"
DEFAULT_ENCRYPTED = PROJECT / "connect.enc"
MAGIC = b"VQVLT1\n"
DESCRIPTION = "VQEAFStore Airtable connection"


class VaultError(Exception):
    pass


# -- Windows DPAPI -------------------------------------------------------------

class _DATA_BLOB(ctypes.Structure):
    _fields_ = [("cbData", wintypes.DWORD),
                ("pbData", ctypes.POINTER(ctypes.c_char))]


def _blob(data: bytes) -> tuple[_DATA_BLOB, ctypes.Array]:
    buffer = ctypes.create_string_buffer(data, len(data))
    return _DATA_BLOB(len(data), ctypes.cast(buffer, ctypes.POINTER(ctypes.c_char))), buffer


def _dpapi(data: bytes, protect: bool) -> bytes:
    if os.name != "nt":
        raise VaultError("DPAPI is Windows-only; use AIRTABLE_API/AIRTABLE_TOKEN here")
    crypt32 = ctypes.windll.crypt32
    kernel32 = ctypes.windll.kernel32
    fn = crypt32.CryptProtectData if protect else crypt32.CryptUnprotectData
    fn.argtypes = (ctypes.POINTER(_DATA_BLOB), wintypes.LPCWSTR,
                   ctypes.POINTER(_DATA_BLOB), ctypes.c_void_p,
                   ctypes.c_void_p, wintypes.DWORD,
                   ctypes.POINTER(_DATA_BLOB))
    fn.restype = wintypes.BOOL
    kernel32.LocalFree.argtypes = (wintypes.HLOCAL,)
    kernel32.LocalFree.restype = wintypes.HLOCAL

    in_blob, keep = _blob(data)
    out_blob = _DATA_BLOB()
    description = DESCRIPTION if protect else None
    ok = fn(ctypes.byref(in_blob), description, None, None, None, 0,
            ctypes.byref(out_blob))
    if not ok:
        raise VaultError(f"DPAPI call failed (error {ctypes.GetLastError()})")
    try:
        return ctypes.string_at(out_blob.pbData, out_blob.cbData)
    finally:
        kernel32.LocalFree(ctypes.cast(out_blob.pbData, wintypes.HLOCAL))
        del keep


def protect(data: bytes) -> bytes:
    return _dpapi(data, protect=True)


def unprotect(data: bytes) -> bytes:
    return _dpapi(data, protect=False)


# -- sealed file ---------------------------------------------------------------

def seal(plaintext: bytes) -> bytes:
    return MAGIC + base64.encodebytes(protect(plaintext))


def unseal(sealed: bytes) -> bytes:
    if not sealed.startswith(MAGIC):
        raise VaultError("not a VQEAFStore vault file (bad magic)")
    try:
        # encodebytes wraps lines; the default decoder ignores whitespace.
        blob = base64.b64decode(sealed[len(MAGIC):], validate=False)
    except ValueError as exc:
        raise VaultError(f"corrupt vault payload: {exc}") from None
    return unprotect(blob)


def seal_file(source: Path, target: Path) -> None:
    if not source.is_file():
        raise VaultError(f"connection file not found: {source}")
    sealed = seal(source.read_bytes())
    if unseal(sealed) != source.read_bytes():
        raise VaultError("round-trip check failed; nothing written")
    target.write_bytes(sealed)


def unseal_file(source: Path, target: Path) -> None:
    if not source.is_file():
        raise VaultError(f"vault file not found: {source}")
    target.write_bytes(unseal(source.read_bytes()))


# -- CLI -----------------------------------------------------------------------

def mask(text: str) -> str:
    out = []
    for line in text.splitlines():
        key, sep, value = line.partition("=")
        if sep and key.strip().upper() == "TOKEN" and len(value.strip()) > 8:
            token = value.strip()
            out.append(f"{key.strip()} = {token[:6]}...{token[-4:]}")
        else:
            out.append(line)
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("command", choices=("encrypt", "decrypt", "show"))
    parser.add_argument("--connect", type=Path, default=None,
                        help="input file (default: connect.txt, or connect.enc "
                             "for decrypt/show)")
    parser.add_argument("--out", type=Path, default=None)
    parser.add_argument("--remove", action="store_true",
                        help="delete the plaintext after encrypting")
    args = parser.parse_args(argv)
    try:
        if args.command == "encrypt":
            source = args.connect or DEFAULT_CONNECT
            target = args.out or DEFAULT_ENCRYPTED
            seal_file(source, target)
            print(f"sealed {source} -> {target}")
            if args.remove:
                source.unlink()
                print(f"removed plaintext {source}")
        elif args.command == "decrypt":
            source = args.connect or DEFAULT_ENCRYPTED
            target = args.out or DEFAULT_CONNECT
            unseal_file(source, target)
            print(f"opened {source} -> {target}")
        else:
            source = args.connect or DEFAULT_ENCRYPTED
            if not source.is_file():
                raise VaultError(f"vault file not found: {source}")
            text = unseal(source.read_bytes()).decode("utf-8", errors="replace")
            print(mask(text))
    except VaultError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
