#![forbid(unsafe_code)]
//! Thread-safe handle tables for hosted stdlib resources (files, sockets, processes, keys).
//!
//! SAL code never sees a Rust object, only an opaque non-zero `i64` handle. Handles start at
//! `1`, increase monotonically and are never reused, so a stale or double close always fails
//! with [`ERR_INVALID_HANDLE`] instead of hitting a newer resource (no ABA). `0` is never a
//! live handle; C-ABI exports use it as "no handle".

use std::collections::BTreeMap;

use std::sync::{Mutex, MutexGuard, PoisonError};

include!("handles_parts/p1.inc.rs");
include!("handles_parts/p2.inc.rs");
include!("handles_parts/p3.inc.rs");
