/// A bound listener and the identity of the socket file it created.
struct BoundListener {
    sock: UnixListener,
    path: PathBuf,
    dev: u64,
    ino: u64,
}
impl Drop for BoundListener {
    /// Removes the socket file if it is still the one this listener created.
    fn drop(&mut self) {
        let ours = std::fs::symlink_metadata(&self.path)
            .is_ok_and(|m| m.file_type().is_socket() && m.dev() == self.dev && m.ino() == self.ino);
        if ours {
            let _ = std::fs::remove_file(&self.path);
        }
    }
}
static LISTENERS: HandleTable<Arc<BoundListener>> = HandleTable::new();
static STREAMS: HandleTable<Arc<UnixStream>> = HandleTable::new();
/// Binds a non-blocking listener at `path`, removing the socket file again if setup fails.
fn ipc_bind(path: PathBuf) -> io::Result<BoundListener> {
    let sock = UnixListener::bind(&path)?;
    match sock.set_nonblocking(true).and_then(|()| std::fs::symlink_metadata(&path)) {
        Ok(meta) => Ok(BoundListener { sock, path, dev: meta.dev(), ino: meta.ino() }),
        Err(err) => {
            drop(sock);
            let _ = std::fs::remove_file(&path);
            Err(err)
        }
    }
}
// @sace-calls ipc_bind
// @sace-calls read_name
pub(super) fn unix_bind(path: i64, out: Option<&mut i64>) -> i32 {
    let (Some(slot), Some(path)) = (out, read_name(path)) else { return ERR_INVALID_ARG };
    match ipc_bind(PathBuf::from(path)) {
        Ok(bound) => LISTENERS.insert_out(Arc::new(bound), slot),
        Err(err) => ffi_helpers::io_status(&err),
    }
}
// @sace-calls poll_accept
// @sace-calls deadline_after
pub(super) fn unix_accept(listener: i64, timeout_ms: i64, out: Option<&mut i64>) -> i32 {
    let Some(slot) = out else { return ERR_INVALID_ARG };
    let Some(bound) = LISTENERS.with(listener, Arc::clone) else { return ERR_INVALID_HANDLE };
    // Some platforms let the accepted socket inherit `O_NONBLOCK`.
    let accepted = poll_accept(&LISTENERS, listener, deadline_after(timeout_ms), || {
        let (stream, _) = bound.sock.accept()?;
        stream.set_nonblocking(false)?;
        Ok(stream)
    });
    match accepted {
        Ok(stream) => STREAMS.insert_out(Arc::new(stream), slot),
        Err(code) => code,
    }
}
pub(super) fn unix_listener_close(listener: i64) -> i32 {
    LISTENERS.remove_status(listener)
}
// @sace-calls read_name
pub(super) fn unix_connect(path: i64, out: Option<&mut i64>) -> i32 {
    let (Some(slot), Some(path)) = (out, read_name(path)) else { return ERR_INVALID_ARG };
    match UnixStream::connect(path) {
        Ok(stream) => STREAMS.insert_out(Arc::new(stream), slot),
        Err(err) => ffi_helpers::io_status(&err),
    }
}
/// A socket timeout: `None` (block) for `ms <= 0`.
fn ipc_timeout(ms: i64) -> Option<Duration> {
    u64::try_from(ms).ok().filter(|m| *m > 0).map(Duration::from_millis)
}
// @sace-calls ipc_timeout
pub(super) fn unix_set_timeout(stream: i64, read_ms: i64, write_ms: i64) -> i32 {
    let Some(sock) = STREAMS.with(stream, Arc::clone) else { return ERR_INVALID_HANDLE };
    match sock.set_read_timeout(ipc_timeout(read_ms)).and_then(|()| sock.set_write_timeout(ipc_timeout(write_ms))) {
        Ok(()) => ERR_OK,
        Err(err) => ffi_helpers::io_status(&err),
    }
}
