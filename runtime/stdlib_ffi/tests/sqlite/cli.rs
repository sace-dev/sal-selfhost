//! End to end through the real `sal` binary (`$SAL_BIN`, else `sal` next to the test's `deps`
//! directory, which `cargo build -p sal-cli` produces): the stored `stdlib/sqlite` sources check,
//! dropping a linear `Connection` or `Transaction` without `close` / `commit` / `rollback` is a
//! compile-time error, and a SAL program runs a full transaction flow through the JIT.
//!
//! Without a built `sal` these tests print why and return early. The `sal-cli` crate depends on
//! this one, so it cannot be a build dependency here.

use super::common::{TempDir, run_sal, sal_bin};

use std::path::PathBuf;

include!("cli_parts/p1.inc.rs");
include!("cli_parts/p2.inc.rs");
