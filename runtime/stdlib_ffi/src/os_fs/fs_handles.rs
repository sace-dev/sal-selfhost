#![forbid(unsafe_code)]
//! The one handle table of every durable `stdlib::fs` resource (`File`, `Dir`, `StagedWrite`)
//! and the process-wide per-inode mutation gates of open files.
//!
//! All three kinds share [`FS_HANDLES`]. Handles are never reused, so one number names at most
//! one resource of one kind, and a handle passed to another kind's call (a `File` to `dir_*` or
//! `staged_*`, a `Dir` to `file_*`, ...) is always `ERR_INVALID_HANDLE`, never a different
//! resource.
//!
//! Two `File` handles opened on the same file (same device and inode, whatever the path) share
//! one gate from [`inode_gate`], so `append_all` / `write_all_at` / `truncate` through either
//! handle serialize: appends never tear or reuse an offset. The gate table holds only `Weak`
//! references and drops stale entries whenever it adds one.

use super::durable::OpenFile;

use super::staged::Staged;

use crate::handles::{ERR_INVALID_HANDLE, ERR_LIMIT, HandleTable};

use std::collections::BTreeMap;

use std::fs::File;

use std::sync::{Arc, Mutex, PoisonError, Weak};

include!("fs_handles_parts/p1.inc.rs");
