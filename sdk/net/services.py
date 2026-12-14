"""Host-side Application Framework services for the QEAF App Development Stack.

These mirror the managers a device OS would expose — window, activity,
connectivity, content and location — but they run **in the host process**, not
inside the ``.qeapp`` sandbox. That distinction is not a design preference, it
is a hard constraint: the QEAF ABI v6 table is fifteen drawing/file functions
with no socket, no thread and no clock, and the module is compiled
``-target x86_64-freestanding-none`` with no libc. An app therefore cannot open
a connection at all; the host has to do it on the app's behalf.

Nothing here pretends to be more than it is:

* ``window`` and ``activity`` are real bookkeeping over the fixed 720x1560
  canvas and the six lifecycle events the runtime already defines;
* ``connectivity`` really probes the network and caches the answer;
* ``content`` really persists JSON to disk;
* ``location`` reports **unsupported** unless the caller plugs in a provider,
  because there is no GPS or location hardware behind this runtime and
  inventing coordinates would be worse than admitting it.
"""
from __future__ import annotations

import json
import os
import re
import socket
import tempfile
import time
from dataclasses import dataclass
from pathlib import Path

from .errors import ServiceUnavailable

# The QEAF canvas is fixed for this device profile; kept local so the SDK does
# not import application code. Callers may override through WindowService.
CANVAS_W = 720
CANVAS_H = 1560
CANVAS_DENSITY = 2.0  # 360dp reference width scaled to 720px

_SAFE_NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$")


@dataclass(frozen=True)
class ServiceInfo:
    """A snapshot of one service's identity and availability."""

    name: str
    version: str
    available: bool
    detail: str


class Service:
    """Base class: a named capability the host can offer."""

    NAME = ""
    VERSION = "1.0"

    def available(self) -> bool:
        return True

    def detail(self) -> str:
        return ""

    def info(self) -> ServiceInfo:
        return ServiceInfo(self.NAME, self.VERSION, self.available(), self.detail())


# --------------------------------------------------------------------------- #
# window
# --------------------------------------------------------------------------- #


class WindowService(Service):
    """Canvas geometry the host renders apps into."""

    NAME = "window"

    def __init__(self, width: int = CANVAS_W, height: int = CANVAS_H,
                 density: float = CANVAS_DENSITY) -> None:
        if width <= 0 or height <= 0:
            raise ValueError("canvas dimensions must be positive")
        self.width = int(width)
        self.height = int(height)
        self.density = float(density)

    def metrics(self) -> dict:
        """Everything a layout needs in one call."""
        return {
            "width": self.width,
            "height": self.height,
            "density": self.density,
            "dp_width": int(self.width / self.density),
            "dp_height": int(self.height / self.density),
            "orientation": "portrait" if self.height >= self.width else "landscape",
            "status_bar": 48,
            "nav_bar": 112,
            "home_indicator": 48,
        }

    def detail(self) -> str:
        return f"{self.width}x{self.height} @{self.density:g}x"


# --------------------------------------------------------------------------- #
# activity
# --------------------------------------------------------------------------- #


class ActivityService(Service):
    """Tracks app lifecycle state using the runtime's own event names."""

    NAME = "activity"
    # The transitions the runtime defines; anything else is a caller bug.
    _ALLOWED = {
        "start": ("created",),
        "pause": ("started", "resumed"),
        "resume": ("paused",),
        "stop": ("started", "paused", "resumed"),
        "destroy": ("created", "started", "paused", "resumed", "stopped"),
    }

    def __init__(self) -> None:
        self._states: dict[str, str] = {}
        self._history: list[tuple[str, str, float]] = []

    def create(self, app_id: str) -> str:
        if not app_id:
            raise ValueError("app_id must not be empty")
        self._states[app_id] = "created"
        self._record(app_id, "created")
        return "created"

    def transition(self, app_id: str, event: str) -> str:
        """Apply one lifecycle event, rejecting illegal transitions."""
        if event not in self._ALLOWED:
            raise ValueError(f"unknown lifecycle event: {event}")
        current = self._states.get(app_id)
        if current is None:
            raise KeyError(f"app not created: {app_id}")
        if current not in self._ALLOWED[event]:
            raise ValueError(f"cannot {event} {app_id} from {current}")
        target = {"start": "started", "pause": "paused", "resume": "resumed",
                  "stop": "stopped", "destroy": "destroyed"}[event]
        self._states[app_id] = target
        self._record(app_id, target)
        return target

    def state_of(self, app_id: str) -> str | None:
        return self._states.get(app_id)

    def running(self) -> list[str]:
        """Apps that are started or resumed, i.e. actually on screen."""
        return sorted(a for a, s in self._states.items()
                      if s in ("started", "resumed"))

    def history(self) -> list[tuple[str, str, float]]:
        return list(self._history)

    def _record(self, app_id: str, state: str) -> None:
        self._history.append((app_id, state, time.time()))

    def detail(self) -> str:
        return f"{len(self.running())} running / {len(self._states)} tracked"


# --------------------------------------------------------------------------- #
# connectivity
# --------------------------------------------------------------------------- #


class ConnectivityService(Service):
    """Real reachability probe with a short cache.

    Uses a TCP connect to a well-known address rather than an HTTP request:
    it needs no DNS, no TLS and no body, so it answers in milliseconds and
    works even when the proxy configuration is broken.
    """

    NAME = "connectivity"

    def __init__(self, probes=(("1.1.1.1", 53), ("8.8.8.8", 53)),
                 timeout: float = 1.0, ttl: float = 10.0) -> None:
        self.probes = tuple(probes)
        self.timeout = float(timeout)
        self.ttl = float(ttl)
        self._cached: bool | None = None
        self._checked_at = 0.0

    def online(self, refresh: bool = False) -> bool:
        now = time.time()
        if not refresh and self._cached is not None and (now - self._checked_at) < self.ttl:
            return self._cached
        result = False
        for host, port in self.probes:
            try:
                with socket.create_connection((host, port), timeout=self.timeout):
                    result = True
                    break
            except OSError:
                continue
        self._cached = result
        self._checked_at = now
        return result

    def status(self, refresh: bool = False) -> dict:
        online = self.online(refresh=refresh)
        return {
            "online": online,
            "checked_at": self._checked_at,
            "cached": not refresh,
            "probes": [f"{h}:{p}" for h, p in self.probes],
        }

    def detail(self) -> str:
        if self._cached is None:
            return "not probed yet"
        return "online" if self._cached else "offline"


# --------------------------------------------------------------------------- #
# content
# --------------------------------------------------------------------------- #


class ContentService(Service):
    """A small JSON-backed content store, one file per collection.

    Writes go through a temporary file and ``os.replace`` so an interrupted
    write cannot truncate an existing collection.
    """

    NAME = "content"

    def __init__(self, root) -> None:
        self.root = Path(root)
        self.root.mkdir(parents=True, exist_ok=True)

    def _path(self, collection: str) -> Path:
        if not _SAFE_NAME.fullmatch(collection or ""):
            raise ValueError(f"invalid collection name: {collection!r}")
        return self.root / f"{collection}.json"

    def _load(self, collection: str) -> dict:
        path = self._path(collection)
        if not path.is_file():
            return {}
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return {}
        return data if isinstance(data, dict) else {}

    def put(self, collection: str, key: str, value) -> None:
        if not _SAFE_NAME.fullmatch(key or ""):
            raise ValueError(f"invalid key: {key!r}")
        data = self._load(collection)
        data[key] = value
        self._write(collection, data)

    def get(self, collection: str, key: str, default=None):
        return self._load(collection).get(key, default)

    def delete(self, collection: str, key: str) -> bool:
        data = self._load(collection)
        if key not in data:
            return False
        del data[key]
        self._write(collection, data)
        return True

    def keys(self, collection: str) -> list[str]:
        return sorted(self._load(collection))

    def dump(self, collection: str) -> dict:
        return dict(self._load(collection))

    def _write(self, collection: str, data: dict) -> None:
        path = self._path(collection)
        handle, temp = tempfile.mkstemp(dir=str(self.root), suffix=".tmp")
        try:
            with os.fdopen(handle, "w", encoding="utf-8") as stream:
                json.dump(data, stream, ensure_ascii=False, indent=2, sort_keys=True)
            os.replace(temp, path)
        except BaseException:
            try:
                os.unlink(temp)
            except OSError:
                pass
            raise

    def detail(self) -> str:
        return str(self.root)


# --------------------------------------------------------------------------- #
# location
# --------------------------------------------------------------------------- #


class LocationService(Service):
    """Location is **not** available by default.

    The QEAF runtime exposes no GPS, no Wi-Fi scan and no cell info, and the
    ABI has no call that could carry a fix. Reporting fabricated coordinates
    would silently corrupt any app that trusted them, so this service stays
    unavailable until the caller supplies a real provider.
    """

    NAME = "location"

    def __init__(self, provider=None) -> None:
        self._provider = provider

    def set_provider(self, provider) -> None:
        """Install a callable returning ``{lat, lon, accuracy_m, source}``."""
        if provider is not None and not callable(provider):
            raise TypeError("location provider must be callable")
        self._provider = provider

    def available(self) -> bool:
        return self._provider is not None

    def detail(self) -> str:
        return "provider installed" if self._provider else "no location source"

    def current(self) -> dict:
        if self._provider is None:
            raise ServiceUnavailable(
                self.NAME,
                "the QEAF runtime exposes no location source; install one with "
                "LocationService.set_provider()",
            )
        return dict(self._provider())


# --------------------------------------------------------------------------- #
# registry
# --------------------------------------------------------------------------- #


class ServiceRegistry:
    """Name -> service lookup with an availability report."""

    def __init__(self, services=()) -> None:
        self._services: dict[str, Service] = {}
        for service in services:
            self.register(service)

    def register(self, service: Service) -> None:
        if not getattr(service, "NAME", ""):
            raise ValueError("service has no NAME")
        self._services[service.NAME] = service

    def get(self, name: str):
        return self._services.get(name)

    def require(self, name: str):
        """Return the service or raise :class:`ServiceUnavailable`."""
        service = self._services.get(name)
        if service is None:
            raise ServiceUnavailable(name, "not registered")
        if not service.available():
            raise ServiceUnavailable(name, service.detail() or "unavailable")
        return service

    def names(self) -> list[str]:
        return sorted(self._services)

    def report(self) -> list[ServiceInfo]:
        return [self._services[name].info() for name in self.names()]


def default_registry(content_root=None) -> ServiceRegistry:
    """Registry with the five framework services wired up.

    ``content_root`` defaults to ``%LOCALAPPDATA%\\VQEAFEngine\\content`` on
    Windows and ``~/.local/share/vqeafengine/content`` elsewhere.
    """
    if content_root is None:
        base = os.environ.get("LOCALAPPDATA")
        root = (Path(base) / "VQEAFEngine" / "content") if base else (
            Path.home() / ".local" / "share" / "vqeafengine" / "content")
    else:
        root = Path(content_root)
    return ServiceRegistry([
        WindowService(),
        ActivityService(),
        ConnectivityService(),
        ContentService(root),
        LocationService(),
    ])
