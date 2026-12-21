//! Thin bindings to the SAL runtime's `String` / `Bytes` C ABI, and the safe wrappers every
//! stdlib subsystem uses instead. `unsafe` in `sal-stdlib-ffi` is confined to `rt_bridge`, narrow
//! POSIX/C-ABI shims (`flock`, `sigaction`, `clock_gettime`, `SyncSymbols`), and the
//! `#[unsafe(no_mangle)]` export attributes.
//!
//! The runtime is a per-thread handle store, so these calls are valid only on the thread that
//! runs the SAL code that called into the stdlib (every `sal_std_*` export is called that way).
//! A view (`sal_rt_*_data` + `sal_rt_*_len`) stays valid while the handle is live and the
//! runtime is not re-entered; the wrappers copy it out at once. A live handle never yields
//! address `0` (an empty buffer gets a real static byte), so `0` means "invalid handle".
//!
//! The `sal` binary and `libsal_rt.a` define these symbols; `libsal_stdlib_ffi.a` leaves them
//! undefined. `sal_rt_str_from_utf8_owned`, `sal_rt_bytes_data` and `sal_rt_bytes_from_slice`
//! are SAL 1.1.5 Wave 0A runtime entrypoints.

include!("rt_bridge_parts/p1.inc.rs");
include!("rt_bridge_parts/p2.inc.rs");
include!("rt_bridge_parts/p3.inc.rs");
