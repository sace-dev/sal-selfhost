//! `stdlib::sqlite` connections behind the linear SAL record `Connection`.

use super::{SqlFail, sql_fail_of};

use crate::ffi_helpers::{put_str, read_name};

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_OK, HandleTable};

use rusqlite::{Connection, OpenFlags};

use std::sync::{Arc, Mutex, MutexGuard, PoisonError};

use std::time::Duration;

include!("conn_parts/p1.inc.rs");
include!("conn_parts/p2.inc.rs");
