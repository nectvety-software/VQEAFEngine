#!/usr/bin/env python3
"""VQEAF Store host service: catalog bridge and OS package installer.

ABI v9 gives an app host-brokered TCP/UDP sockets, but it has no TLS and no
"install package" call: the module cannot run ``/usr/bin/qeaf-install`` and its
file storage is sandboxed to its own ``data/`` directory. This service is the
bridge that stands where Android's PackageInstaller / Play Store backend would
be. It runs on the machine that owns the QEAF apps directory (the device, or
the test host next to the runtime):

    GET  /health             {"ok":true,"version":"2.0","apps":N}
    GET  /catalog.txt        catalog for the store UI (VQSTORE 2, ids first)
    GET  /installed          apps installed on the OS through the store
    POST /install?id=<key>   start downloading + installing one catalog app
    GET  /status?id=<key>    install job: state, percent, message
    POST /uninstall?id=<key> remove an app installed through the store

Installing works like this:

    1. download the app's ``download_url`` (.qeapp) into ``downloads/``
    2. run the OS installer ``/usr/bin/qeaf-install <pkg>`` (the same verifier,
       signature policy, ``/opt/apps/<id>`` layout and ``data/`` preservation
       the Files app and browser Downloads use) and relay its
       ``STAGE ... / META ... / INSTALL-OK <id> / ERROR ...`` lines as job
       progress
    3. on a host without ``qeaf-install`` (Windows / WSL test runs) fall back to
       a compatible built-in installer that writes the same app directory
       layout (``manifest.json``, ``run.sh``, ``app.conf``, ``.qeaf-install``)

The job state lives in ``<state-dir>/store-state.json`` so the installed list
survives restarts and only lists packages that really exist in ``<apps-dir>``.

Usage:
    python tools/catalog_server.py                    # 127.0.0.1:8099
    python tools/catalog_server.py --host 0.0.0.0     # reachable from the phone
    python tools/catalog_server.py --print            # dump the catalog only
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.parse
import urllib.request
import uuid
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
DEFAULT_CACHE = PROJECT / "data" / "catalog.json"
DEFAULT_DOWNLOADS = PROJECT / "downloads"
DEFAULT_HOST = "127.0.0.1"
DEFAULT_PORT = 8099
SERVER_VERSION = "2.0"
HEALTH_PATH = "/health"
CATALOG_PATH = "/catalog.txt"
INSTALLED_PATH = "/installed"
INSTALL_PATH = "/install"
STATUS_PATH = "/status"
UNINSTALL_PATH = "/uninstall"
OS_INSTALLER = Path("/usr/bin/qeaf-install")
STATE_FILE = "store-state.json"

ACTIVE_STATES = ("queued", "downloading", "verifying", "extracting",
                 "registering", "finalizing")
STAGE_PROGRESS = {
    "verify": ("verifying", 75, "Đang xác minh gói…"),
    "structure": ("verifying", 79, "Đang kiểm tra cấu trúc gói…"),
    "extract": ("extracting", 86, "Đang giải nén ứng dụng…"),
    "register": ("registering", 93, "Đang đăng ký ứng dụng…"),
    "finalize": ("finalizing", 97, "Đang hoàn tất cài đặt…"),
}
PKG_ID_RE = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,95}$")


class InstallError(Exception):
    """Install failure with a user-facing (Vietnamese) message."""


# -- paths / helpers ----------------------------------------------------------

def _local_base() -> Path:
    return Path(os.environ.get("LOCALAPPDATA") or Path.home()) / "VQEAFStore"


def default_apps_dir() -> Path:
    env = os.environ.get("VQEAF_APPS_DIR", "").strip()
    if env:
        return Path(env)
    return _local_base() / "apps" if os.name == "nt" else Path("/opt/apps")


def default_state_dir() -> Path:
    env = os.environ.get("VQEAF_STORE_STATE_DIR", "").strip()
    if env:
        return Path(env)
    return _local_base() / "state" if os.name == "nt" else Path("/opt/state")


def default_installer() -> Path | None:
    env = os.environ.get("QEAF_INSTALLER_BIN", "").strip()
    if env:
        return None if env.lower() == "portable" else Path(env)
    if OS_INSTALLER.is_file() and os.access(OS_INSTALLER, os.X_OK):
        return OS_INSTALLER
    return None


def sanitize(value) -> str:
    """One line, no '|' (the field separator) and no newlines."""
    return " ".join(str(value or "").replace("|", "/").split())


def sanitize_pkg_id(value) -> str:
    value = str(value or "").strip()
    if not value or ".." in value or not PKG_ID_RE.match(value):
        return ""
    return value


def catalog_key(app: dict) -> str:
    """Stable catalog id used by install/status/uninstall requests."""
    key = sanitize(app.get("id"))
    return key or sanitize(app.get("name"))


def kv_fields(text: str) -> dict[str, str]:
    fields: dict[str, str] = {}
    for token in text.split():
        key, sep, value = token.partition("=")
        if sep:
            fields[key] = value
    return fields


def read_install_meta(path: Path) -> dict[str, str]:
    """Parse the ``.qeaf-install`` key=value file written by the installer."""
    fields: dict[str, str] = {}
    try:
        lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    except OSError:
        return fields
    for line in lines:
        key, sep, value = line.partition("=")
        if sep:
            fields[key.strip()] = value.strip()
    return fields


def safe_filename(name: str, fallback: str) -> str:
    name = os.path.basename(str(name or ""))
    cleaned = re.sub(r"[^A-Za-z0-9._-]", "_", name)
    if not cleaned or cleaned in (".", ".."):
        return fallback
    if not cleaned.lower().endswith((".qeapp", ".vqea")):
        cleaned += ".qeapp"
    return cleaned


# -- wire formats -------------------------------------------------------------

def load_apps(cache: Path) -> list[dict]:
    payload = json.loads(Path(cache).read_text(encoding="utf-8"))
    return payload.get("apps", [])


def render_catalog(apps: list[dict]) -> str:
    lines = ["VQSTORE 2"]
    for app in apps:
        lines.append("|".join([
            sanitize(catalog_key(app)),
            sanitize(app.get("name")),
            sanitize(app.get("category")),
            sanitize(app.get("version")),
            sanitize(app.get("download_url")),
            str(len(app.get("screenshots") or [])),
        ]))
    lines.append("END")
    return "\n".join(lines) + "\n"


def render_installed(entries: list[dict]) -> str:
    lines = ["VQSTORE-INSTALLED 1"]
    for entry in entries:
        lines.append("|".join([
            sanitize(entry.get("id")),
            sanitize(entry.get("pkg_id")),
            sanitize(entry.get("name")),
            sanitize(entry.get("version")),
        ]))
    lines.append("END")
    return "\n".join(lines) + "\n"


def render_job(job: dict) -> str:
    return ("VQSTORE-JOB 1\n"
            f"state={sanitize(job.get('state'))}\n"
            f"percent={int(job.get('percent') or 0)}\n"
            f"message={sanitize(job.get('message'))}\n"
            "END\n")


def render_health(apps: list[dict]) -> str:
    """Short JSON health payload for the app's GET /health check."""
    return json.dumps({"ok": True, "version": SERVER_VERSION,
                       "apps": len(apps)}, separators=(",", ":")) + "\n"


def lan_addresses() -> list[str]:
    """Best-effort list of non-loopback IPv4 addresses for the LAN hint."""
    found: list[str] = []

    def add(ip: str) -> None:
        if ip and ip != "0.0.0.0" and not ip.startswith("127.") and ip not in found:
            found.append(ip)

    # Primary route first (UDP connect does not send a packet).
    udp = None
    try:
        udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        udp.settimeout(0.2)
        udp.connect(("192.0.2.1", 9))  # TEST-NET-1, never actually contacted
        add(udp.getsockname()[0])
    except OSError:
        pass
    finally:
        if udp is not None:
            try:
                udp.close()
            except OSError:
                pass
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            add(str(info[4][0]))
    except OSError:
        pass
    return found


# -- service ------------------------------------------------------------------

class StoreService:
    """Catalog + install backend shared by the HTTP handler and the CLI."""

    def __init__(self, cache: Path, downloads: Path | None = None,
                 apps_dir: Path | None = None, state_dir: Path | None = None,
                 installer: Path | None | object = "auto",
                 installer_extra: list[str] | None = None,
                 timeout: float = 30.0):
        self.cache = Path(cache)
        self.downloads = Path(downloads) if downloads else DEFAULT_DOWNLOADS
        self.apps_dir = Path(apps_dir) if apps_dir else default_apps_dir()
        self.state_dir = Path(state_dir) if state_dir else default_state_dir()
        if installer == "auto":
            installer = default_installer()
        self.installer = Path(installer) if installer else None
        self.installer_extra = list(installer_extra or [])
        self.timeout = float(timeout)
        self.lock = threading.Lock()
        self.jobs: dict[str, dict] = {}
        self._state: dict | None = None

    # -- catalog / state -----------------------------------------------------

    def apps(self) -> list[dict]:
        return load_apps(self.cache)

    def find_app(self, key: str) -> dict | None:
        wanted = str(key or "").strip()
        if not wanted:
            return None
        apps = self.apps()
        for app in apps:
            if catalog_key(app) == wanted:
                return app
        folded = wanted.casefold()
        for app in apps:
            if str(app.get("name") or "").casefold() == folded:
                return app
        return None

    def _load_state(self) -> dict:
        if self._state is None:
            path = self.state_dir / STATE_FILE
            data = {}
            try:
                data = json.loads(path.read_text(encoding="utf-8"))
            except (OSError, ValueError):
                data = {}
            installs = data.get("installs") if isinstance(data, dict) else None
            self._state = {"installs": installs if isinstance(installs, dict) else {}}
        return self._state

    def _save_state(self) -> None:
        self.state_dir.mkdir(parents=True, exist_ok=True)
        target = self.state_dir / STATE_FILE
        temp = target.with_name(target.name + ".tmp")
        temp.write_text(json.dumps(self._state, ensure_ascii=False, indent=2) + "\n",
                        encoding="utf-8")
        os.replace(temp, target)

    def _pkg_dir(self, pkg_id: str) -> Path | None:
        pkg_id = sanitize_pkg_id(pkg_id)
        if not pkg_id:
            return None
        return self.apps_dir / pkg_id

    def installed_entries(self) -> list[dict]:
        with self.lock:
            state = self._load_state()
            entries = []
            for app_id, info in state["installs"].items():
                if not isinstance(info, dict):
                    continue
                pkg_id = sanitize_pkg_id(info.get("pkg_id", ""))
                directory = self._pkg_dir(pkg_id)
                if directory is None or not (directory / ".qeaf-install").is_file():
                    continue
                meta = read_install_meta(directory / ".qeaf-install")
                entries.append({
                    "id": app_id,
                    "pkg_id": pkg_id,
                    "name": meta.get("name") or info.get("name") or pkg_id,
                    "version": meta.get("version") or info.get("version") or "",
                    "installed_at": info.get("installed_at", 0),
                })
            entries.sort(key=lambda e: str(e["name"]).casefold())
            return entries

    # -- jobs ----------------------------------------------------------------

    def _set_job(self, job: dict, state: str, percent: int, message: str) -> None:
        with self.lock:
            job["state"] = state
            job["percent"] = int(percent)
            job["message"] = sanitize(message)

    def _snapshot(self, job: dict) -> dict:
        with self.lock:
            return {"state": job["state"], "percent": job["percent"],
                    "message": job["message"]}

    def job_snapshot(self, key: str) -> dict:
        app = self.find_app(key)
        app_id = catalog_key(app) if app else str(key or "").strip()
        with self.lock:
            job = self.jobs.get(app_id)
            if job is not None:
                return {"state": job["state"], "percent": job["percent"],
                        "message": job["message"]}
            state = self._load_state()
            info = state["installs"].get(app_id)
            if isinstance(info, dict):
                directory = self._pkg_dir(info.get("pkg_id", ""))
                if directory is not None and (directory / ".qeaf-install").is_file():
                    return {"state": "done", "percent": 100, "message": "Đã cài đặt"}
        return {"state": "idle", "percent": 0, "message": ""}

    def start_install(self, key: str) -> dict:
        app = self.find_app(key)
        if app is None:
            return {"state": "error", "percent": 0,
                    "message": "Không tìm thấy ứng dụng trong danh mục"}
        app_id = catalog_key(app)
        with self.lock:
            job = self.jobs.get(app_id)
            if job is not None and job["state"] in ACTIVE_STATES:
                return {"state": job["state"], "percent": job["percent"],
                        "message": job["message"]}
            job = {"id": app_id, "state": "queued", "percent": 0,
                   "message": "Đang chuẩn bị cài đặt…"}
            self.jobs[app_id] = job
        if not str(app.get("download_url") or "").strip():
            self._set_job(job, "error", 0, "Ứng dụng chưa có liên kết tải xuống")
            return self._snapshot(job)
        worker = threading.Thread(target=self._run_install, args=(app, job),
                                  daemon=True, name=f"install-{app_id}")
        worker.start()
        return self._snapshot(job)

    def _download_package(self, app: dict, app_id: str, job: dict) -> Path:
        url = str(app.get("download_url") or "").strip()
        self.downloads.mkdir(parents=True, exist_ok=True)
        filename = safe_filename(Path(urllib.parse.urlsplit(url).path).name,
                                 safe_filename(app_id, "app") + ".qeapp")
        target = self.downloads / filename
        part = target.with_name(target.name + ".part")
        self._set_job(job, "downloading", -1, "Đang tải ứng dụng…")
        try:
            request = urllib.request.Request(url, headers={"User-Agent": "VQEAFStoreBridge/2.0"})
            with urllib.request.urlopen(request, timeout=self.timeout) as response:
                total = 0
                try:
                    total = int(response.headers.get("Content-Length") or 0)
                except (TypeError, ValueError):
                    total = 0
                done = 0
                reported = -2
                with open(part, "wb") as out:
                    while True:
                        chunk = response.read(64 * 1024)
                        if not chunk:
                            break
                        out.write(chunk)
                        done += len(chunk)
                        percent = int(done * 70 / total) if total > 0 else -1
                        if percent != reported:
                            reported = percent
                            self._set_job(job, "downloading", percent, "Đang tải ứng dụng…")
        except Exception as exc:  # urllib raises many exception types
            try:
                part.unlink()
            except OSError:
                pass
            raise InstallError(f"Không tải được gói: {exc}") from None
        if not part.is_file() or part.stat().st_size == 0:
            try:
                part.unlink()
            except OSError:
                pass
            raise InstallError("Gói tải về rỗng")
        os.replace(part, target)
        return target

    def _run_install(self, app: dict, job: dict) -> None:
        app_id = catalog_key(app)
        try:
            package = self._download_package(app, app_id, job)
            if self.installer is not None:
                pkg_id, name, version = self._run_os_installer(package, job)
            else:
                pkg_id, name, version = self._run_portable_install(package, app, app_id, job)
            with self.lock:
                state = self._load_state()
                state["installs"][app_id] = {
                    "pkg_id": pkg_id,
                    "name": name or str(app.get("name") or ""),
                    "version": version or str(app.get("version") or ""),
                    "installed_at": int(time.time()),
                }
                self._save_state()
                job["state"] = "done"
                job["percent"] = 100
                job["message"] = "Đã cài đặt"
        except InstallError as exc:
            self._set_job(job, "error", 0, str(exc))
        except Exception as exc:  # a worker must never die silently
            self._set_job(job, "error", 0, f"Lỗi cài đặt: {exc}")

    def _run_os_installer(self, package: Path, job: dict):
        """Run ``/usr/bin/qeaf-install`` and relay its progress protocol."""
        self._set_job(job, *STAGE_PROGRESS["verify"])
        env = dict(os.environ)
        env["QEAF_INSTALLER"] = "store"
        command = [str(self.installer), *self.installer_extra, str(package)]
        try:
            proc = subprocess.Popen(command, stdout=subprocess.PIPE,
                                    stderr=subprocess.STDOUT, text=True,
                                    encoding="utf-8", errors="replace", env=env)
        except OSError as exc:
            raise InstallError(f"Không chạy được trình cài đặt: {exc}") from None
        pkg_id = ""
        meta_name = ""
        meta_version = ""
        error_line = ""
        assert proc.stdout is not None
        for raw in proc.stdout:
            line = raw.strip()
            if line.startswith("STAGE "):
                stage = line.split(None, 1)[1].strip().lower()
                progress = STAGE_PROGRESS.get(stage)
                if progress is not None:
                    self._set_job(job, *progress)
            elif line.startswith("META "):
                fields = kv_fields(line[5:])
                if fields.get("name"):
                    meta_name = fields["name"]
                if fields.get("version") and fields["version"] != "?":
                    meta_version = fields["version"]
            elif line.startswith("INSTALL-OK "):
                pkg_id = line.split(None, 1)[1].strip()
            elif line.startswith("ERROR "):
                error_line = line
        proc.stdout.close()
        code = proc.wait()
        if code != 0 or not pkg_id:
            if error_line:
                parts = error_line.split(None, 2)
                message = parts[2] if len(parts) > 2 else error_line
                raise InstallError(message)
            raise InstallError(f"Cài đặt thất bại (mã {code})")
        pkg_id = sanitize_pkg_id(pkg_id)
        directory = self._pkg_dir(pkg_id)
        if directory is None or not directory.is_dir():
            raise InstallError("Không tìm thấy ứng dụng sau khi cài đặt")
        meta = read_install_meta(directory / ".qeaf-install")
        return (pkg_id,
                meta.get("name") or meta_name,
                meta.get("version") or meta_version)

    def _run_portable_install(self, package: Path, app: dict, app_id: str, job: dict):
        """Built-in installer with the same layout as qeaf-install.

        Used when the host has no ``/usr/bin/qeaf-install`` (Windows test runs,
        WSL host tests). It writes a real app directory into ``apps_dir`` just
        like the OS installer does, marked ``installer=store-portable`` and
        ``signed=0`` because the host has no qeaf-verify.
        """
        self._set_job(job, *STAGE_PROGRESS["verify"])
        self.apps_dir.mkdir(parents=True, exist_ok=True)
        try:
            archive = zipfile.ZipFile(package)
        except (OSError, zipfile.BadZipFile) as exc:
            raise InstallError(f"Gói không phải tệp .qeapp hợp lệ: {exc}") from None
        staging: Path | None = None
        with archive:
            infos = archive.infolist()
            names: set[str] = set()
            for info in infos:
                name = info.filename
                if not name or name.startswith("/") or "\\" in name or ".." in name.split("/"):
                    raise InstallError("Gói chứa đường dẫn không an toàn")
                if name in names:
                    raise InstallError("Gói chứa tệp trùng lặp")
                if info.flag_bits & 0x1:
                    raise InstallError("Gói đã được mã hoá")
                names.add(name)
            if "manifest.json" not in names:
                raise InstallError("Gói thiếu manifest.json")
            try:
                manifest = json.loads(archive.read("manifest.json").decode("utf-8"))
            except (ValueError, UnicodeDecodeError) as exc:
                raise InstallError(f"manifest.json không hợp lệ: {exc}") from None
            if not isinstance(manifest, dict):
                raise InstallError("manifest.json không hợp lệ")
            pkg_id = sanitize_pkg_id(manifest.get("id"))
            if not pkg_id:
                raise InstallError("Gói thiếu mã ứng dụng (id)")
            name = sanitize(manifest.get("name")) or pkg_id
            version = sanitize(manifest.get("version")) or str(app.get("version") or "0.0.0")
            entry = str(manifest.get("entry") or "")
            if not entry:
                raise InstallError("Gói thiếu trường entry")
            abi = str(manifest.get("abi_version") or "")
            arch = ",".join(str(a) for a in (manifest.get("architecture") or []))
            self._set_job(job, *STAGE_PROGRESS["structure"])
            staging = Path(tempfile.mkdtemp(prefix=".store-stage-", dir=str(self.apps_dir)))
            try:
                for info in infos:
                    target = staging / info.filename
                    if info.is_dir():
                        target.mkdir(parents=True, exist_ok=True)
                        continue
                    target.parent.mkdir(parents=True, exist_ok=True)
                    with archive.open(info) as src, open(target, "wb") as dst:
                        shutil.copyfileobj(src, dst)
            except Exception:
                shutil.rmtree(staging, ignore_errors=True)
                raise
        try:
            if not (staging / "manifest.json").is_file():
                raise InstallError("Giải nén xong nhưng thiếu manifest.json")
            self._set_job(job, *STAGE_PROGRESS["extract"])
            (staging / "run.sh").write_text(
                '#!/bin/sh\nexec /usr/bin/qeaf-run "$(cd "$(dirname "$0")" && pwd)"\n',
                encoding="utf-8")
            os.chmod(staging / "run.sh", 0o755)
            (staging / "app.conf").write_text(
                f"NAME={name}\nEXEC=run.sh\nICON={name[:1]}\nVERSION={version}\n",
                encoding="utf-8")
            digest = hashlib.sha256(package.read_bytes()).hexdigest()
            meta = "\n".join([
                "format_version=1",
                f"id={pkg_id}",
                f"name={name}",
                f"version={version}",
                f"entry={entry}",
                f"abi={abi}",
                f"arch={arch}",
                "signed=0",
                "signature=none",
                "publisher_signed=0",
                "publisher_key_id=",
                "publisher_name=",
                "publisher_fingerprint=",
                "publisher_trusted=0",
                "permissions=",
                f"package_sha256={digest}",
                f"installed_at={int(time.time())}",
                "installer=store-portable",
                f"catalog_id={app_id}",
            ]) + "\n"
            (staging / ".qeaf-install").write_text(meta, encoding="utf-8")
            self._set_job(job, *STAGE_PROGRESS["register"])
            self._set_job(job, *STAGE_PROGRESS["finalize"])
            self._swap_in(staging, self.apps_dir / pkg_id)
        except Exception:
            if staging is not None:
                shutil.rmtree(staging, ignore_errors=True)
            raise
        return pkg_id, name, version

    def _swap_in(self, staging: Path, dest: Path) -> None:
        """Move staging into dest, preserving an existing ``data/`` directory."""
        token = uuid.uuid4().hex[:8]
        old = dest.parent / f".old-{dest.name}-{token}"
        saved_data = dest.parent / f".data-{dest.name}-{token}"
        had_old = dest.exists()
        had_data = had_old and (dest / "data").is_dir()
        try:
            if had_data:
                shutil.move(str(dest / "data"), str(saved_data))
            if had_old:
                dest.rename(old)
            try:
                staging.rename(dest)
            except OSError:
                shutil.copytree(staging, dest)
                shutil.rmtree(staging, ignore_errors=True)
            if had_data and saved_data.is_dir():
                if (dest / "data").exists():
                    shutil.rmtree(dest / "data", ignore_errors=True)
                shutil.move(str(saved_data), str(dest / "data"))
            if old.exists():
                shutil.rmtree(old, ignore_errors=True)
        except Exception:
            if not dest.exists() and old.exists():
                old.rename(dest)
            if saved_data.is_dir() and dest.exists() and not (dest / "data").exists():
                try:
                    shutil.move(str(saved_data), str(dest / "data"))
                except OSError:
                    pass
            shutil.rmtree(staging, ignore_errors=True)
            raise

    # -- uninstall -----------------------------------------------------------

    def uninstall(self, key: str) -> tuple[bool, str]:
        app = self.find_app(key)
        app_id = catalog_key(app) if app else str(key or "").strip()
        with self.lock:
            job = self.jobs.get(app_id)
            if job is not None and job["state"] in ACTIVE_STATES:
                return False, "Ứng dụng đang được cài đặt"
            state = self._load_state()
            info = state["installs"].get(app_id)
            if not isinstance(info, dict):
                return False, "Ứng dụng chưa được cài đặt"
            directory = self._pkg_dir(info.get("pkg_id", ""))
            if directory is not None and directory.exists():
                try:
                    shutil.rmtree(directory)
                except OSError as exc:
                    return False, f"Không thể gỡ cài đặt: {exc}"
            state["installs"].pop(app_id, None)
            self.jobs.pop(app_id, None)
            self._save_state()
        return True, ""


# -- HTTP ---------------------------------------------------------------------

def make_handler(service: StoreService | Path, verbose: bool = False):
    if not isinstance(service, StoreService):
        service = StoreService(Path(service))

    class StoreHandler(BaseHTTPRequestHandler):
        server_version = "VQEAFStoreBridge/2.0"

        def _send(self, status: int, body: str,
                  content_type: str = "text/plain; charset=utf-8") -> None:
            data = body.encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", content_type)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "close")
            self.end_headers()
            try:
                self.wfile.write(data)
            except (BrokenPipeError, ConnectionResetError):
                pass

        def _param(self, name: str) -> str:
            query = urllib.parse.urlsplit(self.path).query
            values = urllib.parse.parse_qs(query, keep_blank_values=True)
            return (values.get(name) or [""])[0]

        def do_GET(self):  # noqa: N802 (http.server naming)
            path = urllib.parse.urlsplit(self.path).path
            try:
                if path == HEALTH_PATH:
                    self._send(200, render_health(service.apps()),
                               "application/json; charset=utf-8")
                elif path in (CATALOG_PATH, "/"):
                    self._send(200, render_catalog(service.apps()))
                elif path == INSTALLED_PATH:
                    self._send(200, render_installed(service.installed_entries()))
                elif path == STATUS_PATH:
                    self._send(200, render_job(service.job_snapshot(self._param("id"))))
                elif path == INSTALL_PATH:
                    self._send(200, render_job(service.start_install(self._param("id"))))
                else:
                    self._send(404, "ERROR not found\n")
            except Exception as exc:  # keep the bridge responsive
                self._send(500, f"ERROR {sanitize(exc)}\n")

        def do_POST(self):  # noqa: N802
            path = urllib.parse.urlsplit(self.path).path
            try:
                length = int(self.headers.get("Content-Length") or 0)
                if length > 0:
                    self.rfile.read(min(length, 65536))
            except (TypeError, ValueError):
                pass
            try:
                if path == INSTALL_PATH:
                    self._send(200, render_job(service.start_install(self._param("id"))))
                elif path == UNINSTALL_PATH:
                    ok, message = service.uninstall(self._param("id"))
                    self._send(200, "OK\n" if ok else f"ERROR {sanitize(message)}\n")
                else:
                    self._send(404, "ERROR not found\n")
            except Exception as exc:
                self._send(500, f"ERROR {sanitize(exc)}\n")

        def log_message(self, fmt, *args):
            if verbose:
                super().log_message(fmt, *args)

    return StoreHandler


def serve(service: StoreService, host: str, port: int, verbose: bool) -> int:
    server = ThreadingHTTPServer((host, port), make_handler(service, verbose))
    server.daemon_threads = True
    actual_host, actual_port = server.server_address[0], server.server_address[1]
    shown_host = host if host not in ("", "0.0.0.0") else str(actual_host)
    print(f"listening: http://{host}:{actual_port}", flush=True)
    print(f"health: http://{shown_host}:{actual_port}{HEALTH_PATH}", flush=True)
    print(f"catalog: http://{shown_host}:{actual_port}{CATALOG_PATH}", flush=True)
    if host in ("", "0.0.0.0"):
        lan = lan_addresses()
        if lan:
            for ip in lan:
                print(f"LAN (phone/PC): http://{ip}:{actual_port}  "
                      f"-> assets/store.conf host={ip} port={actual_port}",
                      flush=True)
        else:
            print("LAN: could not detect a non-loopback IPv4 address; use "
                  "this PC's Wi-Fi IP and port %d in assets/store.conf"
                  % actual_port, flush=True)
    elif host.startswith("127.") or host == "localhost":
        print("local only: use --host 0.0.0.0 to let a phone on the same "
              "Wi-Fi connect", flush=True)
    print(f"apps: {service.apps_dir}")
    print(f"state: {service.state_dir}")
    print(f"downloads: {service.downloads}")
    if service.installer is not None:
        print(f"installer: {service.installer}")
    else:
        print("installer: portable (OS qeaf-install not found)")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("stopped")
    finally:
        server.server_close()
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--cache", type=Path, default=DEFAULT_CACHE,
                        help="catalog.json written by airtable_sync.py pull")
    parser.add_argument("--downloads", type=Path, default=DEFAULT_DOWNLOADS,
                        help="cache directory for downloaded .qeapp files")
    parser.add_argument("--apps-dir", type=Path, default=None,
                        help="apps root, /opt/apps on LinuxViolet (env VQEAF_APPS_DIR)")
    parser.add_argument("--state-dir", type=Path, default=None,
                        help="state directory, /opt/state on LinuxViolet (env VQEAF_STORE_STATE_DIR)")
    parser.add_argument("--installer", default="auto",
                        help="OS installer path, 'portable' or 'auto' (default: /usr/bin/qeaf-install if present)")
    parser.add_argument("--host", default=DEFAULT_HOST,
                        help=f"bind address (default {DEFAULT_HOST}; use 0.0.0.0 for a phone)")
    parser.add_argument("--port", type=int, default=DEFAULT_PORT)
    parser.add_argument("--timeout", type=float, default=30.0,
                        help="download timeout in seconds (default 30)")
    parser.add_argument("--print", dest="print_only", action="store_true",
                        help="print the catalog wire format and exit")
    parser.add_argument("--verbose", action="store_true", help="log each request")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        if args.print_only:
            print(render_catalog(load_apps(args.cache)), end="")
            return 0
        installer: Path | None | str = args.installer
        if isinstance(installer, str) and installer.lower() == "auto":
            installer = "auto"
        elif isinstance(installer, str) and installer.lower() == "portable":
            installer = None
        service = StoreService(cache=args.cache, downloads=args.downloads,
                               apps_dir=args.apps_dir, state_dir=args.state_dir,
                               installer=installer, timeout=args.timeout)
        return serve(service, args.host, args.port, args.verbose)
    except (OSError, ValueError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
