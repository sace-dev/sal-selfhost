//! Wave 3C `stdlib::sqlite` exports against real databases: WAL file databases with enforced
//! foreign keys, persistence across reopen, read-only connections, typed parameters and cells,
//! SQL-injection resistance, and zero leaked handles (`sal_std_sqlite_open_count`).
//!
//! Strings and bytes live on the real `sal-native` runtime (`common::link_runtime`). Handle
//! tables are process-wide, so the tests run one at a time under [`sq_serial`].
//! Transaction rules live in `sqlite/tx.rs`, value round trips in `sqlite/values.rs` and the
//! `sal` CLI checks (linear `Connection` / `Transaction`) in `sqlite/cli.rs`.

use sal_stdlib_ffi::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_NOT_FOUND, ERR_OK, ERR_SQL};

use sal_stdlib_ffi::rt_bridge::read_sal_str;

use sal_stdlib_ffi::sqlite::conn::{
    SQL_OPEN_MEMORY, SQL_OPEN_READ_ONLY, SQL_OPEN_READ_WRITE, sal_std_sqlite_close, sal_std_sqlite_last_error,
    sal_std_sqlite_last_insert_rowid, sal_std_sqlite_open,
};

use sal_stdlib_ffi::sqlite::exec::{sal_std_sqlite_exec, sal_std_sqlite_query};

use sal_stdlib_ffi::sqlite::params::{sal_std_sqlite_params_free, sal_std_sqlite_params_new, sal_std_sqlite_params_push_int, sal_std_sqlite_params_push_text};

use sal_stdlib_ffi::sqlite::result::{
    sal_std_sqlite_cell_int, sal_std_sqlite_cell_text, sal_std_sqlite_col_count, sal_std_sqlite_result_free, sal_std_sqlite_row_count,
};

use sal_stdlib_ffi::sqlite::{SQL_KIND_CONSTRAINT, SQL_KIND_SQL, sal_std_sqlite_last_error_kind, sal_std_sqlite_open_count};

use common::TempDir;

use std::path::Path;

use std::sync::{Mutex, MutexGuard, PoisonError};

#[path = "sqlite/cli.rs"]
mod cli;

mod common;

#[path = "sqlite/tx.rs"]
mod tx;

#[path = "sqlite/values.rs"]
mod values;

include!("sqlite_parts/p1.inc.rs");
include!("sqlite_parts/p2.inc.rs");
include!("sqlite_parts/p3.inc.rs");
