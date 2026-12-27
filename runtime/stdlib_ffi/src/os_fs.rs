//! Hosted `stdlib::os` and `stdlib::fs` FFI exports (SAL 1.1.5 Wave 2B; durable `File` / `Dir` /
//! `StagedWrite` primitives: pre-bootstrap Wave 2A).

pub mod durable;
pub mod durable_ffi;
pub mod flock;
pub mod fs;
pub mod fs_handles;
pub mod os;
pub mod staged;
#[cfg(windows)]
pub(crate) mod win_os;
