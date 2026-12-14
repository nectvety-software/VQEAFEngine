//! Raw DEFLATE (RFC 1951) decoder.
//!
//! The `.vqea` builder stores most entries deflated, so inspecting or
//! extracting a Python-built bundle requires an inflater. This decoder is
//! bounded: the caller supplies the maximum output and a stream that expands
//! past it is rejected instead of exhausting memory.

use std::fmt;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum InflateError {
    Truncated,
    InvalidBlockType(u32),
    StoredLengthMismatch,
    OverSubscribed,
    InvalidCode,
    InvalidLength(u16),
    InvalidDistance(u16),
    DistanceTooFar,
    OutputTooLarge { limit: usize },
    RepeatWithoutPrevious,
    BadCodeLength(u16),
}

impl fmt::Display for InflateError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            InflateError::Truncated => f.write_str("deflate stream truncated"),
            InflateError::InvalidBlockType(t) => write!(f, "invalid deflate block type {t}"),
            InflateError::StoredLengthMismatch => {
                f.write_str("stored block LEN/NLEN mismatch")
            }
            InflateError::OverSubscribed => f.write_str("over-subscribed Huffman code"),
            InflateError::InvalidCode => f.write_str("invalid Huffman code"),
            InflateError::InvalidLength(sym) => write!(f, "invalid length symbol {sym}"),
            InflateError::InvalidDistance(sym) => {
                write!(f, "invalid distance symbol {sym}")
            }
            InflateError::DistanceTooFar => f.write_str("distance reaches before output"),
            InflateError::OutputTooLarge { limit } => {
                write!(f, "inflated output exceeds {limit} bytes")
            }
            InflateError::RepeatWithoutPrevious => {
                f.write_str("code-length repeat without a previous length")
            }
            InflateError::BadCodeLength(sym) => write!(f, "invalid code-length symbol {sym}"),
        }
    }
}

impl std::error::Error for InflateError {}

const MAX_BITS: usize = 15;

const LENGTH_BASE: [u16; 29] = [
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115,
    131, 163, 195, 227, 258,
];
const LENGTH_EXTRA: [u8; 29] = [
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0,
];
const DIST_BASE: [u16; 30] = [
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025,
    1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577,
];
const DIST_EXTRA: [u8; 30] = [
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12,
    12, 13, 13,
];

struct BitReader<'a> {
    data: &'a [u8],
    pos: usize,
    bitbuf: u32,
    bitcnt: u32,
}

impl<'a> BitReader<'a> {
    fn new(data: &'a [u8]) -> Self {
        BitReader {
            data,
            pos: 0,
            bitbuf: 0,
            bitcnt: 0,
        }
    }

    fn need(&mut self, n: u32) -> Result<(), InflateError> {
        while self.bitcnt < n {
            if self.pos >= self.data.len() {
                return Err(InflateError::Truncated);
            }
            self.bitbuf |= (self.data[self.pos] as u32) << self.bitcnt;
            self.pos += 1;
            self.bitcnt += 8;
        }
        Ok(())
    }

    fn bits(&mut self, n: u32) -> Result<u32, InflateError> {
        if n == 0 {
            return Ok(0);
        }
        self.need(n)?;
        let mask = if n == 32 { u32::MAX } else { (1u32 << n) - 1 };
        let value = self.bitbuf & mask;
        self.bitbuf >>= n;
        self.bitcnt -= n;
        Ok(value)
    }

    fn bit(&mut self) -> Result<u32, InflateError> {
        self.bits(1)
    }

    fn align_byte(&mut self) {
        let drop = self.bitcnt % 8;
        self.bitbuf >>= drop;
        self.bitcnt -= drop;
    }
}

struct Huffman {
    count: [u16; MAX_BITS + 1],
    symbol: Vec<u16>,
}

impl Huffman {
    fn new(lengths: &[u8]) -> Result<Self, InflateError> {
        let mut count = [0u16; MAX_BITS + 1];
        for &len in lengths {
            if len as usize > MAX_BITS {
                return Err(InflateError::OverSubscribed);
            }
            count[len as usize] += 1;
        }
        // Allow incomplete trees: a single distance code is a valid,
        // incomplete tree and appears in real streams. Only reject
        // over-subscription.
        let mut left: i32 = 1;
        for len in 1..=MAX_BITS {
            left <<= 1;
            left -= count[len] as i32;
            if left < 0 {
                return Err(InflateError::OverSubscribed);
            }
        }
        let mut offsets = [0u16; MAX_BITS + 1];
        for len in 1..MAX_BITS {
            offsets[len + 1] = offsets[len] + count[len];
        }
        let mut symbol = vec![0u16; lengths.len()];
        for (sym, &len) in lengths.iter().enumerate() {
            if len != 0 {
                symbol[offsets[len as usize] as usize] = sym as u16;
                offsets[len as usize] += 1;
            }
        }
        Ok(Huffman { count, symbol })
    }

    fn decode(&self, br: &mut BitReader<'_>) -> Result<u16, InflateError> {
        let mut code: i32 = 0;
        let mut first: i32 = 0;
        let mut index: i32 = 0;
        for len in 1..=MAX_BITS {
            code |= br.bit()? as i32;
            let count = self.count[len] as i32;
            if code - first < count {
                return Ok(self.symbol[(index + (code - first)) as usize]);
            }
            index += count;
            first = (first + count) << 1;
            code <<= 1;
        }
        Err(InflateError::InvalidCode)
    }
}

fn fixed_trees() -> Result<(Huffman, Huffman), InflateError> {
    let mut lit = [0u8; 288];
    for (sym, len) in lit.iter_mut().enumerate() {
        *len = match sym {
            0..=143 => 8,
            144..=255 => 9,
            256..=279 => 7,
            _ => 8,
        };
    }
    let dist = [5u8; 32];
    Ok((Huffman::new(&lit)?, Huffman::new(&dist)?))
}

fn dynamic_trees(br: &mut BitReader<'_>) -> Result<(Huffman, Huffman), InflateError> {
    let hlit = br.bits(5)? as usize + 257;
    let hdist = br.bits(5)? as usize + 1;
    let hclen = br.bits(4)? as usize + 4;
    const ORDER: [usize; 19] = [
        16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15,
    ];
    let mut cl_lengths = [0u8; 19];
    for &idx in ORDER.iter().take(hclen) {
        cl_lengths[idx] = br.bits(3)? as u8;
    }
    let cl_tree = Huffman::new(&cl_lengths)?;
    let total = hlit + hdist;
    let mut lengths: Vec<u8> = Vec::with_capacity(total);
    while lengths.len() < total {
        match cl_tree.decode(br)? {
            sym @ 0..=15 => lengths.push(sym as u8),
            16 => {
                let prev = *lengths.last().ok_or(InflateError::RepeatWithoutPrevious)?;
                let repeat = 3 + br.bits(2)? as usize;
                lengths.extend(std::iter::repeat(prev).take(repeat));
            }
            17 => {
                let repeat = 3 + br.bits(3)? as usize;
                lengths.extend(std::iter::repeat(0).take(repeat));
            }
            18 => {
                let repeat = 11 + br.bits(7)? as usize;
                lengths.extend(std::iter::repeat(0).take(repeat));
            }
            other => return Err(InflateError::BadCodeLength(other)),
        }
    }
    if lengths.len() != total {
        return Err(InflateError::InvalidCode);
    }
    let lit = Huffman::new(&lengths[..hlit])?;
    let dist = Huffman::new(&lengths[hlit..])?;
    Ok((lit, dist))
}

/// Inflate a raw DEFLATE stream. `max_output` is a hard ceiling in bytes;
/// pass the expected uncompressed size from the ZIP central directory.
pub fn inflate(data: &[u8], max_output: usize) -> Result<Vec<u8>, InflateError> {
    let limit = if max_output == 0 {
        data.len().saturating_mul(1032).max(1 << 20)
    } else {
        max_output
    };
    let mut br = BitReader::new(data);
    let mut out: Vec<u8> = Vec::new();
    loop {
        let final_block = br.bit()?;
        let kind = br.bits(2)?;
        match kind {
            0 => {
                br.align_byte();
                let len = br.bits(16)? as usize;
                let nlen = br.bits(16)? as usize;
                if len != !nlen & 0xFFFF {
                    return Err(InflateError::StoredLengthMismatch);
                }
                if out.len() + len > limit {
                    return Err(InflateError::OutputTooLarge { limit });
                }
                for _ in 0..len {
                    out.push(br.bits(8)? as u8);
                }
            }
            1 | 2 => {
                let (lit, dist) = if kind == 1 {
                    fixed_trees()?
                } else {
                    dynamic_trees(&mut br)?
                };
                loop {
                    let sym = lit.decode(&mut br)?;
                    match sym {
                        0..=255 => {
                            if out.len() + 1 > limit {
                                return Err(InflateError::OutputTooLarge { limit });
                            }
                            out.push(sym as u8);
                        }
                        256 => break,
                        257..=285 => {
                            let idx = (sym - 257) as usize;
                            let length =
                                LENGTH_BASE[idx] as usize + br.bits(LENGTH_EXTRA[idx] as u32)? as usize;
                            let dsym = dist.decode(&mut br)?;
                            if dsym >= 30 {
                                return Err(InflateError::InvalidDistance(dsym));
                            }
                            let d = DIST_BASE[dsym as usize] as usize
                                + br.bits(DIST_EXTRA[dsym as usize] as u32)? as usize;
                            if d > out.len() {
                                return Err(InflateError::DistanceTooFar);
                            }
                            if out.len() + length > limit {
                                return Err(InflateError::OutputTooLarge { limit });
                            }
                            let start = out.len() - d;
                            for i in 0..length {
                                let byte = out[start + i];
                                out.push(byte);
                            }
                        }
                        other => return Err(InflateError::InvalidLength(other)),
                    }
                }
            }
            other => return Err(InflateError::InvalidBlockType(other)),
        }
        if final_block == 1 {
            break;
        }
    }
    Ok(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stored_block() {
        // BFINAL=1, BTYPE=00, padding, LEN=5, NLEN=~5, "hello"
        let data = [0x01, 0x05, 0x00, 0xFA, 0xFF, b'h', b'e', b'l', b'l', b'o'];
        assert_eq!(inflate(&data, 0).unwrap(), b"hello");
    }

    #[test]
    fn fixed_huffman_empty() {
        // BFINAL=1, BTYPE=01, end-of-block (7 zero bits), padding
        let data = [0x03, 0x00];
        assert_eq!(inflate(&data, 0).unwrap(), b"");
    }

    #[test]
    fn rejects_over_limit() {
        let data = [0x01, 0x05, 0x00, 0xFA, 0xFF, b'h', b'e', b'l', b'l', b'o'];
        assert!(matches!(
            inflate(&data, 4),
            Err(InflateError::OutputTooLarge { .. })
        ));
    }
}
