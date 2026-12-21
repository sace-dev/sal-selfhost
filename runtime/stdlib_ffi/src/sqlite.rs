//! Hosted `stdlib::sqlite` FFI exports (SAL 1.1.5 Wave 3C): bundled `SQLite` through `rusqlite`.

pub mod conn;

pub mod exec;

pub mod params;

pub mod result;

pub mod tx;

use crate::JitSymbol;

use crate::handles::{ERR_INVALID_ARG, ERR_IO, ERR_NOT_FOUND, ERR_SQL};

use rusqlite::ffi::ErrorCode;

use std::cell::Cell;

include!("sqlite_parts/p1.inc.rs");
include!("sqlite_parts/p2.inc.rs");
