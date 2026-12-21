// @sace-calls check_version
// @sace-calls signed_transcript
// @sace-calls verify
/// Verifies a `SignedEnvelope` against the expected algorithm `alg`: an envelope naming another
/// algorithm or version fails closed with [`ERR_POLICY`], a bad signature is `ERR_CRYPTO`.
///
/// # Errors
///
/// See above.
#[allow(clippy::too_many_arguments)]
pub fn verify_envelope(alg: i64, public: &[u8], version: u32, alg_id: u32, key_id: u64, payload: &[u8], context: &[u8], signature: &[u8]) -> Res<()> {
    let alg = Sig::from_id(alg)?;
    check_version(version)?;
    if i64::from(alg_id) != alg.alg_id() {
        return Err(ERR_POLICY);
    }
    let transcript = signed_transcript(version, alg_id, key_id, context, payload);
    provider().verify(alg, public, &transcript, SIGNED_FIPS_CONTEXT, signature)
}
// @sace-calls secret_arg
// @sace-calls bytes_arg
// @sace-calls sign_envelope
// @sace-calls deliver_bytes
/// The signature of a `SignedEnvelope` over `payload` / `context` by key `key_id`.
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_sign_envelope(alg: i64, secret: i64, key_id: u64, payload: i64, context: i64, out: Option<&mut i64>) -> i32 {
    let res = secret_arg(secret).and_then(|secret| sign_envelope(alg, &secret, key_id, &bytes_arg(payload)?, &bytes_arg(context)?));
    ffi_helpers::deliver_bytes(out, res)
}
// @sace-calls bytes_arg
/// The public bytes of four `Bytes` handles.
fn four_args(a: i64, b: i64, c: i64, d: i64) -> Res<[Vec<u8>; 4]> {
    Ok([bytes_arg(a)?, bytes_arg(b)?, bytes_arg(c)?, bytes_arg(d)?])
}
// @sace-calls four_args
// @sace-calls verify_envelope
// @sace-calls crypto_status
/// `ERR_OK` for a valid `SignedEnvelope`, `ERR_CRYPTO` for a forged or tampered one, `ERR_POLICY`
/// for an unknown or mismatched algorithm / version.
#[unsafe(no_mangle)]
#[allow(clippy::too_many_arguments)]
pub extern "C" fn sal_std_crypto_verify_envelope(
    alg: i64,
    public: i64,
    version: u32,
    alg_id: u32,
    key_id: u64,
    payload: i64,
    context: i64,
    signature: i64,
) -> i32 {
    let res = four_args(public, payload, context, signature)
        .and_then(|[public, payload, context, signature]| verify_envelope(alg, &public, version, alg_id, key_id, &payload, &context, &signature));
    ffi_helpers::status(res)
}
