/// One staged replacement: the temp file, its destination and the destination directory.
pub struct Staged {
    tmp: PathBuf,
    dest: PathBuf,
    file: File,
    parent: (u64, u64),
    synced: Option<(SyncStrength, Achieved)>,
}
/// The directory (`.` for a bare name) and file name of `dest`; `InvalidInput` when `dest` has
/// no file name or names a directory (`..`, a trailing `/` or `/.`).
fn parent_of(dest: &Path) -> io::Result<(&Path, &OsStr)> {
    #[cfg(unix)]
    {
        let raw = dest.as_os_str().as_bytes();
        if raw.ends_with(b"/") || raw.ends_with(b"/.") {
            return Err(refused());
        }
    }
    #[cfg(windows)]
    {
        use std::os::windows::ffi::OsStrExt;
        let wide: Vec<u16> = dest.as_os_str().encode_wide().collect();
        let is_sep = |c: u16| c == u16::from(b'/') || c == u16::from(b'\\');
        let ends_sep = wide.last().copied().is_some_and(is_sep);
        let ends_dot = wide.last().copied() == Some(u16::from(b'.'))
            && wide.len().checked_sub(2).and_then(|i| wide.get(i)).copied().is_some_and(is_sep);
        if ends_sep || ends_dot {
            return Err(refused());
        }
    }
    let name = dest.file_name().ok_or_else(refused)?;
    let dir = match dest.parent() {
        Some(p) if !p.as_os_str().is_empty() => p,
        _ => Path::new("."),
    };
    Ok((dir, name))
}
/// `InvalidInput`, the refusal of a fail-closed check.
fn refused() -> io::Error {
    io::Error::from(io::ErrorKind::InvalidInput)
}
// @sace-calls file_identity
/// `Ok` when `canon` still names directory `parent` and `tmp` still names open temp `file`.
fn still_placed(canon: &Path, parent: (u64, u64), tmp: &Path, file: &File) -> io::Result<()> {
    let here = durable::path_identity(canon, true)?;
    let staged_id = durable::path_identity(tmp, false)?;
    if here != parent || staged_id != durable::file_identity(file)? {
        return Err(refused());
    }
    Ok(())
}
/// The permission bits to carry over from an existing regular-file destination `dest` (never
/// following a link); `None` when it does not exist or is not a regular file.
fn kept_mode(dest: &Path) -> io::Result<Option<u32>> {
    match fs::symlink_metadata(dest) {
        Ok(meta) if meta.is_dir() => Err(refused()),
        #[cfg(unix)]
        Ok(meta) => Ok(meta.is_file().then(|| meta.permissions().mode() & 0o777)),
        #[cfg(not(unix))]
        Ok(_) => Ok(None),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(None),
        Err(e) => Err(e),
    }
}
