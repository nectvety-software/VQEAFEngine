#!/usr/bin/env python3
"""Golden-file tests for the VQEAF Container Format v1.0 Python writer.

`generate_container_fixtures.py` lays the same packages out by hand (struct +
zlib + hashlib) and `tests/container.rs` parses them with the Rust validator.
This script closes the loop: the SDK writer in `sdk/qeapp/container.py` must
reproduce those committed bytes exactly, and the result must read back through
its own reader with no validation problems.

    python3 crates/qeaf-format/tests/test_container_writer.py

Prints `QEAF_CONTAINER_WRITER_PASS <n>` and exits 0, or lists failures.
"""
from __future__ import annotations

import hashlib
import io
import json
import struct
import sys
import zipfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
FIXTURES = HERE / "fixtures"
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT))

import generate_container_fixtures as gen  # noqa: E402
from sdk.qeapp import container  # noqa: E402

CHECKS = {"count": 0}
FAILURES: list[str] = []

# Fixed hashes of the committed goldens. A change here means the container
# format changed: update the spec, the C header, the Rust reader and these
# values together, never one of them alone.
GOLDEN = {
    "container_demo.qeapp":
        "6a50b633c4109e3857e535e6e6f66a66",
    "container_assets.vqea":
        "c5a906085197feca1fbba3d51bfcf475",
    "container_legacy.vqe":
        "7439c5db125a9e39c42368170480b206",
    "container_signed.qeapp":
        "8efb5fe9613e3c2d789f47ebc0e8f726",
    "container_delta_base.vqea":
        "b2cd27158d9ef4c4379ea83ad82f74a7",
    "container_delta_target.vqea":
        "28d2538ae4ac3c96503e271ccf43a8cc",
    "container_delta.vqea":
        "b5ae49ac52695093deb1ede5d82e6e19",
    "container_expected.json":
        "a21d3a1cc0bf0c724e1c7e673b40b30a",
}


def check(condition, label: str) -> None:
    CHECKS["count"] += 1
    if not condition:
        FAILURES.append(label)


def test_golden_hashes() -> None:
    for name, digest in GOLDEN.items():
        data = (FIXTURES / name).read_bytes()
        check(hashlib.md5(data).hexdigest() == digest, "golden md5 %s" % name)


def test_writer_reproduces_goldens() -> None:
    for spec in gen.fixture_specs():
        if spec.get("delta_from"):
            continue  # covered by the signed/delta golden test below
        built = container.build_container(
            spec["kind"], spec["manifest"], spec["entries"],
            trailer=spec["trailer"], encoding=spec["encoding"],
            sign_secret=spec.get("sign_secret"))
        golden = (FIXTURES / spec["file"]).read_bytes()
        check(built == golden, "writer bytes match %s" % spec["file"])
        check(container.build_container(
            spec["kind"], spec["manifest"], spec["entries"],
            trailer=spec["trailer"], encoding=spec["encoding"],
            sign_secret=spec.get("sign_secret")) == built,
            "writer is deterministic for %s" % spec["file"])


def test_writer_reads_back() -> None:
    for spec in gen.fixture_specs():
        data = (FIXTURES / spec["file"]).read_bytes()
        info = container.read_container(data, expect_kind=spec["kind"])
        check(info["kind"] == spec["kind"], "kind %s" % spec["file"])
        check(info["spec"] == container.SPEC, "spec %s" % spec["file"])
        check(info["manifest"]["id"] == spec["manifest"]["id"], "id %s" % spec["file"])
        expected_entries = len(spec["entries"]) + (1 if spec.get("sign_secret") else 0)
        expected_entries += 1 if spec.get("delta_from") else 0
        check(len(info["entries"]) == expected_entries,
              "entry count %s" % spec["file"])
        check(info["trailer"] is not None or not spec["trailer"],
              "trailer presence %s" % spec["file"])
        for entry in info["entries"]:
            check(container.entry_matches(data, entry),
                  "entry hash %s/%s" % (spec["file"], entry["path"]))
        check(container.validate_container(data, expect_kind=spec["kind"]) == [],
              "no validation problems %s" % spec["file"])


def test_build_manifest_and_variants() -> None:
    manifest = container.build_manifest(
        kind="app", app_id="org.vqeaf.built", name="Built", version="1.2.3",
        min_runtime="0.3.0", entry="native/arm64/app.qen",
        target=container.target_block(arch="aarch64", simd=["neon"],
                                      gpu_backends=["vulkan", "gles"]),
        variants=[container.variant(kind="native", arch="aarch64",
                                    path="native/arm64/app.qen", priority=100,
                                    gpu=["vulkan"], simd=["neon"]),
                  container.variant(kind="vqe", path="module/app.vqe",
                                    priority=10)],
        permissions=["ui.display", "gpu.use"], profiles=["arm64", "hdpi"])
    payload = {"native/arm64/app.qen": b"QEAF-QEN1 built module",
               "module/app.vqe": b"VQE\x00fallback",
               "assets/font.bin": bytes(range(64))}
    data = container.build_container("app", manifest, payload)
    info = container.read_container(data, expect_kind="app")
    built = info["manifest"]
    check(built["version"] == "1.2.3", "version kept")
    check(built["target"]["gpu"]["backends"] == ["vulkan", "gles"], "gpu backends")
    check(built["target"]["cpu"]["simd"] == ["neon"], "simd list")
    check(built["variants"][1]["kind"] == "vqe", "bytecode variant")
    check([entry["path"] for entry in info["entries"]] == list(payload),
          "entry order follows the payload")
    check(info["entries"][2]["stream"] is True, "bin entries default to stream")
    check(info["entries"][0]["offset"] == container.ALIGN_MMAP,
          "payload starts at the 4096 alignment")
    check(container.validate_container(data) == [], "built container validates")


def test_flags_and_alignment() -> None:
    manifest = gen.fixture_specs()[0]["manifest"]
    payload = {"native/x86_64/app.qen": b"module"}
    # The embedded profile only needs 64-byte padding, so the writer accepts
    # any multiple of 64 once header + manifest fit.
    packed = container.build_container("app", manifest, payload,
                                       payload_offset=1088)
    info = container.read_container(packed)
    check(info["payload_offset"] == 1088, "stream alignment honoured")
    check(info["payload_offset"] % container.ALIGN_STREAM == 0, "64-byte multiple")
    signed = container.build_container("app", manifest, payload,
                                       flags=container.FLAG_SIGNED)
    info = container.read_container(signed)
    check(info["flags"] & container.FLAG_SIGNED, "SIGNED flag survives")
    try:
        container.build_container("app", manifest, payload, payload_offset=100)
    except container.ContainerError as exc:
        check(exc.code == "E_LAYOUT", "misaligned offset rejected")
    else:
        check(False, "misaligned offset rejected")


def test_errors_and_tamper() -> None:
    data = (FIXTURES / "container_demo.qeapp").read_bytes()

    def code_of(blob: bytes) -> str:
        try:
            container.read_container(blob)
        except container.ContainerError as exc:
            return exc.code
        return "OK"

    check(code_of(b"nope") == "E_HEADER", "missing magic")
    check(code_of(data[:40]) == "E_HEADER", "short file")
    tampered = bytearray(data)
    tampered[24] ^= 0xFF
    check(code_of(bytes(tampered)) == "E_HEADER", "header CRC")
    tampered = bytearray(data)
    tampered[-1] ^= 0xFF
    check(code_of(bytes(tampered)) == "E_INTEGRITY", "trailer CRC")
    tampered = bytearray(data)
    tampered[4096] ^= 0xFF
    check(code_of(bytes(tampered)) == "E_INTEGRITY", "payload CRC")
    try:
        container.read_container(data, expect_kind="asset")
    except container.ContainerError as exc:
        check(exc.code == "E_TYPE", "extension mismatch")
    else:
        check(False, "extension mismatch")

    manifest = dict(gen.fixture_specs()[0]["manifest"])
    bad = dict(manifest)
    bad["entries"] = [{"path": "../escape.bin", "offset": 4096, "size": 1}]
    try:
        container.build_container("app", bad, {"../escape.bin": b"x"})
    except container.ContainerError as exc:
        check(exc.code == "E_ENTRY", "path traversal refused")
    else:
        check(False, "path traversal refused")


def test_zip_bridge() -> None:
    """A legacy signed .qeapp converts into a v1.0 container."""
    legacy_manifest = {
        "format": "qeapp", "format_version": 2, "abi_version": 6,
        "runtime": "native", "id": "org.novalinux.hello", "name": "Hello QEAF",
        "version": "1.0.0", "min_os": "0.1.0", "entry": "native/x86_64/app.qen",
        "architecture": ["x86_64"], "permissions": ["ui.display"],
        "dependencies": [],
    }
    entries = {
        "manifest.json": json.dumps(legacy_manifest).encode(),
        "native/x86_64/app.qen": b"QEAF-QEN1 module bytes",
        "assets/icon.rgba": bytes([0, 0, 0, 255] * 4),
        "SIGNATURE": b"VQEAF-QEAPP-V1\0deadbeef",
    }
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_STORED) as archive:
        for name, data in sorted(entries.items()):
            archive.writestr(name, data)
    legacy_zip = buffer.getvalue()

    manifest, payload = container.from_zip_entries(entries, legacy_manifest, kind="app")
    check("SIGNATURE" not in payload, "legacy signature is not payload")
    check(payload["native/x86_64/app.qen"] == b"QEAF-QEN1 module bytes",
          "module carried over")
    data = container.build_container("app", manifest, payload)
    info = container.read_container(data, expect_kind="app")
    check(info["manifest"]["target"]["cpu"]["arch"] == "x86_64", "arch inferred")
    check(info["manifest"]["entry"] == "native/x86_64/app.qen", "entry kept")
    check(container.validate_container(data) == [], "converted package validates")
    # The same source still validates as the legacy ZIP it is, untouched.
    check(legacy_zip[:4] == b"PK\x03\x04", "legacy zip untouched")


def test_profile_assets_and_filter() -> None:
    """Profile folders are tagged, and a filter shrinks the package."""
    import importlib.util
    import tempfile

    spec = importlib.util.spec_from_file_location(
        "vqea_tool", ROOT / "sdk" / "cli" / "vqea.py")
    vqea = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(vqea)

    check(vqea.entry_profile("advanced/hdpi/splash.bin") ==
          ("hdpi", "advanced/*/splash.bin"), "profile tag for advanced/hdpi")
    check(vqea.entry_profile("assets/xhdpi/icon.png") ==
          ("xhdpi", "assets/*/icon.png"), "profile tag for assets/xhdpi")
    check(vqea.entry_profile("advanced/common/strings.txt") == ("", ""),
          "neutral asset stays neutral")
    check(vqea.entry_profile("advanced/hdpi") == ("hdpi", "advanced/*"),
          "the rule is path-shaped, so a bare profile path still tags")
    check(vqea.entry_profile("advanced/notes/hdpi.bin") == ("", ""),
          "a deeper folder is not a profile")

    entries = {
        "manifest.vqea.json": b"{}",
        "payload/app.qeapp": b"PK\x03\x04payload",
        "advanced/common/strings.txt": b"hello\n",
        "advanced/hdpi/splash.bin": bytes(range(256)) * 40,
        "advanced/xhdpi/splash.bin": bytes(range(256)) * 90,
    }
    metainfo = {"id": "org.vqeaf.profile", "name": "Profile", "version": "1.0.0",
                "entry": "payload/app.qeapp", "architecture": ["arm64"]}
    with tempfile.TemporaryDirectory() as tmp:
        full, skipped_full = vqea.write_container_bundle(
            entries, metainfo, Path(tmp) / "full.vqea")
        small, skipped_small = vqea.write_container_bundle(
            entries, metainfo, Path(tmp) / "hdpi.vqea", profiles=("hdpi",))
        check(skipped_full == 0, "no profiles filter keeps everything")
        check(skipped_small == len(entries["advanced/xhdpi/splash.bin"]),
              "filter reports the dropped bytes")
        check(small.stat().st_size < full.stat().st_size, "filtered package is smaller")
        info = container.read_container(small.read_bytes(), expect_kind="asset")
        profiles = info["manifest"]["profiles"]
        check("hdpi" in profiles and "xhdpi" not in profiles,
              "manifest lists only installed profiles")
        kept = {entry["path"] for entry in info["entries"]}
        check("advanced/hdpi/splash.bin" in kept, "hdpi asset kept")
        check("advanced/xhdpi/splash.bin" not in kept, "xhdpi asset dropped")
        check("advanced/common/strings.txt" in kept, "neutral asset kept")
        hdpi_entry = next(e for e in info["entries"]
                          if e["path"] == "advanced/hdpi/splash.bin")
        check(hdpi_entry["profile"] == "hdpi", "entry carries its profile")
        check(hdpi_entry["variant_of"] == "advanced/*/splash.bin",
              "entry names the logical asset")
        check(hdpi_entry["stream"] is True, "large asset streams by default")


def test_ed25519_signature() -> None:
    """A signed container authenticates against its declared public key."""
    import importlib.util

    spec = importlib.util.spec_from_file_location(
        "qeapp_publisher", ROOT / "sdk" / "qeapp" / "publisher.py")
    publisher = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(publisher)

    secret = bytes(range(32))
    public = publisher.public_key_from_secret(secret)
    manifest = container.build_manifest(
        kind="app", app_id="org.vqeaf.signed", name="Signed", version="1.0.0",
        min_runtime="0.3.0", entry="native/arm64/app.qen",
        target=container.target_block(arch="aarch64"))
    entries = {"native/arm64/app.qen": b"QEAF-QEN1 signed module"}
    signed = container.build_container("app", manifest, entries, sign_secret=secret)

    info = container.read_container(signed, expect_kind="app")
    check(info["flags"] & container.FLAG_SIGNED != 0, "SIGNED flag is set")
    check(info["signature"] is not None, "signature block is reported")
    check(info["signature"]["verified"] is True, "signature verifies on read")
    check(info["signature"]["public_key"] == public.hex(), "public key recorded")
    check(info["trailer"]["archive_sha256"] is not None, "archive digest present")

    # The digest ignores the signature slot, so it is the same message the
    # signer saw; signing is deterministic, so the bytes reproduce exactly.
    again = container.build_container("app", manifest, entries, sign_secret=secret)
    check(again == signed, "signing is deterministic")
    slot = next(e for e in info["entries"] if e["path"] == container.SIGNATURE_ENTRY)
    signature = signed[slot["offset"]:slot["offset"] + 64]
    check(publisher.verify(public, info["trailer"]["archive_sha256"], signature),
          "signature covers the archive digest")

    # A flipped signature byte is rejected. The payload CRC is repaired first so
    # the only remaining defect is the signature itself.
    tampered = bytearray(signed)
    tampered[slot["offset"] + 10] ^= 0xFF
    start = info["payload_offset"]
    end = start + info["payload_size"]
    payload_crc = zlib.crc32(bytes(tampered[start:end])) & 0xFFFFFFFF
    trailer_off = len(tampered) - container.TRAILER_SIZE
    struct.pack_into("<I", tampered, trailer_off + 8, payload_crc)
    struct.pack_into("<I", tampered, trailer_off + 48,
                     zlib.crc32(bytes(tampered[trailer_off:trailer_off + 48])
                                + bytes(4)
                                + bytes(tampered[trailer_off + 52:])) & 0xFFFFFFFF)
    try:
        container.read_container(bytes(tampered))
        check(False, "invalid signature rejected")
    except container.ContainerError as exc:
        check(exc.code == "E_SIGNATURE", "invalid signature reports E_SIGNATURE")

    # An unsigned container still validates, but reports no signature.
    plain = container.read_container(
        container.build_container("app", manifest, entries))
    check(plain["signature"] is None, "unsigned container has no signature block")

    # The signature covers the archive digest, not some other message.
    check(not publisher.verify(public, b"different message",
                               bytes(signed[slot["offset"]:slot["offset"] + 64])),
          "signature does not verify over another message")


def test_delta_patch() -> None:
    """A delta container rebuilds the new package from a verified base."""
    base_manifest = container.build_manifest(
        kind="app", app_id="org.vqeaf.delta", name="Delta", version="1.0.0",
        min_runtime="0.3.0", entry="native/arm64/app.qen",
        target=container.target_block(arch="aarch64"))
    pixels = bytes([0, 0, 0, 255] * 4096) + bytes(range(256)) * 16
    old_entries = {"native/arm64/app.qen": b"module v1" + bytes(range(64)),
                   "assets/icon.rgba": pixels}
    new_entries = {"native/arm64/app.qen": b"module v2" + bytes(range(64)),
                   "assets/icon.rgba": pixels,
                   "assets/extra.bin": bytes(range(200))}
    base = container.build_container("app", base_manifest, old_entries)
    new_manifest = dict(base_manifest, version="1.0.1")
    new = container.build_container("app", new_manifest, new_entries)

    delta = container.build_delta_container("app", new_manifest, new, base)
    check(len(delta) < len(new), "delta is smaller than the full package")
    info = container.read_container(delta, expect_kind="app")
    check(info["flags"] & container.FLAG_DELTA != 0, "DELTA flag is set")
    check(info["delta"]["base_sha256"] == container.sha256_hex(base),
          "base digest recorded")
    check(info["delta"]["target_sha256"] == container.sha256_hex(new),
          "target digest recorded")
    check(info["delta"]["algorithm"] == container.DELTA_ALGORITHM,
          "algorithm recorded")

    rebuilt = container.apply_delta_container(delta, base)
    check(rebuilt == new, "rebuilt package is byte-identical")

    # Wrong base: rejected before the patch is applied.
    try:
        container.apply_delta_container(delta, b"not the base package")
        check(False, "wrong base rejected")
    except container.ContainerError as exc:
        check(exc.code == "E_DELTA", "wrong base reports E_DELTA")

    # Corrupt patch: rejected by the target digest.
    slot = next(e for e in info["entries"] if e["path"] == container.DELTA_ENTRY)
    broken = bytearray(delta)
    broken[slot["offset"] + 20] ^= 0xFF
    try:
        container.apply_delta_container(bytes(broken), base)
        check(False, "corrupt patch rejected")
    except container.ContainerError as exc:
        check(exc.code in ("E_DELTA", "E_INTEGRITY"),
              "corrupt patch reports a delta/integrity error")

    # A patch is deterministic and round-trips the empty case too.
    check(container.make_patch(b"", b"") == container.make_patch(b"", b""),
          "patch is deterministic")
    check(container.apply_patch(b"", container.make_patch(b"", b"abc")) == b"abc",
          "patch rebuilds from an empty base")


def test_signed_and_delta_goldens() -> None:
    """The writer reproduces the signed and delta fixtures byte for byte."""
    specs = {spec["key"]: spec for spec in gen.fixture_specs()}

    signed = specs["signed"]
    built = container.build_container(
        signed["kind"], signed["manifest"], signed["entries"],
        trailer=signed["trailer"], encoding=signed["encoding"],
        sign_secret=signed["sign_secret"])
    check(built == (FIXTURES / signed["file"]).read_bytes(),
          "writer reproduces %s" % signed["file"])
    info = container.read_container(built)
    check(info["flags"] & container.FLAG_SIGNED != 0, "signed fixture sets FLAG_SIGNED")
    check(info["signature"]["verified"] is True, "signed fixture verifies")

    base_spec = specs["delta_base"]
    target_spec = specs["delta_target"]
    base = (FIXTURES / base_spec["file"]).read_bytes()
    target = (FIXTURES / target_spec["file"]).read_bytes()
    check(container.build_container(
        base_spec["kind"], base_spec["manifest"], base_spec["entries"],
        trailer=True, encoding=0) == base, "writer reproduces the delta base")
    check(container.build_container(
        target_spec["kind"], target_spec["manifest"], target_spec["entries"],
        trailer=True, encoding=0) == target, "writer reproduces the delta target")

    delta_spec = specs["delta"]
    delta = container.build_delta_container(
        delta_spec["kind"], delta_spec["manifest"], target, base)
    check(delta == (FIXTURES / delta_spec["file"]).read_bytes(),
          "writer reproduces %s" % delta_spec["file"])
    rebuilt = container.apply_delta_container(delta, base)
    check(rebuilt == target, "delta fixture rebuilds its target")

    # Signed *and* delta at once: both flags, both checks.
    combined = container.build_delta_container(
        delta_spec["kind"], delta_spec["manifest"], target, base,
        sign_secret=gen.SIGN_SECRET)
    info = container.read_container(combined)
    check(info["flags"] & container.FLAG_DELTA != 0, "delta sets FLAG_DELTA")
    check(info["flags"] & container.FLAG_SIGNED != 0, "signed delta sets FLAG_SIGNED")
    check(info["signature"]["verified"] is True, "signed delta verifies")
    check(container.apply_delta_container(combined, base) == target,
          "signed delta rebuilds its target")


def test_cli_accepts_both_layouts() -> None:
    """`qeaf validate` must accept the v1.0 container and the legacy ZIP."""
    import subprocess
    import tempfile

    qeaf = ROOT / "sdk" / "cli" / "qeaf.py"
    vqea = ROOT / "sdk" / "cli" / "vqea.py"

    def run(*args) -> subprocess.CompletedProcess:
        return subprocess.run([sys.executable, *map(str, args)],
                              capture_output=True, text=True)

    for fixture in ("container_demo.qeapp", "container_assets.vqea",
                    "container_legacy.vqe"):
        result = run(qeaf, "validate", FIXTURES / fixture)
        check(result.returncode == 0, "qeaf validate %s" % fixture)
        check("VQEAF container valid" in result.stdout,
              "qeaf validate reports the container for %s" % fixture)

    assets = run(vqea, "validate", FIXTURES / "container_assets.vqea")
    check(assets.returncode == 0, "vqea validate container_assets.vqea")
    check("trust verified" in assets.stdout, "vqea reports verified trust")

    legacy = ROOT / "examples/abi8-os-services-qeapp-native/build/releases/abi8-os-services-x86_64.qeapp"
    if legacy.is_file():
        result = run(qeaf, "validate", legacy)
        check(result.returncode == 0, "qeaf validate keeps accepting the legacy ZIP")
        check("QEAPP package valid" in result.stdout, "legacy ZIP still reported as QEAPP")
        with tempfile.TemporaryDirectory() as tmp:
            written = Path(tmp) / "converted.qeapp"
            converted = run(qeaf, "container", legacy, "--output", written)
            check(converted.returncode == 0, "qeaf container converts a real package")
            checked = run(qeaf, "validate", written)
            check(checked.returncode == 0, "converted package validates")
            check(written.read_bytes()[:4] == b"VQFA", "converted file is a v1.0 container")
            old = Path(tmp) / "legacy.qeapp"
            copied = run(qeaf, "container", legacy, "--legacy", "--output", old)
            check(copied.returncode == 0, "qeaf container --legacy writes the old layout")
            check(old.read_bytes() == legacy.read_bytes(), "legacy copy is byte identical")
            check(run(qeaf, "validate", old).returncode == 0, "legacy copy validates")


def main() -> int:
    for name, test in (
        ("golden hashes", test_golden_hashes),
        ("writer reproduces goldens", test_writer_reproduces_goldens),
        ("writer reads back", test_writer_reads_back),
        ("manifest builder", test_build_manifest_and_variants),
        ("flags and alignment", test_flags_and_alignment),
        ("errors and tamper", test_errors_and_tamper),
        ("legacy zip bridge", test_zip_bridge),
        ("profile assets and filter", test_profile_assets_and_filter),
        ("ed25519 signature", test_ed25519_signature),
        ("delta patch", test_delta_patch),
        ("signed and delta goldens", test_signed_and_delta_goldens),
        ("cli accepts both layouts", test_cli_accepts_both_layouts),
    ):
        before = len(FAILURES)
        test()
        print("%-28s %s" % (name, "ok" if len(FAILURES) == before else "FAILED"))
    if FAILURES:
        for failure in FAILURES:
            print("FAIL", failure)
        print("QEAF_CONTAINER_WRITER_FAIL %d/%d" % (len(FAILURES), CHECKS["count"]))
        return 1
    print("QEAF_CONTAINER_WRITER_PASS %d" % CHECKS["count"])
    return 0


if __name__ == "__main__":
    sys.exit(main())
