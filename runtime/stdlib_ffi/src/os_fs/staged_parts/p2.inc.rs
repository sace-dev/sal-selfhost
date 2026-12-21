impl Staged {
    // @sace-calls parent_of
    // @sace-calls open_dir_file
    // @sace-calls file_identity
    // @sace-calls kept_mode
    // @sace-calls create_temp
    // @sace-calls still_placed
    /// Stages a replacement of `dest` and returns it with the open destination directory. The
    /// directory is canonicalized and opened first, so an unreadable directory fails before
    /// anything is written. A replaced regular file's permission bits carry over to the temp
    /// file, which never has wider permissions than the file it replaces.
    ///
    /// # Errors
    ///
    /// `InvalidInput` when `dest` has no file name or is a directory, or when the directory was
    /// swapped while staging (the temp file is removed); otherwise the failing OS error.
    pub fn create(dest: &Path) -> io::Result<(Self, File)> {
        let (dir_path, name) = parent_of(dest)?;
        let canon = fs::canonicalize(dir_path)?;
        let dir = durable::open_dir_file(&canon)?;
        let parent = durable::file_identity(&dir)?;
        let dest = canon.join(name);
        let (tmp, file) = create_temp(&canon, kept_mode(&dest)?)?;
        if let Err(e) = still_placed(&canon, parent, &tmp, &file) {
            let _ = fs::remove_file(&tmp);
            return Err(e);
        }
        Ok((Self { tmp, dest, file, parent, synced: None }, dir))
    }

    /// Writes all of `data` at `offset` of the temp file (it is unsynced again afterwards).
    ///
    /// # Errors
    ///
    /// The write's OS error.
    pub fn write_at(&mut self, offset: u64, data: &[u8]) -> io::Result<()> {
        self.synced = None;
        self.file.write_all_at(data, offset)
    }

    // @sace-calls end_of
    // @sace-calls write_at
    /// Appends all of `data` to the temp file.
    ///
    /// # Errors
    ///
    /// `EFBIG` (`ERR_LIMIT`) when the new end would not fit in a SAL `Int` (nothing is written),
    /// else the `fstat` or write error.
    pub fn append(&mut self, data: &[u8]) -> io::Result<()> {
        let end = self.file.metadata()?.len();
        durable::end_of(end, data.len()).map_err(|_| io::Error::from_raw_os_error(libc::EFBIG))?;
        self.write_at(end, data)
    }

    // @sace-calls sync_file
    /// Syncs the temp file with `strength`; the directory is later synced with the same strength.
    ///
    /// # Errors
    ///
    /// The sync's OS error (the write stays unsynced).
    pub fn sync(&mut self, strength: SyncStrength) -> io::Result<Achieved> {
        let achieved = durable::sync_file(&self.file, strength)?;
        self.synced = Some((strength, achieved));
        Ok(achieved)
    }

    // @sace-calls file_identity
    /// The last sync, when the temp file is synced and both `dir` and the destination's
    /// canonical directory (looked up by path again) are still the directory staged into.
    fn commit_check(&self, dir: &File) -> io::Result<(SyncStrength, Achieved)> {
        let sync = self.synced.ok_or_else(refused)?;
        let here = fs::metadata(self.dest.parent().ok_or_else(refused)?).map(|m| (m.dev(), m.ino()))?;
        if durable::file_identity(dir)? != self.parent || here != self.parent {
            return Err(refused());
        }
        Ok(sync)
    }

    // @sace-calls commit_check
    // @sace-calls abort
    // @sace-calls sync_dir_file
    /// Renames the synced temp file over the destination and syncs `dir`; returns the weaker of
    /// the file's and the directory's achieved durability.
    ///
    /// # Errors
    ///
    /// `InvalidInput` when unsynced or when `dir` is not the destination's directory (the temp
    /// file is removed), the rename error (temp removed), or the directory sync error.
    pub fn commit(self, dir: &File) -> io::Result<Achieved> {
        let (strength, file_achieved) = match self.commit_check(dir) {
            Ok(sync) => sync,
            Err(e) => {
                let _ = self.abort();
                return Err(e);
            }
        };
        let Self { tmp, dest, file, .. } = self;
        drop(file);
        if let Err(e) = fs::rename(&tmp, &dest) {
            let _ = fs::remove_file(&tmp);
            return Err(e);
        }
        Ok(file_achieved.min(durable::sync_dir_file(dir, strength)?))
    }

    /// Closes and removes the temp file (already gone is fine).
    ///
    /// # Errors
    ///
    /// The removal error other than `NotFound`.
    pub fn abort(self) -> io::Result<()> {
        drop(self.file);
        match fs::remove_file(&self.tmp) {
            Err(e) if e.kind() == io::ErrorKind::NotFound => Ok(()),
            other => other,
        }
    }
}
