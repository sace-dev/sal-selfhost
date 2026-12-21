/// FIPS 204 / 205 verification; any malformed or wrong signature is `ERR_CRYPTO`.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a public key of the wrong length, `ERR_CRYPTO` for a bad signature.
pub fn pq_verify(alg: Sig, public: &[u8], message: &[u8], context: &[u8], signature: &[u8]) -> Res<()> {
    match alg {
        Sig::MlDsa65 => mldsa_verify_arm!(ml_dsa_65, MLDSA65VerificationKey, MLDSA65Signature, public, message, context, signature),
        Sig::MlDsa87 => mldsa_verify_arm!(ml_dsa_87, MLDSA87VerificationKey, MLDSA87Signature, public, message, context, signature),
        Sig::SlhDsa128s => {
            let vk = slh_dsa::VerifyingKey::<Sha2_128s>::try_from(public).map_err(|_| ERR_INVALID_KEY)?;
            let sig = slh_dsa::Signature::<Sha2_128s>::try_from(signature).map_err(|_| ERR_CRYPTO)?;
            vk.try_verify_with_context(message, context, &sig).map_err(|_| ERR_CRYPTO)
        }
    }
}
