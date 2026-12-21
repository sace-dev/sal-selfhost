/// Ed25519 / P-256 secret key length.
pub const COMPAT_SECRET_LEN: usize = 32;
/// Smallest accepted RSA modulus in bits.
pub const MIN_RSA_BITS: usize = 2048;
/// Admits a compat call only under `HybridPreferred`.
///
/// # Errors
///
/// [`ERR_POLICY`] under `PostQuantumStrict` or for an unknown policy code.
pub fn compat_allowed(policy: i64) -> Res<()> {
    match Policy::from_code(policy)? {
        Policy::HybridPreferred => Ok(()),
        Policy::PostQuantumStrict => Err(ERR_POLICY),
    }
}
/// The 32-byte array of a compat secret key.
fn secret32(secret: &[u8]) -> Res<Zeroizing<[u8; COMPAT_SECRET_LEN]>> {
    let mut out = Zeroizing::new([0_u8; COMPAT_SECRET_LEN]);
    if secret.len() != COMPAT_SECRET_LEN {
        return Err(ERR_INVALID_KEY);
    }
    out.copy_from_slice(secret);
    Ok(out)
}
// @sace-calls secret32
/// An Ed25519 signing key.
fn ed25519_key(secret: &[u8]) -> Res<ed25519_dalek::SigningKey> {
    Ok(ed25519_dalek::SigningKey::from_bytes(&*secret32(secret)?))
}
/// A P-256 secret scalar.
fn p256_key(secret: &[u8]) -> Res<p256::SecretKey> {
    p256::SecretKey::from_slice(secret).map_err(|_| ERR_INVALID_KEY)
}
// @sace-calls compat_allowed
// @sace-calls random_vec
// @sace-calls deliver_secret
/// A fresh Ed25519 secret key (32-byte seed).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_ed25519_keygen(policy: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_secret(out, compat_allowed(policy).and_then(|()| random_vec(COMPAT_SECRET_LEN)))
}
// @sace-calls compat_allowed
// @sace-calls secret_arg
// @sace-calls ed25519_key
// @sace-calls deliver_bytes
/// The 32-byte Ed25519 public key of `secret`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_ed25519_public_key(policy: i64, secret: i64, out: Option<&mut i64>) -> i32 {
    let res = compat_allowed(policy).and_then(|()| Ok(ed25519_key(&secret_arg(secret)?)?.verifying_key().to_bytes().to_vec()));
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls compat_allowed
// @sace-calls secret_arg
// @sace-calls ed25519_key
// @sace-calls bytes_arg
// @sace-calls deliver_bytes
/// The 64-byte Ed25519 signature of `message`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_ed25519_sign(policy: i64, secret: i64, message: i64, out: Option<&mut i64>) -> i32 {
    let res = compat_allowed(policy).and_then(|()| {
        let key = ed25519_key(&secret_arg(secret)?)?;
        Ok(key.sign(&bytes_arg(message)?).to_bytes().to_vec())
    });
    ffi_helpers::deliver_bytes(out, res)
}
/// Strict Ed25519 verification (shared with TLS X.509 / `CertificateVerify`).
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a malformed public key, `ERR_CRYPTO` for a bad signature.
pub fn ed25519_verify(public: &[u8], message: &[u8], signature: &[u8]) -> Res<()> {
    let public = <[u8; 32]>::try_from(public).map_err(|_| ERR_INVALID_KEY)?;
    let key = ed25519_dalek::VerifyingKey::from_bytes(&public).map_err(|_| ERR_INVALID_KEY)?;
    let sig = ed25519_dalek::Signature::from_slice(signature).map_err(|_| ERR_CRYPTO)?;
    key.verify_strict(message, &sig).map_err(|_| ERR_CRYPTO)
}
// @sace-calls compat_allowed
// @sace-calls bytes_arg
// @sace-calls ed25519_verify
// @sace-calls crypto_status
/// `ERR_OK` for a valid Ed25519 signature, `ERR_CRYPTO` otherwise.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_ed25519_verify(policy: i64, public: i64, message: i64, signature: i64) -> i32 {
    ffi_helpers::status(compat_allowed(policy).and_then(|()| ed25519_verify(&bytes_arg(public)?, &bytes_arg(message)?, &bytes_arg(signature)?)))
}
// @sace-calls compat_allowed
// @sace-calls random_vec
// @sace-calls p256_key
// @sace-calls deliver_secret
/// A fresh P-256 secret scalar (32 bytes, big-endian, in `[1, n)`).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_compat_p256_keygen(policy: i64, out: Option<&mut i64>) -> i32 {
    let res = compat_allowed(policy).and_then(|()| {
        for _ in 0..16 {
            let candidate = random_vec(COMPAT_SECRET_LEN)?;
            if p256_key(&candidate).is_ok() {
                return Ok(candidate);
            }
        }
        Err(ERR_CRYPTO)
    });
    ffi_helpers::deliver_secret(out, res)
}
