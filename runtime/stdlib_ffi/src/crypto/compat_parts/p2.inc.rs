// @sace-calls compat_allowed
// @sace-calls secret_arg
// @sace-calls p256_key
// @sace-calls deliver_bytes
/// The 65-byte uncompressed SEC1 P-256 public key of `secret`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_p256_public_key(policy: i64, secret: i64, out: Option<&mut i64>) -> i32 {
    let res = compat_allowed(policy).and_then(|()| Ok(p256_key(&secret_arg(secret)?)?.public_key().to_sec1_bytes().to_vec()));
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls compat_allowed
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls deliver_bytes
/// The deterministic (RFC 6979) ECDSA-P256-SHA256 signature `r || s` of `message`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_p256_sign(policy: i64, secret: i64, message: i64, out: Option<&mut i64>) -> i32 {
    let res = compat_allowed(policy).and_then(|()| {
        let key = p256::ecdsa::SigningKey::from_slice(&secret_arg(secret)?).map_err(|_| ERR_INVALID_KEY)?;
        let sig: p256::ecdsa::Signature = key.sign(&bytes_arg(message)?);
        Ok(sig.to_bytes().to_vec())
    });
    ffi_helpers::deliver_bytes(out, res)
}
/// ECDSA-P256-SHA256 verification of a parsed `p256` signature against SEC1 `public`.
fn p256_verify_sig(public: &[u8], message: &[u8], sig: &p256::ecdsa::Signature) -> Res<()> {
    let key = p256::ecdsa::VerifyingKey::from_sec1_bytes(public).map_err(|_| ERR_INVALID_KEY)?;
    key.verify(message, sig).map_err(|_| ERR_CRYPTO)
}
// @sace-calls p256_verify_sig
/// ECDSA-P256-SHA256 verification of a 64-byte `r || s` signature.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a malformed public key, `ERR_CRYPTO` for a bad signature.
pub fn p256_verify(public: &[u8], message: &[u8], signature: &[u8]) -> Res<()> {
    let sig = p256::ecdsa::Signature::from_slice(signature).map_err(|_| ERR_CRYPTO)?;
    p256_verify_sig(public, message, &sig)
}
// @sace-calls p256_verify_sig
/// ECDSA-P256-SHA256 verification of a DER-encoded signature (for TLS X.509 / `CertificateVerify`).
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a malformed public key, `ERR_CRYPTO` for a bad signature.
pub(crate) fn p256_verify_der(public: &[u8], message: &[u8], signature_der: &[u8]) -> Res<()> {
    let sig = p256::ecdsa::Signature::from_der(signature_der).map_err(|_| ERR_CRYPTO)?;
    p256_verify_sig(public, message, &sig)
}
/// ECDSA-P384-SHA384 verification of a DER-encoded signature against SEC1 `public` (for TLS X.509 /
/// `CertificateVerify`).
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a malformed public key, `ERR_CRYPTO` for a bad signature.
pub(crate) fn p384_verify_der(public: &[u8], message: &[u8], signature_der: &[u8]) -> Res<()> {
    let sig = p384::ecdsa::Signature::from_der(signature_der).map_err(|_| ERR_CRYPTO)?;
    let key = p384::ecdsa::VerifyingKey::from_sec1_bytes(public).map_err(|_| ERR_INVALID_KEY)?;
    key.verify(message, &sig).map_err(|_| ERR_CRYPTO)
}
// @sace-calls compat_allowed
// @sace-calls bytes_arg
// @sace-calls p256_verify
// @sace-calls crypto_status
/// `ERR_OK` for a valid ECDSA-P256 signature, `ERR_CRYPTO` otherwise.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_p256_verify(policy: i64, public: i64, message: i64, signature: i64) -> i32 {
    ffi_helpers::status(compat_allowed(policy).and_then(|()| p256_verify(&bytes_arg(public)?, &bytes_arg(message)?, &bytes_arg(signature)?)))
}
// @sace-calls compat_allowed
// @sace-calls secret_arg
// @sace-calls p256_key
// @sace-calls bytes_arg
// @sace-calls deliver_secret
/// The 32-byte P-256 ECDH shared secret (x coordinate) with SEC1 peer key `peer`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_p256_ecdh(policy: i64, secret: i64, peer: i64, out: Option<&mut i64>) -> i32 {
    let res = compat_allowed(policy).and_then(|()| {
        let key = p256_key(&secret_arg(secret)?)?;
        let peer = p256::PublicKey::from_sec1_bytes(&bytes_arg(peer)?).map_err(|_| ERR_INVALID_KEY)?;
        Ok(Zeroizing::new(key.diffie_hellman(&peer).raw_secret_bytes().to_vec()))
    });
    ffi_helpers::deliver_secret(out, res)
}
/// Checks that an RSA public key meets [`MIN_RSA_BITS`].
fn rsa_check_bits(key: rsa::PublicKey) -> Res<rsa::PublicKey> {
    if key.size().saturating_mul(8) < MIN_RSA_BITS {
        return Err(ERR_INVALID_KEY);
    }
    Ok(key)
}
// @sace-calls rsa_check_bits
/// Decodes a PKCS#1 `RSAPublicKey` with a modulus of at least [`MIN_RSA_BITS`].
pub(crate) fn rsa_decode_pkcs1(der: &[u8]) -> Res<rsa::PublicKey> {
    rsa_check_bits(rsa::PublicKey::from_pkcs1_der(der).map_err(|_| ERR_INVALID_KEY)?)
}
/// Verifies an RSA-PSS signature under hash `D` (salt length = hash length).
pub(crate) fn rsa_pss_verify_key<D>(key: rsa::PublicKey, message: &[u8], signature: &[u8]) -> Res<()>
where
    D: Digest + rsa::signature::digest::FixedOutputReset + rsa::pkcs8::AssociatedOid,
{
    use rsa::signature::Verifier as _;
    let verifier = rsa::pss::VerifyingKey::<D>::new(key);
    let sig = rsa::pss::Signature::try_from(signature).map_err(|_| ERR_CRYPTO)?;
    verifier.verify(message, &sig).map_err(|_| ERR_CRYPTO)
}
