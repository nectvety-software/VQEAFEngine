"""What the NovaLinux device requires from a `.qeapp`, checked on the PC.

Two different parsers touch a package on the phone, and neither is our Python
JSON reader:

  * `qeaf-install` (`rootfs-overlay/usr/bin/qeaf-install`) pulls `id`, `name` and
    `entry` out of `manifest.json` with a line-based `sed`, so a manifest our SDK
    parses happily can still install as the wrong app or with no entry at all;
  * `qeaf-run` (`tools/qeaf/src/qeaf-run.c`) finds `"entry"` with a flat
    `strstr` scan, then falls back to `native/arm64/app.qen`.

The SDK keeps the device-safety contract: 32 ZIP entries, 512 KiB of package,
an entry path shorter than 128 bytes, and a 64×64 BGRA icon of exactly 16384
bytes. LinuxViolet's `qeaf-install` does NOT enforce those numbers today -- it
only extracts and copies -- so `validate --device` is the gate that keeps a
package inside the contract. The runtime does enforce the `.qen` header,
architecture, hash and 8 MiB module bound.

`qeaf validate --device violet` runs these checks so a package outside the
device-safety contract is caught on the developer's machine before install.
`qeaf-install` itself is permissive; `qeaf-run`/`qen_loader.c` is the layer that
rejects a bad module.
"""
from __future__ import annotations

import json
import re
import zipfile
from pathlib import Path

MAX_ENTRIES = 32
MAX_BYTES = 512 * 1024
MAX_ENTRY_PATH = 128
ICON_BYTES = 64 * 64 * 4
CANVAS = (720, 1560)
PANEL = (1080, 2340)
SUPPORTED_ARCHITECTURES = ("arm64", "aarch64")

# The installer refuses ids that are absolute or can escape /opt/apps.
_UNSAFE_ID = re.compile(r"[/]|\.\.|^[.]")


def installer_fields(text: str) -> dict:
    """The `sed -n 's/.*"key"...' | head -1` values qeaf-install extracts.

    `sed` is line-based and greedy, so the first matching *line* wins and the
    last `"key": "value"` on that line is captured. Reproduced here rather than
    approximated: the failure this catches is a manifest that is valid JSON but
    reads differently to that shell script.
    """
    fields = {}
    for key in ("id", "name", "entry"):
        pattern = re.compile(r'"%s"[ \t]*:[ \t]*"([^"]*)"' % key)
        found = None
        for line in text.splitlines():
            matches = pattern.findall(line)
            if matches:
                found = matches[-1]
                break
        fields[key] = found
    return fields


def runtime_entry(text: str, limit: int = 255) -> str | None:
    """`json_string()` from qeaf-run.c: strstr, colon, next quoted value."""
    needle = '"entry"'
    start = text.find(needle)
    if start < 0:
        return None
    colon = text.find(":", start + len(needle))
    if colon < 0:
        return None
    quote = text.find('"', colon)
    if quote < 0:
        return None
    end = text.find('"', quote + 1)
    if end < 0:
        return None
    value = text[quote + 1:end]
    if len(value.encode("utf-8")) > limit:
        return None
    return value


def check_package(path: Path | str) -> list[str]:
    """Device-side blockers for `path`; an empty list means installable."""
    errors = []
    package = Path(path)
    try:
        size = package.stat().st_size
        archive = zipfile.ZipFile(package)
    except (OSError, zipfile.BadZipFile) as exc:
        return ["device: cannot read package: %s" % exc]
    with archive:
        names = archive.namelist()
        if len(names) > MAX_ENTRIES:
            errors.append("device: %d ZIP entries; the device contract allows %d"
                          % (len(names), MAX_ENTRIES))
        if size > MAX_BYTES:
            errors.append("device: %d bytes; the device contract allows %d (512 KiB)"
                          % (size, MAX_BYTES))
        try:
            text = archive.read("manifest.json").decode("utf-8")
        except (KeyError, UnicodeDecodeError) as exc:
            return errors + ["device: manifest.json is unreadable: %s" % exc]
        try:
            manifest = json.loads(text)
        except ValueError:
            return errors + ["device: manifest.json is not JSON"]

        fields = installer_fields(text)
        app_id = fields.get("id")
        if not app_id:
            errors.append("device: qeaf-install would find no id")
        elif _UNSAFE_ID.search(app_id):
            errors.append("device: qeaf-install rejects unsafe id %r" % app_id)

        entry = runtime_entry(text)
        if entry is None:
            errors.append("device: qeaf-run would find no entry in manifest.json")
        else:
            if len(entry.encode("utf-8")) >= MAX_ENTRY_PATH:
                errors.append("device: entry path is %d bytes; limit is %d"
                              % (len(entry.encode("utf-8")), MAX_ENTRY_PATH - 1))
            if entry not in names:
                errors.append("device: entry %r is not inside the package" % entry)
            else:
                module = archive.read(entry)
                if len(module) >= 64:
                    module_arch = {1: "arm64", 2: "x86_64"}.get(module[11])
                    if module_arch != "arm64":
                        errors.append(
                            "device: module architecture is %s; the phone runs arm64"
                            % (module_arch or "unknown"))
        installed_entry = fields.get("entry") or "native/arm64/app.qen"
        if installed_entry not in names:
            installed_entry = "native/arm64/app.qen"
        if installed_entry not in names:
            errors.append("device: qeaf-install would find no arm64 module")

        architecture = manifest.get("architecture")
        if isinstance(architecture, list) and architecture and \
                architecture[0] not in SUPPORTED_ARCHITECTURES:
            errors.append("device: manifest architecture is %r; the phone runs arm64"
                          % (architecture[0],))

        icon = archive.read("assets/icon.rgba") if "assets/icon.rgba" in names else None
        if icon is None:
            errors.append("device: assets/icon.rgba is missing")
        elif len(icon) != ICON_BYTES:
            errors.append("device: assets/icon.rgba is %d bytes; must be %d "
                          "(64x64 BGRA)" % (len(icon), ICON_BYTES))
    return errors
