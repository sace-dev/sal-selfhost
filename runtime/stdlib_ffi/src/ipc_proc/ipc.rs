//! `stdlib::ipc`: Unix-domain stream sockets behind the linear SAL records `UnixListener` and
//! `UnixStream` (safe `ERR_IO` / `ERR_INVALID_HANDLE` stubs on non-Unix platforms).

#[cfg(unix)]
use crate::ffi_helpers::{self, deadline_after, poll_accept, put_bytes, read_name};
#[cfg(unix)]
use crate::handles::{ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_OK, HandleTable};
#[cfg(unix)]
use crate::rt_bridge::read_sal_bytes;
#[cfg(unix)]
use std::io::{self, ErrorKind, Read, Write};
#[cfg(unix)]
use std::net::Shutdown;
#[cfg(unix)]
use std::os::unix::fs::{FileTypeExt, MetadataExt};
#[cfg(unix)]
use std::os::unix::net::{UnixListener, UnixStream};
#[cfg(unix)]
use std::path::PathBuf;
#[cfg(unix)]
use std::sync::Arc;
#[cfg(unix)]
use std::time::Duration;

#[cfg(unix)]
include!("ipc_parts/p1.inc.rs");
#[cfg(unix)]
include!("ipc_parts/p2.inc.rs");

#[cfg(not(unix))]
mod unsupported {
    use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO};

    /// Largest single `unixRead` request; bigger `max_bytes` values are clamped to it.
    pub const IPC_MAX_READ: i64 = 16 * 1024 * 1024;

    /// Unix-domain sockets are unavailable on this platform (`ERR_IO`).
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_bind(_path: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_IO }
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_accept(_listener: i64, _timeout_ms: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_INVALID_HANDLE }
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_listener_close(_listener: i64) -> i32 {
        ERR_INVALID_HANDLE
    }

    /// Unix-domain sockets are unavailable on this platform (`ERR_IO`).
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_connect(_path: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_IO }
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_set_timeout(_stream: i64, _read_ms: i64, _write_ms: i64) -> i32 {
        ERR_INVALID_HANDLE
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_read(_stream: i64, _max_bytes: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_INVALID_HANDLE }
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_write(_stream: i64, _data: i64, out_written: Option<&mut i64>) -> i32 {
        if out_written.is_none() { ERR_INVALID_ARG } else { ERR_INVALID_HANDLE }
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_shutdown_write(_stream: i64) -> i32 {
        ERR_INVALID_HANDLE
    }

    /// Unix-domain sockets are unavailable on this platform.
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_unix_stream_close(_stream: i64) -> i32 {
        ERR_INVALID_HANDLE
    }

    /// Live `UnixListener` plus `UnixStream` handles (always `0` on non-Unix platforms).
    #[unsafe(no_mangle)]
    pub extern "C" fn sal_std_ipc_open_count() -> i64 {
        0
    }
}

#[cfg(not(unix))]
pub use unsupported::*;
