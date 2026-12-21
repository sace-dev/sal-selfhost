// @sace-calls mlkem_encapsulate
// @sace-calls hybrid_encapsulate
/// Deterministic encapsulation (see [`CryptoProvider::kem_encapsulate`]).
///
/// # Errors
///
/// `ERR_INVALID_KEY` for an invalid public key, `ERR_INVALID_ARG` for coins of the wrong length.
pub fn pq_kem_encapsulate(alg: Kem, public: &[u8], coins: &[u8]) -> Res<(Vec<u8>, Zeroizing<Vec<u8>>)> {
    match alg {
        Kem::MlKem768 => mlkem_encapsulate(false, public, coins),
        Kem::MlKem1024 => mlkem_encapsulate(true, public, coins),
        Kem::X25519MlKem768 => hybrid_encapsulate(public, coins),
    }
}
// @sace-calls mlkem_decapsulate
// @sace-calls hybrid_decapsulate
/// Decapsulation (see [`CryptoProvider::kem_decapsulate`]).
///
/// # Errors
///
/// `ERR_INVALID_KEY` / `ERR_INVALID_ARG` for malformed inputs.
pub fn pq_kem_decapsulate(alg: Kem, secret: &[u8], ciphertext: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
    match alg {
        Kem::MlKem768 => mlkem_decapsulate(false, secret, ciphertext),
        Kem::MlKem1024 => mlkem_decapsulate(true, secret, ciphertext),
        Kem::X25519MlKem768 => hybrid_decapsulate(secret, ciphertext),
    }
}
// @sace-calls fixed
/// The X25519 public key of `secret`.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a secret that is not 32 bytes.
pub fn pq_x25519_public(secret: &[u8]) -> Res<[u8; X25519_LEN]> {
    let raw = fixed::<X25519_LEN>(secret, ERR_INVALID_KEY)?;
    let mut sk = X25519PrivateKey::from(&*raw);
    let pk = x25519_secret_to_public(&sk).map(|p| p.0).map_err(|_| ERR_INVALID_KEY);
    sk.0.zeroize();
    pk
}
// @sace-calls fixed
/// X25519 Diffie-Hellman; an all-zero shared secret (low-order peer point) is `ERR_CRYPTO`.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for malformed keys, `ERR_CRYPTO` for a low-order point.
pub fn pq_x25519_shared(secret: &[u8], public: &[u8]) -> Res<Zeroizing<[u8; X25519_LEN]>> {
    let raw = fixed::<X25519_LEN>(secret, ERR_INVALID_KEY)?;
    let peer = X25519PublicKey::try_from(public).map_err(|_| ERR_INVALID_KEY)?;
    let mut sk = X25519PrivateKey::from(&*raw);
    let shared = x25519_derive(&peer, &sk);
    sk.0.zeroize();
    let mut shared = shared.map_err(|_| ERR_CRYPTO)?;
    let out = Zeroizing::new(shared.0);
    shared.0.zeroize();
    if out.iter().fold(0_u8, |acc, b| acc | b) == 0 {
        return Err(ERR_CRYPTO);
    }
    Ok(out)
}
/// The signature secret key for `seed` (ML-DSA: the seed itself; SLH-DSA: the 64-byte key).
///
/// # Errors
///
/// `ERR_INVALID_ARG` for a seed of the wrong length.
pub fn pq_sig_secret(alg: Sig, seed: &[u8]) -> Res<Zeroizing<Vec<u8>>> {
    if seed.len() != sig_seed_len(alg) {
        return Err(ERR_INVALID_ARG);
    }
    match alg {
        Sig::MlDsa65 | Sig::MlDsa87 => Ok(Zeroizing::new(seed.to_vec())),
        Sig::SlhDsa128s => {
            let sk = slh_dsa::SigningKey::<Sha2_128s>::slh_keygen_internal(&seed[..SLH_N], &seed[SLH_N..2 * SLH_N], &seed[2 * SLH_N..]);
            Ok(Zeroizing::new(sk.to_vec()))
        }
    }
}
// @sace-calls fixed
/// The verification key of signature secret key `secret`.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for malformed key material.
pub fn pq_sig_public(alg: Sig, secret: &[u8]) -> Res<Vec<u8>> {
    match alg {
        Sig::MlDsa65 => mldsa_pub_arm!(ml_dsa_65, secret),
        Sig::MlDsa87 => mldsa_pub_arm!(ml_dsa_87, secret),
        Sig::SlhDsa128s => {
            let sk = slh_dsa::SigningKey::<Sha2_128s>::try_from(secret).map_err(|_| ERR_INVALID_KEY)?;
            let vk: &slh_dsa::VerifyingKey<Sha2_128s> = sk.as_ref();
            Ok(vk.to_vec())
        }
    }
}
// @sace-calls fixed
/// A hedged FIPS 204 / 205 signature over `message` with context string `context`.
///
/// # Errors
///
/// `ERR_INVALID_KEY` for a malformed key, `ERR_INVALID_ARG` for a context over 255 bytes.
pub fn pq_sign(alg: Sig, secret: &[u8], message: &[u8], context: &[u8], rnd: &[u8; 32]) -> Res<Vec<u8>> {
    match alg {
        Sig::MlDsa65 => mldsa_sign_arm!(ml_dsa_65, secret, message, context, rnd),
        Sig::MlDsa87 => mldsa_sign_arm!(ml_dsa_87, secret, message, context, rnd),
        Sig::SlhDsa128s => {
            let sk = slh_dsa::SigningKey::<Sha2_128s>::try_from(secret).map_err(|_| ERR_INVALID_KEY)?;
            let sig = sk.try_sign_with_context(message, context, Some(&rnd[..SLH_N])).map_err(|_| ERR_INVALID_ARG)?;
            Ok(sig.to_vec())
        }
    }
}
