"""Publisher signing for `.qeapp` packages: real keys, not a shared secret.

The package HMAC is a *development* profile: one key is compiled into the SDK
and the runtime, so anybody with the SDK can produce a package that looks
"properly signed". It detects accidental corruption and casual edits, and it
cannot say **who** built an app.

This module adds a second, independent signature with an Ed25519 **publisher
key**:

  * the private key stays on the developer's machine, in one file;
  * the package carries `PUBLISHER.SIG` (scheme, public key, signature);
  * the signature covers every entry except `SIGNATURE` and `PUBLISHER.SIG`
    itself, so a flipped manifest byte breaks it;
  * a host tool can mark a publisher key as trusted, and then a package from
    that key is shown as trusted.

Ed25519 is implemented here in pure Python on purpose. The SDK runs from source
and from a frozen host that has a hand-maintained module list; a new third-party
import is exactly the kind of thing that breaks only in the installed IDE. The
implementation is checked against the RFC 8032 test vector in `test_sdk.py`.

On-device reality: LinuxViolet's `qeaf-install` calls `qeaf-verify`, a pure-C
verifier that checks the mandatory HMAC-SHA256 `SIGNATURE` and, when present,
the Ed25519 `PUBLISHER.SIG` before extracting anything. A `.vqea` run directly
only checks that `SIGNATURE` is 64 hex characters and that the payload SHA-256
matches. The SDK's `preview_package`/trust list remains the host-side gate for
`--require-trusted` and `trust` management; the device verifies cryptographic
validity and records the publisher fingerprint, but does not ship a trust list
by default (see `/opt/state/qeaf/trusted_publishers`).
"""

from __future__ import annotations

import hashlib
import hmac
import json
import os
from pathlib import Path
import time

PUBLISHER_ENTRY = "PUBLISHER.SIG"
PUBLISHER_SCHEME = "ed25519"
PUBLISHER_HEADER = b"VQEAF-PUBLISHER-V1\0"
SIGNATURE_ENTRY = "SIGNATURE"
KEY_FORMAT = 1

# ---------------------------------------------------------------- Ed25519 ---
# Twisted Edwards curve -x^2 + y^2 = 1 + d*x^2*y^2 over 2^255-19.
_P = 2 ** 255 - 19
_Q = 2 ** 252 + 27742317777372353535851937790883648493
_D = -121665 * pow(121666, _P - 2, _P) % _P
_I = pow(2, (_P - 1) // 4, _P)


def _inv(value: int) -> int:
    return pow(value, _P - 2, _P)


def _x_recover(y: int) -> int:
    xx = (y * y - 1) * _inv(_D * y * y + 1) % _P
    x = pow(xx, (_P + 3) // 8, _P)
    if (x * x - xx) % _P:
        x = x * _I % _P
    return _P - x if x % 2 else x


def _point_add(first, second):
    """Affine addition on -x^2 + y^2 = 1 + d*x^2*y^2.

    Affine, not extended coordinates: the extended variant was faster but this
    module shipped a doubling formula that silently returned -2P, and the RFC
    8032 test vector caught it. Two modular inversions per step cost about a
    hundred milliseconds for a whole scalar multiplication -- signing a package
    once is not a hot path, correctness is.
    """
    x1, y1 = first
    x2, y2 = second
    k = _D * x1 * x2 * y1 * y2 % _P
    x3 = (x1 * y2 + x2 * y1) * _inv(1 + k) % _P
    y3 = (y1 * y2 + x1 * x2) * _inv(1 - k) % _P
    return (x3, y3)


_BY = 4 * _inv(5) % _P
_BX = _x_recover(_BY)
_BASE = (_BX, _BY)
_IDENTITY = (0, 1)


def _scalar_mult(scalar: int, point=_BASE):
    result = _IDENTITY
    addend = point
    while scalar > 0:
        if scalar & 1:
            result = _point_add(result, addend)
        addend = _point_add(addend, addend)
        scalar >>= 1
    return result


def _encode_point(point) -> bytes:
    x, y = point
    return (y | ((x & 1) << 255)).to_bytes(32, "little")


def _decode_point(data: bytes):
    if len(data) != 32:
        raise ValueError("an Ed25519 point is 32 bytes")
    value = int.from_bytes(data, "little")
    y = value & ((1 << 255) - 1)
    sign = value >> 255
    if y >= _P:
        raise ValueError("point is not canonical")
    x = _x_recover(y)
    if (x & 1) != sign:
        x = _P - x
    return (x, y)


def public_key_from_secret(secret: bytes) -> bytes:
    if len(secret) != 32:
        raise ValueError("an Ed25519 secret key is 32 bytes")
    digest = hashlib.sha512(secret).digest()
    scalar = int.from_bytes(digest[:32], "little")
    scalar &= (1 << 254) - 8
    scalar |= 1 << 254
    return _encode_point(_scalar_mult(scalar))


def sign(secret: bytes, message: bytes) -> bytes:
    """RFC 8032 Ed25519 signature (64 bytes) over `message`."""
    digest = hashlib.sha512(secret).digest()
    scalar = int.from_bytes(digest[:32], "little")
    scalar &= (1 << 254) - 8
    scalar |= 1 << 254
    public = _encode_point(_scalar_mult(scalar))
    nonce = int.from_bytes(hashlib.sha512(digest[32:] + message).digest(), "little") % _Q
    r_point = _encode_point(_scalar_mult(nonce))
    challenge = int.from_bytes(
        hashlib.sha512(r_point + public + message).digest(), "little"
    ) % _Q
    s = (nonce + challenge * scalar) % _Q
    return r_point + s.to_bytes(32, "little")


def verify(public: bytes, message: bytes, signature: bytes) -> bool:
    """True when `signature` is a valid Ed25519 signature by `public`."""
    try:
        if len(public) != 32 or len(signature) != 64:
            return False
        r_point = _decode_point(signature[:32])
        a_point = _decode_point(public)
    except ValueError:
        return False
    s = int.from_bytes(signature[32:], "little")
    if s >= _Q:
        return False
    challenge = int.from_bytes(
        hashlib.sha512(signature[:32] + public + message).digest(), "little"
    ) % _Q
    # [S]B must equal R + [h]A. Comparing R + [h]A against R (the obvious
    # mistake) rejects every valid signature, including the RFC vector.
    expected = _point_add(r_point, _scalar_mult(challenge, a_point))
    return hmac.compare_digest(_encode_point(expected),
                               _encode_point(_scalar_mult(s)))


# ------------------------------------------------------------- keys/store ---

def fingerprint(public: bytes) -> str:
    """Stable identity of a publisher key: full SHA-256 of the public key."""
    return hashlib.sha256(public).hexdigest()


def key_id(public: bytes) -> str:
    """Short, human-facing id (first 16 hex digits of the fingerprint)."""
    return fingerprint(public)[:16]


class PublisherKey:
    """A private key file: seed plus the public identity derived from it."""

    def __init__(self, secret: bytes, name: str = ""):
        if len(secret) != 32:
            raise ValueError("publisher secret must be 32 bytes")
        self.secret = secret
        self.public = public_key_from_secret(secret)
        self.name = name

    @property
    def key_id(self) -> str:
        return key_id(self.public)

    @property
    def fingerprint(self) -> str:
        return fingerprint(self.public)

    def sign(self, message: bytes) -> bytes:
        return sign(self.secret, message)

    def to_json(self) -> dict:
        return {
            "format_version": KEY_FORMAT,
            "type": "qeaf-publisher-private-key",
            "scheme": PUBLISHER_SCHEME,
            "key_id": self.key_id,
            "name": self.name,
            "secret": self.secret.hex(),
            "public_key": self.public.hex(),
        }

    def public_json(self) -> dict:
        return {
            "format_version": KEY_FORMAT,
            "type": "qeaf-publisher-public-key",
            "scheme": PUBLISHER_SCHEME,
            "key_id": self.key_id,
            "fingerprint": self.fingerprint,
            "name": self.name,
            "public_key": self.public.hex(),
        }

    def write(self, path: Path | str, name: str = "") -> Path:
        """Write the private key, owner-only where the OS honours it."""
        target = Path(path)
        target.parent.mkdir(parents=True, exist_ok=True)
        if name:
            self.name = name
        target.write_text(json.dumps(self.to_json(), indent=2) + "\n", encoding="utf-8")
        try:
            os.chmod(target, 0o600)
        except OSError:
            pass  # Windows ACLs are not POSIX modes; do not fail the write
        return target


def generate_key(name: str = "") -> PublisherKey:
    return PublisherKey(os.urandom(32), name=name)


def read_key(path: Path | str) -> PublisherKey:
    """Load a private key file and check that it still derives its own public key."""
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    if data.get("type") != "qeaf-publisher-private-key":
        raise ValueError("not a publisher private key: %s" % path)
    if data.get("scheme") not in (None, PUBLISHER_SCHEME):
        raise ValueError("unsupported publisher key scheme: %r" % data.get("scheme"))
    try:
        secret = bytes.fromhex(data["secret"])
    except (KeyError, TypeError, ValueError) as exc:
        raise ValueError("publisher key file is damaged: %s" % exc) from exc
    key = PublisherKey(secret, name=str(data.get("name", "")))
    if data.get("public_key") and data["public_key"].lower() != key.public.hex():
        raise ValueError("publisher key file does not match its own public key")
    return key


def read_public_key(path: Path | str) -> tuple[bytes, str]:
    """Load a public key file (or the private file). Returns (public, name)."""
    data = json.loads(Path(path).read_text(encoding="utf-8"))
    kind = data.get("type")
    if kind == "qeaf-publisher-private-key":
        return read_key(path).public, str(data.get("name", ""))
    if kind != "qeaf-publisher-public-key":
        raise ValueError("not a publisher key file: %s" % path)
    try:
        public = bytes.fromhex(data["public_key"])
    except (KeyError, TypeError, ValueError) as exc:
        raise ValueError("publisher public key file is damaged: %s" % exc) from exc
    if data.get("key_id") and data["key_id"] != key_id(public):
        raise ValueError("publisher public key file has a mismatched key id")
    return public, str(data.get("name", ""))


def default_store_path() -> Path:
    """Where trusted publisher keys live for the current user."""
    override = os.environ.get("VQEAF_PUBLISHER_STORE", "").strip()
    if override:
        return Path(override).expanduser()
    base = os.environ.get("APPDATA")
    root = Path(base) / "VQEAFEngine" if base else Path.home() / ".config" / "vqeafengine"
    return root / "trusted_publishers.json"


class TrustStore:
    """The set of publisher keys this machine chooses to trust."""

    def __init__(self, path: Path | str | None = None):
        self.path = Path(path) if path is not None else default_store_path()

    def load(self) -> dict[str, dict]:
        try:
            data = json.loads(self.path.read_text(encoding="utf-8"))
        except FileNotFoundError:
            return {}
        except (OSError, ValueError):
            return {}
        publishers = data.get("publishers")
        if not isinstance(publishers, dict):
            return {}
        return {str(key): value for key, value in publishers.items()
                if isinstance(value, dict)}

    def save(self, publishers: dict[str, dict]) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        payload = {"format_version": KEY_FORMAT,
                   "publishers": dict(sorted(publishers.items()))}
        temporary = self.path.with_suffix(self.path.suffix + ".tmp")
        temporary.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
        os.replace(temporary, self.path)

    def add(self, public: bytes, name: str = "") -> dict:
        if len(public) != 32:
            raise ValueError("publisher public key must be 32 bytes")
        publishers = self.load()
        record = {
            "name": name or key_id(public),
            "public_key": public.hex(),
            "key_id": key_id(public),
            "added": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        }
        publishers[fingerprint(public)] = record
        self.save(publishers)
        return record

    def remove(self, fingerprint_or_id: str) -> bool:
        wanted = fingerprint_or_id.strip().lower()
        publishers = self.load()
        keep = {key: record for key, record in publishers.items()
                if key != wanted and str(record.get("key_id", "")) != wanted}
        if len(keep) == len(publishers):
            return False
        self.save(keep)
        return True

    def trusted(self) -> dict[str, str]:
        """Fingerprint -> display name, for packages to be checked against."""
        return {key: str(record.get("name") or record.get("key_id") or "")
                for key, record in self.load().items()}


# --------------------------------------------------------------- packages ---

def publisher_message(entries) -> bytes:
    """Canonical bytes a publisher signature covers.

    Same framing as the HMAC (name, NUL, little-endian length, bytes, in name
    order) but under its own header, so a signature can never be replayed as an
    HMAC or vice versa.
    """
    import struct

    digest = hashlib.sha256(PUBLISHER_HEADER)
    for name, data in sorted(entries, key=lambda item: item[0]):
        if name in (SIGNATURE_ENTRY, PUBLISHER_ENTRY):
            continue
        digest.update(name.encode("utf-8"))
        digest.update(b"\0")
        digest.update(struct.pack("<I", len(data)))
        digest.update(data)
    return digest.digest()


def make_publisher_entry(entries, key: PublisherKey) -> bytes:
    """Build the `PUBLISHER.SIG` entry that signs `entries`."""
    signature = key.sign(publisher_message(entries))
    return json.dumps({
        "scheme": PUBLISHER_SCHEME,
        "key_id": key.key_id,
        "fingerprint": key.fingerprint,
        "name": key.name,
        "public_key": key.public.hex(),
        "signature": signature.hex(),
    }, indent=2, sort_keys=True).encode("utf-8")


def read_publisher_entry(data: bytes) -> dict:
    """Parse and structurally check `PUBLISHER.SIG`. Raises ValueError."""
    try:
        record = json.loads(data.decode("utf-8"))
    except (UnicodeDecodeError, ValueError) as exc:
        raise ValueError("PUBLISHER.SIG is not valid JSON: %s" % exc) from exc
    if not isinstance(record, dict):
        raise ValueError("PUBLISHER.SIG root must be an object")
    if record.get("scheme") != PUBLISHER_SCHEME:
        raise ValueError("unsupported publisher signature scheme")
    try:
        public = bytes.fromhex(record["public_key"])
        signature = bytes.fromhex(record["signature"])
    except (KeyError, TypeError, ValueError) as exc:
        raise ValueError("PUBLISHER.SIG is missing a key or signature") from exc
    if len(public) != 32 or len(signature) != 64:
        raise ValueError("PUBLISHER.SIG has a wrong key or signature length")
    if record.get("fingerprint") and record["fingerprint"] != fingerprint(public):
        raise ValueError("PUBLISHER.SIG fingerprint does not match its public key")
    return {"public_key": public, "signature": signature,
            "key_id": key_id(public), "fingerprint": fingerprint(public),
            "name": str(record.get("name") or "")}
