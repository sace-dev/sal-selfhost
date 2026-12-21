// @sace-calls seal_with
// @sace-calls open_with
// @sace-calls pq_kem_public
// @sace-calls pq_kem_encapsulate
// @sace-calls pq_kem_decapsulate
// @sace-calls pq_sig_secret
// @sace-calls pq_sig_public
// @sace-calls pq_sign
// @sace-calls pq_verify
// @sace-calls pq_x25519_public
// @sace-calls pq_x25519_shared
impl CryptoProvider for LibcruxProvider {
    fn fill_random(&self, out: &mut [u8]) -> Res<()> {
        getrandom::fill(out).map_err(|_| ERR_IO)
    }

    fn sha3_256(&self, data: &[u8]) -> [u8; 32] {
        libcrux_sha3::sha256(data)
    }

    fn sha3_512(&self, data: &[u8]) -> [u8; 64] {
        libcrux_sha3::sha512(data)
    }

    fn shake256(&self, data: &[u8], out: &mut [u8]) {
        libcrux_sha3::shake256_ema(out, data);
    }

    fn blake3(&self, data: &[u8]) -> [u8; 32] {
        *blake3::hash(data).as_bytes()
    }

    fn blake3_keyed(&self, key: &[u8; KEY_LEN], data: &[u8]) -> [u8; 32] {
        *blake3::keyed_hash(key, data).as_bytes()
    }

    fn hkdf_sha256(&self, salt: &[u8], ikm: &[u8], info: &[u8], out: &mut [u8]) -> Res<()> {
        hkdf::Hkdf::<Sha256>::new(Some(salt), ikm).expand(info, out).map_err(|_| ERR_INVALID_ARG)
    }

    fn aead_seal(&self, alg: Aead, key: &[u8], nonce: &[u8], aad: &[u8], plaintext: &[u8]) -> Res<Vec<u8>> {
        seal_with(alg, key, nonce, aad, plaintext)
    }

    fn aead_open(&self, alg: Aead, key: &[u8], nonce: &[u8], aad: &[u8], sealed: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
        open_with(alg, key, nonce, aad, sealed)
    }

    fn kem_public_key(&self, alg: Kem, secret: &[u8]) -> Res<Vec<u8>> {
        pq::pq_kem_public(alg, secret)
    }

    fn kem_encapsulate(&self, alg: Kem, public: &[u8], coins: &[u8]) -> Res<(Vec<u8>, Zeroizing<Vec<u8>>)> {
        pq::pq_kem_encapsulate(alg, public, coins)
    }

    fn kem_decapsulate(&self, alg: Kem, secret: &[u8], ciphertext: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
        pq::pq_kem_decapsulate(alg, secret, ciphertext)
    }

    fn sig_secret_from_seed(&self, alg: Sig, seed: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
        pq::pq_sig_secret(alg, seed)
    }

    fn sig_public_key(&self, alg: Sig, secret: &[u8]) -> Res<Vec<u8>> {
        pq::pq_sig_public(alg, secret)
    }

    fn sign(&self, alg: Sig, secret: &[u8], message: &[u8], context: &[u8], rnd: &[u8; 32]) -> Res<Vec<u8>> {
        pq::pq_sign(alg, secret, message, context, rnd)
    }

    fn verify(&self, alg: Sig, public: &[u8], message: &[u8], context: &[u8], signature: &[u8]) -> Res<()> {
        pq::pq_verify(alg, public, message, context, signature)
    }

    fn x25519_public(&self, secret: &[u8]) -> Res<[u8; 32]> {
        pq::pq_x25519_public(secret)
    }

    fn x25519_shared(&self, secret: &[u8], public: &[u8]) -> Res<Zeroizing<[u8; 32]>> {
        pq::pq_x25519_shared(secret, public)
    }
}
