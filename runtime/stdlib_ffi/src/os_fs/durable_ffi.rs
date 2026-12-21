//! C-ABI exports of the durable `stdlib::fs` primitives: `File` / `Dir` handles and positioned
//! I/O ([`super::durable`]), staged replacement and `write_atomic_durable` ([`super::staged`]).
//!
//! The logic lives in those `forbid(unsafe_code)` modules; this file only adds the
//! `#[unsafe(no_mangle)]` export shims. A `Result<_, Int32>` export checks its `out` slot before
//! doing anything, so a null `out` never opens (and leaks) a handle. Sync results are
//! `Achieved` codes: `0` = `Ordered`, `1` = `PowerLoss`, `2` = `Degraded`.

use super::durable::{self, SyncStrength};

use super::staged;

use crate::ffi_helpers::{self, put_bytes, status};

use crate::handles::{ERR_INVALID_ARG, ERR_OK};

use crate::rt_bridge::read_sal_bytes;

use std::path::PathBuf;

include!("durable_ffi_parts/p1.inc.rs");
include!("durable_ffi_parts/p2.inc.rs");
include!("durable_ffi_parts/p3.inc.rs");
