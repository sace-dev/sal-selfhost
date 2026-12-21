//! `stdlib::time` / `stdlib::log` FFI (Wave 2A): monotonic and wall clocks, sleep clamping, the
//! deterministic log capture sink, the JIT registry, and the compile-time `Secret<T>` barrier on
//! `stdlib::log` (checked with the workspace `sal` binary when it has been built).
//!
//! The time / log exports never call the SAL runtime (the log line crosses as a `StrSlice`
//! view); `common::link_runtime` still links `sal-native` like every other test binary here.

mod common;

use sal_stdlib_ffi::stdlib_jit_symbols;

use sal_stdlib_ffi::time_log::{
    log_write_text, sal_std_log_captured_byte, sal_std_log_captured_len, sal_std_log_clear_captured, sal_std_log_set_capture,
    sal_std_log_write, sal_std_time_monotonic_ns, sal_std_time_sleep_ms, sal_std_time_unix_ms, take_captured_text,
};

use std::thread;

include!("time_log_parts/p1.inc.rs");
include!("time_log_parts/p2.inc.rs");
