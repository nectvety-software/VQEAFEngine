//! `.vqea` advanced distribution bundles.
//!
//! A bundle wraps a signed `.qeapp` payload plus optional fonts, advanced
//! assets and an image library. It is a signed ZIP container defined by
//! `docs/VQEA_FORMAT.md`; this crate ports the Python builder/validator while
//! keeping the signature byte-exact.

pub mod bundle;
pub mod limits;
pub mod sign;

pub use bundle::{
    build_bundle, bundle_entries, extract_bundle, read_bundle, validate_bundle, BuildRequest,
    VqeaError, VqeaInfo,
};
pub use limits::Limits;
pub use sign::{sign_entries, MANIFEST_NAME, SIGNATURE_NAME};
