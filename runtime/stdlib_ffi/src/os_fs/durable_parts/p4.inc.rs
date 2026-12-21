// @sace-calls dir_of
// @sace-calls sync_dir_file
/// Syncs directory `h` with `strength`.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`, or the sync's OS status.
pub fn sync_dir(h: i64, strength: SyncStrength) -> Result<Achieved, i32> {
    let dir = dir_of(h)?;
    sync_dir_file(&dir, strength).map_err(|e| io_status(&e))
}
// @sace-calls open_dir_file
// @sace-calls sync_dir_file
/// Opens and syncs directory `path` with `strength` in one step.
///
/// # Errors
///
/// The open status, `ERR_INVALID_ARG` for a non-directory, or the sync's OS status.
pub fn sync_dir_path(path: &Path, strength: SyncStrength) -> Result<Achieved, i32> {
    let dir = open_dir_file(path).map_err(|e| io_status(&e))?;
    sync_dir_file(&dir, strength).map_err(|e| io_status(&e))
}
// @sace-calls remove_fs
/// Closes directory `h`; a stale or double close (or a handle of another kind) is
/// `ERR_INVALID_HANDLE`.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`.
pub fn close_dir(h: i64) -> Result<(), i32> {
    fs_handles::remove_fs(h, FsKind::Dir).map(drop).ok_or(ERR_INVALID_HANDLE)
}
// @sace-calls live_fs_count
/// `(open files, open directories)`, for zero-leak assertions.
#[must_use]
pub fn open_counts() -> (i64, i64) {
    (fs_handles::live_fs_count(FsKind::File), fs_handles::live_fs_count(FsKind::Dir))
}
