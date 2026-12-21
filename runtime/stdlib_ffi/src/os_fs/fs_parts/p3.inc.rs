// @sace-calls sal_path
// @sace-calls walk_sorted
// @sace-calls insert
/// Walks `root` (see [`walk_sorted`]) and stores the listing under a fresh handle in `out`;
/// close it with [`sal_std_fs_walk_close`].
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_walk_open(root: i64, max_depth: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Some(root), Ok(depth)) = (out, ffi_helpers::sal_path(root), usize::try_from(max_depth)) else { return ERR_INVALID_ARG };
    match walk_sorted(&root, depth) {
        Ok(found) => match WALKS.insert(found) {
            0 => ERR_LIMIT,
            handle => {
                *out = handle;
                ERR_OK
            }
        },
        Err(code) => code,
    }
}
// @sace-calls with
/// The number of entries of walk `h`; `-1` for an unknown or closed handle.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_walk_len(h: i64) -> i64 {
    WALKS.with(h, |found| i64::try_from(found.len()).unwrap_or(i64::MAX)).unwrap_or(-1)
}
// @sace-calls with
// @sace-calls put_str
/// Entry `idx` of walk `h` through `out` (`ERR_INVALID_HANDLE` / `ERR_INVALID_ARG`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_walk_get(h: i64, idx: i64, out: Option<&mut i64>) -> i32 {
    let Some(out) = out else { return ERR_INVALID_ARG };
    // Copy the entry out first: the table lock is not held while the runtime allocates.
    let entry = WALKS.with(h, |found| usize::try_from(idx).ok().and_then(|i| found.get(i).cloned()));
    match entry {
        Some(Some(path)) => ffi_helpers::put_str(out, &path),
        Some(None) => ERR_INVALID_ARG,
        None => ERR_INVALID_HANDLE,
    }
}
// @sace-calls remove
/// Closes walk `h`; a stale or double close is `ERR_INVALID_HANDLE`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_walk_close(h: i64) -> i32 {
    WALKS.remove(h).map_or(ERR_INVALID_HANDLE, |_| ERR_OK)
}
// @sace-calls len
/// The number of open walk handles (for leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_open_walk_count() -> i64 {
    i64::try_from(WALKS.len()).unwrap_or(i64::MAX)
}
