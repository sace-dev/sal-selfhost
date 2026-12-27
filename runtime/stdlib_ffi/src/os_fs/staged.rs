#![forbid(unsafe_code)]
//! Crash-consistent staged replacement of one file, wrapped in SAL by the linear
//! `must record StagedWrite` / `must record SyncedWrite` pair: `stage` -> `write_at` / `append`
//! -> `sync` -> `commit` (rename + directory sync), or `abort`.

use super::durable::{self, Achieved, SyncStrength};

use super::fs::create_temp;

use super::fs_handles::{self, FsHandle, FsKind};

use crate::ffi_helpers::io_status;

use crate::handles::ERR_INVALID_HANDLE;

use std::ffi::OsStr;

use std::fs::{self, File};

use std::io;

#[cfg(unix)]
use std::os::unix::ffi::OsStrExt;

#[cfg(unix)]
use std::os::unix::fs::PermissionsExt;

use std::path::{Path, PathBuf};

use std::sync::{Arc, Mutex, PoisonError};

include!("staged_parts/p1.inc.rs");
include!("staged_parts/p2.inc.rs");
include!("staged_parts/p3.inc.rs");
include!("staged_parts/p4.inc.rs");
