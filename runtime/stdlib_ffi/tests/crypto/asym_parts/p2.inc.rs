// @sace-calls sign_envelope
// @sace-calls verify_envelope
// @sace-calls signed_transcript
#[test]
fn envelope_transcripts_are_domain_separated_and_unambiguous() {
    let a = signed_transcript(1, 16, 1, b"ab", b"c");
    let b = signed_transcript(1, 16, 1, b"a", b"bc");
    assert_ne!(a, b, "length prefixes keep context / payload boundaries");
    assert_ne!(signed_transcript(1, 16, 1, b"", b""), sal_stdlib_ffi::crypto::envelope::sealed_aad(1, 16, 1, b""), "labels separate domains");
    let seed = [5_u8; 32];
    let sk = sal_stdlib_ffi::crypto::pq::pq_sig_secret(sal_stdlib_ffi::crypto::Sig::MlDsa65, &seed).expect("secret");
    let pk = sal_stdlib_ffi::crypto::pq::pq_sig_public(sal_stdlib_ffi::crypto::Sig::MlDsa65, &sk).expect("public");
    let sig = sign_envelope(ALG_ML_DSA_65, &sk, 3, b"payload", b"ctx").expect("sign");
    assert_eq!(verify_envelope(ALG_ML_DSA_65, &pk, 1, 16, 3, b"payload", b"ctx", &sig), Ok(()));
    assert_eq!(verify_envelope(ALG_ML_DSA_87, &pk, 1, 16, 3, b"payload", b"ctx", &sig), Err(ERR_POLICY), "algorithm confusion");
    let raw = sal_stdlib_ffi::crypto::pq::pq_sign(sal_stdlib_ffi::crypto::Sig::MlDsa65, &sk, b"payload", b"", &[0; 32]).expect("raw");
    assert_eq!(verify_envelope(ALG_ML_DSA_65, &pk, 1, 16, 3, b"payload", b"ctx", &raw), Err(ERR_CRYPTO), "a raw signature is not an envelope");
}
