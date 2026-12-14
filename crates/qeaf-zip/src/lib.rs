//! ZIP support for QEAF packages.
//!
//! `.qeapp` and `.vqea` are ZIP containers. The device reader accepts stored
//! and deflated entries, while the Python builders write deterministic stored
//! entries (`.qeapp`) or mostly deflated entries (`.vqea`). This crate provides:
//!
//! - a bounds-checked reader that rejects zip-slip names and zip bombs;
//! - a raw DEFLATE decoder so Python-built archives can be inspected;
//! - a deterministic stored writer that matches the Python `.qeapp` layout.

pub mod crc32;
pub mod inflate;
pub mod zip;
