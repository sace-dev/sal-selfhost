//! Thin bindings to the SAL runtime's `String` / `Bytes` C ABI, and the safe wrappers every
//! stdlib subsystem uses instead. `unsafe` in `sal-stdlib-ffi` is confined to `rt_bridge`, narrow
//! POSIX/C-ABI shims (`flock`, `sigaction`, `clock_gettime`), and the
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

unsafe extern "C" {
    /// Address of the first byte of string `handle` (`0` if invalid).
    safe fn sal_rt_str_data(handle: i64) -> i64;
    /// Byte length of string `handle` (`0` if invalid).
    safe fn sal_rt_str_len(handle: i64) -> i64;
    /// A fresh, non-interned string handle owning a copy of the UTF-8 bytes `ptr[..len]`
    /// (`0` on failure). The caller owns the handle; SAL releases it at scope exit.
    fn sal_rt_str_from_utf8_owned(ptr: *const u8, len: i64) -> i64;
    /// Address of the first byte of byte buffer `handle` (`0` if invalid).
    safe fn sal_rt_bytes_data(handle: i64) -> i64;
    /// Byte length of byte buffer `handle` (`0` if invalid).
    safe fn sal_rt_bytes_len(handle: i64) -> i64;
    /// A fresh byte buffer handle owning a copy of `ptr[..len]` (`0` on failure).
    fn sal_rt_bytes_from_slice(ptr: *const u8, len: i64) -> i64;
    /// Marks byte buffer `handle` secret: its final release zeroes it (invalid: no-op).
    safe fn sal_rt_secret_scrub_bytes(handle: i64);
}
/// Copies the runtime view `(data, len)` out; `None` for an invalid handle (`data == 0`).
fn copy_view(data: i64, len: i64) -> Option<Vec<u8>> {
    let addr = usize::try_from(data).ok().filter(|a| *a != 0)?;
    let len = usize::try_from(len).ok().filter(|n| isize::try_from(*n).is_ok())?;
    let ptr = std::ptr::with_exposed_provenance::<u8>(addr);
    // SAFETY: `data` / `len` were just read from the runtime for one live handle on this thread;
    // the runtime keeps those `len` initialized bytes allocated and unmodified until the handle
    // is released or the runtime is re-entered, and neither happens before `to_vec` returns.
    let view = unsafe { std::slice::from_raw_parts(ptr, len) };
    Some(view.to_vec())
}
/// The text of SAL `String` handle `handle`; `None` if the handle is invalid or not UTF-8.
#[must_use]
pub fn read_sal_str(handle: i64) -> Option<String> {
    String::from_utf8(copy_view(sal_rt_str_data(handle), sal_rt_str_len(handle))?).ok()
}
/// The bytes of SAL `Bytes` handle `handle`; `None` if the handle is invalid.
#[must_use]
pub fn read_sal_bytes(handle: i64) -> Option<Vec<u8>> {
    copy_view(sal_rt_bytes_data(handle), sal_rt_bytes_len(handle))
}
/// A new owned (non-interned) SAL `String` holding `text`; `None` if the runtime refused it.
#[must_use]
pub fn make_sal_str(text: &str) -> Option<i64> {
    let len = i64::try_from(text.len()).ok()?;
    // SAFETY: `text` is a live, initialized UTF-8 buffer of exactly `len` bytes; the runtime
    // copies it before returning and keeps no pointer into it.
    let handle = unsafe { sal_rt_str_from_utf8_owned(text.as_ptr(), len) };
    (handle != 0).then_some(handle)
}
/// A new SAL `Bytes` buffer holding a copy of `data`; `None` if the runtime refused it.
#[must_use]
pub fn make_sal_bytes(data: &[u8]) -> Option<i64> {
    let len = i64::try_from(data.len()).ok()?;
    // SAFETY: `data` is a live, initialized buffer of exactly `len` bytes; the runtime copies
    // it before returning and keeps no pointer into it.
    let handle = unsafe { sal_rt_bytes_from_slice(data.as_ptr(), len) };
    (handle != 0).then_some(handle)
}
/// A new SAL `Bytes` buffer for a `Secret<Bytes>` result: marked secret before SAL code sees it,
/// so its final release zeroes the runtime copy. Zeroizing the Rust-side `data` stays the
/// caller's job.
#[must_use]
pub fn make_sal_secret_bytes(data: &[u8]) -> Option<i64> {
    let handle = make_sal_bytes(data)?;
    sal_rt_secret_scrub_bytes(handle);
    Some(handle)
}
