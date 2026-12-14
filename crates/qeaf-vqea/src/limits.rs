//! Build-time ceilings for `.vqea`.
//!
//! The device numbers describe a bundle loaded into RAM. Desktop tools can lift
//! them for large asset libraries, but the zip-bomb guards are never lifted.

#[derive(Debug, Clone, Copy)]
pub struct Limits {
    /// Applies to the container size and to the total uncompressed entries.
    pub max_bundle: u64,
    pub max_entries: usize,
    pub max_entry: u64,
}

impl Limits {
    pub fn device() -> Self {
        Limits {
            max_bundle: 16 * 1024 * 1024,
            max_entries: 96,
            max_entry: 16 * 1024 * 1024,
        }
    }

    /// Last-resort zip-bomb guards (docs: 4 GiB bundle / 2 GiB entry).
    pub fn hard() -> Self {
        Limits {
            max_bundle: 4 * 1024 * 1024 * 1024,
            max_entries: 1_000_000,
            max_entry: 2 * 1024 * 1024 * 1024,
        }
    }
}

impl Default for Limits {
    fn default() -> Self {
        Limits::device()
    }
}
