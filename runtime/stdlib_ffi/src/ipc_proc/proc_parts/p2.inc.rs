// @sace-calls proc_lock
// @sace-calls poll
// @sace-calls io_status
/// Reaps `child` if it has exited: `ERR_OK` with its exit code, `ERR_TIMEOUT` while it runs.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_try_wait(child: i64, out_code: Option<&mut i64>) -> i32 {
    let Some(slot) = out_code else { return ERR_INVALID_ARG };
    let Some(entry) = CHILDREN.with(child, Arc::clone) else { return ERR_INVALID_HANDLE };
    let polled = proc_lock(&entry).poll();
    match polled {
        Ok(Some(code)) => {
            *slot = code;
            ERR_OK
        }
        Ok(None) => ERR_TIMEOUT,
        Err(err) => io_status(&err),
    }
}
// @sace-calls proc_lock
// @sace-calls poll
// @sace-calls deadline_after
// @sace-calls pause
// @sace-calls io_status
/// Waits for `child` to exit and reaps it, at most `timeout_ms` (`<= 0`: until it exits);
/// `ERR_TIMEOUT` (child still running) when the deadline passes first.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_wait(child: i64, timeout_ms: i64, out_code: Option<&mut i64>) -> i32 {
    let Some(slot) = out_code else { return ERR_INVALID_ARG };
    let Some(entry) = CHILDREN.with(child, Arc::clone) else { return ERR_INVALID_HANDLE };
    let deadline = deadline_after(timeout_ms);
    let mut backoff = Backoff::new();
    loop {
        let polled = proc_lock(&entry).poll();
        match polled {
            Ok(Some(code)) => {
                *slot = code;
                return ERR_OK;
            }
            Ok(None) => {}
            Err(err) => return io_status(&err),
        }
        if !backoff.pause(deadline) {
            return ERR_TIMEOUT;
        }
    }
}
// @sace-calls proc_lock
// @sace-calls kill_reap
// @sace-calls io_status
/// Kills `child` (`SIGKILL`) if it still runs and reaps it; a no-op once it has exited. The
/// handle stays live (its exit code is still readable) until `close`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_kill(child: i64) -> i32 {
    let Some(entry) = CHILDREN.with(child, Arc::clone) else { return ERR_INVALID_HANDLE };
    let reaped = proc_lock(&entry).kill_reap();
    match reaped {
        Ok(_) => ERR_OK,
        Err(err) => io_status(&err),
    }
}
// @sace-calls proc_lock
// @sace-calls kill_reap
// @sace-calls io_status
/// Releases `child`, killing and reaping it first if it still runs.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_close(child: i64) -> i32 {
    let Some(entry) = CHILDREN.remove(child) else { return ERR_INVALID_HANDLE };
    let reaped = proc_lock(&entry).kill_reap();
    match reaped {
        Ok(_) => ERR_OK,
        Err(err) => io_status(&err),
    }
}
// @sace-calls capture_count
/// Live child, argv-buffer and capture handles (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_open_count() -> i64 {
    CHILDREN.live_count().saturating_add(ARGS.live_count()).saturating_add(super::capture::capture_count())
}
