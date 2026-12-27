// @sace-calls file_of
// @sace-calls non_negative
// @sace-calls end_of
/// Exactly `len` bytes of file `h` starting at `offset`.
///
/// # Errors
///
/// `ERR_INVALID_ARG` for a negative argument, `ERR_LIMIT` past [`MAX_READ_BYTES`] or when the
/// buffer cannot be allocated, `ERR_EOF` when the range crosses end-of-file, else the read's OS
/// status.
pub fn read_exact_at(h: i64, offset: i64, len: i64) -> Result<Vec<u8>, i32> {
    let (offset, len) = (non_negative(offset)?, non_negative(len)?);
    if len > MAX_READ_BYTES {
        return Err(ERR_LIMIT);
    }
    let len = usize::try_from(len).map_err(|_| ERR_LIMIT)?;
    let end = end_of(offset, len)?;
    let of = file_of(h)?;
    if of.file.metadata().map_err(|e| io_status(&e))?.len() < end {
        return Err(ERR_EOF);
    }
    let mut buf = Vec::new();
    buf.try_reserve_exact(len).map_err(|_| ERR_LIMIT)?;
    buf.resize(len, 0_u8);
    match file_read_exact_at(&of.file, &mut buf, offset) {
        Ok(()) => Ok(buf),
        Err(e) if e.kind() == io::ErrorKind::UnexpectedEof => Err(ERR_EOF),
        Err(e) => Err(io_status(&e)),
    }
}
// @sace-calls file_of
// @sace-calls non_negative
// @sace-calls end_of
/// Writes all of `data` to file `h` at `offset` (extending the file when needed).
///
/// # Errors
///
/// `ERR_INVALID_ARG` for a negative offset, `ERR_LIMIT` when the end overflows, else the OS status.
pub fn write_all_at(h: i64, offset: i64, data: &[u8]) -> Result<(), i32> {
    let offset = non_negative(offset)?;
    end_of(offset, data.len())?;
    let of = file_of(h)?;
    let _gate = of.gate.lock().unwrap_or_else(PoisonError::into_inner);
    file_write_all_at(&of.file, data, offset).map_err(|e| io_status(&e))
}
// @sace-calls file_of
// @sace-calls end_of
// @sace-calls sal_len
/// Appends all of `data` to file `h` and returns the offset it starts at.
///
/// # Errors
///
/// `ERR_LIMIT` when the end overflows, else the OS status.
pub fn append_all(h: i64, data: &[u8]) -> Result<i64, i32> {
    let of = file_of(h)?;
    let _gate = of.gate.lock().unwrap_or_else(PoisonError::into_inner);
    let start = of.file.metadata().map_err(|e| io_status(&e))?.len();
    end_of(start, data.len())?;
    file_write_all_at(&of.file, data, start).map_err(|e| io_status(&e))?;
    sal_len(start)
}
// @sace-calls file_of
// @sace-calls non_negative
/// Truncates (or zero-extends) file `h` to `len` bytes.
///
/// # Errors
///
/// `ERR_INVALID_ARG` for a negative length, else the OS status.
pub fn truncate(h: i64, len: i64) -> Result<(), i32> {
    let len = non_negative(len)?;
    let of = file_of(h)?;
    let _gate = of.gate.lock().unwrap_or_else(PoisonError::into_inner);
    of.file.set_len(len).map_err(|e| io_status(&e))
}
// @sace-calls file_of
// @sace-calls sal_len
/// The current length of file `h`.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`, or the `fstat` status.
pub fn file_len(h: i64) -> Result<i64, i32> {
    sal_len(file_of(h)?.file.metadata().map_err(|e| io_status(&e))?.len())
}
// @sace-calls file_of
// @sace-calls sync_file
/// Syncs file `h` with `strength` (see [`sync_file`]).
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`, or the sync's OS status.
pub fn sync_handle(h: i64, strength: SyncStrength) -> Result<Achieved, i32> {
    sync_file(&file_of(h)?.file, strength).map_err(|e| io_status(&e))
}
// @sace-calls open_dir_file
// @sace-calls insert_fs
/// Opens directory `path` and returns its handle.
///
/// # Errors
///
/// The open status, `ERR_INVALID_ARG` for a non-directory, `ERR_LIMIT` on handle exhaustion.
pub fn open_dir(path: &Path) -> Result<i64, i32> {
    let dir = open_dir_file(path).map_err(|e| io_status(&e))?;
    fs_handles::insert_fs(FsHandle::Dir(Arc::new(dir)))
}
