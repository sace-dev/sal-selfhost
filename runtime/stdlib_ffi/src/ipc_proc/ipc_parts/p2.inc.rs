/// One `read(2)` of at most `max_bytes` (clamped to [`IPC_MAX_READ`], must be positive).
fn ipc_read(stream: i64, max_bytes: i64) -> Result<Vec<u8>, i32> {
    let want = usize::try_from(max_bytes.min(IPC_MAX_READ)).ok().filter(|n| *n > 0).ok_or(ERR_INVALID_ARG)?;
    let sock = STREAMS.with(stream, Arc::clone).ok_or(ERR_INVALID_HANDLE)?;
    let mut buf = vec![0_u8; want];
    loop {
        match (&*sock).read(&mut buf) {
            Ok(got) => {
                buf.truncate(got);
                return Ok(buf);
            }
            Err(err) if err.kind() == ErrorKind::Interrupted => {}
            Err(err) => return Err(ffi_helpers::io_status(&err)),
        }
    }
}
// @sace-calls ipc_read
// @sace-calls put_bytes
/// Reads at most `max_bytes` (see [`ipc_read`]) into a fresh SAL `Bytes` (empty at end of
/// stream).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_read(stream: i64, max_bytes: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    match ipc_read(stream, max_bytes) {
        Ok(data) => put_bytes(slot, &data),
        Err(code) => code,
    }
}
/// Writes all of `data` to `sock`; the bytes written and the status of the first failure.
fn ipc_write_all(sock: &UnixStream, data: &[u8]) -> (usize, i32) {
    let mut done = 0;
    while let Some(rest) = data.get(done..).filter(|r| !r.is_empty()) {
        match (&*sock).write(rest) {
            Ok(0) => return (done, ERR_EOF),
            Ok(n) => done += n,
            Err(err) if err.kind() == ErrorKind::Interrupted => {}
            Err(err) => return (done, ffi_helpers::io_status(&err)),
        }
    }
    (done, ERR_OK)
}
// @sace-calls ipc_write_all
/// Writes every byte of the SAL `Bytes` `data`. `out_written` receives the byte count, also on
/// failure (a timeout or a closed peer after a partial write).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_write(stream: i64, data: i64, out_written: Option<&mut i64>) -> i32 {
    let (Some(slot), Some(bytes)) = (out_written, read_sal_bytes(data)) else { return ERR_INVALID_ARG };
    let Some(sock) = STREAMS.with(stream, Arc::clone) else { return ERR_INVALID_HANDLE };
    let (done, status) = ipc_write_all(&sock, &bytes);
    *slot = i64::try_from(done).unwrap_or(i64::MAX);
    status
}
/// Half-closes a stream (`Shutdown::Write`): the peer reads end of stream, replies still flow.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_shutdown_write(stream: i64) -> i32 {
    let Some(sock) = STREAMS.with(stream, Arc::clone) else { return ERR_INVALID_HANDLE };
    match sock.shutdown(Shutdown::Write) {
        Ok(()) => ERR_OK,
        Err(err) => ffi_helpers::io_status(&err),
    }
}
/// Closes a stream. Both directions are shut down first, so a read blocked on another thread
/// wakes with end of stream instead of keeping the socket alive.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_unix_stream_close(stream: i64) -> i32 {
    let Some(sock) = STREAMS.remove(stream) else { return ERR_INVALID_HANDLE };
    let _ = sock.shutdown(Shutdown::Both);
    ERR_OK
}
/// Live `UnixListener` plus `UnixStream` handles (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_ipc_open_count() -> i64 {
    LISTENERS.live_count().saturating_add(STREAMS.live_count())
}
