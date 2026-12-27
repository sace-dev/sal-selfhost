//! Self-contained 7-symbol `sal_rt_*` C-ABI runtime stand-in for `sal-stdlib-ffi` integration
//! tests. Keeps `String` and `Bytes` handles in separate tables with non-zero static addresses
//! for empty buffers, UTF-8 validation on strings, and deferred secret marking on `Bytes`.

use std::cell::{Cell, RefCell};
use std::collections::BTreeMap;

thread_local! {
    static STRINGS: RefCell<BTreeMap<i64, Vec<u8>>> = const { RefCell::new(BTreeMap::new()) };
    static BYTES: RefCell<BTreeMap<i64, (Vec<u8>, bool)>> = const { RefCell::new(BTreeMap::new()) };
    static NEXT: Cell<i64> = const { Cell::new(1) };
    static REFUSE_NEXT: Cell<bool> = const { Cell::new(false) };
}

static EMPTY: [u8; 1] = [0];

fn buf_addr(buf: &[u8]) -> i64 {
    let ptr = if buf.is_empty() { EMPTY.as_ptr() } else { buf.as_ptr() };
    i64::try_from(ptr.expose_provenance()).unwrap_or(0)
}

fn next_id() -> i64 {
    NEXT.replace(NEXT.get() + 1)
}

unsafe fn copy_slice<'a>(ptr: *const u8, len: i64) -> Option<&'a [u8]> {
    let len = usize::try_from(len).ok()?;
    if len == 0 {
        return Some(&[]);
    }
    if ptr.is_null() {
        return None;
    }
    // SAFETY: caller passed a live readable buffer of `len` bytes.
    Some(unsafe { std::slice::from_raw_parts(ptr, len) })
}

#[unsafe(no_mangle)]
pub extern "C" fn sal_rt_str_data(handle: i64) -> i64 {
    STRINGS.with_borrow(|s| s.get(&handle).map_or(0, |b| buf_addr(b)))
}

#[unsafe(no_mangle)]
pub extern "C" fn sal_rt_str_len(handle: i64) -> i64 {
    STRINGS.with_borrow(|s| s.get(&handle).map_or(0, |b| i64::try_from(b.len()).unwrap_or(0)))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn sal_rt_str_from_utf8_owned(ptr: *const u8, len: i64) -> i64 {
    // SAFETY: forwarded caller contract.
    let Some(slice) = (unsafe { copy_slice(ptr, len) }) else { return 0 };
    if std::str::from_utf8(slice).is_err() {
        return 0;
    }
    let id = next_id();
    STRINGS.with_borrow_mut(|s| s.insert(id, slice.to_vec()));
    id
}

#[unsafe(no_mangle)]
pub extern "C" fn sal_rt_bytes_data(handle: i64) -> i64 {
    BYTES.with_borrow(|s| s.get(&handle).map_or(0, |(b, _)| buf_addr(b)))
}

#[unsafe(no_mangle)]
pub extern "C" fn sal_rt_bytes_len(handle: i64) -> i64 {
    BYTES.with_borrow(|s| s.get(&handle).map_or(0, |(b, _)| i64::try_from(b.len()).unwrap_or(0)))
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn sal_rt_bytes_from_slice(ptr: *const u8, len: i64) -> i64 {
    if REFUSE_NEXT.replace(false) {
        return 0;
    }
    // SAFETY: forwarded caller contract.
    let Some(slice) = (unsafe { copy_slice(ptr, len) }) else { return 0 };
    let id = next_id();
    BYTES.with_borrow_mut(|s| s.insert(id, (slice.to_vec(), false)));
    id
}

#[unsafe(no_mangle)]
pub extern "C" fn sal_rt_secret_scrub_bytes(handle: i64) {
    BYTES.with_borrow_mut(|s| {
        if let Some((_, secret)) = s.get_mut(&handle) {
            *secret = true;
        }
    });
}

pub fn retain_symbols() -> usize {
    let syms: [*const u8; 7] = [
        sal_rt_str_data as *const u8,
        sal_rt_str_len as *const u8,
        sal_rt_str_from_utf8_owned as *const u8,
        sal_rt_bytes_data as *const u8,
        sal_rt_bytes_len as *const u8,
        sal_rt_bytes_from_slice as *const u8,
        sal_rt_secret_scrub_bytes as *const u8,
    ];
    std::hint::black_box(syms).len()
}

pub fn is_secret(handle: i64) -> bool {
    BYTES.with_borrow(|s| s.get(&handle).is_some_and(|(_, secret)| *secret))
}

pub fn refuse_next() {
    REFUSE_NEXT.set(true);
}
