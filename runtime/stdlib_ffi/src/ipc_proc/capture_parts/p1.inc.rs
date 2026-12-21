/// The `runCapture` per-stream output cap SAL passes by default (16 MiB).
pub const PROC_DEFAULT_CAPTURE: i64 = 16 * 1024 * 1024;
/// Largest accepted `max_output_bytes` (1 GiB per stream).
pub const PROC_MAX_CAPTURE: i64 = 1024 * 1024 * 1024;
/// How long a failed capture waits for its pump threads after killing the child.
pub const CAPTURE_GRACE: Duration = Duration::from_millis(200);
/// Read size of the stdout / stderr pumps.
const CAPTURE_CHUNK: usize = 64 * 1024;
/// A finished `runCapture`: exit code and the captured output streams.
struct ProcCapture {
    exit_code: i64,
    stdout: Vec<u8>,
    stderr: Vec<u8>,
}
static CAPTURES: HandleTable<ProcCapture> = HandleTable::new();
/// One output pump's result: the captured bytes, or an `ERR_*` status.
type Drained = Result<Vec<u8>, i32>;
// @sace-calls io_status
/// Drains `src` until end of stream. Past `cap` bytes it sets `over` and stops (`ERR_LIMIT`).
fn capture_drain(mut src: impl Read, cap: usize, over: &AtomicBool) -> Drained {
    let mut buf = Vec::new();
    let mut chunk = vec![0_u8; CAPTURE_CHUNK];
    loop {
        match src.read(&mut chunk) {
            Ok(0) => return Ok(buf),
            Ok(n) => {
                if buf.len().saturating_add(n) > cap {
                    over.store(true, Ordering::Release);
                    return Err(ERR_LIMIT);
                }
                buf.extend_from_slice(chunk.get(..n).unwrap_or_default());
            }
            Err(err) if err.kind() == ErrorKind::Interrupted => {}
            Err(err) => return Err(io_status(&err)),
        }
    }
}
/// Feeds `input` to the child, then closes stdin so it sees end of file.
fn capture_feed(mut dst: ChildStdin, input: &[u8]) {
    let _ = dst.write_all(input);
}
/// The three pump threads of one capture.
struct CapturePumps {
    writer: JoinHandle<()>,
    stdout: JoinHandle<Drained>,
    stderr: JoinHandle<Drained>,
}
/// Starts a named pump thread.
fn capture_thread<T: Send + 'static>(name: &str, work: impl FnOnce() -> T + Send + 'static) -> Result<JoinHandle<T>, i32> {
    thread::Builder::new().name(name.to_string()).spawn(work).map_err(|e| io_status(&e))
}
// @sace-calls capture_thread
// @sace-calls take_pipes
// @sace-calls capture_feed
// @sace-calls capture_drain
/// Takes the child's three pipes and starts a thread on each.
fn capture_start(child: &mut ProcChild, input: Vec<u8>, cap: usize, over: &Arc<AtomicBool>) -> Result<CapturePumps, i32> {
    let (Some(stdin), Some(stdout), Some(stderr)) = child.take_pipes() else { return Err(ERR_IO) };
    let writer = capture_thread("sal-proc-stdin", move || capture_feed(stdin, &input))?;
    let flag = Arc::clone(over);
    let stdout = capture_thread("sal-proc-stdout", move || capture_drain(stdout, cap, &flag))?;
    let flag = Arc::clone(over);
    let stderr = capture_thread("sal-proc-stderr", move || capture_drain(stderr, cap, &flag))?;
    Ok(CapturePumps { writer, stdout, stderr })
}
// @sace-calls new
// @sace-calls pause
/// Whether every pump finished before `deadline` (`None`: wait as long as it takes).
fn capture_settle(pumps: &CapturePumps, deadline: Option<Instant>) -> bool {
    let mut backoff = Backoff::new();
    loop {
        if pumps.writer.is_finished() && pumps.stdout.is_finished() && pumps.stderr.is_finished() {
            return true;
        }
        if !backoff.pause(deadline) {
            return false;
        }
    }
}
/// Joins a finished output pump; a panicked pump is `ERR_IO`.
fn capture_join(pump: JoinHandle<Drained>) -> Drained {
    pump.join().unwrap_or(Err(ERR_IO))
}
