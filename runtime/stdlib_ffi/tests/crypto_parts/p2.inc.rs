// @sace-calls cr_lock
// @sace-calls sal_std_crypto_aead_keygen
// @sace-calls sal_std_crypto_nonce_new
// @sace-calls sal_std_crypto_aead_seal
// @sace-calls sal_std_crypto_aead_open
// @sace-calls sal_std_crypto_nonce_discard
// @sace-calls sal_std_crypto_open_count
#[test]
fn nonces_are_single_use_even_through_raw_ffi() {
    let _guard = cr_lock();
    for alg in [ALG_CHACHA20_POLY1305, ALG_AES256_GCM] {
        let key = cr_out(|o| sal_std_crypto_aead_keygen(alg, o)).expect("key");
        let nonce = cr_out(|o| sal_std_crypto_nonce_new(o)).expect("nonce");
        let pt = cr_bytes(b"attack at dawn");
        let aad = cr_bytes(b"header");
        let wire = cr_read(|o| sal_std_crypto_aead_seal(alg, key, nonce, pt, aad, o)).expect("seal");
        assert_eq!(wire.len(), 12 + 14 + 16);
        let (n, ct) = wire.split_at(12);
        assert_eq!(cr_read(|o| sal_std_crypto_aead_open(alg, key, cr_bytes(n), cr_bytes(ct), aad, o)), Ok(b"attack at dawn".to_vec()));
        assert_eq!(cr_out(|o| sal_std_crypto_aead_seal(alg, key, nonce, pt, aad, o)), Err(ERR_INVALID_HANDLE), "nonce reuse");
        assert_eq!(sal_std_crypto_nonce_discard(nonce), ERR_INVALID_HANDLE, "a used nonce cannot be discarded");
        let burned = cr_out(|o| sal_std_crypto_nonce_new(o)).expect("nonce");
        assert_eq!(cr_out(|o| sal_std_crypto_aead_seal(99, key, burned, pt, aad, o)), Err(ERR_POLICY), "unknown alg fails closed");
        assert_eq!(sal_std_crypto_nonce_discard(burned), ERR_INVALID_HANDLE, "a failed seal still burns its nonce");
        let unused = cr_out(|o| sal_std_crypto_nonce_new(o)).expect("nonce");
        assert_eq!(sal_std_crypto_nonce_discard(unused), ERR_OK);
        assert_eq!(sal_std_crypto_nonce_discard(unused), ERR_INVALID_HANDLE);
    }
    assert_eq!(cr_out(|o| sal_std_crypto_aead_keygen(0, o)), Err(ERR_POLICY));
    assert_eq!(sal_std_crypto_open_count(), 0, "no nonce or ring leaked");
}
// @sace-calls sal_std_crypto_random_bytes
// @sace-calls sal_std_crypto_ct_eq
// @sace-calls sal_std_crypto_secret_eq
#[test]
fn random_bytes_and_constant_time_compare() {
    let a = cr_read(|o| sal_std_crypto_random_bytes(64, o)).expect("random");
    let b = cr_read(|o| sal_std_crypto_random_bytes(64, o)).expect("random");
    assert_eq!(a.len(), 64);
    assert_ne!(a, b, "two CSPRNG draws differ");
    assert_eq!(cr_read(|o| sal_std_crypto_random_bytes(0, o)), Ok(Vec::new()));
    assert_eq!(cr_out(|o| sal_std_crypto_random_bytes(-5, o)), Err(ERR_INVALID_ARG));
    assert_eq!(cr_out(|o| sal_std_crypto_random_bytes((1 << 20) + 1, o)), Err(ERR_LIMIT));
    assert_eq!(sal_std_crypto_ct_eq(cr_bytes(b"same"), cr_bytes(b"same")), 1);
    assert_eq!(sal_std_crypto_ct_eq(cr_bytes(b"same"), cr_bytes(b"samf")), 0);
    assert_eq!(sal_std_crypto_ct_eq(cr_bytes(b"same"), cr_bytes(b"sam")), 0);
    assert_eq!(sal_std_crypto_ct_eq(cr_bytes(b""), cr_bytes(b"")), 1);
    assert_eq!(sal_std_crypto_ct_eq(0, cr_bytes(b"")), 0, "invalid handle is never equal");
    assert_eq!(sal_std_crypto_secret_eq(cr_secret(b"k"), cr_secret(b"k")), 1);
    assert_eq!(sal_std_crypto_secret_eq(cr_secret(b"k"), cr_secret(b"j")), 0);
}
// @sace-calls stdlib_jit_symbols
#[test]
fn every_crypto_export_is_registered_once() {
    let names: Vec<&str> = stdlib_jit_symbols().iter().map(|(name, _)| *name).collect();
    let unique: BTreeSet<&str> = names.iter().copied().collect();
    assert_eq!(unique.len(), names.len(), "duplicate JIT symbol");
    let ours: Vec<&str> = names.iter().copied().filter(|n| n.starts_with("sal_std_crypto_")).collect();
    assert_eq!(ours.len(), 46, "{ours:?}");
    let mut sorted = ours.clone();
    sorted.sort_unstable();
    assert_eq!(sorted, ours, "crypto exports are registered in name order");
    for want in ["sal_std_crypto_keyring_seal", "sal_std_crypto_kem_decapsulate", "sal_std_crypto_compat_rsa_pss_verify", "sal_std_crypto_open_count"] {
        assert!(ours.contains(&want), "{want} missing");
    }
    assert!(stdlib_jit_symbols().iter().all(|(_, addr)| !addr.is_null()));
}
