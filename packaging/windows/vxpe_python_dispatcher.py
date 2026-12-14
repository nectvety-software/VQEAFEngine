"""Restricted Python host for the bundled VQEAFEngine SDK scripts (qeaf/vqea CLI)."""
from __future__ import annotations

import runpy
import sys
from pathlib import Path

# Scripts are loaded dynamically by runpy, so PyInstaller cannot discover
# their dependencies: anything imported *inside* an SDK module is invisible to
# the freezer, and only what is imported here (or reachable from here) gets
# bundled. Keep this list complete for every tool.
#
# There used to be a hand-maintained list here that drifted out of sync with
# the SDK: `sdk/compiler/toolchain.py` imports `urllib.request` at module level,
# so `qeaf build` died inside the *frozen* host with
#
#     ModuleNotFoundError: No module named 'urllib.request'
#
# while the same command worked from a source checkout (the system Python has
# it). The IDE only ever uses the frozen host, which is why the failure showed
# up in the editor and not in CI. `urllib.request` is therefore listed
# explicitly, and submodules must be imported by their full dotted name —
# `import urllib` alone does not pull in `urllib.request`.
import argparse
import base64
import dataclasses
import functools
import hashlib
import hmac
# `sdk/net` is imported as a *package* from inside qeaf.py, which runpy loads
# dynamically, so the freezer cannot follow it either. These four are what the
# networking stack touches directly; without them `qeaf net fetch` dies in the
# frozen host with ModuleNotFoundError while working from a source checkout.
import http.client
import importlib.util
import io
import json
import os
import re
import secrets
import shutil
import socket
import ssl
import stat
import struct
import subprocess
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile
import zlib
from datetime import datetime
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding



ALLOWED_SCRIPTS = {"vxp_pack.py", "vxp_resource.py", "vxp_signer.py"}
SDK_CLI_SCRIPTS = {"qeaf.py", "vqea.py"}


def _is_allowed(script: Path) -> bool:
    if script.name in ALLOWED_SCRIPTS:
        return script.parent.name == "tools" and script.parent.parent.name == "coremre"
    if script.name in SDK_CLI_SCRIPTS:
        return script.parent.name == "cli" and script.parent.parent.name == "sdk"
    return False


def main() -> int:
    if len(sys.argv) < 2:
        print("VQEAFEngine SDK tool host: missing script", file=sys.stderr)
        return 2
    script = Path(sys.argv[1]).expanduser().resolve()
    if not _is_allowed(script):
        print(f"VQEAFEngine SDK tool host: script is not allowed: {script}", file=sys.stderr)
        return 3
    if not script.is_file():
        print(f"VQEAFEngine SDK tool host: script does not exist: {script}", file=sys.stderr)
        return 4
    sys.argv = [str(script), *sys.argv[2:]]
    runpy.run_path(str(script), run_name="__main__")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
