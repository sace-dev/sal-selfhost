#![forbid(unsafe_code)]
//! Shared safe FFI glue across hosted stdlib subsystems: OS error mapping, `rt_bridge`
//! out-parameter delivery, non-empty NUL-free path/name decoding, monotonic deadlines, and
//! bounded exponential back-off polling for non-blocking sockets and child processes.

use crate::handles::{
    ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, ERR_LIMIT, ERR_NOT_FOUND, ERR_OK, ERR_PERMISSION, ERR_TIMEOUT,
    HandleTable,
};

use crate::rt_bridge::{make_sal_bytes, make_sal_secret_bytes, make_sal_str, read_sal_str};

use std::io::{self, ErrorKind};

use std::path::PathBuf;

use std::thread;

use std::time::{Duration, Instant};

use zeroize::Zeroizing;

include!("ffi_helpers_parts/p1.inc.rs");
include!("ffi_helpers_parts/p2.inc.rs");
