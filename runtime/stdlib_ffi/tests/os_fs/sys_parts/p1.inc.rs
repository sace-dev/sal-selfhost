// @sace-calls lock_path
// @sace-calls unlock_handle
// @sace-calls sal_std_fs_lock
// @sace-calls sal_std_fs_unlock
// @sace-calls sal_std_fs_open_lock_count
#[test]
fn flock_exclusive_blocks_try_lock_until_released() {
    let tmp = TempDir::new("flock");
    let path = tmp.0.join("service.lock");
    let base = sal_std_fs_open_lock_count();
    let held = with_out(|out| sal_std_fs_lock(sal_p(&path), 1, 0, out)).expect("exclusive lock");
    assert!(path.is_file(), "the lock file is created");
    assert_eq!(with_out(|out| sal_std_fs_lock(sal_p(&path), 1, 1, out)), Err(ERR_TIMEOUT), "try exclusive");
    assert_eq!(with_out(|out| sal_std_fs_lock(sal_p(&path), 0, 1, out)), Err(ERR_TIMEOUT), "try shared");
    assert_eq!(sal_std_fs_open_lock_count(), base + 1, "a busy try-lock holds nothing");
    // A blocking waiter on another thread gets the lock only after the release.
    let (tx, rx) = mpsc::channel();
    let waiter_path = path.clone();
    let waiter = thread::spawn(move || {
        let got = lock_path(&waiter_path, true, false);
        let _ = tx.send(());
        got
    });
    assert!(rx.recv_timeout(Duration::from_millis(300)).is_err(), "the waiter must still be blocked");
    assert_eq!(sal_std_fs_unlock(held), ERR_OK);
    assert!(rx.recv_timeout(Duration::from_secs(10)).is_ok(), "the waiter wakes after unlock");
    let second = waiter.join().ok().and_then(Result::ok).expect("waiter lock");
    assert_eq!(unlock_handle(second), Ok(()));
    assert_eq!(sal_std_fs_unlock(held), ERR_INVALID_HANDLE, "double unlock");
    assert_eq!(unlock_handle(second), Err(ERR_INVALID_HANDLE));
    // Shared locks coexist; an exclusive try-lock waits for all of them.
    let a = lock_path(&path, false, true).expect("shared a");
    let b = lock_path(&path, false, true).expect("shared b");
    assert_eq!(lock_path(&path, true, true), Err(ERR_TIMEOUT));
    assert_eq!((unlock_handle(a), unlock_handle(b)), (Ok(()), Ok(())));
    let c = lock_path(&path, true, true).expect("free again");
    assert_eq!(unlock_handle(c), Ok(()));
    assert_eq!(sal_std_fs_open_lock_count(), base, "zero leaked locks");
    assert_eq!(lock_path(&tmp.0.join("no").join("dir").join("l"), true, true), Err(ERR_NOT_FOUND));
    assert_eq!(with_out(|out| sal_std_fs_lock(sal_str(""), 1, 1, out)), Err(ERR_INVALID_ARG));
    assert_eq!(sal_std_fs_lock(sal_p(&path), 1, 1, None), ERR_INVALID_ARG, "null out takes no lock");
    for bad in [0, -1, i64::MAX] {
        assert_eq!(sal_std_fs_unlock(bad), ERR_INVALID_HANDLE);
    }
    assert_eq!(sal_std_fs_open_lock_count(), base);
}
/// Polls the shutdown flag for up to 10 s.
fn wait_for_shutdown_flag() -> bool {
    let start = Instant::now();
    while start.elapsed() < Duration::from_secs(10) {
        if sal_std_os_shutdown_requested() == 1 {
            return true;
        }
        thread::sleep(Duration::from_millis(5));
    }
    false
}
// @sace-calls sal_std_os_install_shutdown_handler
// @sace-calls sal_std_os_shutdown_requested
// @sace-calls sal_std_os_request_shutdown_for_test
// @sace-calls sal_std_os_reset_shutdown_for_test
// @sace-calls wait_for_shutdown_flag
#[test]
fn sigterm_and_sigint_only_raise_the_shutdown_flag() {
    assert_eq!(sal_std_os_install_shutdown_handler(), ERR_OK);
    assert_eq!(sal_std_os_install_shutdown_handler(), ERR_OK, "idempotent");
    let pid = std::process::id().to_string();
    for signal in ["-TERM", "-INT"] {
        assert_eq!(sal_std_os_reset_shutdown_for_test(), 0);
        assert_eq!(sal_std_os_shutdown_requested(), 0);
        let sent = Command::new("kill").args([signal, pid.as_str()]).status().is_ok_and(|s| s.success());
        assert!(sent, "kill {signal} {pid}");
        assert!(wait_for_shutdown_flag(), "{signal} must set the flag, not kill the process");
    }
    assert_eq!(sal_std_os_reset_shutdown_for_test(), 0);
    assert_eq!(sal_std_os_shutdown_requested(), 0);
    assert_eq!(sal_std_os_request_shutdown_for_test(), 0);
    assert_eq!(sal_std_os_shutdown_requested(), 1);
    assert_eq!(sal_std_os_reset_shutdown_for_test(), 0);
}
// @sace-calls sal_std_os_arg_count
// @sace-calls sal_std_os_arg_at
// @sace-calls sal_std_os_env_get
// @sace-calls sal_std_os_cwd
// @sace-calls sal_std_os_stdout_write
// @sace-calls sal_std_os_stderr_write
// @sace-calls read_sal_str
#[test]
fn process_facts_match_std() {
    let args: Vec<String> = std::env::args().collect();
    assert_eq!(usize::try_from(sal_std_os_arg_count()).ok(), Some(args.len()));
    let first_arg = with_out(|out| sal_std_os_arg_at(0, out)).ok().and_then(read_sal_str);
    assert_eq!(first_arg.as_deref(), args.first().map(String::as_str));
    for bad in [-1, sal_std_os_arg_count(), i64::MAX] {
        assert_eq!(with_out(|out| sal_std_os_arg_at(bad, out)), Err(ERR_INVALID_ARG), "arg {bad}");
    }
    let path = with_out(|out| sal_std_os_env_get(sal_str("PATH"), out)).ok().and_then(read_sal_str);
    assert_eq!(path, std::env::var("PATH").ok());
    assert_eq!(with_out(|out| sal_std_os_env_get(sal_str("SAL_W2B_SURELY_UNSET_VARIABLE"), out)), Err(ERR_NOT_FOUND));
    for bad in ["", "A=B", "NUL\0"] {
        assert_eq!(with_out(|out| sal_std_os_env_get(sal_str(bad), out)), Err(ERR_INVALID_ARG), "{bad:?}");
    }
    let cwd = with_out(|out| sal_std_os_cwd(out)).ok().and_then(read_sal_str);
    assert_eq!(cwd.map(std::path::PathBuf::from), std::env::current_dir().ok());
    assert_eq!(sal_std_os_stdout_write(sal_str("")), ERR_OK);
    assert_eq!(sal_std_os_stderr_write(sal_str("os_fs: stderr write probe\n")), ERR_OK);
    assert_eq!(sal_std_os_stdout_write(-3), ERR_INVALID_ARG);
}
