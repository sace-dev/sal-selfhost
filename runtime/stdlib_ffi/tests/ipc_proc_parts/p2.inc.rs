/// `runCapture` through the FFI: `Ok((exit, stdout, stderr))` or the error status.
fn run_capture(program: &str, argv: &[&str], input: &[u8], timeout_ms: i64, cap: i64) -> Result<(i64, Vec<u8>, Vec<u8>), i32> {
    let a = args(argv);
    let (status, h) = call(|o| sal_std_proc_run_capture(text(program), a, sal_bytes(input), timeout_ms, cap, o));
    assert_eq!(sal_std_proc_args_free(a), ERR_OK);
    if status != ERR_OK {
        return Err(status);
    }
    let (s1, exit) = call(|o| sal_std_proc_cap_exit(h, o));
    let (s2, out) = call(|o| sal_std_proc_cap_stdout(h, o));
    let (s3, err) = call(|o| sal_std_proc_cap_stderr(h, o));
    assert_eq!((s1, s2, s3), (ERR_OK, ERR_OK, ERR_OK));
    assert_eq!(sal_std_proc_cap_close(h), ERR_OK);
    assert_eq!(sal_std_proc_cap_close(h), ERR_INVALID_HANDLE, "double close");
    assert_eq!(call(|o| sal_std_proc_cap_stderr(h, o)).0, ERR_INVALID_HANDLE, "stale capture");
    assert_eq!(sal_std_proc_cap_stdout(h, None), ERR_INVALID_ARG, "null out-param");
    Ok((exit, read_sal_bytes(out).expect("stdout"), read_sal_bytes(err).expect("stderr")))
}
#[test]
fn unix_echo_round_trip_across_threads() {
    let _guard = serial();
    let base = sal_std_ipc_open_count();
    let dir = sock_dir("echo");
    let path = dir.join("echo.sock");
    let listener = bind(&path);
    let server = thread::spawn(move || {
        let (status, conn) = call(|o| sal_std_ipc_unix_accept(listener, 5000, o));
        assert_eq!(status, ERR_OK);
        let request = read_to_end(conn);
        let reply: Vec<u8> = request.iter().rev().copied().collect();
        write_all(conn, &reply);
        assert_eq!(sal_std_ipc_unix_shutdown_write(conn), ERR_OK);
        assert_eq!(sal_std_ipc_unix_stream_close(conn), ERR_OK);
        request.len()
    });
    let client = connect(&path);
    let payload: Vec<u8> = (0..300_000_u32).map(|i| u8::try_from(i % 251).expect("byte")).collect();
    write_all(client, &payload);
    assert_eq!(sal_std_ipc_unix_shutdown_write(client), ERR_OK, "half close: the reply still flows");
    let reply = read_to_end(client);
    assert_eq!(server.join().expect("server thread"), payload.len());
    assert_eq!(reply, payload.iter().rev().copied().collect::<Vec<_>>());
    assert_eq!(sal_std_ipc_open_count(), base + 2, "listener + client");
    assert_eq!(sal_std_ipc_unix_stream_close(client), ERR_OK);
    assert_eq!(sal_std_ipc_unix_listener_close(listener), ERR_OK);
    assert_eq!(sal_std_ipc_open_count(), base, "zero leaked handles");
    assert!(!path.exists(), "closing the listener removes its socket file");
    std::fs::remove_dir(&dir).expect("socket dir is empty again");
}
#[test]
fn accept_and_read_time_out_cleanly() {
    let _guard = serial();
    let base = sal_std_ipc_open_count();
    let dir = sock_dir("timeout");
    let path = dir.join("t.sock");
    let listener = bind(&path);
    let start = Instant::now();
    let (status, _) = call(|o| sal_std_ipc_unix_accept(listener, 60, o));
    let waited = start.elapsed();
    assert_eq!(status, ERR_TIMEOUT);
    assert!(waited >= Duration::from_millis(55) && waited < Duration::from_secs(2), "{waited:?}");
    let client = connect(&path);
    let (status, server) = call(|o| sal_std_ipc_unix_accept(listener, 0, o));
    assert_eq!(status, ERR_OK, "a pending connection is accepted without a deadline");
    assert_eq!(sal_std_ipc_unix_set_timeout(client, 40, 40), ERR_OK);
    let start = Instant::now();
    assert_eq!(read(client, 16).1, ERR_TIMEOUT);
    assert!(start.elapsed() < Duration::from_secs(2));
    write_all(server, b"late");
    assert_eq!(read_sal_bytes(read(client, 16).0), Some(b"late".to_vec()));
    assert_eq!(sal_std_ipc_unix_stream_close(server), ERR_OK);
    assert_eq!(read_to_end(client), Vec::<u8>::new(), "peer close is end of stream");
    let (status, _) = call(|o| sal_std_ipc_unix_write(client, sal_bytes(&vec![7; 256 * 1024]), o));
    assert_eq!(status, ERR_EOF, "writing to a closed peer is EPIPE, not a signal death");
    let closers: [(i64, extern "C" fn(i64) -> i32); 2] =
        [(client, sal_std_ipc_unix_stream_close), (listener, sal_std_ipc_unix_listener_close)];
    for (h, close) in closers {
        assert_eq!(close(h), ERR_OK);
        assert_eq!(close(h), ERR_INVALID_HANDLE, "double close");
    }
    assert_eq!(sal_std_ipc_open_count(), base);
    std::fs::remove_dir(&dir).expect("socket dir is empty again");
}
#[test]
fn ipc_rejects_bad_arguments_and_stale_handles() {
    let _guard = serial();
    let base = sal_std_ipc_open_count();
    let dir = sock_dir("bad");
    let path = dir.join("b.sock");
    assert_eq!(sal_std_ipc_unix_bind(path_handle(&path), None), ERR_INVALID_ARG, "null out-param");
    assert!(!path.exists(), "nothing was bound for a null out-param");
    assert_eq!(call(|o| sal_std_ipc_unix_bind(text(""), o)).0, ERR_INVALID_ARG);
    assert_eq!(call(|o| sal_std_ipc_unix_bind(0, o)).0, ERR_INVALID_ARG, "not a string handle");
    assert_eq!(call(|o| sal_std_ipc_unix_bind(text(&"x".repeat(200)), o)).0, ERR_INVALID_ARG, "path longer than sun_path");
    assert_eq!(call(|o| sal_std_ipc_unix_bind(path_handle(&dir.join("no/such/dir.sock")), o)).0, ERR_NOT_FOUND);
    assert_eq!(call(|o| sal_std_ipc_unix_connect(path_handle(&path), o)).0, ERR_NOT_FOUND);
    let listener = bind(&path);
    assert_eq!(call(|o| sal_std_ipc_unix_bind(path_handle(&path), o)).0, ERR_IO, "address in use");
    let client = connect(&path);
    for bad in [0, -5] {
        assert_eq!(read(client, bad).1, ERR_INVALID_ARG, "max_bytes {bad}");
    }
    // Listener and stream tables number their handles independently, so probe a never-issued one.
    assert_eq!(call(|o| sal_std_ipc_unix_accept(listener + 1_000_000, 10, o)).0, ERR_INVALID_HANDLE, "an unknown listener");
    assert_eq!(read(client + 1_000_000, 10).1, ERR_INVALID_HANDLE, "an unknown stream");
    assert_eq!(sal_std_ipc_unix_stream_close(client), ERR_OK);
    assert_eq!(read(client, 10).1, ERR_INVALID_HANDLE, "stale stream");
    assert_eq!(sal_std_ipc_unix_set_timeout(client, 1, 1), ERR_INVALID_HANDLE);
    assert_eq!(sal_std_ipc_unix_shutdown_write(client), ERR_INVALID_HANDLE);
    assert_eq!(sal_std_ipc_unix_listener_close(listener), ERR_OK);
    assert_eq!(call(|o| sal_std_ipc_unix_accept(listener, 10, o)).0, ERR_INVALID_HANDLE, "stale listener");
    assert_eq!(sal_std_ipc_open_count(), base);
    std::fs::remove_dir(&dir).expect("socket dir is empty again");
}
