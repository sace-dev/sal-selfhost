/// Cross-platform positioned exact read (`pread` on Unix, `seek_read` loop on Windows).
pub(crate) fn file_read_exact_at(file: &File, buf: &mut [u8], offset: u64) -> io::Result<()> {
    #[cfg(unix)]
    {
        file.read_exact_at(buf, offset)
    }
    #[cfg(windows)]
    {
        let (mut rest, mut pos) = (buf, offset);
        while !rest.is_empty() {
            match file.seek_read(rest, pos) {
                Ok(0) => return Err(io::Error::from(io::ErrorKind::UnexpectedEof)),
                Ok(n) => {
                    rest = rest.get_mut(n..).unwrap_or_default();
                    pos = pos.checked_add(u64::try_from(n).unwrap_or(u64::MAX)).ok_or_else(|| {
                        io::Error::from(io::ErrorKind::InvalidInput)
                    })?;
                }
                Err(e) if e.kind() == io::ErrorKind::Interrupted => {}
                Err(e) => return Err(e),
            }
        }
        Ok(())
    }
}

/// Cross-platform positioned write-all (`pwrite` on Unix, `seek_write` loop on Windows).
pub(crate) fn file_write_all_at(file: &File, data: &[u8], offset: u64) -> io::Result<()> {
    #[cfg(unix)]
    {
        file.write_all_at(data, offset)
    }
    #[cfg(windows)]
    {
        let (mut rest, mut pos) = (data, offset);
        while !rest.is_empty() {
            match file.seek_write(rest, pos) {
                Ok(0) => return Err(io::Error::from(io::ErrorKind::WriteZero)),
                Ok(n) => {
                    rest = rest.get(n..).unwrap_or_default();
                    pos = pos.checked_add(u64::try_from(n).unwrap_or(u64::MAX)).ok_or_else(|| {
                        io::Error::from(io::ErrorKind::InvalidInput)
                    })?;
                }
                Err(e) if e.kind() == io::ErrorKind::Interrupted => {}
                Err(e) => return Err(e),
            }
        }
        Ok(())
    }
}

/// Cross-platform file/directory identity by path (following or not following symlinks).
pub(crate) fn path_identity(path: &Path, follow_links: bool) -> io::Result<(u64, u64)> {
    #[cfg(unix)]
    {
        let meta = if follow_links { std::fs::metadata(path)? } else { std::fs::symlink_metadata(path)? };
        Ok((meta.dev(), meta.ino()))
    }
    #[cfg(windows)]
    {
        // FILE_FLAG_BACKUP_SEMANTICS (0x0200_0000) permits opening directories;
        // FILE_FLAG_OPEN_REPARSE_POINT (0x0020_0000) prevents following symlinks.
        let flags = if follow_links { 0x0200_0000 } else { 0x0220_0000 };
        let file = OpenOptions::new().read(true).custom_flags(flags).open(path)?;
        super::win_os::file_identity(&file)
    }
}
