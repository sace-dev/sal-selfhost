#[test]
fn run_capture_is_deadlock_free_under_full_pipes() {
    let _guard = serial();
    let base = sal_std_proc_open_count();
    let input: Vec<u8> = (0..140_000_u32).map(|i| b'a' + u8::try_from(i % 26).expect("letter")).collect();
    // The child fills stderr, then stdout (270 000 bytes each, ~4x a pipe buffer) before it
    // reads a single stdin byte, then copies stdin to both: any single-threaded pump that
    // writes stdin first, or drains one stream at a time, blocks forever.
    let script = "head -c 270000 /dev/zero >&2; head -c 270000 /dev/zero; tee /dev/stderr";
    let start = Instant::now();
    let (exit, out, err) = run_capture("sh", &["-c", script], &input, 20_000, 16 * 1024 * 1024).expect("capture");
    assert!(start.elapsed() < Duration::from_secs(15), "{:?}", start.elapsed());
    assert_eq!(exit, 0);
    for (name, stream) in [("stdout", &out), ("stderr", &err)] {
        assert_eq!(stream.len(), 270_000 + input.len(), "{name}");
        assert!(stream.get(..270_000).is_some_and(|z| z.iter().all(|b| *b == 0)), "{name}");
        assert_eq!(stream.get(270_000..), Some(&input[..]), "{name}");
    }
    assert_eq!(sal_std_proc_open_count(), base);
    assert_no_children();
}
#[test]
fn run_capture_timeout_kills_and_reaps_fast() {
    let _guard = serial();
    let base = sal_std_proc_open_count();
    let start = Instant::now();
    assert_eq!(run_capture("sleep", &["60"], b"", 100, 1024), Err(ERR_TIMEOUT));
    let took = start.elapsed();
    assert!(took < Duration::from_millis(500), "timeout kill took {took:?}");
    assert_eq!(sal_std_proc_open_count(), base);
    assert_no_children();
}
#[test]
fn run_capture_caps_output_and_reports_exit_codes() {
    let _guard = serial();
    let base = sal_std_proc_open_count();
    let start = Instant::now();
    assert_eq!(run_capture("head", &["-c", "100000000", "/dev/zero"], b"", 20_000, 65_536), Err(ERR_LIMIT));
    assert!(start.elapsed() < Duration::from_secs(5), "the cap kills the runaway child at once");
    let (exit, out, err) = run_capture("sh", &["-c", "cat; echo oops >&2; exit 7"], b"in\n", 10_000, 1024).expect("capture");
    assert_eq!((exit, out.as_slice(), err.as_slice()), (7, &b"in\n"[..], &b"oops\n"[..]));
    let (exit, out, _) = run_capture("sh", &["-c", "kill -9 $$"], b"", 10_000, 1024).expect("capture");
    assert_eq!((exit, out.len()), (137, 0), "signal death is 128 + signal");
    let (exit, _, _) = run_capture("true", &[], &vec![1; 300_000], 10_000, 1024).expect("unread stdin is fine");
    assert_eq!(exit, 0);
    assert_eq!(run_capture("/nonexistent/sal-w2c-missing", &[], b"", 1000, 1024), Err(ERR_NOT_FOUND));
    for bad_cap in [0, -1, (1 << 30) + 1] {
        assert_eq!(run_capture("true", &[], b"", 1000, bad_cap), Err(ERR_INVALID_ARG), "cap {bad_cap}");
    }
    assert_eq!(sal_std_proc_open_count(), base);
    assert_no_children();
}
#[test]
fn child_lifecycle_never_leaks_zombies() {
    let _guard = serial();
    let base = sal_std_proc_open_count();
    let a = args(&["60"]);
    let (status, child) = call(|o| sal_std_proc_spawn(text("sleep"), a, o));
    assert_eq!(status, ERR_OK);
    assert_eq!(call(|o| sal_std_proc_try_wait(child, o)).0, ERR_TIMEOUT, "still running");
    let start = Instant::now();
    assert_eq!(call(|o| sal_std_proc_wait(child, 50, o)).0, ERR_TIMEOUT);
    assert!(start.elapsed() >= Duration::from_millis(45) && start.elapsed() < Duration::from_secs(2));
    assert_eq!(sal_std_proc_kill(child), ERR_OK);
    assert_eq!(call(|o| sal_std_proc_try_wait(child, o)), (ERR_OK, 137));
    assert_eq!(sal_std_proc_kill(child), ERR_OK, "killing a reaped child is a no-op");
    assert_eq!(sal_std_proc_close(child), ERR_OK);
    assert_eq!(sal_std_proc_close(child), ERR_INVALID_HANDLE, "double close");
    let (_, running) = call(|o| sal_std_proc_spawn(text("sleep"), a, o));
    assert_eq!(child_processes().len(), 1);
    assert_eq!(sal_std_proc_close(running), ERR_OK, "close kills and reaps a running child");
    assert_no_children();
    assert_eq!(sal_std_proc_args_free(a), ERR_OK);
    assert_eq!(sal_std_proc_args_free(a), ERR_INVALID_HANDLE);
    let e = args(&["-c", "exit 5"]);
    let (_, quick) = call(|o| sal_std_proc_spawn(text("sh"), e, o));
    assert_eq!(call(|o| sal_std_proc_wait(quick, 0, o)), (ERR_OK, 5), "no deadline: wait until exit");
    assert_eq!(call(|o| sal_std_proc_wait(quick, 0, o)), (ERR_OK, 5), "the exit code stays readable");
    assert_eq!(sal_std_proc_close(quick), ERR_OK);
    assert_eq!(sal_std_proc_args_free(e), ERR_OK);
    let (_, no_args) = call(|o| sal_std_proc_spawn(text("true"), 0, o));
    assert_eq!(call(|o| sal_std_proc_wait(no_args, 5000, o)), (ERR_OK, 0), "args handle 0 means no arguments");
    assert_eq!(sal_std_proc_close(no_args), ERR_OK);
    assert_eq!(call(|o| sal_std_proc_spawn(text("/nonexistent/sal-w2c"), 0, o)).0, ERR_NOT_FOUND);
    assert_eq!(call(|o| sal_std_proc_spawn(text(""), 0, o)).0, ERR_INVALID_ARG);
    assert_eq!(call(|o| sal_std_proc_spawn(text("true"), 999_999, o)).0, ERR_INVALID_HANDLE, "unknown args handle");
    assert_eq!(sal_std_proc_spawn(text("true"), 0, None), ERR_INVALID_ARG);
    assert_eq!(sal_std_proc_args_push(999_999, text("x")), ERR_INVALID_HANDLE);
    assert_eq!(sal_std_proc_open_count(), base);
    assert_no_children();
}
#[test]
fn jit_registry_lists_every_ipc_and_proc_export_once() {
    let names: Vec<&str> = sal_stdlib_ffi::stdlib_jit_symbols().iter().map(|(n, _)| *n).collect();
    let ours: Vec<&str> = names.iter().copied().filter(|n| n.starts_with("sal_std_ipc_") || n.starts_with("sal_std_proc_")).collect();
    assert_eq!(ours.len(), 24, "{ours:?}");
    for n in &ours {
        assert_eq!(names.iter().filter(|m| *m == n).count(), 1, "{n} is registered once");
    }
    assert!(sal_stdlib_ffi::stdlib_jit_symbols().iter().all(|(_, p)| !p.is_null()));
}
