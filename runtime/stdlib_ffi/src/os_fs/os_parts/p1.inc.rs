/// Set by the `SIGINT` / `SIGTERM` handler (or the test hook); never cleared by a signal.
static SHUTDOWN: AtomicBool = AtomicBool::new(false);
/// Longest accepted `stdin` line in bytes (without the newline).
pub const MAX_LINE_BYTES: usize = 1 << 20;
/// The number of process arguments, including the program name.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_arg_count() -> i64 {
    i64::try_from(std::env::args_os().count()).unwrap_or(i64::MAX)
}
// @sace-calls put_str
/// Process argument `idx` (`0` is the program name) through `out`; `ERR_INVALID_ARG` when `idx`
/// is out of range. Non-UTF-8 bytes are replaced with U+FFFD.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_arg_at(idx: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Ok(idx)) = (out, usize::try_from(idx)) else { return ERR_INVALID_ARG };
    match std::env::args_os().nth(idx) {
        Some(arg) => ffi_helpers::put_str(out, &arg.to_string_lossy()),
        None => ERR_INVALID_ARG,
    }
}
/// The value of environment variable `name`.
///
/// # Errors
///
/// `ERR_NOT_FOUND` if unset; `ERR_INVALID_ARG` for an empty name, a name holding `=` or NUL, or
/// a value that is not UTF-8.
pub fn env_value(name: &str) -> Result<String, i32> {
    if name.is_empty() || name.contains(['=', '\0']) {
        return Err(ERR_INVALID_ARG);
    }
    std::env::var_os(name).ok_or(ERR_NOT_FOUND).and_then(|v: OsString| v.into_string().map_err(|_| ERR_INVALID_ARG))
}
// @sace-calls env_value
// @sace-calls put_str
/// Environment variable `name` through `out` (see [`env_value`]).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_env_get(name: i64, out: Option<&mut i64>) -> i32 {
    let (Some(out), Some(name)) = (out, read_sal_str(name)) else { return ERR_INVALID_ARG };
    match env_value(&name) {
        Ok(value) => ffi_helpers::put_str(out, &value),
        Err(code) => code,
    }
}
// @sace-calls io_status
// @sace-calls put_str
/// The current working directory through `out` (`ERR_INVALID_ARG` if it is not UTF-8).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_cwd(out: Option<&mut i64>) -> i32 {
    let Some(out) = out else { return ERR_INVALID_ARG };
    match std::env::current_dir() {
        Ok(dir) => dir.to_str().map_or(ERR_INVALID_ARG, |d| ffi_helpers::put_str(out, d)),
        Err(e) => ffi_helpers::io_status(&e),
    }
}
/// Flushes `stdout` / `stderr` and terminates the process with `code` (clamped to `i32`; the OS
/// keeps the low 8 bits). Never returns.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_exit(code: i64) -> i64 {
    let _ = io::stdout().flush();
    let _ = io::stderr().flush();
    let code = i32::try_from(code.clamp(i64::from(i32::MIN), i64::from(i32::MAX))).unwrap_or(1);
    std::process::exit(code)
}
// @sace-calls io_status
/// Writes all of `bytes` to `sink` and flushes it.
fn write_all_flush(mut sink: impl Write, bytes: &[u8]) -> Result<(), i32> {
    sink.write_all(bytes).and_then(|()| sink.flush()).map_err(|e| ffi_helpers::io_status(&e))
}
// @sace-calls write_all_flush
// @sace-calls status
/// Writes SAL `String` `data` to standard output and flushes it.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_stdout_write(data: i64) -> i32 {
    let Some(text) = read_sal_str(data) else { return ERR_INVALID_ARG };
    ffi_helpers::status(write_all_flush(io::stdout().lock(), text.as_bytes()))
}
// @sace-calls write_all_flush
// @sace-calls status
/// Writes SAL `String` `data` to standard error and flushes it.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_os_stderr_write(data: i64) -> i32 {
    let Some(text) = read_sal_str(data) else { return ERR_INVALID_ARG };
    ffi_helpers::status(write_all_flush(io::stderr().lock(), text.as_bytes()))
}
