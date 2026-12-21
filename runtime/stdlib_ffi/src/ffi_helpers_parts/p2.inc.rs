impl Backoff {
    /// A fresh back-off starting at the shortest sleep.
    pub(crate) const fn new() -> Self {
        Self { step: POLL_MIN }
    }

    /// Sleeps one step and returns `true`, or returns `false` at once when `deadline` has
    /// passed (`None` never expires).
    pub(crate) fn pause(&mut self, deadline: Option<Instant>) -> bool {
        let mut nap = self.step;
        if let Some(end) = deadline {
            let now = Instant::now();
            if now >= end {
                return false;
            }
            nap = nap.min(end - now);
        }
        thread::sleep(nap);
        self.step = self.step.saturating_mul(2).min(POLL_MAX);
        true
    }
}
// @sace-calls io_status
/// Polls a non-blocking listener's `accept` until a peer connects, `handle` is removed from
/// `table` concurrently (`ERR_INVALID_HANDLE`), or `deadline` expires (`ERR_TIMEOUT`).
pub(crate) fn poll_accept<T, S>(
    table: &HandleTable<T>,
    handle: i64,
    deadline: Option<Instant>,
    mut try_accept: impl FnMut() -> io::Result<S>,
) -> Result<S, i32> {
    let mut backoff = Backoff::new();
    loop {
        match try_accept() {
            Ok(sock) => return Ok(sock),
            Err(err) if err.kind() == ErrorKind::Interrupted => {}
            Err(err) if err.kind() == ErrorKind::WouldBlock => {
                if !table.contains(handle) {
                    return Err(ERR_INVALID_HANDLE);
                }
                if !backoff.pause(deadline) {
                    return Err(ERR_TIMEOUT);
                }
            }
            Err(err) => return Err(io_status(&err)),
        }
    }
}
