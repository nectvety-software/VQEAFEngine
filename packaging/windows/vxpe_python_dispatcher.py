"""Restricted Python host for the bundled VQEAFEngine SDK scripts (qeaf/vqea CLI)."""
from __future__ import annotations

import runpy
import sys
from pathlib import Path

# Scripts are loaded dynamically by runpy, so PyInstaller cannot discover
# their dependencies. Keep the bundled SDK host complete for every tool:
# the three VXP tools plus the VQEAF qeaf CLI (compiler/qen/simulator chain).
import argparse
import base64
import dataclasses
import hashlib
import hmac
import importlib.util
import json
import os
import re
import secrets
import shutil
import struct
import subprocess
import tempfile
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
