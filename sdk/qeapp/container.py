"""VQEAF Container Format v1.0: writer, reader and validator.

One container covers `.qeapp` (app), `.vqea` (assets) and `.vqe` (module):
a fixed 64-byte little-endian header, a JSON or CBOR manifest, a payload and an
optional fixed 64-byte trailer. The C layout the device loader uses is
`framework/application_api/qeaf_container.h` (mirrored on LinuxViolet at
`tools/qeaf/include/`), and the Rust validator is `crates/qeaf-format`.

    from sdk.qeapp import container
    manifest = container.build_manifest(
        kind="app", app_id="org.example.demo", name="Demo", version="1.0.0",
        min_runtime="0.3.0", entry="native/arm64/app.qen",
        target=container.target_block(arch="aarch64"))
    data = container.build_container("app", manifest,
                                     {"native/arm64/app.qen": module_bytes})

Output is deterministic: sorted-key manifests, a fixed payload alignment and no
timestamps, so the same inputs always produce the same bytes and hash. Reading
is strict and mirrors the Rust validator's error codes (`E_HEADER`,
`E_MANIFEST`, `E_LAYOUT`, `E_ENTRY`, `E_TRAILER`, `E_INTEGRITY`,
`E_UNSUPPORTED`, `E_TYPE`, `E_FORMAT_MAJOR`, `E_SPEC_MAJOR`,
`E_LEGACY_UNVERIFIED`).

The legacy ZIP layouts written before v1.0 stay readable by `qeaf validate`;
`--legacy` on the CLI keeps producing them until the device loader learns the
new header (Phase 3 of docs/VQEAF_CONTAINER_FORMAT.md).
"""
from __future__ import annotations

import hashlib
import json
import struct
import zlib
from pathlib import Path

MAGIC = b"VQFA"
TRAILER_MAGIC = b"VQFT"
HEADER_SIZE = 64
TRAILER_SIZE = 64
FORMAT_MAJOR = 1
FORMAT_MINOR = 0
TRAILER_VERSION = 1
SPEC = "vqeaf/1.0"
SPEC_MAJOR = 1
MAX_MANIFEST = 1024 * 1024
MAX_MANIFEST_DEPTH = 32
ALIGN_STREAM = 64
ALIGN_MMAP = 4096
SHA256_SIZE = 32

ENCODING_JSON = 0
ENCODING_CBOR = 1

TYPE_APP = 1
TYPE_ASSET = 2
TYPE_MODULE = 3
TYPE_BY_KIND = {"app": TYPE_APP, "asset": TYPE_ASSET, "module": TYPE_MODULE}
KIND_BY_TYPE = {value: key for key, value in TYPE_BY_KIND.items()}
EXTENSION_BY_KIND = {"app": ".vqg", "asset": ".vqea", "module": ".vqe"}
# Older SDK/OS packages still carry the .qeapp extension for kind=app.
LEGACY_EXTENSION_BY_KIND = {"app": ".qeapp", **EXTENSION_BY_KIND}

FLAG_HAS_TRAILER = 1 << 0
FLAG_SIGNED = 1 << 1
FLAG_DELTA = 1 << 2
FLAG_STREAM_VERIFIED = 1 << 3
FLAG_KNOWN_MASK = 0x0F

REQUIRED_MANIFEST_KEYS = ("spec", "kind", "id", "name", "version",
                          "min_runtime", "target", "entry", "entries")

# Where an Ed25519 signature lives inside the payload (spec 6). Its 64 bytes are
# zeroed when the archive digest is computed, because a signature cannot cover
# itself; the writer fills the slot after signing and the digest stays valid.
SIGNATURE_ENTRY = "signature/ed25519.sig"
SIGNATURE_SCHEME = "ed25519"

# Delta patch (spec 6): a payload that rebuilds another package from a base.
DELTA_ALGORITHM = "copy-range/1"
DELTA_ENTRY = "delta/patch.bin"
PATCH_MAGIC = b"VQDP"
PATCH_VERSION = 1
PATCH_HEADER_SIZE = 20
PATCH_OP_SIZE = 17


def _publisher():
    """The Ed25519 implementation already used for PUBLISHER.SIG."""
    import importlib.util
    source = Path(__file__).resolve().parent / "publisher.py"
    spec = importlib.util.spec_from_file_location("qeapp_publisher", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def signature_public_key(manifest: dict) -> bytes | None:
    """The public key a manifest's signature block names, if any."""
    block = manifest.get("signature")
    if not isinstance(block, dict) or block.get("scheme") != SIGNATURE_SCHEME:
        return None
    hex_key = block.get("public_key")
    if not isinstance(hex_key, str) or len(hex_key) != 64:
        return None
    try:
        return bytes.fromhex(hex_key)
    except ValueError:
        return None


def signature_path(manifest: dict) -> str:
    block = manifest.get("signature")
    if isinstance(block, dict) and isinstance(block.get("path"), str):
        return block["path"]
    return SIGNATURE_ENTRY


class ContainerError(ValueError):
    """A container problem carrying the spec's stable error code."""

    def __init__(self, code: str, message: str) -> None:
        super().__init__("%s: %s" % (code, message))
        self.code = code
        self.message = message


# ----------------------------------------------------------------- helpers ---


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def safe_entry_path(path: str) -> bool:
    """A relative POSIX path with no `..`, drive prefix or control character."""
    if not path or "\x00" in path:
        return False
    if path.startswith(("/", "\\")) or "\\" in path:
        return False
    if len(path) > 1 and path[1] == ":":
        return False
    if any(ord(char) < 0x20 for char in path):
        return False
    return all(part not in ("", ".", "..") for part in path.split("/"))


def dumps_manifest(manifest: dict) -> bytes:
    return (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode("utf-8")


def cbor_encode(value) -> bytes:
    """Definite-length CBOR for the manifest subset (maps, arrays, text, ints).

    Key order follows the dict, so a caller that builds the manifest in a fixed
    order gets byte-identical output every time.
    """
    def head(major: int, argument: int) -> bytes:
        if argument < 24:
            return bytes([(major << 5) | argument])
        if argument < 0x100:
            return bytes([(major << 5) | 24, argument])
        if argument < 0x10000:
            return bytes([(major << 5) | 25]) + struct.pack(">H", argument)
        if argument < 0x100000000:
            return bytes([(major << 5) | 26]) + struct.pack(">I", argument)
        return bytes([(major << 5) | 27]) + struct.pack(">Q", argument)

    if value is None:
        return b"\xf6"
    if value is True:
        return b"\xf5"
    if value is False:
        return b"\xf4"
    if isinstance(value, int):
        return head(0, value) if value >= 0 else head(1, -1 - value)
    if isinstance(value, str):
        raw = value.encode("utf-8")
        return head(3, len(raw)) + raw
    if isinstance(value, (list, tuple)):
        return head(4, len(value)) + b"".join(cbor_encode(item) for item in value)
    if isinstance(value, dict):
        out = [head(5, len(value))]
        for key, item in value.items():
            out.append(cbor_encode(key))
            out.append(cbor_encode(item))
        return b"".join(out)
    raise ContainerError("E_MANIFEST", "cannot encode %r to CBOR" % (type(value).__name__,))


def encode_manifest(manifest: dict, encoding: int) -> bytes:
    if encoding == ENCODING_CBOR:
        return cbor_encode(manifest)
    if encoding == ENCODING_JSON:
        return dumps_manifest(manifest)
    raise ContainerError("E_UNSUPPORTED", "unknown manifest_encoding %d" % encoding)


def is_container(data: bytes) -> bool:
    return len(data) >= len(MAGIC) and data[:len(MAGIC)] == MAGIC


def kind_for_path(path: Path | str) -> str | None:
    """The `type_id` a file name promises, or None for an unknown suffix."""
    suffix = Path(path).suffix.lower()
    for kind, extension in LEGACY_EXTENSION_BY_KIND.items():
        if suffix == extension:
            return kind
    return None


# ------------------------------------------------------------ manifest build ---


def target_block(*, arch: str = "aarch64", endian: str = "le",
                 pointer_bits: int = 64, simd=(), gpu_backends=("none",),
                 pixel_formats=("xrgb8888",), max_texture_dim: int = 4096,
                 min_vram_kb: int = 0, min_ram_kb: int = 65536,
                 stream_verify: bool = True, filesystem: bool = True,
                 network: bool = False) -> dict:
    """The `target` object describing the hardware a package needs (§7.2)."""
    return {
        "cpu": {"arch": arch, "endian": endian, "pointer_bits": pointer_bits,
                "simd": list(simd)},
        "gpu": {"backends": list(gpu_backends),
                "pixel_formats": list(pixel_formats),
                "max_texture_dim": max_texture_dim, "min_vram_kb": min_vram_kb},
        "memory": {"min_ram_kb": min_ram_kb, "stream_verify": stream_verify},
        "io": {"filesystem": filesystem, "network": network},
    }


def variant(*, kind: str, path: str, priority: int = 50, variant_id: str = "",
            arch: str = "", gpu=(), simd=()) -> dict:
    """One selectable payload inside `variants` (§7.3)."""
    entry = {"id": variant_id or kind + "-" + str(priority), "kind": kind,
             "priority": priority, "path": path}
    if arch:
        entry["arch"] = arch
    if gpu:
        entry["gpu"] = list(gpu)
    if simd:
        entry["simd"] = list(simd)
    return entry


def build_manifest(*, kind: str, app_id: str, name: str, version: str,
                   min_runtime: str, entry: str, target: dict | None = None,
                   variants=None, permissions=(), profiles=(), dependencies=(),
                   required_features=(), extra: dict | None = None) -> dict:
    """A `vqeaf/1.0` manifest; `entries` is filled in by build_container()."""
    if kind not in TYPE_BY_KIND:
        raise ContainerError("E_TYPE", "kind must be app, asset or module, not %r" % (kind,))
    manifest = {
        "spec": SPEC,
        "kind": kind,
        "id": app_id,
        "name": name,
        "version": version,
        "min_runtime": min_runtime,
        "legacy": False,
        "required_features": list(required_features),
        "target": target if target is not None else target_block(),
        "entry": entry,
        "compression": "none",
        "dependencies": list(dependencies),
        "permissions": list(permissions),
        "profiles": list(profiles),
    }
    if variants:
        manifest["variants"] = list(variants)
    if extra:
        for key, value in extra.items():
            if key in ("entries", "spec", "kind"):
                raise ContainerError("E_MANIFEST",
                                     "%r is set by the writer, not by extra" % (key,))
            manifest[key] = value
    return manifest


# ---------------------------------------------------------------- CBOR read ---


def _cbor_head(major: int, info: int, read) -> int:
    if info < 24:
        return info
    if info == 24:
        return read(1)[0]
    if info == 25:
        return struct.unpack(">H", read(2))[0]
    if info == 26:
        return struct.unpack(">I", read(4))[0]
    if info == 27:
        return struct.unpack(">Q", read(8))[0]
    if info == 31:
        raise ContainerError("E_MANIFEST", "indefinite-length CBOR items are not supported")
    raise ContainerError("E_MANIFEST", "reserved CBOR additional information")


def _cbor_decode(data: bytes, depth: int = MAX_MANIFEST_DEPTH):
    pos = [0]

    def read(count: int) -> bytes:
        end = pos[0] + count
        if end > len(data):
            raise ContainerError("E_MANIFEST", "truncated CBOR manifest")
        chunk = data[pos[0]:end]
        pos[0] = end
        return chunk

    def value(remaining: int):
        if remaining <= 0:
            raise ContainerError("E_MANIFEST",
                                 "CBOR manifest nests deeper than %d" % MAX_MANIFEST_DEPTH)
        initial = read(1)[0]
        major, info = initial >> 5, initial & 0x1F
        if major == 0:
            return _cbor_head(major, info, read)
        if major == 1:
            return -1 - _cbor_head(major, info, read)
        if major == 2:
            raise ContainerError("E_MANIFEST", "byte strings are not allowed in a manifest")
        if major == 3:
            length = _cbor_head(major, info, read)
            try:
                return read(length).decode("utf-8")
            except UnicodeDecodeError as exc:
                raise ContainerError("E_MANIFEST", "CBOR text string is not UTF-8: %s" % exc) from exc
        if major == 4:
            length = _cbor_head(major, info, read)
            return [value(remaining - 1) for _ in range(length)]
        if major == 5:
            length = _cbor_head(major, info, read)
            out = {}
            for _ in range(length):
                key = value(remaining - 1)
                if not isinstance(key, str):
                    raise ContainerError("E_MANIFEST", "CBOR map keys must be text")
                if key in out:
                    raise ContainerError("E_MANIFEST", "duplicate CBOR map key %r" % (key,))
                out[key] = value(remaining - 1)
            return out
        if major == 6:
            _cbor_head(major, info, read)
            return value(remaining - 1)
        if info == 20:
            return False
        if info == 21:
            return True
        if info == 22:
            return None
        if info == 25:
            return struct.unpack(">e", read(2))[0]
        if info == 26:
            return struct.unpack(">f", read(4))[0]
        if info == 27:
            return struct.unpack(">d", read(8))[0]
        raise ContainerError("E_MANIFEST", "unsupported CBOR simple value %d" % info)

    decoded = value(depth)
    if pos[0] != len(data):
        raise ContainerError("E_MANIFEST",
                             "trailing bytes after the CBOR manifest (%d of %d)"
                             % (pos[0], len(data)))
    return decoded


def _json_depth(text: str) -> int:
    depth = deepest = 0
    in_string = escaped = False
    for char in text:
        if in_string:
            if escaped:
                escaped = False
            elif char == "\\":
                escaped = True
            elif char == '"':
                in_string = False
            continue
        if char == '"':
            in_string = True
        elif char in "{[":
            depth += 1
            deepest = max(deepest, depth)
        elif char in "}]":
            depth = max(depth - 1, 0)
    if in_string:
        raise ContainerError("E_MANIFEST", "manifest has an unterminated string")
    return deepest


def _decode_manifest(raw: bytes, encoding: int) -> dict:
    if encoding == ENCODING_CBOR:
        manifest = _cbor_decode(raw)
    else:
        try:
            text = raw.decode("utf-8")
        except UnicodeDecodeError as exc:
            raise ContainerError("E_MANIFEST", "manifest is not valid UTF-8: %s" % exc) from exc
        depth = _json_depth(text)
        if depth > MAX_MANIFEST_DEPTH:
            raise ContainerError("E_MANIFEST", "manifest nests %d levels, the limit is %d"
                                 % (depth, MAX_MANIFEST_DEPTH))
        try:
            manifest = json.loads(text)
        except json.JSONDecodeError as exc:
            raise ContainerError("E_MANIFEST", "invalid JSON manifest: %s" % exc) from exc
    if not isinstance(manifest, dict):
        raise ContainerError("E_MANIFEST", "manifest must be a JSON object")
    return manifest


# -------------------------------------------------------------------- write ---


def _digest_bytes(header: bytes, manifest: bytes, payload: bytes,
                  exclude: tuple[int, int] | None) -> bytes:
    """archive_sha256 = SHA-256(header[CRC=0] + manifest + payload).

    `exclude` is the (start, length) of the signature slot inside `payload`
    whose bytes are treated as zero, so signing does not invalidate the digest.
    """
    body = payload
    if exclude is not None:
        start, length = exclude
        body = payload[:start] + b"\x00" * length + payload[start + length:]
    return hashlib.sha256(_zeroed(header) + manifest + body).digest()


def _layout_entries(entries: dict[str, bytes], payload_offset: int,
                    entry_meta: dict | None = None) -> tuple[bytes, list[dict]]:
    """Pack entries back to back and build their table.

    `entry_meta` adds per-entry manifest fields (`profile`, `variant_of`,
    `stream`); a `.bin` entry defaults to `"stream": true` because that is what
    the reader expects for a large asset (spec 7.4).
    """
    body = bytearray()
    table = []
    cursor = payload_offset
    for path, data in entries.items():
        if not safe_entry_path(path):
            raise ContainerError("E_ENTRY", "unsafe entry path %r" % (path,))
        item = {"path": path, "offset": cursor, "size": len(data)}
        # The signature entry declares no digest: the archive digest covers the
        # manifest that would hold it, and the signature itself is what proves
        # the entry, so a sha256 here would have to hash a signature that does
        # not exist yet (spec 6.2).
        if path != SIGNATURE_ENTRY:
            item["sha256"] = sha256_hex(data)
        if path.endswith(".bin"):
            item["stream"] = True
        extra = (entry_meta or {}).get(path) or {}
        for key in ("profile", "variant_of", "stream"):
            if key in extra and extra[key]:
                item[key] = extra[key]
        table.append(item)
        body.extend(data)
        cursor += len(data)
    return bytes(body), table


def build_container(kind: str, manifest: dict, entries: dict[str, bytes], *,
                    payload_offset: int = ALIGN_MMAP, trailer: bool = True,
                    encoding: int = ENCODING_JSON, flags: int = 0,
                    manifest_bytes: bytes | None = None,
                    entry_meta: dict | None = None,
                    sign_secret: bytes | None = None,
                    delta_base_sha256: str | None = None,
                    delta_target_sha256: str | None = None,
                    delta_target_size: int | None = None,
                    delta_algorithm: str = DELTA_ALGORITHM) -> bytes:
    """Serialize one v1.0 container.

    `manifest` gets an `entries` table computed from `entries` (path -> bytes);
    pass `manifest_bytes` only when re-emitting a manifest verbatim (that is
    how `--legacy` compatibility files keep their original bytes).
    """
    if kind not in TYPE_BY_KIND:
        raise ContainerError("E_TYPE", "kind must be app, asset or module, not %r" % (kind,))
    entries = dict(entries)
    manifest = dict(manifest)
    publisher = _publisher() if sign_secret is not None else None
    if sign_secret is not None:
        if len(sign_secret) != 32:
            raise ContainerError("E_SIGNATURE", "an Ed25519 secret key is 32 bytes")
        public = publisher.public_key_from_secret(sign_secret)
        entries.setdefault(SIGNATURE_ENTRY, bytes(64))
        manifest["signature"] = {
            "scheme": SIGNATURE_SCHEME,
            "path": SIGNATURE_ENTRY,
            "public_key": public.hex(),
            "fingerprint": publisher.fingerprint(public),
            "key_id": publisher.key_id(public),
        }
        flags |= FLAG_SIGNED
    if delta_base_sha256 is not None:
        if delta_target_sha256 is None or delta_target_size is None:
            raise ContainerError("E_DELTA", "a delta needs its target digest and size")
        if "base_sha256" in manifest and manifest["base_sha256"] != delta_base_sha256:
            raise ContainerError("E_DELTA", "manifest base_sha256 disagrees with the patch")
        manifest["base_sha256"] = delta_base_sha256
        manifest["delta"] = {"algorithm": delta_algorithm,
                             "target_sha256": delta_target_sha256,
                             "target_size": int(delta_target_size)}
        flags |= FLAG_DELTA
    payload, table = _layout_entries(entries, payload_offset, entry_meta)
    if manifest_bytes is None:
        built = dict(manifest)
        built["entries"] = table
        manifest_bytes = encode_manifest(built, encoding)
    if not manifest_bytes:
        raise ContainerError("E_MANIFEST", "manifest is empty")
    if len(manifest_bytes) > MAX_MANIFEST:
        raise ContainerError("E_MANIFEST", "manifest is %d bytes, the limit is %d"
                             % (len(manifest_bytes), MAX_MANIFEST))
    if payload_offset < HEADER_SIZE + len(manifest_bytes):
        raise ContainerError("E_LAYOUT",
                             "payload_offset %d overlaps the %d byte header+manifest"
                             % (payload_offset, HEADER_SIZE + len(manifest_bytes)))
    if payload_offset % ALIGN_STREAM:
        raise ContainerError("E_LAYOUT", "payload_offset %d is not a multiple of %d"
                             % (payload_offset, ALIGN_STREAM))

    header_flags = flags | (FLAG_HAS_TRAILER if trailer else 0)
    header = _header_bytes(type_id=TYPE_BY_KIND[kind], flags=header_flags,
                           manifest_len=len(manifest_bytes), manifest_encoding=encoding,
                           payload_offset=payload_offset, payload_size=len(payload))
    header_crc = crc32(header)
    header = _header_bytes(type_id=TYPE_BY_KIND[kind], flags=header_flags,
                           manifest_len=len(manifest_bytes), manifest_encoding=encoding,
                           payload_offset=payload_offset, payload_size=len(payload),
                           header_crc32=header_crc)

    signature_slot = None
    if sign_secret is not None:
        for item in table:
            if item["path"] == SIGNATURE_ENTRY:
                signature_slot = (item["offset"] - payload_offset, item["size"])
    digest = _digest_bytes(header, manifest_bytes, payload, signature_slot)
    if sign_secret is not None:
        signature = publisher.sign(sign_secret, digest)
        start = signature_slot[0]
        payload = payload[:start] + signature + payload[start + len(signature):]

    file_bytes = bytearray(header)
    file_bytes.extend(manifest_bytes)
    file_bytes.extend(b"\x00" * (payload_offset - len(file_bytes)))
    file_bytes.extend(payload)
    if trailer:
        file_bytes.extend(_trailer_bytes(
            payload_crc32=crc32(payload), archive_sha256=digest))
    return bytes(file_bytes)


def _zeroed(header: bytes) -> bytes:
    return header[:20] + b"\x00\x00\x00\x00" + header[24:]


def _header_bytes(*, type_id: int, flags: int, manifest_len: int,
                  payload_offset: int, payload_size: int,
                  manifest_encoding: int = ENCODING_JSON,
                  header_crc32: int = 0) -> bytes:
    head = bytearray(HEADER_SIZE)
    head[0:4] = MAGIC
    struct.pack_into("<HH", head, 4, FORMAT_MAJOR, FORMAT_MINOR)
    struct.pack_into("<I", head, 8, type_id)
    struct.pack_into("<I", head, 12, flags)
    struct.pack_into("<I", head, 16, HEADER_SIZE)
    struct.pack_into("<I", head, 20, header_crc32)
    struct.pack_into("<I", head, 24, manifest_len)
    struct.pack_into("<I", head, 28, manifest_encoding)
    struct.pack_into("<QQ", head, 32, payload_offset, payload_size)
    struct.pack_into("<QQ", head, 48, 0, 0)
    return bytes(head)


def _trailer_bytes(*, payload_crc32: int, archive_sha256: bytes,
                   flags: int = 0) -> bytes:
    trail = bytearray(TRAILER_SIZE)
    trail[0:4] = TRAILER_MAGIC
    struct.pack_into("<I", trail, 4, TRAILER_VERSION)
    struct.pack_into("<I", trail, 8, payload_crc32)
    struct.pack_into("<I", trail, 12, 0)
    trail[16:48] = archive_sha256
    struct.pack_into("<I", trail, 48, crc32(bytes(trail)))
    struct.pack_into("<I", trail, 52, flags)
    struct.pack_into("<Q", trail, 56, 0)
    return bytes(trail)


def write_container(path: Path | str, kind: str, manifest: dict,
                    entries: dict[str, bytes], **kwargs) -> Path:
    data = build_container(kind, manifest, entries, **kwargs)
    target = Path(path)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(data)
    return target


# --------------------------------------------------------------------- read ---


def read_container(data: bytes, *, expect_kind: str | None = None,
                   verify: bool = True) -> dict:
    """Parse and (by default) verify a v1.0 container. Raises ContainerError."""
    if not is_container(data):
        raise ContainerError("E_HEADER", "missing VQFA magic")
    if len(data) < HEADER_SIZE:
        raise ContainerError("E_HEADER", "file is %d bytes, the header needs %d"
                             % (len(data), HEADER_SIZE))
    (format_major, format_minor, type_id, flags, header_size, header_crc,
     manifest_len, manifest_encoding, payload_offset, payload_size,
     reserved0, reserved1) = struct.unpack_from("<HHIIIIIIQQQQ", data, 4)

    if header_size != HEADER_SIZE:
        raise ContainerError("E_HEADER", "header_size is %d, expected %d"
                             % (header_size, HEADER_SIZE))
    if crc32(_zeroed(data[:HEADER_SIZE])) != header_crc:
        raise ContainerError("E_HEADER", "header CRC32 mismatch")
    if format_major != FORMAT_MAJOR:
        raise ContainerError("E_FORMAT_MAJOR", "format_major is %d, this reader "
                             "understands %d" % (format_major, FORMAT_MAJOR))
    kind = KIND_BY_TYPE.get(type_id)
    if kind is None:
        raise ContainerError("E_UNSUPPORTED", "unknown type_id %d" % type_id)
    if expect_kind is not None and expect_kind != kind:
        raise ContainerError("E_TYPE", "container is a %s, expected a %s for this name"
                             % (kind, expect_kind))
    if manifest_len == 0:
        raise ContainerError("E_MANIFEST", "manifest_len is 0")
    if manifest_len > MAX_MANIFEST:
        raise ContainerError("E_MANIFEST", "manifest_len %d exceeds the %d byte limit"
                             % (manifest_len, MAX_MANIFEST))
    if manifest_encoding not in (ENCODING_JSON, ENCODING_CBOR):
        raise ContainerError("E_UNSUPPORTED", "unknown manifest_encoding %d"
                             % manifest_encoding)
    manifest_end = HEADER_SIZE + manifest_len
    if manifest_end > len(data):
        raise ContainerError("E_MANIFEST", "manifest_len %d runs past the end of the "
                             "%d byte file" % (manifest_len, len(data)))
    if payload_offset < manifest_end:
        raise ContainerError("E_LAYOUT", "payload_offset %d overlaps the manifest that "
                             "ends at %d" % (payload_offset, manifest_end))
    if payload_offset % ALIGN_STREAM:
        raise ContainerError("E_LAYOUT", "payload_offset %d is not a multiple of %d"
                             % (payload_offset, ALIGN_STREAM))
    payload_end = payload_offset + payload_size
    if payload_end > len(data):
        raise ContainerError("E_LAYOUT", "payload %d..%d does not fit the %d byte file"
                             % (payload_offset, payload_end, len(data)))

    trailer = None
    if flags & FLAG_HAS_TRAILER:
        if len(data) < HEADER_SIZE + TRAILER_SIZE:
            raise ContainerError("E_TRAILER", "HAS_TRAILER is set but there is no trailer")
        trailer_off = len(data) - TRAILER_SIZE
        if payload_end != trailer_off:
            raise ContainerError("E_TRAILER", "payload ends at %d but the trailer starts "
                                 "at %d" % (payload_end, trailer_off))
        trailer = _read_trailer(data[trailer_off:])

    manifest = _decode_manifest(data[HEADER_SIZE:manifest_end], manifest_encoding)
    spec = manifest.get("spec")
    if not isinstance(spec, str):
        raise ContainerError("E_MANIFEST", "manifest has no spec")
    head, _, rest = spec.partition("/")
    try:
        spec_major = int(rest.split(".")[0])
    except (IndexError, ValueError):
        raise ContainerError("E_MANIFEST", "manifest spec %r is malformed" % (spec,)) from None
    if head != "vqeaf" or spec_major != SPEC_MAJOR:
        raise ContainerError("E_SPEC_MAJOR", "manifest spec %r is newer than %s"
                             % (spec, SPEC))
    declared = manifest.get("kind")
    if declared is not None and declared != kind:
        raise ContainerError("E_TYPE", "manifest kind %r does not match type_id %d"
                             % (declared, type_id))

    entries = _read_entries(manifest, payload_offset, payload_end)
    if trailer is not None and verify:
        if crc32(data[payload_offset:payload_end]) != trailer["payload_crc32"]:
            raise ContainerError("E_INTEGRITY", "payload CRC32 mismatch")
        exclude = None
        declared = signature_path(manifest)
        for entry in entries:
            if entry["path"] == declared:
                exclude = (entry["offset"] - payload_offset, entry["size"])
        digest = _digest_bytes(data[:HEADER_SIZE], data[HEADER_SIZE:manifest_end],
                               data[payload_offset:payload_end], exclude)
        if digest != trailer["archive_sha256"]:
            raise ContainerError("E_INTEGRITY", "archive SHA-256 mismatch")
    signature = None
    block = manifest.get("signature")
    if isinstance(block, dict):
        signature = {"scheme": block.get("scheme"), "path": signature_path(manifest),
                     "public_key": block.get("public_key"),
                     "fingerprint": block.get("fingerprint"),
                     "verified": None}
        if verify and trailer is not None:
            public = signature_public_key(manifest)
            slot = next((entry for entry in entries
                         if entry["path"] == signature["path"]), None)
            if public is None or slot is None:
                raise ContainerError("E_SIGNATURE", "signature block is incomplete")
            if not _publisher().verify(public, trailer["archive_sha256"],
                                       entry_bytes(data, slot)):
                raise ContainerError("E_SIGNATURE", "Ed25519 signature is invalid")
            signature["verified"] = True
    delta = None
    if flags & FLAG_DELTA:
        block = manifest.get("delta") or {}
        base = manifest.get("base_sha256")
        if not isinstance(base, str) or len(base) != 64:
            raise ContainerError("E_DELTA", "delta container has no base_sha256")
        try:
            bytes.fromhex(base)
        except ValueError:
            raise ContainerError("E_DELTA", "base_sha256 is not hex") from None
        target = block.get("target_sha256")
        size = block.get("target_size")
        if not isinstance(target, str) or len(target) != 64 or not isinstance(size, int):
            raise ContainerError("E_DELTA", "delta block needs target_sha256 and target_size")
        delta = {"algorithm": block.get("algorithm"), "base_sha256": base,
                 "target_sha256": target, "target_size": size}
    elif manifest.get("base_sha256") is not None:
        raise ContainerError("E_DELTA", "base_sha256 without the DELTA flag")
    return {
        "kind": kind,
        "type_id": type_id,
        "flags": flags,
        "format_major": format_major,
        "format_minor": format_minor,
        "manifest_encoding": manifest_encoding,
        "manifest": manifest,
        "spec": spec,
        "entries": entries,
        "trailer": trailer,
        "signature": signature,
        "delta": delta,
        "trust": "verified" if trailer else "legacy_unverified",
        "payload_offset": payload_offset,
        "payload_size": payload_size,
        "header_crc32": header_crc,
        "file_size": len(data),
        "reserved": (reserved0, reserved1),
    }


def _read_trailer(raw: bytes) -> dict:
    if raw[:4] != TRAILER_MAGIC:
        raise ContainerError("E_TRAILER", "trailer does not start with VQFT")
    version, payload_crc, reserved0 = struct.unpack_from("<III", raw, 4)
    archive = raw[16:48]
    trailer_crc, flags = struct.unpack_from("<II", raw, 48)
    reserved1 = struct.unpack_from("<Q", raw, 56)[0]
    if version != TRAILER_VERSION:
        raise ContainerError("E_UNSUPPORTED", "trailer_version is %d, expected %d"
                             % (version, TRAILER_VERSION))
    zeroed = raw[:48] + b"\x00\x00\x00\x00" + raw[52:]
    if crc32(zeroed) != trailer_crc:
        raise ContainerError("E_INTEGRITY", "trailer CRC32 mismatch")
    return {"version": version, "payload_crc32": payload_crc,
            "trailer_crc32": trailer_crc, "flags": flags,
            "archive_sha256": archive, "reserved": (reserved0, reserved1)}


def _read_entries(manifest: dict, payload_start: int, payload_end: int) -> list[dict]:
    raw = manifest.get("entries")
    if raw is None:
        return []
    if not isinstance(raw, list):
        raise ContainerError("E_MANIFEST", "manifest entries must be an array")
    entries = []
    seen = set()
    for index, item in enumerate(raw):
        if not isinstance(item, dict):
            raise ContainerError("E_ENTRY", "entries[%d] is not an object" % index)
        path = item.get("path")
        if not isinstance(path, str):
            raise ContainerError("E_ENTRY", "entries[%d] has no path" % index)
        if not safe_entry_path(path):
            raise ContainerError("E_ENTRY", "entry path %r escapes the package" % (path,))
        if path in seen:
            raise ContainerError("E_ENTRY", "duplicate entry path %r" % (path,))
        seen.add(path)
        offset, size = item.get("offset"), item.get("size")
        if not isinstance(offset, int) or not isinstance(size, int):
            raise ContainerError("E_ENTRY", "%s: offset and size must be integers" % path)
        end = offset + size
        if offset < payload_start or end > payload_end:
            raise ContainerError("E_ENTRY", "%s: %d..%d is outside the payload %d..%d"
                                 % (path, offset, end, payload_start, payload_end))
        digest = item.get("sha256")
        if digest is not None:
            if not isinstance(digest, str) or len(digest) != SHA256_SIZE * 2:
                raise ContainerError("E_ENTRY", "%s: sha256 must be %d hex characters"
                                     % (path, SHA256_SIZE * 2))
            try:
                bytes.fromhex(digest)
            except ValueError:
                raise ContainerError("E_ENTRY", "%s: sha256 is not hex" % path) from None
        entries.append({
            "path": path, "offset": offset, "size": size, "sha256": digest,
            "profile": item.get("profile"), "variant_of": item.get("variant_of"),
            "stream": bool(item.get("stream", False)),
        })
    ordered = sorted(entries, key=lambda entry: (entry["offset"], entry["size"]))
    for first, second in zip(ordered, ordered[1:]):
        if first["offset"] + first["size"] > second["offset"]:
            raise ContainerError("E_ENTRY", "entries overlap: %r and %r"
                                 % (first["path"], second["path"]))
    return entries


def entry_bytes(data: bytes, entry: dict) -> bytes:
    return data[entry["offset"]:entry["offset"] + entry["size"]]


def entry_matches(data: bytes, entry: dict) -> bool:
    if not entry.get("sha256"):
        # Only the signature entry may omit its digest; it is checked by Ed25519.
        return entry.get("path") == SIGNATURE_ENTRY
    return sha256_hex(entry_bytes(data, entry)) == entry["sha256"]


def validate_container(data: bytes, *, expect_kind: str | None = None,
                       allow_trailerless: bool = False) -> list[str]:
    """Problems found in a v1.0 container, prefixed with the spec error code."""
    try:
        info = read_container(data, expect_kind=expect_kind)
    except ContainerError as exc:
        return [str(exc)]
    problems = []
    if info["trailer"] is None and not (allow_trailerless
                                        or info["manifest"].get("legacy")):
        problems.append("E_LEGACY_UNVERIFIED: container has no trailer")
    for key in REQUIRED_MANIFEST_KEYS:
        if key not in info["manifest"]:
            problems.append("E_MANIFEST: manifest has no %s" % key)
    for entry in info["entries"]:
        if not entry["sha256"] and entry["path"] != SIGNATURE_ENTRY:
            problems.append("E_ENTRY: %s has no sha256" % entry["path"])
        elif not entry_matches(data, entry):
            problems.append("E_ENTRY: %s SHA-256 mismatch" % entry["path"])
    entry_path = info["manifest"].get("entry")
    if info.get("delta") is not None:
        # A delta's entries describe the patch, not the finished package: its
        # entrypoint lives in the target the patch rebuilds (spec 6.3).
        return problems
    if isinstance(entry_path, str) and info["entries"]:
        if entry_path not in {entry["path"] for entry in info["entries"]}:
            problems.append("E_ENTRY: entry %r is not in the entry table" % entry_path)
    return problems


# ------------------------------------------------------- ZIP -> v1.0 bridge ---


def from_zip_entries(entries: dict[str, bytes], manifest: dict, *, kind: str) -> tuple[dict, dict[str, bytes]]:
    """Translate a legacy `.qeapp` manifest+entries into a `vqeaf/1.0` pair.

    Legacy packages already carry the app identity, entrypoint, architecture and
    permissions, so the v1.0 manifest is derived from them; every other file in
    the ZIP becomes a payload entry addressed by its original path.
    """
    if kind not in TYPE_BY_KIND:
        raise ContainerError("E_TYPE", "kind must be app, asset or module, not %r" % (kind,))
    architectures = manifest.get("architecture") or []
    arch = "x86_64" if "x86_64" in architectures else "aarch64"
    target = target_block(arch=arch, filesystem=True,
                          network="net.internet" in (manifest.get("permissions") or []))
    entry_path = manifest.get("entry") or next(
        (path for path in entries if path.endswith((".qen", ".qe", ".vqe"))), "")
    if not entry_path or entry_path not in entries:
        raise ContainerError("E_ENTRY", "package entrypoint %r is not in the archive"
                             % (entry_path,))
    payload_entries = {path: data for path, data in sorted(entries.items())
                       if path not in ("SIGNATURE", "PUBLISHER.SIG")}
    built = build_manifest(
        kind=kind,
        app_id=str(manifest.get("id") or "org.vqeaf.package"),
        name=str(manifest.get("name") or "Package"),
        version=str(manifest.get("version") or "1.0.0"),
        min_runtime=str(manifest.get("min_runtime") or "0.3.0"),
        entry=entry_path,
        target=target,
        variants=[variant(kind="native", path=entry_path, priority=100, arch=arch)],
        permissions=manifest.get("permissions") or (),
        profiles=[arch],
    )
    return built, payload_entries


# ---------------------------------------------------------------- delta patch

def make_patch(base: bytes, new: bytes) -> bytes:
    """Build a copy-range patch that rebuilds `new` from `base`.

    Format (little-endian)::

        "VQDP" u32 version u64 target_size u32 op_count
        op := u8 kind (0 copy from base, 1 literal) u64 offset u64 length
              [literal bytes when kind == 1]

    The matcher indexes 16-byte blocks of the base and extends every hit, which
    is enough for rebuilt packages (mostly identical entries) and keeps both
    sides small and deterministic.
    """
    block = 16
    index: dict[bytes, int] = {}
    for start in range(0, max(len(base) - block + 1, 0), block):
        index.setdefault(base[start:start + block], start)

    ops: list[tuple[int, int, int, bytes]] = []
    literal = bytearray()
    pos = 0

    def flush() -> None:
        if literal:
            ops.append((1, 0, len(literal), bytes(literal)))
            literal.clear()

    while pos < len(new):
        candidate = new[pos:pos + block]
        start = index.get(candidate) if len(candidate) == block else None
        if start is None:
            literal.append(new[pos])
            pos += 1
            continue
        length = block
        while (pos + length < len(new) and start + length < len(base)
               and base[start + length] == new[pos + length]):
            length += 1
        flush()
        ops.append((0, start, length, b""))
        pos += length
    flush()

    out = bytearray(PATCH_MAGIC)
    out += struct.pack("<I", PATCH_VERSION)
    out += struct.pack("<Q", len(new))
    out += struct.pack("<I", len(ops))
    for kind, offset, length, data in ops:
        out += struct.pack("<BQQ", kind, offset, length)
        if kind == 1:
            out += data
    return bytes(out)


def apply_patch(base: bytes, patch: bytes) -> bytes:
    """Rebuild a package from `base` and a copy-range patch."""
    if len(patch) < PATCH_HEADER_SIZE or patch[:4] != PATCH_MAGIC:
        raise ContainerError("E_DELTA", "patch magic is missing")
    version, target_size, count = struct.unpack_from("<IQI", patch, 4)
    if version != PATCH_VERSION:
        raise ContainerError("E_DELTA", "unsupported patch version %d" % version)
    if target_size > 1 << 34:
        raise ContainerError("E_DELTA", "patch target size is implausible")
    out = bytearray()
    pos = PATCH_HEADER_SIZE
    for index in range(count):
        if pos + 17 > len(patch):
            raise ContainerError("E_DELTA", "patch is truncated at op %d" % index)
        kind, offset, length = struct.unpack_from("<BQQ", patch, pos)
        pos += 17
        if kind == 0:
            if offset + length > len(base):
                raise ContainerError("E_DELTA", "copy op %d reads past the base" % index)
            out += base[offset:offset + length]
        elif kind == 1:
            if pos + length > len(patch):
                raise ContainerError("E_DELTA", "literal op %d is truncated" % index)
            out += patch[pos:pos + length]
            pos += length
        else:
            raise ContainerError("E_DELTA", "unknown patch op %d" % kind)
    if len(out) != target_size:
        raise ContainerError("E_DELTA", "patch produced %d bytes, expected %d"
                             % (len(out), target_size))
    return bytes(out)


def build_delta_container(kind: str, manifest: dict, new_bytes: bytes,
                          base_bytes: bytes, **kwargs) -> bytes:
    """A delta container: its payload is a patch from `base_bytes` to `new_bytes`."""
    patch = make_patch(base_bytes, new_bytes)
    return build_container(
        kind, manifest, {DELTA_ENTRY: patch},
        delta_base_sha256=sha256_hex(base_bytes),
        delta_target_sha256=sha256_hex(new_bytes),
        delta_target_size=len(new_bytes),
        **kwargs)


def apply_delta_container(data: bytes, base_bytes: bytes) -> bytes:
    """Verify the base, apply the delta and check the rebuilt digest."""
    info = read_container(data)
    delta = info.get("delta")
    if delta is None:
        raise ContainerError("E_DELTA", "container is not a delta")
    if sha256_hex(base_bytes) != delta["base_sha256"]:
        raise ContainerError("E_DELTA", "base package does not match base_sha256")
    entry = next((item for item in info["entries"] if item["path"] == DELTA_ENTRY), None)
    if entry is None:
        raise ContainerError("E_DELTA", "delta container has no %s" % DELTA_ENTRY)
    result = apply_patch(base_bytes, entry_bytes(data, entry))
    if len(result) != delta["target_size"] or sha256_hex(result) != delta["target_sha256"]:
        raise ContainerError("E_INTEGRITY", "rebuilt package does not match the target digest")
    return result


def target_sha256_of(data: bytes) -> str:
    return sha256_hex(data)
