// @sace-calls stage
// @sace-calls staged_sync
// @sace-calls staged_commit
#[test]
fn staged_writes_from_many_threads_each_land_once() {
    let tmp = Arc::new(TempDir::new("dur_staged_mt"));
    let d = durable::open_dir(&tmp.0).expect("dir");
    let workers: Vec<_> = (0..6)
        .map(|w| {
            let tmp = Arc::clone(&tmp);
            thread::spawn(move || {
                let s = staged::stage(&tmp.0.join(format!("f{w}"))).expect("stage");
                staged::staged_append(s, format!("payload {w}").as_bytes()).expect("append");
                staged::staged_sync(s, SyncStrength::Ordered).expect("sync");
                staged::staged_commit(s, d).expect("commit")
            })
        })
        .collect();
    for t in workers {
        assert_ne!(t.join().expect("worker"), Achieved::Degraded);
    }
    assert_eq!(names(&tmp.0), ["f0", "f1", "f2", "f3", "f4", "f5"]);
    assert_eq!(fs::read(tmp.0.join("f3")).ok(), Some(b"payload 3".to_vec()));
    assert_eq!(durable::close_dir(d), Ok(()));
}
