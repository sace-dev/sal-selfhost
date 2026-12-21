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
    let raw = dest.as_os_str().as_bytes();
    if raw.ends_with(b"/") || raw.ends_with(b"/.") {
        return Err(refused());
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
    let here = fs::metadata(canon).map(|m| (m.dev(), m.ino()))?;
    let staged_id = fs::symlink_metadata(tmp).map(|m| (m.dev(), m.ino()))?;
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
        Ok(meta) => Ok(meta.is_file().then(|| meta.permissions().mode() & 0o777)),
        Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(None),
        Err(e) => Err(e),
    }
}
