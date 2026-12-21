#![forbid(unsafe_code)]
//! Crash-consistent staged replacement of one file, wrapped in SAL by the linear
//! `must record StagedWrite` / `must record SyncedWrite` pair: `stage` → `write_at` / `append`
//! → `sync` → `commit` (rename + directory sync), or `abort`.
//!
//! A staged write is a fresh `O_CREAT | O_EXCL` temp file `.sal_tmp_<pid>_<seq>` in the
//! destination's own directory. Both the temp file and the destination are kept as absolute
//! paths under the *canonical* destination directory, so a later `chdir` or a retargeted link
//! cannot move the commit, the abort or the cleanup somewhere else. [`Staged::commit`] is
//! fail-closed: it refuses a temp file with bytes written since its last sync, refuses a `Dir`
//! that is not the destination's directory (compared by device and inode), and returns the
//! directory sync's error instead of dropping it. Every refusal before the rename removes the
//! temp file. A directory sync error after the rename is still an error: the new contents are
//! visible but not known to be durable.

use super::durable::{self, Achieved, SyncStrength};

use super::fs::create_temp;

use super::fs_handles::{self, FsHandle, FsKind};

use crate::ffi_helpers::io_status;

use crate::handles::ERR_INVALID_HANDLE;

use std::ffi::OsStr;

use std::fs::{self, File};

use std::io;

use std::os::unix::ffi::OsStrExt;

use std::os::unix::fs::{FileExt, MetadataExt, PermissionsExt};

use std::path::{Path, PathBuf};

use std::sync::{Arc, Mutex, PoisonError};

include!("staged_parts/p1.inc.rs");
include!("staged_parts/p2.inc.rs");
include!("staged_parts/p3.inc.rs");
include!("staged_parts/p4.inc.rs");
