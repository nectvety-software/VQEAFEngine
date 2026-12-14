"""Compatibility entry point for the `.vqea` compiler.

The implementation lives in `sdk/cli/vqea.py` and only there. This file used to
be a byte-for-byte copy of it, and the two drifted: `sign_entries` was added to
one copy and the other kept calling the private `_signature`. The documented
command still works because this shim loads the real module and re-exports its
names:

    python product\\vqeafengine\\vqea.py build "D:\\Projects\\Demo" --config release

The installed layout does not use this file: the release scripts stage
`sdk/cli/vqea.py` directly (the SDK tree is copied whole), so the product tree
keeps only this forwarder.
"""
from __future__ import annotations

import importlib.util
from pathlib import Path


def _implementation() -> Path:
    """Find `sdk/cli/vqea.py` next to this file, never this file again.

    The self-check matters: if someone copies this shim to `sdk/cli/vqea.py`, a
    plain "first match wins" search would load itself and recurse.
    """
    here = Path(__file__).resolve()
    for parent in here.parents:
        candidate = parent / "sdk" / "cli" / "vqea.py"
        if candidate.is_file() and candidate.resolve() != here:
            return candidate
    raise SystemExit("vqea: cannot find sdk/cli/vqea.py near %s" % here)


_SOURCE = _implementation()
_SPEC = importlib.util.spec_from_file_location("_qeaf_vqea_impl", _SOURCE)
_IMPL = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(_IMPL)

globals().update({name: value for name, value in vars(_IMPL).items()
                  if not name.startswith("__")})

if __name__ == "__main__":
    raise SystemExit(main())
