#![deny(unsafe_op_in_unsafe_fn)]
//! Hosted half of the SAL 1.1.5 standard library (`docs/design/SAL_1_1_5_STDLIB.md`).
//!
//! Pure `stdlib::*` modules are SAL source; what SAL cannot do itself (time, files, processes,
//! sockets, crypto primitives, HTTP/PQ-TLS, `SQLite`) is a `sal_std_*` C-ABI export from this
//! crate, declared in SAL as an `extern function` inside `namespace stdlib`. The crate builds
//! both as an `rlib` (for Rust integration tests) and as `libsal_stdlib_ffi.a` (linked with
//! AOT / LLVM objects before `libsal_rt.a`).
//!
//! `unsafe` is confined to `rt_bridge`, narrow POSIX/C-ABI shims, and the `#[unsafe(no_mangle)]`
//! export attributes; [`handles`] and [`ffi_helpers`] are `forbid(unsafe_code)`.

pub mod crypto;
pub mod ffi_helpers;
pub mod handles;
pub mod http;
pub mod ipc_proc;
pub mod os_fs;
pub mod rt_bridge;
pub mod sqlite;
pub mod time_log;

/// The stdlib FFI ABI version: SAL `1.1.5` as `major * 10_000 + minor * 100 + patch`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_version() -> i64 {
    10105
}
