// @sace-calls stage
// @sace-calls staged_append
// @sace-calls staged_sync
// @sace-calls staged_commit
// @sace-calls staged_abort
// @sace-calls write_atomic
#[test]
fn a_staged_write_stays_in_the_canonical_directory_it_started_in() {
    let tmp = TempDir::new("dur_canon");
    let (a, b, cur) = (tmp.0.join("a"), tmp.0.join("b"), tmp.0.join("cur"));
    fs::create_dir(&a).expect("mkdir a");
    fs::create_dir(&b).expect("mkdir b");
    symlink(&a, &cur).expect("link");
    let d = durable::open_dir(&a).expect("dir a");
    let s = staged::stage(&cur.join("db")).expect("stage through the link");
    fs::remove_file(&cur).expect("unlink");
    symlink(&b, &cur).expect("retarget the link");
    staged::staged_append(s, b"payload").expect("append");
    staged::staged_sync(s, SyncStrength::Ordered).expect("sync");
    assert!(staged::staged_commit(s, d).is_ok(), "the commit lands where the write was staged");
    assert_eq!(fs::read(a.join("db")).ok(), Some(b"payload".to_vec()));
    assert_eq!(fs::read_dir(&b).map(Iterator::count).ok(), Some(0), "nothing reached the new link target");
    let s = staged::stage(&cur.join("db2")).expect("stage into b");
    fs::remove_file(&cur).expect("unlink");
    symlink(&a, &cur).expect("retarget the link back");
    assert_eq!(staged::staged_abort(s), Ok(()));
    assert!(temp_leftovers(&a).is_empty() && temp_leftovers(&b).is_empty(), "{:?} {:?}", temp_leftovers(&a), temp_leftovers(&b));
    for bad in ["db/", "db/.", "new/", "."] {
        assert_eq!(staged::stage(&a.join(bad)), Err(ERR_INVALID_ARG), "{bad}");
        assert!(write_atomic(&a.join(bad), b"x").is_err(), "{bad}");
    }
    assert!(!a.join("new").exists() && temp_leftovers(&a).is_empty());
    assert_eq!(durable::close_dir(d), Ok(()));
}
// @sace-calls stage
// @sace-calls staged_abort
// @sace-calls write_atomic
// @sace-calls mode
// @sace-calls chmod
#[test]
fn replacement_temps_start_private_and_links_never_lend_permissions() {
    let tmp = TempDir::new("dur_perms");
    let secret = tmp.0.join("secret");
    fs::write(&secret, b"s").expect("write");
    for bits in [0o600, 0o640, 0o400] {
        chmod(&secret, bits);
        let s = staged::stage(&secret).expect("stage");
        let temps = temp_leftovers(&tmp.0);
        assert_eq!(temps.len(), 1, "{temps:?}");
        assert_eq!(mode(&tmp.0.join(&temps[0])), bits, "the temp file has the replaced file's bits");
        assert_eq!(staged::staged_abort(s), Ok(()));
    }
    let target = tmp.0.join("target");
    fs::write(&target, b"t").expect("write");
    chmod(&target, 0o604);
    let link = tmp.0.join("link");
    symlink(&target, &link).expect("symlink");
    write_atomic(&link, b"new").expect("replace the link");
    write_atomic(&tmp.0.join("fresh"), b"f").expect("a new file");
    assert!(fs::symlink_metadata(&link).is_ok_and(|m| m.is_file()), "the link itself was replaced");
    assert_eq!(mode(&link), mode(&tmp.0.join("fresh")), "a new file's default bits, not the link target's");
    assert_eq!((fs::read(&target).ok(), mode(&target)), (Some(b"t".to_vec()), 0o604), "the target is untouched");
}
// @sace-calls dir_sync_fault_guard
// @sace-calls fail_next_dir_sync_for_test
// @sace-calls sal_std_fs_reset_dir_sync_failures_for_test
// @sace-calls sync_dir
#[test]
fn injected_directory_sync_faults_never_outlive_their_guard() {
    let tmp = TempDir::new("dur_faults");
    let d = durable::open_dir(&tmp.0).expect("dir");
    {
        let _faults = durable::dir_sync_fault_guard();
        durable::fail_next_dir_sync_for_test();
        durable::fail_next_dir_sync_for_test();
        assert_eq!(durable::sync_dir(d, SyncStrength::PowerLoss), Err(ERR_IO));
    }
    assert!(durable::sync_dir(d, SyncStrength::PowerLoss).is_ok(), "the guard cleared the pending fault");
    durable::fail_next_dir_sync_for_test();
    assert_eq!(sal_std_fs_reset_dir_sync_failures_for_test(), ERR_OK);
    assert!(durable::sync_dir(d, SyncStrength::Ordered).is_ok(), "the export cleared it too");
    let unwound = std::panic::catch_unwind(|| {
        let _faults = durable::dir_sync_fault_guard();
        durable::fail_next_dir_sync_for_test();
        panic!("a failing test body");
    });
    assert!(unwound.is_err());
    assert!(durable::sync_dir(d, SyncStrength::Ordered).is_ok(), "cleared while unwinding");
    assert_eq!(durable::close_dir(d), Ok(()));
}
