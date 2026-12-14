//! QEAF on-disk formats shared by the SDK, the IDE and the packaging tools.
//!
//! M1 covers the two formats that everything else depends on: the native
//! module (`.qen`) and the QEAPP manifest. Packaging and `.vqea` live in later
//! crates; this crate deliberately has no filesystem or process side effects.

pub mod manifest;
pub mod qen;
