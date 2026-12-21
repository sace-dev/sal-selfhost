//! SAL 1.1.5 Wave 2B: the `stdlib::os` / `stdlib::fs` C ABI. Covered here: atomic writes (overwrite,
//! kept permissions, and no temp file left after any failure), error mapping, metadata,
//! directory creation and removal, the deterministic walk that never follows links, `flock`
//! contention and release, the signal-safe shutdown flag, and stdin line splitting. The
//! `os_fs/cli.rs` half drives the real `sal` binary: a leaked `FileLock` is a compile error,
//! `exit` sets the process status, and `stdinReadLine` reads a pipe.

mod common;

#[path = "os_fs/cli.rs"]
mod cli;

#[path = "os_fs/durable.rs"]
mod durable;

#[path = "os_fs/durable_audit.rs"]
mod durable_audit;

#[path = "os_fs/sys.rs"]
mod sys;

use sal_stdlib_ffi::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_NOT_FOUND, ERR_OK};

use sal_stdlib_ffi::os_fs::fs::{
    sal_std_fs_exists, sal_std_fs_file_size, sal_std_fs_is_dir, sal_std_fs_is_file, sal_std_fs_mkdir_all, sal_std_fs_open_walk_count,
    sal_std_fs_read_bytes, sal_std_fs_read_text, sal_std_fs_remove_dir_all, sal_std_fs_remove_file, sal_std_fs_temp_dir,
    sal_std_fs_walk_close, sal_std_fs_walk_get, sal_std_fs_walk_len, sal_std_fs_walk_open, sal_std_fs_write_atomic,
    sal_std_fs_write_text_atomic, walk_sorted, write_atomic,
};

use sal_stdlib_ffi::rt_bridge::{read_sal_bytes, read_sal_str};

use sal_stdlib_ffi::stdlib_jit_symbols;

use std::collections::BTreeSet;

use std::fs;

use std::os::unix::fs::{PermissionsExt, symlink};

use std::path::{Path, PathBuf};

include!("os_fs_parts/p1.inc.rs");
include!("os_fs_parts/p2.inc.rs");
