// @sace-calls sal_path
// @sace-calls io_status
// @sace-calls put_str
/// The UTF-8 text of file `path` through `out` (`ERR_INVALID_ARG` if it is not UTF-8).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_read_text(path: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Some(path)) = (out, ffi_helpers::sal_path(path)) else { return ERR_INVALID_ARG };
    match fs::read(path).map(String::from_utf8) {
        Ok(Ok(text)) => ffi_helpers::put_str(out, &text),
        Ok(Err(_)) => ERR_INVALID_ARG,
        Err(e) => ffi_helpers::io_status(&e),
    }
}
// @sace-calls sal_path
// @sace-calls write_atomic
// @sace-calls io_status
/// Atomically replaces file `path` with the SAL `Bytes` `data` (see [`write_atomic`]).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_write_atomic(path: i64, data: i64) -> i32 {
    let (Some(path), Some(data)) = (ffi_helpers::sal_path(path), read_sal_bytes(data)) else { return ERR_INVALID_ARG };
    write_atomic(&path, &data).map_or_else(|e| ffi_helpers::io_status(&e), |()| ERR_OK)
}
// @sace-calls sal_path
// @sace-calls write_atomic
// @sace-calls io_status
/// Atomically replaces file `path` with the SAL `String` `text` (see [`write_atomic`]).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_write_text_atomic(path: i64, text: i64) -> i32 {
    let (Some(path), Some(text)) = (ffi_helpers::sal_path(path), read_sal_str(text)) else { return ERR_INVALID_ARG };
    write_atomic(&path, text.as_bytes()).map_or_else(|e| ffi_helpers::io_status(&e), |()| ERR_OK)
}
// @sace-calls sal_path
/// `1` if `path` exists (following links), else `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_exists(path: i64) -> i64 {
    i64::from(ffi_helpers::sal_path(path).is_some_and(|p| fs::metadata(p).is_ok()))
}
// @sace-calls sal_path
/// `1` if `path` is a regular file (following links), else `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_is_file(path: i64) -> i64 {
    i64::from(ffi_helpers::sal_path(path).is_some_and(|p| fs::metadata(p).is_ok_and(|m| m.is_file())))
}
// @sace-calls sal_path
/// `1` if `path` is a directory (following links), else `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_is_dir(path: i64) -> i64 {
    i64::from(ffi_helpers::sal_path(path).is_some_and(|p| fs::metadata(p).is_ok_and(|m| m.is_dir())))
}
// @sace-calls sal_path
// @sace-calls io_status
/// The byte size of regular file `path` through `out` (`ERR_INVALID_ARG` for a non-file).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_file_size(path: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Some(path)) = (out, ffi_helpers::sal_path(path)) else { return ERR_INVALID_ARG };
    match fs::metadata(path) {
        Ok(meta) if meta.is_file() => i64::try_from(meta.len()).map_or(ERR_LIMIT, |len| {
            *out = len;
            ERR_OK
        }),
        Ok(_) => ERR_INVALID_ARG,
        Err(e) => ffi_helpers::io_status(&e),
    }
}
// @sace-calls sal_path
// @sace-calls io_status
// @sace-calls status
/// Creates directory `path` and every missing parent (an existing directory is `ERR_OK`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_mkdir_all(path: i64) -> i32 {
    let Some(path) = ffi_helpers::sal_path(path) else { return ERR_INVALID_ARG };
    ffi_helpers::status(fs::create_dir_all(path).map_err(|e| ffi_helpers::io_status(&e)))
}
// @sace-calls sal_path
// @sace-calls io_status
// @sace-calls status
/// Removes file (or symbolic link) `path`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_remove_file(path: i64) -> i32 {
    let Some(path) = ffi_helpers::sal_path(path) else { return ERR_INVALID_ARG };
    ffi_helpers::status(fs::remove_file(path).map_err(|e| ffi_helpers::io_status(&e)))
}
// @sace-calls sal_path
// @sace-calls io_status
// @sace-calls status
/// Removes directory `path` with all its contents, never following links (a link is removed,
/// not its target). A filesystem root is refused with `ERR_INVALID_ARG`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_remove_dir_all(path: i64) -> i32 {
    let Some(path) = ffi_helpers::sal_path(path).filter(|p| p.parent().is_some()) else { return ERR_INVALID_ARG };
    ffi_helpers::status(fs::remove_dir_all(path).map_err(|e| ffi_helpers::io_status(&e)))
}
// @sace-calls put_str
/// The system temp directory through `out` (`ERR_INVALID_ARG` if it is not UTF-8).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_fs_temp_dir(out: Option<&mut i64>) -> i32 {
    let Some(out) = out else { return ERR_INVALID_ARG };
    std::env::temp_dir().to_str().map_or(ERR_INVALID_ARG, |dir| ffi_helpers::put_str(out, dir))
}
