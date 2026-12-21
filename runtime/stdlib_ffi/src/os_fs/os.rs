//! `stdlib::os` exports: process arguments, environment, working directory, exit, stdio and the
//! async-signal-safe shutdown flag.
//!
//! [`sal_std_os_install_shutdown_handler`] installs one `sigaction` handler for `SIGINT` and
//! `SIGTERM` whose whole body is a relaxed store of `true` into a static [`AtomicBool`]: no heap
//! allocation, no lock, no libc call, so it is async-signal-safe. SAL services poll
//! [`sal_std_os_shutdown_requested`] from their main loop and shut down cleanly.

use crate::ffi_helpers;

use crate::handles::{ERR_EOF, ERR_INVALID_ARG, ERR_LIMIT, ERR_NOT_FOUND, ERR_OK};

use crate::rt_bridge::read_sal_str;

use std::ffi::OsString;

use std::io::{self, BufRead, Read, Write};

use std::sync::atomic::{AtomicBool, Ordering};

include!("os_parts/p1.inc.rs");
include!("os_parts/p2.inc.rs");
