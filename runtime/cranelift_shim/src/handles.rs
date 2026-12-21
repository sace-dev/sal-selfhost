pub type Result<T> = std::result::Result<T, i64>;
pub const BAD: i64 = -1;
pub const STATE: i64 = -2;

// JIT handles can cross the C boundary, so distinct threads cannot reuse IDs.
#[cfg(feature = "jit")]
pub fn id() -> Result<i64> {
    use std::sync::atomic::{AtomicI64, Ordering};
    static NEXT: AtomicI64 = AtomicI64::new(1);
    NEXT.fetch_update(Ordering::Relaxed, Ordering::Relaxed, |next| next.checked_add(1))
        .map_err(|_| STATE)
}

// AOT handles stay inside one worker. Avoid a global atomic per CLIF value.
#[cfg(not(feature = "jit"))]
pub fn id() -> Result<i64> {
    use std::cell::Cell;
    thread_local! {static NEXT: Cell<i64> = const { Cell::new(1) };}
    let next = NEXT.get();
    NEXT.set(next.checked_add(1).ok_or(STATE)?);
    Ok(next)
}
