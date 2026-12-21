// @sace-calls capture_bytes
/// The captured standard error of `cap` as a fresh SAL `Bytes`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_cap_stderr(cap: i64, out: Option<&mut i64>) -> i32 {
    capture_bytes(cap, out, |c| &c.stderr)
}
/// Frees capture `cap`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_cap_close(cap: i64) -> i32 {
    CAPTURES.remove_status(cap)
}
/// Live capture handles.
pub(crate) fn capture_count() -> i64 {
    CAPTURES.live_count()
}
