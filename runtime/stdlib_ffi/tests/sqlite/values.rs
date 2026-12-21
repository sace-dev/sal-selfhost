//! Typed values: all five `SqlValue` kinds round-trip exactly (`Int64::MIN` / `MAX`, float edge
//! values, UTF-8 text with `NUL`, blobs with `0x00` / `0xFF`), typed accessors refuse the wrong
//! kind, and bad parameter lists, statements and result handles fail cleanly.

use super::{sq_call, sq_exec, sq_exec_ok, sq_last_error, sq_memory, sq_serial, sq_text};

use sal_stdlib_ffi::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_NOT_FOUND, ERR_OK, ERR_SQL};

use sal_stdlib_ffi::rt_bridge::{make_sal_bytes, read_sal_bytes, read_sal_str};

use sal_stdlib_ffi::sqlite::conn::sal_std_sqlite_close;

use sal_stdlib_ffi::sqlite::exec::{sal_std_sqlite_exec, sal_std_sqlite_query};

use sal_stdlib_ffi::sqlite::params::{
    sal_std_sqlite_params_free, sal_std_sqlite_params_new, sal_std_sqlite_params_push_blob, sal_std_sqlite_params_push_float,
    sal_std_sqlite_params_push_int, sal_std_sqlite_params_push_null, sal_std_sqlite_params_push_text,
};

use sal_stdlib_ffi::sqlite::result::{
    sal_std_sqlite_cell_blob, sal_std_sqlite_cell_float, sal_std_sqlite_cell_int, sal_std_sqlite_cell_kind, sal_std_sqlite_cell_text,
    sal_std_sqlite_col_count, sal_std_sqlite_col_name, sal_std_sqlite_result_free, sal_std_sqlite_row_count,
};

use sal_stdlib_ffi::sqlite::{SQL_KIND_SQL, SQL_KIND_TYPE_MISMATCH, sal_std_sqlite_last_error_kind, sal_std_sqlite_open_count};

include!("values_parts/p1.inc.rs");
include!("values_parts/p2.inc.rs");
