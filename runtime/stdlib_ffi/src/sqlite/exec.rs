//! `stdlib::sqlite` statement execution: `exec` (changed-row count) and `query` (materialized
//! result set), each either on a bare connection or through its open transaction.

use super::conn::{conn_lock, conn_shared};

use super::params::sql_params_of;

use super::result::{QueryResult, RESULTS, SqlCell};

use super::tx::TXS;

use super::{SqlFail, sql_fail_of};

use crate::ffi_helpers::deliver_int;

use crate::handles::{ERR_INVALID_ARG, ERR_INVALID_HANDLE, ERR_LIMIT};

use crate::rt_bridge::read_sal_str;

use rusqlite::types::Value;

use rusqlite::{Connection, params_from_iter};

include!("exec_parts/p1.inc.rs");
include!("exec_parts/p2.inc.rs");
