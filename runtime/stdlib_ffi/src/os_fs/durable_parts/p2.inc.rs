// @sace-calls achieved_for
/// Syncs open directory `dir` with `strength` (honouring [`fail_next_dir_sync_for_test`]).
/// A directory is always synced with `sync_all` (`fsync` / `F_FULLFSYNC`): `fdatasync` may
/// skip the metadata that holds its entries. The result is still reported for `strength`.
///
/// # Errors
///
/// The sync's OS error, or an injected `EIO`.
pub fn sync_dir_file(dir: &File, strength: SyncStrength) -> io::Result<Achieved> {
    if FAIL_DIR_SYNCS.with(|n| n.replace(n.get().saturating_sub(1))) > 0 {
        return Err(io::Error::from_raw_os_error(libc::EIO));
    }
    dir.sync_all()?;
    Ok(achieved_for(strength, POWER_LOSS_CERTIFIED, DATA_SYNC_IS_FULL))
}
/// Opens directory `path` (following links) for syncing; a non-directory is `InvalidInput`.
/// The open is `O_NONBLOCK`, so a FIFO is refused at once instead of waiting for a writer.
///
/// # Errors
///
/// The open / metadata error, or `InvalidInput` when `path` is not a directory.
pub fn open_dir_file(path: &Path) -> io::Result<File> {
    let dir = OpenOptions::new().read(true).custom_flags(libc::O_NONBLOCK).open(path)?;
    if !dir.metadata()?.is_dir() {
        return Err(io::Error::from(io::ErrorKind::InvalidInput));
    }
    Ok(dir)
}
/// The `(device, inode)` identity of an open file or directory.
///
/// # Errors
///
/// The `fstat` error.
pub fn file_identity(file: &File) -> io::Result<(u64, u64)> {
    file.metadata().map(|m| (m.dev(), m.ino()))
}
/// One open `File` handle: the descriptor and the mutation gate it shares with every other open
/// handle on the same file (see [`fs_handles::inode_gate`]).
pub struct OpenFile {
    file: File,
    gate: Arc<Mutex<()>>,
}
// @sace-calls open_file_of
/// The live file of handle `h` (shared out as an `Arc`, so I/O never runs under the table lock).
fn file_of(h: i64) -> Result<Arc<OpenFile>, i32> {
    fs_handles::open_file_of(h)
}
// @sace-calls open_dir_of
/// The live directory of handle `h`.
pub(crate) fn dir_of(h: i64) -> Result<Arc<File>, i32> {
    fs_handles::open_dir_of(h)
}
/// A non-negative SAL `Int` as `u64`.
pub(crate) fn non_negative(v: i64) -> Result<u64, i32> {
    u64::try_from(v).map_err(|_| ERR_INVALID_ARG)
}
/// `offset + len` as a file position that still fits in a SAL `Int`.
pub(crate) fn end_of(offset: u64, len: usize) -> Result<u64, i32> {
    let end = u64::try_from(len).ok().and_then(|l| offset.checked_add(l)).ok_or(ERR_LIMIT)?;
    if i64::try_from(end).is_err() { Err(ERR_LIMIT) } else { Ok(end) }
}
/// A file length as a SAL `Int`.
fn sal_len(len: u64) -> Result<i64, i32> {
    i64::try_from(len).map_err(|_| ERR_LIMIT)
}
// @sace-calls io_status
// @sace-calls inode_gate
// @sace-calls insert_fs
/// Opens regular file `path` read-write (never truncating, `O_NONBLOCK`) and returns its handle;
/// `create` also creates a missing file. A directory, FIFO or device is `ERR_INVALID_ARG`.
///
/// # Errors
///
/// The open error as a [`crate::handles`] status, or `ERR_LIMIT` on handle exhaustion.
pub fn open_file(path: &Path, create: bool) -> Result<i64, i32> {
    let mut opts = OpenOptions::new();
    opts.read(true).write(true).create(create).truncate(false).custom_flags(libc::O_NONBLOCK);
    let file = opts.open(path).map_err(|e| io_status(&e))?;
    let meta = file.metadata().map_err(|e| io_status(&e))?;
    if !meta.is_file() {
        return Err(ERR_INVALID_ARG);
    }
    let gate = fs_handles::inode_gate((meta.dev(), meta.ino()));
    fs_handles::insert_fs(FsHandle::File(Arc::new(OpenFile { file, gate })))
}
// @sace-calls remove_fs
/// Closes file `h`; a stale or double close (or a handle of another kind) is `ERR_INVALID_HANDLE`.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE`.
pub fn close_file(h: i64) -> Result<(), i32> {
    fs_handles::remove_fs(h, FsKind::File).map(drop).ok_or(ERR_INVALID_HANDLE)
}
