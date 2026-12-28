"""In-module sealing for native `.qen` modules (`.vqg --protect`).

The application objects are linked first and a small freestanding decryptor
object (`seal_stub.c`) is linked last. The application's code, `.rodata` and
`.data` initializer spans are encrypted in place with ChaCha20 (a fresh random
key and nonce per build) and authenticated with a keyed SipHash-2-4 tag over the
ciphertext, span geometry and lifecycle target offsets. The exported lifecycle
names are remapped to `qseal_wrap_*` entry points inside the plaintext stub.

The resulting `.qen` is 100% standard QEN1 (`flags == 0`, valid FNV-1a payload
hash, standard imports and lifecycle export names, `< code_size` offsets), so
`nova-package`, `qen_loader.c` (device), `qeaf-run` (bare-metal) and `qen.py`
load it unchanged. On device the ciphertext stays on flash in both `.vqg` and
`/opt/apps/<id>/...`; it is decrypted only into RAM on the first lifecycle call.

Security model (honest scope): defeats static disassemblers/decompilers and
`strings`/signature scans of `.vqg` and installed `.qen` files, plus naive binary
patching of app code (SipHash tag check + loader FNV-1a). The XOR-split key
shares live in `qseal_cfg` inside `.data` and plaintext is materialised in RAM
once unlocked, so a determined attacker who reverse-engineers the stub or dumps
process memory can still recover plaintext. It raises reverse-engineering cost
substantially; it is not unbreakable DRM.
"""
from pathlib import Path
import secrets
import struct
import subprocess

CFG_SIZE = 240
CFG_STRUCT = struct.Struct("<22Q32s32s")
assert CFG_STRUCT.size == CFG_SIZE

QSEAL_MAGIC = 0x515345414C303031
QSEAL_ABSENT = 0xFFFFFFFFFFFFFFFF
CODE_RX_PROT = 5  # PROT_READ | PROT_EXEC
RWX_PROT = 7      # PROT_READ | PROT_WRITE | PROT_EXEC

LIFECYCLE_NAMES = ("create", "start", "pause", "resume", "stop", "destroy",
                   "on_input", "on_tick")


def _rotl32(x, n):
    return ((x << n) | (x >> (32 - n))) & 0xFFFFFFFF


def _chacha_block_words(key_words, counter, nonce_words):
    state = [0x61707865, 0x3320646E, 0x79622D32, 0x6B206574,
             *key_words, counter & 0xFFFFFFFF, *nonce_words]
    x = list(state)
    for _ in range(10):
        def qr(a, b, c, d):
            x[a] = (x[a] + x[b]) & 0xFFFFFFFF
            x[d] = _rotl32(x[d] ^ x[a], 16)
            x[c] = (x[c] + x[d]) & 0xFFFFFFFF
            x[b] = _rotl32(x[b] ^ x[c], 12)
            x[a] = (x[a] + x[b]) & 0xFFFFFFFF
            x[d] = _rotl32(x[d] ^ x[a], 8)
            x[c] = (x[c] + x[d]) & 0xFFFFFFFF
            x[b] = _rotl32(x[b] ^ x[c], 7)
        qr(0, 4, 8, 12); qr(1, 5, 9, 13); qr(2, 6, 10, 14); qr(3, 7, 11, 15)
        qr(0, 5, 10, 15); qr(1, 6, 11, 12); qr(2, 7, 8, 13); qr(3, 4, 9, 14)
    return [(x[i] + state[i]) & 0xFFFFFFFF for i in range(16)]


def chacha20_xor(key, nonce, data, counter=0):
    """RFC 8439 ChaCha20 (32-byte key, 12-byte nonce, 32-bit block counter)."""
    if len(key) != 32 or len(nonce) != 12:
        raise ValueError("ChaCha20 requires a 32-byte key and a 12-byte nonce")
    key_words = struct.unpack("<8I", key)
    nonce_words = struct.unpack("<3I", nonce)
    out = bytearray(len(data))
    for pos in range(0, len(data), 64):
        stream = struct.pack("<16I", *_chacha_block_words(key_words, counter, nonce_words))
        counter = (counter + 1) & 0xFFFFFFFF
        chunk = data[pos:pos + 64]
        block = struct.unpack("<%dI" % ((len(chunk) + 3) // 4), chunk + b"\0" * (-len(chunk) % 4))
        mixed = struct.pack("<%dI" % len(block),
                            *(a ^ b for a, b in zip(block, struct.unpack("<16I", stream))))
        out[pos:pos + len(chunk)] = mixed[:len(chunk)]
    return bytes(out)


def _rotl64(x, n):
    return ((x << n) | (x >> (64 - n))) & 0xFFFFFFFFFFFFFFFF


def _siphash_rounds(v, count):
    for _ in range(count):
        v[0] = (v[0] + v[1]) & 0xFFFFFFFFFFFFFFFF
        v[1] = _rotl64(v[1], 13) ^ v[0]
        v[0] = _rotl64(v[0], 32)
        v[2] = (v[2] + v[3]) & 0xFFFFFFFFFFFFFFFF
        v[3] = _rotl64(v[3], 16) ^ v[2]
        v[0] = (v[0] + v[3]) & 0xFFFFFFFFFFFFFFFF
        v[3] = _rotl64(v[3], 21) ^ v[0]
        v[2] = (v[2] + v[1]) & 0xFFFFFFFFFFFFFFFF
        v[1] = _rotl64(v[1], 17) ^ v[2]
        v[2] = _rotl64(v[2], 32)


def siphash24(k0, k1, data):
    """SipHash-2-4 returning the 64-bit tag as an integer (little-endian lanes)."""
    v = [0x736F6D6570736575 ^ k0, 0x646F72616E646F6D ^ k1,
         0x6C7967656E657261 ^ k0, 0x7465646279746573 ^ k1]
    pos = 0
    n = len(data)
    while pos + 8 <= n:
        m = int.from_bytes(data[pos:pos + 8], "little")
        v[3] ^= m
        _siphash_rounds(v, 2)
        v[0] ^= m
        pos += 8
    last = (n & 0xFF) << 56
    for i in range(n - pos):
        last |= data[pos + i] << (8 * i)
    v[3] ^= last
    _siphash_rounds(v, 2)
    v[0] ^= last
    v[2] ^= 0xFF
    _siphash_rounds(v, 4)
    return v[0] ^ v[1] ^ v[2] ^ v[3]


def self_test_vectors():
    """Verify pure-Python ChaCha20 and SipHash-2-4 against official vectors."""
    # SipHash-2-4 reference vectors (key 00..0f): empty message and 15-byte message.
    key = bytes(range(16))
    k0 = int.from_bytes(key[:8], "little")
    k1 = int.from_bytes(key[8:], "little")
    if siphash24(k0, k1, b"") != 0x726FDB47DD0E0E31:
        raise AssertionError("SipHash-2-4 empty-message vector mismatch")
    if siphash24(k0, k1, bytes(range(15))) != 0xA129CA6149BE45E5:
        raise AssertionError("SipHash-2-4 15-byte vector mismatch")
    # RFC 8439 2.3.2 block test vector (counter=1, key 00..1f, nonce 000000090000004a00000000).
    ckey = bytes(range(32))
    nonce = bytes.fromhex("000000090000004a00000000")
    enc = chacha20_xor(ckey, nonce, b"\0" * 64, counter=1)
    expected_first = bytes.fromhex("10f1e7e4d13b5915500fdd1fa32071c4")
    if enc[:16] != expected_first:
        raise AssertionError("ChaCha20 RFC 8439 vector mismatch")
    # Round-trip check on a non-block-multiple length.
    sample = b"qseal round trip" * 11 + b"!"
    if chacha20_xor(ckey, nonce, chacha20_xor(ckey, nonce, sample, 3), 3) != sample:
        raise AssertionError("ChaCha20 round-trip failed")


def stub_compile_command(zig, arch, source, obj):
    """Compile flags for the freestanding decryptor stub (kept string-free)."""
    if arch not in ("arm64", "x86_64"):
        raise ValueError("unsupported sealing architecture: %s" % arch)
    target = "aarch64-linux-musl" if arch == "arm64" else "x86_64-linux-gnu"
    cmd = [zig, "cc", "-target", target, "-fPIC", "-ffreestanding",
           "-fno-builtin", "-fno-stack-protector", "-fno-jump-tables",
           "-fno-unwind-tables", "-fno-asynchronous-unwind-tables",
           "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
           "-c", str(source), "-o", str(obj)]
    if arch == "arm64":
        cmd.insert(4, "-mstrict-align")
    return cmd


def compile_stub_object(zig, arch, work_dir):
    source = Path(__file__).resolve().with_name("seal_stub.c")
    obj = work_dir / "seal_stub.o"
    proc = subprocess.run(stub_compile_command(zig, arch, source, obj),
                          capture_output=True, text=True,
                          encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        raise ValueError("seal stub compile failed:\n%s" % (proc.stderr or proc.stdout))
    return obj


def _tweaked_nonce(nonce, domain):
    tweak = bytes(((domain >> (8 * i)) & 0xFF) for i in range(4))
    return bytes(a ^ b for a, b in zip(nonce[:4], tweak)) + nonce[4:]


def seal_objects(qen, qenlink, zig, arch, abi_version, app_objects, work_dir):
    """Link app objects + stub, encrypt app code/rodata/data, build sealed .qen."""
    self_test_vectors()
    app_objects = list(app_objects)
    if not app_objects:
        raise ValueError("cannot seal a module without application objects")
    app_count = len(app_objects)
    stub_obj = compile_stub_object(zig, arch, work_dir)
    linked = qenlink.link_objects(app_objects + [stub_obj], arch)
    code = bytearray(linked["code"])
    rodata = bytearray(linked["rodata"])
    data = bytearray(linked["data"])
    if not code:
        raise ValueError("sealed module has no code section")

    sym_info = linked["symbol_info"]
    sections = linked["sections"]
    if "qseal_cfg" not in sym_info:
        raise ValueError("seal stub symbol qseal_cfg missing after link")
    cfg_off_img, cfg_size, cfg_cat = sym_info["qseal_cfg"]
    if cfg_cat != "data" or cfg_size != CFG_SIZE:
        raise ValueError("qseal_cfg layout mismatch: cat=%s size=%s" % (cfg_cat, cfg_size))
    for wname in ("qseal_wrap_" + n for n in LIFECYCLE_NAMES):
        if wname not in sym_info or sym_info[wname][2] != "code":
            raise ValueError("seal stub wrapper missing after link: %s" % wname)

    # Span 0: all application code sections (contiguous prefix of `code`).
    app_code = [(s, sz) for (oi, cat, s, sz) in sections if oi < app_count and cat == "code"]
    if not app_code:
        raise ValueError("sealed module has no application code sections")
    c_start = min(s for s, _sz in app_code)
    c_end = max(s + sz for s, sz in app_code)
    stub_code = [s for (oi, cat, s, _sz) in sections if oi >= app_count and cat == "code"]
    if stub_code and min(stub_code) < c_end:
        raise ValueError("internal layout error: stub code overlaps app code span")
    span0_off = c_start
    span0_len = c_end - c_start

    # Span 1: application rodata sections only (stub rodata stays plaintext).
    code_size = len(code)
    app_ro = [(s, sz) for (oi, cat, s, sz) in sections if oi < app_count and cat == "rodata"]
    if app_ro:
        r_start = min(s for s, _sz in app_ro)
        r_end = max(s + sz for s, sz in app_ro)
        stub_ro = [s for (oi, cat, s, _sz) in sections if oi >= app_count and cat == "rodata"]
        if stub_ro and min(stub_ro) < r_end:
            raise ValueError("internal layout error: stub rodata overlaps app rodata span")
        span1_off = r_start
        span1_len = r_end - r_start
    else:
        span1_off = code_size
        span1_len = 0

    # Span 2: application .data bytes preceding qseal_cfg in `data`.
    data_base = code_size + len(rodata)
    cfg_data_off = cfg_off_img - data_base
    if cfg_data_off < 0 or cfg_data_off + CFG_SIZE > len(data):
        raise ValueError("qseal_cfg offset outside data blob")
    app_data = [(s, sz) for (oi, cat, s, sz) in sections if oi < app_count and cat == "data"]
    if app_data and max(s + sz for s, sz in app_data) > cfg_off_img:
        raise ValueError("internal layout error: app .data extends past qseal_cfg")
    span2_off = data_base
    span2_len = cfg_data_off

    key = secrets.token_bytes(32)
    nonce = secrets.token_bytes(12)
    nonce_lo = int.from_bytes(nonce[:8], "little")
    nonce_hi = int.from_bytes(nonce[8:], "little")

    orig_exports = dict(linked["exports"])
    fn_offsets = {name: orig_exports.get(name, QSEAL_ABSENT) for name in LIFECYCLE_NAMES}
    vals = [span0_off, span0_len, span1_off, span1_len, span2_off, span2_len,
            nonce_lo, nonce_hi] + [fn_offsets[n] for n in LIFECYCLE_NAMES]

    ct0 = chacha20_xor(key, _tweaked_nonce(nonce, 1),
                       bytes(code[span0_off:span0_off + span0_len]))
    ct1 = chacha20_xor(key, _tweaked_nonce(nonce, 2),
                       bytes(rodata[span1_off - code_size:span1_off - code_size + span1_len])) if span1_len else b""
    ct2 = chacha20_xor(key, _tweaked_nonce(nonce, 3),
                       bytes(data[:span2_len])) if span2_len else b""

    tag = siphash24(int.from_bytes(key[:8], "little"), int.from_bytes(key[8:16], "little"),
                    struct.pack("<16Q", *vals) + ct0 + ct1 + ct2)

    code[span0_off:span0_off + span0_len] = ct0
    if span1_len:
        r0 = span1_off - code_size
        rodata[r0:r0 + span1_len] = ct1
    if span2_len:
        data[:span2_len] = ct2

    self_wrap_off = sym_info["qseal_wrap_create"][0]
    code_rx_size = (code_size // 4096) * 4096
    mprotect_len = (code_size + 4095) & ~4095
    share_a = secrets.token_bytes(32)
    share_b = bytes(a ^ b for a, b in zip(share_a, key))

    cfg_bytes = CFG_STRUCT.pack(
        QSEAL_MAGIC, 0, span0_off, span0_len, span1_off, span1_len,
        span2_off, span2_len, self_wrap_off, code_rx_size, mprotect_len, tag,
        nonce_lo, nonce_hi,
        fn_offsets["create"], fn_offsets["start"], fn_offsets["pause"],
        fn_offsets["resume"], fn_offsets["stop"], fn_offsets["destroy"],
        fn_offsets["on_input"], fn_offsets["on_tick"],
        share_a, share_b,
    )
    data[cfg_data_off:cfg_data_off + CFG_SIZE] = cfg_bytes

    remapped = [(name, sym_info["qseal_wrap_" + name][0]) for name, _off in linked["exports"]]
    module = qen.build_module(bytes(code), bytes(rodata), bytes(data),
                              linked["bss_size"], remapped, arch=arch,
                              min_api=abi_version, abi_version=abi_version,
                              entry_offset=self_wrap_off)
    errors = qen.validate_module(module, arch)
    if errors:
        raise ValueError("\n".join(errors))
    return module
