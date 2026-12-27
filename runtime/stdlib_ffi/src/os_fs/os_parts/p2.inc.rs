// @sace-calls io_status
/// Reads one line from `reader` without its `\n` / `\r\n` terminator (`Ok(None)` at end of
/// input). A last line without a newline is still returned.
///
/// # Errors
///
/// `ERR_LIMIT` for a line over [`MAX_LINE_BYTES`], `ERR_INVALID_ARG` for non-UTF-8 text, the
/// read error's status otherwise.
pub fn read_line_from(reader: &mut impl BufRead) -> Result<Option<String>, i32> {
    let mut buf = Vec::new();
    let limit = u64::try_from(MAX_LINE_BYTES + 2).unwrap_or(u64::MAX);
    let n = reader.take(limit).read_until(b'\n', &mut buf).map_err(|e| ffi_helpers::io_status(&e))?;
    if n == 0 {
        return Ok(None);
    }
    if buf.last() == Some(&b'\n') {
        buf.pop();
        if buf.last() == Some(&b'\r') {
            buf.pop();
        }
    }
    if buf.len() > MAX_LINE_BYTES {
        return Err(ERR_LIMIT);
    }
    String::from_utf8(buf).map(Some).map_err(|_| ERR_INVALID_ARG)
}
// @sace-calls read_line_from
// @sace-calls put_str
/// One line of standard input through `out`; `ERR_EOF` at end of input.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_stdin_read_line(out: Option<&mut i64>) -> i32 {
    let Some(out) = out else { return ERR_INVALID_ARG };
    match read_line_from(&mut io::stdin().lock()) {
        Ok(Some(line)) => ffi_helpers::put_str(out, &line),
        Ok(None) => ERR_EOF,
        Err(code) => code,
    }
}
/// The `SIGINT` / `SIGTERM` handler: one relaxed atomic store, nothing else (async-signal-safe).
#[cfg(unix)]
extern "C" fn on_shutdown_signal(_signal: libc::c_int) {
    SHUTDOWN.store(true, Ordering::Relaxed);
}
// @sace-calls on_shutdown_signal
// @sace-calls io_status
#[cfg(unix)]
fn install_shutdown_handler_unix() -> i32 {
    // SAFETY: `libc::sigaction` is a plain C struct of integers, a handler address and a
    // `sigset_t`; all-zero bytes are a valid value of every field.
    let mut action: libc::sigaction = unsafe { std::mem::zeroed() };
    action.sa_sigaction = on_shutdown_signal as *const () as libc::sighandler_t;
    action.sa_flags = libc::SA_RESTART;
    // SAFETY: `action.sa_mask` is a valid, exclusively borrowed `sigset_t`.
    if unsafe { libc::sigemptyset(&raw mut action.sa_mask) } != 0 {
        return ffi_helpers::io_status(&io::Error::last_os_error());
    }
    for signal in [libc::SIGINT, libc::SIGTERM] {
        // SAFETY: `action` is fully initialized and outlives the call; the old action is not
        // requested (null). The handler only performs an async-signal-safe atomic store.
        if unsafe { libc::sigaction(signal, &raw const action, std::ptr::null_mut()) } != 0 {
            return ffi_helpers::io_status(&io::Error::last_os_error());
        }
    }
    crate::handles::ERR_OK
}
/// Installs the shutdown-flag handler (`SIGINT`/`SIGTERM` with `SA_RESTART` on Unix, console
/// control handler on Windows). Idempotent.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_install_shutdown_handler() -> i32 {
    #[cfg(unix)]
    {
        install_shutdown_handler_unix()
    }
    #[cfg(windows)]
    {
        super::win_os::install_shutdown_handler(&SHUTDOWN)
    }
    #[cfg(not(any(unix, windows)))]
    {
        crate::handles::ERR_IO
    }
}
/// `1` once `SIGINT` / `SIGTERM` arrived after [`sal_std_os_install_shutdown_handler`] (or the
/// test hook requested shutdown), else `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_shutdown_requested() -> i64 {
    i64::from(SHUTDOWN.load(Ordering::Relaxed))
}
/// Test hook: sets the shutdown flag exactly as a signal would. Returns `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_request_shutdown_for_test() -> i64 {
    SHUTDOWN.store(true, Ordering::Relaxed);
    0
}
/// Test hook: clears the shutdown flag. Returns `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_reset_shutdown_for_test() -> i64 {
    SHUTDOWN.store(false, Ordering::Relaxed);
    0
}
