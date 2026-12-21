//! The `stdlib/crypto` SAL surface end to end through the real `sal` binary (`$SAL_BIN`, else
//! `sal` next to this test's `deps` directory, which `cargo build -p sal-cli` produces): the
//! stored sources check and run through the JIT, `sal test --stdlib=... --filter crypto` passes,
//! and the checker rejects a dropped or twice-used `EphemeralNonce`, a dropped `KeyRing`, and a
//! `Secret<Bytes>` key flowing into `stdlib::log` or `stdlib::fs`. Without a built `sal` (or with
//! a stale one that predates the crypto exports) these tests print why and return early.

use super::common::{TempDir, run_sal, sal_bin};

use std::path::PathBuf;

include!("cli_parts/p1.inc.rs");
