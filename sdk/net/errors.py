"""Typed failures raised by the QEAF networking library.

Every error carries the request context so a caller can log or surface it
without re-deriving what it was doing. Nothing here wraps a bare ``OSError``
by accident: transport problems become :class:`TransportError` so the caller
can distinguish "the network is down" from "the server said no".
"""
from __future__ import annotations


class NetError(Exception):
    """Base class for every failure raised by this library."""


class TransportError(NetError):
    """The request never produced an HTTP response.

    Covers DNS failures, refused connections, TLS handshake errors and
    timeouts — the cases where retrying might plausibly help.
    """

    def __init__(self, url: str, detail: str) -> None:
        super().__init__(f"{url}: {detail}")
        self.url = url
        self.detail = detail


class HttpStatusError(NetError):
    """A response arrived but its status was outside the accepted range."""

    def __init__(self, response) -> None:
        super().__init__(
            f"{response.url}: HTTP {response.status} {response.reason}".strip()
        )
        self.response = response
        self.status = response.status
        self.url = response.url

    @property
    def body_text(self) -> str:
        return self.response.text()


class ResponseTooLarge(NetError):
    """The body exceeded ``max_bytes`` and reading was abandoned.

    The cap exists so a hostile or accidental multi-gigabyte response cannot
    exhaust memory in the IDE process.
    """

    def __init__(self, url: str, limit: int) -> None:
        super().__init__(f"{url}: response exceeds the {limit} byte limit")
        self.url = url
        self.limit = limit


class UnsupportedScheme(NetError):
    """Only http and https are allowed.

    ``urllib`` happily accepts ``file:`` and ``ftp:`` URLs; allowing them would
    turn a "fetch this URL" call into an arbitrary local-file read, so they are
    rejected explicitly.
    """

    def __init__(self, url: str, scheme: str) -> None:
        super().__init__(f"{url}: scheme {scheme!r} is not supported (use http or https)")
        self.url = url
        self.scheme = scheme


class ServiceUnavailable(NetError):
    """A registered service cannot serve the request in this environment."""

    def __init__(self, name: str, detail: str) -> None:
        super().__init__(f"service {name!r} unavailable: {detail}")
        self.name = name
        self.detail = detail
