//! Narrow Win32 FFI shims and Windows file-locking helpers for `stdlib::os` and `stdlib::fs`.

use crate::ffi_helpers;
use crate::handles::{ERR_OK, ERR_TIMEOUT};
use std::fs::{File, TryLockError};
use std::io;
use std::os::windows::io::AsRawHandle;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicBool, Ordering};

static CONSOLE_HANDLER_INSTALLED: AtomicBool = AtomicBool::new(false);
static SHUTDOWN_FLAG: OnceLock<&'static AtomicBool> = OnceLock::new();

#[repr(C)]
struct ByHandleFileInformation {
    _dw_file_attributes: u32,
    _ft_creation_time: [u32; 2],
    _ft_last_access_time: [u32; 2],
    _ft_last_write_time: [u32; 2],
    dw_volume_serial_number: u32,
    _n_file_size_high: u32,
    _n_file_size_low: u32,
    _n_number_of_links: u32,
    n_file_index_high: u32,
    n_file_index_low: u32,
}

#[link(name = "kernel32")]
unsafe extern "system" {
    fn SetConsoleCtrlHandler(
        handler_routine: Option<unsafe extern "system" fn(u32) -> i32>,
        add: i32,
    ) -> i32;
    fn GetFileInformationByHandle(
        h_file: *mut std::ffi::c_void,
        lp_file_information: *mut ByHandleFileInformation,
    ) -> i32;
}

unsafe extern "system" fn on_console_ctrl(ctrl_type: u32) -> i32 {
    if matches!(ctrl_type, 0 | 1 | 2 | 6) {
        if let Some(flag) = SHUTDOWN_FLAG.get() {
            flag.store(true, Ordering::Relaxed);
        }
        return 1;
    }
    0
}

/// Installs the Windows console control handler to set `flag` on Ctrl+C / Break / Close / Shutdown.
pub(crate) fn install_shutdown_handler(flag: &'static AtomicBool) -> i32 {
    let _ = SHUTDOWN_FLAG.set(flag);
    if CONSOLE_HANDLER_INSTALLED.swap(true, Ordering::AcqRel) {
        return ERR_OK;
    }
    // SAFETY: `on_console_ctrl` is a static `extern "system"` callback.
    if unsafe { SetConsoleCtrlHandler(Some(on_console_ctrl), 1) } == 0 {
        CONSOLE_HANDLER_INSTALLED.store(false, Ordering::Release);
        return ffi_helpers::io_status(&io::Error::last_os_error());
    }
    ERR_OK
}

/// Stable `(volume_serial, file_index)` identity of an open Windows file or directory handle.
pub(crate) fn file_identity(file: &File) -> io::Result<(u64, u64)> {
    let mut info = ByHandleFileInformation {
        _dw_file_attributes: 0,
        _ft_creation_time: [0, 0],
        _ft_last_access_time: [0, 0],
        _ft_last_write_time: [0, 0],
        dw_volume_serial_number: 0,
        _n_file_size_high: 0,
        _n_file_size_low: 0,
        _n_number_of_links: 0,
        n_file_index_high: 0,
        n_file_index_low: 0,
    };
    // SAFETY: `file` owns a live Win32 handle and `info` is a valid writable output struct.
    let ok = unsafe { GetFileInformationByHandle(file.as_raw_handle(), &raw mut info) };
    if ok == 0 {
        return Err(io::Error::last_os_error());
    }
    let index = (u64::from(info.n_file_index_high) << 32) | u64::from(info.n_file_index_low);
    Ok((u64::from(info.dw_volume_serial_number), index))
}

/// Acquires an OS file lock on Windows via `std::fs::File` (`LockFileEx`).
pub(crate) fn lock_file(file: &File, exclusive: bool, non_blocking: bool) -> Result<(), i32> {
    if non_blocking {
        let res = if exclusive { file.try_lock() } else { file.try_lock_shared() };
        match res {
            Ok(()) => Ok(()),
            Err(TryLockError::WouldBlock) => Err(ERR_TIMEOUT),
            Err(TryLockError::Error(e)) => Err(ffi_helpers::io_status(&e)),
        }
    } else {
        let res = if exclusive { file.lock() } else { file.lock_shared() };
        res.map_err(|e| ffi_helpers::io_status(&e))
    }
}
