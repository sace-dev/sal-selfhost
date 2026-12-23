//! End to end through the real `sal3` binary (`$SAL3_BIN`, else `sal3` on `PATH` or in
//! `~/.local/bin`): the stored `stdlib/sqlite` sources check, dropping a linear `Connection` or
//! `Transaction` without `close` / `commit` / `rollback` is a compile-time error, and a SAL
//! program runs a full transaction flow through the JIT.
//!
//! Without an installed `sal3` these tests print why and return early.

use super::common::{TempDir, run_sal, sal_bin};

use std::path::PathBuf;

include!("cli_parts/p1.inc.rs");
include!("cli_parts/p2.inc.rs");
