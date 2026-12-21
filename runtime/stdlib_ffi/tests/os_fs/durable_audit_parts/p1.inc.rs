/// The permission bits of `path` (not following a link).
fn mode(path: &Path) -> u32 {
    fs::symlink_metadata(path).map_or(0, |m| m.permissions().mode() & 0o777)
}
/// Sets the permission bits of `path`.
fn chmod(path: &Path, bits: u32) {
    fs::set_permissions(path, fs::Permissions::from_mode(bits)).expect("chmod");
}
// @sace-calls open_dir
// @sace-calls sync_dir_path
// @sace-calls open_file
// @sace-calls stage
#[test]
fn opening_a_fifo_is_refused_at_once_instead_of_hanging() {
    let tmp = TempDir::new("dur_fifo");
    let fifo = tmp.0.join("pipe");
    match Command::new("mkfifo").arg(&fifo).status() {
        Ok(status) if status.success() => {}
        other => {
            eprintln!("mkfifo unavailable ({other:?}); skipped the FIFO case");
            return;
        }
    }
    let (tx, rx) = mpsc::channel();
    let probe = fifo.clone();
    thread::spawn(move || {
        let dir = (durable::open_dir(&probe), durable::sync_dir_path(&probe, SyncStrength::Ordered).map(drop));
        let _ = tx.send((dir, durable::open_file(&probe, false), staged::stage(&probe.join("f"))));
    });
    let got = rx.recv_timeout(Duration::from_secs(10)).expect("opening a FIFO blocked waiting for a writer");
    assert_eq!(got, ((Err(ERR_INVALID_ARG), Err(ERR_INVALID_ARG)), Err(ERR_INVALID_ARG), Err(ERR_INVALID_ARG)));
}
// @sace-calls open_file
// @sace-calls append_all
// @sace-calls close_file
// @sace-calls inode_gate_count
#[test]
fn appends_through_distinct_handles_on_one_file_never_tear() {
    let tmp = TempDir::new("dur_two_handles");
    let path = tmp.0.join("log");
    let a = durable::open_file(&path, true).expect("create");
    fs::hard_link(&path, tmp.0.join("alias")).expect("hard link");
    let b = durable::open_file(&path, false).expect("second handle, same path");
    let c = durable::open_file(&tmp.0.join("alias"), false).expect("third handle, another path");
    let workers: Vec<_> = (0..9_u8)
        .map(|w| {
            let h = [a, b, c][usize::from(w % 3)];
            thread::spawn(move || (0..40_u8).map(|i| durable::append_all(h, &[w, i, w, i, w, i, w, i]).expect("append")).collect::<Vec<i64>>())
        })
        .collect();
    let mut offsets: Vec<i64> = workers.into_iter().flat_map(|t| t.join().expect("worker")).collect();
    offsets.sort_unstable();
    assert_eq!(offsets, (0..360).map(|i| i * 8).collect::<Vec<i64>>(), "every append got its own 8-byte slot");
    let all = fs::read(&path).expect("read back");
    assert_eq!(all.len(), 2880);
    assert!(all.chunks(8).all(|r| r[0] == r[2] && r[1] == r[3] && r[..4] == r[4..]), "a torn record");
    assert_eq!([a, b, c].map(durable::close_file), [Ok(()), Ok(()), Ok(())]);
    // Gates of closed files are pruned instead of piling up.
    for i in 0..200 {
        let h = durable::open_file(&tmp.0.join(format!("g{i}")), true).expect("create");
        assert_eq!(durable::close_file(h), Ok(()));
    }
    assert!(fs_handles::inode_gate_count() < 100, "{} gates kept", fs_handles::inode_gate_count());
}
// @sace-calls open_file
// @sace-calls open_dir
// @sace-calls stage
// @sace-calls staged_commit
#[test]
fn a_handle_of_one_kind_is_invalid_for_every_other_kind() {
    let tmp = TempDir::new("dur_kinds");
    let f = durable::open_file(&tmp.0.join("f"), true).expect("file");
    let d = durable::open_dir(&tmp.0).expect("dir");
    let s = staged::stage(&tmp.0.join("s")).expect("stage");
    for h in [d, s] {
        assert_eq!((durable::read_exact_at(h, 0, 0), durable::write_all_at(h, 0, b"x")), (Err(ERR_INVALID_HANDLE), Err(ERR_INVALID_HANDLE)));
        assert_eq!((durable::append_all(h, b"x"), durable::file_len(h)), (Err(ERR_INVALID_HANDLE), Err(ERR_INVALID_HANDLE)));
        assert_eq!((durable::truncate(h, 0), durable::close_file(h)), (Err(ERR_INVALID_HANDLE), Err(ERR_INVALID_HANDLE)));
        assert_eq!(durable::sync_handle(h, SyncStrength::Ordered), Err(ERR_INVALID_HANDLE));
    }
    for h in [f, s] {
        assert_eq!((durable::sync_dir(h, SyncStrength::Ordered), durable::close_dir(h)), (Err(ERR_INVALID_HANDLE), Err(ERR_INVALID_HANDLE)));
    }
    for h in [f, d] {
        assert_eq!((staged::staged_append(h, b"x"), staged::staged_write_at(h, 0, b"x")), (Err(ERR_INVALID_HANDLE), Err(ERR_INVALID_HANDLE)));
        assert_eq!((staged::staged_sync(h, SyncStrength::Ordered), staged::staged_abort(h)), (Err(ERR_INVALID_HANDLE), Err(ERR_INVALID_HANDLE)));
        assert_eq!(staged::staged_commit(h, d), Err(ERR_INVALID_HANDLE));
    }
    staged::staged_sync(s, SyncStrength::Ordered).expect("sync");
    assert_eq!(staged::staged_commit(s, f), Err(ERR_INVALID_HANDLE), "a File handle is not a Dir");
    assert_eq!(durable::file_len(f), Ok(0), "the wrong-kind calls left the file open");
    assert_eq!((durable::close_file(f), durable::close_dir(d)), (Ok(()), Ok(())));
    assert!(temp_leftovers(&tmp.0).is_empty(), "{:?}", temp_leftovers(&tmp.0));
}
