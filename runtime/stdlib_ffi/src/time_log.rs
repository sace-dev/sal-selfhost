//! Hosted `stdlib::time` and `stdlib::log` FFI exports (Wave 2A).
//!
//! * Time: `CLOCK_MONOTONIC` nanoseconds (clamped non-decreasing and non-negative),
//!   `CLOCK_REALTIME` Unix milliseconds, and an `EINTR`-safe millisecond sleep. Wall-clock time
//!   comes only from `clock_gettime`; this crate never reads `SystemTime`.
//! * Log: one already-formatted line per call, written with a single `write_all` of
//!   `line + "\n"` on the locked `stderr`, so concurrent writers never interleave inside a line.
//!   A per-thread capture sink (`sal_std_log_set_capture`, `sal_std_log_captured_len` / `_byte`) lets
//!   SAL tests assert exact log bytes without touching `stderr`.
//!
//! No export calls the SAL runtime (`rt_bridge`): log lines arrive as a `StrSlice` `(ptr, len)`
//! view and captured text is read back byte by byte, so every binary that links this crate
//! without `libsal_rt` (its own integration tests, `sal-cli` tests) still links. `unsafe` is
//! only `clock_gettime`, that one view read, and the `#[unsafe(no_mangle)]` attributes.

use crate::JitSymbol;

use crate::handles::{ERR_INVALID_ARG, ERR_IO, ERR_OK};

use std::cell::RefCell;

use std::io::Write;

use std::sync::atomic::{AtomicI64, Ordering};

use std::time::Duration;

include!("time_log_parts/p1.inc.rs");
include!("time_log_parts/p2.inc.rs");
include!("time_log_parts/p3.inc.rs");
