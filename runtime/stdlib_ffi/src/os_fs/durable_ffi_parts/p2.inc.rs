// @sace-calls deliver
// @sace-calls strength_arg
// @sace-calls sync_dir
/// Syncs directory `h` with strength code `strength`; the achieved code through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_dir_sync(h: i64, strength: i64, out: Option<&mut i64>) -> i32 {
    deliver(out, || durable::sync_dir(h, strength_arg(strength)?).map(durable::Achieved::code))
}
// @sace-calls deliver
// @sace-calls path_arg
// @sace-calls strength_arg
// @sace-calls sync_dir_path
/// Opens and syncs directory `path`; the achieved code through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_dir_sync_path(path: i64, strength: i64, out: Option<&mut i64>) -> i32 {
    deliver(out, || durable::sync_dir_path(&path_arg(path)?, strength_arg(strength)?).map(durable::Achieved::code))
}
// @sace-calls close_dir
// @sace-calls status
/// Closes directory `h` (`ERR_INVALID_HANDLE` for a stale or double close).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_dir_close(h: i64) -> i32 {
    status(durable::close_dir(h))
}
// @sace-calls open_counts
/// The number of open `Dir` handles (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_open_dir_count() -> i64 {
    durable::open_counts().1
}
// @sace-calls deliver
// @sace-calls path_arg
// @sace-calls stage
/// Stages a replacement of `dest`; handle through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_stage(dest: i64, out: Option<&mut i64>) -> i32 {
    deliver(out, || staged::stage(&path_arg(dest)?))
}
// @sace-calls bytes_arg
// @sace-calls staged_write_at
// @sace-calls status
/// Writes SAL `Bytes` `data` at `offset` of staged write `h`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_staged_write_at(h: i64, offset: i64, data: i64) -> i32 {
    status(bytes_arg(data).and_then(|d| staged::staged_write_at(h, offset, &d)))
}
// @sace-calls bytes_arg
// @sace-calls staged_append
// @sace-calls status
/// Appends SAL `Bytes` `data` to staged write `h`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_staged_append(h: i64, data: i64) -> i32 {
    status(bytes_arg(data).and_then(|d| staged::staged_append(h, &d)))
}
// @sace-calls deliver
// @sace-calls strength_arg
// @sace-calls staged_sync
/// Syncs staged write `h`; the achieved code through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_staged_sync(h: i64, strength: i64, out: Option<&mut i64>) -> i32 {
    deliver(out, || staged::staged_sync(h, strength_arg(strength)?).map(durable::Achieved::code))
}
// @sace-calls deliver
// @sace-calls staged_commit
/// Commits staged write `h` into directory `dir`; the achieved code through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_staged_commit(h: i64, dir: i64, out: Option<&mut i64>) -> i32 {
    deliver(out, || staged::staged_commit(h, dir).map(durable::Achieved::code))
}
// @sace-calls staged_abort
// @sace-calls status
/// Aborts staged write `h`, removing its temp file.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_staged_abort(h: i64) -> i32 {
    status(staged::staged_abort(h))
}
// @sace-calls open_staged_count
/// The number of open staged writes (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_open_staged_count() -> i64 {
    staged::open_staged_count()
}
// @sace-calls deliver
// @sace-calls path_arg
// @sace-calls bytes_arg
// @sace-calls strength_arg
// @sace-calls write_atomic_durable
// @sace-calls io_status
/// Atomically and durably replaces `path` with SAL `Bytes` `data`; the achieved code through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_write_atomic_durable(path: i64, data: i64, strength: i64, out: Option<&mut i64>) -> i32 {
    deliver(out, || {
        let (path, data, strength) = (path_arg(path)?, bytes_arg(data)?, strength_arg(strength)?);
        staged::write_atomic_durable(&path, &data, strength).map(durable::Achieved::code).map_err(|e| ffi_helpers::io_status(&e))
    })
}
// @sace-calls fail_next_dir_sync_for_test
/// Test hook: the next directory sync on the calling thread fails with `EIO`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_fail_next_dir_sync_for_test() -> i32 {
    durable::fail_next_dir_sync_for_test();
    ERR_OK
}
