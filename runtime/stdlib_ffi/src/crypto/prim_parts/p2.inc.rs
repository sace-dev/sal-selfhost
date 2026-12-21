// @sace-calls secret_arg
// @sace-calls ct_eq
/// `1` if secrets `a` and `b` are equal (constant time in the contents), else `0`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_secret_eq(a: i64, b: i64) -> i64 {
    match (secret_arg(a), secret_arg(b)) {
        (Ok(a), Ok(b)) => i64::from(ct_eq(&a, &b)),
        _ => 0,
    }
}
// @sace-calls fill_random
// @sace-calls insert
// @sace-calls deliver_int
/// A fresh CSPRNG 96-bit nonce; its handle through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_nonce_new(out: Option<&mut i64>) -> i32 {
    let mut nonce = [0_u8; NONCE_LEN];
    let res = provider().fill_random(&mut nonce).and_then(|()| match NONCES.insert(nonce) {
        0 => Err(ERR_LIMIT),
        h => Ok(h),
    });
    ffi_helpers::deliver_int(out, res)
}
// @sace-calls take_nonce
// @sace-calls crypto_status
/// Burns unused nonce `h` (`ERR_INVALID_HANDLE` if it was already used or discarded).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_nonce_discard(h: i64) -> i32 {
    ffi_helpers::status(take_nonce(h).map(|_| ()))
}
// @sace-calls nonce_count
/// The number of live nonces.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_nonce_open_count() -> i64 {
    nonce_count()
}
// @sace-calls random_vec
// @sace-calls deliver_secret
/// A fresh 32-byte AEAD key for algorithm id `alg`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_aead_keygen(alg: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_secret(out, Aead::from_id(alg).and_then(|_| random_vec(KEY_LEN)))
}
// @sace-calls take_nonce
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls aead_seal
// @sace-calls deliver_bytes
/// Seals `plaintext` with `aad` under secret `key`, consuming nonce `nonce` first; returns
/// `nonce || ciphertext || tag`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_aead_seal(alg: i64, key: i64, nonce: i64, plaintext: i64, aad: i64, out: Option<&mut i64>) -> i32 {
    let nonce = take_nonce(nonce);
    let res = nonce.and_then(|nonce| {
        let alg = Aead::from_id(alg)?;
        let key = secret_arg(key)?;
        let sealed = provider().aead_seal(alg, &key, &nonce, &bytes_arg(aad)?, &bytes_arg(plaintext)?)?;
        let mut wire = nonce.to_vec();
        wire.extend_from_slice(&sealed);
        Ok(wire)
    });
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls aead_open
// @sace-calls deliver_bytes
/// Opens `ciphertext || tag` sealed under `nonce` and `aad`; `ERR_CRYPTO` on any tampering.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_aead_open(alg: i64, key: i64, nonce: i64, sealed: i64, aad: i64, out: Option<&mut i64>) -> i32 {
    let res = Aead::from_id(alg).and_then(|alg| {
        let key = secret_arg(key)?;
        let plain = provider().aead_open(alg, &key, &bytes_arg(nonce)?, &bytes_arg(aad)?, &bytes_arg(sealed)?)?;
        Ok(plain.to_vec())
    });
    ffi_helpers::deliver_bytes(out, res)
}
