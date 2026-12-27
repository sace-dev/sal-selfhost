/// Nanoseconds per millisecond.
const NS_PER_MS: i128 = 1_000_000;
/// Nanoseconds per second.
#[cfg(unix)]
const NS_PER_SEC: i128 = 1_000_000_000;
/// Log levels `Trace` (0) through `Error` (4), as `stdlib::log::levelOrder` numbers them.
const MAX_LOG_LEVEL: i64 = 4;
/// The largest monotonic reading handed out so far (keeps readings non-decreasing).
static MONOTONIC_HIGH_WATER: AtomicI64 = AtomicI64::new(0);
#[cfg(windows)]
static MONOTONIC_EPOCH: std::sync::OnceLock<std::time::Instant> = std::sync::OnceLock::new();
thread_local! {
    /// `Some(text)` while this thread captures log lines instead of writing them to `stderr`.
    static CAPTURE: RefCell<Option<String>> = const { RefCell::new(None) };
}
/// `clock`'s current reading in nanoseconds; `None` if `clock_gettime` fails.
#[cfg(unix)]
fn clock_ns(clock: libc::clockid_t) -> Option<i128> {
    let mut ts = libc::timespec { tv_sec: 0, tv_nsec: 0 };
    // SAFETY: `ts` is a live, writable `timespec`; `clock_gettime` writes only into it and keeps
    // no pointer after returning.
    let rc = unsafe { libc::clock_gettime(clock, &raw mut ts) };
    (rc == 0).then(|| i128::from(ts.tv_sec) * NS_PER_SEC + i128::from(ts.tv_nsec))
}
/// `v` clamped into `0..=i64::MAX`.
fn clamp_non_negative(v: i128) -> i64 {
    i64::try_from(v.max(0)).unwrap_or(i64::MAX)
}
/// `v` saturated into `i64`.
fn saturate_i64(v: i128) -> i64 {
    i64::try_from(v).unwrap_or(if v < 0 { i64::MIN } else { i64::MAX })
}
// @sace-calls clock_ns
// @sace-calls clamp_non_negative
/// Monotonic nanoseconds (`CLOCK_MONOTONIC` on Unix, QPC `Instant` on Windows): never negative
/// and never smaller than an earlier reading from any thread.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_time_monotonic_ns() -> i64 {
    #[cfg(unix)]
    let now = clock_ns(libc::CLOCK_MONOTONIC).map_or(0, clamp_non_negative);
    #[cfg(windows)]
    let now = {
        let elapsed = MONOTONIC_EPOCH.get_or_init(std::time::Instant::now).elapsed().as_nanos();
        clamp_non_negative(i128::try_from(elapsed).unwrap_or(i128::MAX))
    };
    let prev = MONOTONIC_HIGH_WATER.fetch_max(now, Ordering::AcqRel);
    prev.max(now)
}
// @sace-calls clock_ns
// @sace-calls saturate_i64
/// Wall-clock milliseconds since `1970-01-01T00:00:00Z` (floored); `0` if unavailable.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_time_unix_ms() -> i64 {
    #[cfg(unix)]
    {
        clock_ns(libc::CLOCK_REALTIME).map_or(0, |ns| saturate_i64(ns.div_euclid(NS_PER_MS)))
    }
    #[cfg(windows)]
    {
        match std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH) {
            Ok(dur) => saturate_i64(i128::try_from(dur.as_millis()).unwrap_or(i128::MAX)),
            Err(err) => {
                let ns = i128::try_from(err.duration().as_nanos()).unwrap_or(i128::MAX);
                saturate_i64((-ns).div_euclid(NS_PER_MS))
            }
        }
    }
}
/// Sleeps `ms` milliseconds and returns `0`; `ms <= 0` returns at once.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_time_sleep_ms(ms: i64) -> i64 {
    if let Ok(ms) = u64::try_from(ms)
        && ms > 0
    {
        std::thread::sleep(Duration::from_millis(ms));
    }
    0
}
/// `line` plus a trailing newline (one is never doubled).
fn terminated(line: &str) -> String {
    let mut out = String::with_capacity(line.len() + 1);
    out.push_str(line);
    if !out.ends_with('\n') {
        out.push('\n');
    }
    out
}
/// Appends `text` to this thread's capture buffer; `false` when capture is off.
fn capture_push(text: &str) -> bool {
    CAPTURE.with_borrow_mut(|cap| cap.as_mut().map(|buf| buf.push_str(text)).is_some())
}
// @sace-calls terminated
// @sace-calls capture_push
/// Emits one formatted log line at `level` (`0..=4`): to the capture buffer when this thread
/// captures, else to `stderr` in one locked `write_all`.
#[must_use]
pub fn log_write_text(level: i64, line: &str) -> i32 {
    if !(0..=MAX_LOG_LEVEL).contains(&level) {
        return ERR_INVALID_ARG;
    }
    let text = terminated(line);
    if capture_push(&text) {
        return ERR_OK;
    }
    let mut err = std::io::stderr().lock();
    match err.write_all(text.as_bytes()).and_then(|()| err.flush()) {
        Ok(()) => ERR_OK,
        Err(_) => ERR_IO,
    }
}
