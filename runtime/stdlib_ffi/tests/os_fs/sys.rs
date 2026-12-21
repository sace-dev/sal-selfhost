//! `flock` contention and release, the shutdown flag (real `SIGTERM` / `SIGINT` included), the
//! process facts of `stdlib::os` and `stdin` line splitting.

use super::common::TempDir;

use super::{sal_p, sal_str, with_out};

use sal_stdlib_ffi::rt_bridge::read_sal_str;

use sal_stdlib_ffi::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT, ERR_NOT_FOUND, ERR_OK, ERR_TIMEOUT};

use sal_stdlib_ffi::os_fs::flock::{lock_path, sal_std_fs_lock, sal_std_fs_open_lock_count, sal_std_fs_unlock, unlock_handle};

use sal_stdlib_ffi::os_fs::os::{
    MAX_LINE_BYTES, read_line_from, sal_std_os_arg_at, sal_std_os_arg_count, sal_std_os_cwd, sal_std_os_env_get,
    sal_std_os_install_shutdown_handler, sal_std_os_request_shutdown_for_test, sal_std_os_reset_shutdown_for_test,
    sal_std_os_shutdown_requested, sal_std_os_stderr_write, sal_std_os_stdout_write,
};

use std::io::Cursor;

use std::process::Command;

use std::sync::mpsc;

use std::thread;

use std::time::{Duration, Instant};

include!("sys_parts/p1.inc.rs");
include!("sys_parts/p2.inc.rs");
