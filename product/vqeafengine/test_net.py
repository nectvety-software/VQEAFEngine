"""Tests for the QEAF networking stack and host framework services.

Everything runs against a throwaway HTTP server on 127.0.0.1, so the suite
needs no internet and no credentials. That matters because these tests run in
`run_windows.bat test` on machines that may be offline, and a network test that
silently skips is worse than no test.

What is actually pinned here:

  * the client returns real status codes and bodies, and follows redirects;
  * a non-2xx is data, not an exception, until ``raise_for_status`` is asked;
  * the size cap stops an oversized body instead of eating memory;
  * ``file:`` URLs are refused (they would be a local-file read);
  * transport failures are retried and then reported as TransportError;
  * the five host services behave as documented, including location honestly
    reporting itself unavailable.
"""

from __future__ import annotations

import json
import socket
import subprocess
import sys
import tempfile
import threading
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SDK = REPO / "sdk"
CLI = SDK / "cli" / "qeaf.py"

if str(SDK) not in sys.path:
    sys.path.insert(0, str(SDK))

import net  # noqa: E402


class _Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    flaky_remaining = 0

    def log_message(self, *args):  # keep the test output clean
        pass

    def _send(self, status, body, content_type="text/plain; charset=utf-8", extra=None):
        if isinstance(body, str):
            body = body.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("X-Test", "yes")
        for key, value in (extra or {}).items():
            self.send_header(key, value)
        self.end_headers()
        if body:
            self.wfile.write(body)

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        if path == "/text":
            self._send(200, "hello net")
        elif path == "/json":
            self._send(200, json.dumps({"ok": True, "n": 42}), "application/json")
        elif path == "/missing":
            self._send(404, "nope")
        elif path == "/redirect":
            self._send(302, "", extra={"Location": "/text"})
        elif path == "/big":
            self._send(200, "x" * 200_000)
        elif path == "/flaky":
            if _Handler.flaky_remaining > 0:
                _Handler.flaky_remaining -= 1
                self._send(503, "busy")
            else:
                self._send(200, "recovered")
        else:
            self._send(404, "unknown")

    def do_POST(self):
        length = int(self.headers.get("Content-Length") or 0)
        raw = self.rfile.read(length)
        try:
            payload = json.loads(raw or b"{}")
        except ValueError:
            payload = None
        self._send(
            200,
            json.dumps({"received": payload,
                        "content_type": self.headers.get("Content-Type", "")}),
            "application/json",
        )


class _ServerCase(unittest.TestCase):
    """Shared throwaway server for every test in this module."""

    @classmethod
    def setUpClass(cls):
        cls.server = ThreadingHTTPServer(("127.0.0.1", 0), _Handler)
        cls.server.daemon_threads = True
        cls.port = cls.server.server_address[1]
        cls.base = f"http://127.0.0.1:{cls.port}"
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join(timeout=5)

    def setUp(self):
        _Handler.flaky_remaining = 0

    def client(self, **kwargs):
        kwargs.setdefault("timeout", 5.0)
        kwargs.setdefault("retries", 0)
        kwargs.setdefault("retry_backoff", 0.0)
        return net.HttpClient(**kwargs)


class HttpClientTests(_ServerCase):
    def test_get_returns_body_and_status(self):
        response = self.client().get(f"{self.base}/text")
        self.assertEqual(response.status, 200)
        self.assertTrue(response.ok)
        self.assertEqual(response.text(), "hello net")
        self.assertGreaterEqual(response.elapsed_ms, 0)

    def test_headers_are_case_insensitive(self):
        response = self.client().get(f"{self.base}/text")
        self.assertEqual(response.header("x-test"), "yes")
        self.assertEqual(response.header("X-TEST"), "yes")
        self.assertEqual(response.header("absent", "fallback"), "fallback")

    def test_json_body_is_parsed(self):
        payload = self.client().get(f"{self.base}/json").json()
        self.assertEqual(payload, {"ok": True, "n": 42})

    def test_error_status_is_data_until_asked(self):
        response = self.client().get(f"{self.base}/missing")
        self.assertEqual(response.status, 404)
        self.assertFalse(response.ok)
        self.assertEqual(response.text(), "nope")

    def test_raise_for_status_raises(self):
        with self.assertRaises(net.HttpStatusError) as caught:
            self.client().get(f"{self.base}/missing").raise_for_status()
        self.assertEqual(caught.exception.status, 404)
        self.assertEqual(caught.exception.body_text, "nope")

    def test_redirect_is_followed(self):
        response = self.client().get(f"{self.base}/redirect")
        self.assertEqual(response.status, 200)
        self.assertEqual(response.text(), "hello net")
        self.assertTrue(response.url.endswith("/text"), response.url)

    def test_size_cap_aborts_oversized_body(self):
        with self.assertRaises(net.ResponseTooLarge):
            self.client(max_bytes=1000).get(f"{self.base}/big")

    def test_non_http_scheme_is_refused(self):
        with self.assertRaises(net.UnsupportedScheme):
            self.client().get("file:///C:/Windows/win.ini")

    def test_post_sends_json(self):
        response = self.client().post(f"{self.base}/echo", json={"a": 1})
        payload = response.json()
        self.assertEqual(payload["received"], {"a": 1})
        self.assertIn("application/json", payload["content_type"])

    def test_transient_5xx_is_retried(self):
        _Handler.flaky_remaining = 2
        response = self.client(retries=2).get(f"{self.base}/flaky")
        self.assertEqual(response.status, 200)
        self.assertEqual(response.text(), "recovered")

    def test_retries_exhausted_surfaces_the_last_response(self):
        _Handler.flaky_remaining = 99
        response = self.client(retries=1).get(f"{self.base}/flaky")
        self.assertEqual(response.status, 503)

    def test_refused_connection_is_a_transport_error(self):
        probe = socket.socket()
        probe.bind(("127.0.0.1", 0))
        dead_port = probe.getsockname()[1]
        probe.close()
        with self.assertRaises(net.TransportError):
            self.client().get(f"http://127.0.0.1:{dead_port}/")

    def test_invalid_construction_is_rejected(self):
        with self.assertRaises(ValueError):
            net.HttpClient(timeout=0)
        with self.assertRaises(ValueError):
            net.HttpClient(max_bytes=0)
        with self.assertRaises(ValueError):
            net.HttpClient(retries=-1)


class RestClientTests(_ServerCase):
    def test_join_url(self):
        self.assertEqual(net.join_url("http://h/api", "/v1/x"), "http://h/api/v1/x")
        self.assertEqual(net.join_url("http://h/api/", "v1/x"), "http://h/api/v1/x")
        self.assertEqual(net.join_url("http://h", ""), "http://h")
        self.assertEqual(net.join_url("", "/x"), "/x")
        self.assertEqual(net.join_url("http://h", "https://other/x"), "https://other/x")

    def test_with_query_preserves_existing(self):
        url = net.with_query("http://h/p?a=1", {"b": 2, "c": None})
        self.assertIn("a=1", url)
        self.assertIn("b=2", url)
        self.assertNotIn("c=", url)

    def test_get_json(self):
        client = net.RestClient(self.base, retries=0, timeout=5.0)
        self.assertEqual(client.get_json("/json"), {"ok": True, "n": 42})

    def test_get_json_raises_on_error_status(self):
        client = net.RestClient(self.base, retries=0, timeout=5.0)
        with self.assertRaises(net.HttpStatusError):
            client.get_json("/missing")

    def test_post_json_roundtrip(self):
        client = net.RestClient(self.base, retries=0, timeout=5.0)
        echoed = client.post_json("/echo", {"value": 7})
        self.assertEqual(echoed["received"], {"value": 7})


class ServiceTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.registry = net.default_registry(content_root=self.tmp.name)

    def test_registry_exposes_the_five_services(self):
        self.assertEqual(self.registry.names(),
                         ["activity", "connectivity", "content", "location", "window"])
        self.assertEqual(len(self.registry.report()), 5)

    def test_window_metrics_match_the_canvas(self):
        metrics = self.registry.require("window").metrics()
        self.assertEqual((metrics["width"], metrics["height"]), (720, 1560))
        self.assertEqual((metrics["dp_width"], metrics["dp_height"]), (360, 780))
        self.assertEqual(metrics["orientation"], "portrait")

    def test_activity_lifecycle_is_validated(self):
        activity = self.registry.require("activity")
        self.assertEqual(activity.create("demo"), "created")
        self.assertEqual(activity.transition("demo", "start"), "started")
        self.assertEqual(activity.running(), ["demo"])
        self.assertEqual(activity.transition("demo", "stop"), "stopped")
        self.assertEqual(activity.running(), [])
        with self.assertRaises(ValueError):
            activity.transition("demo", "resume")  # cannot resume a stopped app
        with self.assertRaises(KeyError):
            activity.transition("ghost", "start")

    def test_content_store_roundtrip(self):
        content = self.registry.require("content")
        content.put("demo", "greeting", {"text": "xin chào"})
        self.assertEqual(content.get("demo", "greeting"), {"text": "xin chào"})
        self.assertEqual(content.keys("demo"), ["greeting"])
        self.assertTrue(content.delete("demo", "greeting"))
        self.assertFalse(content.delete("demo", "greeting"))
        self.assertIsNone(content.get("demo", "greeting"))

    def test_content_store_rejects_path_traversal(self):
        content = self.registry.require("content")
        with self.assertRaises(ValueError):
            content.put("../escape", "k", 1)
        with self.assertRaises(ValueError):
            content.put("demo", "../escape", 1)

    def test_connectivity_probes_the_local_server(self):
        server = ThreadingHTTPServer(("127.0.0.1", 0), _Handler)
        server.daemon_threads = True
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            port = server.server_address[1]
            probe = net.ConnectivityService(probes=(("127.0.0.1", port),),
                                            timeout=2.0, ttl=60.0)
            self.assertTrue(probe.online())
            self.assertTrue(probe.status()["online"])
        finally:
            server.shutdown()
            server.server_close()

    def test_location_is_honestly_unavailable(self):
        location = self.registry.get("location")
        self.assertIsNotNone(location)
        self.assertFalse(location.available())
        with self.assertRaises(net.ServiceUnavailable):
            self.registry.require("location")
        location.set_provider(lambda: {"lat": 21.0, "lon": 105.8,
                                       "accuracy_m": 50, "source": "test"})
        self.assertTrue(location.available())
        self.assertEqual(location.current()["source"], "test")

    def test_require_unknown_service_raises(self):
        with self.assertRaises(net.ServiceUnavailable):
            self.registry.require("teleport")


class CliTests(unittest.TestCase):
    def _run(self, *args):
        return subprocess.run(
            [sys.executable, str(CLI), *args],
            capture_output=True, text=True, encoding="utf-8", timeout=120,
        )

    def test_net_services_lists_five(self):
        result = self._run("net", "services")
        self.assertEqual(result.returncode, 0, result.stderr)
        for name in ("window", "activity", "connectivity", "content", "location"):
            self.assertIn(name, result.stdout)
        self.assertIn("unavailable", result.stdout)  # location is honest

    def test_net_rejects_bad_scheme(self):
        result = self._run("net", "fetch", "file:///C:/Windows/win.ini")
        self.assertEqual(result.returncode, 1)
        self.assertIn("not supported", result.stderr)

    def test_net_rejects_malformed_header(self):
        result = self._run("net", "fetch", "http://127.0.0.1:1/", "--header", "broken")
        self.assertEqual(result.returncode, 2)
        self.assertIn("--header expects", result.stderr)


if __name__ == "__main__":
    unittest.main()
