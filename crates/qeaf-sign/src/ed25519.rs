//! SHA-512 and Ed25519 signature verification (RFC 8032).
//!
//! The format needs exactly one operation from Ed25519: check that a 64-byte
//! signature over the 32-byte `archive_sha256` was made by the publisher key the
//! manifest names. The arithmetic is the portable reference construction used by
//! TweetNaCl — sixteen 16-bit limbs held in `i64` — so it builds without an
//! external crate on every target, and the scalar check rejects a non-canonical
//! `S` the way RFC 8032 §5.1.7 asks.
//!
//! Signing is not here on purpose: publishers sign with the SDK
//! (`sdk/qeapp/publisher.py`), verifiers only need to check.

pub const PUBLIC_KEY_SIZE: usize = 32;
pub const SIGNATURE_SIZE: usize = 64;
const NONCE_LEN: usize = 32;

// ---------------------------------------------------------------- field GF(2^255-19)

type Gf = [i64; 16];

const GF0: Gf = [0; 16];
const GF1: Gf = [1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
const D: Gf = [
    0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070, 0xe898, 0x7779, 0x4079, 0x8cc7,
    0xfe73, 0x2b6f, 0x6cee, 0x5203,
];
const D2: Gf = [
    0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0, 0xd130, 0xeef3, 0x80f2, 0x198e,
    0xfce7, 0x56df, 0xd9dc, 0x2406,
];
const X: Gf = [
    0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c, 0xdc5c, 0xfdd6, 0xe231, 0xc0a4,
    0x53fe, 0xcd6e, 0x36d3, 0x2169,
];
const Y: Gf = [
    0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
    0x6666, 0x6666, 0x6666, 0x6666,
];
const I: Gf = [
    0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43, 0xd7a7, 0x3dfb, 0x0099, 0x2b4d,
    0xdf0b, 0x4fc1, 0x2480, 0x2b83,
];

fn car25519(o: &mut Gf) {
    for i in 0..16 {
        o[i] += 1 << 16;
        let c = o[i] >> 16;
        o[if i < 15 { i + 1 } else { 0 }] += c - 1 + 37 * (c - 1) * ((i == 15) as i64);
        o[i] -= c << 16;
    }
}

fn sel25519(p: &mut Gf, q: &mut Gf, b: i64) {
    let c = !(b - 1);
    for i in 0..16 {
        let t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

fn pack25519(n: &Gf) -> [u8; 32] {
    let mut o = [0u8; 32];
    let mut m = GF0;
    let mut t = *n;
    car25519(&mut t);
    car25519(&mut t);
    car25519(&mut t);
    for _ in 0..2 {
        m[0] = t[0] - 0xffed;
        for i in 1..15 {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        let b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        sel25519(&mut t, &mut m, 1 - b);
    }
    for i in 0..16 {
        o[2 * i] = (t[i] & 0xff) as u8;
        o[2 * i + 1] = (t[i] >> 8) as u8;
    }
    o
}

fn neq25519(a: &Gf, b: &Gf) -> bool {
    pack25519(a) != pack25519(b)
}

fn par25519(a: &Gf) -> u8 {
    pack25519(a)[0] & 1
}

fn unpack25519(n: &[u8; 32]) -> Gf {
    let mut o = GF0;
    for i in 0..16 {
        o[i] = n[2 * i] as i64 + ((n[2 * i + 1] as i64) << 8);
    }
    o[15] &= 0x7fff;
    o
}

fn a_gf(a: &Gf, b: &Gf) -> Gf {
    let mut o = GF0;
    for i in 0..16 {
        o[i] = a[i] + b[i];
    }
    o
}

fn z_gf(a: &Gf, b: &Gf) -> Gf {
    let mut o = GF0;
    for i in 0..16 {
        o[i] = a[i] - b[i];
    }
    o
}

fn neg_gf(a: &Gf) -> Gf {
    z_gf(&GF0, a)
}

fn m_gf(a: &Gf, b: &Gf) -> Gf {
    let mut t = [0i64; 31];
    for i in 0..16 {
        for j in 0..16 {
            t[i + j] += a[i] * b[j];
        }
    }
    for i in 0..15 {
        t[i] += 38 * t[i + 16];
    }
    let mut o = GF0;
    o.copy_from_slice(&t[..16]);
    car25519(&mut o);
    car25519(&mut o);
    o
}

fn s_gf(a: &Gf) -> Gf {
    m_gf(a, a)
}

fn inv25519(i: &Gf) -> Gf {
    let mut c = *i;
    for a in (0..=253).rev() {
        c = s_gf(&c);
        if a != 2 && a != 4 {
            c = m_gf(&c, i);
        }
    }
    c
}

fn pow2523(i: &Gf) -> Gf {
    let mut c = *i;
    for a in (0..=250).rev() {
        c = s_gf(&c);
        if a != 1 {
            c = m_gf(&c, i);
        }
    }
    c
}

// ---------------------------------------------------------------- curve points

type Point = [Gf; 4];

fn point_add(p: &Point, q: &Point) -> Point {
    let a = m_gf(&z_gf(&p[1], &p[0]), &z_gf(&q[1], &q[0]));
    let b = m_gf(&a_gf(&p[0], &p[1]), &a_gf(&q[0], &q[1]));
    let c = m_gf(&m_gf(&p[3], &q[3]), &D2);
    let d = a_gf(&m_gf(&p[2], &q[2]), &m_gf(&p[2], &q[2]));
    let e = z_gf(&b, &a);
    let f = z_gf(&d, &c);
    let g = a_gf(&d, &c);
    let h = a_gf(&b, &a);
    [m_gf(&e, &f), m_gf(&h, &g), m_gf(&g, &f), m_gf(&e, &h)]
}

fn cswap(p: &mut Point, q: &mut Point, b: i64) {
    for i in 0..4 {
        sel25519(&mut p[i], &mut q[i], b);
    }
}

fn pack(p: &Point) -> [u8; 32] {
    let zi = inv25519(&p[2]);
    let tx = m_gf(&p[0], &zi);
    let ty = m_gf(&p[1], &zi);
    let mut r = pack25519(&ty);
    r[31] ^= par25519(&tx) << 7;
    r
}

fn scalarmult(q: &Point, s: &[u8; 32]) -> Point {
    let mut p: Point = [GF0, GF1, GF1, GF0];
    let mut q = *q;
    for i in (0..256).rev() {
        let b = ((s[i / 8] >> (i & 7)) & 1) as i64;
        cswap(&mut p, &mut q, b);
        q = point_add(&q, &p);
        p = point_add(&p, &p);
        cswap(&mut p, &mut q, b);
    }
    p
}

fn scalarbase(s: &[u8; 32]) -> Point {
    let q: Point = [X, Y, GF1, m_gf(&X, &Y)];
    scalarmult(&q, s)
}

fn unpackneg(p: &[u8; 32]) -> Option<Point> {
    let mut r: Point = [GF0, GF0, GF1, GF0];
    r[1] = unpack25519(p);

    let base = s_gf(&r[1]);
    let num = z_gf(&base, &r[2]);
    let den = a_gf(&r[2], &m_gf(&base, &D));

    let den2 = s_gf(&den);
    let den4 = s_gf(&den2);
    let den6 = m_gf(&den4, &den2);
    let mut t = m_gf(&den6, &num);
    t = m_gf(&t, &den);

    t = pow2523(&t);
    t = m_gf(&t, &num);
    t = m_gf(&t, &den);
    t = m_gf(&t, &den);
    r[0] = m_gf(&t, &den);

    let mut chk = m_gf(&s_gf(&r[0]), &den);
    if neq25519(&chk, &num) {
        r[0] = m_gf(&r[0], &I);
    }

    chk = m_gf(&s_gf(&r[0]), &den);
    if neq25519(&chk, &num) {
        return None;
    }

    if par25519(&r[0]) == (p[31] >> 7) {
        r[0] = neg_gf(&r[0]);
    }

    r[3] = m_gf(&r[0], &r[1]);
    Some(r)
}

// ---------------------------------------------------------------- scalar mod L

const L: [i64; 32] = [
    0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10,
];

fn mod_l(x: &mut [i64; 64]) -> [u8; 32] {
    let mut r = [0u8; 32];
    for i in (32..64).rev() {
        let mut carry = 0i64;
        let mut j = i - 32;
        while j < i - 12 {
            x[j] += carry - 16 * x[i] * L[j - (i - 32)];
            carry = (x[j] + 128) >> 8;
            x[j] -= carry << 8;
            j += 1;
        }
        x[j] += carry;
        x[i] = 0;
    }
    let mut carry = 0i64;
    for j in 0..32 {
        x[j] += carry - (x[31] >> 4) * L[j];
        carry = x[j] >> 8;
        x[j] &= 255;
    }
    for j in 0..32 {
        x[j] -= carry * L[j];
    }
    for i in 0..32 {
        x[i + 1] += x[i] >> 8;
        r[i] = (x[i] & 255) as u8;
    }
    r
}

fn reduce(digest: &mut [u8; 64]) {
    let mut x = [0i64; 64];
    for i in 0..64 {
        x[i] = digest[i] as i64;
    }
    let reduced = mod_l(&mut x);
    digest[..32].copy_from_slice(&reduced);
    digest[32..].fill(0);
}

/// True when the 32-byte little-endian scalar is below the group order L.
fn scalar_is_canonical(s: &[u8; 32]) -> bool {
    for i in (0..32).rev() {
        if s[i] < L[i] as u8 {
            return true;
        }
        if s[i] > L[i] as u8 {
            return false;
        }
    }
    false
}

// ---------------------------------------------------------------- SHA-512

const K512: [u64; 80] = [
    0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc,
    0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118,
    0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2,
    0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694,
    0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0x0fc19dc68b8cd5b5, 0x240ca1cc77ac9c65,
    0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
    0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4,
    0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x06ca6351e003826f, 0x142929670a0e6e70,
    0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df,
    0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
    0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30,
    0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
    0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8,
    0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3,
    0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
    0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b,
    0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178,
    0x06f067aa72176fba, 0x0a637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
    0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c,
    0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817,
];

const H512: [u64; 8] = [
    0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
    0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179,
];

fn sha512_compress(state: &mut [u64; 8], block: &[u8]) {
    let mut w = [0u64; 80];
    for i in 0..16 {
        let mut v = [0u8; 8];
        v.copy_from_slice(&block[i * 8..i * 8 + 8]);
        w[i] = u64::from_be_bytes(v);
    }
    for i in 16..80 {
        let s0 = w[i - 15].rotate_right(1) ^ w[i - 15].rotate_right(8) ^ (w[i - 15] >> 7);
        let s1 = w[i - 2].rotate_right(19) ^ w[i - 2].rotate_right(61) ^ (w[i - 2] >> 6);
        w[i] = w[i - 16]
            .wrapping_add(s0)
            .wrapping_add(w[i - 7])
            .wrapping_add(s1);
    }

    let mut a = state[0];
    let mut b = state[1];
    let mut c = state[2];
    let mut d = state[3];
    let mut e = state[4];
    let mut f = state[5];
    let mut g = state[6];
    let mut h = state[7];

    for i in 0..80 {
        let s1 = e.rotate_right(14) ^ e.rotate_right(18) ^ e.rotate_right(41);
        let ch = (e & f) ^ (!e & g);
        let t1 = h
            .wrapping_add(s1)
            .wrapping_add(ch)
            .wrapping_add(K512[i])
            .wrapping_add(w[i]);
        let s0 = a.rotate_right(28) ^ a.rotate_right(34) ^ a.rotate_right(39);
        let maj = (a & b) ^ (a & c) ^ (b & c);
        let t2 = s0.wrapping_add(maj);
        h = g;
        g = f;
        f = e;
        e = d.wrapping_add(t1);
        d = c;
        c = b;
        b = a;
        a = t1.wrapping_add(t2);
    }

    state[0] = state[0].wrapping_add(a);
    state[1] = state[1].wrapping_add(b);
    state[2] = state[2].wrapping_add(c);
    state[3] = state[3].wrapping_add(d);
    state[4] = state[4].wrapping_add(e);
    state[5] = state[5].wrapping_add(f);
    state[6] = state[6].wrapping_add(g);
    state[7] = state[7].wrapping_add(h);
}

pub fn sha512(data: &[u8]) -> [u8; 64] {
    let mut state = H512;
    let mut chunks = data.chunks_exact(128);
    for block in &mut chunks {
        sha512_compress(&mut state, block);
    }
    let rest = chunks.remainder();
    let mut tail = [0u8; 256];
    tail[..rest.len()].copy_from_slice(rest);
    tail[rest.len()] = 0x80;
    let padded = if rest.len() < 112 { 128 } else { 256 };
    let bits = (data.len() as u128) * 8;
    tail[padded - 16..padded].copy_from_slice(&bits.to_be_bytes());
    for block in tail[..padded].chunks_exact(128) {
        sha512_compress(&mut state, block);
    }

    let mut out = [0u8; 64];
    for (i, word) in state.iter().enumerate() {
        out[i * 8..i * 8 + 8].copy_from_slice(&word.to_be_bytes());
    }
    out
}

// ---------------------------------------------------------------- verify

/// Check an Ed25519 signature over `message` (RFC 8032 §5.1.7).
///
/// Returns `false` for a malformed key encoding, a non-canonical `S`, or any
/// signature that does not verify — callers only need "is this good".
pub fn verify(public_key: &[u8; PUBLIC_KEY_SIZE], message: &[u8],
              signature: &[u8; SIGNATURE_SIZE]) -> bool {
    let mut s_bytes = [0u8; 32];
    s_bytes.copy_from_slice(&signature[32..]);
    if !scalar_is_canonical(&s_bytes) {
        return false;
    }
    let q = match unpackneg(public_key) {
        Some(q) => q,
        None => return false,
    };

    let mut hashed = Vec::with_capacity(SIGNATURE_SIZE + message.len());
    hashed.extend_from_slice(&signature[..NONCE_LEN]);
    hashed.extend_from_slice(public_key);
    hashed.extend_from_slice(message);
    let mut digest = sha512(&hashed);
    reduce(&mut digest);
    let mut h = [0u8; 32];
    h.copy_from_slice(&digest[..32]);

    let point = point_add(&scalarmult(&q, &h), &scalarbase(&s_bytes));
    pack(&point) == signature[..32]
}

#[cfg(test)]
mod tests {
    use super::*;

    fn hex_bytes(text: &str) -> Vec<u8> {
        let clean: String = text.chars().filter(|c| !c.is_whitespace()).collect();
        (0..clean.len())
            .step_by(2)
            .map(|i| u8::from_str_radix(&clean[i..i + 2], 16).unwrap())
            .collect()
    }

    #[test]
    fn sha512_rfc6234_vectors() {
        assert_eq!(
            crate::hex_lower(&sha512(b"")),
            "cf83e1357eefb8bdf1542850d66d8007d620e4050b5715dc83f4a921d36ce9ce\
             47d0d13c5d85f2b0ff8318d2877eec2f63b931bd47417a81a538327af927da3e"
        );
        assert_eq!(
            crate::hex_lower(&sha512(b"abc")),
            "ddaf35a193617abacc417349ae20413112e6fa4e89a97ea20a9eeee64b55d39a\
             2192992a274fc1a836ba3c23a3feebbd454d4423643ce80e2a9ac94fa54ca49f"
        );
        // Long input so the 256-byte padding branch runs.
        let long = vec![b'a'; 200];
        assert_eq!(crate::hex_lower(&sha512(&long)).len(), 128);
    }

    #[test]
    fn rfc8032_test_1_empty_message() {
        let public = hex_bytes("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        let signature = hex_bytes(
            "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155\
             5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b",
        );
        let public: [u8; 32] = public.try_into().unwrap();
        let signature: [u8; 64] = signature.try_into().unwrap();
        assert!(verify(&public, b"", &signature));
        assert!(!verify(&public, b"x", &signature));
    }

    #[test]
    fn rfc8032_test_2_one_byte_message() {
        let public = hex_bytes("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
        let signature = hex_bytes(
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da\
             085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
        );
        let public: [u8; 32] = public.try_into().unwrap();
        let signature: [u8; 64] = signature.try_into().unwrap();
        assert!(verify(&public, &[0x72], &signature));
    }

    #[test]
    fn rfc8032_test_3_two_byte_message() {
        let public = hex_bytes("fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025");
        let signature = hex_bytes(
            "6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac\
             18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a",
        );
        let public: [u8; 32] = public.try_into().unwrap();
        let signature: [u8; 64] = signature.try_into().unwrap();
        assert!(verify(&public, &[0xaf, 0x82], &signature));
    }

    #[test]
    fn tampered_signature_and_key_are_rejected() {
        let public_bytes =
            hex_bytes("3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c");
        let public: [u8; 32] = public_bytes.try_into().unwrap();
        let signature_bytes = hex_bytes(
            "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da\
             085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00",
        );
        let signature: [u8; 64] = signature_bytes.try_into().unwrap();
        assert!(verify(&public, &[0x72], &signature));

        let mut flipped = signature;
        flipped[5] ^= 0x01;
        assert!(!verify(&public, &[0x72], &flipped));

        let mut high_s = signature;
        high_s[63] = 0xff;
        assert!(!verify(&public, &[0x72], &high_s));

        assert!(!verify(&[0x01u8; 32], &[0x72], &signature));
    }
}
