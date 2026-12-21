// @sace-calls take_staged
/// Aborts staged write `h`, removing its temp file.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`, or the removal's OS status.
pub fn staged_abort(h: i64) -> Result<(), i32> {
    take_staged(h)?.abort().map_err(|e| io_status(&e))
}
// @sace-calls live_fs_count
/// The number of open staged writes (for zero-leak assertions).
#[must_use]
pub fn open_staged_count() -> i64 {
    fs_handles::live_fs_count(FsKind::Staged)
}
