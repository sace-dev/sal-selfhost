/// The `DigestInfo` DER prefix of SHA-256 (RFC 8017 section 9.2, note 1).
const DIGEST_INFO_SHA256: &[u8] = &[0x30, 0x31, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20];
/// The `DigestInfo` DER prefix of SHA-384.
const DIGEST_INFO_SHA384: &[u8] = &[0x30, 0x41, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x02, 0x05, 0x00, 0x04, 0x30];
/// The `DigestInfo` DER prefix of SHA-512.
const DIGEST_INFO_SHA512: &[u8] = &[0x30, 0x51, 0x30, 0x0d, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40];
/// A SHA-2 variant used by an RSA signature algorithm.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ShaKind {
    /// SHA-256.
    Sha256,
    /// SHA-384.
    Sha384,
    /// SHA-512.
    Sha512,
}
impl ShaKind {
    /// The digest of `message` and its `DigestInfo` prefix.
    fn digest_info(self, message: &[u8]) -> (&'static [u8], Vec<u8>) {
        match self {
            Self::Sha256 => (DIGEST_INFO_SHA256, Sha256::digest(message).as_slice().to_vec()),
            Self::Sha384 => (DIGEST_INFO_SHA384, Sha384::digest(message).as_slice().to_vec()),
            Self::Sha512 => (DIGEST_INFO_SHA512, Sha512::digest(message).as_slice().to_vec()),
        }
    }
}
/// Ed25519 (RFC 8032) with strict verification (no small-order keys, canonical `S`).
#[derive(Debug)]
pub struct Ed25519Verify;
impl SignatureVerificationAlgorithm for Ed25519Verify {
    // @sace-calls ed25519_verify
    fn verify_signature(&self, public_key: &[u8], message: &[u8], signature: &[u8]) -> Result<(), InvalidSignature> {
        ed25519_verify(public_key, message, signature).map_err(|_| InvalidSignature)
    }

    fn public_key_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::ED25519
    }

    fn signature_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::ED25519
    }
}
/// ECDSA over P-256 with SHA-256 and a DER-encoded signature.
#[derive(Debug)]
pub struct EcdsaP256Verify;
impl SignatureVerificationAlgorithm for EcdsaP256Verify {
    // @sace-calls p256_verify_der
    fn verify_signature(&self, public_key: &[u8], message: &[u8], signature: &[u8]) -> Result<(), InvalidSignature> {
        p256_verify_der(public_key, message, signature).map_err(|_| InvalidSignature)
    }

    fn public_key_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::ECDSA_P256
    }

    fn signature_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::ECDSA_SHA256
    }
}
/// ECDSA over P-384 with SHA-384 and a DER-encoded signature.
#[derive(Debug)]
pub struct EcdsaP384Verify;
impl SignatureVerificationAlgorithm for EcdsaP384Verify {
    // @sace-calls p384_verify_der
    fn verify_signature(&self, public_key: &[u8], message: &[u8], signature: &[u8]) -> Result<(), InvalidSignature> {
        p384_verify_der(public_key, message, signature).map_err(|_| InvalidSignature)
    }

    fn public_key_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::ECDSA_P384
    }

    fn signature_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::ECDSA_SHA384
    }
}
/// RSASSA-PKCS1-v1_5 verification (RFC 8017 section 8.2.2).
fn rsa_pkcs1_check(key: &rsa::PublicKey, prefix: &[u8], digest: &[u8], signature: &[u8]) -> Result<(), InvalidSignature> {
    use rsa::traits::PublicKeyParts;
    let k = key.size();
    let t_len = prefix.len() + digest.len();
    if signature.len() != k || k < t_len + 11 {
        return Err(InvalidSignature);
    }
    let s = rsa::BoxedUint::from_be_slice(signature, key.n_bits_precision()).map_err(|_| InvalidSignature)?;
    if s.cmp(key.n().as_ref()).is_ge() {
        return Err(InvalidSignature);
    }
    let m = s.pow_mod(key.e(), key.n_params().modulus());
    let wide = m.to_be_bytes();
    let em = wide.get(wide.len().saturating_sub(k)..).ok_or(InvalidSignature)?;
    let mut expected = Vec::with_capacity(k);
    expected.extend_from_slice(&[0x00, 0x01]);
    expected.resize(k - t_len - 1, 0xFF);
    expected.push(0x00);
    expected.extend_from_slice(prefix);
    expected.extend_from_slice(digest);
    if wide.iter().take(wide.len().saturating_sub(k)).all(|b| *b == 0) && em == expected.as_slice() {
        Ok(())
    } else {
        Err(InvalidSignature)
    }
}
/// RSA PKCS#1 v1.5 with a SHA-2 digest.
#[derive(Debug)]
pub struct RsaPkcs1Verify(pub ShaKind);
