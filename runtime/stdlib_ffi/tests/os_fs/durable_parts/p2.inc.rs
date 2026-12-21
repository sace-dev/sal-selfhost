// @sace-calls sync_dir_path
// @sace-calls open_dir
// @sace-calls sync_dir
// @sace-calls close_dir
// @sace-calls fail_next_dir_sync_for_test
// @sace-calls dir_sync_fault_guard
// @sace-calls write_atomic
#[test]
fn directory_sync_errors_propagate() {
    let _faults = durable::dir_sync_fault_guard();
    let tmp = TempDir::new("dur_dir");
    let file = tmp.0.join("f");
    fs::write(&file, b"x").expect("write");
    assert!(durable::sync_dir_path(&tmp.0, SyncStrength::PowerLoss).is_ok());
    assert_eq!(durable::sync_dir_path(&tmp.0.join("missing"), SyncStrength::Ordered), Err(ERR_NOT_FOUND));
    assert_eq!(durable::sync_dir_path(&file, SyncStrength::Ordered), Err(ERR_INVALID_ARG));
    assert_eq!(durable::open_dir(&file), Err(ERR_INVALID_ARG));
    let d = durable::open_dir(&tmp.0).expect("open dir");
    durable::fail_next_dir_sync_for_test();
    assert_eq!(durable::sync_dir(d, SyncStrength::PowerLoss), Err(ERR_IO), "injected EIO");
    assert!(durable::sync_dir(d, SyncStrength::PowerLoss).is_ok(), "one injected failure only");
    assert_eq!(durable::close_dir(d), Ok(()));
    assert_eq!(durable::sync_dir(d, SyncStrength::Ordered), Err(ERR_INVALID_HANDLE));
    // `write_atomic` no longer swallows a directory sync failure: the rename happened, the error
    // is still reported.
    durable::fail_next_dir_sync_for_test();
    let err = write_atomic(&file, b"renamed").expect_err("dir sync failure propagates");
    assert_eq!(err.raw_os_error(), Some(libc::EIO));
    assert_eq!(fs::read(&file).ok(), Some(b"renamed".to_vec()));
    // An unreadable (write + search only) directory fails before anything is written.
    let locked = tmp.0.join("locked");
    fs::create_dir(&locked).expect("mkdir");
    fs::write(locked.join("state"), b"old").expect("write");
    fs::set_permissions(&locked, fs::Permissions::from_mode(0o300)).expect("chmod");
    let enforced = fs::read_dir(&locked).is_err();
    let res = write_atomic(&locked.join("state"), b"new");
    fs::set_permissions(&locked, fs::Permissions::from_mode(0o700)).expect("chmod back");
    if enforced {
        assert_eq!(res.map_err(|e| e.kind()), Err(std::io::ErrorKind::PermissionDenied));
        assert_eq!(fs::read(locked.join("state")).ok(), Some(b"old".to_vec()));
        assert_eq!(names(&locked), ["state"], "no temp file");
    } else {
        eprintln!("directory permissions are not enforced here (root?); skipped the unreadable-dir case");
    }
}
// @sace-calls stage
// @sace-calls staged_append
// @sace-calls staged_write_at
// @sace-calls staged_sync
// @sace-calls staged_commit
// @sace-calls staged_abort
#[test]
fn staged_commits_are_synced_placed_and_clean() {
    let tmp = TempDir::new("dur_staged");
    let dest = tmp.0.join("db");
    fs::write(&dest, b"old").expect("write");
    fs::set_permissions(&dest, fs::Permissions::from_mode(0o640)).expect("chmod");
    let other = tmp.0.join("other");
    fs::create_dir(&other).expect("mkdir");
    let d = durable::open_dir(&tmp.0).expect("dir");
    let od = durable::open_dir(&other).expect("other dir");
    // Unsynced: refused and cleaned up.
    let s = staged::stage(&dest).expect("stage");
    staged::staged_append(s, b"new").expect("append");
    assert_eq!(staged::staged_commit(s, d), Err(ERR_INVALID_ARG));
    assert_eq!(staged::staged_abort(s), Err(ERR_INVALID_HANDLE), "commit consumed the handle");
    // Written to after its sync: unsynced again.
    let s = staged::stage(&dest).expect("stage");
    staged::staged_append(s, b"new").expect("append");
    staged::staged_sync(s, SyncStrength::Ordered).expect("sync");
    staged::staged_write_at(s, 0, b"N").expect("write");
    assert_eq!(staged::staged_commit(s, d), Err(ERR_INVALID_ARG));
    // The wrong directory, or a dead one.
    let s = staged::stage(&dest).expect("stage");
    staged::staged_sync(s, SyncStrength::Ordered).expect("sync");
    assert_eq!(staged::staged_commit(s, od), Err(ERR_INVALID_ARG));
    let s = staged::stage(&dest).expect("stage");
    staged::staged_sync(s, SyncStrength::Ordered).expect("sync");
    assert_eq!(staged::staged_commit(s, -5), Err(ERR_INVALID_HANDLE));
    assert_eq!(fs::read(&dest).ok(), Some(b"old".to_vec()));
    assert_eq!(names(&tmp.0), ["db", "other"], "every refused commit removed its temp file");
    // The happy path keeps the destination's permissions.
    let s = staged::stage(&dest).expect("stage");
    staged::staged_append(s, b"hello").expect("append");
    staged::staged_write_at(s, 0, b"J").expect("patch");
    assert_eq!(staged::staged_write_at(s, -1, b"x"), Err(ERR_INVALID_ARG));
    assert_eq!(fs::read(&dest).ok(), Some(b"old".to_vec()), "invisible until committed");
    let want = if durable::POWER_LOSS_CERTIFIED { Achieved::PowerLoss } else { Achieved::Degraded };
    assert_eq!(staged::staged_sync(s, SyncStrength::PowerLoss), Ok(want));
    assert_eq!(staged::staged_commit(s, d), Ok(want));
    assert_eq!(fs::read(&dest).ok(), Some(b"Jello".to_vec()));
    assert_eq!(fs::metadata(&dest).map(|m| m.permissions().mode() & 0o777).ok(), Some(0o640));
    assert_eq!(names(&tmp.0), ["db", "other"]);
    // Abort removes the temp file; a second abort is a stale handle.
    let s = staged::stage(&tmp.0.join("fresh")).expect("stage");
    assert_eq!(names(&tmp.0).len(), 3);
    assert_eq!(staged::staged_abort(s), Ok(()));
    assert_eq!(staged::staged_abort(s), Err(ERR_INVALID_HANDLE));
    assert_eq!(staged::staged_append(s, b"x"), Err(ERR_INVALID_HANDLE));
    assert_eq!(names(&tmp.0), ["db", "other"]);
    assert_eq!(staged::stage(&tmp.0), Err(ERR_INVALID_ARG), "a directory destination");
    assert_eq!(staged::stage(Path::new("/")), Err(ERR_INVALID_ARG), "no file name");
    assert_eq!((durable::close_dir(d), durable::close_dir(od)), (Ok(()), Ok(())));
}
