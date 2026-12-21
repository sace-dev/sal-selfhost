// @sace-calls sal_std_crypto_compat_ed25519_public_key
// @sace-calls sal_std_crypto_compat_ed25519_sign
// @sace-calls sal_std_crypto_compat_ed25519_verify
// @sace-calls sal_std_crypto_compat_rsa_pss_verify
// @sace-calls sal_std_crypto_compat_sha256
#[test]
fn compat_ed25519_rsa_pss_and_sha256_work_under_hybrid_preferred() {
    let p = POLICY_HYBRID;
    let sk = cr_secret(&cr_hex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60"));
    let pk = cr_read(|o| sal_std_crypto_compat_ed25519_public_key(p, sk, o)).expect("public");
    assert_eq!(pk, cr_hex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a"));
    let sig = cr_read(|o| sal_std_crypto_compat_ed25519_sign(p, sk, cr_bytes(b""), o)).expect("sign");
    let want = "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b";
    assert_eq!(sig, cr_hex(want), "RFC 8032 test 1");
    assert_eq!(sal_std_crypto_compat_ed25519_verify(p, cr_bytes(&pk), cr_bytes(b""), cr_bytes(&sig)), ERR_OK);
    assert_eq!(sal_std_crypto_compat_ed25519_verify(p, cr_bytes(&pk), cr_bytes(b"x"), cr_bytes(&sig)), ERR_CRYPTO);
    assert_eq!(sal_std_crypto_compat_ed25519_verify(p, cr_bytes(&pk[1..]), cr_bytes(b""), cr_bytes(&sig)), ERR_INVALID_KEY);
    let fresh = cr_out(|o| sal_std_crypto_compat_ed25519_keygen(p, o)).expect("keygen");
    assert_ne!(cr_read(|o| sal_std_crypto_compat_ed25519_public_key(p, fresh, o)), Ok(pk));
    let (der, msg, rsa_sig) = (cr_hex(RSA_SPKI), b"sal compat rsa-pss", cr_hex(RSA_PSS_SIG));
    assert_eq!(sal_std_crypto_compat_rsa_pss_verify(p, cr_bytes(&der), cr_bytes(msg), cr_bytes(&rsa_sig)), ERR_OK);
    assert_eq!(sal_std_crypto_compat_rsa_pss_verify(p, cr_bytes(&der), cr_bytes(b"sal compat rsa-psS"), cr_bytes(&rsa_sig)), ERR_CRYPTO);
    let mut bad = rsa_sig.clone();
    bad[100] ^= 1;
    assert_eq!(sal_std_crypto_compat_rsa_pss_verify(p, cr_bytes(&der), cr_bytes(msg), cr_bytes(&bad)), ERR_CRYPTO);
    assert_eq!(sal_std_crypto_compat_rsa_pss_verify(p, cr_bytes(&der[..100]), cr_bytes(msg), cr_bytes(&rsa_sig)), ERR_INVALID_KEY);
    let digest = cr_read(|o| sal_std_crypto_compat_sha256(p, cr_bytes(b"abc"), o));
    assert_eq!(digest, Ok(cr_hex("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")));
}
// @sace-calls sal_std_crypto_compat_p256_keygen
// @sace-calls sal_std_crypto_compat_p256_public_key
// @sace-calls sal_std_crypto_compat_p256_sign
// @sace-calls sal_std_crypto_compat_p256_verify
// @sace-calls sal_std_crypto_compat_p256_ecdh
#[test]
fn compat_p256_signs_verifies_and_agrees_under_hybrid_preferred() {
    let p = POLICY_HYBRID;
    let alice = cr_out(|o| sal_std_crypto_compat_p256_keygen(p, o)).expect("keygen");
    let bob = cr_out(|o| sal_std_crypto_compat_p256_keygen(p, o)).expect("keygen");
    let alice_pk = cr_read(|o| sal_std_crypto_compat_p256_public_key(p, alice, o)).expect("public");
    let bob_pk = cr_read(|o| sal_std_crypto_compat_p256_public_key(p, bob, o)).expect("public");
    assert_eq!((alice_pk.len(), alice_pk[0]), (65, 4), "uncompressed SEC1");
    let sig = cr_read(|o| sal_std_crypto_compat_p256_sign(p, alice, cr_bytes(b"hello"), o)).expect("sign");
    assert_eq!(sig.len(), 64);
    assert_eq!(sal_std_crypto_compat_p256_verify(p, cr_bytes(&alice_pk), cr_bytes(b"hello"), cr_bytes(&sig)), ERR_OK);
    assert_eq!(sal_std_crypto_compat_p256_verify(p, cr_bytes(&alice_pk), cr_bytes(b"hellO"), cr_bytes(&sig)), ERR_CRYPTO);
    assert_eq!(sal_std_crypto_compat_p256_verify(p, cr_bytes(&bob_pk), cr_bytes(b"hello"), cr_bytes(&sig)), ERR_CRYPTO);
    assert_eq!(sal_std_crypto_compat_p256_verify(p, cr_bytes(&alice_pk[..64]), cr_bytes(b"hello"), cr_bytes(&sig)), ERR_INVALID_KEY);
    let ab = cr_read(|o| sal_std_crypto_compat_p256_ecdh(p, alice, cr_bytes(&bob_pk), o)).expect("ecdh");
    let ba = cr_read(|o| sal_std_crypto_compat_p256_ecdh(p, bob, cr_bytes(&alice_pk), o)).expect("ecdh");
    assert_eq!((ab.len(), &ab), (32, &ba), "both sides agree");
    assert_eq!(cr_out(|o| sal_std_crypto_compat_p256_ecdh(p, alice, cr_bytes(&[4; 65]), o)), Err(ERR_INVALID_KEY), "off-curve point");
    assert_eq!(cr_out(|o| sal_std_crypto_compat_p256_sign(p, cr_secret(&[0; 32]), cr_bytes(b"x"), o)), Err(ERR_INVALID_KEY), "zero scalar");
}
