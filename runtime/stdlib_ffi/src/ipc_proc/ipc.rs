//! `stdlib::ipc`: Unix-domain stream sockets behind the linear SAL records `UnixListener` and
//! `UnixStream` (safe `ERR_IO` / `ERR_INVALID_HANDLE` stubs on non-Unix platforms).

/// Largest single `unixRead` request; bigger `max_bytes` values are clamped to it.
pub const IPC_MAX_READ: i64 = 16 * 1024 * 1024;

#[cfg(unix)]
mod imp {
    use super::IPC_MAX_READ;
    use crate::ffi_helpers::{self, deadline_after, poll_accept, put_bytes, read_name};
    use crate::handles::{ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_OK, HandleTable};
    use crate::rt_bridge::read_sal_bytes;
    use std::io::{self, ErrorKind, Read, Write};
    use std::net::Shutdown;
    use std::os::unix::fs::{FileTypeExt, MetadataExt};
    use std::os::unix::net::{UnixListener, UnixStream};
    use std::path::PathBuf;
    use std::sync::Arc;
    use std::time::Duration;

    include!("ipc_parts/p1.inc.rs");
    include!("ipc_parts/p2.inc.rs");
}

#[cfg(not(unix))]
mod imp {
    use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO};

    pub(super) fn unix_bind(_path: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_IO }
    }
    pub(super) fn unix_accept(_listener: i64, _timeout_ms: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_INVALID_HANDLE }
    }
    pub(super) fn unix_listener_close(_listener: i64) -> i32 {
        ERR_INVALID_HANDLE
    }
    pub(super) fn unix_connect(_path: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_IO }
    }
    pub(super) fn unix_set_timeout(_stream: i64, _read_ms: i64, _write_ms: i64) -> i32 {
        ERR_INVALID_HANDLE
    }
    pub(super) fn unix_read(_stream: i64, _max_bytes: i64, out: Option<&mut i64>) -> i32 {
        if out.is_none() { ERR_INVALID_ARG } else { ERR_INVALID_HANDLE }
    }
    pub(super) fn unix_write(_stream: i64, _data: i64, out_written: Option<&mut i64>) -> i32 {
        if out_written.is_none() { ERR_INVALID_ARG } else { ERR_INVALID_HANDLE }
    }
    pub(super) fn unix_shutdown_write(_stream: i64) -> i32 {
        ERR_INVALID_HANDLE
    }
    pub(super) fn unix_stream_close(_stream: i64) -> i32 {
        ERR_INVALID_HANDLE
    }
    pub(super) fn open_count() -> i64 {
        0
    }
}

/// Binds a Unix-domain listener at the SAL `String` `path`, which must not exist yet.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_bind(path: i64, out: Option<&mut i64>) -> i32 {
    imp::unix_bind(path, out)
}
/// Accepts one connection, waiting at most `timeout_ms` (`<= 0`: until one arrives).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_accept(listener: i64, timeout_ms: i64, out: Option<&mut i64>) -> i32 {
    imp::unix_accept(listener, timeout_ms, out)
}
/// Closes a listener; its socket file disappears once no `accept` is still using it.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_listener_close(listener: i64) -> i32 {
    imp::unix_listener_close(listener)
}
/// Connects to the listener at the SAL `String` `path`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_connect(path: i64, out: Option<&mut i64>) -> i32 {
    imp::unix_connect(path, out)
}
/// Sets the read and write timeouts of a stream (`<= 0`: block forever).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_set_timeout(stream: i64, read_ms: i64, write_ms: i64) -> i32 {
    imp::unix_set_timeout(stream, read_ms, write_ms)
}
/// Reads at most `max_bytes` into a fresh SAL `Bytes` (empty at end of stream).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_read(stream: i64, max_bytes: i64, out: Option<&mut i64>) -> i32 {
    imp::unix_read(stream, max_bytes, out)
}
/// Writes every byte of the SAL `Bytes` `data`, storing the written count in `out_written`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_write(stream: i64, data: i64, out_written: Option<&mut i64>) -> i32 {
    imp::unix_write(stream, data, out_written)
}
/// Half-closes a stream (`Shutdown::Write`): the peer reads end of stream, replies still flow.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_shutdown_write(stream: i64) -> i32 {
    imp::unix_shutdown_write(stream)
}
/// Closes a stream, shutting down both directions first to wake blocked readers.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_stream_close(stream: i64) -> i32 {
    imp::unix_stream_close(stream)
}
/// Live `UnixListener` plus `UnixStream` handles (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_open_count() -> i64 {
    imp::open_count()
}
