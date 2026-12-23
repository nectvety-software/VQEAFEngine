#!/usr/bin/env python3
"""Generate the VQEAF Container Format v1.0 fixtures.

The Python SDK writes containers in Phase 2; until then this script is the
independent oracle for the Rust reader: it lays out the bytes straight from
`docs/VQEAF_CONTAINER_FORMAT.md` (struct.pack + zlib.crc32 + hashlib.sha256,
never the Rust code) and also dumps the values it used to
`fixtures/container_expected.json`, which `tests/container.rs` cross-checks.

Run from the repository root:

    python3 crates/qeaf-format/tests/generate_container_fixtures.py
"""
from __future__ import annotations

import hashlib
import json
import struct
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
FIXTURES = HERE / "fixtures"

MAGIC = b"VQFA"
TRAILER_MAGIC = b"VQFT"
HEADER_SIZE = 64
TRAILER_SIZE = 64
FORMAT_MAJOR = 1
TYPE_APP, TYPE_ASSET, TYPE_MODULE = 1, 2, 3
FLAG_HAS_TRAILER = 1 << 0
ALIGN_MMAP = 4096


# Container Format v1.0, spec section 6: an Ed25519 signature over
# `archive_sha256` stored at a fixed entry path, and a copy-range patch that
# rebuilds another package from a base package named by digest.
SIGNATURE_ENTRY = "signature/ed25519.sig"
DELTA_ENTRY = "delta/patch.bin"
DELTA_ALGORITHM = "copy-range/1"
FLAG_SIGNED = 1 << 1
FLAG_DELTA = 1 << 2


def publisher():
    """The SDK's Ed25519 signer.

    Every other byte in these fixtures is laid out by hand below; only the
    64-byte signature comes from `sdk/qeapp/publisher.py`, because writing a
    third Ed25519 implementation would prove nothing. The signature is checked
    independently by the Rust verifier in `crates/qeaf-sign` and by the RFC 8032
    vectors in both implementations.
    """
    import importlib.util
    source = ROOT / "sdk" / "qeapp" / "publisher.py"
    spec = importlib.util.spec_from_file_location("qeapp_publisher", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def make_patch(base: bytes, new: bytes) -> bytes:
    """The copy-range patch the SDK writes, for the delta fixtures."""
    source = ROOT / "sdk" / "qeapp" / "container.py"
    import importlib.util
    spec = importlib.util.spec_from_file_location("qeapp_container", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.make_patch(base, new)


def crc32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def sha256_hex(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def header_bytes(*, type_id, flags, manifest_len, payload_offset, payload_size,
                 manifest_encoding=0, header_crc32=0) -> bytes:
    head = bytearray(HEADER_SIZE)
    head[0:4] = MAGIC
    struct.pack_into("<HH", head, 4, FORMAT_MAJOR, 0)
    struct.pack_into("<I", head, 8, type_id)
    struct.pack_into("<I", head, 12, flags)
    struct.pack_into("<I", head, 16, HEADER_SIZE)
    struct.pack_into("<I", head, 20, header_crc32)
    struct.pack_into("<I", head, 24, manifest_len)
    struct.pack_into("<I", head, 28, manifest_encoding)
    struct.pack_into("<QQ", head, 32, payload_offset, payload_size)
    struct.pack_into("<QQ", head, 48, 0, 0)
    return bytes(head)


def cbor_encode(value) -> bytes:
    """Definite-length CBOR for the manifest subset (maps, arrays, text, ints)."""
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
    raise TypeError(f"cannot encode {type(value)!r} to CBOR")


def encode_manifest(manifest: dict, encoding: int) -> bytes:
    if encoding == 1:
        return cbor_encode(manifest)
    return (json.dumps(manifest, indent=2, sort_keys=True) + "\n").encode()


def build_container(manifest: dict, entries: dict[str, bytes], *, type_id: int,
                    trailer: bool, encoding: int = 0,
                    payload_offset: int = ALIGN_MMAP,
                    sign_secret: bytes | None = None,
                    extra_flags: int = 0):
    """Return (container bytes, expected values) for one package."""
    body_parts: list[bytes] = []
    manifest_entries: list[dict] = []
    cursor = payload_offset
    if sign_secret is not None:
        entries = dict(entries)
        # Reserve the signature slot before the digest is computed; it stays
        # zero-filled for the digest and is filled in after signing.
        entries[SIGNATURE_ENTRY] = bytes(64)
    for name, data in entries.items():
        item = {"path": name, "offset": cursor, "size": len(data)}
        # The signature entry declares no digest: it cannot hash a signature
        # that does not exist until the manifest hashing it is complete.
        if name != SIGNATURE_ENTRY:
            item["sha256"] = sha256_hex(data)
        if name.endswith(".bin"):
            item["stream"] = True
        manifest_entries.append(item)
        body_parts.append(data)
        cursor += len(data)
    body = b"".join(body_parts)

    built = dict(manifest)
    built["entries"] = manifest_entries
    signer = publisher() if sign_secret is not None else None
    if signer is not None:
        public = signer.public_key_from_secret(sign_secret)
        built["signature"] = {
            "scheme": "ed25519",
            "path": SIGNATURE_ENTRY,
            "public_key": public.hex(),
            "fingerprint": signer.fingerprint(public),
            "key_id": signer.key_id(public),
        }
    encoded = encode_manifest(built, encoding)

    flags = FLAG_HAS_TRAILER if trailer else 0
    flags |= extra_flags
    if sign_secret is not None:
        flags |= FLAG_SIGNED
    # The header CRC covers the header with its own CRC field zeroed, and the
    # archive digest hashes that same zeroed header.
    header_zero = header_bytes(type_id=type_id, flags=flags,
                               manifest_len=len(encoded),
                               payload_offset=payload_offset,
                               payload_size=len(body),
                               manifest_encoding=encoding, header_crc32=0)
    header_crc = crc32(header_zero)
    header = header_bytes(type_id=type_id, flags=flags, manifest_len=len(encoded),
                          payload_offset=payload_offset, payload_size=len(body),
                          manifest_encoding=encoding, header_crc32=header_crc)

    archive = sha256_hex(header_zero + encoded + body)
    if sign_secret is not None:
        slot = next(item for item in manifest_entries
                    if item["path"] == SIGNATURE_ENTRY)
        signature = signer.sign(sign_secret, bytes.fromhex(archive))
        body = (body[:slot["offset"] - payload_offset] + signature
                + body[slot["offset"] - payload_offset + 64:])
        expected_signature = signature.hex()
    payload_crc = crc32(body)

    file_bytes = header + encoded
    file_bytes += b"\x00" * (payload_offset - len(file_bytes))
    file_bytes += body

    expected = {
        "type_id": type_id,
        "flags": flags,
        "encoding": "cbor" if encoding == 1 else "json",
        "manifest_len": len(encoded),
        "payload_offset": payload_offset,
        "payload_size": len(body),
        "payload_crc32": payload_crc,
        "header_crc32": header_crc,
        "entry_sha256": {item["path"]: item.get("sha256", "")
                         for item in manifest_entries},
        "entry_offsets": {item["path"]: item["offset"] for item in manifest_entries},
        "entry_order": [item["path"] for item in manifest_entries],
    }

    if trailer:
        trail = bytearray(TRAILER_SIZE)
        trail[0:4] = TRAILER_MAGIC
        struct.pack_into("<I", trail, 4, 1)
        struct.pack_into("<I", trail, 8, payload_crc)
        trail[16:48] = bytes.fromhex(archive)
        # The trailer CRC covers the trailer with its own CRC field zeroed.
        trail_crc = crc32(bytes(trail))
        struct.pack_into("<I", trail, 48, trail_crc)
        struct.pack_into("<I", trail, 52, 0)
        struct.pack_into("<Q", trail, 56, 0)
        file_bytes += bytes(trail)
        expected["trailer_crc32"] = trail_crc
        expected["archive_sha256"] = archive

    if sign_secret is not None:
        expected["signature_public_key"] = built["signature"]["public_key"]
        expected["signature_fingerprint"] = built["signature"]["fingerprint"]
        expected["signature"] = expected_signature
    expected["file_size"] = len(file_bytes)
    return file_bytes, expected


# Fixed Ed25519 secret so the signed fixtures stay byte-identical between runs.
SIGN_SECRET = bytes(range(32))


def delta_payload(base: bytes, target: bytes) -> tuple[dict, bytes]:
    """The manifest block and patch entry a delta container needs."""
    block = {
        "base_sha256": sha256_hex(base),
        "delta": {
            "algorithm": DELTA_ALGORITHM,
            "target_sha256": sha256_hex(target),
            "target_size": len(target),
        },
    }
    return block, make_patch(base, target)


def fixture_specs() -> list[dict]:
    """The three golden packages, shared by this generator and the writer test.

    Keeping one definition means `sdk/qeapp/container.py` and the independent
    oracle below are compared on exactly the same inputs.
    """
    code = b"QEAF-QEN1\x01\x06" + bytes(range(32)) * 4
    icon = bytes([0xFF, 0x00, 0x00, 0xFF] * 16)
    blob = bytes(range(256)) * 3
    return [
        {
            "key": "demo",
            "file": "container_demo.qeapp",
            "kind": "app",
            "type_id": TYPE_APP,
            "trailer": True,
            "encoding": 0,
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "app",
                "id": "org.vqeaf.demo",
                "name": "Demo",
                "version": "1.0.0",
                "min_runtime": "0.3.0",
                "legacy": False,
                "required_features": [],
                "target": {
                    "cpu": {"arch": "x86_64", "endian": "le", "pointer_bits": 64,
                            "simd": ["sse2"]},
                    "gpu": {"backends": ["none"], "pixel_formats": ["xrgb8888"],
                            "max_texture_dim": 2048, "min_vram_kb": 0},
                    "memory": {"min_ram_kb": 65536, "stream_verify": True},
                    "io": {"filesystem": True, "network": False},
                },
                "entry": "native/x86_64/app.qen",
                "compression": "none",
                "dependencies": [],
                "permissions": ["ui.display"],
                "profiles": ["x86_64"],
            },
            "entries": {"native/x86_64/app.qen": code, "assets/icon.rgba": icon},
        },
        {
            "key": "assets",
            "file": "container_assets.vqea",
            "kind": "asset",
            "type_id": TYPE_ASSET,
            "trailer": True,
            "encoding": 1,
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "asset",
                "id": "org.vqeaf.demo.assets",
                "name": "Demo assets",
                "version": "1.0.0",
                "min_runtime": "0.3.0",
                "legacy": False,
                "target": {
                    "cpu": {"arch": "aarch64", "endian": "le", "pointer_bits": 64,
                            "simd": ["neon"]},
                    "gpu": {"backends": ["gles"], "pixel_formats": ["rgb565"],
                            "max_texture_dim": 4096, "min_vram_kb": 0},
                    "memory": {"min_ram_kb": 32768, "stream_verify": True},
                    "io": {"filesystem": True, "network": False},
                },
                "entry": "data/blob.bin",
                "profiles": ["hdpi", "arm64"],
            },
            "entries": {"data/blob.bin": blob},
        },
        {
            # Trailerless writer: v1.0 layout, manifest declares itself legacy.
            "key": "legacy",
            "file": "container_legacy.vqe",
            "kind": "module",
            "type_id": TYPE_MODULE,
            "trailer": False,
            "encoding": 0,
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "module",
                "id": "org.vqeaf.demo.module",
                "name": "Demo module",
                "version": "0.9.0",
                "min_runtime": "0.3.0",
                "legacy": True,
                "target": {
                    "cpu": {"arch": "x86_64", "endian": "le", "pointer_bits": 64},
                    "gpu": {"backends": ["none"]},
                    "memory": {"min_ram_kb": 8192, "stream_verify": False},
                    "io": {"filesystem": False, "network": False},
                },
                "entry": "module/app.vqe",
            },
            "entries": {"module/app.vqe": b"VQE\x00module-bytes"},
        },
        {
            # Signed app: Ed25519 over archive_sha256, FLAG_SIGNED.
            "key": "signed",
            "file": "container_signed.qeapp",
            "kind": "app",
            "type_id": TYPE_APP,
            "trailer": True,
            "encoding": 0,
            "sign_secret": SIGN_SECRET,
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "app",
                "id": "org.vqeaf.signed",
                "name": "Signed demo",
                "version": "1.0.0",
                "min_runtime": "0.3.0",
                "legacy": False,
                "target": {
                    "cpu": {"arch": "aarch64", "endian": "le", "pointer_bits": 64,
                            "simd": ["neon"]},
                    "gpu": {"backends": ["gles"]},
                    "memory": {"min_ram_kb": 65536, "stream_verify": True},
                    "io": {"filesystem": True, "network": False},
                },
                "entry": "native/arm64/app.qen",
                "permissions": ["ui.display"],
                "profiles": ["arm64"],
            },
            "entries": {"native/arm64/app.qen": code,
                        "assets/icon.rgba": icon},
        },
        {
            # Delta patch base (v1) and target (v2): the delta container below
            # rebuilds the target from the base and hashes the result.
            "key": "delta_base",
            "file": "container_delta_base.vqea",
            "kind": "asset",
            "type_id": TYPE_ASSET,
            "trailer": True,
            "encoding": 0,
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "asset",
                "id": "org.vqeaf.delta.assets",
                "name": "Delta assets",
                "version": "1.0.0",
                "min_runtime": "0.3.0",
                "legacy": False,
                "target": {
                    "cpu": {"arch": "aarch64", "endian": "le", "pointer_bits": 64},
                    "gpu": {"backends": ["gles"]},
                    "memory": {"min_ram_kb": 32768, "stream_verify": True},
                    "io": {"filesystem": True, "network": False},
                },
                "entry": "data/blob.bin",
                "profiles": ["hdpi"],
            },
            "entries": {"data/blob.bin": blob, "data/icon.rgba": icon * 8},
        },
        {
            "key": "delta_target",
            "file": "container_delta_target.vqea",
            "kind": "asset",
            "type_id": TYPE_ASSET,
            "trailer": True,
            "encoding": 0,
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "asset",
                "id": "org.vqeaf.delta.assets",
                "name": "Delta assets",
                "version": "1.0.1",
                "min_runtime": "0.3.0",
                "legacy": False,
                "target": {
                    "cpu": {"arch": "aarch64", "endian": "le", "pointer_bits": 64},
                    "gpu": {"backends": ["gles"]},
                    "memory": {"min_ram_kb": 32768, "stream_verify": True},
                    "io": {"filesystem": True, "network": False},
                },
                "entry": "data/blob.bin",
                "profiles": ["hdpi"],
            },
            "entries": {"data/blob.bin": blob,
                        "data/icon.rgba": icon * 8,
                        "data/extra.rgba": icon * 2},
        },
        {
            # Delta container: payload is a patch from delta_base to
            # delta_target. Unsigned here so the delta checks are exercised on
            # their own; the writer test covers FLAG_SIGNED | FLAG_DELTA.
            "key": "delta",
            "file": "container_delta.vqea",
            "kind": "asset",
            "type_id": TYPE_ASSET,
            "trailer": True,
            "encoding": 0,
            "delta_from": "delta_base",
            "delta_to": "delta_target",
            "manifest": {
                "spec": "vqeaf/1.0",
                "kind": "asset",
                "id": "org.vqeaf.delta.assets",
                "name": "Delta assets",
                "version": "1.0.1",
                "min_runtime": "0.3.0",
                "legacy": False,
                "target": {
                    "cpu": {"arch": "aarch64", "endian": "le", "pointer_bits": 64},
                    "gpu": {"backends": ["gles"]},
                    "memory": {"min_ram_kb": 32768, "stream_verify": True},
                    "io": {"filesystem": True, "network": False},
                },
                "entry": "data/blob.bin",
                "profiles": ["hdpi"],
            },
            "entries": {},
        },
    ]


def main() -> None:
    FIXTURES.mkdir(parents=True, exist_ok=True)
    expected = {}
    produced: dict[str, bytes] = {}
    for spec in fixture_specs():
        manifest = dict(spec["manifest"])
        entries = dict(spec["entries"])
        sign_secret = spec.get("sign_secret")
        extra_flags = 0
        delta_info = None
        if spec.get("delta_from"):
            base = produced[spec["delta_from"]]
            target = produced[spec["delta_to"]]
            block, patch = delta_payload(base, target)
            manifest.update(block)
            entries[DELTA_ENTRY] = patch
            extra_flags = FLAG_DELTA
            delta_info = {
                "base_file": next(item["file"] for item in fixture_specs()
                                  if item["key"] == spec["delta_from"]),
                "target_file": next(item["file"] for item in fixture_specs()
                                    if item["key"] == spec["delta_to"]),
                "base_sha256": sha256_hex(base),
                "target_sha256": sha256_hex(target),
                "target_size": len(target),
                "patch_size": len(patch),
            }
        file_bytes, values = build_container(
            manifest, entries, type_id=spec["type_id"],
            trailer=spec["trailer"], encoding=spec["encoding"],
            sign_secret=sign_secret, extra_flags=extra_flags)
        if delta_info is not None:
            values["delta"] = delta_info
        produced[spec["key"]] = file_bytes
        (FIXTURES / spec["file"]).write_bytes(file_bytes)
        expected[spec["key"]] = {"file": spec["file"], **values}
    (FIXTURES / "container_expected.json").write_text(
        json.dumps(expected, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print("wrote", ", ".join(item["file"] for item in expected.values()))


if __name__ == "__main__":
    main()
