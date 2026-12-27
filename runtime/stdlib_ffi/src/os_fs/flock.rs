//! `stdlib::fs` advisory file locks: POSIX `flock(2)` on Unix and `LockFileEx` on Windows,
//! owned by a [`HandleTable`] entry and wrapped in SAL by the linear `must record FileLock`.

use crate::ffi_helpers;
use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT, ERR_OK, HandleTable};
#[cfg(unix)]
use crate::handles::ERR_TIMEOUT;
use std::fs::{File, OpenOptions};
use std::io;
#[cfg(unix)]
use std::os::fd::AsRawFd;
use std::path::Path;

/// Every held lock: the open lock file whose descriptor/handle carries the OS lock.
static LOCKS: HandleTable<File> = HandleTable::new();

/// `flock(file, op)`, retrying on `EINTR`.
#[cfg(unix)]
fn flock_fd(file: &File, op: libc::c_int) -> io::Result<()> {
    loop {
        // SAFETY: `file` owns a live descriptor for the whole call; `flock` only reads its two
        // integer arguments and touches no Rust memory.
        if unsafe { libc::flock(file.as_raw_fd(), op) } == 0 {
            return Ok(());
        }
        let err = io::Error::last_os_error();
        if err.kind() != io::ErrorKind::Interrupted {
            return Err(err);
        }
    }
}

/// Opens (creating if needed, never truncating) the lock file `path`; falls back to read-only.
fn open_lock_file(path: &Path) -> io::Result<File> {
    match OpenOptions::new().read(true).write(true).create(true).truncate(false).open(path) {
        Err(e) if e.kind() == io::ErrorKind::PermissionDenied => File::open(path),
        other => other,
    }
}

// @sace-calls open_lock_file
// @sace-calls flock_fd
// @sace-calls io_status
// @sace-calls insert
/// Locks `path` (shared or exclusive) and returns the lock's handle.
///
/// # Errors
///
/// `ERR_TIMEOUT` when a non-blocking lock is busy, the OS error otherwise, or `ERR_LIMIT`.
pub fn lock_path(path: &Path, exclusive: bool, non_blocking: bool) -> Result<i64, i32> {
    let file = open_lock_file(path).map_err(|e| ffi_helpers::io_status(&e))?;
    #[cfg(unix)]
    {
        let mut op = if exclusive { libc::LOCK_EX } else { libc::LOCK_SH };
        if non_blocking {
            op |= libc::LOCK_NB;
        }
        match flock_fd(&file, op) {
            Ok(()) => {}
            Err(e) if e.kind() == io::ErrorKind::WouldBlock => return Err(ERR_TIMEOUT),
            Err(e) => return Err(ffi_helpers::io_status(&e)),
        }
    }
    #[cfg(windows)]
    super::win_os::lock_file(&file, exclusive, non_blocking)?;
    match LOCKS.insert(file) {
        0 => Err(ERR_LIMIT),
        handle => Ok(handle),
    }
}

// @sace-calls remove
// @sace-calls flock_fd
// @sace-calls io_status
/// Releases lock `h` and closes its file; `h` is dead afterwards even if unlock failed.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE` for an unknown, stale or already released handle; the unlock error.
pub fn unlock_handle(h: i64) -> Result<(), i32> {
    let file = LOCKS.remove(h).ok_or(ERR_INVALID_HANDLE)?;
    #[cfg(unix)]
    let res = flock_fd(&file, libc::LOCK_UN);
    #[cfg(windows)]
    let res = file.unlock();
    res.map_err(|e| ffi_helpers::io_status(&e))
}

// @sace-calls sal_path
// @sace-calls lock_path
/// Locks file `path` and stores the lock handle in `out` (see [`lock_path`]).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_lock(path: i64, exclusive: i64, non_blocking: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Some(path)) = (out, ffi_helpers::sal_path(path)) else { return ERR_INVALID_ARG };
    match lock_path(&path, exclusive != 0, non_blocking != 0) {
        Ok(handle) => {
            *out = handle;
            ERR_OK
        }
        Err(code) => code,
    }
}

// @sace-calls unlock_handle
/// Releases lock `h` (see [`unlock_handle`]).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_unlock(h: i64) -> i32 {
    unlock_handle(h).err().unwrap_or(ERR_OK)
}

// @sace-calls len
/// The number of held locks (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_open_lock_count() -> i64 {
    i64::try_from(LOCKS.len()).unwrap_or(i64::MAX)
}
