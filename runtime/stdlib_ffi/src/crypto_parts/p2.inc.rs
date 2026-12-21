impl Aead {
    /// The AEAD with algorithm id `id`.
    ///
    /// # Errors
    ///
    /// [`ERR_POLICY`] for an unknown id.
    pub fn from_id(id: i64) -> Res<Self> {
        match id {
            ALG_CHACHA20_POLY1305 => Ok(Self::ChaCha20Poly1305),
            ALG_AES256_GCM => Ok(Self::Aes256Gcm),
            _ => Err(ERR_POLICY),
        }
    }

    /// The stable algorithm id.
    #[must_use]
    pub fn alg_id(self) -> i64 {
        match self {
            Self::ChaCha20Poly1305 => ALG_CHACHA20_POLY1305,
            Self::Aes256Gcm => ALG_AES256_GCM,
        }
    }
}
impl Kem {
    /// The KEM with algorithm id `id`.
    ///
    /// # Errors
    ///
    /// [`ERR_POLICY`] for an unknown id.
    pub fn from_id(id: i64) -> Res<Self> {
        match id {
            ALG_ML_KEM_768 => Ok(Self::MlKem768),
            ALG_ML_KEM_1024 => Ok(Self::MlKem1024),
            ALG_X25519_ML_KEM_768 => Ok(Self::X25519MlKem768),
            _ => Err(ERR_POLICY),
        }
    }
}
impl Sig {
    /// The signature algorithm with id `id`.
    ///
    /// # Errors
    ///
    /// [`ERR_POLICY`] for an unknown id.
    pub fn from_id(id: i64) -> Res<Self> {
        match id {
            ALG_ML_DSA_65 => Ok(Self::MlDsa65),
            ALG_ML_DSA_87 => Ok(Self::MlDsa87),
            ALG_SLH_DSA_128S => Ok(Self::SlhDsa128s),
            _ => Err(ERR_POLICY),
        }
    }

    /// The stable algorithm id.
    #[must_use]
    pub fn alg_id(self) -> i64 {
        match self {
            Self::MlDsa65 => ALG_ML_DSA_65,
            Self::MlDsa87 => ALG_ML_DSA_87,
            Self::SlhDsa128s => ALG_SLH_DSA_128S,
        }
    }
}
/// The public bytes of SAL `Bytes` handle `h` (`ERR_INVALID_ARG` if invalid).
pub(crate) fn bytes_arg(h: i64) -> Res<Vec<u8>> {
    read_sal_bytes(h).ok_or(ERR_INVALID_ARG)
}
/// The bytes of SAL `Secret<Bytes>` handle `h` in a buffer zeroized on drop.
pub(crate) fn secret_arg(h: i64) -> Res<Zeroizing<Vec<u8>>> {
    read_sal_bytes(h).map(Zeroizing::new).ok_or(ERR_INVALID_ARG)
}
/// A non-negative byte count no larger than [`MAX_OUTPUT_BYTES`].
pub(crate) fn output_len(n: i64) -> Res<usize> {
    if n > MAX_OUTPUT_BYTES {
        return Err(ERR_LIMIT);
    }
    usize::try_from(n).map_err(|_| ERR_INVALID_ARG)
}
// @sace-calls nonce_count
// @sace-calls ring_count
/// Live nonces plus live key rings (for zero-leak assertions).
#[unsafe(no_mangle)]
pub extern "C" fn sal_std_crypto_open_count() -> i64 {
    prim::nonce_count().saturating_add(keyring::ring_count())
}
