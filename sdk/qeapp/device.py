"""What the NovaLinux device requires from a `.qeapp`, checked on the PC.

The OS verifier (`/usr/bin/qeaf-verify`, invoked by `qeaf-install`) is now the
source of truth: it rejects tampered/unsigned packages before extraction,
checks the HMAC-SHA256 SIGNATURE and the optional Ed25519 PUBLISHER.SIG, the
manifest fields (id/name/version/entry/icon/ABI/permissions/architecture), the
ZIP hygiene (no traversal/symlink/duplicate/encrypted entries) and the `.qen`
module header itself. It runs before `qeaf-run` and cannot be bypassed by a
package that merely has a plausible manifest.

This gate mirrors those checks on the developer's machine so `qeaf validate
--device violet` catches a package the phone installer would reject or the
runtime would fail to launch. Package size and ZIP entry count are deliberately
NOT checked: the installer only extracts and copies (bounded by free storage
and the 4 GiB zip-bomb guard in `qeapp/package.py`). The module `.qen` loader
has no 8 MiB ceiling either; QEN1 `module_size` is a uint32 field.

`qeaf-install` also applies Android-like update rules: a package updating an
already-installed app must carry the same publisher fingerprint (when the old
app was publisher-signed) and must not downgrade the semantic version unless
`--allow-downgrade` is passed.
"""
from __future__ import annotations

import importlib.util
import json
import re
import zipfile
from pathlib import Path

MAX_ENTRY_PATH = 128
ICON_BYTES = 64 * 64 * 4
CANVAS = (720, 1560)
PANEL = (1080, 2340)
SUPPORTED_ARCHITECTURES = ("arm64", "aarch64")

# The installer refuses ids that are absolute or can escape /opt/apps.
_UNSAFE_ID = re.compile(r"[/]|\.\.|^[.]")


def _load_sibling(name: str, filename: str):
    source = Path(__file__).resolve().parent / filename
    spec = importlib.util.spec_from_file_location(name, source)
    if spec is None or spec.loader is None:
        raise ImportError("cannot load %s" % source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def installer_fields(text: str) -> dict:
    """Legacy line parser fields (kept for compatibility / manifest lint)."""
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


def _safe_zip_path(name: str) -> bool:
    if not name or len(name) >= 4096:
        return False
    if name.startswith("/") or name.endswith("/") or "\\" in name:
        return False
    if any(ord(c) < 0x20 or ord(c) == 0x7F for c in name):
        return False
    return all(part not in ("", ".", "..") for part in name.split("/"))


def check_package(path: Path | str) -> list[str]:
    """Device-side blockers for `path`; an empty list means installable."""
    errors: list[str] = []
    package = Path(path)
    try:
        package.stat().st_size
        archive = zipfile.ZipFile(package)
    except (OSError, zipfile.BadZipFile) as exc:
        return ["device: cannot read package: %s" % exc]
    with archive:
        infos = archive.infolist()
        names = [info.filename for info in infos]
        if len(set(names)) != len(names):
            errors.append("device: duplicate ZIP entry path")
        for info in infos:
            if info.flag_bits & 0x1:
                errors.append("device: encrypted ZIP entries are not allowed")
                break
            if not _safe_zip_path(info.filename):
                errors.append("device: unsafe ZIP path %r" % info.filename)
                break
        try:
            entries = {info.filename: archive.read(info) for info in infos}
        except (OSError, RuntimeError, ValueError, EOFError, NotImplementedError,
                zipfile.BadZipFile) as exc:
            return errors + ["device: cannot read ZIP entry: %s" % exc]
        try:
            text = entries["manifest.json"].decode("utf-8")
        except (KeyError, UnicodeDecodeError) as exc:
            return errors + ["device: manifest.json is unreadable: %s" % exc]
        try:
            manifest = json.loads(text)
        except ValueError:
            return errors + ["device: manifest.json is not JSON"]

        # Signature verification mirrors qeaf-verify on the phone.
        try:
            package_mod = _load_sibling("qeaf_device_package", "package.py")
            expected = package_mod.package_signature(entries.items())
        except Exception as exc:  # pragma: no cover - SDK layout errors
            errors.append("device: cannot verify SIGNATURE: %s" % exc)
        else:
            signature = entries.get("SIGNATURE")
            if signature is None:
                errors.append("device: SIGNATURE is missing (qeaf-install rejects unsigned packages)")
            elif not re.fullmatch(rb"[0-9a-f]{64}", signature.strip()):
                errors.append("device: SIGNATURE must be 64 lowercase hex characters")
            elif signature.strip().decode("ascii") != expected:
                errors.append("device: SIGNATURE is invalid (package was modified after signing)")
        publisher_raw = entries.get("PUBLISHER.SIG")
        if publisher_raw is not None:
            try:
                publisher_mod = _load_sibling("qeaf_device_publisher", "publisher.py")
                record = publisher_mod.read_publisher_entry(publisher_raw)
                message = publisher_mod.publisher_message(entries.items())
                if not publisher_mod.verify(record["public_key"], message, record["signature"]):
                    errors.append("device: PUBLISHER.SIG is invalid (publisher signature mismatch)")
            except Exception as exc:
                errors.append("device: PUBLISHER.SIG is invalid: %s" % exc)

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
                module = entries[entry]
                if len(module) >= 64:
                    module_arch = {1: "arm64", 2: "x86_64"}.get(module[11])
                    if module_arch != "arm64":
                        errors.append(
                            "device: module architecture is %s; the phone runs arm64"
                            % (module_arch or "unknown"))
                    if manifest.get("abi_version") != module[10]:
                        errors.append("device: module abi_version %d does not match manifest %r"
                                      % (module[10], manifest.get("abi_version")))
                try:
                    qen = _load_sibling("qeaf_device_qen", "../compiler/qen.py")
                    module_errors = qen.validate_module(module, "arm64")
                except Exception as exc:  # pragma: no cover
                    module_errors = ["cannot verify module: %s" % exc]
                for err in module_errors:
                    errors.append("device: module %s" % err)
        installed_entry = fields.get("entry") or "native/arm64/app.qen"
        if installed_entry not in names:
            installed_entry = "native/arm64/app.qen"
        if installed_entry not in names:
            errors.append("device: qeaf-install would find no arm64 module")

        architecture = manifest.get("architecture")
        if not isinstance(architecture, list) or len(architecture) != 1 or \
                architecture[0] not in SUPPORTED_ARCHITECTURES:
            errors.append("device: manifest architecture is %r; the phone runs arm64"
                          % (architecture[0] if isinstance(architecture, list) and architecture
                             else architecture,))

        icon = entries.get("assets/icon.rgba")
        if icon is None:
            errors.append("device: assets/icon.rgba is missing")
        elif len(icon) != ICON_BYTES:
            errors.append("device: assets/icon.rgba is %d bytes; must be %d "
                          "(64x64 BGRA)" % (len(icon), ICON_BYTES))
    return errors
