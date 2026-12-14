#!/usr/bin/env python3
"""Regenerate the golden .qen fixtures from the Python SDK (the oracle).

Run from anywhere:

    python3 crates/qeaf-format/tests/generate_fixtures.py

The Rust tests in ``tests/qen_golden.rs`` compare byte-for-byte against these
files, so a format change in either implementation fails the build instead of
silently producing modules the device loader rejects.
"""
from __future__ import annotations

import importlib.util
import json
import shutil
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
FIXTURES = HERE / "fixtures"


def load_qen():
    path = ROOT / "sdk" / "compiler" / "qen.py"
    spec = importlib.util.spec_from_file_location("qeaf_qen_oracle", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main() -> int:
    qen = load_qen()
    FIXTURES.mkdir(parents=True, exist_ok=True)

    cases = {
        # Structurally valid stubs: no code, no tables.
        "stub_arm64_abi6.qen": qen.build_stub("arm64", abi_version=6),
        "stub_x86_64_abi2.qen": qen.build_stub("x86_64", abi_version=2),
        # A real module with every payload section populated.
        "module_x86_64_abi6.qen": qen.build_module(
            code=b"\x55\x48\x89\xe5\xc3",
            rodata=b"hello",
            data=b"\x01\x02\x03",
            bss_size=16,
            exports=(("create", 0), ("start", 1)),
            arch="x86_64",
            abi_version=6,
            min_api=6,
        ),
        # AArch64 bytes, ABI v5, no data section.
        "module_arm64_abi5.qen": qen.build_module(
            code=bytes([0xFD, 0x7B, 0xBF, 0xA9, 0xFD, 0x03, 0x00, 0x91,
                        0xFD, 0x7B, 0xC1, 0xA8, 0xC0, 0x03, 0x5F, 0xD6]),
            rodata=b"arm",
            exports=(("create", 0),),
            arch="arm64",
            abi_version=5,
            min_api=5,
        ),
        # BSS-only module: payload is just the import table.
        "module_x86_64_bss_only.qen": qen.build_module(
            code=b"", bss_size=64, arch="x86_64", abi_version=2, min_api=2,
        ),
    }
    for name, blob in cases.items():
        (FIXTURES / name).write_bytes(blob)
        print("%-32s %4d bytes" % (name, len(blob)))

    manifests = {
        "manifest_rust_template.json": ROOT / "template_qeapp_rust" / "manifest.json",
        "manifest_native_template.json": ROOT / "template_qeapp_native" / "manifest.json",
    }
    for name, src in manifests.items():
        if src.is_file():
            shutil.copyfile(src, FIXTURES / name)
            data = json.loads(src.read_text(encoding="utf-8"))
            print("%-32s format_version=%s runtime=%s" % (
                name, data.get("format_version"), data.get("runtime")))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
