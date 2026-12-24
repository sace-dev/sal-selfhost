impl SignatureVerificationAlgorithm for RsaPkcs1Verify {
    // @sace-calls rsa_decode_pkcs1
    // @sace-calls digest_info
    // @sace-calls rsa_pkcs1_check
    fn verify_signature(&self, public_key: &[u8], message: &[u8], signature: &[u8]) -> Result<(), InvalidSignature> {
        let key = rsa_decode_pkcs1(public_key).map_err(|_| InvalidSignature)?;
        let (prefix, digest) = self.0.digest_info(message);
        rsa_pkcs1_check(&key, prefix, &digest, signature)
    }

    fn public_key_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::RSA_ENCRYPTION
    }

    fn signature_alg_id(&self) -> AlgorithmIdentifier {
        match self.0 {
            ShaKind::Sha256 => alg_id::RSA_PKCS1_SHA256,
            ShaKind::Sha384 => alg_id::RSA_PKCS1_SHA384,
            ShaKind::Sha512 => alg_id::RSA_PKCS1_SHA512,
        }
    }
}
/// RSA-PSS (MGF1 with the same hash, salt length = hash length) with SHA-256 or SHA-384.
#[derive(Debug)]
pub struct RsaPssVerify(pub ShaKind);
impl SignatureVerificationAlgorithm for RsaPssVerify {
    // @sace-calls rsa_decode_pkcs1
    // @sace-calls rsa_pss_verify_key
    fn verify_signature(&self, public_key: &[u8], message: &[u8], signature: &[u8]) -> Result<(), InvalidSignature> {
        let key = rsa_decode_pkcs1(public_key).map_err(|_| InvalidSignature)?;
        let res = match self.0 {
            ShaKind::Sha256 => rsa_pss_verify_key::<Sha256>(key, message, signature),
            ShaKind::Sha384 => rsa_pss_verify_key::<Sha384>(key, message, signature),
            ShaKind::Sha512 => rsa_pss_verify_key::<Sha512>(key, message, signature),
        };
        res.map_err(|_| InvalidSignature)
    }

    fn public_key_alg_id(&self) -> AlgorithmIdentifier {
        alg_id::RSA_ENCRYPTION
    }

    fn signature_alg_id(&self) -> AlgorithmIdentifier {
        match self.0 {
            ShaKind::Sha256 => alg_id::RSA_PSS_SHA256,
            ShaKind::Sha384 => alg_id::RSA_PSS_SHA384,
            ShaKind::Sha512 => alg_id::RSA_PSS_SHA512,
        }
    }
}
/// Ed25519.
pub static ED25519: &dyn SignatureVerificationAlgorithm = &Ed25519Verify;
/// ECDSA P-256 / SHA-256.
pub static ECDSA_P256_SHA256: &dyn SignatureVerificationAlgorithm = &EcdsaP256Verify;
/// ECDSA P-384 / SHA-384.
pub static ECDSA_P384_SHA384: &dyn SignatureVerificationAlgorithm = &EcdsaP384Verify;
/// RSA PKCS#1 v1.5 / SHA-256.
pub static RSA_PKCS1_SHA256: &dyn SignatureVerificationAlgorithm = &RsaPkcs1Verify(ShaKind::Sha256);
/// RSA PKCS#1 v1.5 / SHA-384.
pub static RSA_PKCS1_SHA384: &dyn SignatureVerificationAlgorithm = &RsaPkcs1Verify(ShaKind::Sha384);
/// RSA PKCS#1 v1.5 / SHA-512.
pub static RSA_PKCS1_SHA512: &dyn SignatureVerificationAlgorithm = &RsaPkcs1Verify(ShaKind::Sha512);
/// RSA-PSS / SHA-256.
pub static RSA_PSS_SHA256: &dyn SignatureVerificationAlgorithm = &RsaPssVerify(ShaKind::Sha256);
/// RSA-PSS / SHA-384.
pub static RSA_PSS_SHA384: &dyn SignatureVerificationAlgorithm = &RsaPssVerify(ShaKind::Sha384);
/// Every algorithm for certificate chains and TLS `CertificateVerify`.
pub static SUPPORTED_ALGORITHMS: WebPkiSupportedAlgorithms = WebPkiSupportedAlgorithms {
    all: &[
        ED25519,
        ECDSA_P256_SHA256,
        ECDSA_P384_SHA384,
        RSA_PSS_SHA256,
        RSA_PSS_SHA384,
        RSA_PKCS1_SHA256,
        RSA_PKCS1_SHA384,
        RSA_PKCS1_SHA512,
    ],
    mapping: &[
        (SignatureScheme::ED25519, &[ED25519]),
        (SignatureScheme::ECDSA_NISTP256_SHA256, &[ECDSA_P256_SHA256]),
        (SignatureScheme::ECDSA_NISTP384_SHA384, &[ECDSA_P384_SHA384]),
        (SignatureScheme::RSA_PSS_SHA256, &[RSA_PSS_SHA256]),
        (SignatureScheme::RSA_PSS_SHA384, &[RSA_PSS_SHA384]),
        (SignatureScheme::RSA_PKCS1_SHA256, &[RSA_PKCS1_SHA256]),
        (SignatureScheme::RSA_PKCS1_SHA384, &[RSA_PKCS1_SHA384]),
        (SignatureScheme::RSA_PKCS1_SHA512, &[RSA_PKCS1_SHA512]),
    ],
};
