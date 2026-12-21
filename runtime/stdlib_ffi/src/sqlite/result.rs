//! Materialized `stdlib::sqlite` result sets.

use super::{SQL_KIND_TYPE_MISMATCH, SqlFail};

use crate::ffi_helpers::{put_bytes, put_str};

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_NOT_FOUND, ERR_OK, ERR_SQL, HandleTable};

use rusqlite::types::ValueRef;

include!("result_parts/p1.inc.rs");
include!("result_parts/p2.inc.rs");
