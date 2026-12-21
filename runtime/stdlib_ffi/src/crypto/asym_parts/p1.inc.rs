// @sace-calls kem_secret_len
// @sace-calls random_vec
// @sace-calls deliver_secret
/// A fresh KEM secret key (seed format) for algorithm id `alg`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_kem_keygen(alg: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_secret(out, Kem::from_id(alg).and_then(|alg| random_vec(kem_secret_len(alg))))
}
// @sace-calls secret_arg
// @sace-calls kem_public_key
// @sace-calls deliver_bytes
/// The public key of KEM secret key `secret`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_kem_public_key(alg: i64, secret: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, Kem::from_id(alg).and_then(|alg| provider().kem_public_key(alg, &secret_arg(secret)?)))
}
// @sace-calls kem_coins_len
// @sace-calls random_vec
// @sace-calls deliver_secret
/// Fresh secret encapsulation coins for algorithm id `alg`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_kem_coins(alg: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_secret(out, Kem::from_id(alg).and_then(|alg| random_vec(kem_coins_len(alg))))
}
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls kem_encapsulate
/// The deterministic encapsulation of `coins` to `public`.
fn encapsulate(alg: i64, public: i64, coins: i64) -> Res<(Vec<u8>, Zeroizing<Vec<u8>>)> {
    let alg = Kem::from_id(alg)?;
    let coins = secret_arg(coins)?;
    provider().kem_encapsulate(alg, &bytes_arg(public)?, &coins)
}
// @sace-calls encapsulate
// @sace-calls deliver_bytes
/// The KEM ciphertext for `coins` encapsulated to `public`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_kem_encap_ciphertext(alg: i64, public: i64, coins: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, encapsulate(alg, public, coins).map(|(ct, _)| ct))
}
// @sace-calls encapsulate
// @sace-calls deliver_secret
/// The shared secret for `coins` encapsulated to `public`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_kem_encap_secret(alg: i64, public: i64, coins: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_secret(out, encapsulate(alg, public, coins).map(|(_, ss)| ss))
}
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls kem_decapsulate
// @sace-calls deliver_secret
/// The shared secret of `ciphertext` under KEM secret key `secret`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_kem_decapsulate(alg: i64, secret: i64, ciphertext: i64, out: Option<&mut i64>) -> i32 {
    let res = Kem::from_id(alg).and_then(|alg| {
        let secret = secret_arg(secret)?;
        provider().kem_decapsulate(alg, &secret, &bytes_arg(ciphertext)?)
    });
    ffi_helpers::deliver_secret(out, res)
}
// @sace-calls sig_seed_len
// @sace-calls random_vec
// @sace-calls sig_secret_from_seed
// @sace-calls deliver_secret
/// A fresh signature secret key for algorithm id `alg`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_sig_keygen(alg: i64, out: Option<&mut i64>) -> i32 {
    let res = Sig::from_id(alg).and_then(|alg| {
        let seed = random_vec(sig_seed_len(alg))?;
        provider().sig_secret_from_seed(alg, &seed)
    });
    ffi_helpers::deliver_secret(out, res)
}
// @sace-calls secret_arg
// @sace-calls sig_public_key
// @sace-calls deliver_bytes
/// The verification key of signature secret key `secret`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_sig_public_key(alg: i64, secret: i64, out: Option<&mut i64>) -> i32 {
    ffi_helpers::deliver_bytes(out, Sig::from_id(alg).and_then(|alg| provider().sig_public_key(alg, &secret_arg(secret)?)))
}
// @sace-calls random_vec
// @sace-calls signed_transcript
// @sace-calls sign
/// Signs the canonical transcript of `(version 1, alg, key_id, context, payload)`.
///
/// # Errors
///
/// [`ERR_POLICY`] for an unknown algorithm, key / argument errors from the provider.
pub fn sign_envelope(alg: i64, secret: &[u8], key_id: u64, payload: &[u8], context: &[u8]) -> Res<Vec<u8>> {
    let alg = Sig::from_id(alg)?;
    let alg_id = u32::try_from(alg.alg_id()).map_err(|_| ERR_POLICY)?;
    let transcript = signed_transcript(ENVELOPE_VERSION, alg_id, key_id, context, payload);
    let rnd = random_vec(32)?;
    let rnd: Zeroizing<[u8; 32]> = Zeroizing::new(rnd.as_slice().try_into().map_err(|_| ERR_POLICY)?);
    provider().sign(alg, secret, &transcript, SIGNED_FIPS_CONTEXT, &rnd)
}
