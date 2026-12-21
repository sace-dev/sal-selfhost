/// Serializes tests that create nonces or key rings, so `sal_std_crypto_open_count` is exact.
static TABLES: Mutex<()> = Mutex::new(());
/// The table lock (recovering from a poisoned lock after a failed test).
pub(crate) fn cr_lock() -> MutexGuard<'static, ()> {
    TABLES.lock().unwrap_or_else(PoisonError::into_inner)
}
// @sace-calls link_runtime
// @sace-calls make_sal_bytes
/// A fresh runtime `Bytes` handle holding `data`.
// @sace-calls sal_bytes
pub(crate) fn cr_bytes(data: &[u8]) -> i64 {
    common::sal_bytes(data)
}
// @sace-calls sal_secret
pub(crate) fn cr_secret(data: &[u8]) -> i64 {
    common::sal_secret(data)
}
// @sace-calls call_ok
pub(crate) fn cr_out(f: impl FnOnce(Option<&mut i64>) -> i32) -> Result<i64, i32> {
    common::call_ok(f)
}
pub(crate) fn cr_read(f: impl FnOnce(Option<&mut i64>) -> i32) -> Result<Vec<u8>, i32> {
    let h = cr_out(f)?;
    Ok(read_sal_bytes(h).expect("runtime bytes"))
}
// @sace-calls hex_decode
pub(crate) fn cr_hex(text: &str) -> Vec<u8> {
    common::hex_decode(text)
}
#[test]
fn sha3_and_shake256_match_fips_202_vectors() {
    let vectors = [
        (&b""[..], "a7ffc6f8bf1ed76651c14756a061d662f580ff4de43b49fa82d80a4b80f8434a", "a69f73cca23a9ac5c8b567dc185a756e97c982164fe25859e0d1dcc1475c80a615b2123af1f5f94c11e3e9402c3ac558f500199d95b6d3e301758586281dcd26", "46b9dd2b0ba88d13233b3feb743eeb243fcd52ea62b81b82b50c27646ed5762f"),
        (&b"abc"[..], "3a985da74fe225b2045c172d6bd390bd855f086e3e9d525b46bfe24511431532", "b751850b1a57168a5693cd924b6b096e08f621827444f70d884f5d0240d2712e10e116e9192af3c91a7ec57647e3934057340b4cf408d5a56592f8274eec53f0", "483366601360a8771c6863080cc4114d8db44530f8f1e1ee4f94ea37e78b5739"),
    ];
    for (msg, s256, s512, shake) in vectors {
        assert_eq!(cr_read(|o| sal_std_crypto_sha3_256(cr_bytes(msg), o)), Ok(cr_hex(s256)), "{msg:?}");
        assert_eq!(cr_read(|o| sal_std_crypto_sha3_512(cr_bytes(msg), o)), Ok(cr_hex(s512)), "{msg:?}");
        assert_eq!(cr_read(|o| sal_std_crypto_shake256(cr_bytes(msg), 32, o)), Ok(cr_hex(shake)), "{msg:?}");
    }
    let long = cr_read(|o| sal_std_crypto_shake256(cr_bytes(b"abc"), 200, o)).expect("200-byte XOF");
    assert_eq!(long.len(), 200);
    assert_eq!(long[..32], cr_hex(vectors[1].3)[..], "XOF output is a prefix-extension");
    assert_eq!(cr_out(|o| sal_std_crypto_shake256(cr_bytes(b"x"), -1, o)), Err(ERR_INVALID_ARG));
    assert_eq!(cr_out(|o| sal_std_crypto_shake256(cr_bytes(b"x"), (1 << 20) + 1, o)), Err(ERR_LIMIT));
    assert_eq!(cr_out(|o| sal_std_crypto_sha3_256(0, o)), Err(ERR_INVALID_ARG), "invalid handle");
    assert_eq!(sal_std_crypto_sha3_256(cr_bytes(b"x"), None), ERR_INVALID_ARG, "null out");
}
// @sace-calls cr_read
// @sace-calls cr_secret
// @sace-calls sal_std_crypto_blake3
// @sace-calls sal_std_crypto_blake3_keyed
#[test]
fn blake3_matches_the_official_vectors() {
    assert_eq!(cr_read(|o| sal_std_crypto_blake3(cr_bytes(b""), o)), Ok(cr_hex("af1349b9f5f9a1a6a0404dea36dcc9499bcb25c9adc112b7cc9a93cae41f3262")));
    assert_eq!(cr_read(|o| sal_std_crypto_blake3(cr_bytes(b"abc"), o)), Ok(cr_hex("6437b3ac38465133ffb63b75273a8db548c558465d79db03fd359c6cd5bd9d85")));
    let key = cr_secret(b"whats the Elvish word for friend");
    assert_eq!(cr_read(|o| sal_std_crypto_blake3_keyed(key, cr_bytes(b""), o)), Ok(cr_hex("92b2b75604ed3c761f9d6f62392c8a9227ad0ea3f09573e783f1498a4ed60d26")));
    assert_eq!(cr_out(|o| sal_std_crypto_blake3_keyed(cr_secret(b"short"), cr_bytes(b""), o)), Err(sal_stdlib_ffi::crypto::ERR_INVALID_KEY));
}
// @sace-calls aead_seal
// @sace-calls aead_open
// @sace-calls provider
#[test]
fn aead_matches_rfc_8439_and_nist_gcm_vectors() {
    let key: Vec<u8> = (0x80_u8..=0x9f).collect();
    let nonce = cr_hex("070000004041424344454647");
    let aad = cr_hex("50515253c0c1c2c3c4c5c6c7");
    let pt = b"Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    let sealed = provider().aead_seal(Aead::ChaCha20Poly1305, &key, &nonce, &aad, pt).expect("seal");
    let want = "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d26586cec64b61161ae10b594f09e26a7e902ecbd0600691";
    assert_eq!(sealed, cr_hex(want));
    assert_eq!(provider().aead_open(Aead::ChaCha20Poly1305, &key, &nonce, &aad, &sealed).map(|p| p.to_vec()), Ok(pt.to_vec()));
    let zero = [0_u8; 32];
    let iv = [0_u8; 12];
    assert_eq!(provider().aead_seal(Aead::Aes256Gcm, &zero, &iv, b"", b""), Ok(cr_hex("530f8afbc74536b9a963b4f1c4cb738b")));
    let block = provider().aead_seal(Aead::Aes256Gcm, &zero, &iv, b"", &[0_u8; 16]);
    assert_eq!(block, Ok(cr_hex("cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919")));
    for alg in [Aead::ChaCha20Poly1305, Aead::Aes256Gcm] {
        let sealed = provider().aead_seal(alg, &key, &nonce, &aad, pt).expect("seal");
        let mut bad_tag = sealed.clone();
        if let Some(last) = bad_tag.last_mut() {
            *last ^= 1;
        }
        let mut bad_body = sealed.clone();
        bad_body[0] ^= 0x80;
        let mut bad_nonce = nonce.clone();
        bad_nonce[11] ^= 1;
        let mut bad_key = key.clone();
        bad_key[0] ^= 1;
        assert_eq!(provider().aead_open(alg, &key, &nonce, &aad, &bad_tag).map(|p| p.to_vec()), Err(ERR_CRYPTO), "{alg:?} tag");
        assert_eq!(provider().aead_open(alg, &key, &nonce, &aad, &bad_body).map(|p| p.to_vec()), Err(ERR_CRYPTO), "{alg:?} body");
        assert_eq!(provider().aead_open(alg, &key, &nonce, b"other aad", &sealed).map(|p| p.to_vec()), Err(ERR_CRYPTO), "{alg:?} aad");
        assert_eq!(provider().aead_open(alg, &key, &bad_nonce, &aad, &sealed).map(|p| p.to_vec()), Err(ERR_CRYPTO), "{alg:?} nonce");
        assert_eq!(provider().aead_open(alg, &bad_key, &nonce, &aad, &sealed).map(|p| p.to_vec()), Err(ERR_CRYPTO), "{alg:?} key");
        assert_eq!(provider().aead_open(alg, &key, &nonce, &aad, &sealed[..15]).map(|p| p.to_vec()), Err(ERR_CRYPTO), "{alg:?} short");
    }
}
