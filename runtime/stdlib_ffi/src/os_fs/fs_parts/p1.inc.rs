/// Per-process sequence number of atomic-write temp files.
static TMP_SEQ: AtomicU64 = AtomicU64::new(0);
/// Open directory walks: the sorted relative paths of each.
static WALKS: HandleTable<Vec<String>> = HandleTable::new();
/// Temp-name attempts before an atomic write gives up (stale names from a crashed process).
const TMP_ATTEMPTS: u32 = 64;
/// Most entries one walk may list.
pub const MAX_WALK_ENTRIES: usize = 1 << 20;
/// Sets `file`'s permission bits to `mode`, removing temp file `tmp` on failure.
fn widen_temp(tmp: &Path, file: &File, mode: u32) -> io::Result<()> {
    file.set_permissions(Permissions::from_mode(mode)).inspect_err(|_| {
        let _ = fs::remove_file(tmp);
    })
}
// @sace-calls widen_temp
/// Creates a fresh temp file in `dir` with `O_CREAT | O_EXCL` (never reuses an existing file).
///
/// With `keep = Some(mode)` (replacing a regular file) the temp file is created `0o600` and only
/// then set to `mode`, so it is never readable by anyone the replaced file did not admit. With
/// `None` (a new file) it is created `0o666` minus the umask, the default of any new file.
pub(crate) fn create_temp(dir: &Path, keep: Option<u32>) -> io::Result<(PathBuf, File)> {
    let pid = std::process::id();
    let mut last = io::Error::from(io::ErrorKind::AlreadyExists);
    for _ in 0..TMP_ATTEMPTS {
        let seq = TMP_SEQ.fetch_add(1, Ordering::Relaxed);
        let tmp = dir.join(format!(".sal_tmp_{pid}_{seq}"));
        match OpenOptions::new().write(true).create_new(true).mode(if keep.is_some() { 0o600 } else { 0o666 }).open(&tmp) {
            Ok(file) => {
                if let Some(mode) = keep {
                    widen_temp(&tmp, &file, mode)?;
                }
                return Ok((tmp, file));
            }
            Err(e) if e.kind() == io::ErrorKind::AlreadyExists => last = e,
            Err(e) => return Err(e),
        }
    }
    Err(last)
}
// @sace-calls write_atomic_durable
/// Atomically replaces (or creates) `dest` with `data`, synced as `SyncStrength::PowerLoss`:
/// readers see either the old file or the complete new one, a failure before the rename leaves
/// neither a partial destination nor a temp file, and directory sync errors are returned.
///
/// # Errors
///
/// `InvalidInput` when `dest` has no file name or is a directory; otherwise the failing step's
/// OS error (including the directory open or sync).
pub fn write_atomic(dest: &Path, data: &[u8]) -> io::Result<()> {
    write_atomic_durable(dest, data, SyncStrength::PowerLoss).map(drop)
}
// @sace-calls io_status
/// Every entry under directory `root` down to `max_depth` levels (`1` = its direct children),
/// as `/`-joined paths relative to `root`, sorted bytewise. Symbolic links are listed but never
/// followed, and `root` itself must be a real directory (not a link).
///
/// # Errors
///
/// `ERR_NOT_FOUND` / `ERR_PERMISSION` / `ERR_IO` from the OS, `ERR_INVALID_ARG` when `root` is
/// not a directory or a name is not UTF-8, `ERR_LIMIT` past [`MAX_WALK_ENTRIES`] entries.
pub fn walk_sorted(root: &Path, max_depth: usize) -> Result<Vec<String>, i32> {
    let meta = fs::symlink_metadata(root).map_err(|e| ffi_helpers::io_status(&e))?;
    if !meta.is_dir() {
        return Err(ERR_INVALID_ARG);
    }
    let mut found = Vec::new();
    let mut pending = vec![(root.to_path_buf(), String::new(), 0_usize)];
    while let Some((dir, rel, depth)) = pending.pop() {
        if depth >= max_depth {
            continue;
        }
        for entry in fs::read_dir(&dir).map_err(|e| ffi_helpers::io_status(&e))? {
            let entry = entry.map_err(|e| ffi_helpers::io_status(&e))?;
            let name = entry.file_name().into_string().map_err(|_| ERR_INVALID_ARG)?;
            let child = if rel.is_empty() { name } else { format!("{rel}/{name}") };
            // `DirEntry::file_type` does not follow links: a linked directory is not descended.
            if entry.file_type().map_err(|e| ffi_helpers::io_status(&e))?.is_dir() {
                pending.push((entry.path(), child.clone(), depth + 1));
            }
            found.push(child);
            if found.len() > MAX_WALK_ENTRIES {
                return Err(ERR_LIMIT);
            }
        }
    }
    found.sort_unstable();
    Ok(found)
}
// @sace-calls sal_path
// @sace-calls io_status
// @sace-calls put_bytes
/// The bytes of file `path` through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_read_bytes(path: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Some(path)) = (out, ffi_helpers::sal_path(path)) else { return ERR_INVALID_ARG };
    match fs::read(path) {
        Ok(data) => ffi_helpers::put_bytes(out, &data),
        Err(e) => ffi_helpers::io_status(&e),
    }
}
