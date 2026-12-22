//! Wave 2C `stdlib::ipc` / `stdlib::proc` exports against real sockets and processes: a Unix
//! socket echo across two threads, accept / read timeouts, a `runCapture` that would deadlock any
//! single-threaded pipe pump (> 256 KiB on stdout and stderr while reading > 128 KiB of stdin),
//! timeout kills, output caps, and zero leaked handles or zombie children.
//!
//! Strings and bytes live on the real `sal-native` runtime (`common::link_runtime`). Tests
//! share process-wide handle tables and count child processes, so they run one at a time under
//! [`serial`].

use sal_stdlib_ffi::handles::{ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, ERR_LIMIT, ERR_NOT_FOUND, ERR_OK, ERR_TIMEOUT};

use sal_stdlib_ffi::ipc_proc::capture::{
    sal_std_proc_cap_close, sal_std_proc_cap_exit, sal_std_proc_cap_stderr, sal_std_proc_cap_stdout, sal_std_proc_run_capture,
};

use sal_stdlib_ffi::ipc_proc::ipc::{
    sal_std_ipc_open_count, sal_std_ipc_unix_accept, sal_std_ipc_unix_bind, sal_std_ipc_unix_connect, sal_std_ipc_unix_listener_close,
    sal_std_ipc_unix_read, sal_std_ipc_unix_set_timeout, sal_std_ipc_unix_shutdown_write, sal_std_ipc_unix_stream_close,
    sal_std_ipc_unix_write,
};

use sal_stdlib_ffi::ipc_proc::proc::{
    sal_std_proc_args_free, sal_std_proc_args_new, sal_std_proc_args_push, sal_std_proc_close, sal_std_proc_kill,
    sal_std_proc_open_count, sal_std_proc_spawn, sal_std_proc_try_wait, sal_std_proc_wait,
};

use sal_stdlib_ffi::rt_bridge::read_sal_bytes;

use std::path::Path;

use std::process::{Command, Stdio};

use std::sync::{Mutex, MutexGuard, PoisonError};

use std::thread;

use std::time::{Duration, Instant};

mod common;

include!("ipc_proc_parts/p1.inc.rs");
include!("ipc_proc_parts/p2.inc.rs");
include!("ipc_proc_parts/p3.inc.rs");
