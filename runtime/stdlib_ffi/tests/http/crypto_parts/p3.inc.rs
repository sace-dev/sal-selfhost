// @sace-calls hex
/// RFC 6979 A.2.6 with SHA-384 and the message "sample".
#[test]
fn p384_accepts_the_rfc6979_signature_and_nothing_near_it() {
    let public = hex(concat!(
        "04ec3a4e415b4e19a4568618029f427fa5da9a8bc4ae92e02e06aae5286b300c64def8f0ea9055866064a254515480bc13",
        "8015d9b72d7d57244ea8ef9ac0c621896708a59367f9dfb9f54ca84b3f1c9db1288b231c3ae0d4fe7344fd2533264720"
    ));
    let signature = hex(concat!(
        "306602310094edbb92a5ecb8aad4736e56c691916b3f88140666ce9fa73d64c4ea95ad133c81a648152e44acf96e36dd1e80fabe46",
        "02310099ef4aeb15f178cea1fe40db2603138f130e740a19624526203b6351d0a3a94fa329c145786e679e7b82c71a38628ac8"
    ));
    assert!(ECDSA_P384_SHA384.verify_signature(&public, b"sample", &signature).is_ok());
    assert!(ECDSA_P384_SHA384.verify_signature(&public, b"samplf", &signature).is_err(), "another message");
    for index in 0..signature.len() {
        let mut bad = signature.clone();
        bad[index] ^= 1;
        assert!(ECDSA_P384_SHA384.verify_signature(&public, b"sample", &bad).is_err(), "byte {index} of the signature");
    }
    for length in [0, 1, signature.len() - 1] {
        assert!(ECDSA_P384_SHA384.verify_signature(&public, b"sample", &signature[..length]).is_err(), "cut to {length}");
    }
    let mut off_curve = public.clone();
    off_curve[96] ^= 1;
    assert!(ECDSA_P384_SHA384.verify_signature(&off_curve, b"sample", &signature).is_err(), "a key off the curve");
    let zeros = hex("3006020100020100");
    assert!(ECDSA_P384_SHA384.verify_signature(&public, b"sample", &zeros).is_err(), "r = s = 0");
    assert!(ECDSA_P256_SHA256.verify_signature(&public, b"sample", &signature).is_err(), "P-256 takes no P-384 key");
}
