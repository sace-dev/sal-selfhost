/// Every live, unused nonce.
static NONCES: HandleTable<[u8; NONCE_LEN]> = HandleTable::new();
// @sace-calls len
/// The number of live nonces.
pub(crate) fn nonce_count() -> i64 {
    i64::try_from(NONCES.len()).unwrap_or(i64::MAX)
}
// @sace-calls fill_random
/// `n` fresh CSPRNG bytes.
///
/// # Errors
///
/// `ERR_IO` if the operating-system CSPRNG fails.
pub fn random_vec(n: usize) -> Res<Zeroizing<Vec<u8>>> {
    let mut out = Zeroizing::new(vec![0_u8; n]);
    provider().fill_random(&mut out)?;
    Ok(out)
}
// @sace-calls remove
/// Consumes nonce `h`: it is dead from now on, whatever the caller does next.
///
/// # Errors
///
/// `ERR_INVALID_HANDLE` for an unknown, used or discarded nonce.
pub fn take_nonce(h: i64) -> Res<[u8; NONCE_LEN]> {
    NONCES.remove(h).ok_or(ERR_INVALID_HANDLE)
}
/// Constant-time equality of two byte strings (the lengths are public).
#[must_use]
pub fn ct_eq(a: &[u8], b: &[u8]) -> bool {
    if a.len() != b.len() {
        return false;
    }
    let diff = a.iter().zip(b).fold(0_u8, |acc, (x, y)| acc | (x ^ y));
    std::hint::black_box(diff) == 0
}
// @sace-calls output_len
// @sace-calls random_vec
// @sace-calls deliver_bytes
/// `n` CSPRNG bytes (`n <= 1 MiB`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_random_bytes(n: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, output_len(n).and_then(random_vec).map(|v| v.to_vec()))
}
// @sace-calls bytes_arg
// @sace-calls sha3_256
// @sace-calls deliver_bytes
/// SHA3-256 of `data`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_sha3_256(data: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, bytes_arg(data).map(|d| provider().sha3_256(&d).to_vec()))
}
// @sace-calls bytes_arg
// @sace-calls sha3_512
// @sace-calls deliver_bytes
/// SHA3-512 of `data`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_sha3_512(data: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, bytes_arg(data).map(|d| provider().sha3_512(&d).to_vec()))
}
// @sace-calls bytes_arg
// @sace-calls output_len
// @sace-calls shake256
// @sace-calls deliver_bytes
/// `n` bytes of SHAKE256 output over `data` (`n <= 1 MiB`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_shake256(data: i64, n: i64, out: Option<&mut i64>) -> i32 {
    let res = output_len(n).and_then(|n| {
        let data = bytes_arg(data)?;
        let mut buf = vec![0_u8; n];
        provider().shake256(&data, &mut buf);
        Ok(buf)
    });
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls bytes_arg
// @sace-calls blake3
// @sace-calls deliver_bytes
/// BLAKE3 (32 bytes) of `data`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_blake3(data: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, bytes_arg(data).map(|d| provider().blake3(&d).to_vec()))
}
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls blake3_keyed
// @sace-calls deliver_bytes
/// Keyed BLAKE3 (a MAC / PRF) of `data` under 32-byte secret `key`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_blake3_keyed(key: i64, data: i64, out: Option<&mut i64>) -> i32 {
    let res = secret_arg(key).and_then(|key| {
        let key: Zeroizing<[u8; KEY_LEN]> = Zeroizing::new(key.as_slice().try_into().map_err(|_| ERR_INVALID_KEY)?);
        Ok(provider().blake3_keyed(&key, &bytes_arg(data)?).to_vec())
    });
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls bytes_arg
// @sace-calls ct_eq
/// `1` if `a` and `b` hold the same bytes (constant time in the contents), else `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_ct_eq(a: i64, b: i64) -> i64 {
    match (bytes_arg(a), bytes_arg(b)) {
        (Ok(a), Ok(b)) => i64::from(ct_eq(&a, &b)),
        _ => 0,
    }
}
