#!/usr/bin/env python3
"""Host-side Airtable bridge for the VQEAF Store QEAPP.

A ``.qeapp`` module cannot open a socket: the QEAF native ABI has no network
entry point and the module is compiled freestanding (see
``docs/NETWORK.md`` in VQEAFEngine). The connection to Airtable therefore lives
here, in the host tool:

    Airtable  ->  tools/airtable_sync.py  ->  src/store_data.c  ->  VQEAF Store UI

``pull`` downloads every record of the configured table(s) through the SDK's
``sdk/net`` HTTP client, optionally downloads the app icons, and regenerates the
embedded catalog. Credentials come from ``connect.txt`` (``API = <baseId>/<tableId>``
and ``TOKEN = pat...``) or from ``AIRTABLE_API`` / ``AIRTABLE_TOKEN`` environment
variables. The token is never written into the generated C source or the JSON
cache.

Examples:
    python tools/airtable_sync.py pull
    python tools/airtable_sync.py pull --table tblkUdQ2AM9tKpGkr:Games --table tble5TvMN7pjDQDQD:Apps
    python tools/airtable_sync.py list --offline
    python tools/airtable_sync.py download "Flappy Bird" --out downloads
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import os
import sys
import unicodedata
import urllib.parse
import zlib
from datetime import datetime, timezone
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[1]
DEFAULT_CONNECT = PROJECT / "connect.txt"
DEFAULT_CACHE = PROJECT / "data" / "catalog.json"
DEFAULT_C_SOURCE = PROJECT / "src" / "store_data.c"
AIRTABLE_HOST = "https://api.airtable.com/v0"

# Fields the store understands. Only Name is required; everything else has a
# safe default so the table can grow without breaking the build.
FIELD_NAME = "Name"
FIELD_SUMMARY = "describe"
FIELD_CATEGORY = "Category"
FIELD_VERSION = "Version"
FIELD_DOWNLOAD = "URL_Downloads"
FIELD_ICON = "app_icon"
FIELD_SCREENSHOTS = "screenshots"

DEFAULT_CATEGORY = "Ứng dụng"
DEFAULT_VERSION = "1.0.0"
DEFAULT_SUMMARY = "Chưa có mô tả"
ICON_CAP = 96
SHOT_WIDTH = 160
SHOT_MAX = 6

_CHAR_MAP = {
    "\u0111": "d", "\u0110": "D",
    "\u2018": "'", "\u2019": "'", "\u201c": '"', "\u201d": '"',
    "\u2013": "-", "\u2014": "-", "\u2026": "...",
}


# -- configuration -----------------------------------------------------------

def parse_connect(text: str) -> tuple[str, str, str]:
    """Return (base_id, table_id, token) from connect.txt style text."""
    values: dict[str, str] = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith(("//", "#", ";")):
            continue
        key, sep, value = line.partition("=")
        if not sep:
            continue
        values[key.strip().upper()] = value.strip()
    api = values.get("API", "")
    token = values.get("TOKEN", "")
    base, _, table = api.partition("/")
    if not base or not table or not token:
        raise ValueError("connect.txt must define API = <baseId>/<tableId> and TOKEN = pat...")
    return base, table, token


def load_credentials(connect: Path | None) -> tuple[str, str, str]:
    env_api = os.environ.get("AIRTABLE_API", "").strip()
    env_token = os.environ.get("AIRTABLE_TOKEN", "").strip()
    if env_api and env_token:
        base, _, table = env_api.partition("/")
        if base and table:
            return base, table, env_token
    path = connect or DEFAULT_CONNECT
    if path.is_file():
        return parse_connect(path.read_text(encoding="utf-8"))
    # Sealed credentials (tools/connect_vault.py): connect.enc next to the
    # plaintext path, or a .enc path passed explicitly.
    sealed = path if path.suffix.lower() == ".enc" else path.with_suffix(".enc")
    if sealed.is_file():
        vault = _load_vault()
        try:
            text = vault.unseal(sealed.read_bytes()).decode("utf-8")
        except Exception as exc:
            raise ValueError(f"cannot open {sealed}: {exc}") from None
        return parse_connect(text)
    raise ValueError(f"connect file not found: {path} (or {sealed}); "
                     "or set AIRTABLE_API/AIRTABLE_TOKEN")


def _load_vault():
    """Import connect_vault.py next to this file (works from any sys.path)."""
    source = Path(__file__).resolve().parent / "connect_vault.py"
    spec = importlib.util.spec_from_file_location("connect_vault", source)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def parse_table_spec(spec: str) -> tuple[str, str]:
    """``tblXXXX`` or ``tblXXXX:Games`` -> (table_id, label)."""
    table_id, _, label = spec.partition(":")
    table_id = table_id.strip()
    label = label.strip()
    if not table_id:
        raise ValueError(f"bad --table value: {spec!r}")
    return table_id, label


def selected_tables(args) -> list[tuple[str, str]]:
    specs = getattr(args, "table", None) or []
    if specs:
        return [parse_table_spec(spec) for spec in specs]
    _, table, _ = load_credentials(args.connect)
    return [(table, DEFAULT_CATEGORY)]


# -- SDK / HTTP ---------------------------------------------------------------

def resolve_sdk(explicit: str | None) -> Path:
    """Find the VQEAF SDK directory that contains ``net``."""
    candidates: list[Path] = []
    if explicit:
        candidates.append(Path(explicit))
    if os.environ.get("VQEAF_SDK"):
        candidates.append(Path(os.environ["VQEAF_SDK"]))
    for parent in PROJECT.parents:
        candidates.append(parent / "sdk" / "cli" / "qeaf.py")
    for raw in candidates:
        path = raw.expanduser()
        if path.is_file() and path.name == "qeaf.py":
            return path.parent.parent
        if (path / "net" / "__init__.py").is_file():
            return path
        if (path / "sdk" / "net" / "__init__.py").is_file():
            return path / "sdk"
    raise ValueError("VQEAF SDK not found; pass --sdk PATH/TO/sdk or set VQEAF_SDK")


def load_net(sdk_dir: Path):
    ensure_ca_bundle(sdk_dir)
    sys.path.insert(0, str(sdk_dir))
    import net  # noqa: E402  (imported only once the SDK path is known)
    return net


def ensure_ca_bundle(sdk_dir: Path) -> None:
    """Point OpenSSL at a CA bundle when the host store is incomplete.

    CPython uses the Windows certificate store by default; on a machine missing
    a root (Cloudinary's Let's Encrypt chain, for example) downloads fail with
    CERTIFICATE_VERIFY_FAILED. If certifi is importable - or present in the
    VQEAFEngine .venv next to the SDK - use its bundle unless the caller already
    chose one. Purely a fallback: nothing is downloaded or installed.
    """
    if os.environ.get("SSL_CERT_FILE"):
        return
    candidates: list[Path] = []
    try:
        import certifi
        candidates.append(Path(certifi.where()))
    except ImportError:
        pass
    engine = sdk_dir.parent
    candidates.extend(sorted(engine.glob(".venv/**/certifi/cacert.pem")))
    for candidate in candidates:
        if candidate.is_file():
            os.environ["SSL_CERT_FILE"] = str(candidate)
            return


def fetch_records(net, base: str, table: str, token: str) -> list[dict]:
    client = net.HttpClient(timeout=15.0, retries=2, max_bytes=4 * 1024 * 1024)
    headers = {"Authorization": f"Bearer {token}", "Accept": "application/json"}
    records: list[dict] = []
    offset = ""
    while True:
        query = {"pageSize": "100"}
        if offset:
            query["offset"] = offset
        url = f"{AIRTABLE_HOST}/{base}/{table}?{urllib.parse.urlencode(query)}"
        response = client.get(url, headers=headers)
        response.raise_for_status()
        payload = response.json()
        records.extend(payload.get("records", []))
        offset = payload.get("offset") or ""
        if not offset:
            return records


# -- PNG -> RGB565 ------------------------------------------------------------
# The runtime can only blit raw RGB565 pixels, so the host tool decodes the
# Airtable icon PNGs here (stdlib zlib) and embeds the pixels in the module.

def decode_png(data: bytes):
    """Return (width, height, [ (r,g,b,a), ... ]) or None when unsupported."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    pos = 8
    width = height = bit_depth = color_type = interlace = 0
    idat = bytearray()
    palette = None
    trns = None
    while pos + 8 <= len(data):
        length = int.from_bytes(data[pos:pos + 4], "big")
        ctype = data[pos + 4:pos + 8]
        chunk = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width = int.from_bytes(chunk[0:4], "big")
            height = int.from_bytes(chunk[4:8], "big")
            bit_depth = chunk[8]
            color_type = chunk[9]
            interlace = chunk[12]
        elif ctype == b"PLTE":
            palette = [tuple(chunk[i:i + 3]) for i in range(0, len(chunk), 3)]
        elif ctype == b"tRNS":
            trns = chunk
        elif ctype == b"IDAT":
            idat += chunk
        elif ctype == b"IEND":
            break
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}.get(color_type)
    if bit_depth != 8 or interlace != 0 or channels is None or not idat:
        return None
    try:
        raw = zlib.decompress(bytes(idat))
    except zlib.error:
        return None
    stride = width * channels
    if len(raw) < height * (stride + 1):
        return None
    pixels = []
    previous = bytearray(stride)
    offset = 0
    for _ in range(height):
        filter_type = raw[offset]
        offset += 1
        line = bytearray(raw[offset:offset + stride])
        offset += stride
        if filter_type == 1:
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif filter_type == 2:
            for i in range(stride):
                line[i] = (line[i] + previous[i]) & 0xFF
        elif filter_type == 3:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((left + previous[i]) >> 1)) & 0xFF
        elif filter_type == 4:
            for i in range(stride):
                left = line[i - channels] if i >= channels else 0
                up = previous[i]
                up_left = previous[i - channels] if i >= channels else 0
                p = left + up - up_left
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - up_left)
                pred = left if (pa <= pb and pa <= pc) else (up if pb <= pc else up_left)
                line[i] = (line[i] + pred) & 0xFF
        previous = line
        for x in range(width):
            i = x * channels
            if color_type == 0:
                g = line[i]
                rgba = (g, g, g, 255)
            elif color_type == 2:
                rgba = (line[i], line[i + 1], line[i + 2], 255)
            elif color_type == 3:
                index = line[i]
                r, g, b = palette[index] if palette and index < len(palette) else (0, 0, 0)
                a = trns[index] if trns and index < len(trns) else 255
                rgba = (r, g, b, a)
            elif color_type == 4:
                g, a = line[i], line[i + 1]
                rgba = (g, g, g, a)
            else:
                rgba = (line[i], line[i + 1], line[i + 2], line[i + 3])
            pixels.append(rgba)
    return width, height, pixels


def resize_nearest(width: int, height: int, pixels: list, cap: int):
    """Downscale to at most cap x cap, preserving the aspect ratio."""
    longest = max(width, height)
    if longest <= cap or longest == 0:
        return width, height, pixels
    ratio = cap / longest
    new_w = max(1, int(width * ratio))
    new_h = max(1, int(height * ratio))
    out = []
    for y in range(new_h):
        sy = min(height - 1, int(y / ratio))
        for x in range(new_w):
            sx = min(width - 1, int(x / ratio))
            out.append(pixels[sy * width + sx])
    return new_w, new_h, out


def resize_box(width: int, height: int, pixels: list, target_w: int):
    """Area-average downscale to target_w, preserving the aspect ratio.

    Screenshots are dense UI captures; nearest-neighbour at ~13% would alias
    text into noise, so each destination pixel averages its source box.
    """
    if width <= 0 or height <= 0 or target_w <= 0 or width <= target_w:
        return width, height, pixels
    target_h = max(1, height * target_w // width)
    out = []
    for ty in range(target_h):
        y0 = ty * height // target_h
        y1 = max(y0 + 1, (ty + 1) * height // target_h)
        for tx in range(target_w):
            x0 = tx * width // target_w
            x1 = max(x0 + 1, (tx + 1) * width // target_w)
            rs = gs = bs = count = 0
            for yy in range(y0, y1):
                base = yy * width
                for xx in range(x0, x1):
                    r, g, b, a = pixels[base + xx]
                    if a < 32:  # flatten transparency onto white
                        r = g = b = 255
                    rs += r
                    gs += g
                    bs += b
                    count += 1
            out.append((rs // count, gs // count, bs // count, 255))
    return target_w, target_h, out


def rgb565(r: int, g: int, b: int) -> int:
    return ((r * 31 // 255) << 11) | ((g * 63 // 255) << 5) | (b * 31 // 255)


def icon_pixels(net, url: str, cap: int):
    """Download and convert one icon; returns (w, h, [uint16]) or None."""
    if not url:
        return None
    try:
        response = net.HttpClient(timeout=15.0, retries=1,
                                  max_bytes=2 * 1024 * 1024).get(url)
        response.raise_for_status()
        decoded = decode_png(response.body)
    except Exception as exc:  # a broken icon must not abort the catalog sync
        print(f"  ! icon skipped ({exc}): {url}", file=sys.stderr)
        return None
    if decoded is None:
        print(f"  ! icon skipped (unsupported PNG): {url}", file=sys.stderr)
        return None
    width, height, pixels = resize_nearest(*decoded, cap)
    values = []
    for r, g, b, a in pixels:
        if a < 128:  # flatten transparency onto the white card surface
            r, g, b = 255, 255, 255
        values.append(rgb565(r, g, b))
    return width, height, values


def shot_images(net, urls: list[str], width: int, cap: int) -> list[dict]:
    """Download up to `cap` screenshots and shrink them to `width` pixels."""
    images = []
    for url in urls[:cap]:
        try:
            response = net.HttpClient(timeout=20.0, retries=1,
                                      max_bytes=8 * 1024 * 1024).get(url)
            response.raise_for_status()
            decoded = decode_png(response.body)
        except Exception as exc:  # a broken screenshot must not abort the sync
            print(f"  ! screenshot skipped ({exc}): {url}", file=sys.stderr)
            continue
        if decoded is None:
            print(f"  ! screenshot skipped (unsupported PNG): {url}", file=sys.stderr)
            continue
        w, h, pixels = resize_box(*decoded, width)
        images.append({"w": w, "h": h,
                       "pixels": [rgb565(r, g, b) for r, g, b, _ in pixels]})
    return images


# -- normalization ------------------------------------------------------------

def fold_ascii(text: str) -> str:
    """Fold Vietnamese accents to ASCII (legacy helper; the app font covers
    Vietnamese so clean_text keeps the original diacritics)."""
    text = "".join(_CHAR_MAP.get(ch, ch) for ch in text)
    decomposed = unicodedata.normalize("NFKD", text)
    return "".join(ch for ch in decomposed if not unicodedata.combining(ch))


def clean_text(value) -> str:
    """NFC-normalise and collapse whitespace, keeping Vietnamese diacritics."""
    if value is None:
        return ""
    if isinstance(value, list):
        value = ", ".join(str(item) for item in value)
    text = unicodedata.normalize("NFC", str(value))
    return " ".join(text.split())


def screenshot_urls(value) -> list[str]:
    if value is None:
        return []
    if isinstance(value, list):
        items = [str(item) for item in value]
    else:
        items = str(value).splitlines()
    return [item.strip() for item in items if item.strip()]


def normalize(record: dict, label: str) -> dict | None:
    fields = record.get("fields") or {}
    name = clean_text(fields.get(FIELD_NAME))
    if not name:
        return None
    return {
        "id": record.get("id", ""),
        "name": name,
        "summary": clean_text(fields.get(FIELD_SUMMARY)) or DEFAULT_SUMMARY,
        "category": clean_text(fields.get(FIELD_CATEGORY)) or label,
        "version": clean_text(fields.get(FIELD_VERSION)) or DEFAULT_VERSION,
        "download_url": str(fields.get(FIELD_DOWNLOAD) or "").strip(),
        "icon_url": str(fields.get(FIELD_ICON) or "").strip(),
        "screenshots": screenshot_urls(fields.get(FIELD_SCREENSHOTS)),
        "created_time": record.get("createdTime", ""),
    }


def normalize_all(records: list[dict], label: str) -> list[dict]:
    seen = set()
    apps = []
    for record in records:
        app = normalize(record, label)
        if app is None:
            continue
        key = app["name"].casefold()
        if key in seen:
            continue
        seen.add(key)
        apps.append(app)
    return sorted(apps, key=lambda app: app["name"].lower())


# -- output -------------------------------------------------------------------

def c_string(text: str) -> str:
    out = ['"']
    for ch in text:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        elif ch == "\r":
            out.append("\\r")
        elif ch == "\t":
            out.append("\\t")
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def render_icon(values: list[int], per_line: int = 12) -> list[str]:
    lines = []
    for i in range(0, len(values), per_line):
        lines.append("    " + ", ".join(f"0x{value:04x}" for value in values[i:i + per_line]) + ",")
    return lines


def render_c(apps: list[dict]) -> str:
    lines = [
        "/* Generated by tools/airtable_sync.py from Airtable. Do not edit by hand.",
        " *",
        " * Every value is returned from code, never from a pointer table in data:",
        " * a .qen has no load-time relocation, so an absolute pointer stored in",
        " * .rodata would be wrong once the module is mapped at an arbitrary base.",
        " * PC-relative loads from code are the only PIC-safe form. */",
        '#include "store_data.h"',
        "",
    ]
    for index, app in enumerate(apps):
        icon = app.get("icon")
        if not icon:
            continue
        lines.append(f"/* {app['name']} - {icon['w']}x{icon['h']} RGB565 */")
        lines.append(f"static const uint16_t g_icon_{index}[] = {{")
        lines.extend(render_icon(icon["pixels"]))
        lines.append("};")
        lines.append("")
    for index, app in enumerate(apps):
        for number, shot in enumerate(app.get("shot_images") or []):
            lines.append(f"/* {app['name']} screenshot {number} - "
                         f"{shot['w']}x{shot['h']} RGB565 */")
            lines.append(f"static const uint16_t g_shot_{index}_{number}[] = {{")
            lines.extend(render_icon(shot["pixels"]))
            lines.append("};")
            lines.append("")
    lines.extend([
        "int store_app_count(void)",
        "{",
        f"    return {len(apps)};",
        "}",
        "",
    ])

    def switch(fn: str, field: str, ret: str = "const char *", default: str = '""') -> None:
        lines.append(f"{ret} {fn}(int index)")
        lines.append("{")
        lines.append("    switch(index) {")
        for index, app in enumerate(apps):
            lines.append(f"    case {index}: return {c_string(app.get(field, ''))};")
        lines.append(f"    default: return {default};")
        lines.append("    }")
        lines.append("}")
        lines.append("")

    switch("store_app_id", "id")
    switch("store_app_name", "name")
    switch("store_app_summary", "summary")
    switch("store_app_category", "category")
    switch("store_app_version", "version")
    switch("store_app_download_url", "download_url")

    lines.extend([
        "int store_app_screenshot_count(int index)",
        "{",
        "    switch(index) {",
    ])
    for index, app in enumerate(apps):
        lines.append(f"    case {index}: return {len(app['screenshots'])};")
    lines.extend([
        "    default: return 0;",
        "    }",
        "}",
        "",
        "const uint16_t *store_app_icon(int index, int *width, int *height)",
        "{",
        "    if(width) *width = 0;",
        "    if(height) *height = 0;",
        "    switch(index) {",
    ])
    for index, app in enumerate(apps):
        icon = app.get("icon")
        if not icon:
            continue
        lines.extend([
            f"    case {index}:",
            f"        if(width) *width = {icon['w']};",
            f"        if(height) *height = {icon['h']};",
            f"        return g_icon_{index};",
        ])
    lines.extend([
        "    default: return 0;",
        "    }",
        "}",
        "",
        "const uint16_t *store_app_shot(int index, int shot, int *width, int *height)",
        "{",
        "    if(width) *width = 0;",
        "    if(height) *height = 0;",
    ])
    for index, app in enumerate(apps):
        for number, shot in enumerate(app.get("shot_images") or []):
            lines.extend([
                f"    if(index == {index} && shot == {number}) {{",
                f"        if(width) *width = {shot['w']};",
                f"        if(height) *height = {shot['h']};",
                f"        return g_shot_{index}_{number};",
                "    }",
            ])
    lines.extend([
        "    return 0;",
        "}",
        "",
    ])
    return "\n".join(lines)


def public_app(app: dict) -> dict:
    return {key: value for key, value in app.items()
            if key not in ("icon", "shot_images")}


def save_catalog(apps: list[dict], base: str, tables: list[tuple[str, str]],
                 cache: Path, c_source: Path, write_c: bool) -> None:
    cache.parent.mkdir(parents=True, exist_ok=True)
    payload = {
        "synced_at": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "source": {"base": base, "tables": [{"id": t, "label": l} for t, l in tables]},
        "apps": [public_app(app) for app in apps],
    }
    cache.write_text(json.dumps(payload, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    if write_c:
        c_source.parent.mkdir(parents=True, exist_ok=True)
        c_source.write_text(render_c(apps), encoding="utf-8")


def load_cache(cache: Path) -> list[dict]:
    if not cache.is_file():
        raise ValueError(f"catalog cache not found: {cache}; run `pull` first")
    return json.loads(cache.read_text(encoding="utf-8")).get("apps", [])


# -- commands -----------------------------------------------------------------

def collect_apps(args, net=None) -> list[dict]:
    base, _, token = load_credentials(args.connect)
    tables = selected_tables(args)
    if net is None:
        net = load_net(resolve_sdk(args.sdk))
    apps: list[dict] = []
    seen = set()
    for table_id, label in tables:
        print(f"fetching {table_id} ({label})...")
        for app in normalize_all(fetch_records(net, base, table_id, token), label):
            key = app["name"].casefold()
            if key in seen:
                continue
            seen.add(key)
            apps.append(app)
    apps.sort(key=lambda app: app["name"].lower())
    return apps


def command_pull(args) -> int:
    base, _, _ = load_credentials(args.connect)
    tables = selected_tables(args)
    net = load_net(resolve_sdk(args.sdk))
    apps = collect_apps(args, net)
    if not args.no_icons:
        for app in apps:
            icon = icon_pixels(net, app["icon_url"], args.icon_cap)
            if icon is not None:
                width, height, pixels = icon
                app["icon"] = {"w": width, "h": height, "pixels": pixels}
    if not args.no_screenshots:
        for app in apps:
            if app["screenshots"]:
                app["shot_images"] = shot_images(net, app["screenshots"],
                                                 args.shot_width, args.shot_max)
    save_catalog(apps, base, tables, args.cache, args.c_source, write_c=not args.no_c)
    print(f"{len(apps)} app(s) synced from Airtable into {args.cache}")
    if not args.no_c:
        print(f"generated {args.c_source}")
    for app in apps:
        icon = "icon" if app.get("icon") else "no-icon"
        shots = len(app.get("shot_images") or [])
        print(f"  - {app['name']} [{app['category']}] {icon} "
              f"{len(app['screenshots'])} screenshot(s), {shots} embedded")
    return 0


def command_list(args) -> int:
    if args.offline:
        apps = load_cache(args.cache)
    else:
        apps = collect_apps(args)
    for app in apps:
        print(f"{app['name']}\t{app['version']}\t{app['category']}\t"
              f"{len(app.get('screenshots', []))}\t{app['download_url']}")
    return 0


def command_download(args) -> int:
    apps = load_cache(args.cache) if args.offline else collect_apps(args)
    wanted = args.name.casefold()
    match = next((app for app in apps if app["name"].casefold() == wanted), None)
    if match is None:
        print(f"app not found: {args.name}", file=sys.stderr)
        return 2
    if not match["download_url"]:
        print(f"{match['name']} has no URL_Downloads field", file=sys.stderr)
        return 2
    net = load_net(resolve_sdk(args.sdk))
    response = net.HttpClient(timeout=30.0, retries=2).get(match["download_url"])
    response.raise_for_status()
    filename = Path(urllib.parse.urlsplit(match["download_url"]).path).name
    if not filename:
        filename = match["name"].replace(" ", "-") + ".qeapp"
    out_dir = Path(args.out).expanduser()
    out_dir.mkdir(parents=True, exist_ok=True)
    target = out_dir / filename
    target.write_bytes(response.body)
    print(f"{len(response.body)} bytes -> {target}")
    return 0


def add_table_option(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--table", action="append", default=None, metavar="ID[:LABEL]",
                        help="Airtable table id, optionally labelled (repeatable; "
                             "default: the table in connect.txt)")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--connect", type=Path, default=None,
                        help="connect.txt with API/TOKEN (default: project connect.txt)")
    parser.add_argument("--sdk", default=None,
                        help="path to the VQEAF SDK dir (or sdk/cli/qeaf.py)")
    parser.add_argument("--cache", type=Path, default=DEFAULT_CACHE,
                        help="JSON cache written by pull")
    sub = parser.add_subparsers(dest="command")

    pull = sub.add_parser("pull", help="fetch Airtable and regenerate src/store_data.c")
    add_table_option(pull)
    pull.add_argument("--c-source", type=Path, default=DEFAULT_C_SOURCE)
    pull.add_argument("--no-c", action="store_true", help="only write the JSON cache")
    pull.add_argument("--no-icons", action="store_true", help="skip icon downloads")
    pull.add_argument("--icon-cap", type=int, default=ICON_CAP,
                      help=f"maximum icon edge in pixels (default {ICON_CAP})")
    pull.add_argument("--no-screenshots", action="store_true",
                      help="skip screenshot downloads")
    pull.add_argument("--shot-width", type=int, default=SHOT_WIDTH,
                      help=f"screenshot thumbnail width (default {SHOT_WIDTH})")
    pull.add_argument("--shot-max", type=int, default=SHOT_MAX,
                      help=f"maximum screenshots embedded per app (default {SHOT_MAX})")

    listing = sub.add_parser("list", help="print the catalog")
    add_table_option(listing)
    listing.add_argument("--offline", action="store_true", help="read the JSON cache")

    download = sub.add_parser("download", help="download one app's .qeapp")
    add_table_option(download)
    download.add_argument("name")
    download.add_argument("--out", default="downloads")
    download.add_argument("--offline", action="store_true", help="resolve the app from the JSON cache")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.command is None:
        args.command = "pull"
        args.table = None
        args.c_source = DEFAULT_C_SOURCE
        args.no_c = False
        args.no_icons = False
        args.icon_cap = ICON_CAP
        args.no_screenshots = False
        args.shot_width = SHOT_WIDTH
        args.shot_max = SHOT_MAX
    try:
        if args.command == "pull":
            return command_pull(args)
        if args.command == "list":
            return command_list(args)
        if args.command == "download":
            return command_download(args)
    except (ValueError, OSError) as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    except Exception as exc:  # SDK net errors carry useful messages
        print(f"ERROR: {exc}", file=sys.stderr)
        return 1
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
