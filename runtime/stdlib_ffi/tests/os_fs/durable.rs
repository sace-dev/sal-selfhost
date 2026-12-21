//! Pre-bootstrap Wave 2A: durable `stdlib::fs`. Sync strengths never overstate durability,
//! positioned I/O is exact and fails closed past EOF, concurrent appends never interleave,
//! directory sync errors propagate (fault-injected and real), and staged writes refuse
//! unsynced or misplaced commits while always cleaning up their temp file.

use super::common::TempDir;

use super::{sal_bytes, sal_p, sal_str, with_out};

use sal_stdlib_ffi::handles::{ERR_EOF, ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_IO, ERR_LIMIT, ERR_NOT_FOUND};

use sal_stdlib_ffi::os_fs::durable::{self, Achieved, SyncStrength, achieved_for};

use sal_stdlib_ffi::os_fs::durable_ffi::{
    sal_std_fs_dir_open, sal_std_fs_dir_sync_path, sal_std_fs_file_open, sal_std_fs_file_read_exact_at, sal_std_fs_stage,
    sal_std_fs_write_atomic_durable,
};

use sal_stdlib_ffi::os_fs::fs::write_atomic;

use sal_stdlib_ffi::os_fs::staged;

use sal_stdlib_ffi::rt_bridge::read_sal_bytes;

use std::fs;

use std::os::unix::fs::PermissionsExt;

use std::path::Path;

use std::sync::Arc;

use std::thread;

include!("durable_parts/p1.inc.rs");
include!("durable_parts/p2.inc.rs");
include!("durable_parts/p3.inc.rs");
