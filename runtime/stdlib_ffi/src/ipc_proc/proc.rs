//! `stdlib::proc`: argv buffers and the linear SAL record `ChildProcess`.

use crate::ffi_helpers::{Backoff, deadline_after, io_status, read_name};

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_OK, ERR_TIMEOUT, HandleTable, ListTable};

use crate::rt_bridge::read_sal_str;

use std::io::{self, ErrorKind};

#[cfg(unix)]
use std::os::unix::process::ExitStatusExt;

use std::process::{Child, ChildStderr, ChildStdin, ChildStdout, Command, ExitStatus, Stdio};

use std::sync::{Arc, Mutex, MutexGuard, PoisonError};

include!("proc_parts/p1.inc.rs");
include!("proc_parts/p2.inc.rs");
