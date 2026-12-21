//! `stdlib::ipc`: Unix-domain stream sockets behind the linear SAL records `UnixListener` and
//! `UnixStream`.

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
