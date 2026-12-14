"""Unit tests for the .vqea container compiler.

Run with: python -m unittest product/vqeafengine/test_vqea.py
The tests do not need the QEAF SDK or a C compiler: they exercise the
container, manifest, hashing, signing and extraction layers with a fake
already-built .qeapp.
"""
from __future__ import annotations

import hashlib
import json
import os
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import vqea


class VqeaTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.project = self.root / "Demo App"
        (self.project / "packaging").mkdir(parents=True)
        (self.project / "build" / "releases").mkdir(parents=True)
        (self.project / "manifest.json").write_text(json.dumps({
            "format": "qeapp",
            "format_version": 2,
            "id": "org.example.demo",
            "name": "Demo",
            "version": "1.2.3",
            "min_os": "0.1.0",
            "entry": "bin/demo.qen",
            "architecture": ["x86_64"],
            "permissions": [],
            "dependencies": [],
            "abi_version": 6,
        }), encoding="utf-8")
        (self.project / "packaging" / "package.json").write_text(
            json.dumps({"name": "demo"}), encoding="utf-8")
        self.package = self.project / "build" / "releases" / "demo.qeapp"
        with zipfile.ZipFile(self.package, "w") as archive:
            archive.writestr("manifest.json", b"{}")
            archive.writestr("bin/demo.qen", b"native")
        self.font = self.root / "fonts" / "Test" / "Test-Regular.ttf"
        self.font.parent.mkdir(parents=True)
        self.font.write_bytes(b"\x00\x01\x00\x00test-font")
        (self.font.parent / "OFL.txt").write_text("SIL OFL test", encoding="utf-8")
        self.advanced = self.project / "advanced"
        self.advanced.mkdir()
        (self.advanced / "theme.json").write_text('{"accent":"violet"}', encoding="utf-8")

    def tearDown(self) -> None:
        self.temp.cleanup()

    def build(self) -> tuple[Path, dict]:
        return vqea.build_bundle(
            self.project, "release", sdk_cli=None, no_build=True,
            fonts=(self.font,), advanced_dir=self.advanced,
        )

    def test_package_fields_match_the_payload(self) -> None:
        """`package` is the source of truth for the OS parser.

        `asset_library` and `fonts` also carry `size`/`sha256`; the runtime must
        read the package object, and the SDK must keep it byte-accurate.
        """
        bundle, metadata = self.build()
        entries = vqea.read_bundle(bundle)
        payload = entries[metadata["entry"]]
        package = metadata["package"]
        self.assertEqual(package["path"], metadata["entry"])
        self.assertEqual(package["size"], len(payload))
        self.assertEqual(package["sha256"],
                         hashlib.sha256(payload).hexdigest())
        # The on-disk manifest preserves the same truth after signing.
        manifest = json.loads(entries[vqea.MANIFEST_NAME])
        self.assertEqual(manifest["package"]["size"], len(payload))
        self.assertEqual(manifest["package"]["sha256"],
                         hashlib.sha256(payload).hexdigest())

    def test_build_validate_and_extract(self) -> None:
        bundle, metadata = self.build()
        self.assertTrue(bundle.is_file())
        self.assertEqual(metadata["format"], "vqea")
        self.assertEqual(metadata["id"], "org.example.demo")
        self.assertEqual(metadata["fonts"][0]["name"], "Test-Regular")
        self.assertIn("embedded-fonts", metadata["advanced"]["features"])
        self.assertIn("advanced-assets", metadata["advanced"]["features"])

        preview = vqea.validate_bundle(bundle)
        self.assertEqual(preview["version"], "1.2.3")
        self.assertEqual(preview["package"]["name"], "demo.qeapp")
        self.assertEqual(preview["container"]["entries"], 6)
        self.assertEqual(preview["container"]["size"], bundle.stat().st_size)

        output = self.root / "extracted"
        written = vqea.extract_bundle(bundle, output)
        self.assertIn("payload/demo.qeapp", written)
        self.assertIn("advanced/theme.json", written)
        self.assertTrue((output / "payload" / "demo.qeapp").is_file())
        self.assertEqual(
            (output / "fonts" / "licenses" / "OFL.txt").read_text(encoding="utf-8"),
            "SIL OFL test",
        )

    def test_build_is_deterministic(self) -> None:
        first, _ = self.build()
        first_bytes = first.read_bytes()
        second, _ = self.build()
        self.assertEqual(first_bytes, second.read_bytes())

    def test_tampered_payload_is_rejected(self) -> None:
        bundle, _ = self.build()
        entries = vqea.read_bundle(bundle)
        entries["payload/demo.qeapp"] = entries["payload/demo.qeapp"] + b"tamper"
        tampered = self.root / "tampered.vqea"
        vqea.write_bundle(entries, tampered)
        with self.assertRaises(vqea.VQEAError):
            vqea.validate_bundle(tampered)

    def test_public_sign_entries_signs_a_hand_built_container(self) -> None:
        """Another tool (the NovaLinux test-package builder) must be able to
        sign a container without reaching into `vqea._signature`."""
        bundle, _ = self.build()
        entries = vqea.read_bundle(bundle)
        entries.pop(vqea.SIGNATURE_NAME)
        signature = vqea.sign_entries(entries)
        self.assertRegex(signature, r"^[0-9a-f]{64}$")
        # The public helper and the internal one must agree: same bytes, same key.
        self.assertEqual(signature, vqea._signature(entries))
        entries[vqea.SIGNATURE_NAME] = signature.encode("ascii")
        target = self.root / "hand-built.vqea"
        vqea.write_bundle(entries, target)
        self.assertEqual(vqea.validate_bundle(target)["id"], "org.example.demo")

        # A placeholder signature is exactly what this replaces, and it must fail.
        entries[vqea.SIGNATURE_NAME] = b"0" * 64
        vqea.write_bundle(entries, target)
        with self.assertRaises(vqea.VQEAError) as caught:
            vqea.validate_bundle(target)
        self.assertEqual(caught.exception.code, "SIGNATURE_INVALID")

    def test_the_product_path_forwards_to_the_one_implementation(self) -> None:
        """`product/vqeafengine/vqea.py` must stay a forwarder.

        It used to be a byte-for-byte copy and the copies drifted:
        `sign_entries` was added to `sdk/cli/vqea.py` only, while the product
        copy kept calling the private `_signature`. A shim cannot drift, so
        load the product path and check where the code really lives.
        """
        shim = Path(vqea.__file__).resolve()
        implementation = Path(vqea._signature.__code__.co_filename).resolve()
        expected = (Path(__file__).resolve().parents[2] /
                    "sdk" / "cli" / "vqea.py").resolve()
        self.assertEqual(implementation, expected,
                         "the product path is not forwarding to sdk/cli/vqea.py")
        self.assertNotEqual(shim, implementation)
        self.assertNotIn("def _signature(", shim.read_text(encoding="utf-8"),
                         "product/vqeafengine/vqea.py has a second implementation")

    def test_missing_project_manifest_is_rejected(self) -> None:
        (self.project / "manifest.json").unlink()
        with self.assertRaises(vqea.VQEAError):
            self.build()

    # -- size ceilings ----------------------------------------------------

    def test_default_ceilings_match_the_old_numbers(self) -> None:
        self.assertEqual(vqea._bundle_limits(), (16 * 1024 * 1024, 96, 16 * 1024 * 1024))

    def test_unlimited_lifts_ceilings_but_keeps_the_bomb_guard(self) -> None:
        limits = vqea._bundle_limits({"bundle": 0, "entries": 0, "entry": 0})
        self.assertEqual(limits, (
            vqea.HARD_MAX_BUNDLE, vqea.HARD_MAX_BUNDLE, vqea.HARD_MAX_ENTRY))

    def test_cli_limits_beat_the_environment(self) -> None:
        os.environ["VQEAF_VQEA_MAX_BUNDLE"] = "1024"
        try:
            self.assertEqual(vqea._bundle_limits({"bundle": 2_097_152})[0], 2_097_152)
        finally:
            del os.environ["VQEAF_VQEA_MAX_BUNDLE"]

    def test_invalid_env_limit_is_rejected(self) -> None:
        os.environ["VQEAF_VQEA_MAX_BUNDLE"] = "not-a-number"
        try:
            with self.assertRaises(vqea.VQEAError) as caught:
                vqea._bundle_limits()
            self.assertEqual(caught.exception.code, "INVALID_LIMIT")
        finally:
            del os.environ["VQEAF_VQEA_MAX_BUNDLE"]

    def test_entry_ceiling_still_rejects_by_default(self) -> None:
        library = self.root / "library"
        for index in range(120):
            folder = library / f"set{index % 3}"
            folder.mkdir(parents=True, exist_ok=True)
            (folder / f"img{index}.png").write_bytes(b"png")
        entries, _ = vqea.bundle_entries(
            self.project, "release", self.package, library_dir=library)
        self.assertGreater(len(entries), 96)
        with self.assertRaises(vqea.VQEAError) as caught:
            vqea.write_bundle(entries, self.root / "too-many.vqea")
        self.assertEqual(caught.exception.code, "TOO_MANY_ENTRIES")

    # -- image library ----------------------------------------------------

    def test_library_is_attached_and_verified(self) -> None:
        library = self.root / "library"
        (library / "alpha").mkdir(parents=True)
        (library / "beta").mkdir(parents=True)
        (library / "alpha" / "one.png").write_bytes(b"AAAA")
        (library / "beta" / "two.png").write_bytes(b"BBBBBB")
        bundle, metadata = vqea.build_bundle(
            self.project, "release", sdk_cli=None, no_build=True,
            library_dir=library, limits={"entries": 0},
        )
        assets = metadata["asset_library"]
        self.assertEqual(assets["file_count"], 2)
        self.assertEqual(assets["size"], 10)
        self.assertEqual(assets["roots"], ["alpha", "beta"])
        self.assertIn("asset-library", metadata["advanced"]["features"])

        preview = vqea.validate_bundle(bundle, {"entries": 0})
        self.assertTrue(preview["asset_library"]["verified"])
        extracted = vqea.extract_bundle(bundle, self.root / "out", {"entries": 0})
        self.assertIn("assets/alpha/one.png", extracted)
        self.assertEqual((self.root / "out" / "assets" / "beta" / "two.png").read_bytes(),
                         b"BBBBBB")

    def test_library_count_mismatch_is_rejected(self) -> None:
        library = self.root / "library"
        library.mkdir()
        (library / "one.png").write_bytes(b"png")
        bundle, _ = vqea.build_bundle(
            self.project, "release", sdk_cli=None, no_build=True,
            library_dir=library, limits={"entries": 0},
        )
        limits = {"bundle": 0, "entries": 0, "entry": 0}
        entries = vqea.read_bundle(bundle, limits)
        manifest = json.loads(entries[vqea.MANIFEST_NAME])
        manifest["asset_library"]["file_count"] = 7
        entries[vqea.MANIFEST_NAME] = json.dumps(manifest, sort_keys=True).encode()
        # Re-sign so the signature check passes and only the asset check can fail.
        entries[vqea.SIGNATURE_NAME] = vqea._signature(entries).encode("ascii")
        tampered = self.root / "asset-tampered.vqea"
        vqea.write_bundle(entries, tampered, limits)
        with self.assertRaises(vqea.VQEAError) as caught:
            vqea.validate_bundle(tampered, limits)
        self.assertEqual(caught.exception.code, "ASSET_MISMATCH")

    def test_bundle_without_library_is_unchanged(self) -> None:
        bundle, metadata = self.build()
        self.assertEqual(metadata["asset_library"]["file_count"], 0)
        self.assertNotIn("asset-library", metadata["advanced"]["features"])
        # A zero-count library block must not make an old-style bundle invalid.
        self.assertTrue(vqea.validate_bundle(bundle)["asset_library"]["verified"])

    def test_device_warnings_flag_what_exceeds_the_sdk_device_policy(self) -> None:
        library = self.root / "library"
        for index in range(120):
            folder = library / f"set{index % 3}"
            folder.mkdir(parents=True, exist_ok=True)
            (folder / f"img{index}.png").write_bytes(b"png")
        bundle, _ = vqea.build_bundle(
            self.project, "release", sdk_cli=None, no_build=True,
            library_dir=library, limits={"entries": 0, "bundle": 0, "entry": 0},
        )
        notes = vqea.device_warnings(bundle)
        self.assertTrue(any("entries" in note for note in notes), notes)
        self.assertFalse(vqea.device_warnings(self.package))


if __name__ == "__main__":
    unittest.main()
