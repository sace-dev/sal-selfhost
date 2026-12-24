/// AES-GCM records per key before rekeying (RFC 8446 section 5.5 / `rustls` defaults).
const GCM_CONFIDENTIALITY_LIMIT: u64 = 1 << 24;
static HKDF_SHA256: HkdfUsingHmac<'static> = HkdfUsingHmac(&tls_hash::HMAC_SHA256);
static HKDF_SHA384: HkdfUsingHmac<'static> = HkdfUsingHmac(&tls_hash::HMAC_SHA384);
/// `TLS13_AES_256_GCM_SHA384`.
pub static TLS13_AES_256_GCM_SHA384: Tls13CipherSuite = Tls13CipherSuite {
    common: CipherSuiteCommon {
        suite: CipherSuite::TLS13_AES_256_GCM_SHA384,
        hash_provider: &tls_hash::SHA384,
        confidentiality_limit: GCM_CONFIDENTIALITY_LIMIT,
    },
    hkdf_provider: &HKDF_SHA384,
    aead_alg: &tls_aead::AES_256_GCM,
    quic: None,
};
/// `TLS13_CHACHA20_POLY1305_SHA256`.
pub static TLS13_CHACHA20_POLY1305_SHA256: Tls13CipherSuite = Tls13CipherSuite {
    common: CipherSuiteCommon {
        suite: CipherSuite::TLS13_CHACHA20_POLY1305_SHA256,
        hash_provider: &tls_hash::SHA256,
        confidentiality_limit: u64::MAX,
    },
    hkdf_provider: &HKDF_SHA256,
    aead_alg: &tls_aead::CHACHA20_POLY1305,
    quic: None,
};
/// `TLS13_AES_128_GCM_SHA256`.
pub static TLS13_AES_128_GCM_SHA256: Tls13CipherSuite = Tls13CipherSuite {
    common: CipherSuiteCommon {
        suite: CipherSuite::TLS13_AES_128_GCM_SHA256,
        hash_provider: &tls_hash::SHA256,
        confidentiality_limit: GCM_CONFIDENTIALITY_LIMIT,
    },
    hkdf_provider: &HKDF_SHA256,
    aead_alg: &tls_aead::AES_128_GCM,
    quic: None,
};
/// The operating-system CSPRNG (`getrandom`).
#[derive(Debug)]
pub struct SalRandom;
static SAL_RANDOM: SalRandom = SalRandom;
impl SecureRandom for SalRandom {
    fn fill(&self, buf: &mut [u8]) -> Result<(), GetRandomFailed> {
        crate::crypto::provider::CryptoProvider::fill_random(crate::crypto::provider::provider(), buf).map_err(|_| GetRandomFailed)
    }
}
/// Which key-exchange groups a connection may use.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TlsPolicy {
    /// `X25519MLKEM768` only (FFI code `0`, the default).
    PostQuantumStrict,
    /// `X25519MLKEM768`, then `X25519` (FFI code `1`).
    HybridPreferred,
    /// `X25519` only (FFI code `2`; servers only, for interoperability tests).
    ClassicalOnly,
}
impl TlsPolicy {
    /// The policy for FFI code `code` (`allow_classical`: whether code `2` is accepted).
    #[must_use]
    pub fn from_code(code: i64, allow_classical: bool) -> Option<Self> {
        match code {
            0 => Some(Self::PostQuantumStrict),
            1 => Some(Self::HybridPreferred),
            2 if allow_classical => Some(Self::ClassicalOnly),
            _ => None,
        }
    }

    /// The key-exchange groups, in preference order.
    #[must_use]
    pub fn kx_groups(self) -> Vec<&'static dyn SupportedKxGroup> {
        match self {
            Self::PostQuantumStrict => vec![tls_kx::X25519MLKEM768],
            Self::HybridPreferred => vec![tls_kx::X25519MLKEM768, tls_kx::X25519],
            Self::ClassicalOnly => vec![tls_kx::X25519],
        }
    }

    // @sace-calls kx_groups
    /// The groups that a client names. Under `PostQuantumStrict` it cannot start the second one.
    #[must_use]
    pub fn client_kx_groups(self) -> Vec<&'static dyn SupportedKxGroup> {
        match self {
            Self::PostQuantumStrict => vec![tls_kx::X25519MLKEM768, tls_kx::REFUSED_X25519],
            _ => self.kx_groups(),
        }
    }
}
// @sace-calls kx_groups
/// SAL's crypto provider for `policy`.
#[must_use]
pub fn sal_crypto_provider(policy: TlsPolicy) -> CryptoProvider {
    CryptoProvider {
        cipher_suites: vec![
            SupportedCipherSuite::Tls13(&TLS13_AES_256_GCM_SHA384),
            SupportedCipherSuite::Tls13(&TLS13_CHACHA20_POLY1305_SHA256),
            SupportedCipherSuite::Tls13(&TLS13_AES_128_GCM_SHA256),
        ],
        kx_groups: policy.kx_groups(),
        signature_verification_algorithms: tls_verify::SUPPORTED_ALGORITHMS,
        secure_random: &SAL_RANDOM,
        key_provider: &tls_sign::KEY_PROVIDER,
    }
}
/// Every certificate in a PEM bundle; `ERR_INVALID_ARG` for a malformed or empty bundle.
fn tls_pem_certs(pem: &str) -> Result<Vec<CertificateDer<'static>>, i32> {
    let certs = rustls_pemfile::certs(&mut pem.as_bytes()).collect::<Result<Vec<_>, _>>().map_err(|_| ERR_INVALID_ARG)?;
    if certs.is_empty() { Err(ERR_INVALID_ARG) } else { Ok(certs) }
}
