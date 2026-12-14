"""QEAF networking and host service stack.

Two layers, both host-side:

* :mod:`sdk.net.http` / :mod:`sdk.net.rest` — a real HTTP/HTTPS client and
  JSON-first REST helpers built on the standard library;
* :mod:`sdk.net.services` — the Application Framework services (window,
  activity, connectivity, content, location) the host offers.

Scope note: these run in the **host** process. A ``.qeapp`` module cannot call
them, because ABI v6 has no networking, clock or thread entry point and the
module is compiled freestanding. See ``docs/NETWORK.md`` for the constraint and
for what an ABI v7 broker would have to look like.
"""
from __future__ import annotations

from .errors import (
    HttpStatusError,
    NetError,
    ResponseTooLarge,
    ServiceUnavailable,
    TransportError,
    UnsupportedScheme,
)
from .http import (
    DEFAULT_MAX_BYTES,
    DEFAULT_RETRIES,
    DEFAULT_TIMEOUT,
    DEFAULT_USER_AGENT,
    HttpClient,
    Response,
)
from .rest import RestClient, join_url, with_query
from .services import (
    ActivityService,
    ConnectivityService,
    ContentService,
    LocationService,
    Service,
    ServiceInfo,
    ServiceRegistry,
    WindowService,
    default_registry,
)

__all__ = [
    "ActivityService",
    "ConnectivityService",
    "ContentService",
    "DEFAULT_MAX_BYTES",
    "DEFAULT_RETRIES",
    "DEFAULT_TIMEOUT",
    "DEFAULT_USER_AGENT",
    "HttpClient",
    "HttpStatusError",
    "LocationService",
    "NetError",
    "Response",
    "ResponseTooLarge",
    "RestClient",
    "Service",
    "ServiceInfo",
    "ServiceRegistry",
    "ServiceUnavailable",
    "TransportError",
    "UnsupportedScheme",
    "WindowService",
    "default_registry",
    "join_url",
    "with_query",
]

__version__ = "1.0"
