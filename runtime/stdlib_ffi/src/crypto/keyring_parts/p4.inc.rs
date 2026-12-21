// @sace-calls remove
/// Closes `ring`, zeroizing every key (`ERR_INVALID_HANDLE` if it is not open).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_close(ring: i64) -> i32 {
    ffi_helpers::status(RINGS.remove(ring).map(drop).ok_or(ERR_INVALID_HANDLE))
}
// @sace-calls ring_count
/// The number of open key rings.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_open_count() -> i64 {
    ring_count()
}
