import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.request
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


PROJECT = Path(__file__).resolve().parents[1]
REPO = PROJECT.parents[1]
TOOL = PROJECT / "tools" / "catalog_server.py"
CATALOG_ID = "recF3iIbE4vpUpvPA"  # Code Editor, row 0 in the embedded catalog

sys.path.insert(0, str(PROJECT / "tools"))
import catalog_server  # noqa: E402


def load_compiler():
    spec = importlib.util.spec_from_file_location(
        "project_compiler", PROJECT / "compiler" / "qecompile.py")
    launcher = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(launcher)
    compiler, sdk_path = launcher.load_compiler()
    return compiler, sdk_path


def find_host_runner():
    env = os.environ.get("QEAF_HOST_RUNNER", "").strip()
    candidates = [Path(env)] if env else []
    if os.name == "nt":
        candidates.append(REPO / "sdk" / "simulator" / "win32" / "build" /
                          "qeaf-run-host.exe")
    which = shutil.which("qeaf-run-host")
    if which:
        candidates.append(Path(which))
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    return None


def make_qeapp(pkg_id="org.example.demo", name="Demo App", version="1.2.0"):
    manifest = {
        "format": "qeapp", "format_version": 2, "abi_version": 9,
        "runtime": "native", "id": pkg_id, "name": name, "version": version,
        "entry": "native/x86_64/app.qen", "architecture": ["x86_64"],
    }
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_STORED) as archive:
        archive.writestr("manifest.json", json.dumps(manifest))
        archive.writestr("native/x86_64/app.qen", b"QEAF-QEN1" + b"\0" * 64)
    return buffer.getvalue()


class PackageServer:
    def __init__(self, data):
        self.data = data
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def do_GET(self):  # noqa: N802
                body = outer.data
                self.send_response(200)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def log_message(self, fmt, *args):
                pass

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.httpd.daemon_threads = True
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()
        self.base = f"http://127.0.0.1:{self.httpd.server_address[1]}"

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()


class StoreServer:
    def __init__(self, work, url):
        self.work = Path(work)
        self.cache = self.work / "catalog.json"
        self.cache.write_text(json.dumps({"apps": [{
            "id": CATALOG_ID, "name": "Code Editor", "category": "Apps",
            "version": "1.2.0", "download_url": url, "screenshots": [],
        }]}, ensure_ascii=False), encoding="utf-8")
        self.service = catalog_server.StoreService(
            cache=self.cache, downloads=self.work / "downloads",
            apps_dir=self.work / "apps", state_dir=self.work / "state",
            installer=None, timeout=10.0)
        self.httpd = ThreadingHTTPServer(
            ("127.0.0.1", 0), catalog_server.make_handler(self.service, False))
        self.httpd.daemon_threads = True
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()
        self.port = self.httpd.server_address[1]
        self.base = f"http://127.0.0.1:{self.port}"

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()


class StoreServiceIntegrationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.compiler, sdk_path = load_compiler()
        cls.sdk = cls.compiler.load_sdk(sdk_path)
        cls.runner = find_host_runner()
        if cls.runner is None:
            raise unittest.SkipTest(
                "host runner not found; set QEAF_HOST_RUNNER or build "
                "sdk/simulator/win32/build/qeaf-run-host.exe")
        cls.package = cls.compiler.compile_project(
            PROJECT, "release", cls.sdk, target="x86_64")

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="store-integration-")
        self.addCleanup(self.temp.cleanup)
        self.work = Path(self.temp.name)

    def extract_app(self):
        app = self.work / "app"
        if app.exists():
            shutil.rmtree(app)
        with zipfile.ZipFile(self.package) as archive:
            archive.extractall(app)
        return app

    def write_conf(self, app, host, port):
        (app / "assets" / "store.conf").write_text(
            f"host={host}\nport={port}\n", encoding="utf-8")

    def run_app(self, app, touches="", ticks=6000, tick_ms=1,
                env_addr=None, snapshot=None, timeout=90):
        env = os.environ.copy()
        env.pop("VQEAF_STORE_ADDR", None)
        env["QEAF_HEADLESS"] = "1"
        env["QEAF_APP_DATA"] = str(self.work / "appdata")
        if touches:
            env["QEAF_TEST_TOUCHES"] = touches
        if ticks:
            env["QEAF_TEST_TICKS"] = str(ticks)
            env["QEAF_TICK_MS"] = str(tick_ms)
        if env_addr:
            env["VQEAF_STORE_ADDR"] = env_addr
        if snapshot:
            env["QEAF_SNAPSHOT"] = str(snapshot)
        return subprocess.run([str(self.runner), str(app)], env=env,
                              capture_output=True, text=True, encoding="utf-8",
                              errors="replace", timeout=timeout)

    def start_services(self):
        pkg_server = PackageServer(make_qeapp())
        self.addCleanup(pkg_server.close)
        store = StoreServer(self.work, pkg_server.base + "/demo.qeapp")
        self.addCleanup(store.close)
        return store

    def test_health_catalog_and_install_through_real_server(self):
        store = self.start_services()
        app = self.extract_app()
        self.write_conf(app, "127.0.0.1", store.port)

        with urllib.request.urlopen(store.base + "/health", timeout=5) as r:
            health = json.loads(r.read().decode("utf-8"))
        self.assertEqual(health, {"ok": True, "version": "2.0", "apps": 1})

        # Opening the app checks /health and refreshes /installed non-blocking.
        proc = self.run_app(app, ticks=6000)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn(f"store: config http://127.0.0.1:{store.port} "
                      "source=assets/store.conf", proc.stderr)
        self.assertIn("store: health ok version=2.0 apps=1", proc.stderr)
        self.assertIn("store: installed updated", proc.stderr)

        # Tải lại fetches the live catalog.
        proc = self.run_app(app, touches="600,1500,1;600,1500,0", ticks=8000)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("store: catalog 1", proc.stderr)

        # Tapping "Cài đặt" on row 0 downloads + installs through the real
        # service at the temporary port.
        proc = self.run_app(app, touches="612,664,1;612,664,0", ticks=20000)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("store: install done", proc.stderr)
        installed = self.work / "apps" / "org.example.demo" / ".qeaf-install"
        self.assertTrue(installed.is_file(), proc.stderr)
        self.assertIn("installer=store-portable",
                      installed.read_text(encoding="utf-8"))
        with urllib.request.urlopen(store.base + "/installed", timeout=5) as r:
            body = r.read().decode("utf-8")
        self.assertIn(CATALOG_ID + "|org.example.demo|Demo App|1.2.0", body)

    def test_env_override_uses_packaged_default_config(self):
        store = self.start_services()
        app = self.extract_app()
        self.assertIn("host=127.0.0.1",
                      (app / "assets" / "store.conf").read_text(encoding="utf-8"))
        proc = self.run_app(app, ticks=6000,
                            env_addr=f"127.0.0.1:{store.port}")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn(f"store: config http://127.0.0.1:{store.port} "
                      "source=assets/store.conf", proc.stderr)
        self.assertIn("store: health ok version=2.0 apps=1", proc.stderr)

    def test_no_server_refused_keeps_embedded_catalog(self):
        probe = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
        probe.close()
        app = self.extract_app()
        self.write_conf(app, "127.0.0.1", port)
        snapshot = self.work / "home.ppm"
        started = time.monotonic()
        proc = self.run_app(app, ticks=6000, snapshot=snapshot)
        elapsed = time.monotonic() - started
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertLess(elapsed, 15.0)
        addr = f"http://127.0.0.1:{port}"
        # POSIX refuses a closed loopback port immediately; Windows may take
        # ~2 s to report the RST, which the short synthetic-tick test clock can
        # classify as timeout. Both are valid connectivity diagnostics.
        if os.name == "nt":
            self.assertTrue(
                f"store: health error addr={addr} code=refused" in proc.stderr or
                f"store: health error addr={addr} code=timeout" in proc.stderr,
                proc.stderr)
            code = "refused" if f"code=refused" in proc.stderr else "timeout"
        else:
            self.assertIn(f"store: health error addr={addr} code=refused",
                          proc.stderr)
            code = "refused"
        self.assertIn(f"store: service error addr={addr} code={code}",
                      proc.stderr)
        self.assertNotIn("store: catalog", proc.stderr)
        # The canvas still rendered the embedded catalog + error banner.
        self.assertTrue(snapshot.is_file())
        self.assertGreater(snapshot.stat().st_size, 720 * 1560)

    def test_timeout_is_classified_and_bounded(self):
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        port = listener.getsockname()[1]
        self.addCleanup(listener.close)
        stop = threading.Event()

        def hang():
            listener.settimeout(5.0)
            try:
                conn, _ = listener.accept()
            except OSError:
                return
            try:
                stop.wait(8.0)
            finally:
                conn.close()

        thread = threading.Thread(target=hang, daemon=True)
        thread.start()
        app = self.extract_app()
        self.write_conf(app, "127.0.0.1", port)
        started = time.monotonic()
        proc = self.run_app(app, ticks=6000, tick_ms=1)
        stop.set()
        elapsed = time.monotonic() - started
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertLess(elapsed, 15.0)
        self.assertIn(f"store: health error addr=http://127.0.0.1:{port} "
                      "code=timeout", proc.stderr)
        self.assertIn("code=timeout", proc.stderr)

    def test_bad_response_code(self):
        # Raw TCP server so the response is exactly the malformed body.
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        port = listener.getsockname()[1]
        self.addCleanup(listener.close)

        def serve_bad():
            listener.settimeout(5.0)
            try:
                conn, _ = listener.accept()
            except OSError:
                return
            try:
                conn.recv(4096)
                conn.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 8\r\n"
                             b"Connection: close\r\n\r\nnot-json")
            finally:
                conn.close()

        threading.Thread(target=serve_bad, daemon=True).start()
        app = self.extract_app()
        self.write_conf(app, "127.0.0.1", port)
        proc = self.run_app(app, ticks=6000)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn(f"store: health error addr=http://127.0.0.1:{port} "
                      "code=bad-response", proc.stderr)

    def test_invalid_config_is_reported_clearly(self):
        app = self.extract_app()
        (app / "assets" / "store.conf").write_text("host=127.0.0.1\nport=70000\n",
                                                   encoding="utf-8")
        snapshot = self.work / "invalid.ppm"
        proc = self.run_app(app, ticks=6000, snapshot=snapshot)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("store: config error source=assets/store.conf "
                      "reason=port phải từ 1 đến 65535 code=config", proc.stderr)
        self.assertTrue(snapshot.is_file())

    def test_service_screen_opens_and_shows_health(self):
        store = self.start_services()
        app = self.extract_app()
        self.write_conf(app, "127.0.0.1", store.port)
        snapshot = self.work / "service.ppm"
        # Tap the avatar at the top-right to open "Dịch vụ cửa hàng".
        proc = self.run_app(app, touches="660,64,1;660,64,0", ticks=6000,
                            snapshot=snapshot)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn("store: health ok version=2.0 apps=1", proc.stderr)
        self.assertTrue(snapshot.is_file())


if __name__ == "__main__":
    unittest.main()
