// @sace-calls new
// @sace-calls insert
// @sace-calls len
// @sace-calls is_empty
// @sace-calls with
#[test]
fn handles_start_at_one_and_increase() {
    let table = HandleTable::new();
    assert!(table.is_empty());
    let handles: Vec<i64> = (0..5).map(|i| table.insert(format!("v{i}"))).collect();
    assert_eq!(handles, vec![1, 2, 3, 4, 5]);
    assert_eq!(table.len(), 5);
    assert!(!table.is_empty());
    assert_eq!(table.with(3, String::clone).as_deref(), Some("v2"));
}
// @sace-calls default
// @sace-calls insert
// @sace-calls remove
// @sace-calls with
#[test]
fn removed_handles_are_never_reused() {
    let table = HandleTable::default();
    let a = table.insert(10_u32);
    assert_eq!(table.remove(a), Some(10));
    let b = table.insert(20_u32);
    assert_ne!(a, b, "a closed handle must not come back");
    assert!(b > a);
    assert_eq!(table.with(a, |v| *v), None, "the stale handle does not see the new value");
    assert_eq!(table.with(b, |v| *v), Some(20));
}
// @sace-calls insert
// @sace-calls contains
// @sace-calls remove
// @sace-calls with
// @sace-calls with_mut
// @sace-calls len
#[test]
fn double_remove_and_unknown_handles_fail_cleanly() {
    let table = HandleTable::new();
    let h = table.insert(vec![1_u8, 2, 3]);
    assert!(table.contains(h));
    assert_eq!(table.remove(h), Some(vec![1, 2, 3]));
    assert_eq!(table.remove(h), None, "double close");
    assert!(!table.contains(h));
    for bad in [0, -1, i64::MIN, i64::MAX, h + 1] {
        assert_eq!(table.remove(bad), None);
        assert_eq!(table.with(bad, Vec::len), None);
        assert_eq!(table.with_mut(bad, Vec::clear), None);
    }
    let status = table.with(h, |_| ERR_OK).unwrap_or(ERR_INVALID_HANDLE);
    assert_eq!(status, ERR_INVALID_HANDLE);
    assert_eq!(table.len(), 0);
}
// @sace-calls insert
// @sace-calls with_mut
// @sace-calls with
#[test]
fn with_mut_updates_in_place() {
    let table = HandleTable::new();
    let h = table.insert(Vec::<i64>::new());
    for i in 0..4 {
        assert_eq!(table.with_mut(h, |v| v.push(i)), Some(()));
    }
    assert_eq!(table.with(h, |v| v.iter().sum::<i64>()), Some(6));
}
// @sace-calls insert
// @sace-calls with
#[test]
fn a_panicking_closure_does_not_break_the_table() {
    let table = Arc::new(HandleTable::new());
    let h = table.insert(1_i32);
    let worker = Arc::clone(&table);
    let joined = thread::spawn(move || worker.with(h, |_| -> i32 { panic!("closure panic") })).join();
    assert!(joined.is_err(), "the closure panicked under the lock");
    assert_eq!(table.with(h, |v| *v), Some(1), "poisoning is recovered");
    assert_eq!(table.insert(2), h + 1);
}
