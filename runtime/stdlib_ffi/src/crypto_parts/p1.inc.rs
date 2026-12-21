/// Key material is malformed (wrong length, not a valid point / key encoding).
pub const ERR_INVALID_KEY: i32 = ERR_PERMISSION;
/// No active key, or an envelope names a key id the ring never had.
pub const ERR_NO_KEY: i32 = ERR_NOT_FOUND;
/// `CryptoPolicy::PostQuantumStrict` (the default).
pub const POLICY_PQ_STRICT: i64 = 0;
/// `CryptoPolicy::HybridPreferred`.
pub const POLICY_HYBRID: i64 = 1;
/// AEAD algorithm id `ChaCha20Poly1305` (envelope `algId`).
pub const ALG_CHACHA20_POLY1305: i64 = 1;
/// AEAD algorithm id `Aes256Gcm`.
pub const ALG_AES256_GCM: i64 = 2;
/// Signature algorithm id `MlDsa65` (FIPS 204).
pub const ALG_ML_DSA_65: i64 = 16;
/// Signature algorithm id `MlDsa87` (FIPS 204).
pub const ALG_ML_DSA_87: i64 = 17;
/// Signature algorithm id `SlhDsa128s` (FIPS 205, SLH-DSA-SHA2-128s).
pub const ALG_SLH_DSA_128S: i64 = 18;
/// KEM algorithm id `MlKem768` (FIPS 203).
pub const ALG_ML_KEM_768: i64 = 32;
/// KEM algorithm id `MlKem1024` (FIPS 203).
pub const ALG_ML_KEM_1024: i64 = 33;
/// KEM algorithm id `X25519MlKem768` (hybrid, HKDF-SHA256 combiner).
pub const ALG_X25519_ML_KEM_768: i64 = 34;
/// The only envelope format version.
pub const ENVELOPE_VERSION: u32 = 1;
/// Largest generated output (`randomBytes`, `shake256`) in bytes.
pub const MAX_OUTPUT_BYTES: i64 = 1 << 20;
/// A crypto result: the value or a [`crate::handles`] status.
pub type Res<T> = Result<T, i32>;
/// A crypto policy.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Policy {
    /// Post-quantum only; `compat` is rejected.
    PostQuantumStrict,
    /// Post-quantum first; classical `compat` algorithms are allowed.
    HybridPreferred,
}
/// An AEAD algorithm (32-byte keys, 12-byte nonces, 16-byte tags).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Aead {
    ChaCha20Poly1305,
    Aes256Gcm,
}
/// A key-encapsulation mechanism.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Kem {
    MlKem768,
    MlKem1024,
    X25519MlKem768,
}
/// A post-quantum signature algorithm.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Sig {
    MlDsa65,
    MlDsa87,
    SlhDsa128s,
}
impl Policy {
    /// The policy with code `code`; anything unknown fails closed.
    ///
    /// # Errors
    ///
    /// [`ERR_POLICY`] for an unknown code.
    pub fn from_code(code: i64) -> Res<Self> {
        match code {
            POLICY_PQ_STRICT => Ok(Self::PostQuantumStrict),
            POLICY_HYBRID => Ok(Self::HybridPreferred),
            _ => Err(ERR_POLICY),
        }
    }

    /// The stable code.
    #[must_use]
    pub fn policy_code(self) -> i64 {
        match self {
            Self::PostQuantumStrict => POLICY_PQ_STRICT,
            Self::HybridPreferred => POLICY_HYBRID,
        }
    }
}
