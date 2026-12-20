import importlib.util
import io
import json
from pathlib import Path
import sys
import tempfile
import threading
import time
import unittest
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


PROJECT = Path(__file__).resolve().parents[1]
TOOL = PROJECT / "tools" / "catalog_server.py"


def load_tool():
    spec = importlib.util.spec_from_file_location("catalog_server", TOOL)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


SAMPLES = [
    {"id": "recGame", "name": "Game A", "category": "Games", "version": "1.0.0",
     "download_url": "https://example.com/a.qeapp", "screenshots": ["s1", "s2"]},
    {"name": "Tool|B", "category": "Apps", "version": "2.0",
     "download_url": "https://example.com/b.qeapp\nnext", "screenshots": []},
]


def make_qeapp(pkg_id="org.example.demo", name="Demo App", version="1.2.0"):
    manifest = {
        "format": "qeapp", "format_version": 2, "abi_version": 9,
        "runtime": "native", "id": pkg_id, "name": name, "version": version,
        "entry": "native/x86_64/app.qen", "icon": "assets/icon.rgba",
        "architecture": ["x86_64"],
    }
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_STORED) as archive:
        archive.writestr("manifest.json", json.dumps(manifest))
        archive.writestr("native/x86_64/app.qen", b"QEAF-QEN1" + b"\0" * 64)
        archive.writestr("assets/icon.rgba", bytes(range(256)) * 64)
    return buffer.getvalue()


@contextmanager
def serve_bytes(data: bytes, path="/demo.qeapp"):
    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):  # noqa: N802
            if self.path.split("?", 1)[0] != path:
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def log_message(self, fmt, *args):
            pass

    httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    httpd.daemon_threads = True
    thread = threading.Thread(target=httpd.serve_forever, daemon=True)
    thread.start()
    try:
        yield f"http://127.0.0.1:{httpd.server_address[1]}{path}"
    finally:
        httpd.shutdown()
        httpd.server_close()


class BridgeHarness:
    def __init__(self, testcase, apps):
        self.temp = tempfile.TemporaryDirectory(prefix="vqeaf-store-bridge-")
        testcase.addCleanup(self.temp.cleanup)
        root = Path(self.temp.name)
        self.root = root
        self.cache = root / "catalog.json"
        self.cache.write_text(json.dumps({"apps": apps}, ensure_ascii=False), encoding="utf-8")
        self.downloads = root / "downloads"
        self.apps_dir = root / "apps"
        self.state_dir = root / "state"

    def start(self, server_module, **kwargs):
        service = server_module.StoreService(
            cache=self.cache, downloads=self.downloads, apps_dir=self.apps_dir,
            state_dir=self.state_dir, installer=kwargs.pop("installer", None),
            **kwargs)
        self.service = service
        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0),
                                        server_module.make_handler(service, False))
        self.httpd.daemon_threads = True
        thread = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        thread.start()
        self.base = f"http://127.0.0.1:{self.httpd.server_address[1]}"
        return self

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()

    def get(self, path, data=None):
        request = urllib.request.Request(self.base + path, data=data, method="POST" if data is not None else "GET")
        with urllib.request.urlopen(request, timeout=10) as response:
            return response.status, response.read().decode("utf-8")

    def post(self, path):
        return self.get(path, data=b"")

    def wait_job(self, key, timeout=15.0):
        deadline = time.time() + timeout
        last = None
        while time.time() < deadline:
            _, body = self.get("/status?id=" + urllib.parse.quote(key))
            fields = dict(line.split("=", 1) for line in body.splitlines()[1:-1] if "=" in line)
            last = fields
            if fields.get("state") in ("done", "error"):
                return fields
            time.sleep(0.05)
        raise AssertionError(f"install job did not finish: {last}")


class CatalogServerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = load_tool()

    def test_render_catalog(self):
        body = self.server.render_catalog(SAMPLES)
        lines = body.splitlines()
        self.assertEqual(lines[0], "VQSTORE 2")
        self.assertEqual(lines[-1], "END")
        self.assertEqual(lines[1],
                         "recGame|Game A|Games|1.0.0|https://example.com/a.qeapp|2")
        # Pipes and newlines are sanitized; a record without an id falls back
        # to its sanitized name as the catalog key.
        self.assertEqual(lines[2],
                         "Tool/B|Tool/B|Apps|2.0|https://example.com/b.qeapp next|0")

    def test_render_catalog_empty(self):
        self.assertEqual(self.server.render_catalog([]), "VQSTORE 2\nEND\n")

    def test_render_installed_and_job(self):
        body = self.server.render_installed([
            {"id": "recDemo", "pkg_id": "org.example.demo", "name": "Demo App", "version": "1.2.0"},
        ])
        self.assertEqual(body, "VQSTORE-INSTALLED 1\nrecDemo|org.example.demo|Demo App|1.2.0\nEND\n")
        job = self.server.render_job({"state": "downloading", "percent": 42,
                                      "message": "Đang tải ứng dụng…"})
        self.assertEqual(job, "VQSTORE-JOB 1\nstate=downloading\npercent=42\n"
                              "message=Đang tải ứng dụng…\nEND\n")

    def test_render_health(self):
        payload = json.loads(self.server.render_health(SAMPLES))
        self.assertEqual(payload, {"ok": True, "version": "2.0", "apps": 2})

    def test_health_endpoint(self):
        harness = BridgeHarness(self, SAMPLES).start(self.server)
        self.addCleanup(harness.close)
        status, body = harness.get("/health")
        self.assertEqual(status, 200)
        payload = json.loads(body)
        self.assertIs(payload.get("ok"), True)
        self.assertEqual(payload.get("version"), "2.0")
        self.assertEqual(payload.get("apps"), len(SAMPLES))

    def test_lan_addresses_are_non_loopback_ipv4(self):
        addrs = self.server.lan_addresses()
        self.assertIsInstance(addrs, list)
        for ip in addrs:
            self.assertNotEqual(ip, "0.0.0.0")
            self.assertFalse(ip.startswith("127."))

    def test_sanitize(self):
        self.assertEqual(self.server.sanitize(" a|b\n c "), "a/b c")
        self.assertEqual(self.server.sanitize(None), "")

    def test_sanitize_pkg_id(self):
        self.assertEqual(self.server.sanitize_pkg_id("org.example.demo_1"), "org.example.demo_1")
        self.assertEqual(self.server.sanitize_pkg_id("../evil"), "")
        self.assertEqual(self.server.sanitize_pkg_id("a/b"), "")
        self.assertEqual(self.server.sanitize_pkg_id(""), "")

    def test_load_apps(self):
        with tempfile.TemporaryDirectory() as temp:
            cache = Path(temp) / "catalog.json"
            cache.write_text(json.dumps({"apps": SAMPLES}), encoding="utf-8")
            self.assertEqual(self.server.load_apps(cache), SAMPLES)

    def test_http_catalog_endpoint(self):
        harness = BridgeHarness(self, SAMPLES).start(self.server)
        self.addCleanup(harness.close)
        status, body = harness.get("/catalog.txt")
        self.assertEqual(status, 200)
        self.assertTrue(body.startswith("VQSTORE 2\n"))
        self.assertTrue(body.endswith("END\n"))
        self.assertIn("recGame|Game A|Games|1.0.0|", body)
        with self.assertRaises(urllib.error.HTTPError) as caught:
            harness.get("/missing")
        self.assertEqual(caught.exception.code, 404)

    def test_install_status_installed_uninstall(self):
        package = make_qeapp()
        with serve_bytes(package) as url:
            harness = BridgeHarness(self, [
                {"id": "recDemo", "name": "Demo App", "category": "Apps",
                 "version": "1.2.0", "download_url": url, "screenshots": []},
            ]).start(self.server)
            self.addCleanup(harness.close)

            _, body = harness.get("/installed")
            self.assertEqual(body, "VQSTORE-INSTALLED 1\nEND\n")

            _, body = harness.post("/install?id=recDemo")
            self.assertTrue(body.startswith("VQSTORE-JOB 1\n"))
            fields = harness.wait_job("recDemo")
            self.assertEqual(fields["state"], "done")
            self.assertEqual(fields["percent"], "100")

            app_dir = harness.apps_dir / "org.example.demo"
            self.assertTrue((app_dir / "manifest.json").is_file())
            self.assertTrue((app_dir / "run.sh").is_file())
            self.assertTrue((app_dir / "assets" / "icon.rgba").is_file())
            self.assertEqual(len((app_dir / "assets" / "icon.rgba").read_bytes()), 16384)
            meta = (app_dir / ".qeaf-install").read_text(encoding="utf-8")
            self.assertIn("id=org.example.demo", meta)
            self.assertIn("installer=store-portable", meta)
            self.assertIn("catalog_id=recDemo", meta)
            self.assertIn("NAME=Demo App", (app_dir / "app.conf").read_text(encoding="utf-8"))

            _, body = harness.get("/installed")
            self.assertEqual(body, "VQSTORE-INSTALLED 1\nrecDemo|org.example.demo|Demo App|1.2.0\nEND\n")

            # Update keeps app-private data/ like qeaf-install does.
            (app_dir / "data").mkdir()
            (app_dir / "data" / "save.txt").write_text("keep", encoding="utf-8")
            harness.post("/install?id=recDemo")
            self.assertEqual(harness.wait_job("recDemo")["state"], "done")
            self.assertEqual((app_dir / "data" / "save.txt").read_text(encoding="utf-8"), "keep")

            _, body = harness.post("/uninstall?id=recDemo")
            self.assertEqual(body, "OK\n")
            self.assertFalse(app_dir.exists())
            _, body = harness.get("/installed")
            self.assertEqual(body, "VQSTORE-INSTALLED 1\nEND\n")
            _, body = harness.post("/uninstall?id=recDemo")
            self.assertTrue(body.startswith("ERROR Ứng dụng chưa được cài đặt"))

    def test_install_errors(self):
        harness = BridgeHarness(self, [
            {"id": "recNoUrl", "name": "No URL", "category": "Apps", "version": "1.0",
             "download_url": "", "screenshots": []},
            {"id": "recBad", "name": "Bad", "category": "Apps", "version": "1.0",
             "download_url": "invalid-url", "screenshots": []},
        ]).start(self.server)
        self.addCleanup(harness.close)

        _, body = harness.get("/install?id=recMissing")
        self.assertIn("state=error", body)
        self.assertIn("Không tìm thấy ứng dụng", body)

        harness.post("/install?id=recNoUrl")
        fields = harness.wait_job("recNoUrl")
        self.assertEqual(fields["state"], "error")
        self.assertIn("liên kết tải xuống", fields["message"])

        harness.post("/install?id=recBad")
        fields = harness.wait_job("recBad")
        self.assertEqual(fields["state"], "error")
        self.assertIn("Không tải được gói", fields["message"])

    def test_os_installer_protocol(self):
        package = make_qeapp(pkg_id="org.example.os", name="Demo OS", version="2.0.0")
        with tempfile.TemporaryDirectory(prefix="fake-qeaf-inst-") as temp:
            root = Path(temp)
            script = root / "fake_qeaf_install.py"
            script.write_text(
                "import os, sys\n"
                "from pathlib import Path\n"
                "pkg = sys.argv[-1]\n"
                "mode = os.environ.get('FAKE_INSTALL_MODE', 'ok')\n"
                "apps = Path(os.environ['FAKE_TEST_APPS'])\n"
                "print('META name=package.qeapp version=? size=10 type=QEAPP')\n"
                "print('STAGE verify')\n"
                "if mode == 'fail':\n"
                "    print('ERROR VERIFY_FAILED Gói hỏng chữ ký')\n"
                "    sys.exit(1)\n"
                "print('META name=Demo OS version=2.0.0 size=10 type=QEAPP')\n"
                "print('STAGE structure'); print('STAGE extract')\n"
                "print('STAGE register'); print('STAGE finalize')\n"
                "dest = apps / 'org.example.os'\n"
                "dest.mkdir(parents=True, exist_ok=True)\n"
                "(dest / '.qeaf-install').write_text('id=org.example.os\\nname=Demo OS\\nversion=2.0.0\\n', encoding='utf-8')\n"
                "(dest / 'run.sh').write_text('#!/bin/sh\\n', encoding='utf-8')\n"
                "print('INSTALL-OK org.example.os')\n",
                encoding="utf-8")
            apps_dir = root / "apps"
            apps_dir.mkdir()
            state_dir = root / "state"
            cache = root / "catalog.json"
            with serve_bytes(package) as url:
                cache.write_text(json.dumps({"apps": [
                    {"id": "recOs", "name": "Demo OS", "category": "Apps",
                     "version": "2.0.0", "download_url": url, "screenshots": []},
                ]}), encoding="utf-8")
                service = self.server.StoreService(
                    cache=cache, downloads=root / "downloads", apps_dir=apps_dir,
                    state_dir=state_dir, installer=Path(sys.executable),
                    installer_extra=[str(script)])
                httpd = ThreadingHTTPServer(("127.0.0.1", 0),
                                            self.server.make_handler(service, False))
                httpd.daemon_threads = True
                threading.Thread(target=httpd.serve_forever, daemon=True).start()
                self.addCleanup(httpd.server_close)
                self.addCleanup(httpd.shutdown)
                base = f"http://127.0.0.1:{httpd.server_address[1]}"

                def status(key):
                    with urllib.request.urlopen(f"{base}/status?id={key}", timeout=10) as r:
                        text = r.read().decode("utf-8")
                    return dict(line.split("=", 1) for line in text.splitlines()[1:-1] if "=" in line)

                def wait(key):
                    deadline = time.time() + 15
                    while time.time() < deadline:
                        fields = status(key)
                        if fields.get("state") in ("done", "error"):
                            return fields
                        time.sleep(0.05)
                    self.fail("job did not finish")

                import os as _os
                from unittest import mock
                env = {"FAKE_TEST_APPS": str(apps_dir), "FAKE_INSTALL_MODE": "ok"}
                with mock.patch.dict(_os.environ, env):
                    urllib.request.urlopen(urllib.request.Request(
                        f"{base}/install?id=recOs", data=b"", method="POST"), timeout=10).read()
                    fields = wait("recOs")
                self.assertEqual(fields["state"], "done", fields)
                self.assertEqual(fields["message"], "Đã cài đặt")
                with urllib.request.urlopen(f"{base}/installed", timeout=10) as r:
                    body = r.read().decode("utf-8")
                self.assertIn("recOs|org.example.os|Demo OS|2.0.0", body)
                state = json.loads((state_dir / "store-state.json").read_text(encoding="utf-8"))
                self.assertEqual(state["installs"]["recOs"]["pkg_id"], "org.example.os")

                # Installer failure surfaces its ERROR line as the job message.
                env_fail = {"FAKE_TEST_APPS": str(apps_dir), "FAKE_INSTALL_MODE": "fail"}
                with mock.patch.dict(_os.environ, env_fail):
                    urllib.request.urlopen(urllib.request.Request(
                        f"{base}/install?id=recOs", data=b"", method="POST"), timeout=10).read()
                    fields = wait("recOs")
                self.assertEqual(fields["state"], "error")
                self.assertEqual(fields["message"], "Gói hỏng chữ ký")


if __name__ == "__main__":
    unittest.main()
