/// The unit-test binary links no SAL runtime, so it gets a minimal stand-in with the same C ABI
/// (one byte store for strings and bytes; the flag marks secret buffers). Do not add `sal-native`
/// as a dev-dependency of this crate: its real exports would clash with these.
#[cfg(test)]
mod fake_rt {
    use std::cell::{Cell, RefCell};
    use std::collections::BTreeMap;

    thread_local! {
        static STORE: RefCell<BTreeMap<i64, (Vec<u8>, bool)>> = const { RefCell::new(BTreeMap::new()) };
        static NEXT: Cell<i64> = const { Cell::new(1) };
    }

    static EMPTY: [u8; 1] = [0];

    fn data_of(handle: i64) -> i64 {
        STORE.with_borrow(|s| {
            s.get(&handle).map_or(0, |(b, _)| {
                let ptr = if b.is_empty() { EMPTY.as_ptr() } else { b.as_ptr() };
                i64::try_from(ptr.expose_provenance()).unwrap_or(0)
            })
        })
    }

    fn len_of(handle: i64) -> i64 {
        STORE.with_borrow(|s| s.get(&handle).map_or(0, |(b, _)| i64::try_from(b.len()).unwrap_or(0)))
    }

    /// Stores a copy of `bytes`; the fake runtime refuses (`0`) buffers starting with `0xFF`.
    pub(super) fn store(bytes: &[u8]) -> i64 {
        if bytes.first() == Some(&0xFF) {
            return 0;
        }
        let handle = NEXT.replace(NEXT.get() + 1);
        STORE.with_borrow_mut(|s| s.insert(handle, (bytes.to_vec(), false)));
        handle
    }

    /// Whether `handle` is live and marked secret.
    pub(super) fn is_secret(handle: i64) -> bool {
        STORE.with_borrow(|s| s.get(&handle).is_some_and(|(_, secret)| *secret))
    }

    unsafe fn copy_in(ptr: *const u8, len: i64) -> i64 {
        let Ok(len) = usize::try_from(len) else { return 0 };
        // SAFETY: the caller passes a live buffer of `len` bytes (see `rt_bridge` wrappers).
        store(unsafe { std::slice::from_raw_parts(ptr, len) })
    }

    #[unsafe(no_mangle)]
    extern "C" fn sal_rt_str_data(handle: i64) -> i64 {
        data_of(handle)
    }

    #[unsafe(no_mangle)]
    extern "C" fn sal_rt_str_len(handle: i64) -> i64 {
        len_of(handle)
    }

    #[unsafe(no_mangle)]
    extern "C" fn sal_rt_bytes_data(handle: i64) -> i64 {
        data_of(handle)
    }

    #[unsafe(no_mangle)]
    extern "C" fn sal_rt_bytes_len(handle: i64) -> i64 {
        len_of(handle)
    }

    #[unsafe(no_mangle)]
    unsafe extern "C" fn sal_rt_str_from_utf8_owned(ptr: *const u8, len: i64) -> i64 {
        // SAFETY: forwarded caller contract.
        unsafe { copy_in(ptr, len) }
    }

    #[unsafe(no_mangle)]
    unsafe extern "C" fn sal_rt_bytes_from_slice(ptr: *const u8, len: i64) -> i64 {
        // SAFETY: forwarded caller contract.
        unsafe { copy_in(ptr, len) }
    }

    #[unsafe(no_mangle)]
    extern "C" fn sal_rt_secret_scrub_bytes(handle: i64) {
        STORE.with_borrow_mut(|s| {
            if let Some((_, secret)) = s.get_mut(&handle) {
                *secret = true;
            }
        });
    }
}
