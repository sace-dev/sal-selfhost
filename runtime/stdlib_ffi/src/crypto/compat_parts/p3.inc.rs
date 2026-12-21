// @sace-calls rsa_check_bits
// @sace-calls rsa_pss_verify_key
/// RSA-PSS-SHA256 verification (salt length 32) with a PKCS#1 or SPKI DER public key.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for an undecodable key or one under [`MIN_RSA_BITS`], `ERR_CRYPTO` for a bad
/// signature.
pub fn rsa_pss_verify(public_der: &[u8], message: &[u8], signature: &[u8]) -> Res<()> {
    let key = rsa::PublicKey::from_pkcs1_der(public_der)
        .or_else(|_| rsa::PublicKey::from_public_key_der(public_der))
        .map_err(|_| ERR_INVALID_KEY)?;
    rsa_pss_verify_key::<Sha256>(rsa_check_bits(key)?, message, signature)
}
// @sace-calls compat_allowed
// @sace-calls bytes_arg
// @sace-calls rsa_pss_verify
// @sace-calls crypto_status
/// `ERR_OK` for a valid RSA-PSS-SHA256 signature, `ERR_CRYPTO` otherwise (verify only).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_rsa_pss_verify(policy: i64, public_der: i64, message: i64, signature: i64) -> i32 {
    ffi_helpers::status(compat_allowed(policy).and_then(|()| rsa_pss_verify(&bytes_arg(public_der)?, &bytes_arg(message)?, &bytes_arg(signature)?)))
}
// @sace-calls compat_allowed
// @sace-calls bytes_arg
// @sace-calls deliver_bytes
/// SHA-256 of `data`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_sha256(policy: i64, data: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, compat_allowed(policy).and_then(|()| Ok(Sha256::digest(bytes_arg(data)?).to_vec())))
}
