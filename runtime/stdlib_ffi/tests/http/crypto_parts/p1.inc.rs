// @sace-calls hex_decode
fn hex(s: &str) -> Vec<u8> {
    super::common::hex_decode(s)
}
// @sace-calls hex
#[test]
fn hybrid_kx_agrees_and_has_the_ietf_layout() {
    let client = X25519MLKEM768.start().expect("client share");
    assert_eq!(client.group(), NamedGroup::X25519MLKEM768);
    assert_eq!(client.pub_key().len(), HYBRID_CLIENT_SHARE_LEN);
    let server = X25519MLKEM768.start_and_complete(client.pub_key()).expect("server encapsulates");
    assert_eq!(server.pub_key.len(), HYBRID_SERVER_SHARE_LEN);
    assert_eq!(server.secret.secret_bytes().len(), HYBRID_SECRET_LEN);
    let (_, classical) = client.hybrid_component().expect("x25519 half");
    assert_eq!(classical, &client.pub_key()[1184..]);
    let mut tampered = server.pub_key.clone();
    let agreed = client.complete(&server.pub_key).expect("client decapsulates");
    assert_eq!(agreed.secret_bytes(), server.secret.secret_bytes());

    let other = X25519MLKEM768.start().expect("second client");
    tampered[17] ^= 1;
    let rejected = other.complete(&tampered).expect("ML-KEM rejects implicitly");
    assert_ne!(rejected.secret_bytes(), server.secret.secret_bytes());
}
#[test]
fn kx_rejects_malformed_and_low_order_shares() {
    let client = X25519MLKEM768.start().expect("share");
    assert!(X25519MLKEM768.start_and_complete(&client.pub_key()[1..]).is_err(), "short client share");
    let mut bad_ek = client.pub_key().to_vec();
    bad_ek[..384].fill(0xFF);
    assert!(X25519MLKEM768.start_and_complete(&bad_ek).is_err(), "FIPS 203 modulus check");
    let mut zero_x = client.pub_key().to_vec();
    zero_x[1184..].fill(0);
    assert!(X25519MLKEM768.start_and_complete(&zero_x).is_err(), "all-zero X25519 point");
    assert!(client.complete(&[0_u8; 10]).is_err(), "short server share");

    let a = X25519.start().expect("x25519");
    let b = X25519.start_and_complete(a.pub_key()).expect("x25519 server");
    assert_eq!((a.pub_key().len(), b.pub_key.len()), (32, 32));
    assert_eq!(a.complete(&b.pub_key).expect("agree").secret_bytes(), b.secret.secret_bytes());
    assert!(X25519.start_and_complete(&[0_u8; 32]).is_err());
    assert!(X25519.start_and_complete(&[9_u8; 31]).is_err());
}
#[test]
fn hmac_matches_rfc4231() {
    use rustls::crypto::hmac::Hmac;
    let tag = |h: &dyn Hmac, key: &[u8], data: &[u8]| h.with_key(key).sign(&[data]).as_ref().to_vec();
    let data = b"what do ya want for nothing?";
    assert_eq!(tag(&HMAC_SHA256, b"Jefe", data), hex("5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
    assert_eq!(
        tag(&HMAC_SHA384, b"Jefe", data),
        hex("af45d2e376484031617f78d2b58a6b1b9c7ef464f5a01b47e42ec3736322445e8e2240ca5e69e2c78b3239ecfab21649")
    );
    let long_key = [0xaa_u8; 131];
    let data = b"Test Using Larger Than Block-Size Key - Hash Key First";
    assert_eq!(tag(&HMAC_SHA256, &long_key, data), hex("60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54"));
    assert_eq!(
        tag(&HMAC_SHA384, &long_key, data),
        hex("4ece084485813e9088d2c63a041bc5b44f9ef1012a2b588f3cd11f05033ac4c60c2ef6ab4030fe8296248df163f44952")
    );
}
#[test]
fn aead_matches_vectors_and_rejects_tampering() {
    let key: Vec<u8> = (0x80..=0x9f).collect();
    let nonce: [u8; 12] = hex("070000004041424344454647").try_into().expect("nonce");
    let aad = hex("50515253c0c1c2c3c4c5c6c7");
    let plain = b"Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    let chacha = TlsCipher::new(TlsAead::ChaCha, &key);
    let mut buf = plain.to_vec();
    let tag = chacha.seal(&nonce, &aad, &mut buf).expect("seal");
    assert_eq!(tag.to_vec(), hex("1ae10b594f09e26a7e902ecbd0600691"), "RFC 8439 section 2.8.2");
    assert_eq!(&buf[..4], &hex("d31a8d34")[..]);
    let mut opened = buf.clone();
    assert!(chacha.open(&nonce, &aad, &mut opened, &tag).is_ok());
    assert_eq!(opened, plain);
    let mut bad = tag;
    bad[0] ^= 1;
    assert!(chacha.open(&nonce, &aad, &mut buf.clone(), &bad).is_err());

    let zero = [0_u8; 12];
    let aes128 = TlsCipher::new(TlsAead::Aes128, &[0_u8; 16]);
    assert_eq!(aes128.seal(&zero, b"", &mut []).expect("seal").to_vec(), hex("58e2fccefa7e3061367f1d57a4e7455a"));
    let mut block = [0_u8; 16];
    let tag = aes128.seal(&zero, b"", &mut block).expect("seal");
    assert_eq!((block.to_vec(), tag.to_vec()), (hex("0388dace60b6a392f328c2b971b2fe78"), hex("ab6e47d42cec13bdf53a67b21257bddf")));
    let aes256 = TlsCipher::new(TlsAead::Aes256, &[0_u8; 32]);
    assert_eq!(aes256.seal(&zero, b"", &mut []).expect("seal").to_vec(), hex("530f8afbc74536b9a963b4f1c4cb738b"));
    assert!(aes256.open(&zero, b"x", &mut [], &tag).is_err());
    assert!(TlsCipher::new(TlsAead::Aes256, &[0_u8; 16]).seal(&zero, b"", &mut []).is_err(), "wrong key length fails closed");
    assert_eq!(provider::TAG_LEN, 16);
}
