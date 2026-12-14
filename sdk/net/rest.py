"""REST/JSON helpers layered on :class:`sdk.net.http.HttpClient`.

The plain client returns every HTTP status so a caller can inspect error
bodies; the REST helpers take the opposite stance — they treat a non-2xx as a
failure and hand back parsed JSON — because that is what almost every service
integration wants. Callers that need the raw exchange can still drop to
``RestClient.request``.
"""
from __future__ import annotations

import urllib.parse

from .http import HttpClient, Response


def join_url(base: str, path: str) -> str:
    """Join a base URL and a path without doubling or losing slashes."""
    if not base:
        return path
    if path.lower().startswith(("http://", "https://")):
        return path
    if not path:
        return base
    return base.rstrip("/") + "/" + path.lstrip("/")


def with_query(url: str, params: dict | None) -> str:
    """Append ``params`` to ``url`` as a query string, preserving existing ones."""
    if not params:
        return url
    pairs = urllib.parse.parse_qsl(urllib.parse.urlsplit(url).query, keep_blank_values=True)
    for key, value in params.items():
        if value is None:
            continue
        pairs.append((key, str(value)))
    query = urllib.parse.urlencode(pairs)
    parts = urllib.parse.urlsplit(url)
    return urllib.parse.urlunsplit(
        (parts.scheme, parts.netloc, parts.path, query, parts.fragment)
    )


class RestClient:
    """A JSON-first client bound to one base URL."""

    def __init__(
        self,
        base_url: str = "",
        *,
        headers: dict | None = None,
        client: HttpClient | None = None,
        **client_kwargs,
    ) -> None:
        self.base_url = base_url
        self.headers = dict(headers or {})
        self.client = client if client is not None else HttpClient(**client_kwargs)

    # -- raw ---------------------------------------------------------------

    def request(self, method: str, path: str, **kwargs) -> Response:
        """Perform a request without interpreting the status code."""
        headers = {**self.headers, **(kwargs.pop("headers", None) or {})}
        params = kwargs.pop("params", None)
        url = with_query(join_url(self.base_url, path), params)
        return self.client.request(method, url, headers=headers, **kwargs)

    # -- JSON --------------------------------------------------------------

    def get_json(self, path: str, **kwargs):
        return self.request("GET", path, **kwargs).raise_for_status().json()

    def post_json(self, path: str, payload=None, **kwargs):
        return self.request("POST", path, json=payload, **kwargs).raise_for_status().json()

    def put_json(self, path: str, payload=None, **kwargs):
        return self.request("PUT", path, json=payload, **kwargs).raise_for_status().json()

    def delete_json(self, path: str, **kwargs):
        return self.request("DELETE", path, **kwargs).raise_for_status().json()

    # -- convenience -------------------------------------------------------

    def get_text(self, path: str, **kwargs) -> str:
        return self.request("GET", path, **kwargs).raise_for_status().text()

    def get(self, path: str, **kwargs) -> Response:
        return self.request("GET", path, **kwargs)

    def post(self, path: str, **kwargs) -> Response:
        return self.request("POST", path, **kwargs)
