//! Wave 2A durable `stdlib::fs` audit regressions: opening a FIFO never hangs, appends through
//! two handles on one file serialize, a handle of one kind is dead for every other kind, a
//! staged write stays in the canonical directory it started in, replacement temp files start
//! private and a link destination's target never lends its permissions, and injected directory
//! sync faults never outlive their guard.

use super::common::TempDir;

use super::temp_leftovers;

use sal_stdlib_ffi::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, ERR_OK};

use sal_stdlib_ffi::os_fs::durable::{self, SyncStrength};

use sal_stdlib_ffi::os_fs::durable_ffi::sal_std_fs_reset_dir_sync_failures_for_test;

use sal_stdlib_ffi::os_fs::fs::write_atomic;

use sal_stdlib_ffi::os_fs::{fs_handles, staged};

use std::fs;

use std::os::unix::fs::{PermissionsExt, symlink};

use std::path::Path;

use std::process::Command;

use std::sync::mpsc;

use std::thread;

use std::time::Duration;

include!("durable_audit_parts/p1.inc.rs");
include!("durable_audit_parts/p2.inc.rs");
