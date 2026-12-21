// @sace-calls with_mut
/// Runs `f` on ring `ring` under the table lock.
fn with_ring<R>(ring: i64, f: impl FnOnce(&mut KeyRingState) -> Res<R>) -> Res<R> {
    RINGS.with_mut(ring, f).unwrap_or(Err(ERR_INVALID_HANDLE))
}
// @sace-calls random_vec
// @sace-calls new
// @sace-calls insert
// @sace-calls deliver_int
/// A new key ring (policy code `policy`, AEAD id `aead_alg`) with active key `1`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_new(policy: i64, aead_alg: i64, out: Option<&mut i64>) -> i32 {
    let res = Policy::from_code(policy).and_then(|policy| {
        let aead = Aead::from_id(aead_alg)?;
        let state = KeyRingState::new(policy, aead, random_vec(KEY_LEN)?);
        match RINGS.insert(state) {
            0 => Err(ERR_LIMIT),
            h => Ok(h),
        }
    });
    ffi_helpers::deliver_int(out, res)
}
// @sace-calls random_vec
// @sace-calls with_ring
// @sace-calls rotate
// @sace-calls deliver_int
/// Atomic rotation; the new active key id through `out`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_rotate(ring: i64, out: Option<&mut i64>) -> i32 {
    let res = random_vec(KEY_LEN).and_then(|key| with_ring(ring, |r| r.rotate(key))).and_then(|id| i64::try_from(id).map_err(|_| ERR_LIMIT));
    ffi_helpers::deliver_int(out, res)
}
// @sace-calls with_ring
// @sace-calls retire
// @sace-calls crypto_status
/// Retires key `key_id` of `ring`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_retire(ring: i64, key_id: u64) -> i32 {
    ffi_helpers::status(with_ring(ring, |r| r.retire(key_id)))
}
// @sace-calls with_ring
// @sace-calls revoke
// @sace-calls crypto_status
/// Revokes (and zeroizes) key `key_id` of `ring`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_revoke(ring: i64, key_id: u64) -> i32 {
    ffi_helpers::status(with_ring(ring, |r| r.revoke(key_id)))
}
// @sace-calls with_ring
// @sace-calls active_id
// @sace-calls deliver_int
/// The active key id of `ring` through `out` (`ERR_NOT_FOUND` when none is active).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_active_id(ring: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_int(out, with_ring(ring, |r| r.active_id()).and_then(|id| i64::try_from(id).map_err(|_| ERR_LIMIT)))
}
// @sace-calls with_ring
// @sace-calls status_of
// @sace-calls status_code
/// The status code of key `key_id` (`0` active, `1` retired, `2` revoked, `-1` unknown key or
/// ring).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_key_status(ring: i64, key_id: u64) -> i64 {
    with_ring(ring, |r| Ok(r.status_of(key_id).map_or(-1, KeyStatus::status_code))).unwrap_or(-1)
}
// @sace-calls take_nonce
// @sace-calls bytes_arg
// @sace-calls with_ring
// @sace-calls seal_active
// @sace-calls deliver_bytes
/// Seals `plaintext` / `context` under the active key of `ring`, consuming nonce `nonce` first;
/// returns the envelope wire form.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_keyring_seal(ring: i64, nonce: i64, plaintext: i64, context: i64, out: Option<&mut i64>) -> i32 {
    let nonce = take_nonce(nonce);
    let res = nonce.and_then(|nonce| {
        let (plaintext, context) = (bytes_arg(plaintext)?, bytes_arg(context)?);
        with_ring(ring, |r| r.seal_active(nonce, &plaintext, &context))
    });
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls bytes_arg
// @sace-calls with_ring
// @sace-calls open_sealed
// @sace-calls deliver_bytes
/// Opens the envelope `(version, alg_id, key_id, nonce, ciphertext)` for `context` with `ring`.
#[unsafe(no_mangle)]
#[allow(clippy::too_many_arguments)]
pub extern "C" fn sal_std_crypto_keyring_open(
    ring: i64,
    version: u32,
    alg_id: u32,
    key_id: u64,
    nonce: i64,
    ciphertext: i64,
    context: i64,
    out: Option<&mut i64>,
) -> i32 {
    let res = bytes_arg(nonce).and_then(|nonce| {
        let nonce = <[u8; NONCE_LEN]>::try_from(nonce.as_slice()).map_err(|_| super::ERR_CRYPTO)?;
        let parts = SealedParts { version, alg_id, key_id, nonce, ciphertext: bytes_arg(ciphertext)? };
        let context = bytes_arg(context)?;
        with_ring(ring, |r| r.open_sealed(&parts, &context)).map(|p| p.to_vec())
    });
    ffi_helpers::deliver_bytes(out, res)
}
