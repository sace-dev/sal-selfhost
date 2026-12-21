//! `stdlib::proc::runCapture`: run a child with piped stdin / stdout / stderr, deadlock-free.

use super::proc::{ProcChild, proc_command};

use crate::ffi_helpers::{Backoff, deadline_after, io_status, put_bytes};

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, ERR_LIMIT, ERR_OK, ERR_TIMEOUT, HandleTable};

use crate::rt_bridge::read_sal_bytes;

use std::io::{ErrorKind, Read, Write};

use std::process::{ChildStdin, Command, Stdio};

use std::sync::Arc;

use std::sync::atomic::{AtomicBool, Ordering};

use std::thread::{self, JoinHandle};

use std::time::{Duration, Instant};

include!("capture_parts/p1.inc.rs");
include!("capture_parts/p2.inc.rs");
include!("capture_parts/p3.inc.rs");
