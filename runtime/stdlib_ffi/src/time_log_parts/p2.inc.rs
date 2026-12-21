/// The UTF-8 text of the C view `(ptr, len)`; `None` for a null pointer, a negative length or
/// invalid UTF-8.
///
/// # Safety
/// A non-null `ptr` must point to `len` initialized bytes that stay unchanged during the call.
unsafe fn view_text(ptr: *const u8, len: i64) -> Option<String> {
    let len = usize::try_from(len).ok().filter(|n| isize::try_from(*n).is_ok())?;
    if ptr.is_null() {
        return None;
    }
    // SAFETY: `ptr` is non-null and the caller guarantees `len` live initialized bytes; they
    // are copied out before returning.
    let view = unsafe { std::slice::from_raw_parts(ptr, len) };
    String::from_utf8(view.to_vec()).ok()
}
// @sace-calls view_text
// @sace-calls log_write_text
/// `stdlib::log` sink for SAL `extern function sal_std_log_write(level: Int, line: StrSlice)`:
/// a `read` `StrSlice` crosses the C ABI as `(ptr, len)`, so no SAL runtime call is needed and
/// this crate links without the runtime. Returns an error code (see [`log_write_text`]).
///
/// # Safety
/// `(line_ptr, line_len)` must be a live view of `line_len` bytes (SAL passes its string view).
#[unsafe(no_mangle)]
pub unsafe extern "C" fn sal_std_log_write(level: i64, line_ptr: *const u8, line_len: i64) -> i64 {
    // SAFETY: forwarded caller contract.
    let line = unsafe { view_text(line_ptr, line_len) };
    i64::from(line.map_or(ERR_INVALID_ARG, |text| log_write_text(level, &text)))
}
/// Turns this thread's log capture on (`enabled != 0`, starting from an empty buffer) or off
/// (dropping anything not taken). Returns the previous state (`1` on, `0` off).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_log_set_capture(enabled: i64) -> i64 {
    let next = (enabled != 0).then(String::new);
    let prev = CAPTURE.with_borrow_mut(|cap| std::mem::replace(cap, next));
    i64::from(prev.is_some())
}
/// Takes the text captured on this thread so far (empty when capture is off) and clears the
/// buffer; capture stays as it was.
#[must_use]
pub fn take_captured_text() -> String {
    CAPTURE.with_borrow_mut(|cap| cap.as_mut().map(std::mem::take).unwrap_or_default())
}
/// Byte length of the text captured on this thread (`0` when capture is off).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_log_captured_len() -> i64 {
    CAPTURE.with_borrow(|cap| cap.as_ref().map_or(0, |buf| i64::try_from(buf.len()).unwrap_or(i64::MAX)))
}
/// Byte `index` of the captured text, or `-1` when `index` is out of range. SAL rebuilds the
/// text with these reads, so returning it needs no runtime string allocation from this crate.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_log_captured_byte(index: i64) -> i64 {
    let at = usize::try_from(index).ok();
    CAPTURE.with_borrow(|cap| {
        let byte = cap.as_ref().zip(at).and_then(|(buf, i)| buf.as_bytes().get(i).copied());
        byte.map_or(-1, i64::from)
    })
}
// @sace-calls take_captured_text
/// Clears the captured text (capture stays on or off); returns the number of bytes dropped.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_log_clear_captured() -> i64 {
    i64::try_from(take_captured_text().len()).unwrap_or(i64::MAX)
}
/// `sal_std_time_*` and `sal_std_log_*` JIT exports.
#[must_use]
pub(crate) fn time_log_jit_symbols() -> &'static [JitSymbol] {
    const SYMBOLS: &[JitSymbol] = jit_symbols![
        sal_std_time_monotonic_ns,
        sal_std_time_unix_ms,
        sal_std_time_sleep_ms,
        sal_std_log_write,
        sal_std_log_set_capture,
        sal_std_log_captured_len,
        sal_std_log_captured_byte,
        sal_std_log_clear_captured,
    ];
    SYMBOLS
}
