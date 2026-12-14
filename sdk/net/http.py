"""HTTP/HTTPS client for the QEAF App Development Stack.

Built on ``urllib`` so the SDK stays dependency-free: the frozen Python host
that ships with VQEAFEngine only bundles the standard library, and adding
``requests`` would mean vendoring a package the IDE does not otherwise need.

The client is deliberately conservative:

* only ``http`` and ``https`` URLs are accepted (``file:``/``ftp:`` are a
  local-file read disguised as a fetch);
* responses are read in chunks against a hard ``max_bytes`` ceiling, so a
  runaway or hostile body cannot exhaust the IDE process;
* a 4xx/5xx is returned as a normal :class:`Response`, because callers often
  need the body of an error; :meth:`Response.raise_for_status` opts into the
  exception;
* transport failures are retried with a short exponential backoff, since those
  are the cases where a retry is meaningful.
"""
from __future__ import annotations

import json as _json
import socket
import ssl
import time
import urllib.error
import urllib.parse
import urllib.request
from dataclasses import dataclass, field

from .errors import (
    HttpStatusError,
    ResponseTooLarge,
    TransportError,
    UnsupportedScheme,
)

DEFAULT_USER_AGENT = "VQEAFEngine-net/1.0 (+qeaf sdk)"
DEFAULT_TIMEOUT = 15.0
DEFAULT_MAX_BYTES = 8 * 1024 * 1024
DEFAULT_RETRIES = 2
DEFAULT_RETRY_BACKOFF = 0.25
ALLOWED_SCHEMES = ("http", "https")
_CHUNK = 64 * 1024


@dataclass(frozen=True)
class Response:
    """A completed HTTP exchange."""

    url: str
    status: int
    reason: str
    headers: dict = field(default_factory=dict)
    body: bytes = b""
    elapsed_ms: int = 0

    @property
    def ok(self) -> bool:
        return 200 <= self.status < 300

    def header(self, name: str, default: str = "") -> str:
        """Case-insensitive header lookup."""
        wanted = name.lower()
        for key, value in self.headers.items():
            if key.lower() == wanted:
                return value
        return default

    def text(self, encoding: str | None = None) -> str:
        """Decode the body, honouring the charset in ``Content-Type``."""
        if encoding is None:
            encoding = _charset_of(self.header("Content-Type")) or "utf-8"
        return self.body.decode(encoding, errors="replace")

    def json(self):
        """Parse the body as JSON. Raises ``ValueError`` on malformed input."""
        return _json.loads(self.text())

    def raise_for_status(self) -> "Response":
        """Raise :class:`HttpStatusError` unless the status is 2xx."""
        if not self.ok:
            raise HttpStatusError(self)
        return self

    def __repr__(self) -> str:  # keeps logs readable
        return f"<Response {self.status} {len(self.body)}B {self.url}>"


def _charset_of(content_type: str) -> str | None:
    for part in content_type.split(";"):
        key, _, value = part.strip().partition("=")
        if key.lower() == "charset" and value:
            return value.strip().strip('"')
    return None


class HttpClient:
    """Small, dependency-free HTTP/HTTPS client.

    One instance may be reused for many requests; ``urllib`` opens a fresh
    connection per call, so there is no pool to drain and no ``close()`` to
    remember.
    """

    def __init__(
        self,
        *,
        timeout: float = DEFAULT_TIMEOUT,
        retries: int = DEFAULT_RETRIES,
        max_bytes: int = DEFAULT_MAX_BYTES,
        verify_tls: bool = True,
        user_agent: str = DEFAULT_USER_AGENT,
        retry_backoff: float = DEFAULT_RETRY_BACKOFF,
    ) -> None:
        if retries < 0:
            raise ValueError("retries must be >= 0")
        if max_bytes <= 0:
            raise ValueError("max_bytes must be > 0")
        if timeout <= 0:
            raise ValueError("timeout must be > 0")
        self.timeout = float(timeout)
        self.retries = int(retries)
        self.max_bytes = int(max_bytes)
        self.user_agent = user_agent
        self.retry_backoff = max(0.0, float(retry_backoff))
        self.verify_tls = verify_tls
        self._context = _ssl_context(verify_tls)

    # -- public API ---------------------------------------------------------

    def get(self, url: str, **kwargs) -> Response:
        return self.request("GET", url, **kwargs)

    def post(self, url: str, **kwargs) -> Response:
        return self.request("POST", url, **kwargs)

    def put(self, url: str, **kwargs) -> Response:
        return self.request("PUT", url, **kwargs)

    def delete(self, url: str, **kwargs) -> Response:
        return self.request("DELETE", url, **kwargs)

    def request(
        self,
        method: str,
        url: str,
        *,
        headers: dict | None = None,
        data: bytes | str | None = None,
        json=None,
        timeout: float | None = None,
    ) -> Response:
        """Perform one logical request, retrying transport failures."""
        method = method.upper()
        _require_http(url)

        body: bytes | None
        if json is not None:
            body = _json.dumps(json).encode("utf-8")
            headers = {**(headers or {}), "Content-Type": "application/json"}
        elif data is None:
            body = None
        elif isinstance(data, str):
            body = data.encode("utf-8")
        else:
            body = bytes(data)

        effective_timeout = self.timeout if timeout is None else float(timeout)
        attempts = self.retries + 1
        last: TransportError | None = None
        for attempt in range(attempts):
            try:
                response = self._once(method, url, headers, body, effective_timeout)
            except TransportError as exc:
                last = exc
                if attempt == attempts - 1:
                    raise
                self._sleep(attempt)
                continue
            # A 5xx is often transient; retry it, but never a 4xx.
            if response.status >= 500 and attempt < attempts - 1:
                self._sleep(attempt)
                continue
            return response
        raise last  # pragma: no cover - loop always returns or raises

    # -- internals ----------------------------------------------------------

    def _sleep(self, attempt: int) -> None:
        if self.retry_backoff:
            time.sleep(self.retry_backoff * (2 ** attempt))

    def _once(self, method, url, headers, body, timeout) -> Response:
        merged = {"User-Agent": self.user_agent, "Accept": "*/*"}
        for key, value in (headers or {}).items():
            merged[key] = value
        request = urllib.request.Request(url, data=body, headers=merged, method=method)
        started = time.perf_counter()
        raw = None
        try:
            try:
                raw = urllib.request.urlopen(
                    request, timeout=timeout, context=self._context
                )
            except urllib.error.HTTPError as exc:
                # A real HTTP answer, not a transport failure.
                raw = exc
            except urllib.error.URLError as exc:
                raise TransportError(url, _describe(exc.reason)) from None
            except (socket.timeout, TimeoutError) as exc:
                raise TransportError(url, f"timed out after {timeout:g}s") from None
            except ssl.SSLError as exc:
                raise TransportError(url, f"TLS: {exc}") from None
            except OSError as exc:
                raise TransportError(url, str(exc)) from None

            status = int(getattr(raw, "status", 0) or getattr(raw, "code", 0) or 0)
            reason = getattr(raw, "reason", "") or ""
            response_headers = dict(raw.headers.items()) if raw.headers else {}
            payload = self._read_capped(raw, url)
            elapsed = int((time.perf_counter() - started) * 1000)
            final_url = raw.geturl() if hasattr(raw, "geturl") else url
            return Response(
                url=final_url or url,
                status=status,
                reason=reason,
                headers=response_headers,
                body=payload,
                elapsed_ms=elapsed,
            )
        finally:
            if raw is not None:
                try:
                    raw.close()
                except Exception:
                    pass

    def _read_capped(self, raw, url: str) -> bytes:
        chunks: list[bytes] = []
        total = 0
        while True:
            chunk = raw.read(_CHUNK)
            if not chunk:
                break
            total += len(chunk)
            if total > self.max_bytes:
                raise ResponseTooLarge(url, self.max_bytes)
            chunks.append(chunk)
        return b"".join(chunks)


def _describe(reason) -> str:
    """Turn urllib's assorted reason payloads into one readable line."""
    if isinstance(reason, str):
        return reason
    if isinstance(reason, OSError) and reason.strerror:
        return reason.strerror
    return str(reason)


def _ssl_context(verify: bool) -> ssl.SSLContext:
    context = ssl.create_default_context()
    if not verify:
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE
    return context


def _require_http(url: str) -> None:
    scheme = urllib.parse.urlsplit(url).scheme.lower()
    if scheme not in ALLOWED_SCHEMES:
        raise UnsupportedScheme(url, scheme or "(none)")
