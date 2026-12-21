#![forbid(unsafe_code)]
//! Database/WAL-grade `stdlib::fs` primitives: open file and directory handles (wrapped in SAL
//! by the linear `must record File` / `must record Dir`), positioned I/O and explicit durability.
//!
//! Durability is never overstated. [`SyncStrength::Ordered`] is `File::sync_data` and
//! [`SyncStrength::PowerLoss`] is `File::sync_all`. Rust's `std` implements both as
//! `fcntl(F_FULLFSYNC)` on Apple targets (a drive-cache flush, so even `Ordered` achieves
//! [`Achieved::PowerLoss`] there), and as `fdatasync` / `fsync` on Linux and Android. On any
//! other target `PowerLoss` reports [`Achieved::Degraded`]: the call still ran, but this crate
//! cannot vouch that it reached stable storage. Every sync error is returned, never ignored.
//!
//! Positioned reads and writes use `FileExt::{read_exact_at, write_all_at}`, which retry
//! `EINTR` and short transfers internally. A read that would cross end-of-file fails with
//! `ERR_EOF` and returns nothing. Mutating calls are serialized per file (by device and inode,
//! across every handle of this process, see [`super::fs_handles`]), so `append_all` is atomic
//! with respect to `write_all_at` / `truncate` through any handle (other processes need a
//! `FileLock`). Files and directories are opened `O_NONBLOCK`, so a FIFO is refused at once.

use super::fs_handles::{self, FsHandle, FsKind};

use crate::ffi_helpers::io_status;

use crate::handles::{ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT};

use std::cell::Cell;

use std::fs::{File, OpenOptions};

use std::io;

use std::os::unix::fs::{FileExt, MetadataExt, OpenOptionsExt};

use std::path::Path;

use std::sync::{Arc, Mutex, PoisonError};

include!("durable_parts/p1.inc.rs");
include!("durable_parts/p2.inc.rs");
include!("durable_parts/p3.inc.rs");
include!("durable_parts/p4.inc.rs");
