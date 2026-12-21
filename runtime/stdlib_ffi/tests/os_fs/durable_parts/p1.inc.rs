/// Entries of `dir` (names), sorted.
fn names(dir: &Path) -> Vec<String> {
    let mut all: Vec<String> = fs::read_dir(dir).map(|rd| rd.filter_map(Result::ok).map(|e| e.file_name().to_string_lossy().into_owned()).collect()).unwrap_or_default();
    all.sort();
    all
}
// @sace-calls achieved_for
// @sace-calls from_code
#[test]
fn achieved_durability_is_never_overstated() {
    use SyncStrength::{Ordered, PowerLoss};
    assert_eq!(achieved_for(PowerLoss, true, false), Achieved::PowerLoss, "Linux fsync");
    assert_eq!(achieved_for(PowerLoss, true, true), Achieved::PowerLoss, "Apple F_FULLFSYNC");
    assert_eq!(achieved_for(PowerLoss, false, false), Achieved::Degraded, "uncertified target");
    assert_eq!(achieved_for(Ordered, true, false), Achieved::Ordered, "Linux fdatasync");
    assert_eq!(achieved_for(Ordered, true, true), Achieved::PowerLoss, "Apple sync_data is F_FULLFSYNC");
    assert_eq!(achieved_for(Ordered, false, false), Achieved::Ordered);
    assert!(Achieved::Degraded < Achieved::Ordered && Achieved::Ordered < Achieved::PowerLoss);
    assert_eq!([Achieved::Ordered.code(), Achieved::PowerLoss.code(), Achieved::Degraded.code()], [0, 1, 2]);
    assert_eq!((SyncStrength::from_code(0), SyncStrength::from_code(1), SyncStrength::from_code(2)), (Some(Ordered), Some(PowerLoss), None));
    let certified = cfg!(any(target_os = "linux", target_os = "android", target_vendor = "apple"));
    assert_eq!(durable::POWER_LOSS_CERTIFIED, certified);
}
// @sace-calls open_file
// @sace-calls write_all_at
// @sace-calls read_exact_at
// @sace-calls file_len
// @sace-calls close_file
#[test]
fn positioned_io_is_exact_and_fails_closed() {
    let tmp = TempDir::new("dur_pos");
    let path = tmp.0.join("wal");
    assert_eq!(durable::open_file(&path, false), Err(ERR_NOT_FOUND));
    let h = durable::open_file(&path, true).expect("create");
    durable::write_all_at(h, 0, b"0123456789").expect("write");
    durable::write_all_at(h, 3, b"abc").expect("overlap");
    durable::write_all_at(h, 8, b"XYZW").expect("overlap the end");
    assert_eq!(durable::read_exact_at(h, 0, 12), Ok(b"012abc67XYZW".to_vec()));
    assert_eq!(durable::read_exact_at(h, 12, 0), Ok(Vec::new()));
    assert_eq!(durable::read_exact_at(h, 10, 3), Err(ERR_EOF), "short read past the end");
    assert_eq!(durable::read_exact_at(h, 13, 0), Err(ERR_EOF));
    assert_eq!(durable::read_exact_at(h, -1, 1), Err(ERR_INVALID_ARG));
    assert_eq!(durable::read_exact_at(h, 0, -1), Err(ERR_INVALID_ARG));
    assert_eq!(durable::read_exact_at(h, 0, (1 << 30) + 1), Err(ERR_LIMIT));
    assert_eq!(durable::read_exact_at(h, i64::MAX, 1), Err(ERR_LIMIT), "offset + len overflows");
    assert_eq!(durable::write_all_at(h, i64::MAX, b"x"), Err(ERR_LIMIT));
    assert_eq!(durable::write_all_at(h, -4, b"x"), Err(ERR_INVALID_ARG));
    durable::write_all_at(h, 20, b"!").expect("past the end leaves a hole");
    assert_eq!(durable::file_len(h), Ok(21));
    assert_eq!(durable::read_exact_at(h, 12, 9), Ok(b"\0\0\0\0\0\0\0\0!".to_vec()));
    assert_eq!(fs::read(&path).ok().map(|d| d.len()), Some(21));
    durable::truncate(h, 4).expect("shrink");
    assert_eq!(durable::read_exact_at(h, 0, 5), Err(ERR_EOF));
    assert_eq!(durable::truncate(h, -1), Err(ERR_INVALID_ARG));
    let want = if durable::POWER_LOSS_CERTIFIED { Achieved::PowerLoss } else { Achieved::Degraded };
    assert_eq!(durable::sync_handle(h, SyncStrength::PowerLoss), Ok(want));
    assert!(durable::sync_handle(h, SyncStrength::Ordered).is_ok());
    assert_eq!(durable::close_file(h), Ok(()));
    assert_eq!(durable::close_file(h), Err(ERR_INVALID_HANDLE), "double close");
    assert_eq!(durable::read_exact_at(h, 0, 1), Err(ERR_INVALID_HANDLE));
    assert_eq!(durable::open_file(&tmp.0, true), Err(ERR_INVALID_ARG), "a directory is not a file");
    assert_eq!(fs::read(&path).ok(), Some(b"012a".to_vec()));
}
// @sace-calls open_file
// @sace-calls append_all
// @sace-calls read_exact_at
#[test]
fn concurrent_appends_never_interleave() {
    let tmp = TempDir::new("dur_append");
    let h = durable::open_file(&tmp.0.join("log"), true).expect("create");
    let workers: Vec<_> = (0..8_u8)
        .map(|w| {
            thread::spawn(move || (0..50_u8).map(|i| durable::append_all(h, &[w, i, w, i, w, i, w, i]).expect("append")).collect::<Vec<i64>>())
        })
        .collect();
    let mut offsets: Vec<i64> = workers.into_iter().flat_map(|t| t.join().expect("worker")).collect();
    offsets.sort_unstable();
    assert_eq!(offsets, (0..400).map(|i| i * 8).collect::<Vec<i64>>(), "every append got its own 8-byte slot");
    let all = durable::read_exact_at(h, 0, 3200).expect("read back");
    assert!(all.chunks(8).all(|r| r[0] == r[2] && r[1] == r[3] && r[..4] == r[4..]), "a torn record");
    assert_eq!(durable::close_file(h), Ok(()));
}
// @sace-calls sal_std_fs_file_open
// @sace-calls sal_std_fs_file_read_exact_at
// @sace-calls sal_std_fs_dir_open
// @sace-calls sal_std_fs_dir_sync_path
// @sace-calls sal_std_fs_stage
// @sace-calls sal_std_fs_write_atomic_durable
#[test]
fn exports_check_out_slots_and_codes_first() {
    let tmp = TempDir::new("dur_ffi");
    let path = tmp.0.join("f");
    assert_eq!(sal_std_fs_file_open(sal_p(&path), 1, None), ERR_INVALID_ARG);
    assert!(!path.exists(), "a null out slot opens nothing");
    assert_eq!(sal_std_fs_stage(sal_p(&path), None), ERR_INVALID_ARG);
    assert_eq!(sal_std_fs_dir_open(sal_p(&tmp.0), None), ERR_INVALID_ARG);
    assert!(names(&tmp.0).is_empty(), "{:?}", names(&tmp.0));
    let h = with_out(|out| sal_std_fs_file_open(sal_p(&path), 1, out)).expect("open");
    durable::write_all_at(h, 0, b"abc").expect("write");
    let back = with_out(|out| sal_std_fs_file_read_exact_at(h, 1, 2, out)).ok().and_then(read_sal_bytes);
    assert_eq!(back.as_deref(), Some(&b"bc"[..]));
    assert_eq!(with_out(|out| sal_std_fs_file_read_exact_at(h, 2, 2, out)), Err(ERR_EOF));
    assert_eq!(durable::close_file(h), Ok(()));
    assert_eq!(with_out(|out| sal_std_fs_dir_sync_path(sal_p(&tmp.0), 7, out)), Err(ERR_INVALID_ARG), "bad strength");
    assert_eq!(with_out(|out| sal_std_fs_write_atomic_durable(sal_p(&path), sal_bytes(b"x"), -1, out)), Err(ERR_INVALID_ARG));
    assert_eq!(with_out(|out| sal_std_fs_write_atomic_durable(sal_str(""), sal_bytes(b"x"), 0, out)), Err(ERR_INVALID_ARG));
    assert_eq!(with_out(|out| sal_std_fs_write_atomic_durable(sal_p(&path), -9, 0, out)), Err(ERR_INVALID_ARG));
    let code = with_out(|out| sal_std_fs_write_atomic_durable(sal_p(&path), sal_bytes(b"new"), 1, out));
    assert_eq!(code, Ok(if durable::POWER_LOSS_CERTIFIED { 1 } else { 2 }));
    assert_eq!(fs::read(&path).ok(), Some(b"new".to_vec()));
}
