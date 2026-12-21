/// Seals `plaintext` / `context` with `ring` under a fresh nonce; the decoded envelope.
fn seal(ring: i64, plaintext: &[u8], context: &[u8]) -> Result<SealedParts, i32> {
    let nonce = cr_out(|o| sal_std_crypto_nonce_new(o)).expect("nonce");
    cr_read(|o| sal_std_crypto_keyring_seal(ring, nonce, cr_bytes(plaintext), cr_bytes(context), o)).map(|w| decode_sealed(&w).expect("wire"))
}
/// Opens `env` for `context` with `ring`.
fn open(ring: i64, env: &SealedParts, context: &[u8]) -> Result<Vec<u8>, i32> {
    cr_read(|o| {
        sal_std_crypto_keyring_open(ring, env.version, env.alg_id, env.key_id, cr_bytes(&env.nonce), cr_bytes(&env.ciphertext), cr_bytes(context), o)
    })
}
// @sace-calls cr_lock
// @sace-calls seal
// @sace-calls open
// @sace-calls sal_std_crypto_keyring_new
// @sace-calls sal_std_crypto_keyring_rotate
// @sace-calls sal_std_crypto_keyring_active_id
// @sace-calls sal_std_crypto_keyring_key_status
// @sace-calls sal_std_crypto_keyring_retire
// @sace-calls sal_std_crypto_keyring_revoke
// @sace-calls sal_std_crypto_keyring_close
// @sace-calls sal_std_crypto_open_count
#[test]
fn keyring_rotation_lifecycle_fails_closed_after_revocation() {
    let _guard = cr_lock();
    for alg in [ALG_CHACHA20_POLY1305, ALG_AES256_GCM] {
        let ring = cr_out(|o| sal_std_crypto_keyring_new(POLICY_PQ_STRICT, alg, o)).expect("ring");
        assert_eq!(cr_out(|o| sal_std_crypto_keyring_active_id(ring, o)), Ok(1));
        let old = seal(ring, b"ledger row 1", b"tenant-a").expect("seal with key 1");
        assert_eq!((old.version, i64::from(old.alg_id), old.key_id), (1, alg, 1));
        assert_eq!(cr_out(|o| sal_std_crypto_keyring_rotate(ring, o)), Ok(2));
        assert_eq!(sal_std_crypto_keyring_key_status(ring, 1), 1, "the old key is retired");
        assert_eq!(open(ring, &old, b"tenant-a"), Ok(b"ledger row 1".to_vec()), "a retired key still opens");
        let new = seal(ring, b"ledger row 2", b"tenant-a").expect("seal with key 2");
        assert_eq!(new.key_id, 2, "new seals use the new active key");
        assert_eq!(open(ring, &new, b"tenant-b"), Err(ERR_CRYPTO), "wrong context");
        let forged = SealedParts { key_id: 1, ..new.clone() };
        assert_eq!(open(ring, &forged, b"tenant-a"), Err(ERR_CRYPTO), "the key id is bound as AAD");
        assert_eq!(open(ring, &SealedParts { version: 2, ..new.clone() }, b"tenant-a"), Err(ERR_POLICY), "unknown version");
        assert_eq!(open(ring, &SealedParts { alg_id: 77, ..new.clone() }, b"tenant-a"), Err(ERR_POLICY), "unknown algorithm");
        assert_eq!(open(ring, &SealedParts { key_id: 9, ..new.clone() }, b"tenant-a"), Err(ERR_NO_KEY), "unknown key");
        let mut tampered = new.clone();
        tampered.ciphertext[0] ^= 1;
        assert_eq!(open(ring, &tampered, b"tenant-a"), Err(ERR_CRYPTO), "tampered ciphertext");
        assert_eq!(sal_std_crypto_keyring_revoke(ring, 1), ERR_OK);
        assert_eq!(sal_std_crypto_keyring_key_status(ring, 1), 2);
        assert_eq!(open(ring, &old, b"tenant-a"), Err(ERR_POLICY), "a revoked key fails closed");
        assert_eq!(sal_std_crypto_keyring_retire(ring, 1), ERR_POLICY, "a revoked key cannot come back");
        assert_eq!(open(ring, &new, b"tenant-a"), Ok(b"ledger row 2".to_vec()), "key 2 is unaffected");
        assert_eq!(sal_std_crypto_keyring_retire(ring, 2), ERR_OK);
        assert_eq!(cr_out(|o| sal_std_crypto_keyring_active_id(ring, o)), Err(ERR_NO_KEY));
        assert_eq!(seal(ring, b"x", b"y").map(|e| e.key_id), Err(ERR_NO_KEY), "a retired key never seals");
        assert_eq!(open(ring, &new, b"tenant-a"), Ok(b"ledger row 2".to_vec()), "retired keys open");
        assert_eq!(cr_out(|o| sal_std_crypto_keyring_rotate(ring, o)), Ok(3), "ids are never reused");
        assert_eq!(seal(ring, b"x", b"y").map(|e| e.key_id), Ok(3));
        assert_eq!(sal_std_crypto_keyring_revoke(ring, 3), ERR_OK);
        assert_eq!(seal(ring, b"x", b"y").map(|e| e.key_id), Err(ERR_NO_KEY), "revoking the active key stops sealing");
        assert_eq!(sal_std_crypto_keyring_retire(ring, 42), ERR_NO_KEY);
        assert_eq!(sal_std_crypto_keyring_key_status(ring, 42), -1);
        assert_eq!(sal_std_crypto_keyring_close(ring), ERR_OK);
        assert_eq!(sal_std_crypto_keyring_close(ring), ERR_INVALID_HANDLE, "double close");
        assert_eq!(open(ring, &new, b"tenant-a"), Err(ERR_INVALID_HANDLE), "a closed ring opens nothing");
        assert_eq!(seal(ring, b"x", b"y").map(|e| e.key_id), Err(ERR_INVALID_HANDLE));
    }
    assert_eq!(cr_out(|o| sal_std_crypto_keyring_new(2, ALG_CHACHA20_POLY1305, o)), Err(ERR_POLICY), "unknown policy");
    assert_eq!(cr_out(|o| sal_std_crypto_keyring_new(POLICY_HYBRID, 3, o)), Err(ERR_POLICY), "unknown AEAD");
    assert_eq!(sal_std_crypto_keyring_open_count(), 0);
    assert_eq!(sal_std_crypto_open_count(), 0, "zero leaked handles");
}
// @sace-calls encode_sealed
// @sace-calls decode_sealed
#[test]
fn sealed_wire_form_round_trips() {
    let parts = SealedParts { version: 1, alg_id: 2, key_id: 0x0102_0304_0506_0708, nonce: [9; 12], ciphertext: vec![1, 2, 3] };
    let wire = encode_sealed(&parts);
    assert_eq!(wire[..16], cr_hex("00000001000000020102030405060708")[..]);
    assert_eq!(decode_sealed(&wire), Ok(parts));
    assert!(decode_sealed(&wire[..27]).is_err(), "short header");
}
// @sace-calls sal_std_crypto_compat_ed25519_keygen
// @sace-calls sal_std_crypto_compat_p256_keygen
// @sace-calls sal_std_crypto_compat_sha256
// @sace-calls sal_std_crypto_compat_rsa_pss_verify
// @sace-calls sal_std_crypto_compat_ed25519_verify
// @sace-calls sal_std_crypto_compat_p256_verify
// @sace-calls sal_std_crypto_compat_p256_ecdh
#[test]
fn compat_is_rejected_under_post_quantum_strict() {
    for policy in [POLICY_PQ_STRICT, 7, -1] {
        let b = cr_bytes(b"m");
        let s = cr_secret(&[1; 32]);
        assert_eq!(cr_out(|o| sal_std_crypto_compat_ed25519_keygen(policy, o)), Err(ERR_POLICY));
        assert_eq!(cr_out(|o| sal_std_crypto_compat_ed25519_public_key(policy, s, o)), Err(ERR_POLICY));
        assert_eq!(cr_out(|o| sal_std_crypto_compat_ed25519_sign(policy, s, b, o)), Err(ERR_POLICY));
        assert_eq!(sal_std_crypto_compat_ed25519_verify(policy, b, b, b), ERR_POLICY);
        assert_eq!(cr_out(|o| sal_std_crypto_compat_p256_keygen(policy, o)), Err(ERR_POLICY));
        assert_eq!(cr_out(|o| sal_std_crypto_compat_p256_public_key(policy, s, o)), Err(ERR_POLICY));
        assert_eq!(cr_out(|o| sal_std_crypto_compat_p256_sign(policy, s, b, o)), Err(ERR_POLICY));
        assert_eq!(sal_std_crypto_compat_p256_verify(policy, b, b, b), ERR_POLICY);
        assert_eq!(cr_out(|o| sal_std_crypto_compat_p256_ecdh(policy, s, b, o)), Err(ERR_POLICY));
        assert_eq!(sal_std_crypto_compat_rsa_pss_verify(policy, b, b, b), ERR_POLICY);
        assert_eq!(cr_out(|o| sal_std_crypto_compat_sha256(policy, b, o)), Err(ERR_POLICY));
    }
}
const RSA_SPKI: &str = "30820122300d06092a864886f70d01010105000382010f003082010a0282010100ea036294f3fef0439f01b5949b07e2a1213196e004eac32d2de6428e0351b613432dd5924f22674d4bec29d48ba6fe683b42cda1fc334e9d57e12407daac524f421ab07405835e52fd99481566d5d3f27426490a220ba8c4fbd904e0be7b3dccf4c27318a2484097b3adbe713bf836ceacdb9d51c13a2015e466e721c03ef82b87f9a7b5765751186d3dcdb68de77c1a4b547b3e6085bd5eb84488c32de647a9e9a5645ec6c15edda84471ef876ea2e4a3477ce60fc59360cf41cd665a72f1f21fe9e7c64d2464fe0bb3f1c5a62e00c7ed3dd3389760587a18000b4ccecb7bbcb23d89557de424e433aefed62249e0a2ad34bdb750d99f1f2bd31a307abe9a130203010001";
const RSA_PSS_SIG: &str = "b55b06e1ae1e432982e188fa8a10d524c2a99d82a4531c012a14e1395e6151fe414f9ba7a45e1177e1272a0b0792088fb0e746d55aa3956e08036590b24f1c9fbc045b8ecc30f431855d844b82453f3b60ac4760ee1d5742726fcd878eaf276d19dc12c43d51519333d7c9890b0cf37ffca920557e669a21f36f7ec47092d9889219da5fcc3d61523036b105b824bb2f1b56e17314e98abfa731c42b72d9464a983568771b5326182edd431f72bd68cea36e444c6f609468a248054c910ad60512b41234b49f785bbe2954cf3c4dcc6f09b2e914102efe89e032fcbfe4bed81ca857f41c4203ca333b4c24ca09f5e372af46d2ae897f51804b933a310f88797f";
