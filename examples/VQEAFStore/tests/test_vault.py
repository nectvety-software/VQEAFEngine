import importlib.util
import os
from pathlib import Path
import unittest


PROJECT = Path(__file__).resolve().parents[1]


def load_vault():
    source = PROJECT / "tools" / "connect_vault.py"
    spec = importlib.util.spec_from_file_location("connect_vault_test", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class VaultTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.vault = load_vault()

    def require_dpapi(self):
        if os.name != "nt":
            self.skipTest("DPAPI is Windows-only")

    def test_seal_round_trip(self):
        self.require_dpapi()
        plaintext = b"// comment\nAPI = appX/tblY\nTOKEN = patSECRET\n"
        sealed = self.vault.seal(plaintext)
        self.assertTrue(sealed.startswith(b"VQVLT1\n"))
        self.assertNotIn(b"patSECRET", sealed)
        self.assertEqual(self.vault.unseal(sealed), plaintext)

    def test_unseal_rejects_bad_magic(self):
        with self.assertRaises(self.vault.VaultError):
            self.vault.unseal(b"not a vault")

    def test_unseal_rejects_tampered_payload(self):
        self.require_dpapi()
        sealed = bytearray(self.vault.seal(b"TOKEN = patSECRET\n"))
        # Flip one base64 character in the encrypted payload (the DPAPI
        # header itself is not covered by its integrity check).
        index = len(self.vault.MAGIC) + (len(sealed) - len(self.vault.MAGIC)) * 3 // 4
        sealed[index] = ord("A") if sealed[index] != ord("A") else ord("B")
        with self.assertRaises(self.vault.VaultError):
            self.vault.unseal(bytes(sealed))

    def test_mask_hides_token(self):
        masked = self.vault.mask("API = base/table\nTOKEN = abcdef123456\n")
        self.assertIn("API = base/table", masked)
        self.assertIn("abcdef...3456", masked)
        self.assertNotIn("123456", masked)

    def test_seal_file_writes_only_after_round_trip(self):
        self.require_dpapi()
        import tempfile
        with tempfile.TemporaryDirectory() as temp:
            source = Path(temp) / "connect.txt"
            target = Path(temp) / "connect.enc"
            source.write_text("API = a/b\nTOKEN = patSECRET\n", encoding="utf-8")
            self.vault.seal_file(source, target)
            self.assertTrue(target.is_file())
            self.assertEqual(self.vault.unseal(target.read_bytes()),
                             source.read_bytes())


if __name__ == "__main__":
    unittest.main()
