/// AEAD / BLAKE3 key length in bytes.
pub const KEY_LEN: usize = 32;
/// AEAD nonce length in bytes.
pub const NONCE_LEN: usize = 12;
/// AEAD tag length in bytes.
pub const TAG_LEN: usize = 16;
/// Every primitive `stdlib::crypto` and TLS 1.3 need. Secrets come in as slices the caller
/// zeroizes and go out in `Zeroizing` buffers; failures are [`crate::handles`] statuses.
pub trait CryptoProvider {
    /// Fills `out` from the operating-system CSPRNG (`ERR_IO` if it is unavailable).
    ///
    /// # Errors
    ///
    /// `ERR_IO` when the CSPRNG fails.
    fn fill_random(&self, out: &mut [u8]) -> Res<()>;
    /// SHA3-256 (FIPS 202).
    fn sha3_256(&self, data: &[u8]) -> [u8; 32];
    /// SHA3-512 (FIPS 202).
    fn sha3_512(&self, data: &[u8]) -> [u8; 64];
    /// SHAKE256 (FIPS 202) with `out.len()` output bytes.
    fn shake256(&self, data: &[u8], out: &mut [u8]);
    /// BLAKE3 (256-bit output).
    fn blake3(&self, data: &[u8]) -> [u8; 32];
    /// BLAKE3 keyed hash.
    fn blake3_keyed(&self, key: &[u8; KEY_LEN], data: &[u8]) -> [u8; 32];
    /// HKDF-SHA256 extract-and-expand into `out` (RFC 5869).
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_ARG` when `out` is longer than HKDF-SHA256 allows.
    fn hkdf_sha256(&self, salt: &[u8], ikm: &[u8], info: &[u8], out: &mut [u8]) -> Res<()>;
    /// AEAD encryption: `ciphertext || tag`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` / `ERR_INVALID_ARG` for a bad key / nonce length, `ERR_CRYPTO` otherwise.
    fn aead_seal(&self, alg: Aead, key: &[u8], nonce: &[u8], aad: &[u8], plaintext: &[u8]) -> Res<Vec<u8>>;
    /// AEAD decryption of `ciphertext || tag`.
    ///
    /// # Errors
    ///
    /// `ERR_CRYPTO` on any authentication failure.
    fn aead_open(&self, alg: Aead, key: &[u8], nonce: &[u8], aad: &[u8], sealed: &[u8]) -> Res<Zeroizing<Vec<u8>>>;
    /// The public key of KEM secret key `secret`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` for malformed key material.
    fn kem_public_key(&self, alg: Kem, secret: &[u8]) -> Res<Vec<u8>>;
    /// Deterministic encapsulation to `public` with encapsulation coins `coins`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` for an invalid public key, `ERR_INVALID_ARG` for bad coins.
    fn kem_encapsulate(&self, alg: Kem, public: &[u8], coins: &[u8]) -> Res<(Vec<u8>, Zeroizing<Vec<u8>>)>;
    /// Decapsulation of `ciphertext`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` / `ERR_INVALID_ARG` for malformed inputs.
    fn kem_decapsulate(&self, alg: Kem, secret: &[u8], ciphertext: &[u8]) -> Res<Zeroizing<Vec<u8>>>;
    /// The signature secret key for key-generation seed `seed`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_ARG` for a seed of the wrong length.
    fn sig_secret_from_seed(&self, alg: Sig, seed: &[u8]) -> Res<Zeroizing<Vec<u8>>>;
    /// The verification key of signature secret key `secret`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` for malformed key material.
    fn sig_public_key(&self, alg: Sig, secret: &[u8]) -> Res<Vec<u8>>;
    /// A hedged signature over `message` under FIPS 204/205 context string `context`.
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` for a malformed key, `ERR_INVALID_ARG` for a context over 255 bytes.
    fn sign(&self, alg: Sig, secret: &[u8], message: &[u8], context: &[u8], rnd: &[u8; 32]) -> Res<Vec<u8>>;
    /// Signature verification.
    ///
    /// # Errors
    ///
    /// `ERR_CRYPTO` for an invalid signature, `ERR_INVALID_KEY` for a malformed key.
    fn verify(&self, alg: Sig, public: &[u8], message: &[u8], context: &[u8], signature: &[u8]) -> Res<()>;
    /// The X25519 public key of `secret` (RFC 7748).
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` for a secret that is not 32 bytes.
    fn x25519_public(&self, secret: &[u8]) -> Res<[u8; 32]>;
    /// X25519 Diffie-Hellman (low-order peer points are rejected with `ERR_CRYPTO`).
    ///
    /// # Errors
    ///
    /// `ERR_INVALID_KEY` for malformed keys, `ERR_CRYPTO` for an all-zero shared secret.
    fn x25519_shared(&self, secret: &[u8], public: &[u8]) -> Res<Zeroizing<[u8; 32]>>;
}
/// Default provider built on `libcrux`, `slh-dsa`, `blake3` and `aes-gcm`.
#[derive(Debug, Default, Clone, Copy)]
pub struct LibcruxProvider;
/// The single active provider used by every `sal_std_crypto_*` export and TLS 1.3.
#[must_use]
pub fn provider() -> &'static LibcruxProvider {
    static DEFAULT: LibcruxProvider = LibcruxProvider;
    &DEFAULT
}
