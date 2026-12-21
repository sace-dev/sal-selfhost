/// AES-128-GCM for `TLS13_AES_128_GCM_SHA256`.
pub static AES_128_GCM: TlsAead = TlsAead::Aes128;
/// AES-256-GCM for `TLS13_AES_256_GCM_SHA384`.
pub static AES_256_GCM: TlsAead = TlsAead::Aes256;
/// ChaCha20-Poly1305 for `TLS13_CHACHA20_POLY1305_SHA256`.
pub static CHACHA20_POLY1305: TlsAead = TlsAead::ChaCha;
/// One TLS 1.3 AEAD algorithm.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TlsAead {
    /// AES-128-GCM.
    Aes128,
    /// AES-256-GCM.
    Aes256,
    /// ChaCha20-Poly1305.
    ChaCha,
}
/// An AEAD seal or open failure (bad key, bad tag or cipher error); carries no detail.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct AeadFailure;
/// A keyed record cipher.
pub enum TlsCipher {
    /// AES-128-GCM.
    Aes128(Box<Aes128Gcm>),
    /// AES-256-GCM.
    Aes256(Box<Aes256Gcm>),
    /// ChaCha20-Poly1305 with its raw key (zeroized on drop).
    ChaCha([u8; 32]),
    /// A key of the wrong length: every operation fails.
    Broken,
}
impl Drop for TlsCipher {
    fn drop(&mut self) {
        if let Self::ChaCha(key) = self {
            key.zeroize();
        }
    }
}
impl TlsCipher {
    /// A cipher for `alg` keyed with `key` ([`TlsCipher::Broken`] on a bad key length).
    #[must_use]
    pub fn new(alg: TlsAead, key: &[u8]) -> Self {
        match alg {
            TlsAead::Aes128 => Aes128Gcm::new_from_slice(key).map_or(Self::Broken, |c| Self::Aes128(Box::new(c))),
            TlsAead::Aes256 => Aes256Gcm::new_from_slice(key).map_or(Self::Broken, |c| Self::Aes256(Box::new(c))),
            TlsAead::ChaCha => <[u8; 32]>::try_from(key).map_or(Self::Broken, Self::ChaCha),
        }
    }

    // @sace-calls aead_gcm_seal
    // @sace-calls chacha_seal_detached
    /// Encrypts `buf` in place and returns the detached tag.
    ///
    /// # Errors
    /// [`AeadFailure`] for a broken key or a cipher failure.
    pub fn seal(&self, nonce: &[u8; 12], aad: &[u8], buf: &mut [u8]) -> Result<[u8; provider::TAG_LEN], AeadFailure> {
        let sealed = match self {
            Self::Aes128(c) => aead_gcm_seal(c.as_ref(), nonce, aad, buf),
            Self::Aes256(c) => aead_gcm_seal(c.as_ref(), nonce, aad, buf),
            Self::ChaCha(key) => chacha_seal_detached(key, nonce, aad, buf),
            Self::Broken => Err(0),
        };
        sealed.map_err(|_| AeadFailure)
    }

    // @sace-calls aead_gcm_open
    // @sace-calls chacha_open_detached
    /// Decrypts `buf` in place after checking the detached `tag`.
    ///
    /// # Errors
    /// [`AeadFailure`] if authentication fails.
    pub fn open(&self, nonce: &[u8; 12], aad: &[u8], buf: &mut [u8], tag: &[u8]) -> Result<(), AeadFailure> {
        let opened = match self {
            Self::Aes128(c) => aead_gcm_open(c.as_ref(), nonce, aad, buf, tag),
            Self::Aes256(c) => aead_gcm_open(c.as_ref(), nonce, aad, buf, tag),
            Self::ChaCha(key) => chacha_open_detached(key, nonce, aad, buf, tag),
            Self::Broken => Err(0),
        };
        opened.map_err(|_| AeadFailure)
    }
}
impl Tls13AeadAlgorithm for TlsAead {
    // @sace-calls new
    fn encrypter(&self, key: AeadKey, iv: Iv) -> Box<dyn MessageEncrypter> {
        Box::new(RecordCipher { cipher: TlsCipher::new(*self, key.as_ref()), iv })
    }

    fn decrypter(&self, key: AeadKey, iv: Iv) -> Box<dyn MessageDecrypter> {
        Box::new(RecordCipher { cipher: TlsCipher::new(*self, key.as_ref()), iv })
    }

    fn key_len(&self) -> usize {
        match self {
            Self::Aes128 => 16,
            Self::Aes256 | Self::ChaCha => 32,
        }
    }

    fn extract_keys(&self, key: AeadKey, iv: Iv) -> Result<ConnectionTrafficSecrets, UnsupportedOperationError> {
        Ok(match self {
            Self::Aes128 => ConnectionTrafficSecrets::Aes128Gcm { key, iv },
            Self::Aes256 => ConnectionTrafficSecrets::Aes256Gcm { key, iv },
            Self::ChaCha => ConnectionTrafficSecrets::Chacha20Poly1305 { key, iv },
        })
    }
}
