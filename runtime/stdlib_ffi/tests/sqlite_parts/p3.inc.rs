#[test]
fn jit_registry_lists_every_sqlite_export_once() {
    let names: Vec<&str> = sal_stdlib_ffi::stdlib_jit_symbols().iter().map(|(n, _)| *n).collect();
    let ours: Vec<&str> = names.iter().copied().filter(|n| n.starts_with("sal_std_sqlite_")).collect();
    assert_eq!(ours.len(), 29, "{ours:?}");
    for n in &ours {
        assert_eq!(names.iter().filter(|m| *m == n).count(), 1, "{n} is registered once");
    }
    assert!(sal_stdlib_ffi::stdlib_jit_symbols().iter().all(|(_, p)| !p.is_null()));
}
