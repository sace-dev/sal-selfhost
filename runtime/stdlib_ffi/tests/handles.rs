//! `HandleTable<T>`: never-reused handles, clean stale / double close, thread safety, and the
//! stable error-code table.

use sal_stdlib_ffi::handles::{
    ERR_CRYPTO, ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, ERR_LIMIT, ERR_NOT_FOUND, ERR_OK, ERR_PERMISSION,
    ERR_POLICY, ERR_SQL, ERR_TIMEOUT, ERROR_CODES, HandleTable, error_name,
};

mod common;

use sal_stdlib_ffi::{sal_std_version, stdlib_jit_symbols};

use std::collections::BTreeSet;

use std::sync::Arc;

use std::thread;

include!("handles_parts/p1.inc.rs");
include!("handles_parts/p2.inc.rs");
