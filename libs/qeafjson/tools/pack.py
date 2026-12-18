#!/usr/bin/env python3
"""Pack the QEAF JSON library as a `.vqe` (VQE library format 1).

The container is built with the SDK packer itself (``sdk/tools/vqe.py``:
``finalize_entries`` writes manifest.vqe.json + checksums.sha256, ``write_vqe``
writes the deterministic ZIP, ``verify_file`` validates the result), so this
library follows the same standard as the libraries VQEAFEngine ships.

Usage:
    python tools\\pack.py
    python tools\\pack.py --out build\\qeafjson.vqe
"""
from __future__ import annotations

import argparse
import importlib.util
import os
import sys
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
VERSION = "0.1.0"
PACKAGE_ID = "org.vqeafengine.json"
PACKAGE_NAME = "QEAF JSON"
DEFAULT_OUTPUT = PROJECT / "dist" / ("qeafjson-%s.vqe" % VERSION)


def resolve_sdk(explicit: str | None) -> Path:
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit))
    if os.environ.get("VQEAF_SDK"):
        candidates.append(Path(os.environ["VQEAF_SDK"]))
    for parent in PROJECT.parents:
        candidates.append(parent / "sdk" / "cli" / "qeaf.py")
    for raw in candidates:
        path = raw.expanduser()
        if path.is_file() and path.name == "qeaf.py":
            return path.parent.parent
        if (path / "tools" / "vqe.py").is_file():
            return path
        if (path / "sdk" / "tools" / "vqe.py").is_file():
            return path / "sdk"
    raise ValueError("VQEAF SDK not found; pass --sdk PATH/TO/sdk or set VQEAF_SDK")


def load_vqe(sdk_dir: Path):
    source = sdk_dir / "tools" / "vqe.py"
    spec = importlib.util.spec_from_file_location("sdk_vqe", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def build_manifest() -> dict:
    header = "include/qeaf_json.h"
    return {
        "format": "vqe",
        "format_version": 1,
        "id": PACKAGE_ID,
        "name": PACKAGE_NAME,
        "version": VERSION,
        "kind": "header",
        "description": "Header-only JSON parser and writer helpers for QEAPP native apps",
        "architecture": ["x86_64", "arm64"],
        "target": "any",
        "dependencies": [],
        "components": [
            {"name": "parse", "symbol": "qeaf_json_parse", "header": header,
             "summary": "DOM parser into a caller-provided node pool"},
            {"name": "read", "symbol": "qeaf_json_*", "header": header,
             "summary": "lookup, iteration and string/number decoding"},
            {"name": "write", "symbol": "qeaf_json_write_*", "header": header,
             "summary": "escaping and bounded writer helpers"},
        ],
        "include_dirs": ["include"],
        "headers": [header],
        "libs": [],
        "assets": [],
        "docs": ["docs/JSON.md"],
        "examples": ["examples/json_demo.c"],
    }


def build_entries() -> dict:
    files = {
        "include/qeaf_json.h": PROJECT / "include" / "qeaf_json.h",
        "docs/JSON.md": PROJECT / "docs" / "JSON.md",
        "examples/json_demo.c": PROJECT / "examples" / "json_demo.c",
    }
    entries = {}
    for name, path in files.items():
        if not path.is_file():
            raise ValueError(f"missing {path}")
        entries[name] = path.read_bytes()
    return entries


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--sdk", default=None,
                        help="path to the VQEAF SDK dir (or sdk/cli/qeaf.py)")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUTPUT)
    args = parser.parse_args(argv)
    try:
        vqe = load_vqe(resolve_sdk(args.sdk))
        entries = vqe.finalize_entries(build_entries(), build_manifest())
        vqe.write_vqe(args.out, entries)
        vqe.verify_file(args.out)
    except (ValueError, OSError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    print(f"{args.out} ({args.out.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
