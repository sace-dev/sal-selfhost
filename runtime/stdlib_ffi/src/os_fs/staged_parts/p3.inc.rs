// @sace-calls create
// @sace-calls write_at
// @sace-calls sync
// @sace-calls abort
// @sace-calls commit
/// Atomically and durably replaces (or creates) `dest` with `data`: stage, write, sync with
/// `strength`, rename, then sync the directory with `strength`. Readers see the old file or the
/// complete new one; a failure before the rename leaves neither a partial destination nor a temp
/// file, and a directory sync failure is returned, never ignored.
///
/// # Errors
///
/// See [`Staged::create`] and [`Staged::commit`].
pub fn write_atomic_durable(dest: &Path, data: &[u8], strength: SyncStrength) -> io::Result<Achieved> {
    let (mut staged, dir) = Staged::create(dest)?;
    if let Err(e) = staged.write_at(0, data).and_then(|()| staged.sync(strength)) {
        let _ = staged.abort();
        return Err(e);
    }
    staged.commit(&dir)
}
// @sace-calls create
// @sace-calls insert_fs
/// Stages a replacement of `dest` and returns its handle.
///
/// # Errors
///
/// The [`Staged::create`] status, or `ERR_LIMIT` on handle exhaustion (the temp is removed).
pub fn stage(dest: &Path) -> Result<i64, i32> {
    let (staged, _dir) = Staged::create(dest).map_err(|e| io_status(&e))?;
    let slot = Arc::new(Mutex::new(Some(staged)));
    fs_handles::insert_fs(FsHandle::Staged(Arc::clone(&slot))).inspect_err(|_| {
        if let Some(s) = slot.lock().unwrap_or_else(PoisonError::into_inner).take() {
            let _ = s.abort();
        }
    })
}
// @sace-calls staged_slot_of
/// Runs `f` on the live staged write `h` (`ERR_INVALID_HANDLE` for a handle of another kind).
fn with_staged<R>(h: i64, f: impl FnOnce(&mut Staged) -> io::Result<R>) -> Result<R, i32> {
    let slot = fs_handles::staged_slot_of(h)?;
    let mut guard = slot.lock().unwrap_or_else(PoisonError::into_inner);
    let staged = guard.as_mut().ok_or(ERR_INVALID_HANDLE)?;
    f(staged).map_err(|e| io_status(&e))
}
// @sace-calls remove_fs
/// Takes staged write `h` out of the table; it is dead from now on (a handle of another kind
/// is `ERR_INVALID_HANDLE` and stays live).
fn take_staged(h: i64) -> Result<Staged, i32> {
    let Some(FsHandle::Staged(slot)) = fs_handles::remove_fs(h, FsKind::Staged) else { return Err(ERR_INVALID_HANDLE) };
    slot.lock().unwrap_or_else(PoisonError::into_inner).take().ok_or(ERR_INVALID_HANDLE)
}
// @sace-calls non_negative
// @sace-calls end_of
// @sace-calls with_staged
/// Writes `data` at `offset` of staged write `h`.
///
/// # Errors
///
/// `ERR_INVALID_ARG` / `ERR_LIMIT` for a bad range, `ERR_INVALID_HANDLE`, or the OS status.
pub fn staged_write_at(h: i64, offset: i64, data: &[u8]) -> Result<(), i32> {
    let offset = durable::non_negative(offset)?;
    durable::end_of(offset, data.len())?;
    with_staged(h, |s| s.write_at(offset, data))
}
// @sace-calls with_staged
// @sace-calls append
/// Appends `data` to staged write `h`; the new end is checked with [`durable::end_of`] first.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`, `ERR_LIMIT` when the end overflows a SAL `Int`, or the OS status.
pub fn staged_append(h: i64, data: &[u8]) -> Result<(), i32> {
    with_staged(h, |s| s.append(data))
}
// @sace-calls with_staged
/// Syncs staged write `h` with `strength`.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`, or the sync's OS status.
pub fn staged_sync(h: i64, strength: SyncStrength) -> Result<Achieved, i32> {
    with_staged(h, |s| s.sync(strength))
}
// @sace-calls take_staged
// @sace-calls dir_of
/// Commits staged write `h` into directory `dir` (see [`Staged::commit`]); `h` is dead
/// afterwards whatever the outcome, and its temp file is gone unless the rename happened.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE` for a dead `h` or `dir`, else the [`Staged::commit`] status.
pub fn staged_commit(h: i64, dir: i64) -> Result<Achieved, i32> {
    let staged = take_staged(h)?;
    let dir = match durable::dir_of(dir) {
        Ok(d) => d,
        Err(code) => {
            let _ = staged.abort();
            return Err(code);
        }
    };
    staged.commit(&dir).map_err(|e| io_status(&e))
}
