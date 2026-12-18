import importlib.util
from pathlib import Path
import unittest
import zlib


PROJECT = Path(__file__).resolve().parents[1]
TOOL = PROJECT / "tools" / "airtable_sync.py"


def load_tool():
    spec = importlib.util.spec_from_file_location("airtable_sync", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def make_png(width, height, rows):
    """Minimal 8-bit RGBA PNG with filter 0, for the decoder test."""
    def chunk(kind, data):
        return (len(data).to_bytes(4, "big") + kind + data +
                zlib.crc32(kind + data).to_bytes(4, "big"))
    raw = b"".join(b"\x00" + bytes(row) for row in rows)
    ihdr = (width.to_bytes(4, "big") + height.to_bytes(4, "big") +
            bytes([8, 6, 0, 0, 0]))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


class SyncToolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.sync = load_tool()

    def test_parse_connect(self):
        text = ("// comment\n"
                "API = app7L3FDYlhIdzIgh/tble5TvMN7pjDQDQD\n"
                "TOKEN = pat123\n")
        self.assertEqual(self.sync.parse_connect(text),
                         ("app7L3FDYlhIdzIgh", "tble5TvMN7pjDQDQD", "pat123"))

    def test_load_credentials_env_wins(self):
        import os
        from unittest import mock
        env = {"AIRTABLE_API": "envbase/envtable", "AIRTABLE_TOKEN": "envtoken"}
        with mock.patch.dict(os.environ, env, clear=False):
            self.assertEqual(self.sync.load_credentials(None),
                             ("envbase", "envtable", "envtoken"))

    def test_load_credentials_plaintext(self):
        import os
        import tempfile
        from unittest import mock
        with tempfile.TemporaryDirectory() as temp, \
                mock.patch.dict(os.environ, {}, clear=True):
            connect = Path(temp) / "connect.txt"
            connect.write_text("API = base/table\nTOKEN = pat1\n", encoding="utf-8")
            self.assertEqual(self.sync.load_credentials(connect),
                             ("base", "table", "pat1"))

    def test_load_credentials_sealed(self):
        import os
        import tempfile
        from unittest import mock
        if os.name != "nt":
            self.skipTest("DPAPI is Windows-only")
        vault = self.sync._load_vault()
        with tempfile.TemporaryDirectory() as temp, \
                mock.patch.dict(os.environ, {}, clear=True):
            connect = Path(temp) / "connect.txt"
            sealed = Path(temp) / "connect.enc"
            sealed.write_bytes(vault.seal(b"API = sbase/stable\nTOKEN = spat\n"))
            self.assertEqual(self.sync.load_credentials(connect),
                             ("sbase", "stable", "spat"))

    def test_load_credentials_missing(self):
        import os
        import tempfile
        from unittest import mock
        with tempfile.TemporaryDirectory() as temp, \
                mock.patch.dict(os.environ, {}, clear=True):
            with self.assertRaises(ValueError):
                self.sync.load_credentials(Path(temp) / "connect.txt")

    def test_parse_connect_rejects_incomplete(self):
        with self.assertRaises(ValueError):
            self.sync.parse_connect("API = onlybase\nTOKEN = pat123\n")

    def test_parse_table_spec(self):
        self.assertEqual(self.sync.parse_table_spec("tblABC:Games"), ("tblABC", "Games"))
        self.assertEqual(self.sync.parse_table_spec("tblABC"), ("tblABC", ""))
        with self.assertRaises(ValueError):
            self.sync.parse_table_spec(":Games")

    def test_fold_ascii(self):
        self.assertEqual(self.sync.fold_ascii("Ứng dụng Đồ họa"), "Ung dung Do hoa")
        self.assertEqual(self.sync.fold_ascii("Cửa hàng ứng dụng"), "Cua hang ung dung")

    def test_clean_text_keeps_vietnamese(self):
        self.assertEqual(self.sync.clean_text("  Cửa hàng\n ứng dụng  "),
                         "Cửa hàng ứng dụng")
        # Decomposed (NFD) input is normalised to NFC so glyphs are precomposed.
        self.assertEqual(self.sync.clean_text("Ti\u00ea\u0301ng Vi\u00ea\u0323t"),
                         "Tiếng Việt")

    def test_clean_text_collapses_whitespace(self):
        self.assertEqual(self.sync.clean_text("  a\n b\t c  "), "a b c")
        self.assertEqual(self.sync.clean_text(None), "")

    def test_normalize_defaults(self):
        record = {"id": "rec1", "createdTime": "t", "fields": {"Name": "Game"}}
        app = self.sync.normalize(record, "Games")
        self.assertEqual(app["category"], "Games")
        self.assertEqual(app["version"], "1.0.0")
        self.assertEqual(app["summary"], "Chưa có mô tả")
        self.assertEqual(app["screenshots"], [])

    def test_normalize_keeps_diacritics(self):
        record = {
            "id": "rec1",
            "fields": {"Name": "Trò chơi", "describe": "Chim bay qua ống"},
        }
        app = self.sync.normalize(record, "Trò chơi")
        self.assertEqual(app["name"], "Trò chơi")
        self.assertEqual(app["summary"], "Chim bay qua ống")
        self.assertEqual(app["id"], "rec1")

    def test_normalize_screenshots_and_dedupe(self):
        record = {
            "id": "rec1",
            "fields": {
                "Name": "Flappy",
                "describe": "Chim bay",
                "screenshots": "https://a/1.png\n\nhttps://a/2.png",
            },
        }
        app = self.sync.normalize(record, "Games")
        self.assertEqual(app["screenshots"], ["https://a/1.png", "https://a/2.png"])
        apps = self.sync.normalize_all([record, record], "Games")
        self.assertEqual(len(apps), 1)

    def test_c_string_escapes(self):
        self.assertEqual(self.sync.c_string('a"b\\c'), '"a\\"b\\\\c"')

    def test_rgb565(self):
        self.assertEqual(self.sync.rgb565(255, 255, 255), 0xFFFF)
        self.assertEqual(self.sync.rgb565(0, 0, 0), 0x0000)
        self.assertEqual(self.sync.rgb565(255, 0, 0), 0xF800)
        self.assertEqual(self.sync.rgb565(0, 255, 0), 0x07E0)
        self.assertEqual(self.sync.rgb565(0, 0, 255), 0x001F)

    def test_decode_png_rgba(self):
        png = make_png(2, 2, [
            [255, 0, 0, 255, 0, 255, 0, 255],
            [0, 0, 255, 128, 10, 20, 30, 0],
        ])
        width, height, pixels = self.sync.decode_png(png)
        self.assertEqual((width, height), (2, 2))
        self.assertEqual(pixels[0], (255, 0, 0, 255))
        self.assertEqual(pixels[1], (0, 255, 0, 255))
        self.assertEqual(pixels[2], (0, 0, 255, 128))
        self.assertEqual(pixels[3], (10, 20, 30, 0))

    def test_decode_png_rejects_non_png(self):
        self.assertIsNone(self.sync.decode_png(b"not a png"))

    def test_resize_nearest_caps_longest_edge(self):
        pixels = [(x, y, 0, 255) for y in range(4) for x in range(4)]
        width, height, out = self.sync.resize_nearest(4, 4, pixels, 2)
        self.assertEqual((width, height), (2, 2))
        self.assertEqual(len(out), 4)

    def test_render_c(self):
        apps = [{
            "id": "recSayHi",
            "name": 'Say "hi"',
            "summary": "Tóm tắt",
            "category": "Games",
            "version": "2.0",
            "download_url": "https://x/app.qeapp",
            "screenshots": ["a", "b"],
            "icon": {"w": 1, "h": 1, "pixels": [0xF800]},
        }]
        source = self.sync.render_c(apps)
        self.assertIn('#include "store_data.h"', source)
        self.assertIn('"Say \\"hi\\""', source)
        self.assertIn("store_app_id", source)
        self.assertIn('return "recSayHi";', source)
        self.assertIn('"Tóm tắt"', source)
        self.assertIn("return g_icon_0;", source)
        self.assertIn("if(width) *width = 1;", source)
        self.assertIn("return 1;", source)
        self.assertIn("return 2;", source)
        self.assertIn("0xf800", source)
        # No pointer table in data: every field is a function accessor.
        self.assertNotIn("store_app_t", source)

    def test_render_c_empty(self):
        source = self.sync.render_c([])
        self.assertIn("return 0;", source)
        self.assertIn("const uint16_t *store_app_icon", source)


if __name__ == "__main__":
    unittest.main()
