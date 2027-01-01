#!/usr/bin/env python3
import argparse
from functools import lru_cache
import importlib.util
import json
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

# A project path can be Vietnamese ("...\VQEAF Projects\Xếp Hình 4x4"), and the
# Windows console default codepage is cp1252: printing such a path used to
# abort the build with UnicodeEncodeError after the package was already
# written. Force UTF-8 with replacement so non-ASCII names never fail a build.
for _stream in (sys.stdout, sys.stderr):
    if hasattr(_stream, "reconfigure"):
        _stream.reconfigure(encoding="utf-8", errors="replace")

REQUIRED = {"format","format_version","id","name","version","min_os","entry","architecture","permissions","dependencies"}
REQUIRED_V2 = REQUIRED | {"runtime","abi_version"}
ID_RE = re.compile(r"^[a-z0-9]+(?:[.-][a-z0-9]+)+$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")
KNOWN_FONTS = (
    "google-sans-flex",
    "roboto",
    "ubuntu",
    "kanit",
    "prompt",
    "bitcount-single",
    "montserrat",
    "tiktok-sans",
    "noto-sans-cuneiform",
    "be-vietnam-pro",
    "inter",
    "open-sans",
    "noto-sans",
    "oswald",
    "playfair-display",
)

ENTRY_RE = re.compile(r"^[A-Za-z0-9_./-]+\.qe$")

# Compiled QEAF app package extension. .vqg is byte-compatible with .qeapp
# (signed ZIP, manifest format=qeapp v2 + HMAC/Ed25519); QEAF Os installs and
# runs .vqg exclusively, while the SDK still reads .qeapp for compatibility.
PACKAGE_EXT = ".vqg"
LEGACY_PACKAGE_EXT = ".qeapp"

def validate_manifest(m):
    errors = []
    if not isinstance(m, dict):
        return ["manifest root must be an object"]
    version = m.get("format_version")
    if version == 1:
        required = REQUIRED
    elif version == 2:
        required = REQUIRED_V2
    else:
        required = REQUIRED
    missing = sorted(required - set(m))
    if missing:
        errors.append("missing fields: " + ", ".join(missing))
    if m.get("format") != "qeapp":
        errors.append("format must be qeapp")
    if version not in (1, 2):
        errors.append("format_version must be 1 or 2")
    if not ID_RE.fullmatch(str(m.get("id", ""))):
        errors.append("id must use reverse-domain style")
    if not VERSION_RE.fullmatch(str(m.get("version", ""))):
        errors.append("version must be semantic x.y.z")
    if version == 2:
        if m.get("runtime") != "native":
            errors.append("runtime must be native for format_version 2")
        if type(m.get("abi_version")) is not int or \
                m.get("abi_version") not in range(2, 15):
            errors.append("abi_version must be 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 or 14")
        entry = str(m.get("entry", ""))
        if not re.fullmatch(r"^[A-Za-z0-9_./-]+\.qen$", entry) or \
                entry.startswith("/") or ".." in entry.split("/"):
            errors.append("entry must be a relative .qen path")
        if not isinstance(m.get("permissions"), list):
            errors.append("permissions must be an array")
    else:
        if not ENTRY_RE.fullmatch(str(m.get("entry", ""))):
            errors.append("entry must be a relative .qe path")
    arches = m.get("architecture")
    if not isinstance(arches, list) or not arches or \
            any(x not in ("arm64", "aarch64", "x86_64") for x in arches):
        errors.append("architecture must contain arm64, aarch64 and/or x86_64")
    else:
        if any(arches.count(x) > 1 for x in arches):
            errors.append("architecture must not contain duplicates")
        if version == 2 and len(arches) != 1:
            errors.append("format_version 2 requires exactly one architecture")
    if "icon" in m and m["icon"] != "assets/icon.rgba":
        errors.append("Runtime icon must be assets/icon.rgba")
    for key in ("permissions", "dependencies"):
        if not isinstance(m.get(key), list):
            errors.append(key + " must be an array")
    if "font" in m and m["font"] is not None:
        font = m["font"]
        if not isinstance(font, str) or font not in KNOWN_FONTS:
            errors.append("font must be one of: " + ", ".join(KNOWN_FONTS))
    if "orientation" in m and m["orientation"] not in ("portrait", "landscape"):
        errors.append("orientation must be portrait or landscape")
    return errors

def validate_package(package, require_trusted=False, allow_trailerless=False):
    """Validate either layout: a VQEAF v1.0 container or the legacy signed ZIP."""
    if is_container_package(package):
        container = load_container()
        try:
            data = Path(package).read_bytes()
        except OSError as exc:
            return [str(exc)]
        return container.validate_container(
            data, expect_kind=container.kind_for_path(package),
            allow_trailerless=allow_trailerless)
    errors = []
    try:
        with zipfile.ZipFile(package) as z:
            names = z.namelist()
            if len(names) != len(set(names)):
                errors.append("duplicate ZIP paths")
            for item in z.infolist():
                p = PurePosixPath(item.filename)
                if p.is_absolute() or ".." in p.parts or "\\" in item.filename:
                    errors.append("unsafe package path: " + item.filename)
                    continue
                mode = (item.external_attr >> 16) & 0o170000
                if mode == 0o120000:
                    errors.append("symbolic links are not allowed: " + item.filename)
            if "manifest.json" not in names:
                return errors + ["manifest.json missing"]
            manifest = json.loads(z.read("manifest.json"))
            errors.extend(validate_manifest(manifest))
            entry = manifest.get("entry")
            if entry not in names:
                errors.append("entry file missing: " + str(entry))
            elif str(entry).endswith(".qe"):
                errors.extend(compile_qe(z.read(entry).decode("utf-8", "replace")))
            elif str(entry).endswith(".qen"):
                # Phase 2: module is validated structurally; it is never loaded.
                data = z.read(entry)
                arches = manifest.get("architecture") or []
                expected = arches[0] if len(arches) == 1 else None
                for error in load_qen().validate_module(data, expected):
                    errors.append("native module %s: %s" % (entry, error))
    except (OSError, zipfile.BadZipFile, json.JSONDecodeError) as exc:
        errors.append(str(exc))
    if not errors:
        # Publisher trust is decided here, not in the structural checks above:
        # a package can be valid and still come from a key nobody trusts.
        try:
            metadata = load_qeapp().preview_package(
                Path(package), trusted=trusted_keys(), require_trusted=require_trusted)
            if metadata.get("publisher_signed"):
                state = "trusted" if metadata["publisher_trusted"] else "not trusted"
                name = metadata.get("publisher_name") or ""
                print("publisher: %s %s%s" % (
                    metadata["publisher_key_id"], state,
                    " (" + name + ")" if name else ""), file=sys.stderr)
        except load_qeapp().QEAPPError as exc:
            errors.append(str(exc))
    return errors

def run_container(args):
    """Write a VQEAF Container Format v1.0 file from a built/signed .qeapp.

    The v1.0 writer is opt-in on purpose: LinuxViolet's loader only learns the
    VQFA header in Phase 3, so existing packages must keep their ZIP layout
    until then. `--legacy` writes that old layout (a byte-identical copy) so a
    compatibility test always has both files side by side.
    """
    container = load_container()
    source = Path(args.package)
    kind = args.kind or container.kind_for_path(source) or "app"
    legacy = args.legacy or args.container == "legacy"
    if legacy:
        output = Path(args.output) if args.output else source.with_name(
            source.stem + "-legacy" + source.suffix)
        output.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, output)
        print("legacy: wrote %s (pre-v1.0 ZIP layout, unchanged)" % output)
        return 0
    try:
        try:
            load_qeapp().preview_package(source)
        except ValueError as exc:
            # A development package built without the SDK writer carries no
            # HMAC. Converting it is still legitimate (the trailer then holds
            # the only digest), so warn instead of refusing.
            if not str(getattr(exc, "code", "")).startswith("SIGNATURE"):
                raise
            print("warning: %s (unsigned development package; the v1.0 trailer "
                  "becomes the only archive digest)" % exc, file=sys.stderr)
        with zipfile.ZipFile(source) as archive:
            entries = {name: archive.read(name) for name in archive.namelist()}
        manifest = json.loads(entries["manifest.json"].decode("utf-8"))
    except KeyError:
        print("ERROR: package has no manifest.json", file=sys.stderr)
        return 1
    except (OSError, ValueError, zipfile.BadZipFile, json.JSONDecodeError) as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        return 1
    secret = None
    if args.sign_key:
        try:
            secret = load_publisher().read_key(args.sign_key).secret
        except (OSError, ValueError) as exc:
            print("ERROR: %s" % exc, file=sys.stderr)
            return 1
    base_bytes = None
    if args.delta_from:
        try:
            base_bytes = container_bytes(container, Path(args.delta_from), kind)
        except (OSError, ValueError, KeyError, zipfile.BadZipFile,
                json.JSONDecodeError, container.ContainerError) as exc:
            print("ERROR: --delta-from %s: %s" % (args.delta_from, exc), file=sys.stderr)
            return 1
    try:
        built_manifest, payload = container.from_zip_entries(entries, manifest, kind=kind)
        if base_bytes is None:
            data = container.build_container(kind, built_manifest, payload,
                                            trailer=not args.no_trailer,
                                            sign_secret=secret)
        else:
            target = container.build_container(kind, built_manifest, payload,
                                              trailer=not args.no_trailer)
            data = container.build_delta_container(
                kind, built_manifest, target, base_bytes,
                trailer=not args.no_trailer, sign_secret=secret)
    except container.ContainerError as exc:
        print("ERROR [%s]: %s" % (exc.code, exc.message), file=sys.stderr)
        return 1
    problems = container.validate_container(data)
    if problems:
        print("\n".join("ERROR: "+problem for problem in problems), file=sys.stderr)
        return 1
    output = Path(args.output) if args.output else source.with_name(
        source.stem + "-vqeaf1" + (PACKAGE_EXT if kind == "app" else source.suffix))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(data)
    info = container.read_container(data)
    marks = []
    if info["signature"]:
        marks.append("signed %s" % info["signature"]["fingerprint"])
    if info["delta"]:
        marks.append("delta from %s" % info["delta"]["base_sha256"][:16])
    print("vqeaf/1.0: wrote %s (%d bytes, %d entries, %s%s)" % (
        output, len(data), len(info["entries"]), info["trust"],
        ", " + ", ".join(marks) if marks else ""))
    return 0


def run_pixelfx(args):
    """Forward `qeaf pixelfx ...` to the bundled pixelfx bake tool (Node.js)."""
    try:
        compiler = load_compiler()
        pfx_root = compiler.find_pixelfx()
        script = compiler.pixelfx_bake_script()
    except (OSError, ValueError) as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        return 1
    node = shutil.which("node")
    if not node:
        print("ERROR: Node.js is required for `qeaf pixelfx bake`", file=sys.stderr)
        return 1
    return subprocess.run([node, str(script), *args], cwd=str(pfx_root)).returncode


def run_vqg(args):
    """Repackage a signed .qeapp (or .vqg) as a .vqg with identical contents.

    The ZIP entries and HMAC/Ed25519 signatures are preserved byte-for-byte;
    only the file name changes so QEAF Os accepts it. A VQFA v1.0 container
    must be converted back to a legacy ZIP first (`qeaf container --legacy`).
    """
    source = Path(args.package)
    try:
        load_qeapp().preview_package(source)
    except load_qeapp().QEAPPError as exc:
        print("ERROR [%s]: %s" % (exc.code, exc.message), file=sys.stderr)
        return 1
    output = Path(args.output) if args.output else source.with_suffix(PACKAGE_EXT)
    if output.resolve() == source.resolve():
        print("vqg: %s is already a .vqg package" % source)
        return 0
    try:
        with zipfile.ZipFile(source) as archive:
            entries = [(name, archive.read(name)) for name in archive.namelist()]
        output.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="qevqg-", dir=output.parent) as temp:
            candidate = Path(temp) / output.name
            with zipfile.ZipFile(candidate, "w", zipfile.ZIP_STORED) as archive:
                for name, data in sorted(entries, key=lambda item: item[0]):
                    archive.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), data)
            errors = validate_package(candidate)
            if errors:
                print("\n".join("ERROR: " + e for e in errors), file=sys.stderr)
                return 1
            candidate.replace(output)
    except (OSError, ValueError, zipfile.BadZipFile) as exc:
        print("ERROR: %s" % exc, file=sys.stderr)
        return 1
    print("vqg: wrote %s (%d bytes, identical signed payload)" % (output, output.stat().st_size))
    return 0


def inspect_container(path, as_json=False):
    """Report for a VQEAF Container Format v1.0 package."""
    container = load_container()
    try:
        data = path.read_bytes()
        info = container.read_container(data,
                                       expect_kind=container.kind_for_path(path))
    except OSError as exc:
        print("ERROR [PACKAGE_READ_ERROR]: %s" % exc, file=sys.stderr)
        return 1
    except container.ContainerError as exc:
        print("ERROR [%s]: %s" % (exc.code, exc.message), file=sys.stderr)
        return 1
    manifest = info["manifest"]
    trailer = info["trailer"]
    report = {
        "package": str(path),
        "container": "vqeaf/1.0",
        "kind": info["kind"],
        "spec": info["spec"],
        "id": manifest.get("id"),
        "name": manifest.get("name"),
        "version": manifest.get("version"),
        "min_runtime": manifest.get("min_runtime"),
        "entry": manifest.get("entry"),
        "trust": info["trust"],
        "signed": bool(info["flags"] & container.FLAG_SIGNED),
        "signature": info["signature"],
        "delta": info["delta"],
        "manifest_encoding": "cbor" if info["manifest_encoding"] else "json",
        "payload_offset": info["payload_offset"],
        "payload_size": info["payload_size"],
        "package_size": info["file_size"],
        "archive_sha256": trailer["archive_sha256"].hex() if trailer else None,
        "payload_crc32": "%08x" % trailer["payload_crc32"] if trailer else None,
        "entries": [{"path": entry["path"], "offset": entry["offset"],
                     "size": entry["size"], "sha256": entry["sha256"],
                     "profile": entry["profile"], "stream": entry["stream"]}
                    for entry in info["entries"]],
    }
    if as_json:
        print(json.dumps(report, indent=2, sort_keys=True))
        return 0
    print("package: %s" % report["package"])
    print("container: %s (%s manifest)" % (report["container"], report["manifest_encoding"]))
    print("kind: %s (%d)" % (report["kind"], info["type_id"]))
    print("id: %s" % report["id"])
    print("name: %s" % report["name"])
    print("version: %s" % report["version"])
    print("min_runtime: %s" % report["min_runtime"])
    print("entry: %s" % report["entry"])
    print("trust: %s%s" % (report["trust"],
                           " (SIGNED)" if report["signed"] else ""))
    if report["signature"]:
        print("signature: %s %s verified=%s" % (
            report["signature"]["scheme"], report["signature"]["path"],
            report["signature"]["verified"]))
        print("  key: %s" % report["signature"]["fingerprint"])
    if report["delta"]:
        print("delta: %s base=%s" % (report["delta"]["algorithm"],
                                     report["delta"]["base_sha256"]))
        print("  target: %d bytes sha256=%s" % (report["delta"]["target_size"],
                                                report["delta"]["target_sha256"]))
    print("payload: offset=%d size=%d" % (report["payload_offset"],
                                          report["payload_size"]))
    for entry in report["entries"]:
        print("  entry: %s (%d bytes, offset %d%s)" % (
            entry["path"], entry["size"], entry["offset"],
            ", stream" if entry["stream"] else ""))
    if report["archive_sha256"]:
        print("archive sha256: %s" % report["archive_sha256"])
        print("payload crc32: %s" % report["payload_crc32"])
    print("size: %d bytes" % report["package_size"])
    return 0


def inspect_package(package, as_json=False):
    """Print manifest + native module header without installing or executing."""
    path = Path(package)
    if is_container_package(path):
        return inspect_container(path, as_json=as_json)
    qeapp = load_qeapp()
    try:
        metadata = qeapp.preview_package(path)
    except qeapp.QEAPPError as exc:
        print(f"ERROR [{exc.code}]: {exc.message}", file=sys.stderr)
        return 1

    module_info = None
    with zipfile.ZipFile(path) as archive:
        manifest = json.loads(archive.read("manifest.json"))
        entry = manifest["entry"]
        if manifest.get("format_version") == 2 and entry.endswith(".qen"):
            data = archive.read(entry)
            qen = load_qen()
            fields = qen._HEADER.unpack_from(data, 0)
            arch_id = fields[3]
            imports, exports = qen.read_tables(data)
            module_info = {
                "magic": fields[0].rstrip(b"\0").decode("ascii", "replace"),
                "module_version": fields[1],
                "abi_version": fields[2],
                "arch_id": arch_id,
                "arch": qen.ARCH_BY_ID.get(arch_id, "unknown"),
                "arch_alias": "aarch64" if arch_id == 1 else None,
                "flags": fields[4],
                "header_size": fields[5],
                "section_count": fields[6],
                "module_size": fields[7],
                "code_size": fields[8],
                "rodata_size": fields[9],
                "data_size": fields[10],
                "bss_size": fields[11],
                "entry_offset": fields[12],
                "imports_size": fields[13],
                "exports_size": fields[14],
                "payload_hash": fields[15],
                "min_api": fields[16],
                "imports": imports,
                "exports": [{"name": name, "offset": offset}
                            for name, offset in exports],
            }

    report = {
        "package": str(path),
        "id": metadata["id"],
        "name": metadata["name"],
        "version": metadata["version"],
        "format_version": metadata["format_version"],
        "runtime": metadata["runtime"],
        "architecture": list(metadata["architecture"]),
        "entry": metadata["entry"],
        "abi_version": metadata["abi_version"],
        "package_size": metadata["package_size"],
        "package_sha256": metadata["package_sha256"],
        "signature_verified": metadata["signature_verified"],
        "signature_scheme": metadata["signature_scheme"],
        "module": module_info,
    }
    if as_json:
        print(json.dumps(report, indent=2, sort_keys=True))
        return 0

    print("package: %s" % report["package"])
    print("id: %s" % report["id"])
    print("name: %s" % report["name"])
    print("version: %s" % report["version"])
    print("architecture: %s" % ", ".join(report["architecture"]))
    print("entry: %s" % report["entry"])
    print("abi_version: %s" % report["abi_version"])
    if module_info is None:
        print("module: none (declarative .qe)")
    else:
        print("module: %s arch=%s (%d) abi=%d header=%d code=%d rodata=%d "
              "data=%d bss=%d entry=%d" % (
                  module_info["magic"], module_info["arch"],
                  module_info["arch_id"], module_info["abi_version"],
                  module_info["header_size"], module_info["code_size"],
                  module_info["rodata_size"], module_info["data_size"],
                  module_info["bss_size"], module_info["entry_offset"]))
        print("imports: %s" % (", ".join(module_info["imports"]) or "-"))
        print("exports: %s" % (", ".join(
            item["name"] for item in module_info["exports"]) or "-"))
    print("signature: verified (%s)" % report["signature_scheme"])
    print("sha256: %s" % report["package_sha256"])
    return 0

APP_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")

def compile_qe(text):
    """Syntax-check the declarative .qe entry script."""
    return load_qeapp().compile_qe(text)

def load_compiler():
    source = Path(__file__).resolve().parents[1] / "compiler" / "qecompile.py"
    spec = importlib.util.spec_from_file_location("qeaf_compiler", source)
    compiler = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(compiler)
    return compiler


@lru_cache(maxsize=1)
def load_qeapp():
    source = Path(__file__).resolve().parents[1] / "qeapp" / "package.py"
    spec = importlib.util.spec_from_file_location("qeapp_sdk", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@lru_cache(maxsize=1)
def load_container():
    """VQEAF Container Format v1.0 writer/validator (sdk/qeapp/container.py)."""
    source = Path(__file__).resolve().parents[1] / "qeapp" / "container.py"
    spec = importlib.util.spec_from_file_location("qeapp_container", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_publisher():
    """Ed25519 publisher keys (sdk/qeapp/publisher.py)."""
    source = Path(__file__).resolve().parents[1] / "qeapp" / "publisher.py"
    spec = importlib.util.spec_from_file_location("qeapp_publisher", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def container_bytes(container, path: Path, kind: str) -> bytes:
    """The v1.0 byte stream for `path`, converting a legacy ZIP in memory."""
    data = path.read_bytes()
    if data[:4] == b"VQFA":
        return data
    with zipfile.ZipFile(path) as archive:
        entries = {name: archive.read(name) for name in archive.namelist()}
    legacy_manifest = json.loads(entries["manifest.json"].decode("utf-8"))
    built_manifest, payload = container.from_zip_entries(entries, legacy_manifest, kind=kind)
    return container.build_container(kind, built_manifest, payload)


def is_container_package(package):
    """True when the path is a VQFA v1.0 container rather than a legacy ZIP."""
    try:
        with open(package, "rb") as stream:
            return stream.read(4) == b"VQFA"
    except OSError:
        return False


def load_qen():
    source = Path(__file__).resolve().parents[1] / "compiler" / "qen.py"
    spec = importlib.util.spec_from_file_location("qeaf_qen", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_qesim():
    source = Path(__file__).resolve().parents[1] / "simulator" / "qesim.py"
    spec = importlib.util.spec_from_file_location("qeaf_qesim", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


@lru_cache(maxsize=1)
def load_vqe_tool():
    """The .vqe library packer/verifier/resolver (sdk/tools/vqe.py)."""
    source = Path(__file__).resolve().parents[1] / "tools" / "vqe.py"
    spec = importlib.util.spec_from_file_location("qeaf_vqe", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def simulator_sources_present():
    """Are the C sources the host simulator is compiled from on disk?

    `qesim.CORE_SOURCES` lists the Windows simulator sources under
    `sdk/simulator/win32/`. When they are absent (installed IDE payload) a
    previously built `qeaf-sim.exe` is still used.
    """
    try:
        qesim = load_qesim()
    except (OSError, ValueError):
        return False
    return all(Path(source).is_file() for source in qesim.CORE_SOURCES)


def load_device_rules():
    """Device-side package rules live with the package reader."""
    source = Path(__file__).resolve().parents[1] / "qeapp" / "device.py"
    spec = importlib.util.spec_from_file_location("qeaf_device", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def load_publisher():
    """Publisher signing lives with the package reader, not in the CLI."""
    source = Path(__file__).resolve().parents[1] / "qeapp" / "publisher.py"
    spec = importlib.util.spec_from_file_location("qeaf_publisher", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def trusted_keys():
    """Trust list for this machine (empty when the store is absent)."""
    try:
        return load_publisher().TrustStore().trusted()
    except (OSError, ValueError):
        return {}


def run_publisher(action, path=None, name=None, out=None):
    publisher = load_publisher()
    if action == "init":
        key = publisher.generate_key(name or "")
        target = Path(out) if out else Path.cwd()
        key_file = key.write(target / "publisher.key", name=name or "")
        public_file = target / "publisher.pub"
        public_file.write_text(json.dumps(key.public_json(), indent=2) + "\n",
                               encoding="utf-8")
        print("private key:", key_file)
        print("public key: ", public_file)
        print("publisher :", key.key_id)
        print("Keep the private key off shared machines and out of version control.")
        return 0
    if action == "show":
        if path is None:
            print("ERROR: publisher show needs a key file", file=sys.stderr)
            return 1
        public, label = publisher.read_public_key(path)
        print(json.dumps({"key_id": publisher.key_id(public),
                          "fingerprint": publisher.fingerprint(public),
                          "name": label,
                          "trusted": publisher.fingerprint(public) in trusted_keys()},
                         indent=2, sort_keys=True))
        return 0
    print("ERROR: unknown publisher action", file=sys.stderr)
    return 1


def run_trust(action, path=None):
    publisher = load_publisher()
    store = publisher.TrustStore()
    if action == "list":
        entries = store.load()
        if not entries:
            print("no trusted publishers (store: %s)" % store.path)
            return 0
        for fingerprint, record in sorted(entries.items()):
            print("%s  %-24s %s" % (record.get("key_id", fingerprint[:16]),
                                     record.get("name", ""), fingerprint))
        return 0
    if action in ("add", "remove"):
        if path is None:
            print("ERROR: trust %s needs a key file or fingerprint" % action,
                  file=sys.stderr)
            return 1
        if action == "remove":
            if not store.remove(path):
                print("ERROR: no trusted publisher matches %s" % path, file=sys.stderr)
                return 1
            print("removed", path)
            return 0
        target = Path(path)
        try:
            if target.is_file() and zipfile.is_zipfile(target):
                with zipfile.ZipFile(target) as archive:
                    if "PUBLISHER.SIG" not in archive.namelist():
                        print("ERROR: package has no PUBLISHER.SIG", file=sys.stderr)
                        return 1
                    record = publisher.read_publisher_entry(
                        archive.read("PUBLISHER.SIG"))
                public, label = record["public_key"], record.get("name", "")
            else:
                public, label = publisher.read_public_key(target)
        except (OSError, ValueError) as exc:
            print("ERROR:", exc, file=sys.stderr)
            return 1
        saved = store.add(public, label)
        print("trusted %s (%s)" % (saved["key_id"], saved["name"]))
        return 0
    print("ERROR: unknown trust action", file=sys.stderr)
    return 1


def load_scanout():
    source = Path(__file__).resolve().parents[1] / "simulator" / "scanout.py"
    spec = importlib.util.spec_from_file_location("qeaf_scanout", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def device_listing(exe):
    """Profiles the simulator knows about, as printed by `--list-devices`."""
    proc = subprocess.run([str(exe), "--list-devices"], capture_output=True,
                          text=True, encoding="utf-8", errors="replace")
    return proc.stdout or ""


def run_simulate(package, device=None, panel_fb=None, list_devices=False,
                 screenshot=None, ui=False):
    outdir = Path(__file__).resolve().parents[2] / "build" / "qeapp-simulator"
    exe = outdir / "qeaf-sim.exe"
    if screenshot is not None and Path(screenshot).suffix.lower() not in (".png", ".bmp", ".dib"):
        print("ERROR: --screenshot must end with .png or .bmp", file=sys.stderr)
        return 1
    if simulator_sources_present():
        try:
            exe = load_qesim().build_simulator(outdir)
        except (OSError, ValueError) as exc:
            print("ERROR:", exc, file=sys.stderr)
            return 1
    elif not exe.is_file():
        print("ERROR: the host simulator cannot be built: its C sources "
              "(sdk/simulator/win32/**) are not present, and there is no "
              "prebuilt %s to fall back to." % exe, file=sys.stderr)
        return 1
    else:
        # Deliberately quiet on stdout: `simulate` output is parsed by scripts.
        print("simulate: C sources absent, using prebuilt %s" % exe.name,
              file=sys.stderr)
    sim_abi = 9
    args = [str(exe)]
    if list_devices:
        args.append("--list-devices")
        return subprocess.run(args).returncode
    if package is None or not package.is_file():
        print("ERROR: package not found", file=sys.stderr)
        return 1
    try:
        with zipfile.ZipFile(package) as archive:
            package_abi = int(json.loads(archive.read("manifest.json")).get("abi_version") or 0)
    except (OSError, ValueError, KeyError, zipfile.BadZipFile):
        package_abi = 0
    if package_abi > sim_abi:
        print("ERROR: the bundled qeaf-sim.exe implements ABI v%d only; "
              "ABI v%d packages must run on LinuxViolet qeaf-run-host or the "
              "device. Use 'qeaf validate' here." % (sim_abi, package_abi),
              file=sys.stderr)
        return 1
    args.append(str(package))
    # The simulator only writes the panel scanout when `--device` is given: it
    # answered `--panel-fb` alone with an empty run, so pick the profile here
    # instead of letting a screenshot silently come out blank.
    scanout = load_scanout() if (screenshot is not None or panel_fb) else None
    if scanout is not None and device is None:
        panels = scanout.parse_device_panels(device_listing(exe))
        if not panels:
            print("ERROR: the simulator reported no device profiles", file=sys.stderr)
            return 1
        device = next(iter(panels))
    if device:
        args.extend(["--device", device])
    if ui:
        args.append("--ui")
    # A screenshot needs the scanout on disk first; keep it out of the project
    # and remove it once the image is written. The path must not exist yet: the
    # simulator creates the scanout exclusively and leaves an existing file
    # untouched (a NamedTemporaryFile gave a 0-byte image silently).
    temporary = None
    if screenshot is not None and panel_fb is None:
        temporary = Path(tempfile.mkdtemp(prefix="qeaf-scanout-"))
        panel_fb = temporary / "panel.raw"
    if panel_fb:
        args.extend(["--panel-fb", str(panel_fb)])
    code = subprocess.run(args).returncode
    if temporary is not None:
        try:
            if code == 0:
                width, height = scanout.panel_size(device, device_listing(exe))
                scanout.save_screenshot(screenshot, width, height,
                                        Path(panel_fb).read_bytes())
                print("screenshot: %s %dx%d" % (screenshot, width, height))
        except (OSError, ValueError, subprocess.SubprocessError) as exc:
            print("ERROR:", exc, file=sys.stderr)
            return 1
        finally:
            shutil.rmtree(temporary, ignore_errors=True)
    return code


def load_toolchain():
    source = Path(__file__).resolve().parents[1] / "compiler" / "toolchain.py"
    spec = importlib.util.spec_from_file_location("qeaf_toolchain", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run_toolchain(action):
    toolchain = load_toolchain()
    if action == "install":
        try:
            exe = toolchain.ensure_zig()
        except (OSError, ValueError) as exc:
            print("ERROR:", exc, file=sys.stderr)
            return 1
        print("Zig", toolchain.version_of(exe) or "?", "->", exe)
        return 0
    exe = toolchain.find_zig(required=False)
    if action == "path":
        # Machine-readable: scripts stage the toolchain from this one line.
        if exe is None:
            print("ERROR: zig toolchain not installed; run `qeaf toolchain install`",
                  file=sys.stderr)
            return 1
        print(exe)
        return 0
    if exe is None:
        print("Zig: not installed (run `qeaf toolchain install`)")
        print("Would fetch: %s" % toolchain.ZIG_BASE_URL)
        for candidate in toolchain.candidates():
            print("  looked in:", candidate)
        return 1
    print("Zig:", toolchain.version_of(exe) or "unknown version")
    print("Path:", exe)
    cached = toolchain.cached_zig()
    print("Cache:", cached.parent.parent)
    if exe != str(cached) and Path(exe) != cached:
        print("Note: this is not the SDK-managed copy in the cache")
    return 0


def load_net():
    """Load the host networking/service stack from the SDK tree.

    ``sdk/net`` is a package, so unlike the single-file SDK modules it is
    imported normally after putting the SDK root on ``sys.path``. The frozen
    Python host loads this file through ``runpy``, which means PyInstaller
    cannot see the package's own imports; ``ssl``, ``socket`` and
    ``http.client`` are therefore listed by hand in
    ``packaging/windows/vxpe_python_dispatcher.py``.
    """
    root = Path(__file__).resolve().parents[1]
    if str(root) not in sys.path:
        sys.path.insert(0, str(root))
    import net  # noqa: PLC0415 - deliberately late, see docstring
    return net


def run_net(args):
    try:
        net = load_net()
    except ImportError as exc:
        print("ERROR: networking stack unavailable:", exc, file=sys.stderr)
        return 1

    if args.action == "services":
        registry = net.default_registry(content_root=args.content_root)
        for info in registry.report():
            state = "available" if info.available else "unavailable"
            print(f"{info.name:<13} v{info.version}  {state:<12} {info.detail}".rstrip())
        return 0

    if args.action == "status":
        registry = net.default_registry(content_root=args.content_root)
        status = registry.require("connectivity").status(refresh=True)
        print("Online:", "yes" if status["online"] else "no")
        print("Probes:", ", ".join(status["probes"]))
        window = registry.require("window").metrics()
        print(f"Canvas: {window['width']}x{window['height']} "
              f"({window['dp_width']}x{window['dp_height']} dp, {window['orientation']})")
        return 0 if status["online"] else 1

    headers = {}
    for item in args.header or []:
        key, sep, value = item.partition(":")
        if not sep or not key.strip():
            print(f"ERROR: --header expects 'Name: value', got {item!r}", file=sys.stderr)
            return 2
        headers[key.strip()] = value.strip()

    client = net.HttpClient(
        timeout=args.timeout,
        retries=args.retries,
        max_bytes=args.max_bytes,
        verify_tls=not args.insecure,
    )
    try:
        response = client.request(args.method.upper(), args.url,
                                  headers=headers, data=args.data)
    except net.NetError as exc:
        print("ERROR:", exc, file=sys.stderr)
        return 1

    if args.action == "json":
        if not response.ok:
            print(f"ERROR: HTTP {response.status} {response.reason}".rstrip(), file=sys.stderr)
            return 1
        try:
            payload = response.json()
        except ValueError as exc:
            print("ERROR: response is not valid JSON:", exc, file=sys.stderr)
            return 1
        print(json.dumps(payload, indent=2, ensure_ascii=False))
        return 0

    if args.output:
        target = Path(args.output)
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(response.body)
        print(f"HTTP {response.status} · {len(response.body)} bytes · "
              f"{response.elapsed_ms} ms → {target}", file=sys.stderr)
    else:
        sys.stdout.write(response.text())
        print(f"HTTP {response.status} · {len(response.body)} bytes · "
              f"{response.elapsed_ms} ms", file=sys.stderr)
    return 0 if response.ok else 1


def main():
    # `qeaf vqe ...` forwards everything after the command to sdk/tools/vqe.py
    # untouched (argparse would steal --help and options before REMAINDER).
    argv = sys.argv[1:]
    if argv and argv[0] == "vqe":
        try:
            return load_vqe_tool().main(argv[1:])
        except SystemExit as exc:
            return exc.code if isinstance(exc.code, int) else 1
    # `qeaf pixelfx ...` forwards to the bundled libs/vqeaf-pixelfx bake tool.
    if argv and argv[0] == "pixelfx":
        return run_pixelfx(argv[1:])
    parser = argparse.ArgumentParser(prog="qeaf", description="VQEAF OS native QEAPP SDK")
    sub = parser.add_subparsers(dest="command", required=True)
    create = sub.add_parser("create"); create.add_argument("name")
    create.add_argument("--id", help="Reverse-domain application identifier")
    create.add_argument("--package-name", help="Output basename without .vqg extension")
    native_group = create.add_mutually_exclusive_group()
    native_group.add_argument("--native", action="store_true",
                              help="Scaffold a native C QEAPP project (default)")
    native_group.add_argument("--rust", action="store_true",
                              help="Scaffold a freestanding Rust QEAPP project")
    native_group.add_argument("--vqgraphies", action="store_true",
                              help="Scaffold a native VQGraphies (VQEABI) project "
                                   "on ABI v9; implies --native and links the "
                                   "bundled libs/vqgraphies library")
    native_group.add_argument("--script", action="store_true",
                              help="Scaffold a legacy format_version 1 declarative "
                                   ".qe script project (builds .qeapp, NOT the "
                                   "format_version 2 .vqg installed by QEAF OS)")
    create.add_argument("--arch", choices=("arm64", "aarch64", "x86_64"), default="arm64",
                        help="Native architecture (default: arm64 for the NovaLinux "
                             "violet device; use x86_64 for the bundled qeaf-sim "
                             "host simulator, which cannot execute arm64 modules)")
    validate = sub.add_parser("validate"); validate.add_argument("package")
    validate.add_argument("--require-trusted", action="store_true",
                          help="Fail unless a trusted publisher signed the package")
    validate.add_argument("--device", nargs="?", const="violet", default=None,
                          help="Also check the NovaLinux device rules (default: violet)")
    validate.add_argument("--allow-trailerless", action="store_true",
                          help="Accept a v1.0 container without the integrity trailer")
    container_cmd = sub.add_parser(
        "container", help="Write a VQEAF Container Format v1.0 file from a .vqg/.qeapp")
    container_cmd.add_argument("package")
    container_cmd.add_argument("--output", help="Output path (default: <name>-vqeaf1<ext>)")
    container_cmd.add_argument("--container", choices=("v1", "legacy"), default="v1",
                               help="v1 writes the VQFA layout; legacy keeps the old ZIP")
    container_cmd.add_argument("--legacy", action="store_true",
                               help="Alias for --container legacy (pre-v1.0 layout)")
    container_cmd.add_argument("--kind", choices=("app", "asset", "module"),
                               help="Container kind (default: from the file extension)")
    container_cmd.add_argument("--no-trailer", action="store_true",
                               help="Omit the trailer (legacy trust level)")
    container_cmd.add_argument("--sign-key", metavar="PATH",
                               help="Sign the container with this Ed25519 publisher key")
    container_cmd.add_argument("--delta-from", metavar="BASE",
                               help="Write a delta container that patches BASE into this package")
    inspect = sub.add_parser("inspect", help="Print a package manifest and .qen module header")
    inspect.add_argument("package")
    inspect.add_argument("--json", action="store_true", help="Machine-readable output")
    preview = sub.add_parser("preview", help="Inspect a signed package without installing or executing it")
    preview.add_argument("package")
    preview.add_argument("--require-trusted", action="store_true",
                         help="Fail unless a trusted publisher signed the package")
    for command in ("build", "package"):
        build = sub.add_parser(command)
        build.add_argument("project", nargs="?", default=".")
        build.add_argument("--config", choices=("release", "debug", "all"), default="release")
        build.add_argument("--target", choices=("arm64", "aarch64", "x86_64"),
                           help="Override the native architecture for this build "
                                "(aarch64 is an alias for arm64; the packaged manifest "
                                "is rewritten for the chosen target)")
        build.add_argument("--stored", action="store_true",
                           help="Use ZIP_STORED entries (always enabled)")
        build.add_argument("-o", "--output", default=None, metavar="PATH",
                           help="Write the signed package to this exact path "
                                "(requires a single --config; default: "
                                "build/releases/<package>.vqg)")
        build.add_argument("--protect", dest="protect", action="store_true", default=None,
                           help="Anti-reverse-engineering: encrypt .qen code/rodata/data "
                                "inside a standard QEN1 module that decrypts in RAM on start "
                                "(no OS reflash needed; also settable via packaging/package.json "
                                '"protect": true or VQEAF_PROTECT=1)')
        build.add_argument("--no-protect", dest="protect", action="store_false",
                           help="Disable .qen sealing even if package.json enables it")
    vqg = sub.add_parser("vqg", help="Convert a legacy signed .qeapp package into a .vqg package")
    vqg.add_argument("package")
    vqg.add_argument("--output", help="Output path (default: <name>.vqg beside the input)")
    sign = sub.add_parser("sign"); sign.add_argument("package")
    sign.add_argument("--key", help="Publisher private key file; adds PUBLISHER.SIG")
    publisher = sub.add_parser("publisher", help="Create or inspect a publisher key")
    publisher.add_argument("action", choices=("init", "show"))
    publisher.add_argument("key_file", nargs="?")
    publisher.add_argument("--name", help="Publisher name stored with the key")
    publisher.add_argument("--out", help="Directory for publisher.key/publisher.pub")
    trust = sub.add_parser("trust", help="Manage trusted publisher keys")
    trust.add_argument("action", choices=("list", "add", "remove"))
    trust.add_argument("target", nargs="?", help="Key file, package, or key id")
    simulate = sub.add_parser("simulate")
    simulate.add_argument("package", nargs="?")
    simulate.add_argument("--device", help="Device VM profile, e.g. violet")
    simulate.add_argument("--panel-fb", help="Write the scaled device scanout .raw")
    simulate.add_argument("--screenshot", help="Write the device panel as .png or .bmp")
    simulate.add_argument("--ui", action="store_true",
                          help="Open the simulator window instead of running headless")
    simulate.add_argument("--list-devices", action="store_true",
                          help="List available device VM profiles")
    sub.add_parser("doctor")
    toolchain = sub.add_parser("toolchain", help="Inspect or install the Zig native toolchain")
    toolchain.add_argument("action", choices=("status", "install", "path"), nargs="?",
                           default="status")
    net = sub.add_parser("net", help="HTTP/HTTPS client and host framework services")
    net_sub = net.add_subparsers(dest="action", required=True)
    for action_name in ("status", "services"):
        action_parser = net_sub.add_parser(action_name)
        action_parser.add_argument("--content-root", default=None,
                                   help="Override the content store directory")
    for action_name in ("fetch", "json"):
        fetch = net_sub.add_parser(action_name)
        fetch.add_argument("url")
        fetch.add_argument("--method", default="GET")
        fetch.add_argument("--header", action="append", metavar="NAME:VALUE",
                           help="Extra request header; repeatable")
        fetch.add_argument("--data", default=None, help="Raw request body")
        fetch.add_argument("--timeout", type=float, default=15.0)
        fetch.add_argument("--retries", type=int, default=2)
        fetch.add_argument("--max-bytes", type=int, default=8 * 1024 * 1024)
        fetch.add_argument("--insecure", action="store_true",
                           help="Skip TLS verification (testing only)")
        if action_name == "fetch":
            fetch.add_argument("--output", default=None,
                               help="Write the body to this file instead of stdout")
    vqe_parser = sub.add_parser("vqe", add_help=False,
                                help=".vqe library packages: pack, list, verify, extract, resolve "
                                     "(pass --help after 'vqe' for the subcommands)")
    vqe_parser.add_argument("vqe_args", nargs=argparse.REMAINDER,
                            help="Arguments for sdk/tools/vqe.py (see 'qeaf vqe --help')")
    sub.add_parser("version")
    args = parser.parse_args()
    if args.command == "version":
        print("VQEAF SDK 0.1.0"); return 0
    if args.command == "vqe":
        try:
            return load_vqe_tool().main(args.vqe_args)
        except SystemExit as exc:
            return exc.code if isinstance(exc.code, int) else 1
    if args.command == "net":
        return run_net(args)
    if args.command == "toolchain":
        return run_toolchain(args.action)
    if args.command == "doctor":
        print("Python:", sys.version.split()[0])
        print("VQG package: signed QEAPP format v2 (QEAF Os installs/runs .vqg only)")
        print("QEAPP format: v1 declarative, v2 native")
        print("Package signatures: HMAC-SHA256 development key (not publisher authentication)")
        print("Native module execution: host simulator (x86_64) via 'qeaf simulate'; Violet device runtime")
        try:
            vqg = load_compiler().load_vqg()
            root = vqg.find_vqgraphies()
            print("VQGraphies: %s at %s (VQEABI, ABI v6..v9)" %
                  (vqg.version_string(root), root))
        except ValueError as exc:
            print("VQGraphies: unavailable (%s)" % exc)
        try:
            pfx = load_compiler().find_pixelfx()
            print("PixelFX: %s (bake: %s, node: %s)" %
                  (pfx, load_compiler().pixelfx_bake_script().name,
                   shutil.which("node") or "missing"))
        except ValueError as exc:
            print("PixelFX: unavailable (%s)" % exc)
        tools = load_toolchain()
        zig = tools.find_zig(required=False)
        if zig is None:
            print("Zig: missing (run `qeaf toolchain install`)")
        else:
            print("Zig:", tools.version_of(zig) or "unknown version", "at", zig)
        rust = load_compiler().load_qenrust()
        try:
            rustc = rust.find_rustc()
        except ValueError as exc:
            print("Rust: unavailable (%s)" % exc)
        else:
            print("Rust compiler:", rustc)
            for arch in ("arm64", "x86_64"):
                target = rust.rust_target(arch)
                state = "installed" if rust.target_installed(rustc, target) else "missing"
                print("Rust target %s: %s" % (target, state))
        return 0
    if args.command == "create":
        project = Path(args.name).absolute()
        create_arch = "arm64" if args.arch == "aarch64" else args.arch
        name = project.name
        slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
        is_native = args.native or args.rust or args.vqgraphies or not args.script
        template_name = ("hello-qeapp-vqgraphies" if args.vqgraphies else
                         "hello-qeapp-rust" if args.rust else
                         "hello-qeapp-native" if is_native else "hello-qeapp")
        template = Path(__file__).resolve().parents[1] / "templates" / template_name
        try:
            compiler = load_compiler()
            template_packaging = json.loads(
                (template / "packaging" / "package.json").read_text(encoding="utf-8"))
            packaging = {"format": "qeapp-packaging", "format_version": 1,
                         "name": args.package_name if args.package_name is not None else slug}
            for key, value in template_packaging.items():
                if key not in ("format", "format_version", "name"):
                    packaging[key] = value
            compiler.validate_packaging(packaging)
            manifest = json.loads((template / "manifest.json").read_text(encoding="utf-8"))
            manifest.update({"id": args.id if args.id is not None else "org.example." + slug,
                             "name": name})
            if is_native:
                manifest.update({"entry": "native/%s/app.qen" % create_arch,
                                 "architecture": [create_arch]})
            errors = validate_manifest(manifest)
            if errors:
                raise ValueError("\n".join(errors))
            identifier = re.sub(r"[^A-Za-z0-9_]", "", name)
            if not identifier or identifier[0].isdigit():
                identifier = "App" + identifier
            script = f"app {identifier}\nprint {json.dumps('Hello from ' + name, ensure_ascii=False)}\n"
            shutil.copytree(template, project,
                            ignore=shutil.ignore_patterns("build", "__pycache__"))
            (project / "manifest.json").write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
            (project / "packaging" / "package.json").write_text(json.dumps(packaging, indent=2) + "\n", encoding="utf-8")
            if is_native:
                module = project / manifest["entry"]
                module.parent.mkdir(parents=True, exist_ok=True)
                module.write_bytes(load_qen().build_stub(
                    create_arch, abi_version=manifest["abi_version"]))
                stale = project / "src" / "main.qe"
                if stale.is_file():
                    stale.unlink()
                if args.rust:
                    sdk_root = Path(__file__).resolve().parents[1] / "rust"
                    shutil.copytree(sdk_root, project / "sdk" / "rust",
                                    ignore=shutil.ignore_patterns("target", "__pycache__"))
                    cargo = project / "Cargo.toml"
                    cargo.write_text(cargo.read_text(encoding="utf-8").replace(
                        'path = "../../rust"', 'path = "sdk/rust"'), encoding="utf-8")
            else:
                (project / manifest["entry"]).write_text(script, encoding="utf-8")
            for folder in ("releases", "debug"):
                (project / "build" / folder).mkdir(parents=True)
        except (OSError, ValueError) as exc:
            print("ERROR:", exc, file=sys.stderr)
            return 1
        kind = ("VQGraphies native QEAPP" if args.vqgraphies else
                "Rust native QEAPP" if args.rust else
                "C native QEAPP" if is_native else "legacy declarative QEAPP (.qe)")
        print("Created", project, "from the", kind, "template")
        if is_native:
            rel_pkg = "build/releases/%s.vqg" % packaging["name"]
            print("Build .vqg:  qeaf build \"%s\" --config release" % project)
            print("Output:      %s" % (project / rel_pkg))
            print("Verify:      qeaf validate \"%s\" --device violet" % (project / rel_pkg))
        else:
            print("Note: format_version 1 script projects build <name>.qeapp for "
                  "legacy tooling; QEAF OS (nova-package) installs format_version 2 "
                  "native .vqg packages (create without --script, or --rust).")
        return 0
    if args.command == "preview":
        try:
            metadata = load_qeapp().preview_package(
                Path(args.package), trusted=trusted_keys(),
                require_trusted=getattr(args, "require_trusted", False))
        except load_qeapp().QEAPPError as exc:
            print(f"ERROR [{exc.code}]: {exc.message}", file=sys.stderr)
            return 1
        print(json.dumps(metadata, indent=2, sort_keys=True, ensure_ascii=False))
        return 0
    if args.command == "sign":
        return sign_package(Path(args.package), key_path=args.key)
    if args.command == "publisher":
        return run_publisher(args.action, path=args.key_file, name=args.name,
                             out=args.out)
    if args.command == "trust":
        return run_trust(args.action, path=args.target)
    if args.command == "simulate":
        return run_simulate(Path(args.package) if args.package else None,
                            device=args.device, panel_fb=args.panel_fb,
                            list_devices=args.list_devices,
                            screenshot=args.screenshot, ui=args.ui)
    if args.command == "inspect":
        return inspect_package(args.package, as_json=args.json)
    if args.command == "container":
        return run_container(args)
    if args.command == "vqg":
        return run_vqg(args)
    if args.command == "validate":
        container_package = is_container_package(Path(args.package))
        errors = validate_package(Path(args.package),
                                  require_trusted=args.require_trusted,
                                  allow_trailerless=args.allow_trailerless)
        if errors:
            print("\n".join("ERROR: "+e for e in errors)); return 1
        print("VQEAF container valid" if container_package else "VQG/QEAPP package valid")
        if args.device:
            if container_package:
                # The device rules describe the ZIP layout qeaf-install reads
                # today; the v1.0 loader arrives with Phase 3.
                print("device: rules cover the legacy ZIP layout, skipped for v1.0")
            else:
                device_errors = load_device_rules().check_package(Path(args.package))
                if device_errors:
                    print("\n".join("ERROR: "+e for e in device_errors)); return 1
                print("device: installable on %s" % args.device)
        return 0
    compiler_args = ["--project", args.project, "--config", args.config,
                     "--sdk", str(Path(__file__).resolve())]
    if getattr(args, "target", None):
        compiler_args += ["--target", args.target]
    if getattr(args, "output", None):
        compiler_args += ["--output", args.output]
    if getattr(args, "protect", None) is not None:
        compiler_args.append("--protect" if args.protect else "--no-protect")
    return load_compiler().main(compiler_args)

DEV_KEY = load_qeapp().DEV_KEY
SIG_HEADER = load_qeapp().SIG_HEADER

def package_signature(entries):
    """HMAC over every ZIP entry except SIGNATURE, in name order."""
    return load_qeapp().package_signature(entries)

def sign_package(path, key_path=None):
    with zipfile.ZipFile(path) as archive:
        entries = [(name, archive.read(name)) for name in archive.namelist()]
    publisher_key = None
    if key_path:
        publisher = load_publisher()
        publisher_key = publisher.read_key(key_path)
        entries = [(name, data) for name, data in entries
                   if name not in ("PUBLISHER.SIG", "SIGNATURE")]
        entries.append(("PUBLISHER.SIG",
                        publisher.make_publisher_entry(entries, publisher_key)))
    signature = package_signature(entries)
    payload = [(name, data) for name, data in entries if name != "SIGNATURE"]
    payload.append(("SIGNATURE", signature.encode("ascii")))
    with zipfile.ZipFile(path, "w", zipfile.ZIP_STORED) as archive:
        for name, data in sorted(payload, key=lambda item: item[0]):
            archive.writestr(name, data)
    print("Signed", path)
    print("SIGNATURE", signature)
    if publisher_key is not None:
        print("PUBLISHER", publisher_key.key_id)
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
