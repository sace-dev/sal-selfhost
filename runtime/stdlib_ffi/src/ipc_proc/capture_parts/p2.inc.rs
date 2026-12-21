// @sace-calls new
// @sace-calls pause
// @sace-calls poll
// @sace-calls kill_reap
// @sace-calls io_status
/// Polls the child until it exits (its code). Past `deadline` (`ERR_TIMEOUT`) or once a pump
/// hit the output cap (`ERR_LIMIT`) it kills and reaps the child.
fn capture_wait(child: &mut ProcChild, deadline: Option<Instant>, over: &AtomicBool) -> Result<i64, i32> {
    let mut backoff = Backoff::new();
    loop {
        if over.load(Ordering::Acquire) {
            let _ = child.kill_reap();
            return Err(ERR_LIMIT);
        }
        match child.poll() {
            Ok(Some(code)) => return Ok(code),
            Ok(None) => {}
            Err(err) => return Err(io_status(&err)),
        }
        if !backoff.pause(deadline) {
            let _ = child.kill_reap();
            return Err(ERR_TIMEOUT);
        }
    }
}
// @sace-calls capture_settle
// @sace-calls capture_join
/// Collects both output streams once the child is gone, within `deadline`.
fn capture_collect(pumps: CapturePumps, deadline: Option<Instant>) -> Result<(Vec<u8>, Vec<u8>), i32> {
    if !capture_settle(&pumps, deadline) {
        return Err(ERR_TIMEOUT);
    }
    let _ = pumps.writer.join();
    let stdout = capture_join(pumps.stdout);
    let stderr = capture_join(pumps.stderr);
    Ok((stdout?, stderr?))
}
// @sace-calls new
// @sace-calls capture_start
// @sace-calls capture_wait
// @sace-calls capture_collect
// @sace-calls capture_settle
// @sace-calls io_status
/// Runs `cmd` to completion with captured pipes.
fn capture_run(mut cmd: Command, input: Vec<u8>, deadline: Option<Instant>, cap: usize) -> Result<ProcCapture, i32> {
    cmd.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped());
    let mut child = ProcChild::new(cmd.spawn().map_err(|e| io_status(&e))?);
    let over = Arc::new(AtomicBool::new(false));
    let pumps = capture_start(&mut child, input, cap, &over)?;
    match capture_wait(&mut child, deadline, &over) {
        Ok(exit_code) => {
            let (stdout, stderr) = capture_collect(pumps, deadline)?;
            Ok(ProcCapture { exit_code, stdout, stderr })
        }
        Err(code) => {
            let _ = capture_settle(&pumps, Instant::now().checked_add(CAPTURE_GRACE));
            Err(code)
        }
    }
}
// @sace-calls proc_command
// @sace-calls capture_run
// @sace-calls deadline_after
/// Runs `program` with argv buffer `args`, `stdin_bytes`, `timeout_ms`, and `max_output_bytes`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_run_capture(
    program: i64,
    args: i64,
    stdin_bytes: i64,
    timeout_ms: i64,
    max_output_bytes: i64,
    out_cap: Option<&mut i64>,
) -> i32 {
    let Some(slot) = out_cap else { return ERR_INVALID_ARG };
    let Some(cap) = usize::try_from(max_output_bytes).ok().filter(|c| *c > 0 && max_output_bytes <= PROC_MAX_CAPTURE) else {
        return ERR_INVALID_ARG;
    };
    let Some(input) = read_sal_bytes(stdin_bytes) else { return ERR_INVALID_ARG };
    let result = proc_command(program, args).and_then(|cmd| capture_run(cmd, input, deadline_after(timeout_ms), cap));
    match result {
        Ok(done) => CAPTURES.insert_out(done, slot),
        Err(code) => code,
    }
}
/// The exit code of capture `cap` (`128 + signal` for a signal death).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_cap_exit(cap: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match CAPTURES.with(cap, |c| c.exit_code) {
        Some(code) => {
            *slot = code;
            ERR_OK
        }
        None => ERR_INVALID_HANDLE,
    }
}
// @sace-calls put_bytes
/// Copies one captured stream of `cap` into a fresh SAL `Bytes` written to `out`.
fn capture_bytes(cap: i64, out: Option<&mut i64>, pick: fn(&ProcCapture) -> &[u8]) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    CAPTURES.with(cap, |c| put_bytes(slot, pick(c))).unwrap_or(ERR_INVALID_HANDLE)
}
// @sace-calls capture_bytes
/// The captured standard output of `cap` as a fresh SAL `Bytes`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_proc_cap_stdout(cap: i64, out: Option<&mut i64>) -> i32 {
    capture_bytes(cap, out, |c| &c.stdout)
}
