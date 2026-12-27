//! `stdlib::fs` exports: whole-file reads, crash-safe atomic writes, metadata queries, directory
//! creation / removal, the temp directory and a deterministic directory walk.
//!
//! [`write_atomic`] never leaves a partial destination: it writes a fresh `O_CREAT | O_EXCL`
//! temp file `.sal_tmp_<pid>_<seq>` in the destination's own directory (same filesystem, so the
//! `rename` is atomic), syncs it, renames it over the destination and then syncs the directory
//! (see [`super::staged::write_atomic_durable`]). Any failure before the rename removes the temp
//! file, and a directory sync failure is returned, never swallowed.
//!
//! [`walk_sorted`] never follows a symbolic link (it lists the link itself), so link loops are
//! harmless; its result is sorted by relative UTF-8 path, independent of directory order.

use super::durable::SyncStrength;

use super::staged::write_atomic_durable;

use crate::ffi_helpers;

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT, ERR_OK, HandleTable};

use crate::rt_bridge::{read_sal_bytes, read_sal_str};

use std::fs::{self, File, OpenOptions};
#[cfg(unix)]
use std::fs::Permissions;

use std::io;

#[cfg(unix)]
use std::os::unix::fs::{OpenOptionsExt, PermissionsExt};

use std::path::{Path, PathBuf};

use std::sync::atomic::{AtomicU64, Ordering};

include!("fs_parts/p1.inc.rs");
include!("fs_parts/p2.inc.rs");
include!("fs_parts/p3.inc.rs");
